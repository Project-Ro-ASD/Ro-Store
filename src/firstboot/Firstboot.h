#pragma once

#include <QByteArray>
#include <QHash>
#include <QJsonObject>
#include <QJsonValue>
#include <QString>
#include <QStringList>
#include <QVector>

// İlk açılış uygulama seçimi: Ro-Plasma-Setup'ın Tercihler sayfası ile Ro-Store arasındaki
// sözleşme (v1). Sayfa kataloğu okur ve kullanıcının seçimini bir dosyaya yazar; kurulumu
// root çalışan ro-store-firstboot servisi yapar, Ro-Store kullanıcı tarafı ilerlemeyi gösterir.
//
//  - Katalog (Ro-Store paketi kurar, root'a ait): /usr/share/ro-store/firstboot/catalog-v1.json
//  - Seçim (sihirbaz yazar, plasma-setup kullanıcısına ait):
//    /var/lib/ro-asd/firstboot/apps/selection-v1.json
//  - Durum (servis yazar, herkes okur): /var/lib/ro-store/firstboot/status-v1.json
//
// Seçim dosyası root olmayan bir kullanıcıya ait olduğundan yalnız kimlikleri okunur; paket
// adları, kaldırılacak paketler ve varsayılan uygulama dosyaları her zaman katalogdan gelir.
namespace Firstboot {

inline constexpr int kSelectionMaxBytes = 64 * 1024;
inline constexpr int kMaxAppsPerCategory = 3;

QString defaultCatalogPath();
QString defaultSelectionPath();
QString defaultStateDir();
QString statusFileName();     // status-v1.json
QString finishedFileName();   // finished
QString setupDonePath();      // /etc/plasma-setup-done
// Dosyayı sihirbaz mı yazdı ("Plasma Setup completed at ...")? livesys (canlı ISO) ve paket
// betikleri aynı dosyayı boş oluşturur; o zaman kullanıcı seçim yapma fırsatı bulmamıştır.
bool setupCompletedByWizard(const QString &path);

// ^[a-z0-9][a-z0-9._-]{0,63}$ (sihirbazla aynı desen).
bool plainId(const QString &id);

struct App {
    QString id;
    QString name;
    QString icon;           // katalogdaki hâli: "icons/x.png" ya da tema adı
    QString category;
    QString rpm;
    QString flatpak;
    bool preinstalled = false;
    bool available = true;
    QStringList removePatterns;   // yalnız preinstalled: kaldırılabilecek paketler (glob)
    QJsonValue desktop;           // varsayılan uygulama: dosya adı ya da {rol: dosya adı}
};

struct Category {
    QString id;
    bool defaultHandler = false;
    QStringList apps;
};

class Catalog
{
public:
    static Catalog fromJson(const QByteArray &data, const QString &baseDir, QString *error = nullptr);
    static Catalog load(const QString &path, QString *error = nullptr);

    bool isValid() const { return !m_categories.isEmpty(); }
    const QVector<Category> &categories() const { return m_categories; }
    const Category *category(const QString &id) const;
    const App *app(const QString &id) const;
    // Mutlak simge dosyası yolu ya da tema adı.
    QString iconSource(const App &app) const;
    // Paketlenen katalog için sözleşme denetimi (testler); boşsa uygun.
    QStringList problems() const;

private:
    QVector<Category> m_categories;
    QHash<QString, App> m_apps;
    QString m_baseDir;
    QStringList m_skipped;
};

// Seçim dosyasını güvenle okur: bağlantı izlenmez, yalnız düzenli ve küçük dosya.
enum class SelectionRead { Ok, Missing, Rejected };
SelectionRead readSelection(const QString &path, QJsonObject *selection, QString *error);

struct Plan {
    QVector<const App *> installs;    // katalog sırasıyla
    QVector<const App *> removals;    // yerine kurulan uygulama başarılı olursa kaldırılacak
    QHash<QString, QString> defaults; // kategori -> uygulama kimliği
    QStringList ignored;              // tanılama: kabul edilmeyen girdiler
    bool isEmpty() const { return installs.isEmpty() && removals.isEmpty(); }
};

Plan makePlan(const Catalog &catalog, const QJsonObject &selection);

// Kurulu paket adlarından katalogdaki desenlere uyanlar (sırası korunur).
QStringList matchPackages(const QStringList &installedNames, const QStringList &patterns);
// "firefox-162.0-1.fc44.x86_64" -> "firefox" (epoch'lu biçim de).
QString packageNameFromNevra(const QString &nevra);
// dnf5 --store ile kaydedilen transaction.json: her satır yalnız izin verilen paketin
// kaldırılması olmalı. Uymayanlar döner; JSON okunamazsa error doldurulur.
QStringList unexpectedInStoredTransaction(const QByteArray &transactionJson,
                                          const QStringList &allowedNames, QString *error);

struct ItemStatus {
    QString id;
    QString name;
    QString category;
    QString icon;     // mutlak yol ya da tema adı
    QString source;   // "rpm" | "flatpak" | "" (henüz seçilmedi)
    QString state;    // pending | installing | installed | failed
    QString error;
};

struct RemovalStatus {
    QString id;
    QString name;
    QString category;
    QString state;    // pending | removed | absent | kept | failed
    QString detail;
    QStringList packages;
};

struct Status {
    QString state;    // nothing | waiting-network | running | finished
    QString started;
    QString updated;
    bool dryRun = false;
    QVector<ItemStatus> items;
    QVector<RemovalStatus> removals;
    QJsonObject defaults;   // kategori -> {id, name, desktop}

    int total() const { return int(items.size()); }
    int completed() const;   // kurulan + kurulamayan
    int installed() const;
    int failed() const;
    QString currentName() const;
    QStringList failedNames() const;
    QStringList removedNames() const;
    QStringList keptNames() const;

    QJsonObject toJson() const;
    static Status fromJson(const QJsonObject &object);
    static bool load(const QString &path, Status *status);
    bool save(const QString &path) const;
};

} // namespace Firstboot
