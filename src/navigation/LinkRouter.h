#pragma once

#include <QObject>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>

class NavigationService;

namespace AppStream {
class Pool;
}

// Ro-Store'a dışarıdan gelen bağlantı ve dosyalar (Discover'ın yerine):
//   appstream://<bileşen> ve appstream:<bileşen>  → uygulama sayfası
//     (Plasma menüsündeki "Kaldır veya Eklentileri Yönet…", KRunner, Dolphin'in
//      "KFind/Konsole/Filelight kur" eylemleri, web sayfalarındaki bağlantılar)
//   flatpak+https://…/x.flatpakref, *.flatpakref       → Flatpak kurulum onayı
//   *.flatpakrepo                                       → Flatpak deposu ekleme onayı
//   *.rpm                                               → yerel paket kurulum onayı
//
// Hiçbiri kendiliğinden kurulum başlatmaz: yalnız ilgili sayfayı ya da onay penceresini
// açar. İstekler arayüz hazır olana kadar bekletilir (soğuk başlangıç).
class LinkRouter : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool uiReady READ uiReady WRITE setUiReady NOTIFY uiReadyChanged)

public:
    explicit LinkRouter(QObject *parent = nullptr);
    ~LinkRouter() override;

    void setNavigation(NavigationService *navigation) { m_navigation = navigation; }

    // Komut satırı argümanlarından bağlantı/dosya olanları seçer (QA bayrak değerleri
    // gibi diğerlerini atlar).
    static QStringList linkArguments(const QStringList &arguments);

    // appstream:// ya da appstream: bağlantısından bileşen kimliği; geçersizse boş.
    static QString componentIdFromUrl(const QString &url);

    bool uiReady() const { return m_uiReady; }
    void setUiReady(bool ready);

    // Argümanları sınıflandırıp ilgili isteği yayar.
    Q_INVOKABLE void open(const QStringList &uris);

    // QML: katalogda bulunamayan bileşen için AppStream havuzuna bakar (ilk kullanımda birkaç
    // saniye sürer) ve componentRequested'i resolved=true ile yeniden yayar.
    Q_INVOKABLE void resolveComponent(const QString &componentId);

    // QML: katalogda bulunamayan bileşen için RPM paketini doğrulayıp açar, yoksa arar.
    Q_INVOKABLE void openPackage(const QString &packageName, const QString &fallbackQuery);

    // Yerel .rpm dosyasının adı, sürümü, özeti ve imza durumu (rpm -qp / rpm -K, salt okunur).
    // Sonuç rpmInspected ile gelir.
    Q_INVOKABLE void inspectRpm(const QString &path);

signals:
    void uiReadyChanged();
    // resolved=false: yalnız kimlik (önce katalogda aranır). resolved=true: AppStream havuzundan
    // gelen paket adları ve Flatpak kimliğiyle (boş olabilir).
    void componentRequested(const QString &componentId, const QStringList &packageNames,
                            const QString &flatpakId, const QString &query, bool resolved);
    // source: yerel dosya yolu ya da https adresi.
    void flatpakRefRequested(const QString &source);
    void flatpakRepoRequested(const QString &path);
    void rpmFileRequested(const QString &path);
    void unsupportedRequested(const QString &uri);
    // ok, error, path, name, version, arch, summary, signature ("ok" | "missing-key" | "bad" | "unsigned")
    void rpmInspected(const QVariantMap &info);

private:
    struct Pending {
        QString signal;
        QVariantList args;
    };
    void openOne(const QString &uri);
    void finishComponent(const QString &componentId);
    void post(const QString &signal, const QVariantList &args);
    void deliver(const Pending &pending);

    NavigationService *m_navigation = nullptr;
    AppStream::Pool *m_pool = nullptr;
    bool m_poolLoaded = false;
    bool m_poolFailed = false;
    QStringList m_waitingComponents;
    QList<Pending> m_pending;
    bool m_uiReady = false;
};
