#include <QtTest>

#include "packages/TransferEstimate.h"

using namespace TransferEstimate;

class TransferEstimateTest : public QObject
{
    Q_OBJECT

private slots:
    void trackerNeedsTwoSamples()
    {
        Tracker tracker;
        QCOMPARE(tracker.bytesPerSecond(), 0.0);
        tracker.addSample(0, 0);
        QCOMPARE(tracker.bytesPerSecond(), 0.0);
        tracker.addSample(2000, 4 * 1024 * 1024);
        QCOMPARE(tracker.bytesPerSecond(), 2.0 * 1024 * 1024);
    }

    void trackerDropsOldSamples()
    {
        Tracker tracker(4000);
        tracker.addSample(0, 0);
        tracker.addSample(1000, 100 * 1024 * 1024);   // eski, hızlı kısım
        tracker.addSample(10000, 101 * 1024 * 1024);
        tracker.addSample(12000, 103 * 1024 * 1024);
        // Pencere (4 sn) içinde 10 sn -> 12 sn arası kalır: 2 MB / 2 sn.
        QCOMPARE(tracker.bytesPerSecond(), 1024.0 * 1024);
    }

    void trackerResetsWhenCounterGoesBack()
    {
        Tracker tracker;
        tracker.addSample(0, 0);
        tracker.addSample(1000, 5000);
        tracker.addSample(2000, 100);   // yeni indirme
        QCOMPARE(tracker.sampleCount(), 1);
        QCOMPARE(tracker.bytesPerSecond(), 0.0);
    }

    void etaCases()
    {
        QCOMPARE(etaSeconds(0, 0, 1000.0), qint64(-1));       // toplam bilinmiyor
        QCOMPARE(etaSeconds(10, 100, 0.0), qint64(-1));       // hız 0
        QCOMPARE(etaSeconds(100, 100, 0.0), qint64(0));       // bitti
        QCOMPARE(etaSeconds(0, 1000, 100.0), qint64(10));
        QCOMPARE(etaSeconds(0, 1001, 100.0), qint64(11));     // yukarı yuvarla
    }

    void etaFormatting()
    {
        QCOMPARE(formatEta(-1), QStringLiteral("hesaplanıyor"));
        QCOMPARE(formatEta(0), QStringLiteral("0 sn"));
        QCOMPARE(formatEta(8), QStringLiteral("8 sn"));
        QCOMPARE(formatEta(65), QStringLiteral("1 dk 05 sn"));
        QCOMPARE(formatEta(600), QStringLiteral("10 dk 00 sn"));
        QCOMPARE(formatEta(3900), QStringLiteral("1 sa 05 dk"));
    }

    void speedFormatting()
    {
        QCOMPARE(formatSpeed(0.0), QString());
        QCOMPARE(formatSpeed(3.4 * 1024 * 1024), QStringLiteral("3,4 MB/sn"));
        QCOMPARE(formatSpeed(512.0 * 1024), QStringLiteral("512 KB/sn"));
    }

    void sizeFormatting()
    {
        const qulonglong mib = 1024ull * 1024;
        QCOMPARE(formatSizePair(412 * mib + mib / 2, 900 * mib),
                 QStringLiteral("412,5 / 900,0 MB"));
        QCOMPARE(formatSizePair(mib, 3ull * 1024 * mib),
                 QStringLiteral("0,0 / 3,0 GB"));
        QCOMPARE(formatSizePair(5 * mib, 0), QStringLiteral("5,0 MB"));
    }
};

QTEST_APPLESS_MAIN(TransferEstimateTest)
#include "test_transfer_estimate.moc"
