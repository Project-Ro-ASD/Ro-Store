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
};

QTEST_GUILESS_MAIN(RepositorySettingsTest)
#include "test_repository_settings.moc"
