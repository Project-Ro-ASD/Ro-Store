// Ağsız (podman --network=none) koşu: hata yollarının düzgün raporlanması.
// Ro-Store ağ yokken çökmemeli, sonsuza dek takılmamalı, anlamlı hata vermeli.

#include "E2eCommon.h"

#include "FedoraPackageModel.h"
#include "SystemUpdateModel.h"
#include "flatpak/FlatpakManager.h"
#include "packages/PackageTransaction.h"
#include "packages/PackageTransactionManager.h"

#include <QtDBus/QDBusMetaType>

using namespace e2e;

namespace { constexpr int kTimeoutMs = 6 * 60 * 1000; }

class RoStoreOfflineE2E : public QObject
{
    Q_OBJECT
private slots:
    void initTestCase()
    {
        // main.cpp bunu uygulama açılışında yapar; arka uç sınıfları ona dayanır.
        qDBusRegisterMetaType<QMap<QString, QString>>();
        // Gerçekten ağsız olduğunu doğrula (deneme geçersiz kılar).
        const auto r = run(QStringLiteral("getent"), {QStringLiteral("hosts"), QStringLiteral("fedoraproject.org")}, 15000);
        QVERIFY2(r.code != 0, "ağ erişilebilir görünüyor; bu koşu --network=none ile çalışmalı");
    }

    void h1_rpmInstallReportsError()
    {
        PackageTransactionManager mgr;
        QElapsedTimer t;
        t.start();
        auto *tx = qobject_cast<PackageTransaction *>(mgr.enqueueInstall(QStringLiteral("tree"), QString()));
        QVERIFY(tx);
        const bool done = waitFor([tx]() { return tx->isFinished() || tx->state() == PackageTransaction::State::Ready; }, kTimeoutMs);
        qInfo().noquote() << "h1 süre ms:" << t.elapsed() << "durum:" << int(tx->state())
                          << "hata:" << tx->errorMessage().left(300);
        QVERIFY2(done, "ağsız çözümleme zaman aşımı sınırı içinde sonlanmadı (takıldı)");
        QCOMPARE(tx->state(), PackageTransaction::State::Failed);
        QVERIFY2(!tx->errorMessage().trimmed().isEmpty(), "hata iletisi boş");
        QVERIFY(waitFor([&]() { return !mgr.busy(); }, 30000));
        QVERIFY(!mgr.outcomeUncertain());
        QVERIFY2(run(QStringLiteral("rpm"), {QStringLiteral("-q"), QStringLiteral("tree")}).code != 0, "paket kurulmuş olmamalı");
    }

    void h2_systemUpdatesReportError()
    {
        SystemUpdateModel model;
        QElapsedTimer t;
        t.start();
        model.refresh();
        QVERIFY2(waitFor([&]() { return !model.loading(); }, kTimeoutMs), "güncelleme sorgusu takıldı");
        qInfo().noquote() << "h2 süre ms:" << t.elapsed() << "hata:" << model.error() << "sayı:" << model.updateCount();
        QVERIFY2(!model.error().isEmpty(), "ağsız güncelleme sorgusu hata bildirmedi");
    }

    void h3_catalogReportsError()
    {
        FedoraPackageModel &model = *new FedoraPackageModel();   // AppStream havuzu yarışı: sızdırılır
        QElapsedTimer t;
        t.start();
        model.search(QStringLiteral("htop"));
        QVERIFY2(waitFor([&]() { return !model.loading(); }, kTimeoutMs), "katalog sorgusu takıldı");
        qInfo().noquote() << "h3 süre ms:" << t.elapsed() << "hata:" << model.error() << "satır:" << model.rowCount();
        QVERIFY2(!model.error().isEmpty() || model.rowCount() == 0, "ağsız sorgu sessizce sahte sonuç verdi");
    }

    void h4_flatpakAddRemoteReportsError()
    {
        PackageTransactionManager mgr;
        FlatpakManager fm;
        fm.setTransactionManager(&mgr);
        fm.refresh();
        QVERIFY(waitFor([&]() { return !fm.loading() && !fm.busy(); }, 3 * 60 * 1000));
        QElapsedTimer t;
        t.start();
        fm.addFlathubUser();
        QVERIFY2(waitFor([&]() { return !fm.busy(); }, kTimeoutMs, 100), "Flathub ekleme ağsız takıldı");
        qInfo().noquote() << "h4 süre ms:" << t.elapsed() << "durum:" << fm.operationStatus()
                          << "mesaj:" << fm.message() << "belirsiz:" << fm.outcomeUnknown();
        fm.refresh();
        QVERIFY(waitFor([&]() { return !fm.loading() && !fm.busy(); }, 3 * 60 * 1000));
        QVERIFY2(!fm.hasRemote(QStringLiteral("user"), QStringLiteral("flathub")),
                 "ağsızken flathub eklenmiş görünüyor");
        QVERIFY2(!fm.message().trimmed().isEmpty(), "kullanıcıya mesaj yok");
    }
};

QTEST_GUILESS_MAIN(RoStoreOfflineE2E)
#include "test_offline.moc"
