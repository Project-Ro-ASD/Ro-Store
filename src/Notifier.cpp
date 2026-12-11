#include "Notifier.h"

#include <KNotification>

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

QString finishedTitle(const QString &name, int operation)
{
    switch (operation) {
    case 1: return QStringLiteral("%1 kaldırıldı").arg(name);
    case 2: return QStringLiteral("%1 güncellendi").arg(name);
    default: return QStringLiteral("%1 kuruldu").arg(name);
    }
}

QString failedTitle(const QString &name, int operation)
{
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
                     : QStringLiteral("Ro-Store tepside çalışıyor"));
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

void Notifier::Activate(const QString &section, const QString &activationToken)
{
    if (!activationToken.isEmpty())
        qputenv("XDG_ACTIVATION_TOKEN", activationToken.toUtf8());
    emit activateRequested(section);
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
    m_updates->setText(QStringLiteral("Kurmak için Ro-Store'u açın."));
    m_updates->sendEvent();
    return true;
}
