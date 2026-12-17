#include <QtTest>

#include "CatalogText.h"

namespace {
QJsonObject app()
{
    QJsonObject tr{{QStringLiteral("name"), QStringLiteral("Donanım Merkezi")},
                   {QStringLiteral("category"), QStringLiteral("Sistem")}};
    QJsonObject ptBr{{QStringLiteral("name"), QStringLiteral("Central de Hardware")}};
    return QJsonObject{
        {QStringLiteral("id"), QStringLiteral("ro-control")},
        {QStringLiteral("name"), QStringLiteral("Hardware Center")},
        {QStringLiteral("summary"), QStringLiteral("Monitor your hardware.")},
        {QStringLiteral("category"), QStringLiteral("System")},
        {QStringLiteral("translations"),
         QJsonObject{{QStringLiteral("tr"), tr}, {QStringLiteral("pt_BR"), ptBr}}},
    };
}

QString name(const QStringList &languages)
{
    return CatalogText::localized(app(), languages).value(QStringLiteral("name")).toString();
}
} // namespace

class CatalogTextTest : public QObject
{
    Q_OBJECT

private slots:
    void picksTheUserLanguage()
    {
        QCOMPARE(name({QStringLiteral("tr-TR"), QStringLiteral("tr")}), QStringLiteral("Donanım Merkezi"));
        QCOMPARE(name({QStringLiteral("en-US")}), QStringLiteral("Hardware Center"));
        QCOMPARE(name({QStringLiteral("pt-BR")}), QStringLiteral("Central de Hardware"));
    }

    void missingLanguageFallsBackToEnglish()
    {
        QCOMPARE(name({QStringLiteral("de-DE"), QStringLiteral("de")}), QStringLiteral("Hardware Center"));
        QCOMPARE(name({}), QStringLiteral("Hardware Center"));
        // Portekizce bölge çevirisi yoksa yalnız pt_BR'ye düşülmez.
        QCOMPARE(name({QStringLiteral("pt-PT")}), QStringLiteral("Hardware Center"));
    }

    void firstMatchInPreferenceOrderWins()
    {
        QCOMPARE(name({QStringLiteral("de"), QStringLiteral("tr")}), QStringLiteral("Donanım Merkezi"));
        QCOMPARE(name({QStringLiteral("en"), QStringLiteral("tr")}), QStringLiteral("Hardware Center"));
    }

    void onlyTranslatedTextsChange()
    {
        const QJsonObject out = CatalogText::localized(app(), {QStringLiteral("tr")});
        QCOMPARE(out.value(QStringLiteral("category")).toString(), QStringLiteral("Sistem"));
        QCOMPARE(out.value(QStringLiteral("summary")).toString(), QStringLiteral("Monitor your hardware."));
        QCOMPARE(out.value(QStringLiteral("id")).toString(), QStringLiteral("ro-control"));
    }

    void catalogWithoutTranslationsIsUnchanged()
    {
        QJsonObject plain = app();
        plain.remove(QStringLiteral("translations"));
        QCOMPARE(CatalogText::localized(plain, {QStringLiteral("tr")}), plain);
    }
};

QTEST_GUILESS_MAIN(CatalogTextTest)
#include "test_text.moc"
