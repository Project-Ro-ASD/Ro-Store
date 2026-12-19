#include "firstboot/FirstbootSession.h"

#include "firstboot/DefaultApps.h"
#include "firstboot/FirstbootStatus.h"
#include "navigation/NavigationService.h"

#include <KNotification>

#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCall>
#include <QDateTime>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonObject>
#include <QStandardPaths>

namespace {
const QString kComponent = QStringLiteral("org.projectro.RoStore");
// Root servisi henüz durum yazmadıysa (oturum servisten önce açıldı) bu kadar beklenir.
constexpr int kStatusWaitMs = 5 * 60 * 1000;
// Sonuç bildirimi açıkken eylemi (Ro-Store'u aç) karşılamak için süreç bu kadar yaşar.
constexpr int kSummaryLingerMs = 30 * 60 * 1000;
} // namespace

FirstbootSession::FirstbootSession(QObject *parent) : QObject(parent)
{
    m_status = new FirstbootStatus(this);
    connect(m_status, &FirstbootStatus::changed, this, &FirstbootSession::evaluate);
    m_giveUp.setSingleShot(true);
    m_giveUp.setInterval(kStatusWaitMs);
    // Durum dizini servis ilk kez çalışınca oluşur; o zamana kadar izlenecek dizin olmayabilir.
    m_poll.setInterval(10 * 1000);
    connect(&m_poll, &QTimer::timeout, m_status, &FirstbootStatus::reload);
    connect(&m_giveUp, &QTimer::timeout, this, [this] {
        qInfo() << "FIRSTBOOT: no status from the system service; nothing to show";
        finishUser(0);
    });
}

QString FirstbootSession::doneMarkerPath()
{
    QString stateHome = qEnvironmentVariable("XDG_STATE_HOME");
    if (stateHome.isEmpty())
        stateHome = QDir::homePath() + QStringLiteral("/.local/state");
    return stateHome + QStringLiteral("/ro-store/firstboot-done");
}

void FirstbootSession::start()
{
    if (QFileInfo::exists(doneMarkerPath())) {
        QTimer::singleShot(0, QCoreApplication::instance(), &QCoreApplication::quit);
        return;
    }
    evaluate();
}

void FirstbootSession::evaluate()
{
    if (m_finishing)
        return;
    const QString state = m_status->state();
    if (!m_status->present()) {
        // Kurulum sihirbazı hiç çalışmadıysa ya da servis işini bitirdiyse gösterilecek bir şey yok.
        if (m_status->rootFinished() || !QFileInfo::exists(Firstboot::setupDonePath()))
            finishUser(0);
        else if (!m_giveUp.isActive()) {
            m_giveUp.start();
            m_poll.start();
        }
        return;
    }
    m_giveUp.stop();
    m_poll.stop();
    if (state == QLatin1String("nothing") || m_status->total() == 0) {
        finishUser(0);
    } else if (state == QLatin1String("running") || state == QLatin1String("waiting-network")) {
        showProgress();
    } else if (state == QLatin1String("finished")) {
        if (m_progress)
            m_progress->close();
        applyDefaults();
        showSummary();
        finishUser(kSummaryLingerMs);
    }
}

void FirstbootSession::openInstalled(KNotification *notification)
{
    // Ro-Store bu sürecin çocuğu olarak başlatılmaz (servis durunca systemd onu da kapatır):
    // D-Bus etkinleştirmesi kendi biriminde açar ya da çalışan pencereye iletir.
    const QString token = notification ? notification->xdgActivationToken() : QString();
    QDBusMessage call = QDBusMessage::createMethodCall(
        NavigationService::serviceName(), ApplicationService::objectPath(),
        ApplicationService::interfaceName(), QStringLiteral("ActivateSection"));
    call << QStringLiteral("installed") << token;
    QDBusConnection::sessionBus().asyncCall(call, 60000);
}

void FirstbootSession::showProgress()
{
    const Firstboot::Status &status = m_status->status();
    if (!m_progress) {
        m_progress = new KNotification(QStringLiteral("ilkKurulum"), KNotification::Persistent, this);
        m_progress->setComponentName(kComponent);
        m_progress->setUrgency(KNotification::LowUrgency);
        KNotificationAction *open = m_progress->addDefaultAction(QStringLiteral("Aç"));
        connect(open, &KNotificationAction::activated, this, [this] { openInstalled(m_progress); });
        m_progress->setTitle(Firstboot::progressTitle(status));
        m_progress->setText(Firstboot::progressText(status));
        m_progress->sendEvent();
        return;
    }
    // Gönderilmiş bildirimde başlık ve metin değişince Plasma'daki balon güncellenir.
    m_progress->setTitle(Firstboot::progressTitle(status));
    m_progress->setText(Firstboot::progressText(status));
}

void FirstbootSession::showSummary()
{
    const Firstboot::Status &status = m_status->status();
    const bool problem = status.failed() > 0 || !status.keptNames().isEmpty();
    m_summary = new KNotification(problem ? QStringLiteral("ilkKurulumSorunlu")
                                          : QStringLiteral("ilkKurulumTamamlandi"),
                                  problem ? KNotification::Persistent : KNotification::CloseOnTimeout, this);
    m_summary->setComponentName(kComponent);
    m_summary->setUrgency(problem ? KNotification::NormalUrgency : KNotification::LowUrgency);
    m_summary->setTitle(Firstboot::summaryTitle(status));
    m_summary->setText(Firstboot::summaryText(status));
    KNotificationAction *open = m_summary->addDefaultAction(QStringLiteral("Uygulamaları göster"));
    connect(open, &KNotificationAction::activated, this, [this] { openInstalled(m_summary); });
    connect(m_summary, &KNotification::closed, this, [] {
        QTimer::singleShot(1000, QCoreApplication::instance(), &QCoreApplication::quit);
    });
    m_summary->sendEvent();
}

void FirstbootSession::applyDefaults()
{
    const QJsonObject defaults = m_status->status().defaults;
    const QString configDir = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation);
    for (auto it = defaults.begin(); it != defaults.end(); ++it) {
        const QJsonObject entry = it.value().toObject();
        const QStringList applied = DefaultApps::apply(it.key(), entry.value(QStringLiteral("desktop")), configDir);
        qInfo().noquote() << "FIRSTBOOT: default" << it.key() << entry.value(QStringLiteral("id")).toString()
                          << (applied.isEmpty() ? QStringLiteral("not applied (no desktop file)")
                                                : QStringLiteral("for %1 types").arg(applied.size()));
    }
}

void FirstbootSession::finishUser(int lingerMs)
{
    m_finishing = true;
    const QString marker = doneMarkerPath();
    QDir().mkpath(QFileInfo(marker).absolutePath());
    QFile file(marker);
    if (file.open(QIODevice::WriteOnly | QIODevice::Truncate))
        file.write(QDateTime::currentDateTimeUtc().toString(Qt::ISODate).toUtf8() + '\n');
    QTimer::singleShot(qMax(1000, lingerMs), QCoreApplication::instance(), &QCoreApplication::quit);
}
