#pragma once

#include <QObject>
#include <QPointer>
#include <QString>
#include <QVariantList>

class QProcess;

class SourceManager : public QObject
{
    Q_OBJECT

public:
    enum RepositoryState {
        Unknown,
        Missing,
        Disabled,
        Ready,
        Unavailable,
        InvalidConfiguration,
        Unsupported
    };
    Q_ENUM(RepositoryState)

    Q_PROPERTY(
        bool checking
        READ checking
        NOTIFY checkingChanged
    )

    Q_PROPERTY(
        bool supportedSystem
        READ supportedSystem
        NOTIFY systemChanged
    )

    Q_PROPERTY(
        QString distroId
        READ distroId
        NOTIFY systemChanged
    )

    Q_PROPERTY(
        QString distroVersion
        READ distroVersion
        NOTIFY systemChanged
    )

    Q_PROPERTY(
        QString architecture
        READ architecture
        NOTIFY systemChanged
    )

    Q_PROPERTY(
        RepositoryState roAsdState
        READ roAsdState
        NOTIFY roAsdStateChanged
    )

    Q_PROPERTY(
        QString roAsdStatusText
        READ roAsdStatusText
        NOTIFY roAsdStateChanged
    )

    Q_PROPERTY(
        bool roAsdReady
        READ roAsdReady
        NOTIFY roAsdStateChanged
    )

    Q_PROPERTY(
        bool roAsdActionAvailable
        READ roAsdActionAvailable
        NOTIFY roAsdStateChanged
    )

    Q_PROPERTY(
        QString roAsdActionText
        READ roAsdActionText
        NOTIFY roAsdStateChanged
    )

    Q_PROPERTY(
        bool repositoryActionRunning
        READ repositoryActionRunning
        NOTIFY repositoryActionRunningChanged
    )

    Q_PROPERTY(
        QString repositoryActionError
        READ repositoryActionError
        NOTIFY repositoryActionErrorChanged
    )

    Q_PROPERTY(QVariantList rpmRepositories READ rpmRepositories NOTIFY rpmRepositoriesChanged)
    Q_PROPERTY(bool rpmRepositoriesLoading READ rpmRepositoriesLoading NOTIFY rpmRepositoriesChanged)
    Q_PROPERTY(QString rpmRepositoriesError READ rpmRepositoriesError NOTIFY rpmRepositoriesChanged)
    Q_PROPERTY(QString rpmRepositoryMutationId READ rpmRepositoryMutationId NOTIFY rpmRepositoriesChanged)
    Q_PROPERTY(QObject *transactionManager READ transactionManager WRITE setTransactionManager)

public:
    explicit SourceManager(QObject *parent = nullptr);
    SourceManager(const QString &dnf5Path, QObject *parent);

    bool checking() const;
    bool supportedSystem() const;

    QString distroId() const;
    QString distroVersion() const;
    QString architecture() const;

    RepositoryState roAsdState() const;
    QString roAsdStatusText() const;

    bool roAsdReady() const;
    bool roAsdActionAvailable() const;
    QString roAsdActionText() const;

    bool repositoryActionRunning() const;
    QString repositoryActionError() const;
    QVariantList rpmRepositories() const;
    bool rpmRepositoriesLoading() const;
    QString rpmRepositoriesError() const;
    QString rpmRepositoryMutationId() const;
    QObject *transactionManager() const { return m_transactionManager.data(); }
    void setTransactionManager(QObject *manager) { m_transactionManager = manager; }

    // Official ro-asd-beta definition shipped by ro-asd-repos (R2 channels).
    static bool isOfficialRoAsdBetaSource(
        const QString &baseUrl,
        const QString &mirrorList
    );

    Q_INVOKABLE void refresh();
    Q_INVOKABLE void executeRoAsdAction();
    Q_INVOKABLE void refreshRpmRepositories();
    Q_INVOKABLE void setRpmRepositoryEnabled(const QString &repoId, bool enabled);

signals:
    void checkingChanged();
    void systemChanged();
    void roAsdStateChanged();

    void repositoryActionRunningChanged();
    void repositoryActionErrorChanged();
    void rpmRepositoriesChanged();

private:
    void detectSystem();
    void detectRoAsdRepository();
    void queryRoAsdEffectiveState();

    void setChecking(bool value);

    void setRepositoryActionRunning(bool value);
    void setRepositoryActionError(
        const QString &message
    );

    void setRoAsdState(
        RepositoryState state,
        const QString &statusText
    );

    static QString readOsReleaseValue(
        const QString &key
    );

    static QString repositoryStateName(
        RepositoryState state
    );

private:
    bool m_checking = false;
    bool m_supportedSystem = false;

    QString m_distroId;
    QString m_distroVersion;
    QString m_architecture;

    RepositoryState m_roAsdState = Unknown;
    QString m_roAsdStatusText =
        QStringLiteral("Depo durumu kontrol edilmedi.");

    QProcess *m_repositoryProcess = nullptr;
    QProcess *m_repositoryStateProcess = nullptr;
    QProcess *m_rpmRepositoryListProcess = nullptr;
    QProcess *m_rpmRepositoryMutationProcess = nullptr;
    QString m_dnf5Path;
    QPointer<QObject> m_transactionManager;

    bool m_repositoryStateQueryPending = false;
    bool m_repositoryActionRunning = false;
    QString m_repositoryActionError;
    QVariantList m_rpmRepositories;
    bool m_rpmRepositoriesLoading = false;
    QString m_rpmRepositoriesError;
    QString m_rpmRepositoryMutationId;
};
