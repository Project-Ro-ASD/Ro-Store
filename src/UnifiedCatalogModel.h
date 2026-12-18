#pragma once

#include <QAbstractListModel>
#include <QHash>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>
#include <QVector>

// Bir kaynaktan gelen tek kayıt. Kaynaklar: "roasd" (Ro-ASD kataloğu), "fedora"
// (Fedora AppStream) ve "flathub" (Flatpak/Flathub). UnifiedCatalogModel aynı
// uygulamayı birden çok kaynakta bulursa tek satırda birleştirir.
struct UnifiedEntry
{
    QString source;
    QString id;              // AppStream veya Flatpak kimliği (örn. org.gimp.GIMP)
    QString packageName;     // RPM paket adı (yalnız roasd ve fedora)
    QString name;
    QString summary;
    QString description;
    QString developer;
    QString iconUrl;
    QString version;
    QString date;            // yyyy-MM-dd; boş olabilir
    QStringList categories;  // freedesktop kategorileri ya da Ro-ASD kategori dizgisi
    int screenshotCount = 0;
    bool openSource = false;
    bool featured = false;
    int priority = 999;
};

// Birleşik katalog: kaynakları tek listede toplar, 8 mağaza kategorisine eşler ve
// süzülmüş + sıralanmış görünümü bir liste modeli olarak sunar (sanallaştırılmış
// GridView için tek model; ek proxy gerekmez).
class UnifiedCatalogModel : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(int count READ count NOTIFY countChanged)
    Q_PROPERTY(int totalCount READ totalCount NOTIFY catalogChanged)
    // Bölüme göre: ana katalog (Ro-ASD + Fedora) ya da Flathub bölümü (sourceFilter "flathub").
    Q_PROPERTY(QVariantList categoryList READ categoryList NOTIFY categoriesChanged)
    // Her zaman ana katalog sayıları (kenar çubuğu, ana sayfa).
    Q_PROPERTY(QVariantList mainCategoryList READ mainCategoryList NOTIFY catalogChanged)
    // Ana katalogdaki uygulama sayısı (yalnız Flathub'da olanlar hariç).
    Q_PROPERTY(int mainCount READ mainCount NOTIFY catalogChanged)
    // Flathub'da bulunan uygulama sayısı (RPM'i de olanlar dahil).
    Q_PROPERTY(int flathubCount READ flathubCount NOTIFY catalogChanged)
    Q_PROPERTY(bool flathubSection READ flathubSection NOTIFY sourceFilterChanged)
    // Ana katalogda ararken yalnız Flathub'da bulunan eşleşmelerin sayısı (ayrı gösterilir).
    Q_PROPERTY(int flathubMatchCount READ flathubMatchCount NOTIFY countChanged)
    Q_PROPERTY(QVariantMap sourceCounts READ sourceCounts NOTIFY catalogChanged)
    Q_PROPERTY(QString category READ category WRITE setCategory NOTIFY categoryChanged)
    Q_PROPERTY(QString subcategory READ subcategory WRITE setSubcategory NOTIFY subcategoryChanged)
    Q_PROPERTY(QString sourceFilter READ sourceFilter WRITE setSourceFilter NOTIFY sourceFilterChanged)
    Q_PROPERTY(bool openSourceOnly READ openSourceOnly WRITE setOpenSourceOnly NOTIFY openSourceOnlyChanged)
    Q_PROPERTY(bool hideInstalled READ hideInstalled WRITE setHideInstalled NOTIFY hideInstalledChanged)
    Q_PROPERTY(QString searchText READ searchText WRITE setSearchText NOTIFY searchTextChanged)
    Q_PROPERTY(QString sortMode READ sortMode WRITE setSortMode NOTIFY sortModeChanged)

public:
    enum Roles {
        UidRole = Qt::UserRole + 1,
        AppIdRole,
        NameRole,
        SummaryRole,
        CategoryKeyRole,
        CategoryNameRole,
        SubcategoryRole,
        SourcesRole,
        PrimarySourceRole,
        InstalledRole,
        OpenSourceRole,
        IconUrlRole,
        VersionRole,
        DateRole,
        DeveloperRole
    };

    explicit UnifiedCatalogModel(QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    int count() const { return m_view.size(); }
    int totalCount() const { return m_all.size(); }
    QVariantList categoryList() const;
    QVariantList mainCategoryList() const { return m_categoryList; }
    int mainCount() const { return m_mainCount; }
    int flathubCount() const { return m_flathubCount; }
    bool flathubSection() const { return m_source == QLatin1String("flathub"); }
    int flathubMatchCount() const { return m_flathubMatchCount; }
    QVariantMap sourceCounts() const { return m_sourceCounts; }

    QString category() const { return m_category; }
    void setCategory(const QString &key);
    QString subcategory() const { return m_subcategory; }
    void setSubcategory(const QString &label);
    QString sourceFilter() const { return m_source; }
    void setSourceFilter(const QString &source);
    bool openSourceOnly() const { return m_openSourceOnly; }
    void setOpenSourceOnly(bool value);
    bool hideInstalled() const { return m_hideInstalled; }
    void setHideInstalled(bool value);
    QString searchText() const { return m_search; }
    void setSearchText(const QString &text);
    QString sortMode() const { return m_sort; }
    void setSortMode(const QString &mode);

    // Bir kaynağın kayıtlarını tümüyle değiştirir ve birleşik listeyi yeniden kurar.
    void setSourceEntries(const QString &source, const QVector<UnifiedEntry> &entries);
    // Kurulu işaretleri: RPM paket adları ve uygulama kimlikleri (AppStream/Flatpak).
    // flatpakIds verilirse Flatpak kurulu durumu yalnız ondan, RPM kurulu durumu yalnız
    // paket adlarından hesaplanır (kaynaklar arası karışmaz). Verilmezse (eski çağrı)
    // appIds her iki tür için kullanılır.
    void setInstalledMarkers(const QSet<QString> &rpmPackages, const QSet<QString> &appIds,
                             const QSet<QString> &flatpakIds);
    void setInstalledMarkers(const QSet<QString> &rpmPackages, const QSet<QString> &appIds);

    Q_INVOKABLE QVariantMap get(int row) const;
    Q_INVOKABLE int categoryCount(const QString &category) const;
    // Kategorideki alt kategori etiketleri, çoktan aza: [{label, count}].
    Q_INVOKABLE QVariantList subcategories(const QString &category, int limit = 10) const;
    // Kategorinin en zengin kayıtlarının simge adresleri (kutu önizlemesi).
    Q_INVOKABLE QStringList sampleIcons(const QString &category, int limit = 4) const;
    // Verilen uygulama kimliklerinin kayıtları (hazır seçkiler); bulunamayanlar atlanır.
    Q_INVOKABLE QVariantList byIds(const QStringList &ids) const;
    // RPM paket adına (Fedora ya da Ro-ASD) göre kayıt; bulunamazsa boş harita.
    Q_INVOKABLE QVariantMap byPackage(const QString &packageName) const;
    Q_INVOKABLE QVariantList recent(int limit) const;
    Q_INVOKABLE QVariantList roAsdFeatured(int limit) const;
    // Kurulu olmayan, simgesi olan en zengin kayıtlar; category boşsa tümü.
    Q_INVOKABLE QVariantList recommendations(const QString &category, int limit) const;
    // Kurulu uygulamaların en çok bulunduğu kategoriler: [{key, name, icon, count}].
    Q_INVOKABLE QVariantList topInstalledCategories(int limit) const;
    Q_INVOKABLE int installedCount() const;
    // Kataloğa eşleşen kurulu uygulamalar, ada göre (yalnız QA önizlemesi ve başlatıcı için).
    Q_INVOKABLE QVariantList installedApps(int limit) const;

    // Kategori eşlemesi (statik; birim testleri için açık).
    static QString mapCategory(const QStringList &tokens, QString *subcategory = nullptr);
    static QStringList categoryKeys();
    static QString categoryName(const QString &key);
    static QString categoryIcon(const QString &key);

signals:
    void countChanged();
    void catalogChanged();
    void categoriesChanged();
    void categoryChanged();
    void subcategoryChanged();
    void sourceFilterChanged();
    void openSourceOnlyChanged();
    void hideInstalledChanged();
    void searchTextChanged();
    void sortModeChanged();

private:
    struct App
    {
        QString uid;
        QString id;
        QString name;
        QString nameKey;       // küçük harf, arama ve sıralama için
        QString searchBlob;    // ad + özet + geliştirici + paket + kimlik, küçük harf
        QString summary;
        QString description;
        QString developer;
        QString iconUrl;
        QString version;       // ilk dolu sürüm (yalnız genel gösterim; karar vermek için kullanılmaz)
        // Sürüm ve kurulu durumu KAYNAK BAŞINA tutulur: birleşik kayıtta bir kaynağın
        // sürümü ötekinin güncelleme/kurulu kararında kullanılmaz.
        QString roVersion;
        QString rpmVersion;
        QString flatpakVersion;
        bool roInstalled = false;
        bool rpmInstalled = false;
        bool flatpakInstalled = false;
        QString date;
        QString category;
        QString subcategory;
        QStringList sources;
        QString roPackage;
        QString rpmPackage;
        QString flatpakId;
        bool openSource = false;
        bool featured = false;
        bool installed = false;
        int priority = 999;
        int score = 0;
        int screenshots = 0;
    };

    static QString normalizedId(const QString &id);
    void rebuild();
    bool isInstalled(const App &app) const;
    void applySourceInstalled(App &app) const;
    void refreshInstalledFlags();
    void applyView();
    bool matches(const App &app) const;
    QVariantMap toMap(const App &app) const;
    QVariantList pick(const QVector<int> &indexes, int limit) const;

    QHash<QString, QVector<UnifiedEntry>> m_entries;
    QVector<App> m_all;
    QVector<int> m_view;
    QSet<QString> m_installedRpm;
    QSet<QString> m_installedIds;
    QSet<QString> m_installedFlatpak;
    QVariantList m_categoryList;
    QVariantMap m_sourceCounts;
    QHash<QString, int> m_categoryCounts;              // ana katalog
    QHash<QString, QHash<QString, int>> m_subCounts;
    QHash<QString, int> m_flathubCategoryCounts;       // Flathub bölümü
    QHash<QString, QHash<QString, int>> m_flathubSubCounts;
    int m_mainCount = 0;
    int m_flathubCount = 0;
    int m_flathubMatchCount = 0;

    QString m_category;
    QString m_subcategory;
    QString m_source;
    bool m_openSourceOnly = false;
    bool m_hideInstalled = false;
    QString m_search;
    QString m_sort = QStringLiteral("recommended");
    int m_lastCount = -1;
};
