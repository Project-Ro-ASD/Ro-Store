#pragma once

#include <QObject>
#include <QPointer>
#include <QString>

class KNotification;

// Ro-Store'un sistem bildirimleri. Balonu Plasma çizer; burası yalnız olayı bildirir.
// Olaylar ve varsayılanları packaging/linux/org.projectro.RoStore.notifyrc dosyasındadır,
// kullanıcı Sistem Ayarları > Bildirimler'den her olayı ayrı ayrı değiştirebilir.
//
// İlkeler:
//  - Pencere etkinken (kullanıcı sonucu zaten görüyorken) işlem ve güncelleme bildirimi gönderilmez.
//  - Aynı konu için yeni bildirim açılmaz, var olan güncellenir.
//  - Varsayılan eylem Ro-Store'u ilgili bölümde açar (activateRequested).
class Notifier : public QObject
{
    Q_OBJECT
    // Tek örnek: ikinci "ro-store" çağrısı açık olana bu arayüzden ulaşır (main.cpp).
    Q_CLASSINFO("D-Bus Interface", "org.projectro.RoStore")
public:
    explicit Notifier(QObject *parent = nullptr);

    // Pencere tepsiye gizlendiğinde. Boşta: yalnız ilk kez; işlem sürerken: oturumda bir kez.
    Q_INVOKABLE void backgrounded(bool busy);

    // operation: PackageTransaction::Operation (0 kur, 1 kaldır, 2 güncelle).
    Q_INVOKABLE void transactionFinished(const QString &packageName, int operation);
    Q_INVOKABLE void transactionFailed(const QString &packageName, int operation,
                                       const QString &errorMessage);

    // Arka plan denetiminin sonucu. Aynı gün içinde sayı artmadıkça yeniden bildirilmez.
    // Bildirim gönderildiyse ya da güncellendiyse true döner.
    Q_INVOKABLE bool updatesAvailable(int count);

public slots:
    // D-Bus: org.projectro.RoStore.Activate. Açık pencereyi öne getirir, bölümü açar.
    Q_SCRIPTABLE void Activate(const QString &section, const QString &activationToken);

signals:
    // Güncelleme bildirimi kapandı (kullanıcı kapattı ya da eylem seçildi).
    void updatesNotificationClosed();

    // section: Main.qml openSection() adları ("updates" ...) ya da boş (yalnız pencereyi göster).
    void activateRequested(const QString &section);

private:
    KNotification *create(const QString &eventId, bool persistent);
    void addOpenAction(KNotification *notification, const QString &label, const QString &section);
    static bool windowActive();

    QPointer<KNotification> m_updates;
    bool m_busyHintShown = false;
};
