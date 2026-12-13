#pragma once

#include <QRegularExpression>
#include <QString>

// Navigation1 sözleşmesinin girdi kuralları. ro-Control'deki RoStoreClient ile
// birebir aynıdır; sunucu, istemcinin doğruladığı kimlikleri yeniden denetler.
namespace NavigationRules {

inline bool validPackageId(const QString &id)
{
    static const QRegularExpression pattern(
        QStringLiteral(R"(\A[A-Za-z0-9][A-Za-z0-9._+-]{0,127}\z)"));
    return pattern.match(id).hasMatch()
        && !id.contains(QStringLiteral(".."))
        && id.compare(QStringLiteral("unknown"), Qt::CaseInsensitive) != 0;
}

inline bool validRepositoryId(const QString &id)
{
    static const QRegularExpression pattern(
        QStringLiteral(R"(\A[A-Za-z0-9][A-Za-z0-9._:-]{0,127}\z)"));
    return pattern.match(id).hasMatch() && !id.contains(QStringLiteral(".."));
}

} // namespace NavigationRules
