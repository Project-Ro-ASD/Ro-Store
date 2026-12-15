#pragma once
#include <QHash>
#include <QObject>
#include <QPointer>
#include <QProcess>
#include <QString>
#include <QStringList>
#include <QVariantList>

class Dnf5Backend;
class QNetworkAccessManager;

// Fedora release upgrade (e.g. 44 -> 45) without a terminal: the same steps as
// `dnf5 system-upgrade download --releasever=N` followed by `dnf5 offline reboot`,
// done through dnf5daemon. Packages are only downloaded and staged; RPM changes run
// during the next boot and only after a separate, explicit reboot approval.
//
// The upgrade is offered only when Ro-ASD publishes the next release's channel
// (packages.ro-asd.org/channels/fedora/N/<channel>/<arch>.txt). Without that tree
// the Ro-ASD repository fails closed and the plan is refused.
class SystemReleaseUpgrade : public QObject {
    Q_OBJECT
    Q_PROPERTY(QObject* transactionManager READ transactionManager WRITE setTransactionManager NOTIFY changed)
    Q_PROPERTY(QString currentRelease READ currentRelease NOTIFY changed)
    Q_PROPERTY(QString targetRelease READ targetRelease NOTIFY changed)
    // Ro-ASD names for the user ("Ro-ASD 44" → "Ro-ASD 45"); Fedora numbers stay internal.
    Q_PROPERTY(QString currentLabel READ currentLabel NOTIFY changed)
    Q_PROPERTY(QString targetLabel READ targetLabel NOTIFY changed)
    Q_PROPERTY(bool available READ available NOTIFY changed)
    Q_PROPERTY(bool checking READ checking NOTIFY changed)
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    Q_PROPERTY(bool ready READ ready NOTIFY changed)
    Q_PROPERTY(bool preparing READ preparing NOTIFY changed)
    Q_PROPERTY(bool offlineReady READ offlineReady NOTIFY changed)
    Q_PROPERTY(bool outcomeUnknown READ outcomeUnknown NOTIFY changed)
    Q_PROPERTY(bool completed READ completed NOTIFY changed)
    Q_PROPERTY(bool unsafePlan READ unsafePlan NOTIFY changed)
    Q_PROPERTY(bool rebootRequestRunning READ rebootRequestRunning NOTIFY changed)
    Q_PROPERTY(QString message READ message NOTIFY changed)
    Q_PROPERTY(QString planText READ planText NOTIFY changed)
    Q_PROPERTY(QString removalText READ removalText NOTIFY changed)
    Q_PROPERTY(int planCount READ planCount NOTIFY changed)
    Q_PROPERTY(int removalCount READ removalCount NOTIFY changed)
    Q_PROPERTY(int downgradeCount READ downgradeCount NOTIFY changed)
    Q_PROPERTY(qulonglong planBytes READ planBytes NOTIFY changed)
    Q_PROPERTY(int progressPercent READ progressPercent NOTIFY changed)
public:
    explicit SystemReleaseUpgrade(QObject *parent = nullptr);
    ~SystemReleaseUpgrade() override;

    QObject *transactionManager() const { return m_manager.data(); }
    void setTransactionManager(QObject *manager);
    QString currentRelease() const { return m_currentRelease; }
    QString targetRelease() const { return m_targetRelease; }
    QString currentLabel() const { return labelFor(m_currentRelease); }
    QString targetLabel() const { return labelFor(m_targetRelease); }
    bool available() const { return m_available; }
    bool checking() const { return m_checking; }
    bool busy() const { return m_busy; }
    bool ready() const { return m_ready; }
    bool preparing() const { return m_preparing; }
    bool offlineReady() const { return m_offlineReady; }
    bool outcomeUnknown() const { return m_outcomeUnknown; }
    bool completed() const { return m_completed; }
    bool unsafePlan() const { return m_unsafePlan; }
    bool rebootRequestRunning() const { return m_rebootRequestRunning; }
    QString message() const { return m_message; }
    QString planText() const { return m_planText; }
    QString removalText() const { return m_removalText; }
    int planCount() const { return m_planCount; }
    int removalCount() const { return m_removalCount; }
    int downgradeCount() const { return m_downgradeCount; }
    qulonglong planBytes() const { return m_planBytes; }
    int progressPercent() const { return m_progressPercent; }

    // Looks for the next release's Ro-ASD channel; read-only, no DNF5 session.
    Q_INVOKABLE void checkAvailability(const QString &channel);
    // Resolves the whole upgrade in one DNF5 goal; never changes the system.
    Q_INVOKABLE void resolve();
    // Downloads and stages the resolved plan for the next boot (no reboot).
    Q_INVOKABLE void stageOffline();
    Q_INVOKABLE void abandonPlan();
    Q_INVOKABLE void requestConfirmedReboot();
    Q_INVOKABLE void discardPrepared();
    // Clears the safety record after the user saw that the upgrade was not applied.
    Q_INVOKABLE void acknowledgeNotApplied();


signals:
    void changed();

private:
    void fail(const QString &message);
    void readProductRelease();
    QString labelFor(const QString &fedoraRelease) const;
    // Outcome unknown: block new attempts but never leave buttons or the lock stuck.
    void markOutcomeUnknown(const QString &message);
    // Drops the target-release DNF5 session; only when no transaction can be running.
    void disposeBackend();
    void releaseLock();
    void recoverFromJournal();
    void beginOfflineStage();
    void verifyOfflineStatus();
    void beginConfirmedReboot();
    bool writeJournal();
    QString journalPath() const;
    void onPlanResolved(const QVariantList &items, qulonglong bytes);

    QPointer<QObject> m_manager;
    Dnf5Backend *m_backend = nullptr;
    QNetworkAccessManager *m_network = nullptr;
    QPointer<QProcess> m_rebootProcess;
    QHash<QString, qulonglong> m_downloadById;
    QString m_currentRelease;
    QString m_productName;
    QString m_productRelease;
    QString m_productBaseRelease;
    QString m_targetRelease;
    QString m_message;
    QString m_planText;
    QString m_removalText;
    int m_planCount = 0;
    int m_removalCount = 0;
    int m_downgradeCount = 0;
    qulonglong m_planBytes = 0;
    int m_progressPercent = 0;
    bool m_available = false;
    bool m_checking = false;
    bool m_busy = false;
    bool m_ready = false;
    bool m_preparing = false;
    bool m_preflightRunning = false;
    bool m_offlineReady = false;
    bool m_outcomeUnknown = false;
    bool m_completed = false;
    bool m_unsafePlan = false;
    bool m_rebootRequestRunning = false;
    bool m_locked = false;
    bool m_discardRunning = false;
    QString m_channel = QStringLiteral("beta");
};
