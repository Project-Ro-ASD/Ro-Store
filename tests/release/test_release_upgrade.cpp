#include "ReleaseUpgradePolicy.h"

#include <QtTest>

using namespace ReleaseUpgradePolicy;

class ReleaseUpgradeTest : public QObject {
    Q_OBJECT
private slots:
    void nextReleaseIsTheFollowingFedora()
    {
        QCOMPARE(nextRelease(QStringLiteral("44")), QStringLiteral("45"));
        QCOMPARE(nextRelease(QStringLiteral("45")), QStringLiteral("46"));
        QVERIFY(nextRelease(QString()).isEmpty());
        QVERIFY(nextRelease(QStringLiteral("rawhide")).isEmpty());
        QVERIFY(nextRelease(QStringLiteral("44.1")).isEmpty());
        QVERIFY(nextRelease(QStringLiteral("999")).isEmpty());
    }

    void removingCoreOrRoAsdPackagesIsRefused()
    {
        for (const char *name : {"dnf5", "systemd", "kernel-core", "plasma-workspace",
                                 "plasma-login-manager", "ro-store", "ro-asd-repos",
                                 "ro-asd-keyring", "ro-asd-release"})
            QVERIFY2(isProtectedPackage(QString::fromLatin1(name)), name);
        for (const char *name : {"dolphin-devel", "libfoo-compat", "python3-oldmodule"})
            QVERIFY2(!isProtectedPackage(QString::fromLatin1(name)), name);
    }

    void onlyKnownActionsAreAccepted()
    {
        for (const char *action : {"Install", "Upgrade", "Downgrade", "Reinstall", "Remove",
                                   "Replaced", "Reason Change"})
            QVERIFY2(isKnownAction(QString::fromLatin1(action)), action);
        QVERIFY(!isKnownAction(QStringLiteral("Enable")));
        QVERIFY(!isKnownAction(QString()));
    }

    void userSeesRoAsdNamesNotFedoraNumbers()
    {
        const QString name = QStringLiteral("Ro-ASD");
        QCOMPARE(productLabel(name, QStringLiteral("44"), QStringLiteral("44"), QStringLiteral("45")),
                 QStringLiteral("Ro-ASD 45"));
        // An own numbering with a fixed offset from the Fedora base carries over.
        QCOMPARE(productLabel(name, QStringLiteral("2"), QStringLiteral("44"), QStringLiteral("45")),
                 QStringLiteral("Ro-ASD 3"));
        // Without release metadata or with a non-numeric product version: the name alone.
        QCOMPARE(productLabel(QString(), QString(), QString(), QStringLiteral("45")),
                 QStringLiteral("Ro-ASD"));
        QCOMPARE(productLabel(name, QStringLiteral("v2"), QStringLiteral("44"), QStringLiteral("45")),
                 QStringLiteral("Ro-ASD"));
        QCOMPARE(productLabel(name, QStringLiteral("44"), QStringLiteral("44"), QString()),
                 QStringLiteral("Ro-ASD"));
    }

    void freeSpaceKeepsTwiceThePlanAndAReserve()
    {
        const qulonglong gib = 1024ull * 1024ull * 1024ull;
        QCOMPARE(requiredFreeBytes(0), 2 * gib);
        QCOMPARE(requiredFreeBytes(3 * gib), 8 * gib);
        QCOMPARE(requiredFreeBytes(std::numeric_limits<qulonglong>::max()),
                 std::numeric_limits<qulonglong>::max());
    }
};

QTEST_GUILESS_MAIN(ReleaseUpgradeTest)
#include "test_release_upgrade.moc"
