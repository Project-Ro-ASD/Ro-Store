#include "FlatpakManager.h"
#include "QaMode.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QXmlStreamReader>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QUrl>
#include <QMetaObject>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <QDebug>
#include <QSysInfo>
#include <QTimer>
#include <QSocketNotifier>
#include <utility>

#include <fcntl.h>
#include <sys/ioctl.h>
#include <termios.h>
#include <unistd.h>
#include <cerrno>
#include <cstdlib>

namespace {
constexpr qsizetype MaxCapture = 3 * 1024 * 1024;
const QStringList scopes = {QStringLiteral("user"), QStringLiteral("system")};
QString scoped(const QString &scope) {
    return scope == QStringLiteral("user") ? QStringLiteral("--user") : QStringLiteral("--system");
}
QString clean(const QString &text) {
    QString value = text.trimmed();
    value.remove(QRegularExpression(QStringLiteral("[\\x00-\\x08\\x0B\\x0C\\x0E-\\x1F]")));
    return value.left(1024);
}
// Sahte terminal çifti açar (ana uç okunur, bağımlı uç çocuk sürece verilir).
bool openPtyPair(int &master, int &slave) {
    master = ::posix_openpt(O_RDWR | O_NOCTTY | O_CLOEXEC);
    if (master < 0) return false;
    char name[128];
    if (::grantpt(master) != 0 || ::unlockpt(master) != 0
        || ::ptsname_r(master, name, sizeof(name)) != 0) {
        ::close(master);
        master = -1;
        return false;
    }
    slave = ::open(name, O_RDWR | O_NOCTTY | O_CLOEXEC);
    if (slave < 0) {
        ::close(master);
        master = -1;
        return false;
    }
    struct winsize size = {40, 120, 0, 0};
    ::ioctl(master, TIOCSWINSZ, &size);
    ::fcntl(master, F_SETFL, ::fcntl(master, F_GETFL) | O_NONBLOCK);
    return true;
}
// Terminal kaçış dizilerini (CSI ve OSC) siler.
const QRegularExpression &terminalEscapes() {
    static const QRegularExpression re(QStringLiteral(
        "\\x1b\\[[0-9;?]*[ -/]*[@-~]|\\x1b\\][^\\x07\\x1b]*(?:\\x07|\\x1b\\\\)"));
    return re;
}
QVariantMap fields(const QStringList &row, const QStringList &keys, const QString &scope) {
    QVariantMap result;
    result.insert(QStringLiteral("scope"), scope);
    for (qsizetype i = 0; i < keys.size(); ++i)
        result.insert(keys.at(i), i < row.size() ? clean(row.at(i)) : QString());
    return result;
}
}

FlatpakManager::FlatpakManager(QObject *parent)
    : FlatpakManager(QStringLiteral("/usr/bin/flatpak"), parent)
{
}

FlatpakManager::FlatpakManager(const QString &program, QObject *parent)
    : QObject(parent), m_program(program)
{
    m_available = QFileInfo(program).isExecutable();
    m_outcomeUnknown = QFileInfo::exists(journalPath());
    if (m_outcomeUnknown)
        m_message = QStringLiteral("Önceki Flatpak işlemi belirsiz. İşlemleri durdurduk; önce durumu kontrol edin.");
    else if (!m_available)
        m_message = QStringLiteral("Flatpak yüklü değil. RPM işlemleriniz etkilenmez.");
    else
        m_message = QStringLiteral("Flatpak kaynakları henüz sorgulanmadı.");
}

FlatpakManager::~FlatpakManager()
{
    const auto permissionProcesses = m_permissionProcesses.values();
    for (QProcess *process : permissionProcesses) {
        process->kill();
        process->waitForFinished(1000);
    }
    // Never kill an active mutating Flatpak process or silently clear a journal.
    if (m_process && m_current.mutation) {
        m_process->setParent(nullptr);
        QObject::connect(m_process, qOverload<int, QProcess::ExitStatus>(&QProcess::finished),
                         m_process, &QObject::deleteLater);
    } else if (m_process) {
        m_process->kill();
        m_process->waitForFinished(2000);
    }
    if (m_remoteSettingsProcess && m_remoteSettingsProcess->state() != QProcess::NotRunning) {
        m_remoteSettingsProcess->kill();
        m_remoteSettingsProcess->waitForFinished(1000);
    }
    releaseLock();
}
void FlatpakManager::setTransactionManager(QObject *manager) {
    // The RPM coordinator must be bound even when a previous Flatpak
    // transaction left a recovery journal. Otherwise acknowledging recovery
    // leaves the next mutation permanently unable to acquire its lock.
    // Never switch coordinator while a Flatpak transaction is active.
    if (m_busy || m_loading || m_process) return;
    if (m_transactionManager == manager) return;
    m_transactionManager = manager;
    emit changed();
}
bool FlatpakManager::safeScope(const QString &v) { return scopes.contains(v); }
bool FlatpakManager::safeRemote(const QString &v) {
    static const QRegularExpression re(QStringLiteral("^[A-Za-z0-9][A-Za-z0-9_.-]{0,127}$"));
    return re.match(v).hasMatch();
}
bool FlatpakManager::safeAppId(const QString &v) {
    static const QRegularExpression re(QStringLiteral("^[A-Za-z0-9][A-Za-z0-9_.-]{2,255}$"));
    return re.match(v).hasMatch() && v.contains(QLatin1Char('.')) && !v.contains(QStringLiteral(".."));
}
QStringList FlatpakManager::lines(const QByteArray &data) {
    return QString::fromUtf8(data).split(QLatin1Char('\n'), Qt::SkipEmptyParts);
}
QString FlatpakManager::journalPath() const {
    return QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation)
           + QStringLiteral("/flatpak-transaction-journal.json");
}
bool FlatpakManager::writeJournal(const QString &action, const QString &scope, const QString &id) {
    const QString path = journalPath();
    if (!QDir().mkpath(QFileInfo(path).absolutePath())) return false;
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) return false;
    const QByteArray bytes = QJsonDocument(QJsonObject{
        {QStringLiteral("operation"), action},
        {QStringLiteral("scope"), scope},
        {QStringLiteral("id"), id},
        {QStringLiteral("started"), QDateTime::currentDateTimeUtc().toString(Qt::ISODate)}
    }).toJson(QJsonDocument::Compact);
    return file.write(bytes) == bytes.size() && file.commit();
}
bool FlatpakManager::acquireLock() {
    if (m_locked) return true;
    if (!m_transactionManager) return false;
    m_crossProcessLock = std::make_unique<QLockFile>(journalPath() + QStringLiteral(".lock"));
    if (!QDir().mkpath(QFileInfo(journalPath()).absolutePath()) || !m_crossProcessLock->tryLock(0)) {
        m_crossProcessLock.reset();
        return false;
    }
    bool locked = false;
    if (!QMetaObject::invokeMethod(m_transactionManager.data(), "acquireExternalOperation",
                                   Qt::DirectConnection, Q_RETURN_ARG(bool, locked),
                                   Q_ARG(QObject*, this)) || !locked)
        { m_crossProcessLock.reset(); return false; }
    m_locked = true;
    return true;
}
void FlatpakManager::releaseLock() {
    if (m_locked && m_transactionManager)
        QMetaObject::invokeMethod(m_transactionManager.data(), "releaseExternalOperation",
                                  Qt::DirectConnection, Q_ARG(QObject*, this));
    m_locked = false;
    if (m_crossProcessLock) { m_crossProcessLock->unlock(); m_crossProcessLock.reset(); }
}
void FlatpakManager::fail(const QString &message) {
    m_message = message;
    emit changed();
}
void FlatpakManager::enqueueRead(const QString &kind, const QStringList &args, int timeoutMs) {
    m_queue.enqueue(Task{kind, args, timeoutMs, false});
}
void FlatpakManager::refresh() {
    if (!m_available) { fail(QStringLiteral("Flatpak kurulu değil.")); return; }
    if (m_remoteMutationRunning) return;
    if (m_busy || m_loading || m_process) return;
    m_loading = true;
    m_recoveryChecked = false;
    m_recoveryReadFailed = false;
    m_successfulReadKinds.clear();
    m_queue.clear();
    m_sources.clear();
    m_installed.clear();
    m_updates.clear();
    for (const QString &scope : scopes) {
        enqueueRead(QStringLiteral("remotes:") + scope,
                    {scoped(scope), QStringLiteral("remotes"), QStringLiteral("--show-disabled"),
                     QStringLiteral("--columns=name,url,options")}, 25000);
        enqueueRead(QStringLiteral("installed:") + scope,
                    {scoped(scope), QStringLiteral("list"), QStringLiteral("--app"),
                     QStringLiteral("--columns=application,name,version,origin,branch,arch,size")}, 30000);
        enqueueRead(QStringLiteral("updates:") + scope,
                    {scoped(scope), QStringLiteral("remote-ls"), QStringLiteral("--updates"),
                     QStringLiteral("--columns=application,name,version,origin")}, 45000);
    }
    m_message = QStringLiteral("Flatpak kaynakları ve kurulu uygulamalar okunuyor...");
    // The inventory is incomplete until all read commands finish. Do not
    // signal a stable new revision for transiently cleared lists.
    emit changed();
    runNext();
}
void FlatpakManager::loadCatalog(const QString &scope, const QString &remote) {
    if (!safeScope(scope) || !safeRemote(remote) || m_busy || m_loading || m_process
        || m_remoteMutationRunning) return;
    if (!isRemoteEnabled(scope, remote)) { fail(QStringLiteral("Seçilen Flatpak deposu yok veya devre dışı.")); return; }
    m_catalog.clear();
    m_loading = true;
    enqueueRead(QStringLiteral("catalog:") + scope + QLatin1Char(':') + remote,
                {scoped(scope), QStringLiteral("remote-ls"), QStringLiteral("--app"),
                 QStringLiteral("--columns=application,name,version,branch"), remote}, 90000);
    m_message = QStringLiteral("Flatpak kataloğu yükleniyor...");
    emit changed();
    runNext();
}
bool FlatpakManager::hasRemote(const QString &scope, const QString &remote) const {
    for (const QVariant &v : m_sources) {
        const auto row = v.toMap();
        if (row.value(QStringLiteral("scope")) == scope && row.value(QStringLiteral("name")) == remote)
            return true;
    }
    return false;
}
bool FlatpakManager::isRemoteEnabled(const QString &scope, const QString &remote) const {
    for (const QVariant &v : m_sources) {
        const auto row = v.toMap();
        if (row.value(QStringLiteral("scope")) == scope
            && row.value(QStringLiteral("name")) == remote)
            return row.value(QStringLiteral("enabled"), true).toBool();
    }
    return false;
}
void FlatpakManager::setRemoteEnabled(const QString &scope, const QString &remote, bool enabled) {
    if (QaMode::rejectMutation("FlatpakManager::setRemoteEnabled")) return;
    if (!m_available || !safeScope(scope) || !safeRemote(remote)
        || m_busy || m_loading || m_process || m_remoteMutationRunning || m_outcomeUnknown) return;
    if (!hasRemote(scope, remote)) {
        m_remoteMutationError = QStringLiteral("Seçilen Flatpak kaynağı bulunamadı.");
        emit changed();
        return;
    }
    if (isRemoteEnabled(scope, remote) == enabled) return;
    if (scope == QStringLiteral("system") && remote == QStringLiteral("fedora")) {
        m_remoteMutationError = QStringLiteral("Flatpak sistem bileşenlerinin kaynağı kapatılamaz.");
        emit changed();
        return;
    }

    QString program = m_program;
    QStringList args;
    if (scope == QStringLiteral("user")) {
        args = {QStringLiteral("--user"), QStringLiteral("remote-modify"),
                enabled ? QStringLiteral("--enable") : QStringLiteral("--disable"), remote};
    } else {
        const QString helper = QStringLiteral("/usr/libexec/ro-store/ro-store-repo-helper");
        if (!QFileInfo::exists(QStringLiteral("/usr/bin/pkexec")) || !QFileInfo::exists(helper)) {
            m_remoteMutationError = QStringLiteral("Sistem Flatpak kaynağı ayar yardımcısı bulunamadı.");
            emit changed();
            return;
        }
        program = QStringLiteral("/usr/bin/pkexec");
        args = {helper, QStringLiteral("--set-flatpak-remote"), scope, remote,
                enabled ? QStringLiteral("--enable") : QStringLiteral("--disable")};
    }

    auto *process = new QProcess(this);
    m_remoteSettingsProcess = process;
    m_remoteMutationRunning = true;
    m_remoteMutationKey = scope + QLatin1Char(':') + remote;
    m_remoteMutationError.clear();
    emit changed();
    process->setProgram(program);
    process->setArguments(args);
    process->setStandardInputFile(QProcess::nullDevice());
    connect(process, &QProcess::errorOccurred, this, [this, process](QProcess::ProcessError error) {
        if (error != QProcess::FailedToStart) return;
        m_remoteMutationRunning = false;
        m_remoteMutationKey.clear();
        m_remoteMutationError = QStringLiteral("Flatpak kaynak ayarı başlatılamadı.");
        m_remoteSettingsProcess.clear();
        process->deleteLater();
        emit changed();
    });
    connect(process, qOverload<int, QProcess::ExitStatus>(&QProcess::finished), this,
            [this, process](int code, QProcess::ExitStatus status) {
        const QString error = QString::fromUtf8(process->readAllStandardError()).trimmed();
        m_remoteMutationRunning = false;
        m_remoteMutationKey.clear();
        m_remoteSettingsProcess.clear();
        process->deleteLater();
        if (status != QProcess::NormalExit || code != 0) {
            m_remoteMutationError = code == 126 || code == 127
                ? QStringLiteral("Yönetici yetkisi verilmedi veya işlem iptal edildi.")
                : (error.isEmpty() ? QStringLiteral("Flatpak kaynağı değiştirilemedi.") : clean(error));
            emit changed();
            return;
        }
        m_remoteMutationError.clear();
        emit changed();
        refresh();
    });
    process->start();
}
bool FlatpakManager::isCatalogApp(const QString &scope, const QString &remote, const QString &id) const {
    if (!safeScope(scope) || !safeRemote(remote) || !safeAppId(id)
        || !isRemoteEnabled(scope, remote)) return false;
    for (const QVariant &v : m_catalog) {
        const auto row = v.toMap();
        if (row.value(QStringLiteral("scope")) == scope
            && row.value(QStringLiteral("origin")) == remote
            && row.value(QStringLiteral("id")) == id) return true;
    }
    return false;
}
QVariantMap FlatpakManager::catalogApp(const QString &scope, const QString &remote, const QString &id) const {
    if (!safeScope(scope) || !safeRemote(remote) || !safeAppId(id)) return {};
    for (const QVariant &value : m_catalog) {
        const QVariantMap row = value.toMap();
        if (row.value(QStringLiteral("scope")) == scope
            && row.value(QStringLiteral("origin")) == remote
            && row.value(QStringLiteral("id")) == id)
            return row;
    }
    return {};
}
bool FlatpakManager::isInstalled(const QString &scope, const QString &id) const {
    for (const QVariant &v : m_installed) {
        const auto row = v.toMap();
        if (row.value(QStringLiteral("scope")) == scope && row.value(QStringLiteral("id")) == id) return true;
    }
    return false;
}
bool FlatpakManager::hasUpdate(const QString &scope, const QString &id) const {
    for (const QVariant &v : m_updates) {
        const auto row = v.toMap();
        if (row.value(QStringLiteral("scope")) == scope && row.value(QStringLiteral("id")) == id) return true;
    }
    return false;
}
bool FlatpakManager::startMutation(const QString &kind, const QString &scope,
                                   const QString &id, const QStringList &args) {
    // v0.7.0 release gate: only user-scoped, Flathub app installs/removals
    // and user Flathub remote-add are enabled. Do not allow internal or QML
    // callers to bypass the release restriction.
    if (QaMode::rejectMutation("FlatpakManager::startMutation")) {
        fail(QaMode::message());
        return false;
    }
    // Kullanıcı kapsamı: tüm işlemler. Sistem kapsamı (Fedora deposu, sistem Flathub):
    // yalnız kaldırma ve güncelleme; flatpak sistem yardımcısı Polkit ile yetki ister.
    static const QStringList userKinds = {
        QStringLiteral("install"), QStringLiteral("uninstall"), QStringLiteral("add-flathub"),
        QStringLiteral("update"), QStringLiteral("update-all"), QStringLiteral("remove-unused"),
        QStringLiteral("install-ref"), QStringLiteral("add-remote")};
    static const QStringList systemKinds = {
        QStringLiteral("install"), QStringLiteral("uninstall"), QStringLiteral("update"),
        QStringLiteral("update-all"), QStringLiteral("remove-unused")};
    if (!(scope == QStringLiteral("user") ? userKinds : systemKinds).contains(kind)) {
        fail(QStringLiteral("Bu Flatpak işlemi bu kapsamda desteklenmiyor."));
        return false;
    }
    if (!m_available || !safeScope(scope) || m_busy || m_loading || m_process
        || m_remoteMutationRunning || m_outcomeUnknown
        || !m_queue.isEmpty() || QFile::exists(journalPath())) { fail(QStringLiteral("İşlem başlatılamadı: önceki işlem veya güvenlik kilidi var.")); return false; }
    if (!acquireLock()) { fail(QStringLiteral("RPM işlemi etkin veya güvenlik kilidi var; Flatpak işlemi engellendi.")); return false; }
    // The journal may have been created by another Ro-Store instance while
    // this one was waiting for the cross-process lock. Recheck under lock
    // before writing: never overwrite another operation's recovery record.
    if (QFile::exists(journalPath())) {
        releaseLock();
        fail(QStringLiteral("Başka bir Flatpak işleminin güvenlik kaydı bulundu; işlem engellendi."));
        m_outcomeUnknown = true;
        emit changed();
        return false;
    }
    // Resolve the pre-update commit BEFORE persisting a mutation journal.
    // No Flatpak mutation has started yet: failure must not create a
    // confusing journal or silently discard an unremovable journal.
    const QString beforeCommit = kind == QStringLiteral("update")
        ? installedCommit(scope, id) : QString();
    if (kind == QStringLiteral("update") && beforeCommit.isEmpty()) {
        releaseLock();
        fail(QStringLiteral("Mevcut uygulama commit kimliği doğrulanamadı; güncelleme başlatılmadı."));
        return false;
    }
    if (!writeJournal(kind, scope, id)) {
        releaseLock();
        fail(QStringLiteral("Kalıcı Flatpak güvenlik kaydı yazılamadı; işlem başlatılmadı."));
        return false;
    }
    m_busy = true;
    m_verifying = false;
    m_pendingKind = kind;
    m_pendingScope = scope;
    m_pendingId = id;
    m_pendingBeforeCommit = beforeCommit;
    const QString where = scope == QStringLiteral("system") ? QStringLiteral("sistem") : QStringLiteral("kullanıcı");
    if (kind == QStringLiteral("update-all"))
        m_operationName = QStringLiteral("Flatpak güncellemeleri (%1)").arg(where);
    else if (kind == QStringLiteral("remove-unused"))
        m_operationName = QStringLiteral("Kullanılmayan Flatpak bileşenleri (%1)").arg(where);
    else if (kind == QStringLiteral("add-remote") || kind == QStringLiteral("add-flathub"))
        m_operationName = QStringLiteral("Depo ekleniyor · ") + id;
    else if (kind == QStringLiteral("uninstall"))
        m_operationName = QStringLiteral("Kaldırılıyor · ") + id;
    else if (kind == QStringLiteral("update"))
        m_operationName = QStringLiteral("Güncelleniyor · ") + id;
    else
        m_operationName = QStringLiteral("Kuruluyor · ") + id;
    m_operationStatus = QStringLiteral("Çalışıyor");
    m_operationStage = QStringLiteral("İşlem başlatıldı");
    m_operationProgress = 0;
    m_progressAvailable = false;
    m_recoveryChecked = false;
    m_outcomeUnknown = true;
    m_operationLog.clear();
    m_message = QStringLiteral("Flatpak işlemi yürütülüyor. Uygulamayı kapatmayın.");
    emit changed();
    runTask(Task{kind, args, 0, true});
    return true;
}
QString FlatpakManager::flathubScope() const {
    if (isRemoteEnabled(QStringLiteral("system"), QStringLiteral("flathub")))
        return QStringLiteral("system");
    if (isRemoteEnabled(QStringLiteral("user"), QStringLiteral("flathub")))
        return QStringLiteral("user");
    return {};
}
void FlatpakManager::install(const QString &scope, const QString &remote, const QString &id) {
    // Flathub kataloğundan, katalogun okunduğu kapsama kurulur (sistemde Flathub açıksa
    // sistem kapsamı: wheel kullanıcısına Polkit parolasız izin verir, diğerlerine sorar).
    if (remote != QStringLiteral("flathub") || scope.isEmpty() || scope != flathubScope()) {
        fail(QStringLiteral("Yalnızca açık Flathub deposundaki uygulamalar kurulabilir."));
        return;
    }
    if (!safeScope(scope) || !safeRemote(remote) || !safeAppId(id) || !hasRemote(scope, remote) || !isCatalogApp(scope, remote, id)) {
        fail(QStringLiteral("Geçersiz kapsam, uygulama kimliği veya depo.")); return;
    }
    if (isInstalled(scope, id)) {
        fail(QStringLiteral("Uygulama bu kapsamda zaten kurulu. Yeniden kurma işlemi başlatılmadı.")); return;
    }
    // Çoklu eşleşme sorusu çıkmasın diye dal biliniyorsa tam ref verilir
    // (app/<kimlik>//<dal>; mimari boş = sistem varsayılanı). Dal güvenli
    // karakterlerden oluşmuyorsa yalnız kimlik kullanılır.
    QString target = id;
    const QString branch = catalogApp(scope, remote, id).value(QStringLiteral("branch")).toString();
    static const QRegularExpression safeBranch(QStringLiteral("^[A-Za-z0-9][A-Za-z0-9._-]{0,63}$"));
    if (safeBranch.match(branch).hasMatch())
        target = QStringLiteral("app/") + id + QStringLiteral("//") + branch;
    startMutation(QStringLiteral("install"), scope, id,
                  {scoped(scope), QStringLiteral("install"), QStringLiteral("--noninteractive"),
                   QStringLiteral("--assumeyes"), remote, target});
}
void FlatpakManager::uninstall(const QString &scope, const QString &id) {
    // Her kapsam ve depodan kurulan uygulamalar kaldırılabilir (Discover'daki gibi);
    // sistem kapsamında flatpak'in kendi Polkit onayı istenir.
    if (!safeScope(scope) || !safeAppId(id) || !isInstalled(scope, id)) {
        fail(QStringLiteral("Seçilen uygulama bu kapsamda kurulu değil.")); return;
    }
    // Sistem kapsamında kaldırma wheel dışındaki kullanıcılar için Polkit parolası ister;
    // --noninteractive bu soruyu da kapatır. stdin /dev/null olduğundan başka soru takılmaz.
    QStringList args{scoped(scope), QStringLiteral("uninstall")};
    if (scope == QStringLiteral("user"))
        args << QStringLiteral("--noninteractive");
    args << QStringLiteral("--assumeyes") << id;
    startMutation(QStringLiteral("uninstall"), scope, id, args);
}
void FlatpakManager::update(const QString &scope, const QString &id) {
    if (!safeScope(scope) || !safeAppId(id) || !isInstalled(scope, id)) {
        fail(QStringLiteral("Seçilen uygulama bu kapsamda kurulu değil.")); return;
    }
    if (!hasUpdate(scope, id)) {
        fail(QStringLiteral("Bu uygulama için bekleyen güncelleme yok.")); return;
    }
    // Uygulamanın gerektirdiği runtime güncellemeleri de aynı işlemde gelir.
    startMutation(QStringLiteral("update"), scope, id,
                  {scoped(scope), QStringLiteral("update"), QStringLiteral("--noninteractive"),
                   QStringLiteral("--assumeyes"), id});
}
namespace {
// Kullanılmayan runtime temizliği. Sistem kapsamında Polkit sorusuna izin verilir
// (runtime-uninstall wheel dışında parola ister); --noninteractive onu da kapatırdı.
QStringList unusedArgs(const QString &scope) {
    QStringList args{scoped(scope), QStringLiteral("uninstall"), QStringLiteral("--unused")};
    if (scope == QStringLiteral("user"))
        args << QStringLiteral("--noninteractive");
    return args << QStringLiteral("--assumeyes");
}
} // namespace
void FlatpakManager::updateAll() {
    if (m_busy || m_loading || m_outcomeUnknown || !m_followUps.isEmpty()) {
        fail(QStringLiteral("Önceki Flatpak işlemi sürüyor.")); return;
    }
    QList<QPair<QString, QString>> chain;
    for (const QString &scope : scopes) {
        bool pending = false;
        for (const QVariant &v : std::as_const(m_updates))
            if (v.toMap().value(QStringLiteral("scope")) == scope) { pending = true; break; }
        if (!pending) continue;
        chain.append({QStringLiteral("update-all"), scope});
        chain.append({QStringLiteral("remove-unused"), scope});
    }
    if (chain.isEmpty()) {
        fail(QStringLiteral("Bekleyen Flatpak güncellemesi yok.")); return;
    }
    m_followUps = chain;
    m_updateAllRunning = true;
    startNextFollowUp();
}
void FlatpakManager::removeUnused(const QString &scope) {
    if (!safeScope(scope)) { fail(QStringLiteral("Geçersiz kapsam.")); return; }
    startMutation(QStringLiteral("remove-unused"), scope, QStringLiteral("unused.runtimes"),
                  unusedArgs(scope));
}
void FlatpakManager::startNextFollowUp() {
    if (m_followUps.isEmpty()) return;
    const auto [kind, scope] = m_followUps.takeFirst();
    bool started = false;
    if (kind == QStringLiteral("update-all"))
        started = startMutation(kind, scope, QStringLiteral("all.updates"),
                                {scoped(scope), QStringLiteral("update"),
                                 QStringLiteral("--noninteractive"), QStringLiteral("--assumeyes")});
    else
        started = startMutation(kind, scope, QStringLiteral("unused.runtimes"),
                                unusedArgs(scope));
    if (!started) {
        m_followUps.clear();
        m_updateAllRunning = false;
    }
    emit changed();
}
namespace {
// .flatpakref / .flatpakrepo anahtar dosyası: [Flatpak Ref] / [Flatpak Repo] grubu.
QVariantMap parseDescriptor(const QByteArray &data, QString *group)
{
    QVariantMap out;
    QString current;
    for (const QString &raw : QString::fromUtf8(data).split(QLatin1Char('\n'))) {
        const QString line = raw.trimmed();
        if (line.isEmpty() || line.startsWith(QLatin1Char('#')))
            continue;
        if (line.startsWith(QLatin1Char('[')) && line.endsWith(QLatin1Char(']'))) {
            current = line.mid(1, line.size() - 2);
            if (group && group->isEmpty())
                *group = current;
            continue;
        }
        const int eq = line.indexOf(QLatin1Char('='));
        if (eq <= 0 || (current != QStringLiteral("Flatpak Ref") && current != QStringLiteral("Flatpak Repo")))
            continue;
        out.insert(line.left(eq).trimmed(), line.mid(eq + 1).trimmed());
    }
    return out;
}
} // namespace
void FlatpakManager::inspectDescriptor(const QString &source) {
    m_inspected.clear();
    const QUrl url(source);
    if (url.scheme() == QStringLiteral("https")) {
        QNetworkRequest request(url);
        request.setTransferTimeout(20000);
        request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                             QNetworkRequest::NoLessSafeRedirectPolicy);
        QNetworkReply *reply = m_descriptorNetwork.get(request);
        connect(reply, &QNetworkReply::downloadProgress, reply, [reply](qint64 received, qint64) {
            if (received > 256 * 1024) reply->abort();
        });
        connect(reply, &QNetworkReply::finished, this, [this, reply, source]() {
            reply->deleteLater();
            const QByteArray data = reply->error() == QNetworkReply::NoError ? reply->readAll() : QByteArray();
            finishInspection(source, data, reply->error() == QNetworkReply::NoError
                                 ? QString() : QStringLiteral("Dosya indirilemedi: ") + reply->errorString());
        });
        return;
    }
    QFile file(source);
    if (!file.open(QIODevice::ReadOnly) || file.size() > 256 * 1024) {
        finishInspection(source, {}, QStringLiteral("Dosya okunamadı."));
        return;
    }
    finishInspection(source, file.readAll(), QString());
}
void FlatpakManager::finishInspection(const QString &source, const QByteArray &data, const QString &error) {
    QVariantMap info{{QStringLiteral("ok"), false}, {QStringLiteral("source"), source}};
    QString group;
    const QVariantMap keys = error.isEmpty() ? parseDescriptor(data, &group) : QVariantMap();
    const bool ref = group == QStringLiteral("Flatpak Ref");
    info.insert(QStringLiteral("kind"), ref ? QStringLiteral("ref") : QStringLiteral("repo"));
    const QUrl repoUrl(keys.value(QStringLiteral("Url")).toString());
    info.insert(QStringLiteral("title"), keys.value(QStringLiteral("Title")));
    info.insert(QStringLiteral("url"), repoUrl.toString());
    info.insert(QStringLiteral("homepage"), keys.value(QStringLiteral("Homepage")));
    info.insert(QStringLiteral("branch"), keys.value(QStringLiteral("Branch")));
    info.insert(QStringLiteral("isFlathub"), repoUrl.host() == QStringLiteral("dl.flathub.org"));
    const bool runtime = keys.value(QStringLiteral("IsRuntime")).toString().compare(
                             QStringLiteral("true"), Qt::CaseInsensitive) == 0;
    QString name;
    if (ref) {
        name = keys.value(QStringLiteral("Name")).toString();
    } else {
        // Depo adı dosya adından: "fedora.flatpakrepo" → "fedora".
        QString base = QFileInfo(QUrl(source).isLocalFile() ? QUrl(source).toLocalFile() : source)
                           .completeBaseName().toLower();
        base.replace(QRegularExpression(QStringLiteral("[^a-z0-9_.-]")), QStringLiteral("-"));
        name = base;
    }
    info.insert(QStringLiteral("name"), name);
    QString problem = error;
    if (problem.isEmpty() && group.isEmpty())
        problem = QStringLiteral("Geçerli bir Flatpak dosyası değil.");
    else if (problem.isEmpty() && (repoUrl.scheme() != QStringLiteral("https") || repoUrl.host().isEmpty()))
        problem = QStringLiteral("Dosyadaki depo adresi güvenli (https) değil.");
    else if (problem.isEmpty() && ref && runtime)
        problem = QStringLiteral("Yalnız uygulama içeren .flatpakref dosyaları desteklenir.");
    else if (problem.isEmpty() && ref && !safeAppId(name))
        problem = QStringLiteral("Dosyadaki uygulama kimliği geçersiz.");
    else if (problem.isEmpty() && !ref && !safeRemote(name))
        problem = QStringLiteral("Depo adı geçersiz.");
    else if (problem.isEmpty() && !ref && hasRemote(QStringLiteral("user"), name))
        problem = QStringLiteral("Bu adla bir Flatpak deposu zaten var.");
    else if (problem.isEmpty() && ref && isInstalled(QStringLiteral("user"), name))
        problem = QStringLiteral("Uygulama zaten kurulu.");
    if (problem.isEmpty()) {
        // Onaylanan içerik kurulan içerikle aynı olsun: indirileni yerel kopyadan kur.
        const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation)
                            + QStringLiteral("/flatpak-descriptors");
        const QString path = dir + QLatin1Char('/') + name + (ref ? QStringLiteral(".flatpakref")
                                                                  : QStringLiteral(".flatpakrepo"));
        QSaveFile copy(path);
        if (!QDir().mkpath(dir) || !copy.open(QIODevice::WriteOnly)
            || copy.write(data) != data.size() || !copy.commit())
            problem = QStringLiteral("Dosya kopyalanamadı.");
        else
            info.insert(QStringLiteral("localPath"), path);
    }
    info.insert(QStringLiteral("error"), problem);
    info.insert(QStringLiteral("ok"), problem.isEmpty());
    qInfo() << "FLATPAK DESCRIPTOR:" << source << (problem.isEmpty() ? QStringLiteral("ok") : problem);
    if (problem.isEmpty())
        m_inspected = info;
    emit descriptorInspected(info);
}
void FlatpakManager::applyInspected() {
    const QVariantMap info = std::exchange(m_inspected, {});
    if (!info.value(QStringLiteral("ok")).toBool()) {
        fail(QStringLiteral("Onaylanmış bir Flatpak dosyası yok.")); return;
    }
    const QString name = info.value(QStringLiteral("name")).toString();
    const QString path = info.value(QStringLiteral("localPath")).toString();
    if (info.value(QStringLiteral("kind")) == QStringLiteral("ref")) {
        startMutation(QStringLiteral("install-ref"), QStringLiteral("user"), name,
                      {QStringLiteral("--user"), QStringLiteral("install"), QStringLiteral("--noninteractive"),
                       QStringLiteral("--assumeyes"), QStringLiteral("--from"), path});
    } else {
        // remote-add --noninteractive kabul etmez; imza doğrulaması asla kapatılmaz.
        startMutation(QStringLiteral("add-remote"), QStringLiteral("user"), name,
                      {QStringLiteral("--user"), QStringLiteral("remote-add"), QStringLiteral("--if-not-exists"),
                       QStringLiteral("--from"), name, path});
    }
}
QString FlatpakManager::appstreamFile(const QString &scope) {
    const QString arch = QSysInfo::currentCpuArchitecture() == QStringLiteral("arm64")
        ? QStringLiteral("aarch64") : QStringLiteral("x86_64");
    const QString base = scope == QStringLiteral("system")
        ? QStringLiteral("/var/lib/flatpak")
        : QDir::homePath() + QStringLiteral("/.local/share/flatpak");
    for (const QString &name : {QStringLiteral("appstream.xml.gz"), QStringLiteral("appstream.xml")}) {
        const QString path = base + QStringLiteral("/appstream/flathub/") + arch
                             + QStringLiteral("/active/") + name;
        if (QFileInfo::exists(path))
            return path;
    }
    return {};
}
void FlatpakManager::refreshAppstream(const QString &scope) {
    if (!m_available || !safeScope(scope) || m_appstreamProcess
        || !isRemoteEnabled(scope, QStringLiteral("flathub")))
        return;
    auto *process = new QProcess(this);
    m_appstreamProcess = process;
    process->setProgram(m_program);
    process->setArguments({scoped(scope), QStringLiteral("update"), QStringLiteral("--appstream"),
                           QStringLiteral("--noninteractive"), QStringLiteral("flathub")});
    process->setStandardInputFile(QProcess::nullDevice());
    process->setProcessChannelMode(QProcess::MergedChannels);
    connect(process, &QProcess::finished, this, [this, process](int code, QProcess::ExitStatus status) {
        process->deleteLater();
        const bool ok = status == QProcess::NormalExit && code == 0;
        if (!ok)
            qWarning() << "FLATHUB APPSTREAM UPDATE FAILED:" << code << process->readAll().right(300);
        emit appstreamRefreshed(ok);
    });
    connect(process, &QProcess::errorOccurred, this, [this, process](QProcess::ProcessError error) {
        if (error != QProcess::FailedToStart)
            return;
        process->deleteLater();
        emit appstreamRefreshed(false);
    });
    QTimer::singleShot(10 * 60 * 1000, process, [process] {
        if (process->state() != QProcess::NotRunning) process->kill();
    });
    process->start();
}
void FlatpakManager::addFlathubUser() {
    if (hasRemote(QStringLiteral("user"), QStringLiteral("flathub"))) {
        fail(QStringLiteral("Flathub kullanıcı deposu zaten kurulu.")); return;
    }
    // flatpak remote-add does not accept --noninteractive. Use the official
    // .flatpakrepo descriptor (which includes the GPG key); never turn off
    // repository signature verification.
    startMutation(QStringLiteral("add-flathub"), QStringLiteral("user"), QStringLiteral("flathub"),
                  {QStringLiteral("--user"), QStringLiteral("remote-add"),
                   QStringLiteral("--if-not-exists"),
                   QStringLiteral("flathub"), QStringLiteral("https://dl.flathub.org/repo/flathub.flatpakrepo")});
}
void FlatpakManager::launch(const QString &scope, const QString &id) {
    if (!safeScope(scope) || !safeAppId(id) || m_busy || m_loading || m_outcomeUnknown
        || !isInstalled(scope, id)) return;
    // Launch is user-initiated, detached, and does not run through a shell.
    const bool ok = QProcess::startDetached(m_program,
                                {scoped(scope), QStringLiteral("run"), id});
    if (!ok) fail(QStringLiteral("Uygulama başlatılamadı."));
}
void FlatpakManager::runNext() {
    if (m_process || m_busy) return;
    if (m_queue.isEmpty()) { completeReads(); return; }
    runTask(m_queue.dequeue());
}
void FlatpakManager::runTask(const Task &task) {
    m_current = task;
    m_capture.clear();
    m_truncated = false;
    auto *process = new QProcess(this);
    m_process = process;
    process->setProgram(m_program);
    QStringList arguments = task.args;
    // Kurulumda yüzde için stdout/stderr sahte terminale (pty) bağlanır;
    // --noninteractive terminalde bile ilerleme çubuğunu kapattığından yalnız bu
    // durumda çıkarılır (onaylar --assumeyes ile verilir). stdin HER ZAMAN
    // /dev/null'dır: flatpak soru sorarsa (çoklu eşleşme, parola) EOF alır ya da
    // aşağıdaki istem algılayıcı süreci keser; sonsuza dek beklemez. Yeni oturum
    // (setsid) ve denetim terminali kullanılmaz; ilerleme çıktısı yalnız stdout'un
    // tty olmasına bakar (gerçek flatpak ile doğrulandı). Pty açılamazsa eski
    // boru yoluna dönülür.
    int ptySlave = -1;
    m_ptyMaster = -1;
    m_ptyTail.clear();
    m_ptyLine.clear();
    m_ptyLastFrame.clear();
    m_ptyDecoder = QStringDecoder(QStringDecoder::Utf8);
    m_stepWeights.clear();
    m_abortReason.clear();
    process->setStandardInputFile(QProcess::nullDevice());
    static const QStringList progressKinds = {QStringLiteral("install"), QStringLiteral("install-ref"),
                                              QStringLiteral("update"), QStringLiteral("update-all")};
    if (task.mutation && progressKinds.contains(task.kind)
        && openPtyPair(m_ptyMaster, ptySlave)) {
        arguments.removeAll(QStringLiteral("--noninteractive"));
        QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
        const QString term = env.value(QStringLiteral("TERM"));
        if (term.isEmpty() || term == QStringLiteral("dumb"))
            env.insert(QStringLiteral("TERM"), QStringLiteral("xterm-256color"));
        // İlerleme ve plan metni yerelden bağımsız ayrıştırılsın.
        env.insert(QStringLiteral("LC_ALL"), QStringLiteral("C"));
        env.insert(QStringLiteral("LANGUAGE"), QStringLiteral("C"));
        process->setProcessEnvironment(env);
        process->setChildProcessModifier([ptySlave]() {
            // Çocukta: yalnız 1/2 = pty (stdin QProcess tarafından /dev/null).
            ::dup2(ptySlave, 1);
            ::dup2(ptySlave, 2);
        });
        // Ana uç, süreç nesnesi silinene dek açık kalır: yönetici yok edilse bile
        // (süreç ayrılırsa) boru dolup takılmaz.
        const int master = m_ptyMaster;
        QObject::connect(process, &QObject::destroyed, [master]() { ::close(master); });
        auto *notifier = new QSocketNotifier(master, QSocketNotifier::Read, process);
        m_ptyNotifier = notifier;
        connect(notifier, &QSocketNotifier::activated, process,
                [self = QPointer<FlatpakManager>(this), process, master, notifier]() {
            if (self && self->m_process == process) {
                self->consumeOutput(process);
                return;
            }
            char sink[4096];   // yönetici gitti: çıktıyı at, süreç engellenmesin
            for (;;) {
                const ssize_t n = ::read(master, sink, sizeof(sink));
                if (n > 0) continue;
                if (n < 0 && errno == EAGAIN) break;
                notifier->setEnabled(false);   // EOF/EIO: seviye tetiklemeli meşgul döngüyü önle
                break;
            }
        });
    }
    process->setArguments(arguments);
    process->setProcessChannelMode(QProcess::MergedChannels);
    connect(process, &QProcess::readyReadStandardOutput, this, [this, process]() { consumeOutput(process); });
    connect(process, &QProcess::errorOccurred, this, [this, process](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart) {
            finishTask(process, -1, QProcess::CrashExit);
        }
    });
    connect(process, qOverload<int, QProcess::ExitStatus>(&QProcess::finished),
            this, [this, process](int code, QProcess::ExitStatus status) {
                finishTask(process, code, status);
            });
    if (!task.mutation && task.timeoutMs > 0) {
        auto *timer = new QTimer(process);
        m_timer = timer;
        timer->setSingleShot(true);
        connect(timer, &QTimer::timeout, process, [process]() {
            if (process->state() != QProcess::NotRunning) process->kill();
        });
        timer->start(task.timeoutMs);
    }
    if (task.mutation) {
        // Güvenlik zaman aşımı: ağ ya da bir istem yüzünden süreç sonsuza dek
        // sürmesin. Kesilirse sonuç belirsiz sayılır, güvenlik kaydı korunur.
        auto *timer = new QTimer(process);
        m_timer = timer;
        timer->setSingleShot(true);
        connect(timer, &QTimer::timeout, process, [this, process]() {
            if (process->state() == QProcess::NotRunning) return;
            m_abortReason = QStringLiteral("Flatpak işlemi zaman aşımına uğradı ve durduruldu.");
            process->kill();
        });
        timer->start(m_mutationTimeoutMs);
    }
    process->start();
    if (ptySlave >= 0)
        ::close(ptySlave);   // çocuk kendi kopyasını aldı; ana uç EIO ile bitişi görebilsin
}
QByteArray FlatpakManager::readPty()
{
    QByteArray data;
    char buffer[4096];
    for (;;) {
        const ssize_t n = ::read(m_ptyMaster, buffer, sizeof(buffer));
        if (n > 0) { data.append(buffer, n); continue; }
        // 0 ya da EIO: bağımlı uç kapandı. Bildirici seviye tetiklemeli olduğundan
        // devre dışı bırakılmazsa olay döngüsü meşgul döngüye girer. EAGAIN: veri yok.
        if (n == 0 || errno != EAGAIN) {
            if (m_ptyNotifier) m_ptyNotifier->setEnabled(false);
        }
        break;
    }
    // flatpak imleç konumu sorar (ESC[6n); yanıtlanmazsa bekleyebilir.
    const QByteArray query("\x1b[6n");
    for (qsizetype at = data.indexOf(query); at >= 0; at = data.indexOf(query, at + 1)) {
        const char reply[] = "\x1b[1;1R";
        if (::write(m_ptyMaster, reply, sizeof(reply) - 1) < 0) break;
    }
    return data;
}
// Ham terminal baytlarını okunur metne çevirir: kaçış dizilerini siler, "\r" ile
// üzerine yazılan ilerleme karelerini satır başında atar. Yalnız TAMAMLANAN
// satırları döndürür; yarım satır m_ptyLine'da kalır. Plan tablosundaki indirme
// boyutları adım ağırlığı olarak toplanır.
QString FlatpakManager::feedTerminal(const QByteArray &raw)
{
    QString text = m_ptyDecoder(raw);
    text.remove(terminalEscapes());
    QString completed;
    static const QRegularExpression planRow(QStringLiteral(
        "^\\s*(\\d+)\\.\\s+.*?[\\s<>~\\x{00A0}]([0-9]+(?:[.,][0-9]+)?)[\\s\\x{00A0}]*(bytes|kB|KB|MB|GB)\\s*$"));
    for (const QChar ch : text) {
        if (ch == QLatin1Char('\r')) {
            if (!m_ptyLine.trimmed().isEmpty()) m_ptyLastFrame = m_ptyLine;
            m_ptyLine.clear();
            continue;
        }
        if (ch != QLatin1Char('\n')) { m_ptyLine.append(ch); continue; }
        // Terminal satır sonu "\r\n"dir: "\r" satırı sildiği için tamamlanan metin
        // son dolu karedir.
        const QString finished = m_ptyLine.trimmed().isEmpty() ? m_ptyLastFrame : m_ptyLine;
        const auto row = planRow.match(finished);
        if (row.hasMatch() && row.captured(1).toInt() == m_stepWeights.size() + 1) {
            double size = row.captured(2).replace(QLatin1Char(','), QLatin1Char('.')).toDouble();
            const QString unit = row.captured(3);
            if (unit == QStringLiteral("kB") || unit == QStringLiteral("KB")) size *= 1e3;
            else if (unit == QStringLiteral("MB")) size *= 1e6;
            else if (unit == QStringLiteral("GB")) size *= 1e9;
            m_stepWeights.append(qMax(size, 1.0));
        }
        if (!finished.trimmed().isEmpty())
            completed += finished + QLatin1Char('\n');
        m_ptyLine.clear();
        m_ptyLastFrame.clear();
    }
    return completed;
}
// Son "Installing i/N… %P" karesinden tekdüze toplam yüzde üretir. Adımlar indirme
// boyutuyla ağırlıklandırılır (plan okunamadıysa eşit); yüzde asla geri gitmez
// ve bitişte (%100) yalnız doğrulama sonrası verilir.
void FlatpakManager::updateInstallProgress()
{
    QString tail = QString::fromUtf8(m_ptyTail);
    tail.remove(terminalEscapes());
    // Yerelden bağımsız: "<i>/<N>… <çubuk> <yüzde>%" (başlık sözcüğü aranmaz).
    static const QRegularExpression frame(QStringLiteral("(?:(\\d+)/(\\d+))?[^0-9%\\r\\n]*?(\\d{1,3})%"));
    QRegularExpressionMatch last;
    auto it = frame.globalMatch(tail);
    while (it.hasNext()) last = it.next();
    if (!last.hasMatch()) return;
    const int percent = qBound(0, last.captured(3).toInt(), 100);
    const int total = last.captured(2).isEmpty() ? 1 : last.captured(2).toInt();
    const int index = last.captured(1).isEmpty() ? 1 : last.captured(1).toInt();
    if (total < 1 || index < 1 || index > total) return;
    double overall;
    double weightSum = 0;
    for (double w : std::as_const(m_stepWeights)) weightSum += w;
    if (m_stepWeights.size() == total && weightSum > 0) {
        double done = 0;
        for (int i = 0; i < index - 1; ++i) done += m_stepWeights.at(i);
        overall = (done + m_stepWeights.at(index - 1) * percent / 100.0) / weightSum * 100.0;
    } else {
        overall = ((index - 1) + percent / 100.0) / total * 100.0;
    }
    const int value = qMin(99, static_cast<int>(overall));
    m_progressAvailable = true;
    if (value > m_operationProgress) m_operationProgress = value;
    const QString verb = m_pendingKind.startsWith(QStringLiteral("update"))
        ? QStringLiteral("Güncelleniyor") : QStringLiteral("Kuruluyor");
    m_operationStage = total > 1
        ? QStringLiteral("%1 %2/%3 · %4%").arg(verb).arg(index).arg(total).arg(percent)
        : QStringLiteral("%1 · %2%").arg(verb).arg(percent);
}
void FlatpakManager::consumeOutput(QProcess *process) {
    if (!process || process != m_process) return;
    const bool pty = m_ptyMaster >= 0;
    const QByteArray raw = pty ? readPty() : process->readAllStandardOutput();
    // pty modunda yakalanan metin temizlenmiş tamamlanmış satırlardır.
    const QByteArray chunk = pty ? feedTerminal(raw).toUtf8() : raw;
    const auto remaining = MaxCapture - m_capture.size();
    if (remaining > 0) m_capture.append(chunk.left(remaining));
    if (chunk.size() > remaining) m_truncated = true;
    if (m_current.mutation) {
        // Preserve the bounded live transaction log. clean() is intended for
        // short labels and truncates at 1024 characters, so do not use it here.
        m_operationLog = QString::fromUtf8(m_capture.right(12000));
        m_operationLog.remove(QRegularExpression(QStringLiteral("[\\x00-\\x08\\x0B\\x0C\\x0E-\\x1F]")));
        // İstem algılama: stdin /dev/null olsa da flatpak bir soru/parola isterse
            // süreç beklemesin; kesilir ve anlamlı hata verilir.
        {
            QString probe = pty ? QString::fromUtf8((m_ptyTail + raw).right(600))
                                : QString::fromUtf8(m_capture.right(600));
            probe.remove(terminalEscapes());
            static const QRegularExpression prompt(QStringLiteral(
                "\\(0 to abort\\)|Which do you want to use|[Pp]assword\\s*:|\\[[Yy]/[Nn]\\]|\\[[Nn]/[Yy]\\]|Authentication is required"));
            if (m_abortReason.isEmpty() && prompt.match(probe).hasMatch()
                && process->state() != QProcess::NotRunning) {
                m_abortReason = QStringLiteral(
                    "Flatpak etkileşimli bir soru sordu (çoklu eşleşme ya da parola); işlem iptal edildi. "
                    "Uygulamayı terminalden 'flatpak install' ile kurmayı deneyin.");
                process->kill();
            }
        }
        if (pty) {
            m_ptyTail = (m_ptyTail + raw).right(2048);
            updateInstallProgress();
            if (m_progressAvailable == false && !m_ptyLine.trimmed().isEmpty())
                m_operationStage = clean(m_ptyLine).left(160);
        } else {
            const QString normalized = QString::fromUtf8(m_capture.right(4096));
            static const QRegularExpression percent(QStringLiteral("(?:^|[^0-9])([0-9]{1,3})%"));
            auto it = percent.globalMatch(normalized);
            while (it.hasNext()) {
                const auto match = it.next();
                const int value = match.captured(1).toInt();
                if (value <= 100) { m_progressAvailable = true; m_operationProgress = value; }
            }
            const QStringList segments = normalized.split(QRegularExpression(QStringLiteral("[\\r\\n]")), Qt::SkipEmptyParts);
            if (!segments.isEmpty()) m_operationStage = clean(segments.last()).left(160);
        }
        emit changed();
    }
}
void FlatpakManager::finishTask(QProcess *process, int code, QProcess::ExitStatus status) {
    if (!process || process != m_process) return;
    consumeOutput(process);
    if (m_ptyMaster >= 0) {
        // Bitişte yarım kalan son satırı da yakala; ana uç süreç nesnesiyle kapanır.
        if (!m_ptyLine.trimmed().isEmpty() && m_capture.size() < MaxCapture)
            m_capture.append(m_ptyLine.toUtf8() + '\n');
        m_ptyLine.clear();
        m_ptyMaster = -1;
        if (auto *notifier = process->findChild<QSocketNotifier *>())
            notifier->setEnabled(false);
    }
    if (m_timer) m_timer->stop();
    m_timer.clear();
    const Task completed = m_current;
    const QByteArray output = m_capture;
    const bool successful = status == QProcess::NormalExit && code == 0 && !m_truncated;
    m_process.clear();
    process->deleteLater();
    if (completed.mutation) {
        m_busy = false;
        m_verifying = successful;
        m_operationStatus = successful ? QStringLiteral("Doğrulanıyor") : QStringLiteral("Başarısız / sonuç belirsiz");
        appendOperationLog(successful ? QStringLiteral("Flatpak komutu başarıyla tamamlandı; hedef durum doğrulanıyor.") : QStringLiteral("Flatpak komutu başarısız veya çıktı belirsiz; güvenlik kaydı korundu."));
        // Always re-check actual installed/source state before clearing the journal.
        m_message = successful
            ? QStringLiteral("Flatpak komutu tamamlandı; sonuç doğrulaması gerekiyor.")
            : (m_abortReason.isEmpty()
                   ? QStringLiteral("Flatpak işlem sonucu belirsiz veya başarısız. Güvenlik kilidi korundu.")
                   : m_abortReason + QStringLiteral(" Güvenlik kilidi korundu."));
        if (!m_abortReason.isEmpty()) {
            appendOperationLog(m_abortReason);
            m_operationStage = m_abortReason;
        }
        m_outcomeUnknown = true;
        if (!successful)
            m_followUps.clear();
        releaseLock();
        emit changed();
        refresh();
        return;
    }
    if (successful) {
        m_successfulReadKinds.insert(completed.kind);
        parseResponse(completed.kind, output);
    } else {
        m_recoveryReadFailed = true;
        m_recoveryChecked = false;
        m_message = QStringLiteral("Flatpak sorgusu başarısız: ") + clean(QString::fromUtf8(output.right(500)));
    }
    emit changed();
    runNext();
}
void FlatpakManager::parseResponse(const QString &kind, const QByteArray &output) {
    const QStringList parts = kind.split(QLatin1Char(':'));
    const QString section = parts.value(0);
    const QString scope = parts.value(1);
    const QString remote = parts.value(2);
    QStringList keys;
    if (section == QStringLiteral("remotes")) keys = {QStringLiteral("name"), QStringLiteral("url"), QStringLiteral("options")};
    if (section == QStringLiteral("installed")) keys = {QStringLiteral("id"), QStringLiteral("name"), QStringLiteral("version"), QStringLiteral("origin"), QStringLiteral("branch"), QStringLiteral("architecture"), QStringLiteral("installedSize")};
    if (section == QStringLiteral("updates")) keys = {QStringLiteral("id"), QStringLiteral("name"), QStringLiteral("version"), QStringLiteral("origin")};
    if (section == QStringLiteral("catalog")) keys = {QStringLiteral("id"), QStringLiteral("name"), QStringLiteral("version"), QStringLiteral("branch")};
    for (const QString &line : lines(output)) {
        auto columns = line.split(QLatin1Char('\t'));
        // flatpak, boş son sütunlarda (ör. remotes için seçenekler) sondaki
        // sekmeyi yazmaz; eksik son sütunlar boşla tamamlanır. Zorunlu sütun
        // sayısı: remotes için ad+url, diğerleri için tümü.
        const qsizetype required = section == QStringLiteral("remotes") ? 2 : keys.size();
        if (keys.isEmpty() || columns.size() < required || columns.size() > keys.size()) continue;
        while (columns.size() < keys.size()) columns.append(QString());
        QVariantMap row = fields(columns, keys, scope);
        if (section == QStringLiteral("catalog")) {
            row.insert(QStringLiteral("origin"), remote);
            if (safeAppId(row.value(QStringLiteral("id")).toString())) m_catalog.append(row);
        } else if (section == QStringLiteral("remotes")) {
            const QStringList options = row.value(QStringLiteral("options")).toString()
                .split(QLatin1Char(','), Qt::SkipEmptyParts);
            row.insert(QStringLiteral("enabled"), !options.contains(QStringLiteral("disabled")));
            if (safeRemote(row.value(QStringLiteral("name")).toString())) m_sources.append(row);
        } else if (section == QStringLiteral("installed")) {
            if (safeAppId(row.value(QStringLiteral("id")).toString())) m_installed.append(row);
        } else if (section == QStringLiteral("updates")) {
            if (safeAppId(row.value(QStringLiteral("id")).toString())) m_updates.append(row);
        }
    }
}
void FlatpakManager::completeReads() {
    m_loading = false;
    if (m_verifying) {
        m_verifying = false;
        if (verifiedTargetState()) {
            if (QFile::remove(journalPath())) {
                m_outcomeUnknown = false;
                m_recoveryChecked = false;
                m_operationStatus = QStringLiteral("Tamamlandı");
                m_operationStage = QStringLiteral("Gerçek Flatpak durumu doğrulandı");
                m_progressAvailable = true;
                m_operationProgress = 100;
                appendOperationLog(QStringLiteral("Doğrulama başarılı. Güvenlik kaydı otomatik kapatıldı."));
            } else {
                m_operationStatus = QStringLiteral("Doğrulandı, kayıt temizlenemedi");
                appendOperationLog(QStringLiteral("Güvenlik kaydı silinemedi; manuel inceleme gerekiyor."));
            }
        } else {
            m_operationStatus = QStringLiteral("Doğrulanamadı");
            appendOperationLog(QStringLiteral("Hedef durum doğrulanamadı; güvenlik kilidi korunuyor."));
        }
        if (m_outcomeUnknown)
            m_followUps.clear();   // zincir yalnız doğrulanmış adımdan sonra sürer
        else if (!m_followUps.isEmpty())
            QTimer::singleShot(0, this, &FlatpakManager::startNextFollowUp);
    }
    if (m_outcomeUnknown) {
        m_recoveryChecked = !m_recoveryReadFailed;
        m_message = m_recoveryReadFailed
            ? QStringLiteral("Flatpak sorgularından biri başarısız. Güvenlik kilidi korunuyor; tekrar deneyin.")
            : QStringLiteral("Flatpak bilgileri yüklendi. Önceki işlem sonucunu ayrıca kontrol edip güvenlik kaydını onaylayın.");
    } else {
        m_message = m_recoveryReadFailed
            ? QStringLiteral("Bazı Flatpak bilgileri okunamadı; listeler eksik olabilir. Yeniden deneyin.")
            : QStringLiteral("Flatpak bilgileri güncellendi.");
    }
    // Zincir bitti ya da kesildi (başarısız adım kuyruğu temizler).
    if (m_followUps.isEmpty())
        m_updateAllRunning = false;
    // This revision is consumed by QML install/update state bindings.
    // Without a new revision here, reinstalling leaves the button at "Kur"
    // even after the verified installed list is populated.
    ++m_inventoryRevision;
    emit changed();
    emit inventoryChanged();
}
bool FlatpakManager::verifiedTargetState() const
{
    if (m_pendingScope != QStringLiteral("user") && m_pendingScope != QStringLiteral("system"))
        return false;
    const QString installedRead = QStringLiteral("installed:") + m_pendingScope;
    const QString remoteRead = QStringLiteral("remotes:") + m_pendingScope;
    if (m_pendingKind == QStringLiteral("install"))
        return m_successfulReadKinds.contains(installedRead) && isInstalled(m_pendingScope, m_pendingId);
    if (m_pendingKind == QStringLiteral("uninstall"))
        return m_successfulReadKinds.contains(installedRead) && !isInstalled(m_pendingScope, m_pendingId);
    if (m_pendingKind == QStringLiteral("add-flathub"))
        return m_pendingScope == QStringLiteral("user") && m_successfulReadKinds.contains(remoteRead)
               && hasRemote(QStringLiteral("user"), QStringLiteral("flathub"));
    // Toplu güncelleme ve temizlik: komut başarıyla bitti ve envanter yeniden okundu.
    // (Güncellenemeyen sabitlenmiş/EOL bir ref listede kalabilir; bu bir hata değildir.)
    if (m_pendingKind == QStringLiteral("update-all") || m_pendingKind == QStringLiteral("remove-unused"))
        return m_successfulReadKinds.contains(installedRead)
               && m_successfulReadKinds.contains(QStringLiteral("updates:") + m_pendingScope);
    if (m_pendingKind == QStringLiteral("install-ref"))
        return m_pendingScope == QStringLiteral("user") && m_successfulReadKinds.contains(installedRead)
               && isInstalled(QStringLiteral("user"), m_pendingId);
    if (m_pendingKind == QStringLiteral("add-remote"))
        return m_pendingScope == QStringLiteral("user") && m_successfulReadKinds.contains(remoteRead)
               && hasRemote(QStringLiteral("user"), m_pendingId);
    if (m_pendingKind == QStringLiteral("update")) {
        if (!m_successfulReadKinds.contains(installedRead) || !isInstalled(m_pendingScope, m_pendingId)
            || m_pendingBeforeCommit.isEmpty()) return false;
        const QString after = installedCommit(m_pendingScope, m_pendingId);
        return !after.isEmpty() && after != m_pendingBeforeCommit;
    }
    return false;
}
QString FlatpakManager::installedCommit(const QString &scope, const QString &appId) const
{
    if (!safeScope(scope) || !safeAppId(appId)) return {};
    QProcess check;
    check.setProgram(m_program);
    check.setArguments({scoped(scope), QStringLiteral("info"), QStringLiteral("--show-commit"), appId});
    check.setStandardInputFile(QProcess::nullDevice());
    check.start();
    if (!check.waitForStarted(2000)) return {};
    if (!check.waitForFinished(6000)) {
        check.kill();
        check.waitForFinished(1000);
        return {};
    }
    if (check.exitStatus() != QProcess::NormalExit || check.exitCode() != 0) return {};
    const QString hash = QString::fromUtf8(check.readAllStandardOutput()).trimmed();
    static const QRegularExpression validHash(QStringLiteral("^[0-9a-fA-F]{40,64}$"));
    return validHash.match(hash).hasMatch() ? hash : QString();
}
void FlatpakManager::appendOperationLog(const QString &line)
{
    if (!m_operationLog.isEmpty()) m_operationLog.append(QLatin1Char('\n'));
    m_operationLog.append(line);
    if (m_operationLog.size() > 12000) m_operationLog = m_operationLog.right(12000);
}
void FlatpakManager::checkRecovery() {
    if (m_busy || m_loading || m_process || !m_outcomeUnknown) return;
    // Verification is user-assisted: a successful read does NOT prove the requested
    // mutation succeeded. The user must inspect the actual lists and operation log.
    refresh();
}
void FlatpakManager::acknowledgeRecovery() {
    if (!m_outcomeUnknown || !m_recoveryChecked || m_busy || m_loading || m_process) return;
    if (!QFile::remove(journalPath())) {
        fail(QStringLiteral("İşlem güvenlik kaydı silinemedi; kilit devam ediyor."));
        return;
    }
    m_outcomeUnknown = false;
    m_recoveryChecked = false;
    m_message = QStringLiteral("Kullanıcı onayıyla Flatpak güvenlik kilidi kaldırıldı.");
    emit changed();
}


QVariantMap FlatpakManager::metadata(const QString &appId) const
{
    return m_metadataCache.value(appId);
}

QVariantMap FlatpakManager::permissionInfo(const QString &appId) const
{
    return m_permissionsCache.value(appId);
}

void FlatpakManager::requestPermissions(const QString &scope, const QString &remote,
                                        const QString &appId)
{
    if (!m_available || !safeScope(scope)
        || remote != QStringLiteral("flathub") || !safeAppId(appId)
        || (m_permissionsCache.contains(appId)
            && m_permissionsCache.value(appId).value(QStringLiteral("status"))
               != QStringLiteral("error"))
        || (!isCatalogApp(scope, remote, appId) && !isInstalled(scope, appId)))
        return;

    m_permissionsCache.insert(appId, {{QStringLiteral("status"), QStringLiteral("loading")}});
    ++m_permissionsRevision;
    emit changed();

    auto *process = new QProcess(this);
    m_permissionProcesses.insert(process);
    process->setProgram(m_program);
    process->setArguments(isInstalled(scope, appId)
        ? QStringList{QStringLiteral("info"), scoped(scope),
                      QStringLiteral("--show-permissions"), appId}
        : QStringList{QStringLiteral("remote-info"), scoped(scope),
                      QStringLiteral("--show-metadata"), remote, appId});
    connect(process, &QProcess::errorOccurred, this,
            [this, process, appId](QProcess::ProcessError error) {
        if (error != QProcess::FailedToStart) return;
        m_permissionsCache.insert(appId, {
            {QStringLiteral("status"), QStringLiteral("error")},
            {QStringLiteral("text"), QStringLiteral("Flatpak izin sorgusu başlatılamadı.")}
        });
        ++m_permissionsRevision;
        emit changed();
        m_permissionProcesses.remove(process);
        process->deleteLater();
    });
    connect(process, qOverload<int, QProcess::ExitStatus>(&QProcess::finished), this,
            [this, process, appId](int code, QProcess::ExitStatus status) {
        QStringList details;
        bool validMetadata = false;
        if (code == 0 && status == QProcess::NormalExit) {
            const QString data = QString::fromUtf8(process->readAllStandardOutput().left(8192));
            validMetadata = !data.trimmed().isEmpty();
            bool included = false;
            for (const QString &line : data.split(QLatin1Char('\n'))) {
                if (line.startsWith(QLatin1Char('['))) {
                    included = line == QStringLiteral("[Context]")
                        || line == QStringLiteral("[Session Bus Policy]")
                        || line == QStringLiteral("[System Bus Policy]");
                    if (included) details.append(line);
                } else if (included && line.contains(QLatin1Char('=')) && details.size() < 40) {
                    details.append(clean(line).left(256));
                }
            }
        }
        const bool ready = validMetadata;
        QStringList summary;
        for (const QString &line : std::as_const(details)) {
            if (line.startsWith(QStringLiteral("shared="))) {
                if (line.contains(QStringLiteral("network"))) summary.append(QStringLiteral("İnternet erişimi"));
                if (line.contains(QStringLiteral("ipc"))) summary.append(QStringLiteral("Uygulamalar arası iletişim"));
            } else if (line.startsWith(QStringLiteral("sockets="))) {
                if (line.contains(QStringLiteral("wayland")) || line.contains(QStringLiteral("x11")))
                    summary.append(QStringLiteral("Ekran erişimi"));
                if (line.contains(QStringLiteral("pulseaudio"))) summary.append(QStringLiteral("Ses erişimi"));
                if (line.contains(QStringLiteral("cups"))) summary.append(QStringLiteral("Yazıcı erişimi"));
            } else if (line.startsWith(QStringLiteral("devices="))) {
                if (line.contains(QStringLiteral("all"))) summary.append(QStringLiteral("Tüm aygıtlara erişim"));
                else if (line.contains(QStringLiteral("dri"))) summary.append(QStringLiteral("Grafik donanımına erişim"));
            } else if (line.startsWith(QStringLiteral("filesystems=")) && line.size() > 12) {
                summary.append(QStringLiteral("Dosya ve klasör erişimi"));
            } else if (line.startsWith(QStringLiteral("persistent=")) && line.size() > 11) {
                summary.append(QStringLiteral("Kalıcı uygulama verileri"));
            } else if (line == QStringLiteral("[Session Bus Policy]")) {
                summary.append(QStringLiteral("Oturum servisleriyle iletişim"));
            } else if (line == QStringLiteral("[System Bus Policy]")) {
                summary.append(QStringLiteral("Sistem servisleriyle iletişim"));
            }
        }
        summary.removeDuplicates();
        m_permissionsCache.insert(appId, {
            {QStringLiteral("status"), ready ? QStringLiteral("ready") : QStringLiteral("error")},
            {QStringLiteral("summary"), ready ? (summary.isEmpty()
                ? QStringLiteral("Özel erişim bildirilmiyor.") : summary.join(QStringLiteral(" · ")))
                : QStringLiteral("İzin bilgileri alınamadı.")},
            {QStringLiteral("text"), ready ? (details.isEmpty()
                ? QStringLiteral("Özel izin bildirilmedi.") : details.join(QLatin1Char('\n')))
                : QStringLiteral("İzin bilgileri okunamadı. Flatpak kaynağını kontrol edin.")}
        });
        ++m_permissionsRevision;
        emit changed();
        m_permissionProcesses.remove(process);
        process->deleteLater();
    });
    QTimer::singleShot(15000, process, [process]() {
        if (process->state() != QProcess::NotRunning) process->kill();
    });
    process->start();
}

void FlatpakManager::requestMetadata(const QString &appId)
{
    if (!safeAppId(appId) || m_metadataRequested.contains(appId)
        || m_metadataRequested.size() >= 250)
        return;
    // Metadata is display-only, never trusted for a Flatpak command.
    m_metadataRequested.insert(appId);
    m_metadataCache.insert(appId, QVariantMap{{QStringLiteral("metadataStatus"), QStringLiteral("loading")}});
    ++m_metadataRevision;
    emit changed();
    m_metadataQueue.enqueue(appId);
    startNextMetadataRequest();
}

void FlatpakManager::startNextMetadataRequest()
{
    if (m_metadataActive >= 3 || m_metadataQueue.isEmpty())
        return;
    const QString id = m_metadataQueue.dequeue();
    ++m_metadataActive;
    const QUrl url(QStringLiteral("https://flathub.org/api/v2/appstream/")
                   + QString::fromLatin1(QUrl::toPercentEncoding(id)));
    QNetworkRequest request(url);
    request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("Ro-Store/0.7"));
    request.setTransferTimeout(12000);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::ManualRedirectPolicy);
    auto *reply = m_metadataNetwork.get(request);
    connect(reply, &QNetworkReply::finished, this, [this, reply, id]() {
        --m_metadataActive;
        const bool okay = reply->error() == QNetworkReply::NoError
                        && reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() == 200
                        && reply->url().scheme() == QStringLiteral("https")
                        && reply->bytesAvailable() <= 256 * 1024;
        const QByteArray content = okay ? reply->readAll() : QByteArray();
        QVariantMap meta;
        if (!content.isEmpty()) {
            const QJsonDocument document = QJsonDocument::fromJson(content);
            const QJsonObject obj = document.object();
            meta.insert(QStringLiteral("summary"), obj.value(QStringLiteral("summary")).toString().left(300));
            QString desc = obj.value(QStringLiteral("description")).toString();
            desc.replace(QRegularExpression(QStringLiteral("<[^>]*>")), QStringLiteral(" "));
            desc.replace(QStringLiteral("&amp;"), QStringLiteral("&"));
            desc.replace(QStringLiteral("&lt;"), QStringLiteral("<"));
            desc.replace(QStringLiteral("&gt;"), QStringLiteral(">"));
            desc.replace(QStringLiteral("&quot;"), QStringLiteral("\\\""));
            meta.insert(QStringLiteral("description"), desc.simplified().left(700));
            const QJsonValue icon = obj.value(QStringLiteral("icon"));
            QString iconUrl;
            if (icon.isString()) iconUrl = icon.toString();
            if (icon.isObject()) {
                const QJsonObject icons = icon.toObject();
                iconUrl = icons.value(QStringLiteral("128")).toString();
                if (iconUrl.isEmpty()) iconUrl = icons.value(QStringLiteral("64")).toString();
            }
            const QUrl iconLink(iconUrl);
            if (iconLink.scheme() == QStringLiteral("https")
                && iconLink.host() == QStringLiteral("dl.flathub.org"))
                meta.insert(QStringLiteral("iconUrl"), iconUrl);
            const QJsonArray screenshots = obj.value(QStringLiteral("screenshots")).toArray();
            QStringList images;
            auto usableImage = [](const QString &urlString) {
                const QUrl url(urlString);
                return url.isValid() && url.scheme() == QStringLiteral("https")
                       && !url.host().isEmpty() && url.userInfo().isEmpty()
                       && url.port(-1) == -1;
            };
            for (const QJsonValue &value : screenshots) {
                if (images.size() >= 4) break;
                QStringList candidates;
                if (value.isString()) {
                    candidates.append(value.toString());
                } else if (value.isObject()) {
                    const QJsonObject shot = value.toObject();
                    // Flathub API v2 uses screenshots[].sizes[] with {width,height,src}.
                    const QJsonValue sizesValue = shot.value(QStringLiteral("sizes"));
                    if (sizesValue.isArray()) {
                        const QJsonArray sizes = sizesValue.toArray();
                        for (const QJsonValue &sizeValue : sizes) {
                            const QJsonObject variant = sizeValue.toObject();
                            candidates.append(variant.value(QStringLiteral("src")).toString());
                        }
                    } else if (sizesValue.isObject()) {
                        const QJsonObject sizes = sizesValue.toObject();
                        candidates.append(sizes.value(QStringLiteral("624x351")).toString());
                        candidates.append(sizes.value(QStringLiteral("1248x702")).toString());
                    }
                    for (const QString &key : {QStringLiteral("624x351"), QStringLiteral("1248x702"),
                                               QStringLiteral("imgDesktopUrl"), QStringLiteral("url"),
                                               QStringLiteral("src"), QStringLiteral("source")}) {
                        candidates.append(shot.value(key).toString());
                    }
                }
                for (const QString &candidate : candidates) {
                    if (usableImage(candidate) && !images.contains(candidate)) {
                        images.append(candidate);
                        break;
                    }
                }
            }
            meta.insert(QStringLiteral("screenshots"), images);
        }
        meta.insert(QStringLiteral("metadataStatus"), content.isEmpty() ? QStringLiteral("error") : QStringLiteral("ready"));
        m_metadataCache.insert(id, meta);
        ++m_metadataRevision;
        emit changed();
        reply->deleteLater();
        startNextMetadataRequest();
    });
    startNextMetadataRequest();
}
