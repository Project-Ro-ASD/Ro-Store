#include "ReleaseUpgradePolicy.h"
#include "CatalogModel.h"

#include <QStringList>
#include <limits>

namespace ReleaseUpgradePolicy {

QString nextRelease(const QString &current)
{
    if (!CatalogModel::isFedoraRelease(current))
        return {};
    const QString next = QString::number(current.toInt() + 1);
    return CatalogModel::isFedoraRelease(next) ? next : QString();
}

bool isProtectedPackage(const QString &name)
{
    static const QStringList exact = {
        QStringLiteral("dnf5"), QStringLiteral("dnf5daemon-server"), QStringLiteral("libdnf5"),
        QStringLiteral("rpm"), QStringLiteral("systemd"), QStringLiteral("glibc"),
        QStringLiteral("kernel"), QStringLiteral("kernel-core"), QStringLiteral("grub2-common"),
        QStringLiteral("fedora-release-common"), QStringLiteral("plasma-workspace"),
        QStringLiteral("plasma-desktop"), QStringLiteral("plasma-login-manager"),
        QStringLiteral("kwin"), QStringLiteral("NetworkManager"), QStringLiteral("polkit"),
        QStringLiteral("ro-store")
    };
    // The Ro-ASD release, repository and trust packages keep the system on its channels.
    return exact.contains(name) || name.startsWith(QStringLiteral("ro-asd-"));
}

bool isKnownAction(const QString &action)
{
    static const QStringList known = {
        QStringLiteral("Install"), QStringLiteral("Upgrade"), QStringLiteral("Downgrade"),
        QStringLiteral("Reinstall"), QStringLiteral("Remove"), QStringLiteral("Replaced"),
        QStringLiteral("Reason Change")
    };
    return known.contains(action);
}

qulonglong requiredFreeBytes(qulonglong planBytes)
{
    // Downloads stay in the cache until the offline transaction runs, and the
    // transaction needs room for the new files: keep twice the plan plus 2 GiB.
    constexpr qulonglong extra = 2048ull * 1024ull * 1024ull;
    if (planBytes > (std::numeric_limits<qulonglong>::max() - extra) / 2)
        return std::numeric_limits<qulonglong>::max();
    return planBytes * 2 + extra;
}

QString productLabel(const QString &productName, const QString &productRelease,
                     const QString &baseRelease, const QString &fedoraRelease)
{
    const QString name = productName.trimmed().isEmpty() ? QStringLiteral("Ro-ASD")
                                                         : productName.trimmed();
    bool productOk = false, baseOk = false, fedoraOk = false;
    const int product = productRelease.toInt(&productOk);
    const int base = baseRelease.toInt(&baseOk);
    const int fedora = fedoraRelease.toInt(&fedoraOk);
    if (!productOk || !baseOk || !fedoraOk || product <= 0 || base <= 0 || fedora <= 0)
        return name;
    const int target = product - base + fedora;
    return target > 0 ? name + QLatin1Char(' ') + QString::number(target) : name;
}

} // namespace ReleaseUpgradePolicy
