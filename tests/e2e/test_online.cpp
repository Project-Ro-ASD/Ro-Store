// Ro-Store arka ucu: gerçek Fedora 44 konteyneri, gerçek dnf5daemon (sistem
// veriyolu + polkit), gerçek Fedora depoları ve Flathub üzerinde uçtan uca
// testler. Dış komutlar (rpm, flatpak, dnf5) yalnız sonucu doğrulamak içindir.

#include "E2eCommon.h"

#include "InstalledRpmModel.h"
#include "AppStreamPoolGuard.h"
#include "FedoraPackageModel.h"
#include "SoftwareHistoryModel.h"
#include "SystemUpdateModel.h"
#include "flatpak/FlatpakManager.h"
#include "packages/PackageTransaction.h"
#include "packages/PackageTransactionManager.h"

#if __has_include("packages/TransferEstimate.h")
#include "packages/TransferEstimate.h"
#define E2E_HAS_TRANSFER_ESTIMATE 1
#endif

#include <QSignalSpy>
#include <QtDBus/QDBusMetaType>
#include <algorithm>
#include <cmath>

using namespace e2e;

namespace {
constexpr int kResolveTimeoutMs = 10 * 60 * 1000;  // depo metaverisi indirilebilir
constexpr int kExecuteTimeoutMs = 15 * 60 * 1000;
}

class RoStoreOnlineE2E : public QObject
{
    Q_OBJECT

private:
    struct Run {
        PackageTransaction *tx = nullptr;
        QVector<Sample> samples;       // yürütme sırasındaki örnekler
        QList<int> states;             // durum geçişleri
        qint64 resolveMs = 0;
        qint64 executeMs = 0;
        qulonglong resolvedTotal = 0;
        bool ready = false;
    };

    PackageTransactionManager *m_mgr = nullptr;
    QString m_rpm = envOr("E2E_RPM", QStringLiteral("tree"));
    QString m_bigRpm = envOr("E2E_BIG_RPM", QStringLiteral("golang"));
    QString m_flatpakApp = envOr("E2E_FLATPAK_APP", QStringLiteral("org.gnome.Calculator"));
    Run m_bigRun;
    Run m_a1;
    bool m_bigRunOk = false;
    bool m_installedTree = false;

    // Kuyruğa alır, çözümlemeyi bekler; hazırsa yürütür ve sonucu bekler.
    Run runTransaction(PackageTransaction::Operation op, const QString &name, bool execute = true)
    {
        Run r;
        QElapsedTimer total;
        total.start();
        QObject *obj = op == PackageTransaction::Operation::Install
            ? m_mgr->enqueueInstall(name, QString())
            : m_mgr->enqueueRemove(name);
        r.tx = qobject_cast<PackageTransaction *>(obj);
        if (!r.tx)
            return r;
        PackageTransaction *tx = r.tx;
        QElapsedTimer exec;
        bool executing = false;
        auto snap = [&r, tx, &exec, &executing]() {
            if (!executing)
                return;
            r.samples.push_back({exec.elapsed(), tx->downloadedBytes(), tx->totalBytes(),
                                 tx->progress(), tx->downloadSpeedBytesPerSecond(),
                                 static_cast<int>(tx->state())});
        };
        connect(tx, &PackageTransaction::downloadedBytesChanged, tx, snap);
        connect(tx, &PackageTransaction::progressChanged, tx, snap);
        connect(tx, &PackageTransaction::downloadSpeedBytesPerSecondChanged, tx, snap);
        connect(tx, &PackageTransaction::stateChanged, tx, [&r, tx]() {
            r.states << static_cast<int>(tx->state());
        });
        r.states << static_cast<int>(tx->state());

        waitFor([tx]() { return tx->state() == PackageTransaction::State::Ready || tx->isFinished(); },
                kResolveTimeoutMs);
        r.resolveMs = total.elapsed();
        r.ready = tx->state() == PackageTransaction::State::Ready;
        r.resolvedTotal = tx->totalBytes();
        if (r.ready && execute) {
            exec.start();
            executing = true;
            m_mgr->executeActive();
            snap();
            waitFor([tx]() { return tx->isFinished(); }, kExecuteTimeoutMs, 20);
            r.executeMs = exec.elapsed();
            snap();
            executing = false;
        }
        tx->disconnect(tx);
        // Yöneticinin sonraki işlemi alabilmesi için bırakma sinyalini bekle.
        if (!(r.ready && !execute))   // yürütülmeyen hazır işlem etkin kalır
            waitFor([this]() { return !m_mgr->activeTransaction(); }, 30000);
        return r;
    }

    // Flatpak: işlem + doğrulama (yeniden okuma) tamamen bitti mi?
    static bool flatpakIdle(const FlatpakManager &fm)
    {
        return !fm.busy() && !fm.loading() && !fm.verifying() && !fm.remoteMutationRunning();
    }

    static bool rpmInstalled(const QString &name)
    {
        return run(QStringLiteral("rpm"), {QStringLiteral("-q"), name}).code == 0;
    }

    static void logRun(const char *label, const Run &r)
    {
        qInfo().noquote() << QStringLiteral("[%1] çözümleme %2 ms, yürütme %3 ms, toplam %4 bayt, %5 örnek, durum=%6")
            .arg(QLatin1String(label)).arg(r.resolveMs).arg(r.executeMs).arg(r.resolvedTotal)
            .arg(r.samples.size()).arg(r.tx ? int(r.tx->state()) : -1);
        if (r.tx && !r.tx->errorMessage().isEmpty())
            qInfo().noquote() << "  hata:" << r.tx->errorMessage();
        // Örnek tablosu (en çok 40 satır): t(ms) ilerleme indirilen/toplam hız
        const int step = std::max<qsizetype>(1, r.samples.size() / 40);
        for (qsizetype i = 0; i < r.samples.size(); i += step) {
            const Sample &s = r.samples[i];
            qInfo().noquote() << QStringLiteral("  örnek t=%1ms %2%% %3/%4 hız=%5")
                .arg(s.tMs).arg(s.progress).arg(s.downloaded).arg(s.total).arg(s.speed);
        }
    }

    // Bayt tutarlılığı ve indirme aşamasındaki tekdüzelik (a ve c için ortak).
    // Not: aşamalar arası (indirme -> RPM kurulumu) geri sıçrama ayrı testte.
    static void verifyProgressInvariants(const Run &r)
    {
        QVERIFY2(!r.samples.isEmpty(), "yürütme sırasında hiç ilerleme örneği alınmadı");
        int lastProgress = -1;
        qulonglong lastBytes = 0;
        for (const Sample &s : r.samples) {
            QVERIFY2(s.progress >= 0 && s.progress <= 100, "ilerleme 0..100 dışında");
            if (s.state == int(PackageTransaction::State::Downloading)) {
                QVERIFY2(s.progress >= lastProgress,
                         qPrintable(QStringLiteral("indirme aşamasında ilerleme geriledi: %1 -> %2 (t=%3ms)")
                                    .arg(lastProgress).arg(s.progress).arg(s.tMs)));
                lastProgress = s.progress;
            }
            if (s.total > 0) {
                QVERIFY2(s.downloaded <= s.total,
                         qPrintable(QStringLiteral("downloadedBytes %1 > totalBytes %2")
                                    .arg(s.downloaded).arg(s.total)));
            }
            QVERIFY2(s.downloaded >= lastBytes,
                     qPrintable(QStringLiteral("indirilen bayt geriledi: %1 -> %2")
                                .arg(lastBytes).arg(s.downloaded)));
            lastBytes = s.downloaded;
        }
        QCOMPARE(r.tx->progress(), 100);
        QVERIFY2(r.tx->totalBytes() > 0, "totalBytes 0 kaldı");
        QCOMPARE(r.tx->downloadedBytes(), r.tx->totalBytes());
    }

    // 0->100 boyunca TÜM aşamalarda ilerleme tekdüze mi? (Hata: RPM aşaması
    // aynı progress alanını 0'dan yeniden yazar.)
    static QString firstProgressRegression(const Run &r)
    {
        int last = -1;
        for (const Sample &s : r.samples) {
            if (s.progress < last)
                return QStringLiteral("progress %1 -> %2 (t=%3ms, durum=%4)")
                    .arg(last).arg(s.progress).arg(s.tMs).arg(s.state);
            last = s.progress;
        }
        return {};
    }

private slots:
    void initTestCase()
    {
        // D-Bus meta türü kaydı arka uç sınıfının kendi kurulumunda yapılır
        // (main.cpp'ye dayanılmaz): burada elle kayıt YOK; yönetici kurulunca yeter.
        QVERIFY2(QFileInfo::exists(QStringLiteral("/usr/bin/dnf5")), "dnf5 yok");
        QVERIFY2(QFileInfo::exists(QStringLiteral("/usr/bin/flatpak")), "flatpak yok");
        m_mgr = new PackageTransactionManager(this);
        QVERIFY2(!m_mgr->outcomeUncertain(), "temiz kullanıcıda kurtarma kilidi olmamalı");
        // Taze konteyner: önce deponun erişilebildiğini ve paketin kurulu OLMADIĞINI doğrula.
        QVERIFY2(!rpmInstalled(m_rpm), qPrintable(m_rpm + " zaten kurulu; test ortamı temiz değil"));
        qInfo() << "RPM:" << m_rpm << "büyük RPM:" << m_bigRpm << "Flatpak:" << m_flatpakApp;
    }

    // (a0) Soğuk önbellekte ilk çözümleme: depo metaverisi indirilirken D-Bus
    // yanıt zaman aşımına (varsayılan 25 sn) takılmamalı.
    void a0_coldCacheFirstResolve()
    {
        QElapsedTimer t;
        t.start();
        auto *tx = qobject_cast<PackageTransaction *>(m_mgr->enqueueInstall(m_rpm, QString()));
        QVERIFY(tx);
        QVERIFY(waitFor([tx]() { return tx->state() == PackageTransaction::State::Ready || tx->isFinished(); },
                        kResolveTimeoutMs));
        const qint64 ms = t.elapsed();
        const bool ready = tx->state() == PackageTransaction::State::Ready;
        qInfo().noquote() << "a0 ilk (soğuk) çözümleme:" << ms << "ms, durum:" << int(tx->state())
                          << "hata:" << tx->errorMessage().left(160);
        if (ready)
            m_mgr->cancelActive();
        QVERIFY(waitFor([this]() { return !m_mgr->activeTransaction(); }, 60000));
        QVERIFY2(ready,
                 qPrintable(QStringLiteral("soğuk önbellekte ilk çözümleme %1 ms sonra başarısız: %2")
                                .arg(ms).arg(tx->errorMessage().left(120))));
    }

    // (a) RPM kurulumu ve kaldırma
    void a1_rpmInstall()
    {
        Run r = runTransaction(PackageTransaction::Operation::Install, m_rpm);
        logRun("a1 kurulum", r);
        QVERIFY(r.tx);
        QVERIFY2(r.ready, qPrintable("çözümleme Ready olmadı: " + r.tx->errorMessage()));
        QVERIFY2(r.tx->resolvedItemCount() > 0, "çözümlenen öğe yok");
        QCOMPARE(r.tx->state(), PackageTransaction::State::Finished);
        verifyProgressInvariants(r);
        // Durum sırası: Resolving -> Ready -> Downloading -> Running -> Finished
        const int iDown = r.states.indexOf(int(PackageTransaction::State::Downloading));
        const int iRun = r.states.indexOf(int(PackageTransaction::State::Running));
        const int iFin = r.states.indexOf(int(PackageTransaction::State::Finished));
        QVERIFY2(iDown >= 0 && iRun > iDown && iFin > iRun,
                 qPrintable("beklenmeyen durum sırası: " + QString::number(r.states.size())));
        quint64 maxSpeed = 0;
        for (const Sample &s : std::as_const(r.samples))
            maxSpeed = std::max<quint64>(maxSpeed, s.speed);
        qInfo() << "a1 en yüksek bildirilen hız (bayt/sn):" << maxSpeed
                << "toplam bayt:" << r.tx->totalBytes();
        QVERIFY2(maxSpeed > 0, "downloadSpeedBytesPerSecond hiç > 0 olmadı");
        m_a1 = r;
        // Doğrulama: işlem sayılan sonuca gerçekten ulaşmış mı?
        QVERIFY2(rpmInstalled(m_rpm), "rpm -q kurulu paketi görmüyor");
        m_installedTree = true;
    }

    void a1b_progressMonotoneAcrossPhases()
    {
        if (m_a1.samples.isEmpty()) QSKIP("a1 çalışmadı");
        const QString reg = firstProgressRegression(m_a1);
        QVERIFY2(reg.isEmpty(),
                 qPrintable(QStringLiteral("PackageTransaction.progress aşamalar arasında geriledi: %1").arg(reg)));
        // İndirme + kurulum tek 0-100 ölçeğinde: kurulum aşamasına geçilirken en az
        // indirme payı (90) görülmüş olmalı.
        int atRunning = -1;
        for (const Sample &x : std::as_const(m_a1.samples))
            if (x.state == int(PackageTransaction::State::Running)) { atRunning = x.progress; break; }
        QVERIFY2(atRunning < 0 || atRunning >= 90,
                 qPrintable(QStringLiteral("kurulum aşamasına geçişte ilerleme %1 (>= 90 beklenir)").arg(atRunning)));
    }

    void a2_installedRpmModelShowsPackage()
    {
        QVERIFY(m_installedTree);
        InstalledRpmModel model;
        model.refresh();
        QVERIFY(waitFor([&]() { return !model.loading(); }, 60000));
        QVERIFY2(model.error().isEmpty(), qPrintable(model.error()));
        auto has = [&](const QString &name) {
            for (const QVariant &v : model.packages())
                if (v.toMap().value(QStringLiteral("name")).toString() == name)
                    return true;
            return false;
        };
        QVERIFY2(has(m_rpm), "InstalledRpmModel yeni kurulan paketi listelemiyor");
        QVERIFY2(model.packages().size() > 100, "kurulu paket listesi şüpheli derecede kısa");
        // Yapı: ad, sürüm, mimari, boyut
        for (const QVariant &v : model.packages()) {
            const QVariantMap m = v.toMap();
            if (m.value(QStringLiteral("name")).toString() == m_rpm) {
                QVERIFY(!m.value(QStringLiteral("version")).toString().isEmpty());
                QVERIFY(!m.value(QStringLiteral("architecture")).toString().isEmpty());
                QVERIFY(m.value(QStringLiteral("installedSize")).toLongLong() > 0);
            }
        }
    }

    // (e) Geçmiş: kurulum işlemi dnf geçmişinde
    void e1_historyShowsInstall()
    {
        QVERIFY(m_installedTree);
        SoftwareHistoryModel history;
        history.refresh();
        QVERIFY(waitFor([&]() { return !history.loading(); }, 120000));
        qInfo() << "geçmiş hatası:" << history.error() << "rpm kayıtları:" << history.rpmHistory().size()
                << "flatpak kayıtları:" << history.flatpakHistory().size();
        QVERIFY2(!history.rpmHistory().isEmpty(), "dnf geçmişi boş");
        // Son birkaç işlemin ayrıntısında kurulan paket geçmeli.
        bool found = false;
        const QVariantList list = history.rpmHistory();
        for (int i = 0; i < list.size() && i < 8 && !found; ++i) {
            const qint64 id = list.at(i).toMap().value(QStringLiteral("id")).toLongLong();
            history.loadDetails(id);
            QVERIFY(waitFor([&]() { return !history.detailsLoading(); }, 60000));
            const QString d = history.details();
            qInfo().noquote() << QStringLiteral("geçmiş #%1: %2").arg(id).arg(d.left(300).replace('\n', " | "));
            if (d.contains(m_rpm) && d.contains(QStringLiteral("Install"), Qt::CaseInsensitive))
                found = true;
        }
        QVERIFY2(found, "SoftwareHistoryModel kurulum işlemini dnf geçmişinde göstermiyor");
    }

    void a3_rpmRemove()
    {
        QVERIFY(m_installedTree);
        Run r = runTransaction(PackageTransaction::Operation::Remove, m_rpm);
        logRun("a3 kaldırma", r);
        QVERIFY(r.tx);
        QVERIFY2(r.ready, qPrintable("kaldırma çözümlemesi Ready olmadı: " + r.tx->errorMessage()));
        QCOMPARE(r.tx->state(), PackageTransaction::State::Finished);
        QVERIFY2(!rpmInstalled(m_rpm), "rpm -q kaldırılan paketi hâlâ görüyor");
        InstalledRpmModel model;
        model.refresh();
        QVERIFY(waitFor([&]() { return !model.loading(); }, 60000));
        for (const QVariant &v : model.packages())
            QVERIFY2(v.toMap().value(QStringLiteral("name")).toString() != m_rpm,
                     "InstalledRpmModel kaldırılan paketi hâlâ listeliyor");
    }

    // (c) İndirme hızı / ETA: daha büyük bir paketle
    void c1_bigDownloadSpeedAndEta()
    {
        Run r = runTransaction(PackageTransaction::Operation::Install, m_bigRpm);
        logRun("c1 büyük kurulum", r);
        QVERIFY(r.tx);
        QVERIFY2(r.ready, qPrintable("çözümleme Ready olmadı: " + r.tx->errorMessage()));
        QCOMPARE(r.tx->state(), PackageTransaction::State::Finished);
        m_bigRun = r;
        m_bigRunOk = true;
        qInfo() << "c1 indirme boyutu (MiB):" << r.tx->totalBytes() / 1048576.0
                << "örnek sayısı:" << r.samples.size();
        verifyProgressInvariants(r);
        const QString reg = firstProgressRegression(r);
        QVERIFY2(reg.isEmpty(), qPrintable(QStringLiteral("büyük kurulumda da ilerleme geriledi: ") + reg));
        QVERIFY2(rpmInstalled(m_bigRpm), "büyük paket rpm -q ile görünmüyor");
        // Hız en az bir kez > 0 olmalı.
        quint64 maxSpeed = 0;
        for (const Sample &s : std::as_const(r.samples))
            maxSpeed = std::max<quint64>(maxSpeed, s.speed);
        QVERIFY2(maxSpeed > 0, "downloadSpeedBytesPerSecond hiç > 0 olmadı");
    }

    void c2_reportedSpeedMatchesSampledSpeed()
    {
        if (!m_bigRunOk) QSKIP("c1 çalışmadı");
        const QVector<Sample> &s = m_bigRun.samples;
        // İndirme penceresi: totalBytes>0 ve downloaded ilk > 0 olduğu andan %99'a.
        int first = -1, last = -1;
        for (int i = 0; i < s.size(); ++i) {
            if (s[i].downloaded > 0 && first < 0) first = i;
            if (s[i].total > 0 && s[i].downloaded >= s[i].total * 98 / 100 && last < 0) last = i;
        }
        if (last < 0) last = s.size() - 1;
        QVERIFY2(first >= 0 && last > first, "indirme penceresi belirlenemedi");
        const double dtSec = (s[last].tMs - s[first].tMs) / 1000.0;
        if (dtSec < 1.0)
            QSKIP(qPrintable(QStringLiteral("indirme çok kısa sürdü (%1 sn); hız karşılaştırması anlamsız").arg(dtSec)));
        const double sampled = double(s[last].downloaded - s[first].downloaded) / dtSec;
        // Bildirilen hızın ZAMAN AĞIRLIKLI ortalaması (örnekler eşit aralıklı değil).
        double weighted = 0, span = 0;
        int reportedCount = 0;
        for (int i = first; i < last; ++i) {
            const double dt = (s[i + 1].tMs - s[i].tMs) / 1000.0;
            if (s[i].speed > 0) ++reportedCount;
            weighted += double(s[i].speed) * dt;
            span += dt;
        }
        QVERIFY2(reportedCount > 0 && span > 0, "pencerede bildirilen hız yok");
        const double mean = weighted / span;
        qInfo() << "c2 örneklenen hız (MiB/sn):" << sampled / 1048576.0
                << "bildirilen zaman-ağırlıklı ortalama (MiB/sn):" << mean / 1048576.0
                << "pencere (sn):" << dtSec << "hız bildiren örnek:" << reportedCount;
        QVERIFY2(mean >= sampled * 0.5 && mean <= sampled * 1.5,
                 qPrintable(QStringLiteral("bildirilen hız ±%50 dışında: örneklenen %1, bildirilen %2 bayt/sn")
                            .arg(sampled).arg(mean)));
    }

    void c3_etaTrendDecreases()
    {
#ifdef E2E_HAS_TRANSFER_ESTIMATE
        if (!m_bigRunOk) QSKIP("c1 çalışmadı");
        const QVector<Sample> &s = m_bigRun.samples;
        TransferEstimate::Tracker tracker;
        QVector<QPair<qint64, qint64>> etas;   // (t, tahmin sn)
        // Gerçek indirme bitişi: baytların ilk kez toplama ulaştığı an (işlem sonu değil;
        // sonrasında yerel doğrulama + RPM aşaması gelir).
        qint64 tEnd = s.last().tMs;
        for (const Sample &x : s)
            if (x.total > 0 && x.downloaded >= x.total) { tEnd = x.tMs; break; }
        for (const Sample &x : s) {
            if (x.total == 0) continue;
            tracker.addSample(x.tMs, x.downloaded);
            const double speed = tracker.bytesPerSecond();
            const qint64 eta = TransferEstimate::etaSeconds(x.downloaded, x.total, speed);
            if (eta >= 0 && x.downloaded > 0)
                etas.push_back({x.tMs, eta});
        }
        QVERIFY2(etas.size() >= 3, "ETA için yeterli örnek yok");
        for (int i = 0; i < etas.size(); i += std::max<qsizetype>(1, etas.size() / 12))
            qInfo().noquote() << QStringLiteral("  c3 t=%1ms tahmin=%2sn gerçek kalan=%3sn")
                .arg(etas[i].first).arg(etas[i].second).arg((tEnd - etas[i].first) / 1000.0, 0, 'f', 1);
        // Gerçek AĞ indirme süresi (RPM kurulumu hariç): ilk bayttan tüm baytlara.
        const double dur = (tEnd - etas.first().first) / 1000.0;
        if (dur < 1.0)
            QSKIP(qPrintable(QStringLiteral("indirme çok kısa (%1 sn); ETA eğilimi ölçülemez").arg(dur)));
        // Eğilim: ilk çeyrek ortalaması > son çeyrek ortalaması.
        const int q = etas.size() / 4 ? etas.size() / 4 : 1;
        double head = 0, tail = 0;
        for (int i = 0; i < q; ++i) head += etas[i].second;
        for (int i = 0; i < q; ++i) tail += etas[etas.size() - 1 - i].second;
        head /= q; tail /= q;
        qInfo() << "c3 ETA ilk çeyrek ort. (sn):" << head << "son çeyrek ort.:" << tail;
        QVERIFY2(head >= tail, "ETA azalan bir eğilim göstermiyor");
        // Gerçek kalan süreye göre bağıl hata (medyan).
        QVector<double> errs;
        // Başlangıçtaki hız yükselme evresi (TCP/depo ısınması) hariç: ilk %25 atlanır.
        const qint64 tStart = etas.first().first;
        for (const auto &e : std::as_const(etas)) {
            const double actual = (tEnd - e.first) / 1000.0;
            if (actual < 1.0 || (e.first - tStart) < (tEnd - tStart) / 4) continue;
            errs << std::abs(double(e.second) - actual) / actual;
        }
        // Hızlı ağda (önbellekli/yakın yansı) indirme birkaç sn sürer ve süre boyunca
        // hız yükselme evresindedir; hiçbir tahminci bunu öngöremez. Doğruluk eşiği
        // yalnız hızın oturabildiği (>= 6 sn) indirmelerde uygulanır; kısa indirmelerde
        // yalnız eğilim ve uç değerler doğrulanır (doğruluk birim testinde iz üzerinden sınanır).
        if (dur < 6.0)
            qInfo() << "c3 indirme" << dur << "sn: doğruluk eşiği uygulanmadı (hız yükselme evresi baskın)";
        if (!errs.isEmpty() && dur >= 6.0) {
            std::sort(errs.begin(), errs.end());
            const double med = errs[errs.size() / 2];
            qInfo() << "c3 ETA bağıl hata medyanı:" << med;
            // Ağ dalgalanmasına dayanıklı makul eşik (EWMA'lı Tracker ~0,25-0,3 verir).
            QVERIFY2(med < 0.35,
                     qPrintable(QStringLiteral("ETA bağıl hata medyanı %1 >= 0.35 (indirme %2 sn)").arg(med).arg(dur)));
        }
        QCOMPARE(TransferEstimate::etaSeconds(1000, 1000, 5.0), qint64(0));
#else
        QSKIP("src/packages/TransferEstimate.h bulunamadı (henüz yazılmamış); ETA doğrulaması atlandı");
#endif
    }

    // (d) Güncellemeler
    void d1_systemUpdates()
    {
        SystemUpdateModel model;
        model.refresh();
        QVERIFY(waitFor([&]() { return !model.loading(); }, 10 * 60 * 1000));
        QVERIFY2(model.error().isEmpty(), qPrintable("güncelleme hatası: " + model.error()));
        QVERIFY(model.checked());
        qInfo() << "d1 bekleyen güncelleme sayısı:" << model.updateCount();
        QCOMPARE(model.rowCount(), model.updateCount());
        if (model.updateCount() == 0)
            QSKIP("taze konteynerde bekleyen güncelleme yok; yapı doğrulaması yapılamadı");
        // Kurulu sürümler rpm -qa ile eşzamansız doldurulur (loading=false'tan
        // sonra, dataChanged ile); bu bilinçli tasarım: bekle.
        QVERIFY2(waitFor([&]() {
                     return !model.data(model.index(0), SystemUpdateModel::InstalledVersionRole).toString().isEmpty();
                 }, 60000), "kurulu (eski) sürümler hiç dolmadı");
        const int n = std::min(model.rowCount(), 25);
        for (int i = 0; i < n; ++i) {
            const QModelIndex ix = model.index(i);
            const QString name = model.data(ix, SystemUpdateModel::NameRole).toString();
            QVERIFY2(!name.isEmpty(), "paket adı boş");
            QVERIFY2(!model.data(ix, SystemUpdateModel::VersionRole).toString().isEmpty(),
                     qPrintable(name + ": yeni sürüm boş"));
            QVERIFY2(!model.data(ix, SystemUpdateModel::InstalledVersionRole).toString().isEmpty(),
                     qPrintable(name + ": kurulu (eski) sürüm boş"));
            QVERIFY2(!model.data(ix, SystemUpdateModel::RepositoryRole).toString().isEmpty(),
                     qPrintable(name + ": depo boş"));
            QVERIFY2(!model.data(ix, SystemUpdateModel::ArchitectureRole).toString().isEmpty(),
                     qPrintable(name + ": mimari boş"));
        }
    }

    // (f0) Eşzamansız AppStream yüklemesi sürerken model yok edilince çökmemeli.
    void f0_modelsDestroyedDuringAsyncLoadDoNotCrash()
    {
#ifndef RO_STORE_HAS_APPSTREAM
        QSKIP("AppStreamQt olmadan derlendi");
#else
        for (int round = 0; round < 3; ++round) {
            auto *installed = new InstalledRpmModel();
            auto *catalog = new FedoraPackageModel();
            QTest::qWait(round * 40);      // yüklemenin farklı evrelerinde yok et
            delete installed;
            delete catalog;
        }
        // Gecikmiş loadFinished/GLib geri çağrıları serbest bırakılmış nesneye
        // gitseydi burada çökerdi; olay döngüsünü çalıştırarak bekle.
        // Yükleme sürerken koparılan havuzlar bitince kendilerini silmeli; bitmiş havuzlar
        // koparılıp sızdırılmamalı (izlenen canlı havuz sayısı sıfıra inmeli).
        QVERIFY2(waitFor([]() { return AppStreamPoolGuard::livePoolCount() == 0; }, 120000),
                 qPrintable(QStringLiteral("havuz sızıntısı: %1 canlı Pool")
                                .arg(AppStreamPoolGuard::livePoolCount())));
        // Yüklemenin BİTMESİNİ bekledikten sonra yok edilen modelde de sızıntı olmamalı.
        {
            auto *late = new FedoraPackageModel();
            QTest::qWait(15000);
            delete late;
            QVERIFY2(waitFor([]() { return AppStreamPoolGuard::livePoolCount() == 0; }, 120000),
                     qPrintable(QStringLiteral("geç yok etmede sızıntı: %1").arg(AppStreamPoolGuard::livePoolCount())));
        }
#endif
    }

    // (f) Katalog: AppStream kategori / ikon
    void f1_catalogCategoriesAndIcons()
    {
#ifndef RO_STORE_HAS_APPSTREAM
        QSKIP("AppStreamQt olmadan derlendi");
#else
        FedoraPackageModel model;
        // AppStream havuzu eşzamansız yüklenir; kategoriler dolunca hazır.
        const bool cats = waitFor([&]() { return model.categories().size() > 1; }, 5 * 60 * 1000);
        QVERIFY2(cats, "AppStream kategorileri yüklenmedi (appstream-data/katalog yok mu?)");
        qInfo() << "f1 kategoriler:" << model.categories().size() << model.categories().mid(0, 12);
        model.search(QString());
        QVERIFY(waitFor([&]() { return !model.loading() && model.rowCount() > 0; }, 10 * 60 * 1000));
        QVERIFY2(model.error().isEmpty(), qPrintable(model.error()));
        int withCategory = 0, withIcon = 0, withAppStream = 0;
        // loadMore ile birkaç sayfa gez.
        for (int page = 0; page < 6 && model.hasMore(); ++page) {
            model.loadMore();
            QTest::qWait(50);
        }
        const int rows = model.rowCount();
        for (int i = 0; i < rows; ++i) {
            const QModelIndex ix = model.index(i);
            if (model.data(ix, FedoraPackageModel::HasAppStreamRole).toBool()) ++withAppStream;
            if (!model.data(ix, FedoraPackageModel::AppCategoryRole).toString().isEmpty()) ++withCategory;
            if (!model.data(ix, FedoraPackageModel::AppIconUrlRole).toString().isEmpty()) ++withIcon;
        }
        qInfo() << "f1 satır:" << rows << "toplam sonuç:" << model.totalResults()
                << "AppStream'li:" << withAppStream << "kategorili:" << withCategory << "ikonlu:" << withIcon;
        const int N = envOr("E2E_MIN_APPS", QStringLiteral("20")).toInt();
        QVERIFY2(withAppStream >= N, qPrintable(QStringLiteral("AppStream'li uygulama %1 < %2").arg(withAppStream).arg(N)));
        QVERIFY2(withCategory >= N, qPrintable(QStringLiteral("kategorili uygulama %1 < %2").arg(withCategory).arg(N)));
        QVERIFY2(withIcon >= 1, "hiçbir uygulama için ikon alınamadı");
        // Kategori süzgeci çalışıyor mu?
        const QString cat = model.categories().value(1);
        model.setCategoryFilter(cat);
        QVERIFY(model.rowCount() > 0 || model.totalResults() > 0);
#endif
    }

    // (g) Hata yolları: var olmayan paket
    void g1_unknownPackageFailsCleanly()
    {
        const QString bogus = QStringLiteral("ro-store-yok-boyle-bir-paket-xyz");
        QSignalSpy resolved(m_mgr, &PackageTransactionManager::transactionResolved);
        Run r = runTransaction(PackageTransaction::Operation::Install, bogus, false);
        logRun("g1 var olmayan paket", r);
        QVERIFY(r.tx);
        QVERIFY2(r.tx->isFinished(), "işlem sonlanmadı (askıda kaldı)");
        // Ya Failed ya da (çözümleme boş döndüyse) Ready olmamalı.
        QCOMPARE(r.tx->state(), PackageTransaction::State::Failed);
        QVERIFY2(!r.tx->errorMessage().trimmed().isEmpty(), "hata iletisi boş");
        qInfo().noquote() << "g1 hata iletisi:" << r.tx->errorMessage();
        QVERIFY2(resolved.isEmpty(), "var olmayan paket için transactionResolved yayıldı");
        QVERIFY2(!rpmInstalled(bogus), "kurulmaması gereken paket kurulu");
        // Yönetici sonraki işleme hazır mı?
        QVERIFY(!m_mgr->outcomeUncertain());
        QVERIFY(!m_mgr->busy());
    }

    void g2_removeNotInstalledReportsClearError()
    {
        // Kurulu olmayan paketin kaldırılması "başarılı" boş plan (Ready/Finished)
        // gibi görünmemeli: anlamlı bir hata ile Failed olmalı, yürütülecek plan yok.
        const QString bogus = QStringLiteral("ro-store-yok-boyle-bir-paket-xyz");
        QSignalSpy resolved(m_mgr, &PackageTransactionManager::transactionResolved);
        Run r = runTransaction(PackageTransaction::Operation::Remove, bogus, false);
        logRun("g2 kurulu olmayanı kaldır", r);
        QVERIFY(r.tx);
        QVERIFY2(r.tx->isFinished(), "işlem sonlanmadı (askıda kaldı)");
        QVERIFY2(r.tx->state() != PackageTransaction::State::Ready, "boş plan Ready olarak sunuldu");
        QCOMPARE(r.tx->state(), PackageTransaction::State::Failed);
        QVERIFY2(!r.tx->errorMessage().trimmed().isEmpty(), "hata iletisi boş");
        QVERIFY2(r.tx->errorMessage().contains(QStringLiteral("kurulu değil")),
                 qPrintable("hata iletisi anlamlı değil: " + r.tx->errorMessage()));
        QVERIFY2(resolved.isEmpty(), "transactionResolved yayıldı");
        QVERIFY(!m_mgr->busy());
        QVERIFY(!m_mgr->outcomeUncertain());
    }

    // (b0) Gerçek, değiştirilmemiş flatpak ile Flathub ekleme. flatpak, boş
    // seçenek sütununda sondaki sekmeyi yazmadığı için ayrıştırıcı kaynağı
    // düşürür ve işlem sonucu "belirsiz" kalır (Ro-Store hatası).
    void b0_addFlathubWithRealFlatpak()
    {
        FlatpakManager fm;
        fm.setTransactionManager(m_mgr);
        fm.refresh();
        QVERIFY(waitFor([&]() { return flatpakIdle(fm); }, 120000));
        fm.addFlathubUser();
        QVERIFY2(fm.busy(), qPrintable("Flathub ekleme başlamadı: " + fm.message()));
        QVERIFY2(waitFor([&]() { return flatpakIdle(fm); }, 180000), "Flathub ekleme sonlanmadı");
        const auto remotes = run(QStringLiteral("flatpak"), {QStringLiteral("--user"), QStringLiteral("remotes")});
        QVERIFY2(remotes.out.contains(QStringLiteral("flathub")), qPrintable("flatpak flathub'ı görmüyor: " + remotes.out));
        const bool recognised = fm.hasRemote(QStringLiteral("user"), QStringLiteral("flathub")) && !fm.outcomeUnknown();
        const QString why = QStringLiteral("flatpak flathub'ı listeliyor ama FlatpakManager tanımıyor "
                                           "(hasRemote=%1, outcomeUnknown=%2, durum=%3); 'flatpak remotes "
                                           "--columns=name,url,options' boş seçenekte 2 sütun yazar")
            .arg(fm.hasRemote(QStringLiteral("user"), QStringLiteral("flathub")))
            .arg(fm.outcomeUnknown()).arg(fm.operationStatus());
        qInfo().noquote() << "b0" << why;
        // Sonraki testlerin çalışabilmesi için kilidi kaldır (kullanıcı onayı yolu).
        if (fm.outcomeUnknown()) {
            fm.checkRecovery();
            waitFor([&]() { return flatpakIdle(fm); }, 60000);
            fm.acknowledgeRecovery();
            QVERIFY2(!fm.outcomeUnknown(), "kurtarma onayı kilidi kaldırmadı");
        }
        QVERIFY2(recognised, qPrintable(why));
    }

    // (b) Flatpak kurulum / kaldırma (gerçek flatpak)
    void b1_flatpakInstallRemove()
    {
        FlatpakManager fm;   // gerçek, değiştirilmemiş flatpak
        fm.setTransactionManager(m_mgr);
        QVERIFY(fm.available());
        QSignalSpy changed(&fm, &FlatpakManager::changed);
        QElapsedTimer total;
        total.start();

        fm.refresh();
        QVERIFY(waitFor([&]() { return flatpakIdle(fm); }, 120000));
        qInfo() << "b1 başlangıç kaynakları:" << fm.sources().size() << "mesaj:" << fm.message();

        if (!fm.hasRemote(QStringLiteral("user"), QStringLiteral("flathub"))) {
            fm.addFlathubUser();
            QVERIFY2(waitFor([&]() { return flatpakIdle(fm); }, 180000), "Flathub ekleme sonlanmadı");
            QVERIFY2(!fm.outcomeUnknown(), qPrintable("Flathub ekleme belirsiz: " + fm.message() + fm.operationLog()));
            fm.refresh();
            QVERIFY(waitFor([&]() { return flatpakIdle(fm); }, 120000));
        }
        QVERIFY2(fm.hasRemote(QStringLiteral("user"), QStringLiteral("flathub")),
                 qPrintable("flathub uzak deposu eklenemedi: " + fm.message()));
        QVERIFY(fm.isRemoteEnabled(QStringLiteral("user"), QStringLiteral("flathub")));
        const auto remoteCheck = run(QStringLiteral("flatpak"), {QStringLiteral("--user"), QStringLiteral("remotes")});
        QVERIFY2(remoteCheck.out.contains(QStringLiteral("flathub")), qPrintable(remoteCheck.out));
        qInfo() << "b1 Flathub eklendi, süre ms:" << total.elapsed();

        QElapsedTimer cat;
        cat.start();
        fm.loadCatalog(QStringLiteral("user"), QStringLiteral("flathub"));
        QVERIFY(waitFor([&]() { return !fm.loading(); }, 10 * 60 * 1000));
        qInfo() << "b1 katalog:" << fm.catalog().size() << "uygulama, süre ms:" << cat.elapsed();
        QVERIFY2(fm.catalog().size() > 100, "Flathub kataloğu boş/şüpheli");
        QVERIFY2(fm.isCatalogApp(QStringLiteral("user"), QStringLiteral("flathub"), m_flatpakApp),
                 qPrintable(m_flatpakApp + " Flathub kataloğunda yok"));

        // Kurulum
        QVector<int> progress;
        QVector<qint64> times;
        QElapsedTimer inst;
        inst.start();
        const int revBefore = fm.inventoryRevision();
        Q_UNUSED(revBefore)
        connect(&fm, &FlatpakManager::changed, &fm, [&]() {
            if (fm.busy() && fm.operationName().startsWith(QStringLiteral("install"))) {
                progress << fm.operationProgress();
                times << inst.elapsed();
            }
        });
        fm.install(QStringLiteral("user"), QStringLiteral("flathub"), m_flatpakApp);
        QVERIFY2(fm.busy(), qPrintable("kurulum başlamadı: " + fm.message()));
        QVERIFY2(fm.busy() || fm.verifying(), "kurulum başlamadı");
        QVERIFY2(waitFor([&]() { return flatpakIdle(fm); }, 40 * 60 * 1000, 100), "Flatpak kurulumu zaman aşımı");
        qInfo() << "b1 kurulum süresi ms:" << inst.elapsed() << "ilerleme örneği:" << progress.size()
                << "mesaj:" << fm.message();
        QVERIFY2(!fm.outcomeUnknown(), qPrintable("kurulum sonucu belirsiz: " + fm.message() + "\n" + fm.operationLog()));
        QVERIFY2(fm.operationStatus() != QStringLiteral("Çalışıyor"), qPrintable(fm.operationStatus()));
        qInfo().noquote() << "b1 durum:" << fm.operationStatus() << "| aşama:" << fm.operationStage();
        qInfo().noquote() << "b1 işlem günlüğü (son 600):" << fm.operationLog().right(600);
        // İlerleme tekdüze
        int last = -1;
        int maxP = 0;
        for (int p : std::as_const(progress)) {
            QVERIFY2(p >= last, qPrintable(QStringLiteral("operationProgress geriledi %1 -> %2").arg(last).arg(p)));
            last = p;
            maxP = std::max(maxP, p);
        }
        qInfo() << "b1 azami operationProgress (kurulum sürerken):" << maxP
                << "son operationProgress:" << fm.operationProgress() << "progressAvailable:" << fm.progressAvailable();
        const auto du = run(QStringLiteral("du"), {QStringLiteral("-sm"), QDir::homePath() + QStringLiteral("/.local/share/flatpak")});
        qInfo().noquote() << "b1 diske yazılan Flatpak verisi (MiB):" << du.out.split('\t').value(0);
        // Bitince ilerleme %100 ve kullanılabilir olmalı (zorunlu).
        QCOMPARE(fm.operationProgress(), 100);
        QVERIFY(fm.progressAvailable());
        // Kurulum SÜRERKEN gerçek ilerleme: 0'ın üstüne çıkmalı, birden çok farklı
        // değer görülmeli, tekdüze olmalı (yukarıda doğrulandı) ve bitişten önce 100'e varmamalı.
        QSet<int> distinct(progress.cbegin(), progress.cend());
        QVERIFY2(maxP > 0, qPrintable(QStringLiteral("operationProgress kurulum sürerken hiç 0'ın üstüne çıkmadı (%1 örnek)").arg(progress.size())));
        QVERIFY2(distinct.size() >= 3, qPrintable(QStringLiteral("operationProgress yalnız %1 farklı değer aldı").arg(distinct.size())));
        QVERIFY2(maxP <= 99, "operationProgress doğrulamadan önce 100'e ulaştı");
        // Doğrulama
        const auto list = run(QStringLiteral("flatpak"), {QStringLiteral("--user"), QStringLiteral("list"),
                                                         QStringLiteral("--app"), QStringLiteral("--columns=application")});
        QVERIFY2(list.out.contains(m_flatpakApp), qPrintable("flatpak list uygulamayı görmüyor:\n" + list.out));
        fm.refresh();
        QVERIFY(waitFor([&]() { return flatpakIdle(fm); }, 120000));
        QVERIFY2(fm.isInstalled(QStringLiteral("user"), m_flatpakApp), "FlatpakManager.isInstalled false");

        // Kaldırma
        fm.uninstall(QStringLiteral("user"), m_flatpakApp);
        QVERIFY2(fm.busy(), qPrintable("kaldırma başlamadı: " + fm.message()));
        QVERIFY(waitFor([&]() { return flatpakIdle(fm); }, 10 * 60 * 1000, 100));
        QVERIFY2(!fm.outcomeUnknown(), qPrintable("kaldırma sonucu belirsiz: " + fm.message()));
        const auto list2 = run(QStringLiteral("flatpak"), {QStringLiteral("--user"), QStringLiteral("list"),
                                                          QStringLiteral("--app"), QStringLiteral("--columns=application")});
        QVERIFY2(!list2.out.contains(m_flatpakApp), qPrintable("kaldırılan uygulama hâlâ listede:\n" + list2.out));
    }

    // (b2) Discover devri: gerçek flatpak ile tek uygulama güncelleme, "tümünü güncelle"
    // zinciri (güncelleme + kullanılmayan runtime temizliği) ve .flatpakref ile kurulum.
    // Güncelleme yaratmak için uygulama bir önceki commit'e indirilir.
    void b2_flatpakUpdateAndRef()
    {
        FlatpakManager fm;
        fm.setTransactionManager(m_mgr);
        fm.refresh();
        QVERIFY(waitFor([&]() { return flatpakIdle(fm); }, 120000));
        if (!fm.hasRemote(QStringLiteral("user"), QStringLiteral("flathub"))) {
            fm.addFlathubUser();
            QVERIFY(waitFor([&]() { return flatpakIdle(fm); }, 180000));
            QVERIFY2(!fm.outcomeUnknown(), qPrintable(fm.message()));
        }

        // .flatpakref ile kurulum (dosya Flathub'dan; onaylanan yerel kopyadan kurulur).
        const QString refPath = QDir::temp().filePath(m_flatpakApp + QStringLiteral(".flatpakref"));
        const auto dl = run(QStringLiteral("curl"), {QStringLiteral("-fsSL"), QStringLiteral("-o"), refPath,
            QStringLiteral("https://dl.flathub.org/repo/appstream/") + m_flatpakApp + QStringLiteral(".flatpakref")});
        QVERIFY2(dl.code == 0, qPrintable(dl.out));
        QSignalSpy inspected(&fm, &FlatpakManager::descriptorInspected);
        fm.inspectDescriptor(refPath);
        QVERIFY(waitFor([&]() { return inspected.count() > 0; }, 30000));
        const QVariantMap info = inspected.first().first().toMap();
        QVERIFY2(info.value(QStringLiteral("ok")).toBool(), qPrintable(info.value(QStringLiteral("error")).toString()));
        QCOMPARE(info.value(QStringLiteral("name")).toString(), m_flatpakApp);
        QVERIFY(info.value(QStringLiteral("isFlathub")).toBool());
        fm.applyInspected();
        QVERIFY2(fm.busy(), qPrintable("ref kurulumu başlamadı: " + fm.message()));
        QVERIFY2(waitFor([&]() { return flatpakIdle(fm); }, 40 * 60 * 1000, 200), "ref kurulumu zaman aşımı");
        QVERIFY2(!fm.outcomeUnknown(), qPrintable("ref kurulumu belirsiz: " + fm.message() + "\n" + fm.operationLog()));
        QVERIFY(fm.isInstalled(QStringLiteral("user"), m_flatpakApp));

        // Bir önceki commit'e indir → güncelleme oluşsun.
        const auto log = run(QStringLiteral("flatpak"), {QStringLiteral("--user"), QStringLiteral("remote-info"),
            QStringLiteral("--log"), QStringLiteral("flathub"), m_flatpakApp}, 120000);
        QStringList commits;
        for (const QString &line : log.out.split(QLatin1Char('\n'))) {
            const QString t = line.trimmed();
            if (t.startsWith(QStringLiteral("Commit:")))
                commits << t.section(QLatin1Char(':'), 1).trimmed();
        }
        if (commits.size() < 2)
            QSKIP("Flathub'da önceki commit yok; güncelleme yaratılamadı");
        auto downgrade = [&]() {
            const auto r = run(QStringLiteral("flatpak"), {QStringLiteral("--user"), QStringLiteral("update"),
                QStringLiteral("-y"), QStringLiteral("--noninteractive"), QStringLiteral("--commit=") + commits.at(1),
                m_flatpakApp}, 30 * 60 * 1000);
            QVERIFY2(r.code == 0, qPrintable(r.out));
            fm.refresh();
            QVERIFY(waitFor([&]() { return flatpakIdle(fm); }, 180000));
            QVERIFY2(fm.hasUpdate(QStringLiteral("user"), m_flatpakApp), "indirmeden sonra güncelleme görünmüyor");
        };

        downgrade();
        fm.update(QStringLiteral("user"), m_flatpakApp);
        QVERIFY2(fm.busy(), qPrintable("güncelleme başlamadı: " + fm.message()));
        QVERIFY2(waitFor([&]() { return flatpakIdle(fm); }, 30 * 60 * 1000, 200), "güncelleme zaman aşımı");
        QVERIFY2(!fm.outcomeUnknown(), qPrintable("güncelleme belirsiz: " + fm.message() + "\n" + fm.operationLog()));
        QVERIFY(!fm.hasUpdate(QStringLiteral("user"), m_flatpakApp));

        downgrade();
        fm.updateAll();
        QVERIFY2(fm.updatingAll(), qPrintable("toplu güncelleme başlamadı: " + fm.message()));
        QVERIFY2(waitFor([&]() { return flatpakIdle(fm) && !fm.updatingAll(); }, 40 * 60 * 1000, 200),
                 "toplu güncelleme zaman aşımı");
        QVERIFY2(!fm.outcomeUnknown(), qPrintable("toplu güncelleme belirsiz: " + fm.message() + "\n" + fm.operationLog()));
        QVERIFY(!fm.hasUpdate(QStringLiteral("user"), m_flatpakApp));
        qInfo().noquote() << "b2 işlem günlüğü (son 400):" << fm.operationLog().right(400);

        fm.uninstall(QStringLiteral("user"), m_flatpakApp);
        QVERIFY(waitFor([&]() { return flatpakIdle(fm); }, 10 * 60 * 1000, 200));
        QVERIFY2(!fm.outcomeUnknown(), qPrintable(fm.message()));
    }

    // (e, devam) Flatpak geçmişi
    void e2_flatpakHistory()
    {
        SoftwareHistoryModel history;
        history.refresh();
        QVERIFY(waitFor([&]() { return !history.loading(); }, 120000));
        qInfo() << "e2 geçmiş hatası:" << history.error() << "flatpak kayıtları:" << history.flatpakHistory().size();
        QVERIFY2(history.error().isEmpty(), qPrintable("SoftwareHistoryModel hata bildirdi: " + history.error()));
        bool found = false;
        for (const QVariant &v : history.flatpakHistory())
            if (v.toMap().value(QStringLiteral("application")).toString().contains(m_flatpakApp))
                found = true;
        QVERIFY2(found, "flatpak geçmişinde kurulan uygulama yok");
    }
};

QTEST_GUILESS_MAIN(RoStoreOnlineE2E)
#include "test_online.moc"
