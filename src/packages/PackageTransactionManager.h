#pragma once

#include <QObject>
#include <QQueue>
#include <QHash>
#include <QPointer>
#include <QElapsedTimer>
#include <QString>

#include "PackageTransaction.h"
#include "PackageTransactionModel.h"
#include <QProcess>
#include <QTimer>
#include <QTemporaryDir>
#include <memory>

class Dnf5Backend;

// Bu boyuta kadar indirmeler dnf5daemon ile yapılır (parolasız, ama indirme sürerken
// iptal edilemez); daha büyükleri Ro-Store'un iptal edilebilir indiricisiyle.
inline constexpr qulonglong kDaemonDownloadLimitBytes = 100ull * 1024 * 1024;

class PackageTransactionManager : public QObject
{
    Q_OBJECT

    Q_PROPERTY(
        PackageTransactionModel* model
        READ model
        CONSTANT
    )

    Q_PROPERTY(
        PackageTransaction* activeTransaction
        READ activeTransaction
        NOTIFY activeTransactionChanged
    )

    Q_PROPERTY(
        int queuedCount
        READ queuedCount
        NOTIFY queuedCountChanged
    )

    Q_PROPERTY(bool outcomeUncertain READ outcomeUncertain NOTIFY outcomeUncertainChanged)
    Q_PROPERTY(bool canCancelActive READ canCancelActive NOTIFY activeTransactionChanged)
    Q_PROPERTY(QString recoveryDetails READ recoveryDetails NOTIFY recoveryDetailsChanged)
    Q_PROPERTY(bool recoveryVerified READ recoveryVerified NOTIFY recoveryDetailsChanged)

    Q_PROPERTY(
        bool busy
        READ busy
        NOTIFY activeTransactionChanged
    )

public:
    explicit PackageTransactionManager(
        QObject *parent = nullptr
    );

    PackageTransactionModel *model() const;

    PackageTransaction *activeTransaction() const;

    int queuedCount() const;
    bool busy() const;
    Q_INVOKABLE bool acquireExternalOperation(QObject *owner);
    Q_INVOKABLE void releaseExternalOperation(QObject *owner);
    bool outcomeUncertain() const;
    bool canCancelActive() const;
    QString recoveryDetails() const;
    bool recoveryVerified() const { return m_recoveryVerified; }
    Q_INVOKABLE void recheckRecovery();
    Q_INVOKABLE void acknowledgeRecovery();

    Q_INVOKABLE QObject *enqueueInstall(
        const QString &packageName,
        const QString &repositoryId = QStringLiteral("ro-asd-beta")
    );

    Q_INVOKABLE QObject *enqueueRemove(
        const QString &packageName
    );

    Q_INVOKABLE QObject *enqueueUpgrade(
        const QString &packageName,
        const QString &repositoryId = QStringLiteral("ro-asd-beta")
    );

    Q_INVOKABLE void testDownloadOnlyActive();
    Q_INVOKABLE void executeActive();
    Q_INVOKABLE void cancelActive();
    Q_INVOKABLE void cancelTransaction(QObject *transaction);

    Q_INVOKABLE QObject *pendingTransaction(
        const QString &packageName
    ) const;

    void finishActive();
    void failActive(const QString &errorMessage);

signals:
    void activeTransactionChanged();
    void queuedCountChanged();
    void outcomeUncertainChanged();
    void recoveryDetailsChanged();

    void transactionEnqueued(
        PackageTransaction *transaction
    );

    void transactionActivated(
        PackageTransaction *transaction
    );

    void transactionResolved(
        PackageTransaction *transaction
    );

    void packageStateChanged(
        const QString &packageName
    );

    // Bildirimler için: işlem kesin sonuçla bitti.
    void transactionFinished(const QString &packageName, int operation);
    void transactionFailed(const QString &packageName, int operation,
                           const QString &errorMessage);

private:
    PackageTransaction *enqueue(
        const QString &packageName,
        PackageTransaction::Operation operation,
        const QString &repositoryId
    );

    PackageTransaction *findPendingTransaction(
        const QString &packageName
    ) const;

    void startNext();
    void persistPendingExecution();
    void clearPendingExecution();
    void setRecoveryDetails(const QString &details);
    void activateRecoveryHold(const QString &reason);
    QString journalPath() const;
    void resolveActive();
    void startControlledDownload();
    void finishControlledDownload(int exitCode, QProcess::ExitStatus status);
    void refreshControlledDownloadProgress();
    void cleanupControlledDownload();

    void updateDownloadSpeed(qulonglong downloadedBytes);
    void resetDownloadSpeedTracking();

    // İlerleme tek bir tekdüze 0-100 ölçeğindedir: indirme 0-90, RPM kurulumu
    // 90-99 (indirilecek bayt yoksa kurulum 0-99), bitişte 100. Hiçbir çağrı
    // ilerlemeyi geri götürmez.
    void advanceProgress(int value);
    void advanceDownloadProgress(int downloadPercent);
    void advanceRpmProgress(double fraction);

    void resetAndReleaseActive();
    void releaseActiveAndStartNext();
    void cancelActiveFinished();

    PackageTransactionModel *m_model = nullptr;
    Dnf5Backend *m_backend = nullptr;

    QQueue<PackageTransaction *> m_queue;

    PackageTransaction *m_activeTransaction = nullptr;
    QPointer<QObject> m_externalOwner;

    QHash<QString, qulonglong> m_downloadedById;
    QHash<QString, qulonglong> m_downloadTotalById;

    QElapsedTimer m_downloadSpeedTimer;
    qulonglong m_lastSpeedSampleBytes = 0;
    double m_smoothedDownloadSpeed = 0.0;

    bool m_cancelRequested = false;
    bool m_resetInProgress = false;
    bool m_downloadOnlyPhase = false;
    int m_rpmCompletedActions = 0;     // RPM aşamasında tamamlanan paket işlemleri
    QString m_rpmCurrentNevra;
    QString m_rpmCurrentKey;           // "nevra#eylem": aynı NEVRA'nın kurulum ve temizliğini ayırır
    QProcess *m_controlledDownload = nullptr;
    QTimer *m_downloadProgressTimer = nullptr;
    std::unique_ptr<QTemporaryDir> m_downloadDirectory;
    QVariantList m_approvedPlan;
    bool m_controlledProcessKilled = false;
    bool m_rpmPhaseStarted = false;
    bool m_outcomeUncertain = false;
    QString m_recoveryDetails;
    QString m_pendingPackage;
    QString m_pendingOperation;
    QString m_pendingStartedAt;
    bool m_recheckBusy = false;
    bool m_recoveryVerified = false;
};
