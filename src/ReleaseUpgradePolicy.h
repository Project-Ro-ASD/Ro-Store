#pragma once
#include <QString>

// Pure decisions of the Fedora release upgrade flow (SystemReleaseUpgrade), unit tested.
namespace ReleaseUpgradePolicy {
// "44" -> "45"; empty when the installed release is not a plain Fedora number.
QString nextRelease(const QString &current);
// Removing any of these would leave the desktop, the Ro-ASD channels or the package
// tools unusable; a plan that removes one is refused.
bool isProtectedPackage(const QString &name);
// Transaction item actions dnf5daemon reports that the flow understands.
bool isKnownAction(const QString &action);
// Free space /var needs before staging: downloads stay cached until the offline run.
qulonglong requiredFreeBytes(qulonglong planBytes);
}
