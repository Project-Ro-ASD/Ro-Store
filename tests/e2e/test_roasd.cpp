// Ro-ASD deposu (ro-asd-beta, skip_if_unavailable=0, repo_gpgcheck=1) etkinken
// dnf5daemon davranışı. Ayrı konteynerde, run.sh'nin "ro-asd-beta tanılama
// aşaması" tarafından iki kez çalıştırılır:
//   E2E_RO_ASD_CASE=nokey : depo açık, /etc/pki/rpm-gpg/*ro-asd dosyaları YOK
//   E2E_RO_ASD_CASE=key   : depo açık, anahtar dosyaları VAR
//
// Bulgu (kök neden Ro-Store'da DEĞİL, paketleme/altyapıda): gpgkey=file://...
// dosyaları yoksa dnf5daemon her işlemde "Cannot load repositories." verir;
// anahtar dosyaları varsa daemon anahtarı kendisi içe aktarır
// ("Imported OpenPGP key ... for repository ro-asd-beta") ve her şey çalışır.
// Anahtar dosyalarını ro-asd-repos paketi (ve Ro-Store'un depo yardımcısı
// yükü) sağlamalıdır. Ayrıca beta ve stable kanal anlık görüntülerinde
// store/catalog.json 404 verir (yalnız dev'de var): Ro-Store kataloğu için
// altyapının yayımlaması gerekir.

#include "E2eCommon.h"

#include "packages/PackageTransaction.h"
#include "packages/PackageTransactionManager.h"

using namespace e2e;

class RoStoreRoAsdE2E : public QObject
{
    Q_OBJECT
private:
    // Var olmayan bir paketi çözümlemeyi dener; sonlanan işlemi döndürür.
    static PackageTransaction *resolveBogus(PackageTransactionManager &mgr)
    {
        auto *tx = qobject_cast<PackageTransaction *>(
            mgr.enqueueInstall(QStringLiteral("ro-store-yok-boyle-bir-paket-xyz"), QString()));
        if (!tx)
            return nullptr;
        waitFor([tx]() { return tx->isFinished() || tx->state() == PackageTransaction::State::Ready; },
                10 * 60 * 1000);
        waitFor([&mgr]() { return !mgr.activeTransaction(); }, 60000);
        return tx;
    }

private slots:
    void i1_roAsdBetaWithoutKeyIsReportedClearly()
    {
        if (qEnvironmentVariable("E2E_RO_ASD_CASE") != QStringLiteral("nokey"))
            QSKIP("yalnız run.sh ro-asd aşamasında (E2E_RO_ASD_CASE=nokey) çalışır");
        QVERIFY2(!QFileInfo::exists(QStringLiteral("/etc/pki/rpm-gpg/RPM-GPG-KEY-ro-asd")), "anahtar dosyası var");
        PackageTransactionManager mgr;
        PackageTransaction *tx = resolveBogus(mgr);
        QVERIFY(tx);
        qInfo().noquote() << "i1 hata iletisi:" << tx->errorMessage();
        // Belgelenen altyapı davranışı: dnf5daemon depoyu yükleyemez.
        QCOMPARE(tx->state(), PackageTransaction::State::Failed);
        QVERIFY2(tx->errorMessage().contains(QStringLiteral("Cannot load repositories")),
                 qPrintable(tx->errorMessage()));
        // Ro-Store'un sorumluluğu: çökmeden, anlaşılır yönlendirmeyle bildirmek.
        QVERIFY2(tx->errorMessage().contains(QStringLiteral("ro-asd-repos")),
                 "hata iletisi kullanıcıyı yönlendirmiyor");
        QVERIFY(!mgr.busy());
        QVERIFY(!mgr.outcomeUncertain());
    }

    void i2_roAsdBetaWithKeyWorks()
    {
        if (qEnvironmentVariable("E2E_RO_ASD_CASE") != QStringLiteral("key"))
            QSKIP("yalnız run.sh ro-asd aşamasında (E2E_RO_ASD_CASE=key) çalışır");
        QVERIFY2(QFileInfo::exists(QStringLiteral("/etc/pki/rpm-gpg/RPM-GPG-KEY-ro-asd")), "anahtar dosyası yok");
        PackageTransactionManager mgr;
        PackageTransaction *tx = resolveBogus(mgr);
        QVERIFY(tx);
        qInfo().noquote() << "i2 hata iletisi:" << tx->errorMessage();
        // Depo yüklendi ve anahtar otomatik içe aktarıldı: hata yalnız "paket yok".
        QCOMPARE(tx->state(), PackageTransaction::State::Failed);
        QVERIFY2(!tx->errorMessage().contains(QStringLiteral("Cannot load repositories")),
                 qPrintable(tx->errorMessage()));
        QVERIFY2(tx->errorMessage().contains(QStringLiteral("No match")), qPrintable(tx->errorMessage()));
        const auto keys = run(QStringLiteral("rpm"), {QStringLiteral("-qa"), QStringLiteral("gpg-pubkey*")});
        qInfo().noquote() << "i2 rpmdb anahtarları:" << keys.out.simplified();
        QVERIFY(!mgr.busy());
        QVERIFY(!mgr.outcomeUncertain());
    }
};

QTEST_GUILESS_MAIN(RoStoreRoAsdE2E)
#include "test_roasd.moc"
