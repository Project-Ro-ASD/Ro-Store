#pragma once

#include <QObject>
#include <QDBusObjectPath>
#include <QString>
#include <QVariantMap>
#include <QVariantList>
#include <functional>
#include <QList>

class Dnf5Backend : public QObject
{
    Q_OBJECT

    Q_PROPERTY(bool sessionOpen READ sessionOpen NOTIFY sessionOpenChanged)
    Q_PROPERTY(QString sessionPath READ sessionPath NOTIFY sessionPathChanged)
    Q_PROPERTY(QString lastError READ lastError NOTIFY lastErrorChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    Q_PROPERTY(PackageState packageState READ packageState NOTIFY packageStateChanged)

public:
    enum class PackageState {
        Unknown,
        NotInstalled,
        Installed,
        UpdateAvailable
    };
    Q_ENUM(PackageState)

    enum class TransactionOperation {
        Install,
        Remove,
        Upgrade
    };
    Q_ENUM(TransactionOperation)

    explicit Dnf5Backend(QObject *parent = nullptr);
    ~Dnf5Backend() override;

    bool sessionOpen() const;
    QString sessionPath() const;
    QString lastError() const;
    bool busy() const;
    PackageState packageState() const;

    Q_INVOKABLE bool closeSession();

    Q_INVOKABLE void queryPackageState(const QString &packageName);

    Q_INVOKABLE void resolveTransaction(
        const QString &packageName,
        TransactionOperation operation,
        const QString &repositoryId
    );

    void resolveSystemUpdates(const QStringList &exactNevras);
    // Fedora release upgrade (dnf system-upgrade): set the target release before the
    // first call that opens the DNF5 session. The session then loads repositories with
    // that $releasever and with skip_if_unavailable=0, so a missing Ro-ASD or Fedora
    // repository stops the plan instead of leaving packages of the old release behind.
    void setTargetReleasever(const QString &release);
    QString targetReleasever() const { return m_targetReleasever; }
    // Marks Rpm.system_upgrade (distro-sync mode) and resolves it; reports through
    // systemUpdatesResolved / systemUpdatesResolveFailed. Never executes RPM changes.
    void resolveReleaseUpgrade();

    void executeResolvedTransaction(
        bool downloadOnly = false,
        bool offline = false
    );
    // Replace the approved remote goal with local RPM files. A second
    // resolve is checked against the original plan before execution.
    void prepareLocalRpmTransaction(
        const QStringList &localRpmPaths,
        const QVariantList &approvedItems
    );

    void resetTransaction();
    // timeoutMs: dnf5daemon (5.4) Goal.cancel'ı süren do_transaction bitene kadar yanıtlamaz;
    // yalnız indirme aşamasında çağıran bu süreyi indirme kadar uzun verir.
    void cancelTransaction(int timeoutMs = 120000);

signals:
    void systemUpdatesResolved(QVariantList resolvedItems, qulonglong totalDownloadBytes);
    void systemUpdatesResolveFailed(QString error);
    void sessionOpenChanged();
    void sessionPathChanged();
    void lastErrorChanged();
    void busyChanged();
    void packageStateChanged();

    void packageQueryFinished(QVariantMap package);
    void packageQueryFailed(QString error);

    void installedPackageQueryFinished(QVariantMap package);
    void installedPackageQueryFailed(QString error);

    void upgradePackageQueryFinished(QVariantMap package);
    void upgradePackageQueryFailed(QString error);

    void packageStateQueryFinished(
        PackageState state,
        QVariantMap availablePackage,
        QVariantMap installedPackage,
        QVariantMap upgradePackage
    );

    void transactionResolved(
        TransactionOperation operation,
        QString packageName,
        uint result,
        QVariantList resolvedItems,
        qulonglong totalDownloadBytes
    );

    void transactionResolveFailed(
        TransactionOperation operation,
        QString packageName,
        QString error
    );

    void localRpmTransactionPrepared();
    void localRpmTransactionPreparationFailed(QString error);

    void transactionExecutionStarted(bool downloadOnly);

    void transactionExecutionFinished(bool downloadOnly);

    void transactionExecutionFailed(QString error);

    // A failed D-Bus response after dispatch does not prove the daemon stopped.
    // The transaction must remain on safety hold, never be marked Failed.
    void transactionExecutionOutcomeUnknown(QString error);

    void transactionResetFinished();
    void transactionResetFailed(QString error);

    void transactionCancelOutcomeUnknown(QString error);

    void transactionCancelFinished(
        bool success,
        QString error
    );

    void downloadStarted(
        QString downloadId,
        QString description,
        qlonglong totalBytes
    );

    void downloadProgressChanged(
        QString downloadId,
        qlonglong totalBytes,
        qlonglong downloadedBytes
    );

    void downloadFinished(
        QString downloadId,
        uint status,
        QString message
    );

    void rpmActionStarted(
        QString nevra,
        uint action,
        qulonglong total
    );

    void rpmActionProgressChanged(
        QString nevra,
        qulonglong processed,
        qulonglong total
    );

    void rpmActionFinished(
        QString nevra,
        qulonglong total
    );

    void rpmTransactionFinished(bool success);

private slots:
    void onDownloadAddNew(
        const QDBusObjectPath &sessionPath,
        const QString &downloadId,
        const QString &description,
        qlonglong totalBytes
    );

    void onDownloadProgress(
        const QDBusObjectPath &sessionPath,
        const QString &downloadId,
        qlonglong totalBytes,
        qlonglong downloadedBytes
    );

    void onDownloadEnd(
        const QDBusObjectPath &sessionPath,
        const QString &downloadId,
        uint status,
        const QString &message
    );

    void onRpmActionStart(
        const QDBusObjectPath &sessionPath,
        const QString &nevra,
        uint action,
        qulonglong total
    );

    void onRpmActionProgress(
        const QDBusObjectPath &sessionPath,
        const QString &nevra,
        qulonglong processed,
        qulonglong total
    );

    void onRpmActionStop(
        const QDBusObjectPath &sessionPath,
        const QString &nevra,
        qulonglong total
    );

    void onRpmTransactionAfterComplete(
        const QDBusObjectPath &sessionPath,
        bool success
    );

private:
    void queryPackage(const QString &packageName);
    void queryInstalledPackage(const QString &packageName);
    void queryUpgradePackage(const QString &packageName);

    void setLastError(const QString &error);
    void setBusy(bool value);
    void setPackageState(PackageState state);
    void ensureSessionAsync(std::function<void(bool)> callback);
    void connectProgressSignals();
    void disconnectProgressSignals(const QString &sessionPath);
    void finishSessionOpen(bool success);
    void clearSession();
    void resolveMarkedGoal();

    QString m_sessionPath;

    QString m_targetReleasever;
    QString m_lastError;
    bool m_busy = false;

    PackageState m_packageState = PackageState::Unknown;
    QVariantMap m_stateAvailablePackage;
    QVariantMap m_stateInstalledPackage;

    bool m_sessionOpening = false;
    QList<std::function<void(bool)>> m_sessionWaiters;
};
