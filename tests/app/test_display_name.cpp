// Kullanıcıya görünen ad (Ro-ASD uygulama adlandırma v1): uygulama içi ad, masaüstü
// dosyası ve AppStream aynı adı söylemeli; kimlik ve eski marka araması korunmalı.
#include <QtTest>

#include <QFile>
#include <QRegularExpression>

#include "AppDisplayName.h"

namespace {

QString readFile(const char *path)
{
    QFile file(QString::fromUtf8(path));
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
        return {};
    return QString::fromUtf8(file.readAll());
}

// Yalnız ana [Desktop Entry] bölümü; eylem bölümlerindeki Name[tr] karışmasın.
QMap<QString, QString> desktopEntry(const QString &text)
{
    QMap<QString, QString> values;
    bool inMain = false;
    for (const QString &raw : text.split(QLatin1Char('\n'))) {
        const QString line = raw.trimmed();
        if (line.startsWith(QLatin1Char('['))) {
            inMain = line == QLatin1String("[Desktop Entry]");
            continue;
        }
        if (!inMain || line.isEmpty() || line.startsWith(QLatin1Char('#')))
            continue;
        const int eq = line.indexOf(QLatin1Char('='));
        if (eq > 0)
            values.insert(line.left(eq), line.mid(eq + 1));
    }
    return values;
}

} // namespace

class DisplayNameTest : public QObject
{
    Q_OBJECT

private slots:
    void followsUiLanguage_data()
    {
        QTest::addColumn<QStringList>("languages");
        QTest::addColumn<QString>("expected");
        QTest::newRow("tr-TR") << QStringList{"tr-TR", "tr"} << QStringLiteral("Uygulama Mağazası");
        QTest::newRow("tr_TR") << QStringList{"tr_TR"} << QStringLiteral("Uygulama Mağazası");
        QTest::newRow("en-US") << QStringList{"en-US", "en"} << QStringLiteral("Software Store");
        QTest::newRow("de: no German name, English") << QStringList{"de-DE", "de"}
                                                     << QStringLiteral("Software Store");
        QTest::newRow("de then tr") << QStringList{"de-DE", "de", "tr"}
                                    << QStringLiteral("Uygulama Mağazası");
        QTest::newRow("en then tr") << QStringList{"en-GB", "tr"} << QStringLiteral("Software Store");
        QTest::newRow("empty") << QStringList{} << QStringLiteral("Software Store");
    }

    void followsUiLanguage()
    {
        QFETCH(QStringList, languages);
        QFETCH(QString, expected);
        QCOMPARE(AppDisplayName::forUiLanguages(languages), expected);
    }

    void systemLocale()
    {
        QCOMPARE(AppDisplayName::forUiLanguages(QLocale(QStringLiteral("tr_TR")).uiLanguages()),
                 QStringLiteral("Uygulama Mağazası"));
        QCOMPARE(AppDisplayName::forUiLanguages(QLocale(QStringLiteral("en_US")).uiLanguages()),
                 QStringLiteral("Software Store"));
    }

    void desktopFileMatches()
    {
        const QString text = readFile(RO_STORE_TEST_DESKTOP_FILE);
        QVERIFY(!text.isEmpty());
        const auto entry = desktopEntry(text);
        QCOMPARE(entry.value(QStringLiteral("Name")), AppDisplayName::english());
        QCOMPARE(entry.value(QStringLiteral("Name[tr]")), AppDisplayName::turkish());
        // Eski marka adı aramada bulunur; Name[tr] kendi Keywords[tr]'si ile gelir.
        for (const QString &key : {QStringLiteral("Keywords"), QStringLiteral("Keywords[tr]")}) {
            const QStringList keywords = entry.value(key).split(QLatin1Char(';'), Qt::SkipEmptyParts);
            QVERIFY2(keywords.contains(QStringLiteral("Ro-Store")), qPrintable(key));
            QVERIFY2(keywords.contains(QStringLiteral("RoStore")), qPrintable(key));
        }
        // Kimlik değişmez.
        QVERIFY(entry.value(QStringLiteral("Exec")).startsWith(QStringLiteral("ro-store ")));
        QCOMPARE(entry.value(QStringLiteral("Icon")), QStringLiteral("ro-store"));
    }

    void metainfoMatches()
    {
        const QString text = readFile(RO_STORE_TEST_METAINFO_FILE);
        QVERIFY(!text.isEmpty());
        QVERIFY(text.contains(QStringLiteral("<id>org.projectro.RoStore</id>")));
        QVERIFY(text.contains(QStringLiteral("<name>") + AppDisplayName::english()
                              + QStringLiteral("</name>")));
        QVERIFY(text.contains(QStringLiteral("<name xml:lang=\"tr\">") + AppDisplayName::turkish()
                              + QStringLiteral("</name>")));
        QVERIFY(text.contains(QStringLiteral(
            "<launchable type=\"desktop-id\">org.projectro.RoStore.desktop</launchable>")));
    }
};

QTEST_APPLESS_MAIN(DisplayNameTest)
#include "test_display_name.moc"
