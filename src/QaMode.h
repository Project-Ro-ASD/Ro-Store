#pragma once

#include <QDebug>
#include <QString>
#include <atomic>
#include <functional>
#include <utility>

// Merkezi QA modu kapısı. Komut satırında herhangi bir --qa-* bayrağı varsa
// (ör. --qa-fake-catalog) main() modu açar; bu durumda dnf/flatpak/pkexec ile
// sistemi DEĞİŞTİREN hiçbir eylem başlatılmaz. Her değişiklik girişi
// `if (QaMode::rejectMutation(...)) return;` ile geçer. Üretim akışında mod
// kapalıdır ve kapı hiçbir şey yapmaz.
namespace QaMode {

inline std::atomic<bool> &flag()
{
    static std::atomic<bool> value{false};
    return value;
}

inline std::function<void(const QString &)> &blockedHandler()
{
    static std::function<void(const QString &)> handler;
    return handler;
}

inline bool enabled() { return flag().load(); }
inline void setEnabled(bool on) { flag().store(on); }
inline void setBlockedHandler(std::function<void(const QString &)> handler)
{
    blockedHandler() = std::move(handler);
}

inline QString message()
{
    return QStringLiteral("QA modu: işlem devre dışı");
}

// QA modunda true döner (çağıran işlemi başlatmamalıdır) ve kullanıcıya görünür
// ileti iletilir; normal modda false döner.
inline bool rejectMutation(const char *what)
{
    if (!enabled())
        return false;
    qWarning() << "QA MODU: değişiklik işlemi engellendi:" << what;
    if (blockedHandler())
        blockedHandler()(message());
    return true;
}

} // namespace QaMode
