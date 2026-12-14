#include "sources/SourceManager.h"

#include <QFile>
#include <QTemporaryDir>
#include <QtTest>

class RepositorySettingsTest : public QObject
{
    Q_OBJECT

private slots:
    void readsAndValidatesDnfRepositoryRows()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString program = directory.filePath(QStringLiteral("dnf5-fixture"));
        QVERIFY(QFile::copy(QStringLiteral(RO_STORE_TEST_DNF_FIXTURE_PATH), program));
        QVERIFY(QFile::setPermissions(program, QFileDevice::ReadOwner | QFileDevice::WriteOwner
                                              | QFileDevice::ExeOwner));

        SourceManager manager(program, nullptr);
        manager.refreshRpmRepositories();
        QTRY_VERIFY_WITH_TIMEOUT(!manager.rpmRepositoriesLoading(), 5000);
        QCOMPARE(manager.rpmRepositories().size(), 3);

        const QVariantMap fedora = manager.rpmRepositories().at(0).toMap();
        QCOMPARE(fedora.value(QStringLiteral("id")).toString(), QStringLiteral("fedora"));
        QVERIFY(fedora.value(QStringLiteral("enabled")).toBool());
        QVERIFY(fedora.value(QStringLiteral("protected")).toBool());

        const QVariantMap thirdParty = manager.rpmRepositories().at(2).toMap();
        QCOMPARE(thirdParty.value(QStringLiteral("id")).toString(), QStringLiteral("example-third-party"));
        QVERIFY(!thirdParty.value(QStringLiteral("enabled")).toBool());
        QVERIFY(!thirdParty.value(QStringLiteral("protected")).toBool());

        manager.setRpmRepositoryEnabled(QStringLiteral("fedora"), false);
        QCOMPARE(manager.rpmRepositoriesError(), QStringLiteral("Fedora temel depoları kapatılamaz."));
        manager.setRpmRepositoryEnabled(QStringLiteral("missing"), false);
        QCOMPARE(manager.rpmRepositoriesError(), QStringLiteral("Seçilen depo listede bulunamadı; listeyi yenileyin."));
    }

    void acceptsOnlyOfficialR2BetaSource()
    {
        const QString official =
            QStringLiteral("https://packages.ro-asd.org/channels/fedora/44/beta/$basearch.txt");
        QVERIFY(SourceManager::isOfficialRoAsdBetaSource(QString(), official));
        QVERIFY(SourceManager::isOfficialRoAsdBetaSource(QString(), QStringLiteral("  ") + official));
        // ro-asd-repos 0.1.7+ follows $releasever; 0.1.5-0.1.6 stays valid on Fedora 44.
        QVERIFY(SourceManager::isOfficialRoAsdBetaSource(QString(),
            QStringLiteral("https://packages.ro-asd.org/channels/fedora/$releasever/beta/$basearch.txt")));
        QVERIFY(!SourceManager::isOfficialRoAsdBetaSource(QString(),
            QStringLiteral("https://packages.ro-asd.org/channels/fedora/45/beta/$basearch.txt")));
        QVERIFY(!SourceManager::isOfficialRoAsdBetaSource(QString(),
            QStringLiteral("https://packages.ro-asd.org/channels/fedora/$releasever/dev/$basearch.txt")));

        // Frozen legacy repository and look-alike sources are rejected.
        QVERIFY(!SourceManager::isOfficialRoAsdBetaSource(
            QStringLiteral("https://repo.ro-asd.org/rpm/fedora/44/beta/$basearch/"), QString()));
        QVERIFY(!SourceManager::isOfficialRoAsdBetaSource(
            QStringLiteral("https://example.org/ro-asd/"), official));
        QVERIFY(!SourceManager::isOfficialRoAsdBetaSource(
            QString(), QStringLiteral("https://packages.ro-asd.org/channels/fedora/44/dev/$basearch.txt")));
        QVERIFY(!SourceManager::isOfficialRoAsdBetaSource(
            QString(), QStringLiteral("http://packages.ro-asd.org/channels/fedora/44/beta/$basearch.txt")));
        QVERIFY(!SourceManager::isOfficialRoAsdBetaSource(QString(), QString()));
    }

    void bundledRepositoryMatchesOfficialBetaSource()
    {
        QFile file(QStringLiteral(RO_STORE_TEST_BUNDLED_REPO_PATH));
        QVERIFY(file.open(QIODevice::ReadOnly | QIODevice::Text));
        bool inBeta = false;
        QString baseUrl;
        QString mirrorList;
        while (!file.atEnd()) {
            const QString line = QString::fromUtf8(file.readLine()).trimmed();
            if (line.startsWith(QLatin1Char('['))) {
                inBeta = line == QStringLiteral("[ro-asd-beta]");
                continue;
            }
            if (!inBeta)
                continue;
            if (line.startsWith(QStringLiteral("baseurl=")))
                baseUrl = line.mid(8);
            else if (line.startsWith(QStringLiteral("mirrorlist=")))
                mirrorList = line.mid(11);
        }
        QVERIFY(SourceManager::isOfficialRoAsdBetaSource(baseUrl, mirrorList));
    }
};

QTEST_GUILESS_MAIN(RepositorySettingsTest)
#include "test_repository_settings.moc"
