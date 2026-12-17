#include "Notifier.h"

#include <KNotification>

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDate>
#include <QGuiApplication>
#include <QSettings>

namespace {

const QString kComponent = QStringLiteral("org.projectro.RoStore");

QSettings notificationState()
{
    return QSettings(QSettings::IniFormat, QSettings::UserScope,
                     QStringLiteral("ro-store"), QStringLiteral("notifications"));
}

// Yerel .rpm kurulumunda işlem adı dosya yoludur; bildirimde yalnız dosya adı görünür.
QString displayName(const QString &name)
{
    return name.contains(QLatin1Char('/')) ? name.section(QLatin1Char('/'), -1) : name;
}

QString finishedTitle(const QString &rawName, int operation)
{
    const QString name = displayName(rawName);
    switch (operation) {
    case 1: return QStringLiteral("%1 kaldırıldı").arg(name);
    case 2: return QStringLiteral("%1 güncellendi").arg(name);
    default: return QStringLiteral("%1 kuruldu").arg(name);
    }
}

QString failedTitle(const QString &rawName, int operation)
{
    const QString name = displayName(rawName);
    switch (operation) {
    case 1: return QStringLiteral("%1 kaldırılamadı").arg(name);
    case 2: return QStringLiteral("%1 güncellenemedi").arg(name);
    default: return QStringLiteral("%1 kurulamadı").arg(name);
    }
}

} // namespace

Notifier::Notifier(QObject *parent) : QObject(parent) {}

bool Notifier::windowActive()
{
    return QGuiApplication::applicationState() == Qt::ApplicationActive;
}

KNotification *Notifier::create(const QString &eventId, bool persistent)
{
    auto *notification = new KNotification(
        eventId, persistent ? KNotification::Persistent : KNotification::CloseOnTimeout, this);
    notification->setComponentName(kComponent);
    return notification;
}

void Notifier::addOpenAction(KNotification *notification, const QString &label,
                             const QString &section)
{
    KNotificationAction *action = notification->addDefaultAction(label);
    connect(action, &KNotificationAction::activated, this, [this, notification, section] {
        // Wayland'de pencereyi öne getirmek için bildirimin etkinleştirme jetonu gerekir;
        // Qt bunu XDG_ACTIVATION_TOKEN ortam değişkeninden bir kez okuyup siler.
        const QString token = notification->xdgActivationToken();
        if (!token.isEmpty())
            qputenv("XDG_ACTIVATION_TOKEN", token.toUtf8());
        emit activateRequested(section);
    });
}

void Notifier::backgrounded(bool busy)
{
    if (busy) {
        if (m_busyHintShown)
            return;
        m_busyHintShown = true;
    } else {
        QSettings state = notificationState();
        if (state.value(QStringLiteral("trayHintShown"), false).toBool())
            return;
        state.setValue(QStringLiteral("trayHintShown"), true);
    }

    KNotification *n = create(QStringLiteral("arkaPlanda"), false);
    n->setTitle(busy ? QStringLiteral("Paket işlemi arka planda sürüyor")
                     : QStringLiteral("Uygulama Mağazası tepside çalışıyor"));
    n->setText(busy ? QStringLiteral("Bittiğinde haber verilecek.")
                    : QStringLiteral("Güncellemeler denetlenmeye devam edecek."));
    n->setUrgency(KNotification::LowUrgency);
    addOpenAction(n, QStringLiteral("Aç"), QString());
    n->sendEvent();
}

void Notifier::transactionFinished(const QString &packageName, int operation)
{
    if (windowActive())
        return;
    KNotification *n = create(QStringLiteral("islemTamamlandi"), false);
    n->setTitle(finishedTitle(packageName, operation));
    n->setUrgency(KNotification::LowUrgency);
    addOpenAction(n, QStringLiteral("Aç"), QString());
    n->sendEvent();
}

void Notifier::transactionFailed(const QString &packageName, int operation,
                                 const QString &errorMessage)
{
    // Pencere etkinse hata indirme kartında zaten görünür.
    if (windowActive())
        return;
    KNotification *n = create(QStringLiteral("islemBasarisiz"), true);
    n->setTitle(failedTitle(packageName, operation));
    n->setText(errorMessage.section(QLatin1Char('\n'), 0, 0).left(160));
    n->setUrgency(KNotification::NormalUrgency);
    addOpenAction(n, QStringLiteral("Ayrıntılar"), QString());
    n->sendEvent();
}

bool Notifier::updatesAvailable(int count)
{
    if (count <= 0) {
        if (m_updates)
            m_updates->close();
        return false;
    }

    QSettings state = notificationState();
    const QString today = QDate::currentDate().toString(Qt::ISODate);
    const bool sameDay = state.value(QStringLiteral("updatesDate")).toString() == today;
    const int lastCount = state.value(QStringLiteral("updatesCount"), 0).toInt();
    if (sameDay && count <= lastCount)
        return false;
    if (windowActive())
        return false;

    state.setValue(QStringLiteral("updatesDate"), today);
    state.setValue(QStringLiteral("updatesCount"), count);

    if (!m_updates) {
        m_updates = create(QStringLiteral("guncellemeVar"), true);
        m_updates->setUrgency(KNotification::NormalUrgency);
        addOpenAction(m_updates, QStringLiteral("Güncellemeleri göster"), QStringLiteral("updates"));
        connect(m_updates, &KNotification::closed, this, &Notifier::updatesNotificationClosed);
    }
    m_updates->setTitle(count == 1 ? QStringLiteral("1 güncelleme var")
                                   : QStringLiteral("%1 güncelleme var").arg(count));
    m_updates->setText(QStringLiteral("Kurmak için Uygulama Mağazası'nı açın."));
    m_updates->sendEvent();
    return true;
}

void Notifier::offlineUpdateFinished(bool success)
{
    KNotification *n = create(success ? QStringLiteral("cevrimdisiTamamlandi")
                                      : QStringLiteral("cevrimdisiBasarisiz"), !success);
    n->setTitle(success ? QStringLiteral("Güncellemeler kuruldu")
                        : QStringLiteral("Güncellemeler kurulamadı"));
    n->setText(success ? QString()
                       : QStringLiteral("Sistem değiştirilmedi. Ayrıntılar Uygulama Mağazası'nda."));
    n->setUrgency(success ? KNotification::LowUrgency : KNotification::NormalUrgency);
    addOpenAction(n, QStringLiteral("Ayrıntılar"), QStringLiteral("updates"));
    n->sendEvent();
}

void Notifier::restartPending()
{
    QSettings state = notificationState();
    const QString today = QDate::currentDate().toString(Qt::ISODate);
    if (m_restart || state.value(QStringLiteral("restartDate")).toString() == today)
        return;
    state.setValue(QStringLiteral("restartDate"), today);
    m_restart = create(QStringLiteral("yenidenBaslatmaGerekli"), true);
    m_restart->setTitle(QStringLiteral("Güncellemeler yeniden başlatmayı bekliyor"));
    m_restart->setText(QStringLiteral("Bilgisayar yeniden başlatıldığında kurulacak."));
    m_restart->setUrgency(KNotification::HighUrgency);
    addOpenAction(m_restart, QStringLiteral("Ayrıntılar"), QStringLiteral("updates"));
    KNotificationAction *reboot = m_restart->addAction(QStringLiteral("Yeniden başlat"));
    connect(reboot, &KNotificationAction::activated, this, &Notifier::requestReboot);
    m_restart->sendEvent();
}

void Notifier::requestReboot()
{
    // Plasma'nın kendi onay penceresi (kaydedilmemiş işler için uyarır); doğrudan yeniden başlatmaz.
    QDBusConnection::sessionBus().call(
        QDBusMessage::createMethodCall(QStringLiteral("org.kde.LogoutPrompt"),
                                       QStringLiteral("/LogoutPrompt"),
                                       QStringLiteral("org.kde.LogoutPrompt"),
                                       QStringLiteral("promptReboot")),
        QDBus::NoBlock);
}
