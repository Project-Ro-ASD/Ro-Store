#include "UpdateWatcher.h"

#include "Notifier.h"
#include "OfflineOutcome.h"
#include "SystemUpdateModel.h"
#include "flatpak/FlatpakManager.h"
#include "navigation/NavigationService.h"

#include <QAction>
#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCall>
#include <QDBusServiceWatcher>
#include <QDateTime>
#include <QDebug>
#include <QIcon>
#include <QMenu>
#include <QSettings>
#include <QSystemTrayIcon>

namespace {
constexpr int kRecheckMs = 6 * 60 * 60 * 1000;

QSettings watcherState()
{
    return QSettings(QSettings::IniFormat, QSettings::UserScope,
                     QStringLiteral("ro-store"), QStringLiteral("notifications"));
}
} // namespace

UpdateWatcher::UpdateWatcher(QObject *parent) : QObject(parent)
{
    m_notifier = new Notifier(this);
    m_rpm = new SystemUpdateModel(this);
    m_flatpak = new FlatpakManager(this);

    connect(m_rpm, &SystemUpdateModel::updatesChanged, this, [this] {
        if (m_rpmDone || !m_rpm->checked())
            return;
        m_rpmDone = true;
        evaluate();
    });
    connect(m_rpm, &SystemUpdateModel::errorChanged, this, [this] {
        if (m_rpmDone || m_rpm->error().isEmpty())
            return;
        qWarning() << "UPDATE CHECK: dnf failed:" << m_rpm->error();
        m_rpmDone = true;
        evaluate();
    });
    connect(m_flatpak, &FlatpakManager::inventoryChanged, this, [this] {
        if (m_flatpakDone)
            return;
        m_flatpakDone = true;
        evaluate();
    });

    connect(m_notifier, &Notifier::activateRequested, this, [this](const QString &) { openUpdates(); });
    connect(m_notifier, &Notifier::updatesNotificationClosed, this, [this] {
        m_notificationOpen = false;
        if (!m_tray || !m_tray->isVisible())
            quitSoon();
    });

    // Ro-Store açıldı: tepsi ve bildirimler artık onda.
    auto *serviceWatcher = new QDBusServiceWatcher(
        NavigationService::serviceName(), QDBusConnection::sessionBus(),
        QDBusServiceWatcher::WatchForRegistration, this);
    connect(serviceWatcher, &QDBusServiceWatcher::serviceRegistered, this, [this] {
        qInfo() << "UPDATE CHECK: Ro-Store started; handing over";
        if (m_tray)
            m_tray->hide();
        quitSoon();
    });

    m_recheck.setInterval(kRecheckMs);
    connect(&m_recheck, &QTimer::timeout, this, &UpdateWatcher::refresh);
}

UpdateWatcher::~UpdateWatcher()
{
    delete m_menu;
}

void UpdateWatcher::start()
{
    if (OfflineOutcome::settleFinishedJournal())
        qInfo() << "UPDATE CHECK: offline update finished; Ro-Store safety journal closed";
    reportOfflineOutcome();
    refresh();
}

void UpdateWatcher::reportOfflineOutcome()
{
    QSettings state = watcherState();
    const qint64 reported = state.value(QStringLiteral("offlineReportedUsec"), 0).toLongLong();
    const OfflineOutcome::Attempt attempt =
        OfflineOutcome::latestSince(QDateTime::currentDateTimeUtc().addDays(-14));
    if (attempt.startedUsec <= reported
        || (attempt.result != OfflineOutcome::Result::Succeeded
            && attempt.result != OfflineOutcome::Result::Failed))
        return;
    state.setValue(QStringLiteral("offlineReportedUsec"), attempt.startedUsec);
    // İlk çalıştırmada eski bir sonucu bildirme (yalnız kaydet).
    if (reported == 0
        && attempt.startedUsec < QDateTime::currentDateTimeUtc().addDays(-2).toMSecsSinceEpoch() * 1000)
        return;
    m_notifier->offlineUpdateFinished(attempt.result == OfflineOutcome::Result::Succeeded);
}

void UpdateWatcher::refresh()
{
    m_rpmDone = false;
    m_flatpakDone = !m_flatpak->available();
    m_rpm->refresh();
    if (m_flatpak->available())
        m_flatpak->refresh();
}

void UpdateWatcher::evaluate()
{
    if (!m_rpmDone || !m_flatpakDone)
        return;
    const int rpmCount = m_rpm->error().isEmpty() ? m_rpm->updateCount() : 0;
    const int flatpakCount = m_flatpak->updates().size();
    const int count = rpmCount + flatpakCount;
    const bool restart = OfflineOutcome::scheduledForNextBoot();
    qInfo() << "UPDATE CHECK:" << rpmCount << "rpm," << flatpakCount << "flatpak,"
            << "restart pending:" << restart;

    if (restart)
        m_notifier->restartPending();
    else if (m_notifier->updatesAvailable(count))
        m_notificationOpen = true;

    updateTray(count, restart);
    if (m_tray && m_tray->isVisible()) {
        m_recheck.start();
        return;
    }
    if (!m_notificationOpen && !restart)
        quitSoon();
    else
        QTimer::singleShot(60 * 60 * 1000, this, &UpdateWatcher::quitSoon);
}

void UpdateWatcher::updateTray(int count, bool restart)
{
    if ((count <= 0 && !restart) || !QSystemTrayIcon::isSystemTrayAvailable()) {
        if (m_tray)
            m_tray->hide();
        return;
    }
    if (!m_tray) {
        m_menu = new QMenu();
        QAction *show = m_menu->addAction(QStringLiteral("Güncellemeleri göster"));
        connect(show, &QAction::triggered, this, &UpdateWatcher::openUpdates);
        QAction *check = m_menu->addAction(QStringLiteral("Şimdi denetle"));
        connect(check, &QAction::triggered, this, &UpdateWatcher::refresh);
        m_tray = new QSystemTrayIcon(this);
        m_tray->setContextMenu(m_menu);
        connect(m_tray, &QSystemTrayIcon::activated, this,
                [this](QSystemTrayIcon::ActivationReason reason) {
            if (reason == QSystemTrayIcon::Trigger || reason == QSystemTrayIcon::DoubleClick)
                openUpdates();
        });
    }
    const QString iconName = restart ? QStringLiteral("system-reboot") : QStringLiteral("update-medium");
    QIcon icon = QIcon::fromTheme(iconName);
    if (icon.isNull())
        icon = QIcon::fromTheme(QStringLiteral("system-software-update"));
    m_tray->setIcon(icon);
    m_tray->setToolTip(restart
        ? QStringLiteral("Güncellemeler yeniden başlatınca kurulacak")
        : (count == 1 ? QStringLiteral("1 güncelleme var")
                      : QStringLiteral("%1 güncelleme var").arg(count)));
    m_tray->show();
}

void UpdateWatcher::openUpdates()
{
    // Ro-Store bu sürecin çocuğu olarak başlatılmaz: denetim systemd servisi olarak çalışır ve
    // servis kapanınca systemd süreç grubundaki her şeyi (açılan pencereyi de) sonlandırır.
    // D-Bus etkinleştirmesi Ro-Store'u kendi biriminde başlatır ya da çalışan pencereye iletir.
    // Etkinleştirme jetonu (bildirimden geldiyse) Notifier tarafından ortama yazıldı.
    const QString token = QString::fromUtf8(qgetenv("XDG_ACTIVATION_TOKEN"));
    qunsetenv("XDG_ACTIVATION_TOKEN");
    QDBusMessage call = QDBusMessage::createMethodCall(
        NavigationService::serviceName(), ApplicationService::objectPath(),
        ApplicationService::interfaceName(), QStringLiteral("ActivateSection"));
    call << QStringLiteral("updates") << token;
    QDBusConnection::sessionBus().asyncCall(call, 60000);
}

void UpdateWatcher::quitSoon()
{
    QTimer::singleShot(1000, QCoreApplication::instance(), &QCoreApplication::quit);
}
