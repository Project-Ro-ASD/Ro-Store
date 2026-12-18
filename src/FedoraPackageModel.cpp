#include "FedoraPackageModel.h"
#include "AppStreamHelpers.h"

#include <QProcess>
#include <QRegularExpression>
#include <QSysInfo>
#include <QTimer>
#include <QSet>
#include <QFileInfo>
#include <QTextDocument>
#include <QUrl>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QStandardPaths>
#include <algorithm>
QString FedoraPackageModel::metadataCachePath() const
{
    return QStandardPaths::writableLocation(QStandardPaths::CacheLocation)
        + QStringLiteral("/fedora-appstream-v2.json");
}

void FedoraPackageModel::applyMetadata(QHash<QString, AppMetadata> next, bool refreshQuery)
{
    m_metadataByPackage = std::move(next);
    QStringList categories = {QStringLiteral("Tümü")};
    for (auto it = m_metadataByPackage.cbegin(); it != m_metadataByPackage.cend(); ++it) {
        if (!it.value().category.isEmpty() && !categories.contains(it.value().category))
            categories.append(it.value().category);
    }
    std::sort(categories.begin() + 1, categories.end(),
              [](const QString &a, const QString &b) {
        return QString::compare(a, b, Qt::CaseInsensitive) < 0;
    });
    if (m_categories != categories) {
        m_categories = categories;
        emit categoriesChanged();
    }
    if (!m_categories.contains(m_categoryFilter)) {
        m_categoryFilter = QStringLiteral("Tümü");
        emit categoryFilterChanged();
    }
    notifyMetadataUpdated();
    emit metadataChanged();
    if (refreshQuery && !m_metadataByPackage.isEmpty())
        runQuery(m_query);
}

bool FedoraPackageModel::loadMetadataCache()
{
    const QFileInfo info(metadataCachePath());
    const qint64 age = info.lastModified().secsTo(QDateTime::currentDateTime());
    if (!info.isFile() || info.size() <= 0 || info.size() > 12 * 1024 * 1024
        || age < 0 || age > 7 * 24 * 60 * 60)
        return false;
    QFile file(info.filePath());
    if (!file.open(QIODevice::ReadOnly)) return false;
    const QJsonObject root = QJsonDocument::fromJson(file.readAll()).object();
    if (root.value(QStringLiteral("schema")).toInt() != 2
        || root.value(QStringLiteral("system")).toString()
           != QSysInfo::productType() + QLatin1Char(':') + QSysInfo::productVersion())
        return false;
    const QJsonObject rows = root.value(QStringLiteral("packages")).toObject();
    if (rows.isEmpty() || rows.size() > 10000) return false;
    QHash<QString, AppMetadata> next;
    for (auto it = rows.begin(); it != rows.end(); ++it) {
        if (it.key().size() > 128 || !it.value().isObject()) continue;
        const QJsonObject value = it.value().toObject();
        AppMetadata meta;
        meta.title = value.value(QStringLiteral("title")).toString().left(200);
        meta.summary = value.value(QStringLiteral("summary")).toString().left(500);
        meta.category = value.value(QStringLiteral("category")).toString().left(100);
        meta.iconUrl = value.value(QStringLiteral("icon")).toString().left(1024);
        meta.description = value.value(QStringLiteral("description")).toString().left(4000);
        meta.appId = value.value(QStringLiteral("appId")).toString().left(256);
        meta.date = value.value(QStringLiteral("date")).toString().left(10);
        meta.license = value.value(QStringLiteral("license")).toString().left(120);
        for (const QJsonValue &cat : value.value(QStringLiteral("categories")).toArray()) {
            if (meta.categories.size() >= 16) break;
            if (cat.isString()) meta.categories.append(cat.toString().left(48));
        }
        // Eski önbellekte yalnız ilk kategori vardı.
        if (meta.categories.isEmpty() && !meta.category.isEmpty())
            meta.categories.append(meta.category);
        for (const QJsonValue &image : value.value(QStringLiteral("screenshots")).toArray()) {
            if (meta.screenshotUrls.size() >= 4) break;
            if (image.isString()) meta.screenshotUrls.append(image.toString().left(1024));
        }
        if (!meta.title.isEmpty()) next.insert(it.key(), meta);
    }
    if (next.isEmpty()) return false;
    applyMetadata(std::move(next), false);
    qInfo() << "APPSTREAM RPM CACHE LOADED:" << m_metadataByPackage.size();
    return true;
}

void FedoraPackageModel::saveMetadataCache() const
{
    QJsonObject rows;
    for (auto it = m_metadataByPackage.cbegin(); it != m_metadataByPackage.cend(); ++it) {
        const AppMetadata &meta = it.value();
        rows.insert(it.key(), QJsonObject{
            {QStringLiteral("title"), meta.title},
            {QStringLiteral("summary"), meta.summary},
            {QStringLiteral("category"), meta.category},
            {QStringLiteral("icon"), meta.iconUrl},
            {QStringLiteral("description"), meta.description},
            {QStringLiteral("appId"), meta.appId},
            {QStringLiteral("date"), meta.date},
            {QStringLiteral("license"), meta.license},
            {QStringLiteral("categories"), QJsonArray::fromStringList(meta.categories)},
            {QStringLiteral("screenshots"), QJsonArray::fromStringList(meta.screenshotUrls)}
        });
    }
    const QByteArray data = QJsonDocument(QJsonObject{
        {QStringLiteral("schema"), 2},
        {QStringLiteral("system"), QSysInfo::productType() + QLatin1Char(':') + QSysInfo::productVersion()},
        {QStringLiteral("packages"), rows}
    }).toJson(QJsonDocument::Compact);
    if (data.size() > 12 * 1024 * 1024) return;
    const QString path = metadataCachePath();
    if (!QDir().mkpath(QFileInfo(path).absolutePath())) return;
    QSaveFile file(path);
    if (file.open(QIODevice::WriteOnly) && file.write(data) == data.size())
        file.commit();
}

#ifdef RO_STORE_HAS_APPSTREAM
#include <AppStreamQt/pool.h>
#include <AppStreamQt/component.h>
#include <AppStreamQt/icon.h>
#include <AppStreamQt/screenshot.h>
#include <AppStreamQt/image.h>
#include <AppStreamQt/release.h>
#include <AppStreamQt/release-list.h>
#include "AppStreamPoolGuard.h"
#endif

namespace {
// Keep a cancelled repoquery alive until the operating system reports exit.
// kill() is asynchronous; deleting a still-running QProcess triggers a Qt warning.
void retireQuery(QProcess *process)
{
    if (!process)
        return;
    if (process->state() == QProcess::NotRunning) {
        process->deleteLater();
        return;
    }
    QObject::connect(process, &QProcess::finished,
                     process, &QObject::deleteLater);
    process->kill();
}
}

FedoraPackageModel::FedoraPackageModel(QObject *parent)
    : QAbstractListModel(parent)
{
    startMetadataLoad();
}

FedoraPackageModel::~FedoraPackageModel()
{
#ifdef RO_STORE_HAS_APPSTREAM
    // Eşzamansız AppStream yüklemesi sürerken yok edilirse çökmesin.
    AppStreamPoolGuard::releasePoolsSafely(this);
#endif
    // The owner may be destroyed while queries are still pending, for example
    // when Ro-Store is closed just after opening the Fedora catalog.
    for (QProcess *process : findChildren<QProcess *>(QString(), Qt::FindDirectChildrenOnly)) {
        QObject::disconnect(process, nullptr, this, nullptr);
        if (process->state() != QProcess::NotRunning) {
            process->kill();
            process->waitForFinished(2000);
        }
    }
}

int FedoraPackageModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : m_visibleCount;
}

QVariant FedoraPackageModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= m_visibleCount)
        return {};

    const FedoraPackage &pkg = m_packages.at(m_matching.at(index.row()));
    switch (role) {
    case NameRole: return pkg.name;
    case VersionRole: return pkg.version;
    case ArchitectureRole: return pkg.architecture;
    case RepositoryRole: return pkg.repository;
    case SummaryRole: return pkg.summary;
    case DisplayNameRole: return m_metadataByPackage.contains(pkg.name)
        ? m_metadataByPackage.value(pkg.name).title : pkg.name;
    case DisplaySummaryRole: {
        const auto metadata = m_metadataByPackage.value(pkg.name);
        return metadata.summary.isEmpty() ? pkg.summary : metadata.summary;
    }
    case AppCategoryRole: return m_metadataByPackage.value(pkg.name).category;
    case HasAppStreamRole: return m_metadataByPackage.contains(pkg.name);
    case AppIconUrlRole: return m_metadataByPackage.value(pkg.name).iconUrl;
    case AppDescriptionRole: return m_metadataByPackage.value(pkg.name).description;
    case AppScreenshotUrlsRole: return m_metadataByPackage.value(pkg.name).screenshotUrls;
    case AppIdRole: return m_metadataByPackage.value(pkg.name).appId;
    default: return {};
    }
}

QHash<int, QByteArray> FedoraPackageModel::roleNames() const
{
    return {
        { NameRole, "packageName" },
        { VersionRole, "version" },
        { ArchitectureRole, "architecture" },
        { RepositoryRole, "repository" },
        { SummaryRole, "summary" },
        { DisplayNameRole, "displayName" },
        { DisplaySummaryRole, "displaySummary" },
        { AppCategoryRole, "appCategory" },
        { HasAppStreamRole, "hasAppStream" },
        { AppIconUrlRole, "appIconUrl" },
        { AppDescriptionRole, "appDescription" },
        { AppScreenshotUrlsRole, "appScreenshotUrls" },
        { AppIdRole, "appId" }
    };
}

QVariantMap FedoraPackageModel::at(int row) const
{
    if (row < 0 || row >= m_visibleCount) return {};
    const QModelIndex item = index(row, 0);
    const auto roles = roleNames();
    QVariantMap result;
    for (auto it = roles.cbegin(); it != roles.cend(); ++it)
        result.insert(QString::fromLatin1(it.value()), data(item, it.key()));
    return result;
}

QVariantMap FedoraPackageModel::availableForAppId(const QString &appId) const
{
    if (appId.isEmpty()) return {};
    for (const FedoraPackage &pkg : m_packages) {
        const auto metadata = m_metadataByPackage.constFind(pkg.name);
        if (metadata != m_metadataByPackage.cend() && metadata->appId == appId) {
            return {{QStringLiteral("packageName"), pkg.name},
                    {QStringLiteral("displayName"), metadata->title},
                    {QStringLiteral("version"), pkg.version},
                    {QStringLiteral("repository"), pkg.repository},
                    {QStringLiteral("summary"), pkg.summary},
                    {QStringLiteral("appId"), appId}};
        }
    }
    return {};
}

QVariantMap FedoraPackageModel::appStreamDetails(const QString &packageName) const
{
    const auto it = m_metadataByPackage.constFind(packageName);
    if (it == m_metadataByPackage.cend())
        return {};
    return {{QStringLiteral("appId"), it->appId},
            {QStringLiteral("screenshots"), it->screenshotUrls},
            {QStringLiteral("license"), it->license},
            {QStringLiteral("date"), it->date},
            {QStringLiteral("categories"), it->categories}};
}

QVariantList FedoraPackageModel::appStreamEntries() const
{
    QVariantList rows;
    rows.reserve(m_metadataByPackage.size());
    for (auto it = m_metadataByPackage.cbegin(); it != m_metadataByPackage.cend(); ++it) {
        const AppMetadata &meta = it.value();
        rows.append(QVariantMap{
            {QStringLiteral("packageName"), it.key()},
            {QStringLiteral("appId"), meta.appId},
            {QStringLiteral("name"), meta.title},
            {QStringLiteral("summary"), meta.summary},
            {QStringLiteral("description"), meta.description},
            {QStringLiteral("categories"), meta.categories},
            {QStringLiteral("iconUrl"), meta.iconUrl},
            {QStringLiteral("screenshotCount"), static_cast<int>(meta.screenshotUrls.size())},
            {QStringLiteral("date"), meta.date},
            {QStringLiteral("license"), meta.license}
        });
    }
    return rows;
}

void FedoraPackageModel::setLoading(bool value)
{
    if (m_loading == value)
        return;
    m_loading = value;
    emit loadingChanged();
}

void FedoraPackageModel::setError(const QString &text)
{
    if (m_error == text)
        return;
    m_error = text;
    emit errorChanged();
}

void FedoraPackageModel::search(const QString &name)
{
    const QString query = name.trimmed();
    // QProcess invokes DNF5 directly (no shell). Accept display names with
    // spaces and Unicode letters, but reject DNF glob and option syntax.
    static const QRegularExpression allowed(
        QStringLiteral("^[\\p{L}\\p{N}_.+\\- ]{2,64}$"),
        QRegularExpression::UseUnicodePropertiesOption);
    if (!query.isEmpty() && !allowed.match(query).hasMatch()) {
        setError(QStringLiteral("En az 2 karakter içeren bir paket veya uygulama adı girin."));
        return;
    }
    runQuery(query);
}

void FedoraPackageModel::refresh()
{
    runQuery(m_query);
}

void FedoraPackageModel::runQuery(const QString &name)
{
    if (m_process) {
        QProcess *old = m_process;
        m_process = nullptr;
        retireQuery(old);
    }

    if (m_query != name) {
        m_query = name;
        emit activeQueryChanged();
    }

    setError({});
    setLoading(true);

    auto *process = new QProcess(this);
    m_process = process;
    process->setProgram(QStringLiteral("dnf5"));

    QString arch = QSysInfo::currentCpuArchitecture();
    if (arch == QStringLiteral("arm64"))
        arch = QStringLiteral("aarch64");
    if (arch == QStringLiteral("amd64"))
        arch = QStringLiteral("x86_64");

    // The queryformat uses actual tab separators and DNF5's escaped newline.
    QStringList arguments = {
        QStringLiteral("repoquery"),
        QStringLiteral("--available"),
        QStringLiteral("--latest-limit=1"),
        QStringLiteral("--arch=") + arch + QStringLiteral(",noarch"),
        QStringLiteral("--queryformat=%{name}\t%{version}\t%{arch}\t%{repoid}\t%{summary}\\n")
    };

#ifdef RO_STORE_HAS_APPSTREAM
    // Metadata can include Flatpak-only/virtual identifiers. Never pass
    // arbitrary metadata strings as command-line package specifications.
    static const QRegularExpression safePackage(
        QStringLiteral("^[A-Za-z0-9][A-Za-z0-9_.+\\-]{0,127}$"));
#endif

    if (name.isEmpty()) {
#ifdef RO_STORE_HAS_APPSTREAM
        // Browse desktop applications from AppStream, but resolve their RPM
        // identities and enabled repositories exclusively through DNF5.
        // Sorting also makes argument order deterministic across launches.
        QStringList applicationNames;
        applicationNames.reserve(m_metadataByPackage.size());
        for (auto it = m_metadataByPackage.cbegin();
             it != m_metadataByPackage.cend(); ++it) {
            if (safePackage.match(it.key()).hasMatch())
                applicationNames.append(it.key());
        }
        applicationNames.sort(Qt::CaseInsensitive);
        if (!applicationNames.isEmpty()) {
            arguments.append(applicationNames);
            qInfo() << "APPSTREAM DISCOVERY QUERY:" << applicationNames.size()
                    << "RPM package names";
        }
#endif
        // Keep v0.4's small starter list if AppStream is missing, failed or
        // has no usable RPM package names.
        if (arguments.size() == 5) {
            arguments.append({
                QStringLiteral("firefox"), QStringLiteral("thunderbird"),
                QStringLiteral("libreoffice-writer"), QStringLiteral("gimp"),
                QStringLiteral("inkscape"), QStringLiteral("krita"),
                QStringLiteral("blender"), QStringLiteral("kdenlive"),
                QStringLiteral("audacity"), QStringLiteral("filezilla"),
                QStringLiteral("htop"), QStringLiteral("kate"),
                QStringLiteral("okular"), QStringLiteral("konsole"),
                QStringLiteral("virt-manager"), QStringLiteral("keepassxc"),
                QStringLiteral("obs-studio")
            });
        }
    } else {
        // Keep the existing RPM-name search and also resolve display titles
        // and summaries back to real package names when AppStream is loaded.
        arguments.append(QStringLiteral("*") + name + QStringLiteral("*"));
#ifdef RO_STORE_HAS_APPSTREAM
        for (auto it = m_metadataByPackage.cbegin();
             it != m_metadataByPackage.cend(); ++it) {
            const AppMetadata &metadata = it.value();
            if ((metadata.title.contains(name, Qt::CaseInsensitive)
                 || metadata.summary.contains(name, Qt::CaseInsensitive))
                && safePackage.match(it.key()).hasMatch()) {
                arguments.append(it.key());
            }
        }
#endif
    }

    process->setArguments(arguments);
    process->setProcessChannelMode(QProcess::SeparateChannels);
    // dnf5 asks on stdin (e.g. key import); a background query must get EOF, not wait holding the lock.
    process->setStandardInputFile(QProcess::nullDevice());

    connect(process, &QProcess::errorOccurred, this,
            [this, process](QProcess::ProcessError error) {
        if (m_process != process || error != QProcess::FailedToStart)
            return;
        m_process = nullptr;
        setLoading(false);
        setError(QStringLiteral("DNF5 başlatılamadı. Sistemde dnf5 kurulu olmalı."));
        process->deleteLater();
    });

    connect(process, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
            this, [this, process](int code, QProcess::ExitStatus status) {
        if (m_process != process)
            return;
        m_process = nullptr;
        const QByteArray output = process->readAllStandardOutput();
        const QString stderrText = QString::fromLocal8Bit(process->readAllStandardError()).trimmed();
        process->deleteLater();
        setLoading(false);
        if (status != QProcess::NormalExit || code != 0) {
            setError(stderrText.isEmpty()
                     ? QStringLiteral("DNF5 paket sorgusu başarısız oldu.")
                     : QStringLiteral("DNF5: ") + stderrText.left(350));
            return;
        }
        if (output.size() > 16 * 1024 * 1024) {
            setError(QStringLiteral("Sonuç çok büyük. Daha özel bir paket adıyla arayın."));
            return;
        }
        parseOutput(output);
    });

    QTimer::singleShot(90000, process, [this, process]() {
        if (m_process == process && process->state() != QProcess::NotRunning) {
            m_process = nullptr;
            retireQuery(process);
            setLoading(false);
            setError(QStringLiteral("DNF5 sorgusu zaman aşımına uğradı. Depo bağlantısını kontrol edip tekrar deneyin."));
        }
    });

    process->start();
}

void FedoraPackageModel::parseOutput(const QByteArray &data)
{
    QVector<FedoraPackage> parsed;
    parsed.reserve(1000);
    QSet<QString> seen;
    bool truncated = false;

    const QList<QByteArray> lines = data.split('\n');
    for (const QByteArray &line : lines) {
        const QList<QByteArray> fields = line.trimmed().split('\t');
        if (fields.size() < 5)
            continue;

        FedoraPackage pkg;
        pkg.name = QString::fromUtf8(fields.at(0)).trimmed();
        pkg.version = QString::fromUtf8(fields.at(1)).trimmed();
        pkg.architecture = QString::fromUtf8(fields.at(2)).trimmed();
        pkg.repository = QString::fromUtf8(fields.at(3)).trimmed();
        pkg.summary = QString::fromUtf8(fields.mid(4).join("\t")).simplified();
        if (pkg.name.isEmpty() || pkg.version.isEmpty() || pkg.repository.isEmpty())
            continue;
        // Existing Ro-ASD catalog already supplies rich records for this repo.
        if (pkg.repository.startsWith(QStringLiteral("ro-asd"), Qt::CaseInsensitive))
            continue;
        const QString key = pkg.name + QChar('|') + pkg.repository;
        if (seen.contains(key))
            continue;
        if (parsed.size() >= MaxResults) {
            truncated = true;
            break;
        }
        seen.insert(key);
        parsed.append(pkg);
    }

    // Browse by human-readable application title. Explicit RPM searches
    // retain the original package-name ordering.
    std::sort(parsed.begin(), parsed.end(), [this](const FedoraPackage &a,
                                                    const FedoraPackage &b) {
        const QString aLabel = m_query.isEmpty() && m_metadataByPackage.contains(a.name)
            ? m_metadataByPackage.value(a.name).title : a.name;
        const QString bLabel = m_query.isEmpty() && m_metadataByPackage.contains(b.name)
            ? m_metadataByPackage.value(b.name).title : b.name;
        const int byLabel = QString::compare(aLabel, bLabel, Qt::CaseInsensitive);
        if (byLabel != 0)
            return byLabel < 0;
        const int byName = QString::compare(a.name, b.name, Qt::CaseInsensitive);
        if (byName != 0)
            return byName < 0;
        return a.repository < b.repository;
    });

    QStringList sources = { QStringLiteral("Tümü") };
    for (const FedoraPackage &pkg : parsed) {
        if (!sources.contains(pkg.repository))
            sources.append(pkg.repository);
    }
    std::sort(sources.begin() + 1, sources.end());

    const bool oldHasMore = hasMore();
    beginResetModel();
    m_packages = std::move(parsed);
    m_matching.clear();
    m_visibleCount = 0;
    m_truncated = truncated;
    endResetModel();

    if (m_sources != sources) {
        m_sources = sources;
        emit sourcesChanged();
    }
    if (!m_sources.contains(m_sourceFilter)) {
        m_sourceFilter = QStringLiteral("Tümü");
        emit sourceFilterChanged();
    }

    rebuildResults();
    emit totalResultsChanged();
    if (oldHasMore != hasMore())
        emit hasMoreChanged();
}

void FedoraPackageModel::rebuildResults()
{
    const bool oldHasMore = hasMore();
    beginResetModel();
    m_matching.clear();
    for (int i = 0; i < m_packages.size(); ++i) {
        const FedoraPackage &pkg = m_packages.at(i);
        if (m_sourceFilter != QStringLiteral("Tümü")
            && pkg.repository != m_sourceFilter)
            continue;
        if (m_categoryFilter != QStringLiteral("Tümü")
            && m_metadataByPackage.value(pkg.name).category != m_categoryFilter)
            continue;
        m_matching.append(i);
    }
    m_visibleCount = std::min(PageSize, int(m_matching.size()));
    endResetModel();
    emit totalResultsChanged();
    if (oldHasMore != hasMore())
        emit hasMoreChanged();
}

void FedoraPackageModel::setSourceFilter(const QString &source)
{
    if (m_sourceFilter == source || !m_sources.contains(source))
        return;
    m_sourceFilter = source;
    emit sourceFilterChanged();
    rebuildResults();
}

void FedoraPackageModel::setCategoryFilter(const QString &category)
{
    if (m_categoryFilter == category || !m_categories.contains(category))
        return;
    m_categoryFilter = category;
    emit categoryFilterChanged();
    rebuildResults();
}

void FedoraPackageModel::loadMore()
{
    if (!hasMore())
        return;
    const int extra = std::min(PageSize, int(m_matching.size()) - m_visibleCount);
    const int first = m_visibleCount;
    beginInsertRows({}, first, first + extra - 1);
    m_visibleCount += extra;
    endInsertRows();
    emit hasMoreChanged();
}

void FedoraPackageModel::notifyMetadataUpdated()
{
    if (m_visibleCount > 0)
        emit dataChanged(index(0, 0), index(m_visibleCount - 1, 0),
                         {DisplayNameRole, DisplaySummaryRole, AppCategoryRole,
                          HasAppStreamRole, AppIconUrlRole, AppDescriptionRole,
                          AppScreenshotUrlsRole, AppIdRole});
}

#ifdef RO_STORE_HAS_APPSTREAM
// AppStreamHelpers.h: Flathub kataloğu (UnifiedCatalogFeeder) de aynı dönüşümleri kullanır.
namespace AppStreamHelpers {
// Prefer locally installed/cached icon files. Remote AppStream icons are not
// fetched implicitly: an unavailable image must fall back to the text avatar.
// Render the upstream AppStream markup as plain text, so package descriptions
// cannot inject links, HTML objects or unexpected markup into the QML view.
QString appStreamPlainDescription(const AppStream::Component &component)
{
    QString result = component.description().trimmed();
    if (result.contains(QLatin1Char('<'))) {
        QTextDocument document;
        document.setHtml(result);
        result = document.toPlainText().trimmed();
    }
    return result.left(4000);
}

// Screenshots are optional external resources. Never load untrusted file://,
// http:// or other schemes from metadata; Qt Quick may fetch HTTPS thumbnails.
QStringList appStreamScreenshots(const AppStream::Component &component)
{
    QStringList urls;
    for (const auto &screenshot : component.screenshotsAll()) {
        if (screenshot.mediaKind() != AppStream::Screenshot::MediaKindImage)
            continue;
        QString chosen;
        int bestScore = 1000000;
        for (const auto &image : screenshot.images()) {
            QUrl url = image.url();
            // Fedora'nın kendi ekran görüntüsü aynası metaveride http:// olarak yazılır; aynı
            // adres https ile de sunulur. Yalnız bu ana bilgisayar için https'e yükseltilir.
            const bool fedoraMirror = url.host() == QStringLiteral("dl.fedoraproject.org");
            if (fedoraMirror && url.scheme() == QStringLiteral("http"))
                url.setScheme(QStringLiteral("https"));
            if (!url.isValid() || url.scheme() != QStringLiteral("https")
                || url.host().isEmpty() || !url.userInfo().isEmpty())
                continue;
            // Prefer a 640px thumbnail rather than downloading a huge
            // source image; use the source only if no thumbnail exists.
            // Fedora aynası tercih edilir: üreticinin sitesi (ör. Cloudflare arkasındaki
            // displaycal.net) uygulama isteklerini 403 ile reddedebilir.
            const int width = int(image.width());
            const int distance = width > 640 ? width - 640 : 640 - width;
            const int score = distance + (image.kind() == AppStream::Image::KindSource ? 10000 : 0)
                              + (fedoraMirror ? 0 : 5000);
            if (score < bestScore) {
                bestScore = score;
                chosen = url.toString(QUrl::FullyEncoded);
            }
        }
        if (!chosen.isEmpty() && !urls.contains(chosen))
            urls.append(chosen);
        if (urls.size() >= 3)
            break;
    }
    return urls;
}

QString appStreamIconSource(const AppStream::Component &component)
{
    const auto icons = component.icons();
    for (const auto &icon : icons) {
        if (icon.kind() != AppStream::Icon::KindCached
            && icon.kind() != AppStream::Icon::KindLocal)
            continue;

        const QUrl url = icon.url();
        // AppStreamQt 1.1.x exposes Icon::url(), not filename().
        // A file:// URL or a plain absolute path may refer to a cached icon.
        QString filePath;
        if (url.isLocalFile())
            filePath = url.toLocalFile();
        else if (url.scheme().isEmpty())
            filePath = url.toString(QUrl::FullyDecoded);
        const QFileInfo file(filePath);
        if (file.isAbsolute() && file.isFile() && file.isReadable())
            return QUrl::fromLocalFile(file.absoluteFilePath()).toString();
    }
    for (const auto &icon : icons) {
        if (icon.kind() != AppStream::Icon::KindStock)
            continue;
        const QString name = icon.name().trimmed();
        static const QRegularExpression safeName(QStringLiteral("^[A-Za-z0-9._-]{1,128}$"));
        if (safeName.match(name).hasMatch())
            return QStringLiteral("image://rostore-theme/") + name;
    }
    return {};
}
} // namespace AppStreamHelpers
using namespace AppStreamHelpers;
#endif

void FedoraPackageModel::watchForCatalog()
{
#ifdef RO_STORE_HAS_APPSTREAM
    if (m_catalogWatcher)
        return;
    m_catalogWatcher = new QFileSystemWatcher(this);
    // libdnf5-plugin-appstream depo verisini /var/cache/swcatalog altına yazar (dnf5 ya da
    // dnf5daemon depoları her yüklediğinde); appstream-data /usr/share/swcatalog'a.
    for (const QString &dir : {QStringLiteral("/var/cache/swcatalog/xml"),
                               QStringLiteral("/var/cache/swcatalog"),
                               QStringLiteral("/usr/share/swcatalog/xml"),
                               QStringLiteral("/usr/share/swcatalog")})
        if (QFileInfo(dir).isDir())
            m_catalogWatcher->addPath(dir);
    // Dosyalar yazılırken birkaç kez tetiklenir: son olaydan 5 sn sonra bir kez yükle.
    auto *debounce = new QTimer(m_catalogWatcher);
    debounce->setSingleShot(true);
    debounce->setInterval(5000);
    connect(debounce, &QTimer::timeout, this, [this] { startMetadataLoad(true); });
    connect(m_catalogWatcher, &QFileSystemWatcher::directoryChanged, debounce,
            qOverload<>(&QTimer::start));
    // İzlenecek dizin hiç yoksa ya da olay kaçarsa: 10 dakikada bir, en çok 6 kez dene.
    auto *retry = new QTimer(m_catalogWatcher);
    retry->setInterval(10 * 60 * 1000);
    connect(retry, &QTimer::timeout, this, [this, retry] {
        if (++m_catalogRetries > 6)
            retry->stop();
        startMetadataLoad(true);
    });
    retry->start();
#endif
}

void FedoraPackageModel::startMetadataLoad(bool ignoreCache)
{
#ifdef RO_STORE_HAS_APPSTREAM
    const bool cached = !ignoreCache && loadMetadataCache();
    if (cached && QFileInfo(metadataCachePath()).lastModified().secsTo(
                      QDateTime::currentDateTime()) < 6 * 60 * 60)
        return;
    // AppStream metadata is advisory only. RPM identity, repository and version
    // always come exclusively from DNF5 repoquery results.
    auto *pool = AppStreamPoolGuard::createPool(this);
    pool->setFlags(AppStream::Pool::Flags(AppStream::Pool::FlagLoadOsCatalog)
                   | AppStream::Pool::FlagLoadOsMetainfo);
    qInfo() << "APPSTREAM METADATA LOAD START";
    connect(pool, &AppStream::Pool::loadFinished, this, [this, pool](bool success) {
        if (!success) {
            qWarning() << "APPSTREAM METADATA UNAVAILABLE:" << pool->lastError();
            return; // Existing Fedora RPM catalog remains fully functional.
        }
        QHash<QString, AppMetadata> next;
        const auto components = pool->components();
        int descriptions = 0;
        int screenshots = 0;
        for (const auto &component : components) {
            if (component.kind() != AppStream::Component::KindDesktopApp)
                continue;
            const QString title = component.name().trimmed();
            if (title.isEmpty())
                continue;
            const QString summary = component.summary().simplified();
            const QString category = component.categories().value(0);
            const QStringList allCategories = component.categories();
            QString releaseDate;
            for (const auto &release : component.releasesPlain().entries()) {
                const QString day = release.timestamp().date().toString(Qt::ISODate);
                if (!day.isEmpty() && day > releaseDate) releaseDate = day;
            }
            const QString license = component.projectLicense().left(120);
            const QString iconUrl = appStreamIconSource(component);
            const QString description = appStreamPlainDescription(component);
            const QStringList screenshotUrls = appStreamScreenshots(component);
            QString appId = component.id().trimmed();
            if (appId.endsWith(QStringLiteral(".desktop"))) appId.chop(8);
            for (const auto &packageName : component.packageNames()) {
                if (!packageName.isEmpty() && !next.contains(packageName)) {
                    next.insert(packageName, {title, summary, category, iconUrl,
                                              description, screenshotUrls, appId,
                                              allCategories, releaseDate, license});
                    if (!description.isEmpty())
                        ++descriptions;
                    if (!screenshotUrls.isEmpty())
                        ++screenshots;
                }
            }
        }
        if (next.isEmpty()) {
            qWarning() << "APPSTREAM RPM METADATA EMPTY; keeping existing catalog, waiting for catalog data";
            watchForCatalog();
            return;
        }
        if (m_catalogWatcher) {
            m_catalogWatcher->deleteLater();
            m_catalogWatcher = nullptr;
        }
        applyMetadata(std::move(next), true);
        saveMetadataCache();
        qInfo() << "APPSTREAM RPM METADATA LOADED:" << m_metadataByPackage.size();
        qInfo() << "APPSTREAM DETAILS:" << descriptions << "descriptions,"
                << screenshots << "packages with screenshots";
    });
    pool->loadAsync();
#endif
}
