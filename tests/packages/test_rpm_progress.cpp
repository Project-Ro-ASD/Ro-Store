#include <QtTest>

#include "packages/RpmProgress.h"

namespace {
QVariantMap item(const QString &action)
{
    return {{QStringLiteral("action"), action}};
}
}

class RpmProgressTest : public QObject
{
    Q_OBJECT

private slots:
    void installCountsOneActionPerItem()
    {
        const QVariantList plan{item("Install"), item("Install"), item("Install")};
        QCOMPARE(RpmProgress::expectedActions(plan), 3);
    }

    void upgradeWithoutReplacedEntriesCountsCleanup()
    {
        // Plan yalnız yeni sürümleri içerse bile her yükseltme iki rpm eylemidir.
        const QVariantList plan{item("Upgrade"), item("Upgrade"), item("Upgrade")};
        QCOMPARE(RpmProgress::expectedActions(plan), 6);
    }

    void upgradeWithReplacedEntriesIsNotCountedTwice()
    {
        const QVariantList plan{item("Upgrade"), item("Replaced"), item("Upgrade"), item("Replaced")};
        QCOMPARE(RpmProgress::expectedActions(plan), 4);
    }

    void reasonChangeAndRemoveAreHandled()
    {
        const QVariantList plan{item("Remove"), item("Reason Change"), item("Install")};
        QCOMPARE(RpmProgress::expectedActions(plan), 2);
    }

    // 3 paket yükseltilirken 6 eylem gelir; ilerleme tekdüze, %100'ü yalnız sonda görür.
    void upgradeProgressDoesNotStopEarlyOrExceed()
    {
        const QVariantList plan{item("Upgrade"), item("Upgrade"), item("Upgrade")};
        const int expected = RpmProgress::expectedActions(plan);
        double last = 0.0;
        for (int action = 0; action < 6; ++action) {
            for (double part : {0.0, 0.5, 1.0}) {
                const double value = RpmProgress::fraction(action, part, expected);
                QVERIFY(value >= last);
                QVERIFY(value <= 1.0);
                last = value;
            }
            if (action < 5)
                QVERIFY2(last < 1.0, "son eylemden önce %100'e ulaşıldı");
        }
        QCOMPARE(last, 1.0);
        // 5. eylem bitmeden (index 4, %100) oran 5/6'yı aşmaz.
        QVERIFY(RpmProgress::fraction(4, 1.0, expected) <= 5.0 / 6.0 + 1e-9);
    }

    // Plan eylemleri eksik saysa bile (3 öğe, 6 eylem) payda taşmaz ve erken %100 olmaz.
    void denominatorNeverBelowCompletedPlusOne()
    {
        for (int completed = 0; completed < 6; ++completed)
            QVERIFY(RpmProgress::fraction(completed, 0.9, 3) < 1.0);
    }
};

QTEST_GUILESS_MAIN(RpmProgressTest)
#include "test_rpm_progress.moc"
