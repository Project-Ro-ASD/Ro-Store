#pragma once

#include <QObject>
#include <QPointer>
#include <QTimer>

class FlatpakManager;
class Notifier;
class QMenu;
class QSystemTrayIcon;
class SystemUpdateModel;

// `ro-store --check-updates`: systemd kullanıcı zamanlayıcısının (girişten kısa süre sonra ve
// günlük) ya da Ro-Store kapanırken başlattığı, pencere açmayan denetim. Discover
// bildiricisinin (plasma-discover-notifier) yerini tutar:
//  - dnf ve Flatpak (kullanıcı + sistem) güncellemelerini sayar, günde en çok bir kez bildirir;
//  - güncelleme ya da yeniden başlatma bekliyorsa tepside kalıcı simge gösterir ve birkaç
//    saatte bir yeniden denetler, bekleyen bir şey kalmayınca çıkar;
//  - yeniden başlatmada uygulanan güncellemenin sonucunu bildirir (OfflineOutcome);
//  - Ro-Store açılınca çekilir: tepsi ve bildirimler o andan sonra Ro-Store'dadır.
// Salt okunurdur: hiçbir paket işlemi başlatmaz.
class UpdateWatcher : public QObject
{
    Q_OBJECT
public:
    explicit UpdateWatcher(QObject *parent = nullptr);
    ~UpdateWatcher() override;

    void start();

private:
    void reportOfflineOutcome();
    void refresh();
    void evaluate();
    void updateTray(int count, bool restart);
    void openUpdates();
    void quitSoon();

    Notifier *m_notifier = nullptr;
    SystemUpdateModel *m_rpm = nullptr;
    FlatpakManager *m_flatpak = nullptr;
    QPointer<QSystemTrayIcon> m_tray;
    QMenu *m_menu = nullptr;
    QTimer m_recheck;
    bool m_rpmDone = false;
    bool m_flatpakDone = false;
    bool m_notificationOpen = false;
};
