#pragma once

#include <QString>
#include <QVariantList>
#include <QVariantMap>
#include <algorithm>

// RPM aşaması ilerlemesi için saf yardımcılar (arayüzden ve D-Bus'tan bağımsız).
namespace RpmProgress {

// dnf5daemon her çözümlenen öğe için en az bir rpm eylemi bildirir; yükseltme,
// geri alma ve yeniden kurmada ise ayrıca ESKİ sürümün temizlenmesi için ikinci
// bir eylem gelir ("Replaced" öğesi planda olabilir de olmayabilir de). Beklenen
// toplam eylem sayısı bu yüzden öğe sayısı değil, eylem türüne göre hesaplanır:
//   kurulum/kaldırma           -> 1 eylem
//   yükseltme/alçaltma/yeniden -> 1 eylem + eski sürümün temizliği
//   "Replaced"                 -> eski sürümün temizliği (yukarıdakine dahil)
//   "Reason Change"            -> rpm eylemi yok
inline int expectedActions(const QVariantList &items)
{
    int direct = 0;       // doğrudan rpm eylemi olan öğeler
    int replacing = 0;    // eski sürümü değiştiren öğeler
    int replaced = 0;     // planda açıkça yazılmış eski sürümler
    for (const QVariant &value : items) {
        const QString action = value.toMap().value(QStringLiteral("action")).toString();
        if (action == QStringLiteral("Reason Change"))
            continue;
        if (action == QStringLiteral("Replaced")) {
            ++replaced;
            continue;
        }
        ++direct;
        if (action == QStringLiteral("Upgrade") || action == QStringLiteral("Downgrade")
            || action == QStringLiteral("Reinstall"))
            ++replacing;
    }
    return direct + std::max(replacing, replaced);
}

// Tamamlanan eylem sayısı ve geçerli eylemin yüzdesinden [0,1] aralığında oran.
// Payda, bildirilen eylemler beklenenden fazla gelse bile (eksik plan) hiçbir
// zaman tamamlanan+1'in altına inmez; böylece son eylemden önce %100'e ulaşılmaz.
inline double fraction(int completed, double currentPercent01, int expected)
{
    const int denominator = std::max({1, expected, completed + 1});
    return std::clamp((completed + currentPercent01) / denominator, 0.0, 1.0);
}

} // namespace RpmProgress
