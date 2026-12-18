#include "Dnf5Backend.h"
#include "QaMode.h"

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusInterface>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QDBusPendingCall>
#include <QDBusPendingCallWatcher>
#include <QDBusReply>
#include <QDBusMetaType>
#include <QDebug>
#include <QMap>
#include <QStringList>
#include <QVariantMap>
#include <QRegularExpression>
#include <QSet>
#include <mutex>

namespace {

constexpr auto DNF5_SERVICE = "org.rpm.dnf.v0";

// Goal.resolve soğuk önbellekte depo metaverisini indirebilir; Qt D-Bus'un
// 25 sn varsayılanı yetmez. Tüm çözümleme çağrıları aynı süreyi kullanır.
constexpr int kGoalResolveTimeoutMs = 120000;
constexpr auto DNF5_ROOT_PATH = "/org/rpm/dnf/v0";
constexpr auto DNF5_SESSION_MANAGER = "org.rpm.dnf.v0.SessionManager";
constexpr auto DNF5_BASE_INTERFACE = "org.rpm.dnf.v0.Base";
constexpr auto DNF5_RPM_INTERFACE = "org.rpm.dnf.v0.rpm.Rpm";

QList<QVariantMap> readPackageArray(const QVariant &value)
{
    QList<QVariantMap> packages;

    if (!value.canConvert<QDBusArgument>()) {
        return packages;
    }

    const QDBusArgument argument = value.value<QDBusArgument>();

    argument.beginArray();

    while (!argument.atEnd()) {
        QVariantMap package;

        argument.beginMap();

        while (!argument.atEnd()) {
            QString key;
            QVariant itemValue;

            argument.beginMapEntry();
            argument >> key >> itemValue;
            argument.endMapEntry();

            package.insert(key, itemValue);
        }

        argument.endMap();

        packages.append(package);
    }

    argument.endArray();

    return packages;
}

QList<QVariantMap> readTransactionItemArray(const QVariant &value)
{
    QList<QVariantMap> items;

    if (!value.canConvert<QDBusArgument>()) {
        return items;
    }

    const QDBusArgument argument =
        value.value<QDBusArgument>();

    argument.beginArray();

    while (!argument.atEnd()) {
        QString objectType;
        QString action;
        QString reason;

        QVariantMap itemAttributes;
        QVariantMap object;

        argument.beginStructure();

        argument >> objectType;
        argument >> action;
        argument >> reason;

        argument.beginMap();

        while (!argument.atEnd()) {
            QString key;
            QVariant itemValue;

            argument.beginMapEntry();
            argument >> key >> itemValue;
            argument.endMapEntry();

            itemAttributes.insert(
                key,
                itemValue
            );
        }

        argument.endMap();

        argument.beginMap();

        while (!argument.atEnd()) {
            QString key;
            QVariant objectValue;

            argument.beginMapEntry();
            argument >> key >> objectValue;
            argument.endMapEntry();

            object.insert(
                key,
                objectValue
            );
        }

        argument.endMap();

        argument.endStructure();

        QVariantMap item;

        item.insert(
            QStringLiteral("objectType"),
            objectType
        );

        item.insert(
            QStringLiteral("action"),
            action
        );

        item.insert(
            QStringLiteral("reason"),
            reason
        );

        item.insert(
            QStringLiteral("attributes"),
            itemAttributes
        );

        item.insert(
            QStringLiteral("object"),
            object
        );

        items.append(item);
    }

    argument.endArray();

    return items;
}

}

Dnf5Backend::Dnf5Backend(QObject *parent)
    : QObject(parent)
{
    // open_session "config" seçeneği a{ss} gönderir; tür bir kez kaydedilmeli.
    // Kayıt main.cpp'ye bırakılırsa testler ve başka kullanımlar çöker.
    static std::once_flag registerOnce;
    std::call_once(registerOnce, []() { qDBusRegisterMetaType<QMap<QString, QString>>(); });
}

Dnf5Backend::~Dnf5Backend()
{
    if (sessionOpen()) {
        closeSession();
    }
}

bool Dnf5Backend::sessionOpen() const
{
    return !m_sessionPath.isEmpty();
}

QString Dnf5Backend::sessionPath() const
{
    return m_sessionPath;
}

QString Dnf5Backend::lastError() const
{
    return m_lastError;
}

bool Dnf5Backend::busy() const
{
    return m_busy;
}

Dnf5Backend::PackageState Dnf5Backend::packageState() const
{
    return m_packageState;
}

bool Dnf5Backend::closeSession()
{
    if (!sessionOpen()) {
        return true;
    }

    const QString closingSessionPath = m_sessionPath;

    QDBusConnection bus = QDBusConnection::systemBus();

    QDBusInterface manager(
        QString::fromLatin1(DNF5_SERVICE),
        QString::fromLatin1(DNF5_ROOT_PATH),
        QString::fromLatin1(DNF5_SESSION_MANAGER),
        bus
    );

    QDBusReply<bool> reply =
        manager.call(
            QStringLiteral("close_session"),
            QVariant::fromValue(QDBusObjectPath(m_sessionPath))
        );

    if (!reply.isValid()) {
        setLastError(
            QStringLiteral("DNF5 oturumu kapatılamadı: %1")
                .arg(reply.error().message())
        );
        return false;
    }

    if (!reply.value()) {
        setLastError(QStringLiteral("DNF5 oturumu kapatmayı reddetti."));
        return false;
    }

    disconnectProgressSignals(closingSessionPath);
    clearSession();
    setLastError(QString());

    return true;
}

void Dnf5Backend::queryPackage(const QString &packageName)
{
    const QString cleanName = packageName.trimmed();

    if (cleanName.isEmpty()) {
        const QString error = QStringLiteral("Paket adı boş.");
        setLastError(error);
        emit packageQueryFailed(error);
        return;
    }

    if (m_busy) {
        const QString error =
            QStringLiteral("DNF5 şu anda başka bir işlem yürütüyor.");

        setLastError(error);
        emit packageQueryFailed(error);
        return;
    }

    if (!sessionOpen()) {
        const QString error =
            QStringLiteral("DNF5 oturumu açık değil.");

        setLastError(error);
        emit packageQueryFailed(error);
        return;
    }

    QDBusInterface rpm(
        QString::fromLatin1(DNF5_SERVICE),
        m_sessionPath,
        QString::fromLatin1(DNF5_RPM_INTERFACE),
        QDBusConnection::systemBus()
    );

    if (!rpm.isValid()) {
        const QString error =
            QStringLiteral("DNF5 RPM arayüzü kullanılamıyor: %1")
                .arg(rpm.lastError().message());

        setLastError(error);
        emit packageQueryFailed(error);
        return;
    }

    QVariantMap options;

    options.insert(
        QStringLiteral("patterns"),
        QStringList { cleanName }
    );

    // Şimdilik Ro-Store kataloğundaki Ro-ASD uygulamalarını
    // yalnız Ro-ASD beta deposundan sorguluyoruz.
    options.insert(
        QStringLiteral("repo"),
        QStringList { QStringLiteral("ro-asd-beta") }
    );

    options.insert(
        QStringLiteral("scope"),
        QStringLiteral("all")
    );

    options.insert(
        QStringLiteral("latest-limit"),
        1
    );

    options.insert(
        QStringLiteral("with_src"),
        false
    );

    options.insert(
        QStringLiteral("with_provides"),
        false
    );

    options.insert(
        QStringLiteral("with_filenames"),
        false
    );

    options.insert(
        QStringLiteral("with_binaries"),
        false
    );

    options.insert(
        QStringLiteral("interactive"),
        false
    );

    options.insert(
        QStringLiteral("package_attrs"),
        QStringList {
            QStringLiteral("name"),
            QStringLiteral("epoch"),
            QStringLiteral("version"),
            QStringLiteral("release"),
            QStringLiteral("arch"),
            QStringLiteral("repo_id"),
            QStringLiteral("from_repo_id"),
            QStringLiteral("is_installed"),
            QStringLiteral("install_size"),
            QStringLiteral("download_size"),
            QStringLiteral("summary"),
            QStringLiteral("license")
        }
    );

    setBusy(true);
    setLastError(QString());

    qInfo() << "DNF5 QUERY START:" << cleanName;

    QDBusPendingCall pending =
        rpm.asyncCall(
            QStringLiteral("list"),
            options
        );

    auto *watcher =
        new QDBusPendingCallWatcher(pending, this);

    connect(
        watcher,
        &QDBusPendingCallWatcher::finished,
        this,
        [this, watcher, cleanName]() {

            setBusy(false);

            QDBusPendingReply<> reply = *watcher;

            if (reply.isError()) {
                const QString error =
                    QStringLiteral("DNF5 paket sorgusu başarısız: %1")
                        .arg(reply.error().message());

                setLastError(error);

                qWarning()
                    << "DNF5 QUERY ERROR:"
                    << error;

                emit packageQueryFailed(error);

                watcher->deleteLater();
                return;
            }

            const QDBusMessage message = watcher->reply();

            if (message.arguments().isEmpty()) {
                const QString error =
                    QStringLiteral(
                        "DNF5 paket sorgusu boş cevap döndürdü."
                    );

                setLastError(error);
                emit packageQueryFailed(error);

                watcher->deleteLater();
                return;
            }

            const QList<QVariantMap> packages =
                readPackageArray(
                    message.arguments().first()
                );

            qInfo()
                << "DNF5 QUERY RESULT COUNT:"
                << packages.size();

            if (packages.isEmpty()) {
                const QString error =
                    QStringLiteral("Paket bulunamadı: %1")
                        .arg(cleanName);

                setLastError(error);

                qWarning()
                    << "DNF5 PACKAGE NOT FOUND:"
                    << cleanName;

                emit packageQueryFailed(error);

                watcher->deleteLater();
                return;
            }

            const QVariantMap package =
                packages.first();

            qInfo() << "DNF5 PACKAGE";
            qInfo() << " name:" << package.value("name");
            qInfo() << " version:" << package.value("version");
            qInfo() << " release:" << package.value("release");
            qInfo() << " arch:" << package.value("arch");
            qInfo() << " repo:" << package.value("repo_id");
            qInfo() << " installed:" << package.value("is_installed");
            qInfo() << " download size:" << package.value("download_size");
            qInfo() << " install size:" << package.value("install_size");
            qInfo() << " summary:" << package.value("summary");

            setLastError(QString());

            emit packageQueryFinished(package);

            watcher->deleteLater();
        }
    );
}


void Dnf5Backend::queryInstalledPackage(const QString &packageName)
{
    const QString cleanName = packageName.trimmed();

    if (cleanName.isEmpty()) {
        const QString error = QStringLiteral("Paket adı boş.");
        setLastError(error);
        emit installedPackageQueryFailed(error);
        return;
    }

    if (m_busy) {
        const QString error =
            QStringLiteral("DNF5 şu anda başka bir işlem yürütüyor.");

        setLastError(error);
        emit installedPackageQueryFailed(error);
        return;
    }

    if (!sessionOpen()) {
        const QString error =
            QStringLiteral("DNF5 oturumu açık değil.");

        setLastError(error);
        emit installedPackageQueryFailed(error);
        return;
    }

    QDBusInterface rpm(
        QString::fromLatin1(DNF5_SERVICE),
        m_sessionPath,
        QString::fromLatin1(DNF5_RPM_INTERFACE),
        QDBusConnection::systemBus()
    );

    if (!rpm.isValid()) {
        const QString error =
            QStringLiteral("DNF5 RPM arayüzü kullanılamıyor: %1")
                .arg(rpm.lastError().message());

        setLastError(error);
        emit installedPackageQueryFailed(error);
        return;
    }

    QVariantMap options;

    options.insert(
        QStringLiteral("patterns"),
        QStringList { cleanName }
    );

    options.insert(
        QStringLiteral("scope"),
        QStringLiteral("installed")
    );

    options.insert(
        QStringLiteral("latest-limit"),
        1
    );

    options.insert(
        QStringLiteral("with_src"),
        false
    );

    options.insert(
        QStringLiteral("with_provides"),
        false
    );

    options.insert(
        QStringLiteral("with_filenames"),
        false
    );

    options.insert(
        QStringLiteral("with_binaries"),
        false
    );

    options.insert(
        QStringLiteral("interactive"),
        false
    );

    options.insert(
        QStringLiteral("package_attrs"),
        QStringList {
            QStringLiteral("name"),
            QStringLiteral("epoch"),
            QStringLiteral("version"),
            QStringLiteral("release"),
            QStringLiteral("arch"),
            QStringLiteral("repo_id"),
            QStringLiteral("from_repo_id"),
            QStringLiteral("is_installed"),
            QStringLiteral("install_size"),
            QStringLiteral("summary")
        }
    );

    setBusy(true);
    setLastError(QString());

    qInfo() << "DNF5 INSTALLED QUERY START:" << cleanName;

    QDBusPendingCall pending =
        rpm.asyncCall(
            QStringLiteral("list"),
            options
        );

    auto *watcher =
        new QDBusPendingCallWatcher(pending, this);

    connect(
        watcher,
        &QDBusPendingCallWatcher::finished,
        this,
        [this, watcher, cleanName]() {

            setBusy(false);

            QDBusPendingReply<> reply = *watcher;

            if (reply.isError()) {
                const QString error =
                    QStringLiteral("DNF5 kurulu paket sorgusu başarısız: %1")
                        .arg(reply.error().message());

                setLastError(error);

                qWarning()
                    << "DNF5 INSTALLED QUERY ERROR:"
                    << error;

                emit installedPackageQueryFailed(error);

                watcher->deleteLater();
                return;
            }

            const QDBusMessage message = watcher->reply();

            if (message.arguments().isEmpty()) {
                const QString error =
                    QStringLiteral(
                        "DNF5 kurulu paket sorgusu boş cevap döndürdü."
                    );

                setLastError(error);
                emit installedPackageQueryFailed(error);

                watcher->deleteLater();
                return;
            }

            const QList<QVariantMap> packages =
                readPackageArray(
                    message.arguments().first()
                );

            QVariantMap installedPackage;

            for (const QVariantMap &package : packages) {
                if (package.value(QStringLiteral("name")).toString() ==
                        cleanName &&
                    package.value(QStringLiteral("is_installed")).toBool()) {

                    installedPackage = package;
                    break;
                }
            }

            if (installedPackage.isEmpty()) {
                qInfo()
                    << "DNF5 INSTALLED:"
                    << cleanName
                    << "NOT INSTALLED";

                setLastError(QString());

                emit installedPackageQueryFinished(QVariantMap{});

                watcher->deleteLater();
                return;
            }

            qInfo() << "DNF5 INSTALLED PACKAGE";
            qInfo()
                << " name:"
                << installedPackage.value("name");
            qInfo()
                << " version:"
                << installedPackage.value("version");
            qInfo()
                << " release:"
                << installedPackage.value("release");
            qInfo()
                << " arch:"
                << installedPackage.value("arch");
            qInfo()
                << " repo:"
                << installedPackage.value("repo_id");
            qInfo()
                << " from repo:"
                << installedPackage.value("from_repo_id");
            qInfo()
                << " installed:"
                << installedPackage.value("is_installed");

            setLastError(QString());

            emit installedPackageQueryFinished(installedPackage);

            watcher->deleteLater();
        }
    );
}


void Dnf5Backend::queryUpgradePackage(const QString &packageName)
{
    const QString cleanName = packageName.trimmed();

    if (cleanName.isEmpty()) {
        const QString error = QStringLiteral("Paket adı boş.");
        setLastError(error);
        emit upgradePackageQueryFailed(error);
        return;
    }

    if (m_busy) {
        const QString error =
            QStringLiteral("DNF5 şu anda başka bir işlem yürütüyor.");

        setLastError(error);
        emit upgradePackageQueryFailed(error);
        return;
    }

    if (!sessionOpen()) {
        const QString error =
            QStringLiteral("DNF5 oturumu açık değil.");

        setLastError(error);
        emit upgradePackageQueryFailed(error);
        return;
    }

    QDBusInterface rpm(
        QString::fromLatin1(DNF5_SERVICE),
        m_sessionPath,
        QString::fromLatin1(DNF5_RPM_INTERFACE),
        QDBusConnection::systemBus()
    );

    if (!rpm.isValid()) {
        const QString error =
            QStringLiteral("DNF5 RPM arayüzü kullanılamıyor: %1")
                .arg(rpm.lastError().message());

        setLastError(error);
        emit upgradePackageQueryFailed(error);
        return;
    }

    QVariantMap options;

    options.insert(
        QStringLiteral("patterns"),
        QStringList { cleanName }
    );

    options.insert(
        QStringLiteral("scope"),
        QStringLiteral("upgrades")
    );

    options.insert(
        QStringLiteral("repo"),
        QStringList { QStringLiteral("ro-asd-beta") }
    );

    options.insert(
        QStringLiteral("latest-limit"),
        1
    );

    options.insert(
        QStringLiteral("with_src"),
        false
    );

    options.insert(
        QStringLiteral("with_provides"),
        false
    );

    options.insert(
        QStringLiteral("with_filenames"),
        false
    );

    options.insert(
        QStringLiteral("with_binaries"),
        false
    );

    options.insert(
        QStringLiteral("interactive"),
        false
    );

    options.insert(
        QStringLiteral("package_attrs"),
        QStringList {
            QStringLiteral("name"),
            QStringLiteral("epoch"),
            QStringLiteral("version"),
            QStringLiteral("release"),
            QStringLiteral("arch"),
            QStringLiteral("repo_id"),
            QStringLiteral("download_size"),
            QStringLiteral("install_size"),
            QStringLiteral("summary")
        }
    );

    setBusy(true);
    setLastError(QString());

    qInfo() << "DNF5 UPGRADE QUERY START:" << cleanName;

    QDBusPendingCall pending =
        rpm.asyncCall(
            QStringLiteral("list"),
            options
        );

    auto *watcher =
        new QDBusPendingCallWatcher(pending, this);

    connect(
        watcher,
        &QDBusPendingCallWatcher::finished,
        this,
        [this, watcher, cleanName]() {

            setBusy(false);

            QDBusPendingReply<> reply = *watcher;

            if (reply.isError()) {
                const QString error =
                    QStringLiteral("DNF5 güncelleme sorgusu başarısız: %1")
                        .arg(reply.error().message());

                setLastError(error);

                qWarning()
                    << "DNF5 UPGRADE QUERY ERROR:"
                    << error;

                emit upgradePackageQueryFailed(error);

                watcher->deleteLater();
                return;
            }

            const QDBusMessage message = watcher->reply();

            if (message.arguments().isEmpty()) {
                const QString error =
                    QStringLiteral(
                        "DNF5 güncelleme sorgusu boş cevap döndürdü."
                    );

                setLastError(error);
                emit upgradePackageQueryFailed(error);

                watcher->deleteLater();
                return;
            }

            const QList<QVariantMap> packages =
                readPackageArray(
                    message.arguments().first()
                );

            if (packages.isEmpty()) {
                qInfo()
                    << "DNF5 UPGRADE:"
                    << cleanName
                    << "NO UPDATE";

                setLastError(QString());

                emit upgradePackageQueryFinished(QVariantMap{});

                watcher->deleteLater();
                return;
            }

            const QVariantMap package = packages.first();

            qInfo() << "DNF5 UPGRADE AVAILABLE";
            qInfo() << " name:" << package.value("name");
            qInfo() << " version:" << package.value("version");
            qInfo() << " release:" << package.value("release");
            qInfo() << " arch:" << package.value("arch");
            qInfo() << " repo:" << package.value("repo_id");

            setLastError(QString());

            emit upgradePackageQueryFinished(package);

            watcher->deleteLater();
        }
    );
}


void Dnf5Backend::queryPackageState(const QString &packageName)
{
    const QString cleanName = packageName.trimmed();

    if (cleanName.isEmpty()) {
        const QString error = QStringLiteral("Paket adı boş.");
        setLastError(error);
        return;
    }

    if (m_busy) {
        setLastError(
            QStringLiteral("DNF5 şu anda başka bir işlem yürütüyor.")
        );
        return;
    }

    m_stateAvailablePackage.clear();
    m_stateInstalledPackage.clear();

    setPackageState(PackageState::Unknown);

    auto *availableConnection =
        new QMetaObject::Connection;

    *availableConnection = connect(
        this,
        &Dnf5Backend::packageQueryFinished,
        this,
        [this, cleanName, availableConnection](const QVariantMap &package) {

            disconnect(*availableConnection);
            delete availableConnection;

            m_stateAvailablePackage = package;

            auto *installedConnection =
                new QMetaObject::Connection;

            *installedConnection = connect(
                this,
                &Dnf5Backend::installedPackageQueryFinished,
                this,
                [this, cleanName, installedConnection](
                    const QVariantMap &installedPackage
                ) {

                    disconnect(*installedConnection);
                    delete installedConnection;

                    m_stateInstalledPackage = installedPackage;

                    if (installedPackage.isEmpty()) {
                        setPackageState(PackageState::NotInstalled);

                        qInfo()
                            << "DNF5 PACKAGE STATE:"
                            << "NOT_INSTALLED";

                        emit packageStateQueryFinished(
                            PackageState::NotInstalled,
                            m_stateAvailablePackage,
                            QVariantMap{},
                            QVariantMap{}
                        );

                        return;
                    }

                    auto *upgradeConnection =
                        new QMetaObject::Connection;

                    *upgradeConnection = connect(
                        this,
                        &Dnf5Backend::upgradePackageQueryFinished,
                        this,
                        [this, upgradeConnection](
                            const QVariantMap &upgradePackage
                        ) {

                            disconnect(*upgradeConnection);
                            delete upgradeConnection;

                            if (upgradePackage.isEmpty()) {
                                setPackageState(
                                    PackageState::Installed
                                );

                                qInfo()
                                    << "DNF5 PACKAGE STATE:"
                                    << "INSTALLED";

                                emit packageStateQueryFinished(
                                    PackageState::Installed,
                                    m_stateAvailablePackage,
                                    m_stateInstalledPackage,
                                    QVariantMap{}
                                );
                            } else {
                                setPackageState(
                                    PackageState::UpdateAvailable
                                );

                                qInfo()
                                    << "DNF5 PACKAGE STATE:"
                                    << "UPDATE_AVAILABLE";

                                emit packageStateQueryFinished(
                                    PackageState::UpdateAvailable,
                                    m_stateAvailablePackage,
                                    m_stateInstalledPackage,
                                    upgradePackage
                                );
                            }
                        }
                    );

                    queryUpgradePackage(cleanName);
                }
            );

            queryInstalledPackage(cleanName);
        }
    );

    ensureSessionAsync(
        [this, cleanName](bool success) {
            if (!success) {
                qWarning()
                    << "DNF5 PACKAGE STATE ERROR:"
                    << m_lastError;
                return;
            }

            queryPackage(cleanName);
        }
    );
}



void Dnf5Backend::resolveSystemUpdates(const QStringList &exactNevras)
{
    // One complete DNF5 goal: every requested update and all dependencies
    // are resolved together; this method NEVER executes an RPM transaction.
    if (m_busy || exactNevras.isEmpty() || exactNevras.size() > 500) {
        emit systemUpdatesResolveFailed(
            QStringLiteral("Güncelleme isteği boş, aşırı büyük veya DNF5 meşgul."));
        return;
    }
    static const QRegularExpression safe(
        QStringLiteral("^[A-Za-z0-9][A-Za-z0-9_.+\\-:~]{0,240}$"));
    QSet<QString> seen;
    for (const QString &nevra : exactNevras) {
        if (!safe.match(nevra).hasMatch() || seen.contains(nevra)) {
            emit systemUpdatesResolveFailed(
                QStringLiteral("Güncelleme paket kimliği geçersiz veya tekrarlı."));
            return;
        }
        seen.insert(nevra);
    }
    ensureSessionAsync([this, exactNevras](bool success) {
        if (!success) {
            emit systemUpdatesResolveFailed(m_lastError);
            return;
        }
        // A previously abandoned/read-only goal must never contaminate
        // the next update selection. Reset the same DNF5 session goal first.
        QDBusInterface goal(QString::fromLatin1(DNF5_SERVICE), m_sessionPath,
                            QStringLiteral("org.rpm.dnf.v0.Goal"),
                            QDBusConnection::systemBus());
        if (!goal.isValid()) {
            emit systemUpdatesResolveFailed(
                QStringLiteral("DNF5 Goal arayüzü bulunamadı: ") + goal.lastError().message());
            return;
        }
        setBusy(true);
        auto *reset = new QDBusPendingCallWatcher(
            goal.asyncCall(QStringLiteral("reset")), this);
        connect(reset, &QDBusPendingCallWatcher::finished, this,
                [this, reset, exactNevras]() {
            QDBusPendingReply<> resetReply = *reset;
            reset->deleteLater();
            if (resetReply.isError()) {
                setBusy(false);
                emit systemUpdatesResolveFailed(
                    QStringLiteral("Eski DNF5 hedefi sıfırlanamadı; yeni plan engellendi: ")
                    + resetReply.error().message());
                return;
            }
            QDBusInterface rpm(QString::fromLatin1(DNF5_SERVICE), m_sessionPath,
                               QString::fromLatin1(DNF5_RPM_INTERFACE),
                               QDBusConnection::systemBus());
            if (!rpm.isValid()) {
                setBusy(false);
                emit systemUpdatesResolveFailed(
                    QStringLiteral("DNF5 RPM arayüzü bulunamadı: ")
                    + rpm.lastError().message());
                return;
            }
            auto *mark = new QDBusPendingCallWatcher(
                rpm.asyncCall(QStringLiteral("upgrade"), exactNevras, QVariantMap{}), this);
            connect(mark, &QDBusPendingCallWatcher::finished, this, [this, mark]() {
            QDBusPendingReply<> reply = *mark;
            mark->deleteLater();
            if (reply.isError()) {
                setBusy(false);
                emit systemUpdatesResolveFailed(
                    QStringLiteral("DNF5 güncelleme hedefi oluşturulamadı: ")
                    + reply.error().message());
                return;
            }
            resolveMarkedGoal();
        });
        });
    });
}

void Dnf5Backend::resolveMarkedGoal()
{
    // Resolves whatever the session goal holds and reports the whole plan.
    QDBusInterface goal(QString::fromLatin1(DNF5_SERVICE), m_sessionPath,
                        QStringLiteral("org.rpm.dnf.v0.Goal"),
                        QDBusConnection::systemBus());
    if (!goal.isValid()) {
        setBusy(false);
        emit systemUpdatesResolveFailed(
            QStringLiteral("DNF5 bağımlılık çözücüsü kullanılamıyor."));
        return;
    }
    goal.setTimeout(kGoalResolveTimeoutMs);
    auto *resolve = new QDBusPendingCallWatcher(
        goal.asyncCall(QStringLiteral("resolve"), QVariantMap{
            {QStringLiteral("interactive"), false}}), this);
    connect(resolve, &QDBusPendingCallWatcher::finished,
            this, [this, resolve]() {
        QDBusPendingReply<> result = *resolve;
        const QDBusMessage message = resolve->reply();
        resolve->deleteLater();
        setBusy(false);
        if (result.isError() || message.arguments().size() < 2) {
            emit systemUpdatesResolveFailed(QStringLiteral("DNF5 planı çözülemedi: ")
                + result.error().message());
            return;
        }
        bool ok = false;
        const uint code = message.arguments().at(1).toUInt(&ok);
        if (!ok || code != 0) {
            emit systemUpdatesResolveFailed(
                QStringLiteral("DNF5 bağımlılık çözümlemesi güvenli sonuç vermedi (kod %1).")
                    .arg(code));
            return;
        }
        const QList<QVariantMap> items =
            readTransactionItemArray(message.arguments().at(0));
        if (items.isEmpty()) {
            emit systemUpdatesResolveFailed(
                QStringLiteral("DNF5 boş işlem planı döndürdü."));
            return;
        }
        QVariantList plan;
        qulonglong downloadBytes = 0;
        for (const QVariantMap &item : items) {
            plan.append(item);
            const QString action = item.value(QStringLiteral("action")).toString();
            if (action == QStringLiteral("Remove") ||
                action == QStringLiteral("Replaced") ||
                action == QStringLiteral("Reason Change"))
                continue;
            const QVariantMap object = item.value(QStringLiteral("object")).toMap();
            QVariant size = object.value(QStringLiteral("download_size"));
            if (!size.isValid() || !size.toULongLong())
                size = object.value(QStringLiteral("package_size"));
            downloadBytes += size.toULongLong();
        }
        qInfo() << "SYSTEM UPDATE SINGLE DNF5 GOAL RESOLVED:"
                << items.size() << "items," << downloadBytes << "estimated bytes";
        emit systemUpdatesResolved(plan, downloadBytes);
    });
}

void Dnf5Backend::setTargetReleasever(const QString &release)
{
    // A session already opened for the installed release must not be reused.
    if (sessionOpen() || m_sessionOpening) {
        setLastError(QStringLiteral("DNF5 oturumu açıkken hedef sürüm değiştirilemez."));
        return;
    }
    m_targetReleasever = release;
}

void Dnf5Backend::resolveReleaseUpgrade()
{
    if (m_busy || m_targetReleasever.isEmpty()) {
        emit systemUpdatesResolveFailed(
            QStringLiteral("Sürüm yükseltme hedefi yok veya DNF5 meşgul."));
        return;
    }
    ensureSessionAsync([this](bool success) {
        if (!success) {
            emit systemUpdatesResolveFailed(m_lastError);
            return;
        }
        QDBusInterface goal(QString::fromLatin1(DNF5_SERVICE), m_sessionPath,
                            QStringLiteral("org.rpm.dnf.v0.Goal"),
                            QDBusConnection::systemBus());
        if (!goal.isValid()) {
            emit systemUpdatesResolveFailed(
                QStringLiteral("DNF5 Goal arayüzü bulunamadı: ") + goal.lastError().message());
            return;
        }
        setBusy(true);
        auto *reset = new QDBusPendingCallWatcher(goal.asyncCall(QStringLiteral("reset")), this);
        connect(reset, &QDBusPendingCallWatcher::finished, this, [this, reset]() {
            QDBusPendingReply<> resetReply = *reset;
            reset->deleteLater();
            if (resetReply.isError()) {
                setBusy(false);
                emit systemUpdatesResolveFailed(
                    QStringLiteral("Eski DNF5 hedefi sıfırlanamadı; yükseltme planı engellendi: ")
                    + resetReply.error().message());
                return;
            }
            QDBusInterface rpm(QString::fromLatin1(DNF5_SERVICE), m_sessionPath,
                               QString::fromLatin1(DNF5_RPM_INTERFACE),
                               QDBusConnection::systemBus());
            if (!rpm.isValid()) {
                setBusy(false);
                emit systemUpdatesResolveFailed(
                    QStringLiteral("DNF5 RPM arayüzü bulunamadı: ") + rpm.lastError().message());
                return;
            }
            // dnf5daemon refuses a releasever equal to the installed one and stores the
            // session releasever as the offline transaction's target release.
            auto *mark = new QDBusPendingCallWatcher(
                rpm.asyncCall(QStringLiteral("system_upgrade"), QVariantMap{
                    {QStringLiteral("mode"), QStringLiteral("distrosync")},
                    {QStringLiteral("interactive"), false}}), this);
            connect(mark, &QDBusPendingCallWatcher::finished, this, [this, mark]() {
                QDBusPendingReply<> reply = *mark;
                mark->deleteLater();
                if (reply.isError()) {
                    setBusy(false);
                    emit systemUpdatesResolveFailed(
                        QStringLiteral("DNF5 sürüm yükseltme hedefi oluşturulamadı: ")
                        + reply.error().message());
                    return;
                }
                resolveMarkedGoal();
            });
        });
    });
}

void Dnf5Backend::resolveTransaction(
    const QString &packageName,
    TransactionOperation operation,
    const QString &repositoryId
)
{
    const QString cleanName = packageName.trimmed();

    if (cleanName.isEmpty()) {
        const QString error =
            QStringLiteral("Paket adı boş.");

        setLastError(error);

        emit transactionResolveFailed(
            operation,
            cleanName,
            error
        );

        return;
    }

    if (m_busy) {
        const QString error =
            QStringLiteral(
                "DNF5 şu anda başka bir işlem yürütüyor."
            );

        setLastError(error);

        emit transactionResolveFailed(
            operation,
            cleanName,
            error
        );

        return;
    }

    ensureSessionAsync(
        [this, cleanName, operation, repositoryId](bool success) {
            if (!success) {
                emit transactionResolveFailed(
                    operation,
                    cleanName,
                    m_lastError
                );
                return;
            }

            QDBusInterface rpm(
                QString::fromLatin1(DNF5_SERVICE),
                m_sessionPath,
                QString::fromLatin1(DNF5_RPM_INTERFACE),
                QDBusConnection::systemBus()
            );

            if (!rpm.isValid()) {
                const QString error =
                    QStringLiteral(
                        "DNF5 RPM arayüzü kullanılamıyor: %1"
                    ).arg(
                        rpm.lastError().message()
                    );

                setLastError(error);

                emit transactionResolveFailed(
                    operation,
                    cleanName,
                    error
                );

                return;
            }

            QString method;
            QVariantMap operationOptions;

            switch (operation) {
            case TransactionOperation::Install:
                method = QStringLiteral("install");

                if (!repositoryId.isEmpty())
                    operationOptions.insert(
                        QStringLiteral("repo_ids"),
                        QStringList { repositoryId }
                    );
                break;

            case TransactionOperation::Remove:
                method = QStringLiteral("remove");
                break;

            case TransactionOperation::Upgrade:
                method = QStringLiteral("upgrade");

                if (!repositoryId.isEmpty())
                    operationOptions.insert(
                        QStringLiteral("repo_ids"),
                        QStringList { repositoryId }
                    );
                break;
            }

            setBusy(true);
            setLastError(QString());

            qInfo()
                << "DNF5 TRANSACTION MARK:"
                << method
                << cleanName;

            QDBusPendingCall pending =
                rpm.asyncCall(
                    method,
                    QStringList { cleanName },
                    operationOptions
                );

            auto *markWatcher =
                new QDBusPendingCallWatcher(
                    pending,
                    this
                );

            connect(
                markWatcher,
                &QDBusPendingCallWatcher::finished,
                this,
                [this,
                 markWatcher,
                 cleanName,
                 operation]() {

                    QDBusPendingReply<> markReply =
                        *markWatcher;

                    if (markReply.isError()) {
                        const QString error =
                            QStringLiteral(
                                "DNF5 transaction hazırlığı başarısız: %1"
                            ).arg(
                                markReply.error().message()
                            );

                        setBusy(false);
                        setLastError(error);

                        qWarning()
                            << "DNF5 TRANSACTION MARK ERROR:"
                            << error;

                        emit transactionResolveFailed(
                            operation,
                            cleanName,
                            error
                        );

                        markWatcher->deleteLater();
                        return;
                    }

                    markWatcher->deleteLater();

                    QDBusInterface goal(
                        QString::fromLatin1(DNF5_SERVICE),
                        m_sessionPath,
                        QStringLiteral(
                            "org.rpm.dnf.v0.Goal"
                        ),
                        QDBusConnection::systemBus()
                    );

                    if (!goal.isValid()) {
                        const QString error =
                            QStringLiteral(
                                "DNF5 Goal arayüzü kullanılamıyor: %1"
                            ).arg(
                                goal.lastError().message()
                            );

                        setBusy(false);
                        setLastError(error);

                        emit transactionResolveFailed(
                            operation,
                            cleanName,
                            error
                        );

                        return;
                    }

                    QVariantMap resolveOptions;

                    resolveOptions.insert(
                        QStringLiteral("interactive"),
                        false
                    );

                    // Kaldırmada, kaldırılan pakete bağımlı kurulu paketler de (ör. kate ile
                    // gelen kate-krunner-plugin) plana alınmalıdır; aksi hâlde dnf5 isteği
                    // "conflicting requests" ile reddeder. `dnf remove` ile aynı davranış.
                    // Korunan paketler (protected_packages) dnf5 tarafından yine engellenir.
                    if (operation == TransactionOperation::Remove)
                        resolveOptions.insert(QStringLiteral("allow_erasing"), true);

                    goal.setTimeout(kGoalResolveTimeoutMs);

                    qInfo()
                        << "DNF5 RESOLVE START:"
                        << cleanName;

                    QDBusPendingCall resolvePending =
                        goal.asyncCall(
                            QStringLiteral("resolve"),
                            resolveOptions
                        );

                    auto *resolveWatcher =
                        new QDBusPendingCallWatcher(
                            resolvePending,
                            this
                        );

                    connect(
                        resolveWatcher,
                        &QDBusPendingCallWatcher::finished,
                        this,
                        [this,
                         resolveWatcher,
                         cleanName,
                         operation]() {

                            setBusy(false);

                            QDBusPendingReply<> reply =
                                *resolveWatcher;

                            if (reply.isError()) {
                                QString error =
                                    QStringLiteral(
                                        "DNF5 resolve başarısız: %1"
                                    ).arg(
                                        reply.error().message()
                                    );
                                // Etkin bir depo yüklenemezse (ör. Ro-ASD GPG anahtar
                                // dosyaları /etc/pki/rpm-gpg altında yok) dnf5daemon
                                // yalnızca bu kısa iletiyi verir; kullanıcıya yol göster.
                                if (reply.error().message().contains(
                                        QStringLiteral("Cannot load repositories"))) {
                                    error += QStringLiteral(
                                        "\nEtkin bir yazılım deposu yüklenemedi (ör. depo GPG "
                                        "anahtarı eksik ya da depoya erişilemiyor). Kaynaklar "
                                        "sayfasından ilgili depoyu kapatın ya da ro-asd-repos "
                                        "paketini yeniden kurun.");
                                }

                                setLastError(error);

                                qWarning()
                                    << "DNF5 RESOLVE ERROR:"
                                    << error;

                                emit transactionResolveFailed(
                                    operation,
                                    cleanName,
                                    error
                                );

                                resolveWatcher->deleteLater();
                                return;
                            }

                            const QDBusMessage message =
                                resolveWatcher->reply();

                            const QList<QVariant> arguments =
                                message.arguments();

                            if (arguments.size() < 2) {
                                const QString error =
                                    QStringLiteral(
                                        "DNF5 resolve beklenmeyen cevap döndürdü."
                                    );

                                setLastError(error);

                                emit transactionResolveFailed(
                                    operation,
                                    cleanName,
                                    error
                                );

                                resolveWatcher->deleteLater();
                                return;
                            }

                            const QList<QVariantMap> transactionItems =
                                readTransactionItemArray(
                                    arguments.at(0)
                                );

                            qInfo()
                                << "DNF5 TRANSACTION ITEM COUNT:"
                                << transactionItems.size();

                            QVariantList resolvedItems;
                            qulonglong totalDownloadBytes = 0;

                            for (const QVariantMap &item : transactionItems) {
                                resolvedItems.append(item);

                                const QVariantMap object =
                                    item.value(
                                        QStringLiteral("object")
                                    ).toMap();

                                qInfo()
                                    << "DNF5 TRANSACTION ITEM";

                                qInfo()
                                    << " type:"
                                    << item.value(
                                        QStringLiteral("objectType")
                                    );

                                qInfo()
                                    << " action:"
                                    << item.value(
                                        QStringLiteral("action")
                                    );

                                qInfo()
                                    << " reason:"
                                    << item.value(
                                        QStringLiteral("reason")
                                    );

                                qInfo()
                                    << " name:"
                                    << object.value(
                                        QStringLiteral("name")
                                    );

                                qInfo()
                                    << " version:"
                                    << object.value(
                                        QStringLiteral("version")
                                    );

                                qInfo()
                                    << " release:"
                                    << object.value(
                                        QStringLiteral("release")
                                    );

                                qInfo()
                                    << " arch:"
                                    << object.value(
                                        QStringLiteral("arch")
                                    );

                                qInfo()
                                    << " repo:"
                                    << object.value(
                                        QStringLiteral("repo_id")
                                    );

                                qInfo()
                                    << " package size:"
                                    << object.value(
                                        QStringLiteral("package_size")
                                    );

                                qInfo()
                                    << " install size:"
                                    << object.value(
                                        QStringLiteral("install_size")
                                    );

                                // DNF5 transaction objects can omit package_size.
                                // Their download_size is the RPM transfer size when
                                // provided; zero is unknown, not a zero-byte download.
                                QVariant packageSize = object.value(
                                    QStringLiteral("download_size"));
                                if (!packageSize.isValid() || packageSize.toULongLong() == 0)
                                    packageSize = object.value(QStringLiteral("package_size"));

                                if (packageSize.isValid() &&
                                    item.value(
                                        QStringLiteral("action")
                                    ).toString() !=
                                        QStringLiteral("Remove")) {

                                    totalDownloadBytes +=
                                        packageSize.toULongLong();
                                }
                            }

                            qInfo()
                                << "DNF5 TOTAL DOWNLOAD BYTES:"
                                << totalDownloadBytes;

                            bool ok = false;

                            const uint result =
                                arguments.at(1).toUInt(&ok);

                            if (!ok) {
                                const QString error =
                                    QStringLiteral(
                                        "DNF5 resolve result değeri okunamadı."
                                    );

                                setLastError(error);

                                emit transactionResolveFailed(
                                    operation,
                                    cleanName,
                                    error
                                );

                                resolveWatcher->deleteLater();
                                return;
                            }

                            qInfo()
                                << "DNF5 RESOLVE RESULT:"
                                << result;

                            if (result >= 2) {
                                // Query the actual solver diagnostics before the
                                // transaction manager resets the DNF5 session.
                                QDBusInterface problems(
                                    QString::fromLatin1(DNF5_SERVICE),
                                    m_sessionPath,
                                    QStringLiteral("org.rpm.dnf.v0.Goal"),
                                    QDBusConnection::systemBus());
                                const QDBusReply<QStringList> details =
                                    problems.call(QStringLiteral("get_transaction_problems_string"));
                                const QString explanation = details.isValid()
                                    ? details.value().join(QStringLiteral("\n"))
                                    : QStringLiteral("Ayrıntılı çözümleme bilgisi alınamadı: %1")
                                        .arg(details.error().message());
                                const QString error =
                                    QStringLiteral("DNF5 transaction çözümlenemedi (result=%1).\n%2")
                                        .arg(result).arg(explanation);

                                setLastError(error);

                                qWarning()
                                    << "DNF5 RESOLVE FAILED:"
                                    << error;

                                emit transactionResolveFailed(
                                    operation,
                                    cleanName,
                                    error
                                );

                                resolveWatcher->deleteLater();
                                return;
                            }

                            if (resolvedItems.isEmpty()) {
                                // Çözümleme 0 öğe döndürdü (ör. kurulu olmayan paketin
                                // kaldırılması, zaten kurulu paketin kurulması). Bunu
                                // "başarılı" bir boş plan olarak sunmak yanıltıcıdır;
                                // dnf5'in uyarısını da ekleyerek hataya çevir.
                                QDBusInterface problems(
                                    QString::fromLatin1(DNF5_SERVICE),
                                    m_sessionPath,
                                    QStringLiteral("org.rpm.dnf.v0.Goal"),
                                    QDBusConnection::systemBus());
                                const QDBusReply<QStringList> details =
                                    problems.call(QStringLiteral("get_transaction_problems_string"));
                                const QString explanation = details.isValid()
                                    ? details.value().join(QStringLiteral("\n")).trimmed()
                                    : QString();
                                const bool isRemove = operation == TransactionOperation::Remove;
                                QString error = isRemove
                                    ? QStringLiteral("\"%1\" paketi kurulu değil; kaldırılacak bir şey yok.")
                                          .arg(cleanName)
                                    : QStringLiteral("\"%1\" için yapılacak bir işlem yok (paket zaten kurulu "
                                                     "ya da bulunamadı).").arg(cleanName);
                                if (!explanation.isEmpty())
                                    error += QLatin1Char('\n') + explanation;

                                setLastError(error);

                                qWarning()
                                    << "DNF5 RESOLVE EMPTY PLAN:"
                                    << error;

                                emit transactionResolveFailed(
                                    operation,
                                    cleanName,
                                    error
                                );

                                resolveWatcher->deleteLater();
                                return;
                            }

                            setLastError(QString());

                            qInfo()
                                << "DNF5 TRANSACTION RESOLVED:"
                                << cleanName;

                            emit transactionResolved(
                                operation,
                                cleanName,
                                result,
                                resolvedItems,
                                totalDownloadBytes
                            );

                            resolveWatcher->deleteLater();
                        }
                    );
                }
            );
        }
    );
}




void Dnf5Backend::prepareLocalRpmTransaction(
    const QStringList &localRpmPaths,
    const QVariantList &approvedItems
)
{
    if (!sessionOpen() || m_busy || localRpmPaths.isEmpty()) {
        emit localRpmTransactionPreparationFailed(QStringLiteral(
            "Yerel RPM doğrulama için hazır bir DNF5 oturumu ve RPM dosyaları gerekli."));
        return;
    }
    const QString sessionPath = m_sessionPath;
    const QString service = QString::fromLatin1(DNF5_SERVICE);
    const QDBusConnection bus = QDBusConnection::systemBus();

    // The currently resolved goal contains a remote repository operation.
    // Reset it so that the RPM mutation can only reference staged local files.
    QDBusInterface goal(service, sessionPath, QStringLiteral("org.rpm.dnf.v0.Goal"), bus);
    if (!goal.isValid()) {
        emit localRpmTransactionPreparationFailed(goal.lastError().message());
        return;
    }
    setBusy(true);
    auto *resetWatcher = new QDBusPendingCallWatcher(
        goal.asyncCall(QStringLiteral("reset")), this);
    connect(resetWatcher, &QDBusPendingCallWatcher::finished, this,
        [this, resetWatcher, localRpmPaths, approvedItems, service, sessionPath, bus]() {
        QDBusPendingReply<> reset = *resetWatcher;
        resetWatcher->deleteLater();
        if (reset.isError() || sessionPath != m_sessionPath) {
            setBusy(false);
            emit localRpmTransactionPreparationFailed(QStringLiteral(
                "DNF5 planı sıfırlanamadı: %1").arg(reset.error().message()));
            return;
        }
        QDBusInterface rpm(service, sessionPath, QString::fromLatin1(DNF5_RPM_INTERFACE), bus);
        if (!rpm.isValid()) {
            setBusy(false);
            emit localRpmTransactionPreparationFailed(rpm.lastError().message());
            return;
        }
        // No repository query is requested here: DNF5 imports the local RPMs
        // as cmdline packages. Any newly introduced remote dependency below
        // is rejected before do_transaction is ever called.
        // Yerel paketler Polkit onayı ister (parola penceresi): 25 sn varsayılan süre yetmez.
        rpm.setTimeout(15 * 60 * 1000);
        auto *markWatcher = new QDBusPendingCallWatcher(
            rpm.asyncCall(QStringLiteral("install"), localRpmPaths, QVariantMap{}), this);
        connect(markWatcher, &QDBusPendingCallWatcher::finished, this,
            [this, markWatcher, approvedItems, service, sessionPath, bus]() {
            QDBusPendingReply<> mark = *markWatcher;
            markWatcher->deleteLater();
            if (mark.isError() || sessionPath != m_sessionPath) {
                setBusy(false);
                emit localRpmTransactionPreparationFailed(QStringLiteral(
                    "Yerel RPM işaretleme başarısız: %1").arg(mark.error().message()));
                return;
            }
            QDBusInterface goal(service, sessionPath, QStringLiteral("org.rpm.dnf.v0.Goal"), bus);
            goal.setTimeout(kGoalResolveTimeoutMs);
            auto *resolveWatcher = new QDBusPendingCallWatcher(
                goal.asyncCall(QStringLiteral("resolve"),
                               QVariantMap{{QStringLiteral("interactive"), false}}), this);
            connect(resolveWatcher, &QDBusPendingCallWatcher::finished, this,
                [this, resolveWatcher, approvedItems, sessionPath]() {
                QDBusPendingReply<> resolved = *resolveWatcher;
                resolveWatcher->deleteLater();
                setBusy(false);
                if (resolved.isError() || sessionPath != m_sessionPath) {
                    emit localRpmTransactionPreparationFailed(QStringLiteral(
                        "Yerel RPM bağımlılık çözümlemesi başarısız: %1")
                        .arg(resolved.error().message()));
                    return;
                }
                const QDBusMessage message = resolveWatcher->reply();
                if (message.arguments().size() < 2 || message.arguments().at(1).toUInt() >= 2) {
                    emit localRpmTransactionPreparationFailed(QStringLiteral(
                        "Yerel RPM bağımlılık planı çözümlenemedi."));
                    return;
                }
                const QList<QVariantMap> localItems =
                    readTransactionItemArray(message.arguments().at(0));

                auto planSignature = [](const QVariantMap &entry) {
                    const QVariantMap pkg = entry.value(QStringLiteral("object")).toMap();
                    return QStringLiteral("%1|%2|%3|%4|%5|%6")
                        .arg(entry.value(QStringLiteral("action")).toString(),
                             pkg.value(QStringLiteral("name")).toString(),
                             pkg.value(QStringLiteral("epoch")).toString(),
                             pkg.value(QStringLiteral("version")).toString(),
                             pkg.value(QStringLiteral("release")).toString(),
                             pkg.value(QStringLiteral("arch")).toString());
                };
                QStringList approved;
                QStringList local;
                for (const QVariant &item : approvedItems) {
                    const QVariantMap map = item.toMap();
                    if (map.value(QStringLiteral("objectType")).toString()
                        == QStringLiteral("Package"))
                        approved << planSignature(map);
                }
                for (const QVariantMap &item : localItems) {
                    if (item.value(QStringLiteral("objectType")).toString()
                        == QStringLiteral("Package"))
                        local << planSignature(item);
                    // A remote RPM in the freshly resolved transaction means
                    // another network download would occur. Fail closed.
                    const QVariantMap pkg = item.value(QStringLiteral("object")).toMap();
                    const QString action = item.value(QStringLiteral("action")).toString();
                    if (action != QStringLiteral("Remove")
                        && action != QStringLiteral("Replaced")
                        && pkg.value(QStringLiteral("repo_id")).toString()
                            != QStringLiteral("@commandline")
                        && pkg.value(QStringLiteral("repo_id")).toString()
                            != QStringLiteral("@System")) {
                        emit localRpmTransactionPreparationFailed(QStringLiteral(
                            "Onaylanmamış uzak bağımlılık belirlendi: %1").arg(
                                pkg.value(QStringLiteral("name")).toString()));
                        return;
                    }
                }
                approved.sort();
                local.sort();
                if (approved.isEmpty() || approved != local) {
                    emit localRpmTransactionPreparationFailed(QStringLiteral(
                        "İndirilen dosyaların RPM planı başlangıçta onaylanan "
                        "paket/değişiklik listesiyle uyuşmuyor; işlem durduruldu."));
                    return;
                }
                emit localRpmTransactionPrepared();
            });
        });
    });
}

void Dnf5Backend::executeResolvedTransaction(
    bool downloadOnly,
    bool offline
)
{
    // QA modunda dnf5 işlemi asla yürütülmez (ikinci savunma hattı; yönetici de reddeder).
    if (QaMode::rejectMutation("Dnf5Backend::executeResolvedTransaction")) {
        const QString error = QaMode::message();
        setLastError(error);
        emit transactionExecutionFailed(error);
        return;
    }

    if (!sessionOpen()) {
        const QString error =
            QStringLiteral("DNF5 oturumu açık değil.");

        setLastError(error);
        emit transactionExecutionFailed(error);
        return;
    }

    if (m_busy) {
        const QString error =
            QStringLiteral(
                "DNF5 şu anda başka bir işlem yürütüyor."
            );

        setLastError(error);
        emit transactionExecutionFailed(error);
        return;
    }

    QDBusInterface goal(
        QString::fromLatin1(DNF5_SERVICE),
        m_sessionPath,
        QStringLiteral("org.rpm.dnf.v0.Goal"),
        QDBusConnection::systemBus()
    );

    if (!goal.isValid()) {
        const QString error =
            QStringLiteral(
                "DNF5 Goal arayüzü kullanılamıyor: %1"
            ).arg(
                goal.lastError().message()
            );

        setLastError(error);
        emit transactionExecutionFailed(error);
        return;
    }

    QVariantMap options;

    options.insert(
        QStringLiteral("interactive"),
        true
    );

    options.insert(
        QStringLiteral("offline"),
        offline
    );

    options.insert(
        QStringLiteral("downloadonly"),
        downloadOnly
    );

    options.insert(
        QStringLiteral("comment"),
        QStringLiteral("Ro-Store")
    );

    // do_transaction can legitimately spend minutes downloading RPMs.
    // The default 25-second D-Bus reply timeout must not misreport success
    // or failure while the remote daemon continues mutating the system.
    goal.setTimeout(60 * 60 * 1000);

    setBusy(true);
    setLastError(QString());

    qInfo()
        << "DNF5 DO TRANSACTION START"
        << "downloadOnly:"
        << downloadOnly
        << "offline:" << offline;

    emit transactionExecutionStarted(
        downloadOnly
    );

    QDBusPendingCall pending =
        goal.asyncCall(
            QStringLiteral("do_transaction"),
            options
        );

    auto *watcher =
        new QDBusPendingCallWatcher(
            pending,
            this
        );

    connect(
        watcher,
        &QDBusPendingCallWatcher::finished,
        this,
        [this, watcher, downloadOnly]() {

            setBusy(false);

            QDBusPendingReply<> reply =
                *watcher;

            if (reply.isError()) {
                const QString error =
                    QStringLiteral(
                        "DNF5 transaction çalıştırılamadı: %1"
                    ).arg(
                        reply.error().message()
                    );

                setLastError(error);

                qWarning()
                    << "DNF5 DO TRANSACTION ERROR:"
                    << error;

                // This method was already dispatched. Even for a D-Bus
                // error other than NoReply, we cannot safely prove whether
                // the daemon started or completed the mutation.
                emit transactionExecutionOutcomeUnknown(error);

                watcher->deleteLater();
                return;
            }

            setLastError(QString());

            qInfo()
                << "DNF5 DO TRANSACTION FINISHED"
                << "downloadOnly:"
                << downloadOnly;

            emit transactionExecutionFinished(
                downloadOnly
            );

            watcher->deleteLater();
        }
    );
}




void Dnf5Backend::resetTransaction()
{
    if (!sessionOpen()) {
        const QString error =
            QStringLiteral("DNF5 oturumu açık değil.");

        emit transactionResetFailed(error);
        return;
    }

    const QString closingSessionPath = m_sessionPath;

    // Transaction sonrasında aynı DNF5 session'ını tekrar kullanmak
    // RPM package sack'in eski @System durumunu taşımasına neden olabilir.
    // Eski session bağlantılarını bırakıp yeni işlem için yeni session açacağız.
    disconnectProgressSignals(closingSessionPath);

    QDBusConnection bus =
        QDBusConnection::systemBus();

    QDBusInterface manager(
        QString::fromLatin1(DNF5_SERVICE),
        QString::fromLatin1(DNF5_ROOT_PATH),
        QString::fromLatin1(DNF5_SESSION_MANAGER),
        bus
    );

    if (!manager.isValid()) {
        const QString error =
            QStringLiteral(
                "DNF5 SessionManager kullanılamıyor: %1"
            ).arg(
                manager.lastError().message()
            );

        if (m_sessionPath == closingSessionPath) {
            clearSession();
        }

        setLastError(error);
        emit transactionResetFailed(error);
        return;
    }

    qInfo()
        << "DNF5 SESSION RECYCLE START:"
        << closingSessionPath;

    QDBusPendingCall pending =
        manager.asyncCall(
            QStringLiteral("close_session"),
            QVariant::fromValue(
                QDBusObjectPath(closingSessionPath)
            )
        );

    auto *watcher =
        new QDBusPendingCallWatcher(
            pending,
            this
        );

    connect(
        watcher,
        &QDBusPendingCallWatcher::finished,
        this,
        [this, watcher, closingSessionPath]() {
            QDBusPendingReply<bool> reply =
                *watcher;

            if (reply.isError()) {
                const QString error =
                    QStringLiteral(
                        "DNF5 session yenilenirken kapatma başarısız: %1"
                    ).arg(
                        reply.error().message()
                    );

                qWarning()
                    << "DNF5 SESSION RECYCLE ERROR:"
                    << error;

                if (m_sessionPath == closingSessionPath) {
                    clearSession();
                }

                setLastError(error);

                emit transactionResetFailed(
                    error
                );

                watcher->deleteLater();
                return;
            }

            if (!reply.value()) {
                const QString error =
                    QStringLiteral(
                        "DNF5 session yenileme sırasında "
                        "close_session isteğini reddetti."
                    );

                qWarning()
                    << "DNF5 SESSION RECYCLE REJECTED";

                if (m_sessionPath == closingSessionPath) {
                    clearSession();
                }

                setLastError(error);

                emit transactionResetFailed(
                    error
                );

                watcher->deleteLater();
                return;
            }

            if (m_sessionPath == closingSessionPath) {
                clearSession();
            }

            setLastError(QString());

            qInfo()
                << "DNF5 SESSION RECYCLE FINISHED:"
                << closingSessionPath;

            emit transactionResetFinished();

            watcher->deleteLater();
        }
    );
}


void Dnf5Backend::cancelTransaction(int timeoutMs)
{
    if (!sessionOpen()) {
        emit transactionCancelFinished(
            false,
            QStringLiteral(
                "DNF5 oturumu açık değil."
            )
        );
        return;
    }

    QDBusInterface goal(
        QString::fromLatin1(DNF5_SERVICE),
        m_sessionPath,
        QStringLiteral("org.rpm.dnf.v0.Goal"),
        QDBusConnection::systemBus()
    );

    if (!goal.isValid()) {
        emit transactionCancelFinished(
            false,
            QStringLiteral(
                "DNF5 Goal cancel arayüzü kullanılamıyor: %1"
            ).arg(
                goal.lastError().message()
            )
        );
        return;
    }

    // Cancellation may wait while the daemon holds its transaction lock.
    // A missing reply never proves that the RPM operation stopped.
    goal.setTimeout(timeoutMs);

    qInfo()
        << "DNF5 CANCEL REQUEST";

    QDBusPendingCall pending =
        goal.asyncCall(
            QStringLiteral("cancel")
        );

    auto *watcher =
        new QDBusPendingCallWatcher(
            pending,
            this
        );

    connect(
        watcher,
        &QDBusPendingCallWatcher::finished,
        this,
        [this, watcher]() {
            QDBusPendingReply<bool, QString> reply =
                *watcher;

            if (reply.isError()) {
                const QString error =
                    QStringLiteral(
                        "DNF5 cancel çağrısı başarısız: %1"
                    ).arg(
                        reply.error().message()
                    );

                qWarning()
                    << "DNF5 CANCEL ERROR:"
                    << error;

                emit transactionCancelOutcomeUnknown(error);

                watcher->deleteLater();
                return;
            }

            const bool success =
                reply.argumentAt<0>();

            const QString error =
                reply.argumentAt<1>();

            qInfo()
                << "DNF5 CANCEL RESULT:"
                << success
                << error;

            emit transactionCancelFinished(
                success,
                error
            );

            watcher->deleteLater();
        }
    );
}


void Dnf5Backend::disconnectProgressSignals(
    const QString &sessionPath
)
{
    if (sessionPath.isEmpty()) {
        return;
    }

    QDBusConnection bus =
        QDBusConnection::systemBus();

    const QString service =
        QString::fromLatin1(DNF5_SERVICE);

    const QString baseInterface =
        QString::fromLatin1(DNF5_BASE_INTERFACE);

    const QString rpmInterface =
        QString::fromLatin1(DNF5_RPM_INTERFACE);

    bus.disconnect(
        service,
        sessionPath,
        baseInterface,
        QStringLiteral("download_add_new"),
        this,
        SLOT(onDownloadAddNew(
            QDBusObjectPath,
            QString,
            QString,
            qlonglong
        ))
    );

    bus.disconnect(
        service,
        sessionPath,
        baseInterface,
        QStringLiteral("download_progress"),
        this,
        SLOT(onDownloadProgress(
            QDBusObjectPath,
            QString,
            qlonglong,
            qlonglong
        ))
    );

    bus.disconnect(
        service,
        sessionPath,
        baseInterface,
        QStringLiteral("download_end"),
        this,
        SLOT(onDownloadEnd(
            QDBusObjectPath,
            QString,
            uint,
            QString
        ))
    );

    bus.disconnect(
        service,
        sessionPath,
        rpmInterface,
        QStringLiteral("transaction_action_start"),
        this,
        SLOT(onRpmActionStart(
            QDBusObjectPath,
            QString,
            uint,
            qulonglong
        ))
    );

    bus.disconnect(
        service,
        sessionPath,
        rpmInterface,
        QStringLiteral("transaction_action_progress"),
        this,
        SLOT(onRpmActionProgress(
            QDBusObjectPath,
            QString,
            qulonglong,
            qulonglong
        ))
    );

    bus.disconnect(
        service,
        sessionPath,
        rpmInterface,
        QStringLiteral("transaction_action_stop"),
        this,
        SLOT(onRpmActionStop(
            QDBusObjectPath,
            QString,
            qulonglong
        ))
    );

    bus.disconnect(
        service,
        sessionPath,
        rpmInterface,
        QStringLiteral("transaction_after_complete"),
        this,
        SLOT(onRpmTransactionAfterComplete(
            QDBusObjectPath,
            bool
        ))
    );

    qInfo()
        << "DNF5 PROGRESS SIGNALS DISCONNECTED:"
        << sessionPath;
}


void Dnf5Backend::connectProgressSignals()
{
    if (m_sessionPath.isEmpty()) {
        return;
    }

    QDBusConnection bus =
        QDBusConnection::systemBus();

    const QString service =
        QString::fromLatin1(DNF5_SERVICE);

    const QString baseInterface =
        QString::fromLatin1(DNF5_BASE_INTERFACE);

    const QString rpmInterface =
        QString::fromLatin1(DNF5_RPM_INTERFACE);

    bool success = true;

    success &= bus.connect(
        service,
        m_sessionPath,
        baseInterface,
        QStringLiteral("download_add_new"),
        this,
        SLOT(onDownloadAddNew(
            QDBusObjectPath,
            QString,
            QString,
            qlonglong
        ))
    );

    success &= bus.connect(
        service,
        m_sessionPath,
        baseInterface,
        QStringLiteral("download_progress"),
        this,
        SLOT(onDownloadProgress(
            QDBusObjectPath,
            QString,
            qlonglong,
            qlonglong
        ))
    );

    success &= bus.connect(
        service,
        m_sessionPath,
        baseInterface,
        QStringLiteral("download_end"),
        this,
        SLOT(onDownloadEnd(
            QDBusObjectPath,
            QString,
            uint,
            QString
        ))
    );

    success &= bus.connect(
        service,
        m_sessionPath,
        rpmInterface,
        QStringLiteral("transaction_action_start"),
        this,
        SLOT(onRpmActionStart(
            QDBusObjectPath,
            QString,
            uint,
            qulonglong
        ))
    );

    success &= bus.connect(
        service,
        m_sessionPath,
        rpmInterface,
        QStringLiteral("transaction_action_progress"),
        this,
        SLOT(onRpmActionProgress(
            QDBusObjectPath,
            QString,
            qulonglong,
            qulonglong
        ))
    );

    success &= bus.connect(
        service,
        m_sessionPath,
        rpmInterface,
        QStringLiteral("transaction_action_stop"),
        this,
        SLOT(onRpmActionStop(
            QDBusObjectPath,
            QString,
            qulonglong
        ))
    );

    success &= bus.connect(
        service,
        m_sessionPath,
        rpmInterface,
        QStringLiteral("transaction_after_complete"),
        this,
        SLOT(onRpmTransactionAfterComplete(
            QDBusObjectPath,
            bool
        ))
    );

    if (success) {
        qInfo()
            << "DNF5 PROGRESS SIGNALS CONNECTED";
    } else {
        qWarning()
            << "DNF5 PROGRESS SIGNAL CONNECTION ERROR";
    }
}


void Dnf5Backend::onDownloadAddNew(
    const QDBusObjectPath &sessionPath,
    const QString &downloadId,
    const QString &description,
    qlonglong totalBytes
)
{
    if (sessionPath.path() != m_sessionPath) {
        return;
    }

    qInfo()
        << "DNF5 DOWNLOAD START:"
        << downloadId
        << description
        << totalBytes;

    emit downloadStarted(
        downloadId,
        description,
        totalBytes
    );
}


void Dnf5Backend::onDownloadProgress(
    const QDBusObjectPath &sessionPath,
    const QString &downloadId,
    qlonglong totalBytes,
    qlonglong downloadedBytes
)
{
    if (sessionPath.path() != m_sessionPath) {
        return;
    }

    qInfo()
        << "DNF5 DOWNLOAD PROGRESS:"
        << downloadId
        << downloadedBytes
        << "/"
        << totalBytes;

    emit downloadProgressChanged(
        downloadId,
        totalBytes,
        downloadedBytes
    );
}


void Dnf5Backend::onDownloadEnd(
    const QDBusObjectPath &sessionPath,
    const QString &downloadId,
    uint status,
    const QString &message
)
{
    if (sessionPath.path() != m_sessionPath) {
        return;
    }

    qInfo()
        << "DNF5 DOWNLOAD END:"
        << downloadId
        << "status:"
        << status
        << message;

    emit downloadFinished(
        downloadId,
        status,
        message
    );
}


void Dnf5Backend::onRpmActionStart(
    const QDBusObjectPath &sessionPath,
    const QString &nevra,
    uint action,
    qulonglong total
)
{
    if (sessionPath.path() != m_sessionPath) {
        return;
    }

    qInfo()
        << "DNF5 RPM ACTION START:"
        << nevra
        << "action:"
        << action
        << "total:"
        << total;

    emit rpmActionStarted(
        nevra,
        action,
        total
    );
}


void Dnf5Backend::onRpmActionProgress(
    const QDBusObjectPath &sessionPath,
    const QString &nevra,
    qulonglong processed,
    qulonglong total
)
{
    if (sessionPath.path() != m_sessionPath) {
        return;
    }

    qInfo()
        << "DNF5 RPM ACTION PROGRESS:"
        << nevra
        << processed
        << "/"
        << total;

    emit rpmActionProgressChanged(
        nevra,
        processed,
        total
    );
}


void Dnf5Backend::onRpmActionStop(
    const QDBusObjectPath &sessionPath,
    const QString &nevra,
    qulonglong total
)
{
    if (sessionPath.path() != m_sessionPath) {
        return;
    }

    qInfo()
        << "DNF5 RPM ACTION STOP:"
        << nevra
        << "total:"
        << total;

    emit rpmActionFinished(
        nevra,
        total
    );
}


void Dnf5Backend::onRpmTransactionAfterComplete(
    const QDBusObjectPath &sessionPath,
    bool success
)
{
    if (sessionPath.path() != m_sessionPath) {
        return;
    }

    qInfo()
        << "DNF5 RPM TRANSACTION COMPLETE:"
        << success;

    emit rpmTransactionFinished(success);
}


void Dnf5Backend::ensureSessionAsync(std::function<void(bool)> callback)
{
    if (sessionOpen()) {
        callback(true);
        return;
    }

    m_sessionWaiters.append(std::move(callback));

    if (m_sessionOpening) {
        return;
    }

    m_sessionOpening = true;

    QDBusConnection bus = QDBusConnection::systemBus();

    if (!bus.isConnected()) {
        setLastError(
            QStringLiteral("Sistem D-Bus bağlantısı kurulamadı.")
        );

        finishSessionOpen(false);
        return;
    }

    QDBusInterface manager(
        QString::fromLatin1(DNF5_SERVICE),
        QString::fromLatin1(DNF5_ROOT_PATH),
        QString::fromLatin1(DNF5_SESSION_MANAGER),
        bus
    );

    if (!manager.isValid()) {
        setLastError(
            QStringLiteral("DNF5 SessionManager kullanılamıyor: %1")
                .arg(manager.lastError().message())
        );

        finishSessionOpen(false);
        return;
    }

    // Loading metadata for multiple enabled Fedora repositories can take
    // longer than Qt D-Bus's 25-second default, especially on first launch.
    // This is only session creation; do not silently retry package mutations.
    constexpr int sessionOpenTimeoutMs = 120000;
    manager.setTimeout(sessionOpenTimeoutMs);

    QVariantMap options;

    QMap<QString, QString> config;
    // Everyday sessions tolerate an unreachable third-party repository; a release
    // upgrade must not, or packages from that repository stay on the old release.
    config.insert(
        QStringLiteral("skip_if_unavailable"),
        m_targetReleasever.isEmpty() ? QStringLiteral("1") : QStringLiteral("0")
    );
    if (!m_targetReleasever.isEmpty()) {
        options.insert(QStringLiteral("releasever"), m_targetReleasever);
    }

    options.insert(
        QStringLiteral("config"),
        QVariant::fromValue(config)
    );

    qInfo() << "DNF5 SESSION OPEN START";

    QDBusPendingCall pending =
        manager.asyncCall(
            QStringLiteral("open_session"),
            options
        );

    auto *watcher =
        new QDBusPendingCallWatcher(pending, this);

    connect(
        watcher,
        &QDBusPendingCallWatcher::finished,
        this,
        [this, watcher]() {

            QDBusPendingReply<QDBusObjectPath> reply = *watcher;

            if (reply.isError()) {
                setLastError(
                    QStringLiteral("DNF5 oturumu açılamadı: %1%2")
                        .arg(reply.error().message(),
                             reply.error().type() == QDBusError::NoReply
                                 ? QStringLiteral(
                                     "\nDNF5 servisi 120 saniye içinde cevap vermedi. "
                                     "Başka bir DNF işlemi, servis kilitlenmesi veya "
                                     "depo meta verisi yüklemesi olabilir. "
                                     "Servis günlüklerini ve etkin depoları kontrol edin.")
                                 : QString())
                );

                qWarning()
                    << "DNF5 SESSION OPEN ERROR:"
                    << m_lastError;

                watcher->deleteLater();
                finishSessionOpen(false);
                return;
            }

            const QString path = reply.value().path();

            if (path.isEmpty()) {
                setLastError(
                    QStringLiteral(
                        "DNF5 boş session path döndürdü."
                    )
                );

                watcher->deleteLater();
                finishSessionOpen(false);
                return;
            }

            m_sessionPath = path;

            emit sessionPathChanged();
            emit sessionOpenChanged();

            connectProgressSignals();

            setLastError(QString());

            qInfo()
                << "DNF5 SESSION OPEN:"
                << m_sessionPath;

            watcher->deleteLater();

            finishSessionOpen(true);
        }
    );
}

void Dnf5Backend::finishSessionOpen(bool success)
{
    m_sessionOpening = false;

    const auto waiters = std::move(m_sessionWaiters);
    m_sessionWaiters.clear();

    for (const auto &callback : waiters) {
        callback(success);
    }
}

void Dnf5Backend::setLastError(const QString &error)
{
    if (m_lastError == error) {
        return;
    }

    m_lastError = error;
    emit lastErrorChanged();
}

void Dnf5Backend::setBusy(bool value)
{
    if (m_busy == value) {
        return;
    }

    m_busy = value;
    emit busyChanged();
}

void Dnf5Backend::setPackageState(PackageState state)
{
    if (m_packageState == state) {
        return;
    }

    m_packageState = state;
    emit packageStateChanged();
}

void Dnf5Backend::clearSession()
{
    if (m_sessionPath.isEmpty()) {
        return;
    }

    m_sessionPath.clear();

    emit sessionPathChanged();
    emit sessionOpenChanged();
}
