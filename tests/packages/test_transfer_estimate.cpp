#include <QtTest>
#include <algorithm>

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

    void trackerWeighsRecentSpeedOverWindowAverage()
    {
        // Düz pencere ortalaması 5 MB/sn verirdi; hız son saniyelerde 1 MB/sn'ye düştü.
        Tracker tracker;
        const quint64 mib = 1024 * 1024;
        tracker.addSample(0, 0);
        tracker.addSample(4000, 36 * mib);       // ilk evre ~9 MB/sn
        for (int t = 5000; t <= 8000; t += 1000)
            tracker.addSample(t, 36 * mib + (t - 4000) / 1000 * mib);   // sonra 1 MB/sn
        const double plain = double(39 * mib) / 8.0;                      // düz ortalama ~4,9 MB/sn
        QVERIFY(tracker.bytesPerSecond() < plain * 0.6);
        QVERIFY(tracker.bytesPerSecond() > 1.0 * mib);
    }

    void trackerIsStableWithIrregularSampleSpacing()
    {
        // Aynı sabit hız (1 MB/sn), düzensiz örnek aralıklarıyla: sonuç değişmemeli.
        Tracker tracker;
        qint64 t = 0;
        const int gaps[] = {30, 400, 90, 600, 20, 250, 700, 50, 300, 10, 800};
        for (int gap : gaps) {
            t += gap;
            tracker.addSample(t, quint64(t) * 1024);   // 1024 bayt/ms
        }
        QVERIFY(qAbs(tracker.bytesPerSecond() - 1024.0 * 1000) < 1.0);
    }

    void etaAfterWarmupIsCloseToReality()
    {
        // Isınma (düşük hız) + hızlı evre + yavaşlama izi; ETA gerçeğe makul yakın olmalı.
        struct Point { qint64 t; qulonglong bytes; };
        const Point trace[] = {
            {2750, 122880}, {3050, 196551}, {3350, 289909}, {3660, 700662}, {3955, 4264182},
            {4554, 14184694}, {4857, 19719274}, {5353, 25704252}, {6355, 30217525},
            {7256, 34331393}, {8135, 39273568}, {9057, 39474272}, {10250, 40154208},
            {12056, 41583712}, {13858, 43320416}, {15352, 44930144}, {17158, 47338592},
            {18355, 49296480}, {19308, 49543726},
        };
        const qulonglong total = 49543726;
        const qint64 tEnd = 19308;
        Tracker tracker;
        QList<double> errors;
        for (const Point &p : trace) {
            tracker.addSample(p.t, p.bytes);
            const double actual = (tEnd - p.t) / 1000.0;
            if (p.t < 6000 || actual < 1.0)
                continue;
            const qint64 eta = etaSeconds(p.bytes, total, tracker.bytesPerSecond());
            QVERIFY(eta >= 0);
            errors.append(qAbs(eta - actual) / actual);
        }
        std::sort(errors.begin(), errors.end());
        QVERIFY2(errors.at(errors.size() / 2) < 0.35,
                 qPrintable(QStringLiteral("ETA bağıl hata medyanı %1").arg(errors.at(errors.size() / 2))));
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
