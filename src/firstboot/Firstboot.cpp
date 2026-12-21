#include "firstboot/Firstboot.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>

#include <cerrno>
#include <cstring>

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

namespace Firstboot {

QString defaultCatalogPath()
{
    return QStringLiteral("/usr/share/ro-store/firstboot/catalog-v1.json");
}

QString defaultSelectionPath()
{
    return QStringLiteral("/var/lib/ro-asd/firstboot/apps/selection-v1.json");
}

QString defaultStateDir()
{
    return QStringLiteral("/var/lib/ro-store/firstboot");
}

QString statusFileName()
{
    return QStringLiteral("status-v1.json");
}

QString finishedFileName()
{
    return QStringLiteral("finished");
}

QString setupDonePath()
{
    return QStringLiteral("/etc/plasma-setup-done");
}

bool setupCompletedByWizard(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) && file.read(64).startsWith("Plasma Setup completed");
}

bool plainId(const QString &id)
{
    static const QRegularExpression pattern(QStringLiteral("^[a-z0-9][a-z0-9._-]{0,63}$"));
    return pattern.match(id).hasMatch();
}

namespace {

// RPM adı ve Flatpak kimliği: komut satırına seçenek olarak geçemesin (baştaki '-').
bool plainPackageName(const QString &name)
{
    static const QRegularExpression pattern(QStringLiteral("^[A-Za-z0-9][A-Za-z0-9._+-]{0,127}$"));
    return pattern.match(name).hasMatch();
}

bool plainDesktopId(const QString &name)
{
    static const QRegularExpression pattern(QStringLiteral("^[A-Za-z0-9][A-Za-z0-9._-]{0,127}\\.desktop$"));
    return pattern.match(name).hasMatch();
}

bool plainPattern(const QString &pattern)
{
    static const QRegularExpression valid(QStringLiteral("^[A-Za-z0-9][A-Za-z0-9._+-]{0,127}\\*?$"));
    return valid.match(pattern).hasMatch();
}

QString nowIso()
{
    return QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
}

} // namespace

Catalog Catalog::fromJson(const QByteArray &data, const QString &baseDir, QString *error)
{
    Catalog catalog;
    catalog.m_baseDir = baseDir;
    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(data, &parseError);
    if (parseError.error != QJsonParseError::NoError || !document.isObject()
        || document.object().value(QStringLiteral("version")).toInt() != 1) {
        if (error)
            *error = parseError.error != QJsonParseError::NoError ? parseError.errorString()
                                                                  : QStringLiteral("version 1 değil");
        return catalog;
    }

    const QJsonArray categories = document.object().value(QStringLiteral("categories")).toArray();
    for (const QJsonValue &categoryValue : categories) {
        const QJsonObject categoryObject = categoryValue.toObject();
        Category category;
        category.id = categoryObject.value(QStringLiteral("id")).toString();
        category.defaultHandler = categoryObject.value(QStringLiteral("defaultHandler")).toBool();
        if (!plainId(category.id) || catalog.category(category.id)) {
            catalog.m_skipped.append(QStringLiteral("kategori %1").arg(category.id));
            continue;
        }
        const QJsonArray apps = categoryObject.value(QStringLiteral("apps")).toArray();
        for (const QJsonValue &appValue : apps) {
            const QJsonObject object = appValue.toObject();
            App app;
            app.id = object.value(QStringLiteral("id")).toString();
            app.name = object.value(QStringLiteral("name")).toString();
            app.icon = object.value(QStringLiteral("icon")).toString();
            app.category = category.id;
            app.rpm = object.value(QStringLiteral("rpm")).toString();
            app.flatpak = object.value(QStringLiteral("flatpak")).toString();
            app.preinstalled = object.value(QStringLiteral("preinstalled")).toBool();
            app.available = object.value(QStringLiteral("available")).toBool(true);
            for (const QJsonValue &pattern : object.value(QStringLiteral("remove")).toArray())
                app.removePatterns.append(pattern.toString());
            app.desktop = object.value(QStringLiteral("desktop"));

            const bool sourcesValid = (app.rpm.isEmpty() || plainPackageName(app.rpm))
                && (app.flatpak.isEmpty() || plainPackageName(app.flatpak));
            bool patternsValid = app.removePatterns.isEmpty() || app.preinstalled;
            for (const QString &pattern : std::as_const(app.removePatterns))
                patternsValid = patternsValid && plainPattern(pattern);
            if (!plainId(app.id) || app.name.isEmpty() || catalog.m_apps.contains(app.id)
                || !sourcesValid || !patternsValid
                || (app.available && app.rpm.isEmpty() && app.flatpak.isEmpty())) {
                catalog.m_skipped.append(QStringLiteral("uygulama %1").arg(app.id));
                continue;
            }
            catalog.m_apps.insert(app.id, app);
            category.apps.append(app.id);
        }
        if (!category.apps.isEmpty())
            catalog.m_categories.append(category);
    }
    if (catalog.m_categories.isEmpty() && error)
        *error = QStringLiteral("katalogda kategori yok");
    return catalog;
}

Catalog Catalog::load(const QString &path, QString *error)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        if (error)
            *error = file.errorString();
        return {};
    }
    return fromJson(file.readAll(), QFileInfo(path).absolutePath(), error);
}

const Category *Catalog::category(const QString &id) const
{
    for (const Category &category : m_categories) {
        if (category.id == id)
            return &category;
    }
    return nullptr;
}

const App *Catalog::app(const QString &id) const
{
    const auto it = m_apps.constFind(id);
    return it == m_apps.constEnd() ? nullptr : &it.value();
}

QString Catalog::iconSource(const App &app) const
{
    if (!app.icon.contains(QLatin1Char('/')))
        return app.icon;
    return QDir(m_baseDir).absoluteFilePath(app.icon);
}

QStringList Catalog::problems() const
{
    QStringList problems = m_skipped;
    for (const Category &category : m_categories) {
        if (category.apps.size() > kMaxAppsPerCategory)
            problems.append(QStringLiteral("%1: %2 uygulama").arg(category.id).arg(category.apps.size()));
        int preinstalled = 0;
        for (const QString &id : category.apps) {
            const App &app = m_apps[id];
            if (app.preinstalled) {
                ++preinstalled;
                if (!category.defaultHandler)
                    problems.append(QStringLiteral("%1: kurulu ama varsayılan türü değil").arg(id));
                if (app.removePatterns.isEmpty())
                    problems.append(QStringLiteral("%1: kaldırma deseni yok").arg(id));
            }
            if (app.icon.isEmpty())
                problems.append(QStringLiteral("%1: simge yok").arg(id));
            else if (app.icon.contains(QLatin1Char('/'))) {
                const QString path = iconSource(app);
                if (app.icon.startsWith(QLatin1Char('/')) || app.icon.contains(QStringLiteral(".."))
                    || !QFileInfo(path).isFile())
                    problems.append(QStringLiteral("%1: simge dosyası yok (%2)").arg(id, app.icon));
            }
            if (category.defaultHandler && app.available) {
                const QJsonValue desktop = app.desktop;
                bool valid = desktop.isString() && plainDesktopId(desktop.toString());
                if (desktop.isObject()) {
                    const QJsonObject roles = desktop.toObject();
                    valid = !roles.isEmpty();
                    for (auto it = roles.begin(); it != roles.end(); ++it)
                        valid = valid && plainDesktopId(it.value().toString());
                }
                if (!valid)
                    problems.append(QStringLiteral("%1: varsayılan uygulama dosyası yok").arg(id));
            }
        }
        if (preinstalled > 1)
            problems.append(QStringLiteral("%1: birden çok kurulu uygulama").arg(category.id));
    }
    return problems;
}

SelectionRead readSelection(const QString &path, QJsonObject *selection, QString *error)
{
    const QByteArray encoded = QFile::encodeName(path);
    // O_NOFOLLOW: dosya bağlantıysa açılmaz; O_NONBLOCK: FIFO servis'i bekletmesin.
    const int fd = ::open(encoded.constData(), O_RDONLY | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC);
    if (fd < 0) {
        if (errno == ENOENT)
            return SelectionRead::Missing;
        if (error)
            *error = QStringLiteral("açılamadı: %1").arg(QString::fromLocal8Bit(strerror(errno)));
        return SelectionRead::Rejected;
    }
    struct stat info {};
    if (::fstat(fd, &info) != 0 || !S_ISREG(info.st_mode) || info.st_size > kSelectionMaxBytes) {
        ::close(fd);
        if (error)
            *error = QStringLiteral("düzenli ve küçük bir dosya değil");
        return SelectionRead::Rejected;
    }
    QByteArray data;
    data.resize(int(info.st_size));
    qsizetype read = 0;
    while (read < data.size()) {
        const ssize_t chunk = ::read(fd, data.data() + read, size_t(data.size() - read));
        if (chunk <= 0)
            break;
        read += chunk;
    }
    ::close(fd);
    data.truncate(read);

    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(data, &parseError);
    if (parseError.error != QJsonParseError::NoError || !document.isObject()
        || document.object().value(QStringLiteral("version")).toInt() != 1) {
        if (error)
            *error = QStringLiteral("okunamadı");
        return SelectionRead::Rejected;
    }
    *selection = document.object();
    return SelectionRead::Ok;
}

Plan makePlan(const Catalog &catalog, const QJsonObject &selection)
{
    Plan plan;
    QSet<QString> wanted;
    for (const QJsonValue &value : selection.value(QStringLiteral("install")).toArray()) {
        const QJsonObject entry = value.toObject();
        const QString id = entry.value(QStringLiteral("id")).toString();
        const App *app = catalog.app(id);
        // Paket adı ve kaynak dosyadan değil katalogdan; kategori de uyuşmalı.
        if (!app || !app->available || app->preinstalled
            || entry.value(QStringLiteral("category")).toString() != app->category) {
            plan.ignored.append(QStringLiteral("kur: %1").arg(id.left(64)));
            continue;
        }
        wanted.insert(id);
    }

    QSet<QString> removeWanted;
    for (const QJsonValue &value : selection.value(QStringLiteral("remove")).toArray()) {
        const QJsonObject entry = value.toObject();
        const QString id = entry.value(QStringLiteral("id")).toString();
        const App *app = catalog.app(id);
        if (!app || !app->preinstalled || app->removePatterns.isEmpty()
            || entry.value(QStringLiteral("category")).toString() != app->category) {
            plan.ignored.append(QStringLiteral("kaldır: %1").arg(id.left(64)));
            continue;
        }
        removeWanted.insert(id);
    }

    for (const Category &category : catalog.categories()) {
        bool replacementWanted = false;
        for (const QString &id : category.apps) {
            if (wanted.contains(id)) {
                plan.installs.append(catalog.app(id));
                replacementWanted = true;
            }
        }
        for (const QString &id : category.apps) {
            if (!removeWanted.contains(id))
                continue;
            // Yerine bir şey kurulmayacaksa kaldırma yok (sistem tarayıcısız kalmasın).
            if (replacementWanted)
                plan.removals.append(catalog.app(id));
            else
                plan.ignored.append(QStringLiteral("kaldır: %1 (yerine seçilen yok)").arg(id));
        }
    }

    const QJsonObject defaults = selection.value(QStringLiteral("defaults")).toObject();
    for (auto it = defaults.begin(); it != defaults.end(); ++it) {
        const Category *category = catalog.category(it.key());
        const QString id = it.value().toString();
        const App *app = catalog.app(id);
        if (!category || !category->defaultHandler || !app || app->category != category->id) {
            plan.ignored.append(QStringLiteral("varsayılan: %1").arg(it.key().left(64)));
            continue;
        }
        plan.defaults.insert(category->id, id);
    }
    return plan;
}

QStringList matchPackages(const QStringList &installedNames, const QStringList &patterns)
{
    QStringList matched;
    for (const QString &name : installedNames) {
        for (const QString &pattern : patterns) {
            const bool hit = pattern.endsWith(QLatin1Char('*'))
                ? name.startsWith(pattern.chopped(1)) && name.size() > pattern.size() - 1
                : name == pattern;
            if (hit && !matched.contains(name)) {
                matched.append(name);
                break;
            }
        }
    }
    return matched;
}

QString packageNameFromNevra(const QString &nevra)
{
    // ad-[epoch:]sürüm-yayım.mimari: son iki '-' parçası atılır.
    const int releaseDash = nevra.lastIndexOf(QLatin1Char('-'));
    if (releaseDash <= 0)
        return {};
    const int versionDash = nevra.lastIndexOf(QLatin1Char('-'), releaseDash - 1);
    if (versionDash <= 0)
        return {};
    return nevra.left(versionDash);
}

QStringList unexpectedInStoredTransaction(const QByteArray &transactionJson,
                                          const QStringList &allowedNames, QString *error)
{
    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(transactionJson, &parseError);
    const QJsonObject root = document.object();
    const QJsonArray rpms = root.value(QStringLiteral("rpms")).toArray();
    if (parseError.error != QJsonParseError::NoError || !document.isObject() || rpms.isEmpty()) {
        if (error)
            *error = QStringLiteral("dnf işlemi okunamadı");
        return {};
    }
    QStringList unexpected;
    for (const QJsonValue &value : rpms) {
        const QJsonObject rpm = value.toObject();
        const QString nevra = rpm.value(QStringLiteral("nevra")).toString();
        const QString action = rpm.value(QStringLiteral("action")).toString();
        const QString name = packageNameFromNevra(nevra);
        if (action != QLatin1String("Remove") || !allowedNames.contains(name))
            unexpected.append(action.isEmpty() ? nevra : QStringLiteral("%1 (%2)").arg(nevra, action));
    }
    // Ne grupları ne modülleri: yalnız paket kaldırması beklenir.
    for (auto it = root.begin(); it != root.end(); ++it) {
        if (it.key() != QLatin1String("rpms") && it.key() != QLatin1String("version")
            && !it.value().toArray().isEmpty())
            unexpected.append(it.key());
    }
    return unexpected;
}

int Status::completed() const
{
    return installed() + failed();
}

int Status::installed() const
{
    int count = 0;
    for (const ItemStatus &item : items)
        count += item.state == QLatin1String("installed");
    return count;
}

int Status::failed() const
{
    int count = 0;
    for (const ItemStatus &item : items)
        count += item.state == QLatin1String("failed");
    return count;
}

QString Status::currentName() const
{
    for (const ItemStatus &item : items) {
        if (item.state == QLatin1String("installing"))
            return item.name;
    }
    for (const ItemStatus &item : items) {
        if (item.state == QLatin1String("pending"))
            return item.name;
    }
    return {};
}

QStringList Status::failedNames() const
{
    QStringList names;
    for (const ItemStatus &item : items) {
        if (item.state == QLatin1String("failed"))
            names.append(item.name);
    }
    return names;
}

QStringList Status::removedNames() const
{
    QStringList names;
    for (const RemovalStatus &removal : removals) {
        if (removal.state == QLatin1String("removed"))
            names.append(removal.name);
    }
    return names;
}

QStringList Status::keptNames() const
{
    QStringList names;
    for (const RemovalStatus &removal : removals) {
        if (removal.state == QLatin1String("kept") || removal.state == QLatin1String("failed"))
            names.append(removal.name);
    }
    return names;
}

QJsonObject Status::toJson() const
{
    QJsonArray itemArray;
    for (const ItemStatus &item : items) {
        itemArray.append(QJsonObject{{QStringLiteral("id"), item.id},
                                     {QStringLiteral("name"), item.name},
                                     {QStringLiteral("category"), item.category},
                                     {QStringLiteral("icon"), item.icon},
                                     {QStringLiteral("source"), item.source},
                                     {QStringLiteral("state"), item.state},
                                     {QStringLiteral("error"), item.error}});
    }
    QJsonArray removalArray;
    for (const RemovalStatus &removal : removals) {
        removalArray.append(QJsonObject{{QStringLiteral("id"), removal.id},
                                        {QStringLiteral("name"), removal.name},
                                        {QStringLiteral("category"), removal.category},
                                        {QStringLiteral("state"), removal.state},
                                        {QStringLiteral("detail"), removal.detail},
                                        {QStringLiteral("packages"), QJsonArray::fromStringList(removal.packages)}});
    }
    return QJsonObject{{QStringLiteral("version"), 1},
                       {QStringLiteral("state"), state},
                       {QStringLiteral("started"), started},
                       {QStringLiteral("updated"), updated.isEmpty() ? nowIso() : updated},
                       {QStringLiteral("dryRun"), dryRun},
                       {QStringLiteral("total"), total()},
                       {QStringLiteral("completed"), completed()},
                       {QStringLiteral("items"), itemArray},
                       {QStringLiteral("removals"), removalArray},
                       {QStringLiteral("defaults"), defaults}};
}

Status Status::fromJson(const QJsonObject &object)
{
    Status status;
    if (object.value(QStringLiteral("version")).toInt() != 1)
        return status;
    status.state = object.value(QStringLiteral("state")).toString();
    status.started = object.value(QStringLiteral("started")).toString();
    status.updated = object.value(QStringLiteral("updated")).toString();
    status.dryRun = object.value(QStringLiteral("dryRun")).toBool();
    for (const QJsonValue &value : object.value(QStringLiteral("items")).toArray()) {
        const QJsonObject item = value.toObject();
        status.items.append(ItemStatus{item.value(QStringLiteral("id")).toString(),
                                       item.value(QStringLiteral("name")).toString(),
                                       item.value(QStringLiteral("category")).toString(),
                                       item.value(QStringLiteral("icon")).toString(),
                                       item.value(QStringLiteral("source")).toString(),
                                       item.value(QStringLiteral("state")).toString(),
                                       item.value(QStringLiteral("error")).toString()});
    }
    for (const QJsonValue &value : object.value(QStringLiteral("removals")).toArray()) {
        const QJsonObject removal = value.toObject();
        QStringList packages;
        for (const QJsonValue &name : removal.value(QStringLiteral("packages")).toArray())
            packages.append(name.toString());
        status.removals.append(RemovalStatus{removal.value(QStringLiteral("id")).toString(),
                                             removal.value(QStringLiteral("name")).toString(),
                                             removal.value(QStringLiteral("category")).toString(),
                                             removal.value(QStringLiteral("state")).toString(),
                                             removal.value(QStringLiteral("detail")).toString(),
                                             packages});
    }
    status.defaults = object.value(QStringLiteral("defaults")).toObject();
    return status;
}

bool Status::load(const QString &path, Status *status)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return false;
    const QJsonDocument document = QJsonDocument::fromJson(file.read(4 * 1024 * 1024));
    if (!document.isObject())
        return false;
    *status = fromJson(document.object());
    return !status->state.isEmpty();
}

bool Status::save(const QString &path) const
{
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly))
        return false;
    Status copy = *this;
    copy.updated = nowIso();
    file.write(QJsonDocument(copy.toJson()).toJson());
    // Herkes okur (kullanıcı oturumu ilerlemeyi gösterir); yalnız root yazar.
    file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ReadGroup
                        | QFileDevice::ReadOther);
    return file.commit();
}

} // namespace Firstboot
