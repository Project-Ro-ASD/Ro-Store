#pragma once

#include <QLocale>
#include <QString>
#include <QStringList>

// Kullanıcıya görünen uygulama adı (Ro-ASD uygulama adlandırma v1): "Ro" takısı yok,
// sistem diline göre işlevsel ad. Masaüstü dosyasındaki Name= / Name[tr]= ve AppStream
// <name> ile aynıdır (tests/app/test_display_name.cpp bunu denetler).
//
// Uygulama kimliği bu addan bağımsızdır ve değişmez: org.projectro.RoStore (masaüstü
// dosyası, AppStream, D-Bus), ro-store (komut ve paket), ayar ve veri yolları.
namespace AppDisplayName {

inline QString turkish() { return QStringLiteral("Uygulama Mağazası"); }
inline QString english() { return QStringLiteral("Software Store"); }

// Masaüstü dosyası gibi: dil tercih sırasında Türkçe ya da İngilizce'den ilki gelen
// kazanır; ikisi de yoksa İngilizce.
inline QString forUiLanguages(const QStringList &uiLanguages)
{
    for (const QString &tag : uiLanguages) {
        const QString language = tag.section(QLatin1Char('-'), 0, 0)
                                     .section(QLatin1Char('_'), 0, 0).toLower();
        if (language == QLatin1String("tr"))
            return turkish();
        if (language == QLatin1String("en"))
            return english();
    }
    return english();
}

inline QString current() { return forUiLanguages(QLocale().uiLanguages()); }

} // namespace AppDisplayName
