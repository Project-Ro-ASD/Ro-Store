#include "CatalogModel.h"
#include <QHash>
#include <QSet>
#include "CatalogText.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QNetworkReply>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QSysInfo>
#include <algorithm>

namespace {

constexpr qint64 kMaxPointerBytes = 4096;

QString rpmArchitecture()
{
    const QString cpu = QSysInfo::currentCpuArchitecture();
    if (cpu == QStringLiteral("x86_64"))
        return cpu;
    if (cpu == QStringLiteral("arm64"))
        return QStringLiteral("aarch64");
    return {};
}

// QSysInfo::productVersion() is VERSION_ID from os-release on Linux.
QString installedFedoraRelease()
{
    const QString version = QSysInfo::productVersion();
    return CatalogModel::isFedoraRelease(version) ? version : QString();
}

} // namespace

CatalogModel::CatalogModel(QObject *parent)
    : QAbstractListModel(parent)
{
}

int CatalogModel::rowCount(const QModelIndex &parent) const
{
    if (parent.isValid()) {
        return 0;
    }

    return m_apps.size();
}

QVariant CatalogModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= m_apps.size()) {
        return {};
    }

    const AppInfo &app = m_apps.at(index.row());

    switch (role) {
    case IdRole:
        return app.id;
    case PackageNameRole:
        return app.packageName;
    case AppNameRole:
        return app.appName;
    case SummaryRole:
        return app.summary;
    case DescriptionRole:
        return app.description;
    case CategoryRole:
        return app.category;
    case DeveloperRole:
        return app.developer;
    case SourceRole:
        return app.source;
    case LatestVersionRole:
        return app.latestVersion;
    case InstallPackageRole:
        return app.installPackage;
    case IconRole:
        return app.icon;
    case IconUrlRole:
        return app.iconUrl;
    case FeaturedRole:
        return app.featured;
    case PriorityRole:
        return app.priority;
    default:
        return {};
    }
}

QHash<int, QByteArray> CatalogModel::roleNames() const
{
    return {
        { IdRole, "appId" },
        { PackageNameRole, "packageName" },
        { AppNameRole, "appName" },
        { SummaryRole, "summary" },
        { DescriptionRole, "description" },
        { CategoryRole, "category" },
        { DeveloperRole, "developer" },
        { SourceRole, "source" },
        { LatestVersionRole, "latestVersion" },
        { InstallPackageRole, "installPackage" },
        { IconRole, "icon" },
        { IconUrlRole, "iconUrl" },
        { FeaturedRole, "featured" },
        { PriorityRole, "priority" }
    };
}

bool CatalogModel::loading() const
{
    return m_loading;
}

QString CatalogModel::error() const
{
    return m_error;
}

QString CatalogModel::searchText() const
{
    return m_searchText;
}

void CatalogModel::setSearchText(const QString &text)
{
    if (m_searchText == text) {
        return;
    }

    m_searchText = text;
    emit searchTextChanged();

    applyFilters();
}

QString CatalogModel::categoryFilter() const
{
    return m_categoryFilter;
}

void CatalogModel::setCategoryFilter(const QString &category)
{
    if (m_categoryFilter == category) {
        return;
    }

    m_categoryFilter = category;
    emit categoryFilterChanged();

    applyFilters();
}

QStringList CatalogModel::categories() const
{
    return m_categories;
}

QVariantList CatalogModel::searchSnapshot(const QString &query) const
{
    QVariantList result;
    const QString needle = query.trimmed();
    if (needle.size() < 2) return result;
    for (const AppInfo &app : m_allApps) {
        if (!app.appName.contains(needle, Qt::CaseInsensitive)
            && !app.packageName.contains(needle, Qt::CaseInsensitive)
            && !app.summary.contains(needle, Qt::CaseInsensitive))
            continue;
        result.append(QVariantMap{
            {QStringLiteral("id"), app.id},
            {QStringLiteral("packageName"), app.packageName},
            {QStringLiteral("name"), app.appName},
            {QStringLiteral("summary"), app.summary},
            {QStringLiteral("description"), app.description},
            {QStringLiteral("category"), app.category},
            {QStringLiteral("version"), app.latestVersion},
            {QStringLiteral("source"), app.source},
            {QStringLiteral("iconUrl"), app.iconUrl}
        });
        if (result.size() >= 80) break;
    }
    return result;
}

QVariantList CatalogModel::allEntries() const
{
    QVariantList result;
    result.reserve(m_allApps.size());
    for (const AppInfo &app : m_allApps) {
        result.append(QVariantMap{
            {QStringLiteral("id"), app.id},
            {QStringLiteral("packageName"), app.packageName},
            {QStringLiteral("name"), app.appName},
            {QStringLiteral("summary"), app.summary},
            {QStringLiteral("description"), app.description},
            {QStringLiteral("category"), app.category},
            {QStringLiteral("developer"), app.developer},
            {QStringLiteral("version"), app.latestVersion},
            {QStringLiteral("iconUrl"), app.iconUrl},
            {QStringLiteral("featured"), app.featured},
            {QStringLiteral("priority"), app.priority}
        });
    }
    return result;
}

void CatalogModel::load(const QUrl &url)
{
    if (m_loading)
        return;
    if (!url.isValid() || url.scheme() != QStringLiteral("https")
        || url.host().isEmpty() || !url.userInfo().isEmpty()) {
        setError(QStringLiteral("Katalog adresi geçersiz veya güvenli değil."));
        return;
    }
    constexpr qint64 maxBytes = 2 * 1024 * 1024;
    const QString cacheDirectory = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
    const QString cachePath = cacheDirectory + QStringLiteral("/catalog-")
        + QString::fromLatin1(QCryptographicHash::hash(url.toString(QUrl::FullyEncoded).toUtf8(),
                                                      QCryptographicHash::Sha256).toHex())
        + QStringLiteral(".json");
    bool cached = false;
    const QFileInfo cacheInfo(cachePath);
    const qint64 cacheAge = cacheInfo.lastModified().secsTo(QDateTime::currentDateTime());
    if (cacheInfo.isFile() && cacheInfo.size() > 0 && cacheInfo.size() <= maxBytes
        && cacheAge >= 0 && cacheAge < 7 * 24 * 60 * 60) {
        QFile file(cachePath);
        if (file.open(QIODevice::ReadOnly))
            cached = parseCatalog(file.readAll(), url);
    }
    setLoading(true);
    setError("");

    QNetworkRequest request(url);
    request.setTransferTimeout(15000);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::ManualRedirectPolicy);
    QNetworkReply *reply = m_network.get(request);
    reply->setReadBufferSize(maxBytes + 1);
    connect(reply, &QIODevice::readyRead, this, [reply, maxBytes]() {
        if (reply->bytesAvailable() > maxBytes) {
            reply->setProperty("catalogTooLarge", true);
            reply->abort();
        }
    });

    connect(reply, &QNetworkReply::finished, this, [this, reply, url, cachePath, cacheDirectory, cached]() {
        reply->deleteLater();

        if (reply->error() != QNetworkReply::NoError) {
            setLoading(false);
            setError(reply->property("catalogTooLarge").toBool()
                ? QStringLiteral("Katalog boyutu güvenlik sınırını aştı.")
                : (cached ? QStringLiteral("Katalog yenilenemedi; son kayıtlı liste gösteriliyor.")
                          : QStringLiteral("Katalog indirilemedi: ") + reply->errorString()));
            retryPreviousSnapshot();
            return;
        }

        const QByteArray data = reply->readAll();
        const bool validResponse = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() == 200
            && reply->url() == url && reply->url().scheme() == QStringLiteral("https");
        if (!validResponse || data.isEmpty() || data.size() > maxBytes
            || !parseCatalog(data, reply->url())) {
            if (!validResponse || data.isEmpty())
                setError(cached ? QStringLiteral("Katalog yenilenemedi; son kayıtlı liste gösteriliyor.")
                                : QStringLiteral("Katalog yanıtı geçersiz."));
            else if (data.size() > maxBytes)
                setError(QStringLiteral("Katalog boyutu güvenlik sınırını aştı."));
            setLoading(false);
            retryPreviousSnapshot();
            return;
        }
        if (QDir().mkpath(cacheDirectory)) {
            QSaveFile file(cachePath);
            if (file.open(QIODevice::WriteOnly) && file.write(data) == data.size()
                && file.commit())
                removeStaleCaches(cacheDirectory, cachePath);
        }
        commitPendingPointer();

        setLoading(false);
    });
}

bool CatalogModel::isFedoraRelease(const QString &value)
{
    static const QRegularExpression release(QStringLiteral("^[1-9][0-9]{1,2}$"));
    return release.match(value).hasMatch();
}

QUrl CatalogModel::channelPointerUrl(const QString &channel, const QString &architecture,
                                     const QString &fedoraRelease)
{
    static const QStringList channels = {
        QStringLiteral("dev"), QStringLiteral("beta"), QStringLiteral("stable")
    };
    if (!channels.contains(channel)
        || (architecture != QStringLiteral("x86_64") && architecture != QStringLiteral("aarch64"))
        || !isFedoraRelease(fedoraRelease))
        return {};
    return QUrl(QStringLiteral("https://packages.ro-asd.org/channels/fedora/") + fedoraRelease
                + QLatin1Char('/') + channel + QLatin1Char('/') + architecture + QStringLiteral(".txt"));
}

QUrl CatalogModel::catalogUrlFromPointer(const QByteArray &pointer, const QString &fedoraRelease)
{
    // A channel pointer names exactly one immutable snapshot of this Fedora release
    // on the official origin.
    if (pointer.size() > kMaxPointerBytes || !isFedoraRelease(fedoraRelease))
        return {};
    const QRegularExpression snapshot(QStringLiteral(
        "^https://packages\\.ro-asd\\.org/snapshots/fedora/") + fedoraRelease
        + QStringLiteral("/[0-9a-f]{64}/$"));
    for (const QByteArray &raw : pointer.split('\n')) {
        const QString line = QString::fromUtf8(raw).trimmed();
        if (line.isEmpty() || line.startsWith(QLatin1Char('#')))
            continue;
        if (!snapshot.match(line).hasMatch())
            return {};
        return QUrl(line + QStringLiteral("store/catalog.json"));
    }
    return {};
}

QString CatalogModel::preferredChannelFromRepos(const QStringList &repoFileContents,
                                                const QStringList &overrideFileContents)
{
    QHash<QString, bool> enabled;
    // isOverride=false: "enabled" yazmayan bölüm dnf için açıktır.
    // isOverride=true: yalnız yazılan "enabled" değeri uygulanır.
    const auto apply = [&enabled](const QString &content, bool isOverride) {
        QString section;
        for (const QString &raw : content.split(QLatin1Char('\n'))) {
            const QString line = raw.trimmed();
            if (line.startsWith(QLatin1Char('[')) && line.endsWith(QLatin1Char(']'))) {
                section = line.mid(1, line.size() - 2).trimmed();
                if (!isOverride && !section.isEmpty())
                    enabled.insert(section, true);
            } else if (!section.isEmpty() && line.startsWith(QStringLiteral("enabled"))
                       && line.section(QLatin1Char('='), 0, 0).trimmed() == QStringLiteral("enabled")) {
                const QString value = line.section(QLatin1Char('='), 1).trimmed().toLower();
                enabled.insert(section, value == QStringLiteral("1") || value == QStringLiteral("true")
                                            || value == QStringLiteral("yes"));
            }
        }
    };
    for (const QString &content : repoFileContents)
        apply(content, false);
    for (const QString &content : overrideFileContents)
        apply(content, true);
    for (const QString &channel : {QStringLiteral("dev"), QStringLiteral("beta"), QStringLiteral("stable")})
        if (enabled.value(QStringLiteral("ro-asd-") + channel, false))
            return channel;
    return QStringLiteral("beta");
}

QString CatalogModel::preferredChannel() const
{
    const auto read = [](const QString &path) {
        QStringList contents;
        const QDir dir(path);
        // Ada göre sıralı: dnf5 geçersiz kılma dosyalarını da bu sırayla uygular.
        const QStringList files = dir.entryList({QStringLiteral("*.repo")},
                                                QDir::Files | QDir::Readable, QDir::Name);
        for (const QString &file : files) {
            QFile repo(dir.filePath(file));
            if (repo.size() <= 256 * 1024 && repo.open(QIODevice::ReadOnly))
                contents << QString::fromUtf8(repo.readAll());
        }
        return contents;
    };
    return preferredChannelFromRepos(read(QStringLiteral("/etc/yum.repos.d")),
                                     read(QStringLiteral("/etc/dnf/repos.override.d")));
}

void CatalogModel::loadChannel(const QString &channel)
{
    if (m_loading)
        return;
    const QString fedoraRelease = installedFedoraRelease();
    const QUrl pointerUrl = channelPointerUrl(channel, rpmArchitecture(), fedoraRelease);
    if (!pointerUrl.isValid()) {
        setError(QStringLiteral("Bu sistem için Ro-ASD kataloğu bulunmuyor."));
        return;
    }
    setLoading(true);
    setError("");

    QNetworkRequest request(pointerUrl);
    request.setTransferTimeout(15000);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::ManualRedirectPolicy);
    request.setAttribute(QNetworkRequest::CacheLoadControlAttribute,
                         QNetworkRequest::AlwaysNetwork);
    QNetworkReply *reply = m_network.get(request);
    reply->setReadBufferSize(kMaxPointerBytes + 1);
    connect(reply, &QIODevice::readyRead, this, [reply]() {
        if (reply->bytesAvailable() > kMaxPointerBytes)
            reply->abort();
    });

    connect(reply, &QNetworkReply::finished, this, [this, reply, pointerUrl, channel, fedoraRelease]() {
        reply->deleteLater();
        // The last pointer this channel served, kept next to the catalog cache.
        const QString cacheDirectory = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
        const QString pointerPath = cacheDirectory + QStringLiteral("/channel-") + channel
            + QStringLiteral(".txt");
        QByteArray pointer;
        if (reply->error() == QNetworkReply::NoError
            && reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() == 200
            && reply->url() == pointerUrl)
            pointer = reply->readAll();

        QUrl previousUrl;
        {
            QFile file(pointerPath);
            if (file.open(QIODevice::ReadOnly))
                previousUrl = catalogUrlFromPointer(file.read(kMaxPointerBytes + 1), fedoraRelease);
        }
        m_pendingPointer.clear();
        m_pendingPointerPath.clear();
        m_previousCatalogUrl = QUrl();

        QUrl catalogUrl = catalogUrlFromPointer(pointer, fedoraRelease);
        if (catalogUrl.isValid() && catalogUrl != previousUrl) {
            // Saved by commitPendingPointer() once this snapshot's catalog has loaded.
            m_pendingPointer = pointer;
            m_pendingPointerPath = pointerPath;
            m_previousCatalogUrl = previousUrl;
        } else if (!catalogUrl.isValid()) {
            // Offline or a bad pointer: use the last snapshot whose catalog loaded;
            // load() then shows its cached catalog if the network is still down.
            catalogUrl = previousUrl;
        }
        setLoading(false);
        if (!catalogUrl.isValid()) {
            setError(QStringLiteral("Ro-ASD kanal bilgisi okunamadı."));
            return;
        }
        load(catalogUrl);
    });
}

void CatalogModel::removeStaleCaches(const QString &directory, const QString &keep) const
{
    // Each snapshot has its own catalog URL; keep only the catalog in use.
    const QFileInfoList caches = QDir(directory).entryInfoList(
        { QStringLiteral("catalog-*.json") }, QDir::Files | QDir::NoSymLinks);
    for (const QFileInfo &cache : caches) {
        if (cache.absoluteFilePath() != QFileInfo(keep).absoluteFilePath())
            QFile::remove(cache.absoluteFilePath());
    }
}

void CatalogModel::commitPendingPointer()
{
    if (!m_pendingPointerPath.isEmpty() && QDir().mkpath(QFileInfo(m_pendingPointerPath).absolutePath())) {
        QSaveFile file(m_pendingPointerPath);
        if (file.open(QIODevice::WriteOnly) && file.write(m_pendingPointer) == m_pendingPointer.size())
            file.commit();
    }
    m_pendingPointer.clear();
    m_pendingPointerPath.clear();
    m_previousCatalogUrl = QUrl();
}

bool CatalogModel::retryPreviousSnapshot()
{
    // The channel moved to a snapshot whose catalog could not be loaded (for example a
    // snapshot published before catalogs existed): keep showing the previous snapshot.
    const QUrl previous = m_previousCatalogUrl;
    m_pendingPointer.clear();
    m_pendingPointerPath.clear();
    m_previousCatalogUrl = QUrl();
    if (!previous.isValid())
        return false;
    load(previous);
    return true;
}

void CatalogModel::setLoading(bool value)
{
    if (m_loading == value) {
        return;
    }

    m_loading = value;
    emit loadingChanged();
}

void CatalogModel::setError(const QString &message)
{
    if (m_error == message) {
        return;
    }

    m_error = message;
    emit errorChanged();
}

bool CatalogModel::parseCatalog(const QByteArray &jsonData, const QUrl &catalogUrl)
{
    QJsonParseError parseError;
    QJsonDocument document = QJsonDocument::fromJson(jsonData, &parseError);

    if (parseError.error != QJsonParseError::NoError) {
        setError("Katalog JSON hatası: " + parseError.errorString());
        return false;
    }

    if (!document.isObject()) {
        setError("Katalog formatı geçersiz.");
        return false;
    }

    const QJsonObject root = document.object();

    if (root.value("schemaVersion").toInt(-1) != 2) {
        setError("Desteklenmeyen katalog sürümü.");
        return false;
    }

    if (!root.value("apps").isArray()) {
        setError("Katalog uygulama listesi geçersiz.");
        return false;
    }

    const QJsonArray appsArray = root.value("apps").toArray();

    QVector<AppInfo> loadedApps;

    for (const QJsonValue &value : appsArray) {
        if (!value.isObject()) {
            continue;
        }

        // Ad ve metinler kullanıcının diline göre; çevirisi olmayan dilde İngilizce.
        const QJsonObject obj = CatalogText::localized(value.toObject(), QLocale().uiLanguages());

        AppInfo app;
        app.id = obj.value("id").toString();
        app.packageName = obj.value("packageName").toString();
        app.appName = obj.value("name").toString();
        app.summary = obj.value("summary").toString();
        app.description = obj.value("description").toString();
        app.category = obj.value("category").toString();
        app.developer = obj.value("developer").toString();
        app.source = obj.value("source").toString();
        app.latestVersion = obj.value("latestVersion").toString();
        app.installPackage = obj.value("installPackage").toString();
        app.icon = obj.value("icon").toString();

        if (!app.icon.isEmpty()) {
            app.iconUrl = catalogUrl.resolved(QUrl(app.icon)).toString();
        }
        app.featured = obj.value("featured").toBool(false);
        app.priority = obj.value("priority").toInt(999);

        if (!app.id.isEmpty() && !app.packageName.isEmpty() && !app.appName.isEmpty()) {
            loadedApps.append(app);
        }
    }

    std::sort(loadedApps.begin(), loadedApps.end(), [](const AppInfo &a, const AppInfo &b) {
        return a.priority < b.priority;
    });

    if (loadedApps.isEmpty()) {
        setError("Katalog okundu ama gösterilecek uygulama bulunamadı.");
        return false;
    }

    m_allApps = loadedApps;

    rebuildCategories();
    applyFilters();
    emit catalogLoaded();

    return true;
}

void CatalogModel::rebuildCategories()
{
    QStringList newCategories;
    newCategories << "Tümü";

    for (const AppInfo &app : m_allApps) {
        if (!app.category.isEmpty() && !newCategories.contains(app.category)) {
            newCategories << app.category;
        }
    }

    std::sort(newCategories.begin() + 1, newCategories.end());

    if (m_categories == newCategories) {
        return;
    }

    m_categories = newCategories;
    emit categoriesChanged();
}

void CatalogModel::applyFilters()
{
    QVector<AppInfo> filteredApps;

    const QString search = m_searchText.trimmed();

    for (const AppInfo &app : m_allApps) {
        const bool categoryMatches =
            m_categoryFilter.isEmpty()
            || m_categoryFilter == "Tümü"
            || app.category == m_categoryFilter;

        const bool searchMatches =
            search.isEmpty()
            || app.appName.contains(search, Qt::CaseInsensitive)
            || app.summary.contains(search, Qt::CaseInsensitive)
            || app.description.contains(search, Qt::CaseInsensitive)
            || app.packageName.contains(search, Qt::CaseInsensitive)
            || app.category.contains(search, Qt::CaseInsensitive);

        if (categoryMatches && searchMatches) {
            filteredApps.append(app);
        }
    }

    beginResetModel();
    m_apps = filteredApps;
    endResetModel();
}
