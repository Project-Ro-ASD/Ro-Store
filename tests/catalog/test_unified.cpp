#include <QtTest>

#include "UnifiedCatalogModel.h"

namespace {
UnifiedEntry entry(const QString &id, const QString &name, const QStringList &categories,
                   const QString &package = {}, const QString &icon = {})
{
    UnifiedEntry e;
    e.id = id;
    e.name = name;
    e.categories = categories;
    e.packageName = package;
    e.iconUrl = icon;
    return e;
}

QStringList names(const UnifiedCatalogModel &model)
{
    QStringList out;
    for (int i = 0; i < model.rowCount(); ++i)
        out << model.data(model.index(i), UnifiedCatalogModel::NameRole).toString();
    return out;
}
} // namespace

class UnifiedCatalogTest : public QObject
{
    Q_OBJECT

private slots:
    void categoryMapping_data()
    {
        QTest::addColumn<QStringList>("tokens");
        QTest::addColumn<QString>("category");
        QTest::addColumn<QString>("sub");
        QTest::newRow("oyun") << QStringList{"Game", "StrategyGame"} << "oyun" << "Strateji";
        QTest::newRow("oyun emulator") << QStringList{"Game", "Emulator"} << "oyun" << "Emülatör";
        QTest::newRow("oyun once") << QStringList{"Utility", "Game"} << "oyun" << "";
        QTest::newRow("ide") << QStringList{"Development", "IDE", "Utility"} << "gelistirme" << "IDE";
        QTest::newRow("tasarim") << QStringList{"Graphics", "VectorGraphics"} << "tasarim" << "Vektör";
        QTest::newRow("medya") << QStringList{"AudioVideo", "Player"} << "medya" << "Oynatıcı";
        QTest::newRow("kurgu") << QStringList{"AudioVideo", "Video", "AudioVideoEditing"} << "medya" << "Kurgu";
        QTest::newRow("ofis") << QStringList{"Office", "WordProcessor"} << "ofis" << "Kelime işlemci";
        QTest::newRow("ofis e-posta") << QStringList{"Office", "Email", "Network"} << "ofis" << "E-posta";
        QTest::newRow("internet") << QStringList{"Network", "WebBrowser"} << "internet" << "Tarayıcı";
        QTest::newRow("egitim") << QStringList{"Education", "Science", "Astronomy"} << "egitim" << "Astronomi";
        QTest::newRow("sistem") << QStringList{"System", "TerminalEmulator"} << "sistem" << "Uçbirim";
        QTest::newRow("yalniz utility") << QStringList{"Utility"} << "sistem" << "";
        QTest::newRow("bilinmeyen") << QStringList{"GTK", "Qt"} << "" << "";
        QTest::newRow("bos") << QStringList{} << "" << "";
        QTest::newRow("noktalı virgül") << QStringList{"Network;Chat"} << "internet" << "Sohbet";
        QTest::newRow("ro-asd turkce") << QStringList{"Multimedya"} << "medya" << "";
        QTest::newRow("ro-asd anahtar") << QStringList{"gelistirme"} << "gelistirme" << "";
    }

    void categoryMapping()
    {
        QFETCH(QStringList, tokens);
        QFETCH(QString, category);
        QFETCH(QString, sub);
        QString actualSub;
        QCOMPARE(UnifiedCatalogModel::mapCategory(tokens, &actualSub), category);
        QCOMPARE(actualSub, sub);
    }

    void mergesSameAppAcrossSources()
    {
        UnifiedCatalogModel model;
        UnifiedEntry ro = entry("org.gimp.GIMP", "GIMP", {"Graphics"}, "gimp");
        ro.version = "3.0";
        UnifiedEntry fedora = entry("org.gimp.GIMP", "GIMP", {"Graphics", "RasterGraphics"}, "gimp",
                                    "https://example.org/gimp.png");
        fedora.openSource = true;
        fedora.screenshotCount = 2;
        UnifiedEntry flat = entry("org.gimp.GIMP", "GIMP (Flatpak)", {});
        UnifiedEntry other = entry("org.kde.krita", "Krita", {"Graphics"}, "krita");
        model.setSourceEntries("roasd", {ro});
        model.setSourceEntries("fedora", {fedora, other});
        model.setSourceEntries("flathub", {flat});

        QCOMPARE(model.totalCount(), 2);
        QCOMPARE(model.count(), 2);
        const int row = names(model).indexOf("GIMP");
        QVERIFY(row >= 0);
        const QVariantMap gimp = model.get(row);
        QCOMPARE(gimp.value("sources").toStringList(),
                 (QStringList{"roasd", "fedora", "flathub"}));
        QCOMPARE(gimp.value("name").toString(), QString("GIMP"));
        QCOMPARE(gimp.value("iconUrl").toString(), QString("https://example.org/gimp.png"));
        QCOMPARE(gimp.value("version").toString(), QString("3.0"));
        QCOMPARE(gimp.value("openSource").toBool(), true);
        QCOMPARE(gimp.value("categoryKey").toString(), QString("tasarim"));
        QCOMPARE(gimp.value("subcategory").toString(), QString("Raster"));
        QCOMPARE(gimp.value("flatpakId").toString(), QString("org.gimp.GIMP"));
        QCOMPARE(model.sourceCounts().value("flathub").toInt(), 1);
        QCOMPARE(model.sourceCounts().value("fedora").toInt(), 2);
    }

    void mergesByPackageNameWhenIdsDiffer()
    {
        UnifiedCatalogModel model;
        model.setSourceEntries("roasd", {entry("org.projectro.Control", "Ro-Control", {"System"}, "ro-control")});
        model.setSourceEntries("fedora", {entry("", "Ro Control", {}, "ro-control")});
        QCOMPARE(model.totalCount(), 1);
        QCOMPARE(model.get(0).value("sources").toStringList(), (QStringList{"roasd", "fedora"}));
        QCOMPARE(model.get(0).value("categoryKey").toString(), QString("sistem"));
    }

    void categoryCountsAndSubcategories()
    {
        UnifiedCatalogModel model;
        model.setSourceEntries("fedora", {
            entry("a.Game1", "Alfa", {"Game", "StrategyGame"}),
            entry("a.Game2", "Beta", {"Game", "StrategyGame"}),
            entry("a.Game3", "Gama", {"Game", "ActionGame"}),
            entry("a.Edit", "Delta", {"Development", "IDE"}),
            entry("a.None", "Epsilon", {"GTK"})
        });
        QCOMPARE(model.categoryCount("oyun"), 3);
        QCOMPARE(model.categoryCount("gelistirme"), 1);
        QCOMPARE(model.categoryCount(""), 5);
        const QVariantList subs = model.subcategories("oyun");
        QCOMPARE(subs.size(), 2);
        QCOMPARE(subs.at(0).toMap().value("label").toString(), QString("Strateji"));
        QCOMPARE(subs.at(0).toMap().value("count").toInt(), 2);
        const QVariantList list = model.categoryList();
        QCOMPARE(list.size(), 8);
        QCOMPARE(list.at(0).toMap().value("key").toString(), QString("oyun"));
        QCOMPARE(list.at(0).toMap().value("count").toInt(), 3);
    }

    void filters()
    {
        UnifiedCatalogModel model;
        UnifiedEntry a = entry("a.One", "Bir", {"Game", "ActionGame"}, "bir");
        a.openSource = true;
        UnifiedEntry b = entry("b.Two", "Iki", {"Game", "StrategyGame"}, "iki");
        UnifiedEntry c = entry("c.Three", "Uc", {"Office"}, "uc");
        c.summary = "Metin yazma aracı";
        model.setSourceEntries("fedora", {a, c});
        // Yalnız Flathub'daki uygulamalar ana katalogda yok (flathubHasItsOwnSection).
        model.setSourceEntries("roasd", {b});
        QSignalSpy countSpy(&model, &UnifiedCatalogModel::countChanged);

        model.setCategory("oyun");
        QCOMPARE(model.count(), 2);
        QVERIFY(countSpy.count() >= 1);
        model.setSubcategory("Strateji");
        QCOMPARE(names(model), QStringList{"Iki"});
        model.setSubcategory("");
        model.setSourceFilter("fedora");
        QCOMPARE(names(model), QStringList{"Bir"});
        model.setSourceFilter("");
        model.setOpenSourceOnly(true);
        QCOMPARE(names(model), QStringList{"Bir"});
        model.setOpenSourceOnly(false);

        // Kurulu olanları gizle.
        model.setInstalledMarkers({"bir"}, {});
        QCOMPARE(model.installedCount(), 1);
        model.setHideInstalled(true);
        QCOMPARE(names(model), QStringList{"Iki"});
        model.setHideInstalled(false);
        QCOMPARE(model.count(), 2);

        // Arama kategoriyi yok sayar; özet ve paket adında da bulur.
        model.setSearchText("metin");
        QCOMPARE(names(model), QStringList{"Uc"});
        model.setSearchText("BIR");
        QCOMPARE(names(model), QStringList{"Bir"});
        model.setSearchText("");
        model.setCategory("");
        QCOMPARE(model.count(), 3);
    }

    void installedMatchesByFlatpakIdAndPackage()
    {
        UnifiedCatalogModel model;
        model.setSourceEntries("flathub", {entry("org.example.App.desktop", "Uygulama", {})});
        model.setSourceEntries("fedora", {entry("x.Y", "Paketli", {}, "paketli")});
        model.setInstalledMarkers({"Paketli"}, {"org.example.App"});
        QCOMPARE(model.installedCount(), 2);
        model.setInstalledMarkers({}, {});
        QCOMPARE(model.installedCount(), 0);
    }

    // Birleşik kayıtta sürüm ve kurulu durumu kaynak başına tutulur (sahte "Güncelle" ve
    // yanlış "Aç" düğmesi önlenir).
    void versionsAndInstalledAreKeptPerSource()
    {
        UnifiedCatalogModel model;
        UnifiedEntry rpm = entry("org.example.Tool", "Araç", {}, "arac");
        rpm.version = "1.2.3";
        UnifiedEntry flat = entry("org.example.Tool", "Araç", {});
        flat.version = "9.9";
        model.setSourceEntries("fedora", {rpm});
        model.setSourceEntries("flathub", {flat});
        // Yalnız Flatpak kurulu; RPM kurulu değil.
        model.setInstalledMarkers({}, {}, {"org.example.Tool"});
        const QVariantMap app = model.get(0);
        QCOMPARE(app.value("version").toString(), QString("1.2.3"));
        const QVariantMap versions = app.value("versions").toMap();
        QCOMPARE(versions.value("fedora").toString(), QString("1.2.3"));
        QCOMPARE(versions.value("flathub").toString(), QString("9.9"));
        QCOMPARE(versions.value("roasd").toString(), QString());
        const QVariantMap installed = app.value("installedBySource").toMap();
        QVERIFY(installed.value("flathub").toBool());
        QVERIFY(!installed.value("fedora").toBool());
        QVERIFY(app.value("installed").toBool());   // genel bayrak: herhangi bir kaynakta kurulu
        // Yalnız RPM kurulu: Flatpak kurulu sayılmaz.
        model.setInstalledMarkers({"arac"}, {}, {});
        const QVariantMap onlyRpm = model.get(0).value("installedBySource").toMap();
        QVERIFY(onlyRpm.value("fedora").toBool());
        QVERIFY(!onlyRpm.value("flathub").toBool());
    }

    void sorting()
    {
        UnifiedCatalogModel model;
        UnifiedEntry rich = entry("a.Rich", "Zebra", {"Utility"}, "", "https://e.org/i.png");
        rich.screenshotCount = 3;
        rich.description = "Uzun açıklama";
        rich.date = "2025-01-10";
        UnifiedEntry mid = entry("a.Mid", "Elma", {"Utility"}, "", "https://e.org/m.png");
        mid.date = "2026-03-01";
        UnifiedEntry poor = entry("a.Poor", "Armut", {"Utility"});
        model.setSourceEntries("fedora", {poor, mid, rich});

        model.setSortMode("recommended");
        QCOMPARE(names(model), (QStringList{"Zebra", "Elma", "Armut"}));
        model.setSortMode("az");
        QCOMPARE(names(model), (QStringList{"Armut", "Elma", "Zebra"}));
        model.setSortMode("recent");
        QCOMPARE(names(model), (QStringList{"Elma", "Zebra", "Armut"}));
        model.setSortMode("yanlis");
        QCOMPARE(model.sortMode(), QString("recommended"));
    }

    void searchPrefersNamePrefix()
    {
        UnifiedCatalogModel model;
        UnifiedEntry byName = entry("a.One", "Kate", {"Utility"});
        UnifiedEntry bySummary = entry("a.Two", "Editor", {"Utility"}, "", "https://e.org/i.png");
        bySummary.summary = "Kate benzeri";
        model.setSourceEntries("fedora", {bySummary, byName});
        model.setSearchText("kate");
        QCOMPARE(names(model), (QStringList{"Kate", "Editor"}));
    }

    void searchPrefersAppInSeveralSources()
    {
        // "calculator": Türkçe adı aranan sözcüğü içermeyen ama Fedora + Flathub'da bulunan
        // yaygın uygulama, yalnız Flathub'da bulunan aynı adlı uygulamadan önce gelir.
        UnifiedCatalogModel model;
        UnifiedEntry gnome = entry("org.gnome.Calculator", "Hesap Makinesi", {"Utility"}, "gnome-calculator");
        gnome.summary = "Calculator";
        UnifiedEntry gnomeFlathub = entry("org.gnome.Calculator", "Calculator", {"Utility"});
        UnifiedEntry other = entry("com.example.Calculator", "Calculator", {"Utility"});
        model.setSourceEntries("fedora", {gnome});
        model.setSourceEntries("flathub", {other, gnomeFlathub});
        model.setSearchText("calculator");
        QCOMPARE(names(model).first(), QString("Hesap Makinesi"));
    }

    void shelvesHelpers()
    {
        UnifiedCatalogModel model;
        UnifiedEntry ro = entry("org.projectro.Control", "Ro-Control", {"System"}, "ro-control", "https://e.org/r.png");
        ro.featured = true;
        ro.priority = 1;
        UnifiedEntry ro2 = entry("org.projectro.Store", "Ro-Store", {"System"}, "ro-store");
        ro2.priority = 2;
        UnifiedEntry game = entry("a.Game", "Oyun", {"Game"}, "oyun", "https://e.org/g.png");
        game.date = "2026-02-02";
        model.setSourceEntries("roasd", {ro2, ro});
        model.setSourceEntries("fedora", {game});
        model.setInstalledMarkers({"ro-store"}, {});

        const QVariantList featured = model.roAsdFeatured(5);
        QCOMPARE(featured.size(), 2);
        QCOMPARE(featured.at(0).toMap().value("name").toString(), QString("Ro-Control"));
        QCOMPARE(model.byIds({"a.game", "yok", "org.projectro.Control"}).size(), 2);
        QCOMPARE(model.recent(5).size(), 1);
        const QVariantList rec = model.recommendations("", 10);
        QCOMPARE(rec.size(), 2);  // Ro-Store kurulu ve simgesiz; elenir
        const QVariantList top = model.topInstalledCategories(3);
        QCOMPARE(top.size(), 1);
        QCOMPARE(top.at(0).toMap().value("key").toString(), QString("sistem"));
        QCOMPARE(model.sampleIcons("oyun", 4), QStringList{"https://e.org/g.png"});
    }

    void flathubHasItsOwnSection()
    {
        // Kullanıcı kararı (2026-12-18): öncelik RPM'de; Flathub yalnız kendi bölümünde.
        UnifiedCatalogModel model;
        UnifiedEntry gimp = entry("org.gimp.GIMP", "GIMP", {"Graphics"}, "gimp");
        UnifiedEntry gimpFlathub = entry("org.gimp.GIMP", "GIMP", {"Graphics"});
        UnifiedEntry flatseal = entry("com.github.tchx84.Flatseal", "Flatseal", {"Utility"});
        flatseal.summary = "gimp izinleri";   // aramada Flathub eşleşmesi
        model.setSourceEntries("fedora", {gimp});
        model.setSourceEntries("flathub", {gimpFlathub, flatseal});

        // Ana katalog: yalnız RPM'i olanlar; ikisinde de olan uygulamanın kaynağı RPM.
        QCOMPARE(model.mainCount(), 1);
        QCOMPARE(model.flathubCount(), 2);
        QCOMPARE(names(model), (QStringList{"GIMP"}));
        QCOMPARE(model.get(0).value("primarySource").toString(), QString("fedora"));
        QCOMPARE(model.categoryCount("sistem"), 0);

        // Arama: RPM sonuçları listede, yalnız Flathub'dakiler ayrı sayılır.
        model.setSearchText("gimp");
        QCOMPARE(names(model), (QStringList{"GIMP"}));
        QCOMPARE(model.flathubMatchCount(), 1);

        // Flathub bölümü: Flathub'da bulunan her uygulama, kendi kategori sayılarıyla.
        model.setSearchText("");
        model.setSourceFilter("flathub");
        QVERIFY(model.flathubSection());
        QCOMPARE(model.count(), 2);
        QCOMPARE(model.categoryCount("sistem"), 1);
        QCOMPARE(model.flathubMatchCount(), 0);
    }

    void largeCatalogIsFast()
    {
        UnifiedCatalogModel model;
        QVector<UnifiedEntry> many;
        for (int i = 0; i < 20000; ++i)
            many.append(entry(QString("org.test.App%1").arg(i), QString("Uygulama %1").arg(i),
                              {i % 2 ? "Game" : "Utility"}));
        QElapsedTimer timer;
        timer.start();
        model.setSourceEntries("fedora", many);
        QVERIFY2(timer.elapsed() < 3000, "20 bin kayıt makul sürede kurulmalı");
        QCOMPARE(model.totalCount(), 20000);
        model.setCategory("oyun");
        QCOMPARE(model.count(), 10000);
    }
};

QTEST_GUILESS_MAIN(UnifiedCatalogTest)
#include "test_unified.moc"
