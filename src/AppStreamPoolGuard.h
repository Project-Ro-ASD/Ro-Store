#pragma once

#ifdef RO_STORE_HAS_APPSTREAM
#include <AppStreamQt/pool.h>
#include <QCoreApplication>
#include <QHash>
#include <QMutex>
#include <QMutexLocker>
#include <QObject>
#include <atomic>
#include <memory>

// AppStream::Pool::loadAsync() sonucunu GLib geri çağrısıyla Pool nesnesine
// iletir. Yükleme sürerken Pool (ve onu çocuk olarak tutan model) yok edilirse
// geri çağrı serbest bırakılmış bellekte loadFinished yayar ve süreç SIGSEGV
// ile çöker. Bu yardımcılar güvenli sahipliği sağlar:
//
//   * createPool(owner): Pool'u oluşturur ve yükleme durumunu İZLER. Durum bayrağı
//     loadFinished'e Qt::DirectConnection ile (yayıcı iş parçacığında, kuyruğa
//     girmeden) bağlanır; böylece sahip yok edilirken bayrak hiçbir zaman geç kalmaz
//     ve bitmiş havuz yanlışlıkla "yükleniyor" sayılıp sızdırılmaz.
//   * releasePoolSafely(pool, owner): sahibin yıkıcısında çağrılır. Yükleme
//     bitmediyse Pool'un bağı sahipten kesilir, sahibin yuvaları ayrılır ve
//     Pool yükleme bitince kendini siler (yükleme sürerken asla silinmez).
//     Uygulama kapanıyorsa (QCoreApplication yok ya da closingDown) deleteLater hiç
//     çalışmayacağından havuz bilerek silinmeden bırakılır: süreç zaten çıkıyor ve yarım GLib
//     geri çağrısının serbest bellekte yayın yapması çökme demektir.
//   * livePoolCount(): henüz silinmemiş izlenen havuz sayısı (sızıntı denetimi).
namespace AppStreamPoolGuard {

struct PoolRegistry
{
    QMutex mutex;
    QHash<const QObject *, std::shared_ptr<std::atomic<bool>>> done;
    std::atomic<int> live{0};
};

inline PoolRegistry &registry()
{
    static PoolRegistry instance;
    return instance;
}

inline int livePoolCount()
{
    return registry().live.load();
}

inline bool isPoolLoadDone(const AppStream::Pool *pool)
{
    PoolRegistry &r = registry();
    QMutexLocker lock(&r.mutex);
    const auto it = r.done.constFind(pool);
    return it != r.done.constEnd() && it.value()->load();
}

inline AppStream::Pool *createPool(QObject *owner)
{
    auto *pool = new AppStream::Pool(owner);
    PoolRegistry &r = registry();
    auto flag = std::make_shared<std::atomic<bool>>(false);
    {
        QMutexLocker lock(&r.mutex);
        r.done.insert(pool, flag);
    }
    r.live.fetch_add(1);
    // Bayrak, sahibin yuvasından ÖNCE ve kuyruksuz atanır.
    QObject::connect(pool, &AppStream::Pool::loadFinished, pool,
                     [flag](bool) { flag->store(true); }, Qt::DirectConnection);
    QObject::connect(pool, &QObject::destroyed, pool, [pool]() {
        PoolRegistry &reg = registry();
        QMutexLocker lock(&reg.mutex);
        reg.done.remove(pool);
        reg.live.fetch_sub(1);
    }, Qt::DirectConnection);
    return pool;
}

inline void releasePoolSafely(AppStream::Pool *pool, QObject *owner)
{
    if (!pool || isPoolLoadDone(pool))
        return;   // yükleme bitti: çocuk olarak sahibiyle birlikte güvenle silinir
    QObject::disconnect(pool, nullptr, owner, nullptr);
    pool->setParent(nullptr);
    if (!QCoreApplication::instance() || QCoreApplication::closingDown())
        return;   // kapanış: olay döngüsü yok; bilerek silinmez (yukarıdaki not)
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
