#pragma once
#include <QObject>
#include <QString>
#include <QVariantMap>
#include <functional>

// DNF5 Offline interface helpers shared by the offline update and release upgrade
// flows (defined in SystemOfflineUpgrade.cpp). Every call uses a short-lived DNF5
// session that loads no repositories.
namespace RoOffline {
// callback(error, pending, state); a non-empty error means the state is unknown.
void readStatus(QObject *owner,
                std::function<void(const QString &, bool, const QVariantMap &)> callback);
// Incomplete or unknown records also count as prepared: never overwrite another tool's work.
bool hasPrepared(bool pending, const QVariantMap &state);
// Offline.clean_with_options; callback(error) with an empty error on success.
void clean(QObject *owner, std::function<void(const QString &)> callback);
// Hazırlanmış işlemi bir sonraki açılışa zamanlar (/system-update bağı): Plasma menüsünden
// yapılan sıradan yeniden başlatmada da uygulanır. Hata yoksa boş dize.
void scheduleForNextBoot(QObject *owner, std::function<void(const QString &)> callback);
}
