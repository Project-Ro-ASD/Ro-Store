// Discover devri: dış bağlantı ayrıştırma (LinkRouter) ve fwupd JSON ayrıştırma (FirmwareManager).
#include "FirmwareManager.h"
#include "navigation/LinkRouter.h"

#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

class LinksTest : public QObject
{
    Q_OBJECT

private slots:
    void componentIds_data()
    {
        QTest::addColumn<QString>("url");
        QTest::addColumn<QString>("id");
        QTest::newRow("scheme") << "appstream://org.kde.kfind" << "org.kde.kfind";
        QTest::newRow("opaque") << "appstream:org.gimp.GIMP" << "org.gimp.GIMP";
        QTest::newRow("desktop") << "appstream://org.kde.konsole.desktop" << "org.kde.konsole.desktop";
        QTest::newRow("trailing") << "appstream://org.kde.kio.admin/" << "org.kde.kio.admin";
        QTest::newRow("query") << "appstream://org.kde.filelight?x=1" << "org.kde.filelight";
        QTest::newRow("percent") << "appstream://org.example%2EApp" << "org.example.App";
        QTest::newRow("upper") << "APPSTREAM://org.kde.kfind" << "org.kde.kfind";
        QTest::newRow("empty") << "appstream://" << "";
        QTest::newRow("path") << "appstream://../etc/passwd" << "";
        QTest::newRow("space") << "appstream://org.kde.kfind;rm -rf" << "";
        QTest::newRow("other") << "https://example.org" << "";
    }
    void componentIds()
    {
        QFETCH(QString, url);
        QFETCH(QString, id);
        QCOMPARE(LinkRouter::componentIdFromUrl(url), id);
    }

    void linkArguments()
    {
        const QStringList args{
            QStringLiteral("ro-store"), QStringLiteral("--section"), QStringLiteral("updates"),
            QStringLiteral("--qa-screenshot"), QStringLiteral("/tmp/shot.png"),
            QStringLiteral("appstream://org.kde.kfind"), QStringLiteral("/home/u/tree.rpm"),
            QStringLiteral("file:///home/u/App.flatpakref"), QStringLiteral("/home/u/r.flatpakrepo"),
            QStringLiteral("flatpak+https://dl.flathub.org/repo/appstream/x.flatpakref"),
            QStringLiteral("/etc/passwd")};
        QCOMPARE(LinkRouter::linkArguments(args),
                 (QStringList{QStringLiteral("appstream://org.kde.kfind"), QStringLiteral("/home/u/tree.rpm"),
                              QStringLiteral("file:///home/u/App.flatpakref"),
                              QStringLiteral("/home/u/r.flatpakrepo"),
                              QStringLiteral("flatpak+https://dl.flathub.org/repo/appstream/x.flatpakref")}));
    }

    void routing()
    {
        QTemporaryDir dir;
        QFile rpm(dir.filePath(QStringLiteral("tree.rpm")));
        QVERIFY(rpm.open(QIODevice::WriteOnly));
        rpm.write("x");
        rpm.close();

        LinkRouter router;
        QSignalSpy components(&router, &LinkRouter::componentRequested);
        QSignalSpy rpms(&router, &LinkRouter::rpmFileRequested);
        QSignalSpy refs(&router, &LinkRouter::flatpakRefRequested);
        QSignalSpy unsupported(&router, &LinkRouter::unsupportedRequested);
        router.open({QStringLiteral("appstream://org.kde.kfind"), rpm.fileName(),
                     QStringLiteral("flatpak+https://dl.flathub.org/repo/appstream/org.gnome.Calculator.flatpakref"),
                     QStringLiteral("flatpak+https://dl.flathub.org/repo/x.flatpakrepo"),
                     dir.filePath(QStringLiteral("missing.rpm"))});
        // Arayüz hazır olana kadar bekletilir.
        QCOMPARE(components.count(), 0);
        router.setUiReady(true);
        QCOMPARE(components.count(), 1);
        QCOMPARE(components.at(0).at(0).toString(), QStringLiteral("org.kde.kfind"));
        QCOMPARE(components.at(0).at(3).toString(), QStringLiteral("kfind"));
        QCOMPARE(components.at(0).at(4).toBool(), false);
        QCOMPARE(rpms.count(), 1);
        QCOMPARE(refs.count(), 1);
        QCOMPARE(refs.at(0).at(0).toString(),
                 QStringLiteral("https://dl.flathub.org/repo/appstream/org.gnome.Calculator.flatpakref"));
        QCOMPARE(unsupported.count(), 2);   // flatpak+https yalnız .flatpakref; olmayan dosya
    }

    void firmwareUpdates()
    {
        const QByteArray json = R"({"Devices":[
          {"Name":"System Firmware","DeviceId":"0123456789abcdef0123456789abcdef01234567",
           "Vendor":"Lenovo","Version":"785","Flags":["internal","updatable","require-ac","needs-reboot","affects-fde"],
           "Releases":[{"Version":"790","Summary":"UEFI update","Description":"<p>Fixes.</p><ul><li>A</li></ul>","Size":33554432,"Urgency":"high"},
                       {"Version":"788"}]},
          {"Name":"Webcam","DeviceId":"bad-id","Version":"2.2","Releases":[{"Version":"2.3"}]},
          {"Name":"Mouse","DeviceId":"89abcdef0123456789abcdef0123456789abcdef","Version":"1.0","Flags":["updatable"],"Releases":[]}
        ]})";
        const QVariantList rows = FirmwareManager::parseUpdates(json);
        QCOMPARE(rows.size(), 1);
        const QVariantMap row = rows.first().toMap();
        QCOMPARE(row.value("version").toString(), QStringLiteral("790"));
        QCOMPARE(row.value("currentVersion").toString(), QStringLiteral("785"));
        QCOMPARE(row.value("needsReboot").toBool(), true);
        QCOMPARE(row.value("requireAc").toBool(), true);
        QCOMPARE(row.value("affectsFde").toBool(), true);
        QCOMPARE(row.value("description").toString(), QStringLiteral("Fixes.\n• A"));
        QCOMPARE(FirmwareManager::parseUpdates(R"({"Devices":[]})").size(), 0);
        QCOMPARE(FirmwareManager::parseUpdates("not json").size(), 0);
    }
};

QTEST_GUILESS_MAIN(LinksTest)
#include "test_links.moc"
