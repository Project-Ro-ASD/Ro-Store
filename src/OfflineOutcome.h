#pragma once

#include <QDateTime>
#include <QString>

// DNF5 çevrimdışı işleminin (yeniden başlatmada uygulanan güncelleme / sürüm yükseltme)
// sonucunu sistem günlüğünden okur. DNF5 işlem başlarken OFFLINE_STARTED, başarıyla
// bitince OFFLINE_FINISHED iletisini aynı açılışa yazar (libdnf5 transaction/offline.hpp);
// başarısız olursa FINISHED yazılmaz. Salt okunurdur: Fedora'da wheel ve adm grupları
// sistem günlüğünü okuyabilir; okunamıyorsa sonuç Unknown'dur ve hiçbir karar verilmez.
namespace OfflineOutcome {

enum class Result { None, Succeeded, Failed, Unknown };

struct Attempt
{
    Result result = Result::None;
    qint64 startedUsec = 0;   // __REALTIME_TIMESTAMP (µs), bildirimi tekrarlamamak için
    QString bootId;
};

// `since` sonrasındaki en son çevrimdışı işlem denemesi.
Attempt latestSince(const QDateTime &since);

// /system-update bağı var mı: hazırlanmış işlem bir sonraki açılışta uygulanacak.
bool scheduledForNextBoot();

// Ro-Store'un çevrimdışı güncelleme güvenlik kaydı önceki bir açılışta yazıldıysa ve o andan
// sonra DNF5 çevrimdışı işlemi başarıyla bittiyse (OFFLINE_FINISHED) ve bekleyen işlem yoksa
// kaydı kaldırır; yeni paket işlemleri yeniden açılır. true: kayıt kaldırıldı.
bool settleFinishedJournal();

} // namespace OfflineOutcome
