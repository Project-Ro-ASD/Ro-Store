#pragma once

#include <QAbstractListModel>
#include <QNetworkAccessManager>
#include <QStringList>
#include <QUrl>
#include <QVector>
#include <QVariantList>

struct AppInfo
{
    QString id;
    QString packageName;
    QString appName;
    QString summary;
    QString description;
    QString category;
    QString developer;
    QString source;
    QString latestVersion;
    QString installPackage;
    QString icon;
    QString iconUrl;
    bool featured = false;
    int priority = 999;
};

class CatalogModel : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(bool loading READ loading NOTIFY loadingChanged)
    Q_PROPERTY(QString error READ error NOTIFY errorChanged)

    Q_PROPERTY(QString searchText READ searchText WRITE setSearchText NOTIFY searchTextChanged)
    Q_PROPERTY(QString categoryFilter READ categoryFilter WRITE setCategoryFilter NOTIFY categoryFilterChanged)
    Q_PROPERTY(QStringList categories READ categories NOTIFY categoriesChanged)

public:
    enum Roles {
        IdRole = Qt::UserRole + 1,
        PackageNameRole,
        AppNameRole,
        SummaryRole,
        DescriptionRole,
        CategoryRole,
        DeveloperRole,
        SourceRole,
        LatestVersionRole,
        InstallPackageRole,
        IconRole,
        IconUrlRole,
        FeaturedRole,
        PriorityRole
    };

    explicit CatalogModel(QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    bool loading() const;
    QString error() const;

    QString searchText() const;
    void setSearchText(const QString &text);

    QString categoryFilter() const;
    void setCategoryFilter(const QString &category);

    QStringList categories() const;

    Q_INVOKABLE void load(const QUrl &url);
    // Resolves the channel pointer on packages.ro-asd.org and loads the catalog of the
    // snapshot DNF sees for this channel and architecture.
    Q_INVOKABLE void loadChannel(const QString &channel);
    // Sistemde açık en yeni Ro-ASD kanalı (dev > beta > stable): kurulumda dnf o kanaldaki
    // sürümü seçer, katalog da aynı kanaldan okunur. Açık kanal yoksa "beta".
    Q_INVOKABLE QString preferredChannel() const;
    // .repo dosya içeriklerinden açık Ro-ASD kanalını seçer (test edilebilir saf işlev).
    // overrideFileContents: /etc/dnf/repos.override.d (dnf5 config-manager setopt); yalnız
    // yazdığı anahtarları değiştirir ve depo dosyalarından sonra uygulanır.
    static QString preferredChannelFromRepos(const QStringList &repoFileContents,
                                             const QStringList &overrideFileContents = {});

    // Both follow the installed Fedora release (os-release VERSION_ID), as the
    // ro-asd-repos mirrorlist does through $releasever.
    static QUrl catalogUrlFromPointer(const QByteArray &pointer, const QString &fedoraRelease);
    static QUrl channelPointerUrl(const QString &channel, const QString &architecture,
                                  const QString &fedoraRelease);
    static bool isFedoraRelease(const QString &value);
    Q_INVOKABLE QVariantList searchSnapshot(const QString &query) const;
    // Süzgeçten bağımsız tüm katalog (birleşik katalog için). Alanlar: id, packageName,
    // name, summary, description, category, developer, version, iconUrl, featured, priority.
    Q_INVOKABLE QVariantList allEntries() const;

signals:
    void loadingChanged();
    void errorChanged();
    void searchTextChanged();
    void categoryFilterChanged();
    void categoriesChanged();
    // Yeni bir katalog anlık görüntüsü ayrıştırıldı (arama süzgeci değişimlerinde yayılmaz).
    void catalogLoaded();

private:
    void setLoading(bool value);
    void removeStaleCaches(const QString &directory, const QString &keep) const;
    void commitPendingPointer();
    bool retryPreviousSnapshot();
    void setError(const QString &message);
    bool parseCatalog(const QByteArray &jsonData, const QUrl &catalogUrl);
    void rebuildCategories();
    void applyFilters();

private:
    QVector<AppInfo> m_allApps;
    QVector<AppInfo> m_apps;

    QNetworkAccessManager m_network;

    // A new channel pointer is remembered only after its catalog loaded; until then the
    // previous snapshot's catalog stays the fallback.
    QByteArray m_pendingPointer;
    QString m_pendingPointerPath;
    QUrl m_previousCatalogUrl;

    bool m_loading = false;
    QString m_error;

    QString m_searchText;
    QString m_categoryFilter = "Tümü";
    QStringList m_categories = { "Tümü" };
};
