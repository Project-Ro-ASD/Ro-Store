#pragma once

#ifdef RO_STORE_HAS_APPSTREAM
#include <AppStreamQt/pool.h>
#include <QObject>

// AppStream::Pool::loadAsync() sonucunu GLib geri çağrısıyla Pool nesnesine
// iletir. Yükleme sürerken Pool (ve onu çocuk olarak tutan model) yok edilirse
// geri çağrı serbest bırakılmış bellekte loadFinished yayar ve süreç SIGSEGV
// ile çöker. Bu yardımcılar güvenli sahipliği sağlar:
//
//   * markPoolLoadDone(pool): loadFinished yuvasının ilk satırında çağrılır.
//   * releasePoolSafely(pool, owner): sahibin yıkıcısında çağrılır. Yükleme
//     bitmediyse Pool'un bağı sahipten kesilir, sahibin yuvaları ayrılır ve
//     Pool yükleme bitince kendini siler (yükleme sürerken asla silinmez).
namespace AppStreamPoolGuard {

inline void markPoolLoadDone(AppStream::Pool *pool)
{
    pool->setProperty("roLoadDone", true);
}

inline void releasePoolSafely(AppStream::Pool *pool, QObject *owner)
{
    if (!pool || pool->property("roLoadDone").toBool())
        return;   // yükleme bitti: çocuk olarak sahibiyle birlikte güvenle silinir
    QObject::disconnect(pool, nullptr, owner, nullptr);
    pool->setParent(nullptr);
    QObject::connect(pool, &AppStream::Pool::loadFinished, pool, &QObject::deleteLater);
}

inline void releasePoolsSafely(QObject *owner)
{
    const auto pools = owner->findChildren<AppStream::Pool *>(QString(), Qt::FindDirectChildrenOnly);
    for (AppStream::Pool *pool : pools)
        releasePoolSafely(pool, owner);
}

} // namespace AppStreamPoolGuard
#endif
