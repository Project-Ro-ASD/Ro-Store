#include "SystemReleaseUpgrade.h"
#include "ReleaseUpgradePolicy.h"
#include "CatalogModel.h"
#include "OfflineStatus.h"
#include "QaMode.h"
#include "packages/backends/Dnf5Backend.h"

#include <QDateTime>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QSaveFile>
#include <QStandardPaths>
#include <QStorageInfo>
#include <QSysInfo>

namespace {

constexpr qint64 kMaxPointerBytes = 4096;
constexpr auto kJournalType = "fedora-release-upgrade";

QString bootId()
{
    QFile file(QStringLiteral("/proc/sys/kernel/random/boot_id"));
    if (!file.open(QIODevice::ReadOnly))
        return {};
    return QString::fromLatin1(file.readAll()).trimmed();
}

QString rpmArchitecture()
{
    const QString cpu = QSysInfo::currentCpuArchitecture();
    if (cpu == QStringLiteral("x86_64"))
        return cpu;
    if (cpu == QStringLiteral("arm64"))
        return QStringLiteral("aarch64");
    return {};
}

} // namespace

SystemReleaseUpgrade::SystemReleaseUpgrade(QObject *parent) : QObject(parent)
{
    const QString version = QSysInfo::productVersion();
    if (CatalogModel::isFedoraRelease(version))
        m_currentRelease = version;
    m_network = new QNetworkAccessManager(this);
    readProductRelease();
    recoverFromJournal();
}

void SystemReleaseUpgrade::readProductRelease()
{
    // Shell-style KEY="value" lines written by the ro-asd-release package.
    QFile file(QStringLiteral("/usr/lib/ro-asd/release"));
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
        return;
    const QStringList lines = QString::fromUtf8(file.read(16 * 1024)).split(QLatin1Char('\n'));
    for (const QString &line : lines) {
        const int eq = line.indexOf(QLatin1Char('='));
        if (eq <= 0)
            continue;
        const QString key = line.left(eq).trimmed();
        QString value = line.mid(eq + 1).trimmed();
        if (value.size() >= 2 && value.startsWith(QLatin1Char('"')) && value.endsWith(QLatin1Char('"')))
            value = value.mid(1, value.size() - 2);
        if (key == QLatin1String("RO_ASD_NAME"))
            m_productName = value.left(64);
        else if (key == QLatin1String("RO_ASD_PRODUCT_RELEASE"))
            m_productRelease = value.left(16);
        else if (key == QLatin1String("RO_ASD_BASE_RELEASE"))
            m_productBaseRelease = value.left(16);
    }
}

QString SystemReleaseUpgrade::labelFor(const QString &fedoraRelease) const
{
    return ReleaseUpgradePolicy::productLabel(m_productName, m_productRelease,
                                              m_productBaseRelease, fedoraRelease);
}

SystemReleaseUpgrade::~SystemReleaseUpgrade()
{
    // Never kill a DNF5 transaction; the daemon owns the work.
    releaseLock();
}

void SystemReleaseUpgrade::setTransactionManager(QObject *manager)
{
    // Never swap the manager that holds our lock; otherwise always accept it, also
    // while a same-boot recovery is verifying (m_busy).
    if (m_locked)
        return;
    m_manager = manager;
    emit changed();
}

QString SystemReleaseUpgrade::journalPath() const
{
    return QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation)
           + QStringLiteral("/pending-release-upgrade.json");
}

void SystemReleaseUpgrade::recoverFromJournal()
{
    QFile file(journalPath());
    if (!file.exists())
        return;
    QJsonObject journal;
    if (file.open(QIODevice::ReadOnly))
        journal = QJsonDocument::fromJson(file.read(64 * 1024)).object();
    const QString from = journal.value(QStringLiteral("from")).toString();
    const QString to = journal.value(QStringLiteral("to")).toString();
    if (journal.value(QStringLiteral("type")).toString() != QLatin1String(kJournalType)
        || !CatalogModel::isFedoraRelease(from) || !CatalogModel::isFedoraRelease(to)) {
        m_outcomeUnknown = true;
        m_message = QStringLiteral("Sürüm yükseltme güvenlik kaydı okunamadı. DNF5'te bekleyen bir "
                                   "işlem yoksa kaydı temizleyebilirsiniz.");
        return;
    }
    m_targetRelease = to;
    if (m_currentRelease == to) {
        // The offline transaction ran and the system now reports the new release.
        QFile::remove(journalPath());
        m_completed = true;
        m_message = QStringLiteral("%1 sürümüne geçildi. Uygulamaların, dosyaların ve ayarların yerinde.")
                        .arg(labelFor(to));
        return;
    }
    if (journal.value(QStringLiteral("boot_id")).toString() == bootId()) {
        // Staged in this boot: confirm with DNF5 that the transaction is still waiting.
        m_busy = true;
        m_preparing = true;
        verifyOfflineStatus();
        return;
    }
    // A new boot and still the old release: either the staged upgrade is still waiting
    // (the computer was restarted normally) or it was tried and did not complete.
    m_busy = true;
    RoOffline::readStatus(this, [this](const QString &error, bool pending, const QVariantMap &state) {
        m_busy = false;
        if (error.isEmpty() && pending) {
            m_offlineReady = true;
            m_message = QStringLiteral("%1 yükseltmesi hâlâ hazır bekliyor. Uygulamak için "
                                       "aşağıdan yeniden başlatın ya da iptal edin.").arg(targetLabel());
            emit changed();
            return;
        }
        m_outcomeUnknown = true;
        m_message = QStringLiteral(
            "Bilgisayar yeniden başladı ama sistem hâlâ %1; yükseltme uygulanmadı ya da "
            "yarıda kaldı. Kurulu sistem çalışıyor. Kalan dosyaları temizleyip daha sonra yeniden "
            "deneyebilirsiniz.").arg(currentLabel());
        if (!error.isEmpty())
            m_message += QLatin1Char(' ') + error;
        else if (RoOffline::hasPrepared(pending, state))
            m_message += QStringLiteral(" DNF5 kaydında kalan bir işlem var; \"Kalanları temizle\" "
                                        "ile silinir.");
        emit changed();
    });
}

void SystemReleaseUpgrade::checkAvailability(const QString &channel)
{
    m_channel = channel;
    if (m_checking || m_busy || m_offlineReady || m_outcomeUnknown || m_completed)
        return;
    const QString target = ReleaseUpgradePolicy::nextRelease(m_currentRelease);
    const QUrl pointerUrl = CatalogModel::channelPointerUrl(channel, rpmArchitecture(), target);
    m_available = false;
    if (!pointerUrl.isValid()) {
        emit changed();
        return;
    }
    m_checking = true;
    emit changed();
    QNetworkRequest request(pointerUrl);
    request.setTransferTimeout(15000);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::NoLessSafeRedirectPolicy);
    request.setAttribute(QNetworkRequest::CacheLoadControlAttribute,
                         QNetworkRequest::AlwaysNetwork);
    QNetworkReply *reply = m_network->get(request);
    connect(reply, &QNetworkReply::finished, this, [this, reply, pointerUrl, target]() {
        reply->deleteLater();
        m_checking = false;
        const bool ok = reply->error() == QNetworkReply::NoError
            && reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() == 200
            && reply->url() == pointerUrl;
        const QByteArray pointer = ok ? reply->read(kMaxPointerBytes + 1) : QByteArray();
        // A 404 page or anything but a snapshot of the target release means "not yet".
        m_available = ok && CatalogModel::catalogUrlFromPointer(pointer, target).isValid();
        if (m_available)
            m_targetRelease = target;
        emit changed();
    });
}

void SystemReleaseUpgrade::releaseLock()
{
    if (m_locked && m_manager)
        QMetaObject::invokeMethod(m_manager, "releaseExternalOperation", Q_ARG(QObject*, this));
    m_locked = false;
}

void SystemReleaseUpgrade::disposeBackend()
{
    if (!m_backend)
        return;
    disconnect(m_backend, nullptr, this, nullptr);
    m_backend->deleteLater();
    m_backend = nullptr;
}

void SystemReleaseUpgrade::fail(const QString &error)
{
    // Only reached before staging starts: no DNF5 transaction runs, so the
    // target-release session can go too.
    m_message = error;
    m_ready = false;
    m_busy = false;
    m_preparing = false;
    m_preflightRunning = false;
    m_planText.clear();
    m_removalText.clear();
    m_planCount = m_removalCount = m_downgradeCount = 0;
    m_planBytes = 0;
    disposeBackend();
    releaseLock();
    emit changed();
}

void SystemReleaseUpgrade::markOutcomeUnknown(const QString &message)
{
    m_outcomeUnknown = true;
    m_message = message;
    m_busy = false;
    m_ready = false;
    m_preparing = false;
    m_preflightRunning = false;
    releaseLock();
    emit changed();
}

void SystemReleaseUpgrade::resolve()
{
    if (!m_available || m_busy || m_outcomeUnknown || m_offlineReady || !m_manager
        || m_targetRelease.isEmpty())
        return;
    if (!QMetaObject::invokeMethod(m_manager, "acquireExternalOperation",
            Q_RETURN_ARG(bool, m_locked), Q_ARG(QObject*, this)) || !m_locked) {
        m_message = QStringLiteral("Başka bir paket işlemi sürüyor; yükseltme planı başlatılmadı.");
        emit changed();
        return;
    }
    m_busy = true;
    m_ready = false;
    m_unsafePlan = false;
    m_planText.clear();
    m_removalText.clear();
    m_planCount = m_removalCount = m_downgradeCount = 0;
    m_planBytes = 0;
    m_message = QStringLiteral("%1 yükseltmesi hesaplanıyor. Bu birkaç dakika sürebilir...")
                    .arg(targetLabel());
    emit changed();

    RoOffline::readStatus(this, [this](const QString &error, bool pending, const QVariantMap &state) {
        if (!m_busy)
            return;
        if (!error.isEmpty()) {
            fail(error);
            return;
        }
        if (RoOffline::hasPrepared(pending, state)) {
            fail(QStringLiteral("Önceden hazırlanmış bir güncelleme var. Önce onu uygulayın ya da "
                                "iptal edin; üzerine yazılmadı."));
            return;
        }
        // A fresh backend: its DNF5 session is opened for the target release only.
        disposeBackend();
        m_backend = new Dnf5Backend(this);
        m_backend->setTargetReleasever(m_targetRelease);
        connect(m_backend, &Dnf5Backend::systemUpdatesResolved, this,
                &SystemReleaseUpgrade::onPlanResolved);
        connect(m_backend, &Dnf5Backend::systemUpdatesResolveFailed, this, [this](const QString &e) {
            fail(QStringLiteral("Yükseltme planı oluşturulamadı. Sistem değiştirilmedi.\n") + e);
        });
        connect(m_backend, &Dnf5Backend::downloadProgressChanged, this,
                [this](const QString &id, qlonglong, qlonglong downloaded) {
            if (!m_preparing)
                return;
            m_downloadById.insert(id, downloaded > 0 ? static_cast<qulonglong>(downloaded) : 0);
            qulonglong total = 0;
            for (auto it = m_downloadById.cbegin(); it != m_downloadById.cend(); ++it)
                total += it.value();
            if (m_planBytes > 0)
                m_progressPercent = static_cast<int>(qMin<qulonglong>(99, total * 100 / m_planBytes));
            emit changed();
        });
        connect(m_backend, &Dnf5Backend::transactionExecutionFinished, this,
                [this](bool) { verifyOfflineStatus(); });
        connect(m_backend, &Dnf5Backend::transactionExecutionFailed, this, [this](const QString &e) {
            markOutcomeUnknown(QStringLiteral("Hazırlama tamamlanmadı. DNF5'te bekleyen bir işlem "
                                              "yoksa kalanları temizleyip yeniden deneyebilirsiniz. ") + e);
        });
        connect(m_backend, &Dnf5Backend::transactionExecutionOutcomeUnknown, this,
                [this](const QString &e) {
            markOutcomeUnknown(QStringLiteral("Hazırlamanın sonucu belirsiz. Güvenlik kaydı korundu: ") + e);
        });
        m_backend->resolveReleaseUpgrade();
    });
}

void SystemReleaseUpgrade::onPlanResolved(const QVariantList &items, qulonglong bytes)
{
    if (!m_busy || m_preparing || m_outcomeUnknown)
        return;
    QStringList summary;
    QStringList removals;
    QStringList blocked;
    bool unknown = false;
    for (const QVariant &row : items) {
        const QVariantMap item = row.toMap();
        const QVariantMap pkg = item.value(QStringLiteral("object")).toMap();
        const QString action = item.value(QStringLiteral("action")).toString();
        const QString name = pkg.value(QStringLiteral("name")).toString();
        if (name.isEmpty() || !ReleaseUpgradePolicy::isKnownAction(action))
            unknown = true;
        if (action == QStringLiteral("Remove")) {
            removals << name;
            if (ReleaseUpgradePolicy::isProtectedPackage(name))
                blocked << name;
        } else if (action == QStringLiteral("Downgrade")) {
            ++m_downgradeCount;
        }
        summary << QStringLiteral("%1 — %2 %3-%4.%5").arg(action, name,
            pkg.value(QStringLiteral("version")).toString(),
            pkg.value(QStringLiteral("release")).toString(),
            pkg.value(QStringLiteral("arch")).toString());
    }
    removals.sort();
    m_planCount = items.size();
    m_planBytes = bytes;
    m_removalCount = removals.size();
    m_removalText = removals.join(QStringLiteral(", "));
    m_planText = summary.join(QLatin1Char('\n'));
    m_unsafePlan = unknown || !blocked.isEmpty();
    m_ready = !m_unsafePlan;
    if (!blocked.isEmpty()) {
        m_message = QStringLiteral("Güvenlik engeli: plan sistemin çalışması için gerekli paketleri "
                                   "kaldırıyor (%1). Yükseltme hazırlanmayacak.")
                        .arg(blocked.join(QStringLiteral(", ")));
    } else if (unknown) {
        m_message = QStringLiteral("Güvenlik engeli: plan tanınmayan bir işlem içeriyor. "
                                   "Yükseltme hazırlanmayacak.");
    } else {
        m_message = QStringLiteral("%1 planı hazır: %2 değişiklik, %3 kaldırma, yaklaşık "
                                   "%4 MiB indirme.")
                        .arg(targetLabel()).arg(m_planCount).arg(m_removalCount)
                        .arg(QString::number(bytes / 1048576.0, 'f', 0));
    }
    qInfo() << "RELEASE UPGRADE PLAN:" << m_targetRelease << items.size() << "items,"
            << m_removalCount << "removals," << m_downgradeCount << "downgrades, unsafe:"
            << m_unsafePlan;
    emit changed();
}

bool SystemReleaseUpgrade::writeJournal()
{
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    const QString boot = bootId();
    if (!QDir().mkpath(dir) || boot.isEmpty())
        return false;
    QSaveFile file(journalPath());
    if (!file.open(QIODevice::WriteOnly))
        return false;
    const QJsonObject journal{
        {QStringLiteral("type"), QLatin1String(kJournalType)},
        {QStringLiteral("from"), m_currentRelease},
        {QStringLiteral("to"), m_targetRelease},
        {QStringLiteral("boot_id"), boot},
        {QStringLiteral("plan_count"), m_planCount},
        {QStringLiteral("started_utc"), QDateTime::currentDateTimeUtc().toString(Qt::ISODate)}
    };
    const QByteArray payload = QJsonDocument(journal).toJson(QJsonDocument::Compact);
    return file.write(payload) == payload.size() && file.commit();
}

void SystemReleaseUpgrade::stageOffline()
{
    if (QaMode::rejectMutation("SystemReleaseUpgrade::stageOffline")) {
        m_message = QaMode::message();
        emit changed();
        return;
    }
    if (!m_ready || m_unsafePlan || !m_busy || m_preparing || m_preflightRunning
        || m_outcomeUnknown || !m_locked)
        return;
    m_preflightRunning = true;
    emit changed();
    RoOffline::readStatus(this, [this](const QString &error, bool pending, const QVariantMap &state) {
        if (!m_preflightRunning)
            return;
        m_preflightRunning = false;
        if (!error.isEmpty() || RoOffline::hasPrepared(pending, state)) {
            fail(error.isEmpty()
                ? QStringLiteral("Başka bir çevrimdışı güncelleme hazır; yükseltme hazırlanmadı.")
                : error);
            return;
        }
        beginOfflineStage();
    });
}

void SystemReleaseUpgrade::beginOfflineStage()
{
    if (QFile::exists(journalPath())) {
        markOutcomeUnknown(QStringLiteral("Önceki yükseltmenin güvenlik kaydı var. Yeni işlem engellendi."));
        return;
    }
    const QStorageInfo storage(QStringLiteral("/var"));
    if (!storage.isValid() || !storage.isReady() || storage.isReadOnly()) {
        fail(QStringLiteral("İndirme alanı doğrulanamadı; yükseltme başlatılmadı."));
        return;
    }
    const qulonglong freeBytes = static_cast<qulonglong>(qMax<qint64>(0, storage.bytesAvailable()));
    const qulonglong required = ReleaseUpgradePolicy::requiredFreeBytes(m_planBytes);
    if (freeBytes < required) {
        fail(QStringLiteral("Yeterli disk alanı yok: boş %1 MiB, gereken yaklaşık %2 MiB. "
                            "Yer açıp yeniden deneyin.")
                 .arg(freeBytes / 1048576).arg(required / 1048576));
        return;
    }
    if (!writeJournal()) {
        fail(QStringLiteral("Güvenlik kaydı yazılamadı; yükseltme başlatılmadı."));
        return;
    }
    m_preparing = true;
    m_ready = false;
    m_progressPercent = 0;
    m_downloadById.clear();
    m_message = QStringLiteral("%1 indiriliyor. Bilgisayarı kullanmaya devam "
                               "edebilirsiniz; şimdi hiçbir şey kurulmaz.").arg(targetLabel());
    emit changed();
    m_backend->executeResolvedTransaction(false, true);
}

void SystemReleaseUpgrade::verifyOfflineStatus()
{
    RoOffline::readStatus(this, [this](const QString &error, bool pending, const QVariantMap &state) {
        m_preparing = false;
        if (!error.isEmpty() || !pending) {
            markOutcomeUnknown(QStringLiteral("Hazırlanan yükseltme doğrulanamadı. Güvenlik kaydı "
                                              "korundu. ") + error);
            return;
        }
        m_offlineReady = true;
        m_busy = false;
        m_progressPercent = 100;
        m_message = QStringLiteral("%1 yükseltmesi hazır. Yeniden başlattığınızda uygulanacak; "
                                   "bu sırada bilgisayarı kapatmayın.").arg(targetLabel());
        releaseLock();
        emit changed();
    });
}

void SystemReleaseUpgrade::abandonPlan()
{
    if (!m_busy || m_preparing || m_preflightRunning)
        return;
    m_unsafePlan = false;
    fail(QString());
}

void SystemReleaseUpgrade::requestConfirmedReboot()
{
    if (QaMode::rejectMutation("SystemReleaseUpgrade::requestConfirmedReboot")) {
        m_message = QaMode::message();
        emit changed();
        return;
    }
    if (!m_offlineReady || m_rebootRequestRunning || !QFile::exists(journalPath()))
        return;
    m_rebootRequestRunning = true;
    emit changed();
    // Never reboot on stale in-memory state: ask DNF5 once more.
    RoOffline::readStatus(this, [this](const QString &error, bool pending, const QVariantMap &state) {
        if (!error.isEmpty() || !pending) {
            m_rebootRequestRunning = false;
            m_offlineReady = false;
            markOutcomeUnknown(QStringLiteral("Hazırlanan yükseltme bulunamadı; yeniden başlatılmadı. ")
                               + error);
            return;
        }
        beginConfirmedReboot();
    });
}

void SystemReleaseUpgrade::beginConfirmedReboot()
{
    if (!QFileInfo::exists(QStringLiteral("/usr/bin/pkexec"))
        || !QFileInfo::exists(QStringLiteral("/usr/bin/dnf5"))) {
        m_rebootRequestRunning = false;
        m_message = QStringLiteral("Yeniden başlatma aracı bulunamadı. Hazırlanan yükseltme korunuyor.");
        emit changed();
        return;
    }
    auto *process = new QProcess(this);
    m_rebootProcess = process;
    process->setProgram(QStringLiteral("/usr/bin/pkexec"));
    process->setArguments({QStringLiteral("/usr/bin/dnf5"), QStringLiteral("-y"),
                           QStringLiteral("offline"), QStringLiteral("reboot")});
    process->setProcessChannelMode(QProcess::MergedChannels);
    process->setStandardInputFile(QProcess::nullDevice());
    m_message = QStringLiteral("Yeniden başlatılıyor. Yükseltme bitene kadar bilgisayarı kapatmayın.");
    qInfo() << "RELEASE UPGRADE REBOOT: explicitly approved by user, target" << m_targetRelease;
    connect(process, &QProcess::finished, this, [this, process](int code, QProcess::ExitStatus status) {
        if (m_rebootProcess != process)
            return;
        const QString output = QString::fromLocal8Bit(process->readAllStandardOutput()).trimmed().left(800);
        m_rebootProcess = nullptr;
        m_rebootRequestRunning = false;
        process->deleteLater();
        if (status != QProcess::NormalExit || code != 0) {
            m_message = QStringLiteral("Yeniden başlatma başlamadı (kod %1). Hazırlanan yükseltme "
                                       "korunuyor. %2").arg(code).arg(output);
        }
        emit changed();
    });
    connect(process, &QProcess::errorOccurred, this, [this, process](QProcess::ProcessError error) {
        if (m_rebootProcess != process || error != QProcess::FailedToStart)
            return;
        m_rebootProcess = nullptr;
        m_rebootRequestRunning = false;
        m_message = QStringLiteral("Yönetici onayı alınamadı. Hazırlanan yükseltme korunuyor.");
        process->deleteLater();
        emit changed();
    });
    process->start();
    emit changed();
}

void SystemReleaseUpgrade::discardPrepared()
{
    // Also after a failed or unknown attempt: cleans DNF5's offline state and the journal.
    if (!(m_offlineReady || m_outcomeUnknown) || m_rebootRequestRunning || m_preparing
        || m_busy || m_discardRunning)
        return;
    m_discardRunning = true;
    m_message = QStringLiteral("Hazırlanan yükseltme temizleniyor...");
    emit changed();
    RoOffline::clean(this, [this](const QString &error) {
        if (!error.isEmpty()) {
            m_discardRunning = false;
            m_message = error + QStringLiteral(" Hazırlanan yükseltme korunuyor.");
            emit changed();
            return;
        }
        RoOffline::readStatus(this, [this](const QString &statusError, bool pending,
                                           const QVariantMap &state) {
            m_discardRunning = false;
            if (!statusError.isEmpty() || RoOffline::hasPrepared(pending, state)
                || (QFile::exists(journalPath()) && !QFile::remove(journalPath()))) {
                markOutcomeUnknown(QStringLiteral("Temizleme kesin doğrulanamadı. Güvenlik kaydı "
                                                  "korundu. ") + statusError);
                return;
            }
            m_offlineReady = false;
            m_outcomeUnknown = false;
            m_message = QStringLiteral("Yükseltme iptal edildi. Sistem %1 olarak kaldı.")
                            .arg(currentLabel());
            emit changed();
            checkAvailability(m_channel);
        });
    });
}

void SystemReleaseUpgrade::acknowledgeNotApplied()
{
    if (!m_outcomeUnknown || m_busy || m_rebootRequestRunning || m_discardRunning)
        return;
    // Only clear the record when DNF5 holds no staged transaction any more.
    RoOffline::readStatus(this, [this](const QString &error, bool pending, const QVariantMap &state) {
        if (!error.isEmpty() || RoOffline::hasPrepared(pending, state)) {
            m_message = QStringLiteral("DNF5 hâlâ bekleyen bir işlem bildiriyor; kayıt korunuyor. ")
                        + error;
            emit changed();
            return;
        }
        if (QFile::exists(journalPath()) && !QFile::remove(journalPath())) {
            m_message = QStringLiteral("Güvenlik kaydı silinemedi.");
            emit changed();
            return;
        }
        m_outcomeUnknown = false;
        m_offlineReady = false;
        m_message.clear();
        emit changed();
        checkAvailability(m_channel);
    });
}
