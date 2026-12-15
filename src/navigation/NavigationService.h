#pragma once

#include <QDBusContext>
#include <QDBusMessage>
#include <QHash>
#include <QObject>
#include <QStringList>
#include <functional>
#include <memory>

#include "PackageLookup.h"

class QTimer;

// org.projectro.RoStore.Navigation1 — sürüm 1, yalnız gezinme sağlayan oturum D-Bus
// arayüzü. Paket ayrıntısını ya da aramayı açar; kurulum, kaldırma, güncelleme ya da
// ayrıcalıklı hiçbir işlem başlatamaz. İşlem ve onay, mevcut arayüzde kullanıcıda kalır.
//
// Yanıt ertelenir: başarı, istenen görünüm gerçekten açıldıktan sonra döner. Soğuk
// başlangıçta arayüz hazır olana kadar gelen istekler bekletilir.
class NavigationService : public QObject, protected QDBusContext
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.projectro.RoStore.Navigation1")
    Q_PROPERTY(bool uiReady READ uiReady WRITE setUiReady NOTIFY uiReadyChanged)

public:
    static constexpr uint ContractVersion = 1;
    static constexpr int MaxPendingRequests = 8;

    static QString serviceName();
    static QString objectPath();
    static QString interfaceName();
    static QString errorName(const QString &suffix);
    static QStringList capabilities();

    using Lookup = std::function<void(const QString &packageId, PackageLookup::Callback done)>;

    explicit NavigationService(QObject *parent = nullptr);
    ~NavigationService() override;

    void setLookup(Lookup lookup);
    void setRequestTimeoutMs(int milliseconds);

    bool uiReady() const;
    void setUiReady(bool ready);

    // Uygulama içinden (appstream:// bağlantısı gibi) D-Bus'sız gezinme. Paket önce aynı
    // salt okunur sorguyla doğrulanır; bulunamazsa ve fallbackQuery verildiyse arama açılır.
    void openLocal(const QString &kind, const QString &packageId,
                   const QString &fallbackQuery = QString());

    // QML, navigationRequested ile gelen isteği gerçekleştirince sonucu bildirir.
    Q_INVOKABLE void complete(int requestId, bool opened, const QString &detail = QString());

public Q_SLOTS:
    Q_SCRIPTABLE uint GetCapabilities(QStringList &capabilities);
    Q_SCRIPTABLE void OpenPackage(const QString &packageId, const QString &repositoryId);
    Q_SCRIPTABLE void OpenSearch(const QString &packageId, const QString &repositoryId);

signals:
    // kind: "package" ya da "search". Pencereyi öne getirip görünümü açmak QML'in işidir.
    void navigationRequested(int requestId, const QString &kind, const QString &packageId,
                             const QString &repositoryId);
    void uiReadyChanged();

private:
    struct Request;

    void begin(const QString &kind, const QString &packageId, const QString &repositoryId);
    int enqueue(const QString &kind, const QString &packageId, const QString &repositoryId);
    void start(int requestId);
    void onLookupFinished(int requestId, const PackageLookupResult &result);
    void dispatch(int requestId);
    void finish(int requestId, const QString &errorSuffix, const QString &detail);

    QHash<int, std::shared_ptr<Request>> m_requests;
    Lookup m_lookup;
    int m_nextRequestId = 1;
    int m_requestTimeoutMs = 20000;
    bool m_uiReady = false;
    bool m_shuttingDown = false;
};

// org.projectro.RoStore.Application1 — tek örnek için: ikinci kez başlatılan Ro-Store
// (bildirim, Sistem Ayarları girişi, appstream:// bağlantısı, dosya açma) isteğini
// çalışan örneğe iletip çıkar. activationToken: Wayland'de pencereyi öne getirmek için
// ikinci sürecin aldığı XDG_ACTIVATION_TOKEN (boş olabilir).
class ApplicationService : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.projectro.RoStore.Application1")

public:
    using QObject::QObject;

    static QString objectPath();
    static QString interfaceName();

public Q_SLOTS:
    Q_SCRIPTABLE void Activate() { emit activateRequested(); }
    Q_SCRIPTABLE void ActivateSection(const QString &section, const QString &activationToken);
    Q_SCRIPTABLE void Open(const QStringList &uris, const QString &activationToken);

signals:
    void activateRequested();
    void sectionRequested(const QString &section);
    void openRequested(const QStringList &uris);
};
