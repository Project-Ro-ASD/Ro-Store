#pragma once

#include <QJsonObject>
#include <QStringList>

// Ro-ASD kataloğundaki metinlerin dile göre seçimi (Ro-ASD uygulama adlandırma v1).
// Katalogdaki üst düzey name/summary/description/category İngilizcedir; "translations"
// alanı dil koduna göre ("tr", "pt_BR") yalnız farklı olan metinleri taşır.
// Masaüstü dosyasındaki Name= / Name[xx]= ile aynı mantık: dil tercih sırasında çevirisi
// olan ya da İngilizce olan ilk dil kazanır; hiçbiri yoksa İngilizce kalır.
namespace CatalogText {

inline QJsonObject localized(const QJsonObject &app, const QStringList &uiLanguages)
{
    const QJsonObject translations = app.value(QStringLiteral("translations")).toObject();
    for (const QString &tag : uiLanguages) {
        QString normalized = tag;
        normalized.replace(QLatin1Char('-'), QLatin1Char('_'));
        const QString language = normalized.section(QLatin1Char('_'), 0, 0).toLower();
        const QString region = normalized.section(QLatin1Char('_'), 1, 1).toUpper();
        const QString full = region.size() == 2 ? language + QLatin1Char('_') + region : QString();

        QJsonObject texts;
        if (!full.isEmpty() && translations.value(full).isObject())
            texts = translations.value(full).toObject();
        else if (translations.value(language).isObject())
            texts = translations.value(language).toObject();
        else if (language == QLatin1String("en"))
            return app;
        else
            continue;

        QJsonObject result = app;
        for (const char *field : {"name", "summary", "description", "category"}) {
            const QJsonValue text = texts.value(QLatin1String(field));
            if (text.isString() && !text.toString().trimmed().isEmpty())
                result.insert(QLatin1String(field), text);
        }
        return result;
    }
    return app;
}

} // namespace CatalogText
