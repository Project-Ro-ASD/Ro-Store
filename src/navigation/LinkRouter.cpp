#include "LinkRouter.h"

#include "NavigationService.h"

#include <QDebug>
#include <QFileInfo>
#include <QProcess>
#include <QRegularExpression>
#include <QUrl>

#include <utility>

#ifdef RO_STORE_HAS_APPSTREAM
#include "AppStreamPoolGuard.h"
#include <AppStreamQt/bundle.h>
#include <AppStreamQt/component.h>
#include <AppStreamQt/launchable.h>
#endif

namespace {

// AppStream bileşen kimliği: ters alan adı ya da eski ".desktop" kimlikleri.
const QRegularExpression kComponentId(QStringLiteral("^[A-Za-z0-9][A-Za-z0-9._+-]{0,199}$"));

bool hasSuffix(const QString &path, const QString &suffix)
{
    return path.endsWith(suffix, Qt::CaseInsensitive);
}

QString localPath(const QString &uri)
{
    if (uri.startsWith(QLatin1Char('/')))
        return uri;
    const QUrl url(uri);
    return url.isLocalFile() ? url.toLocalFile() : QString();
}

// Bulunamazsa aranacak sözcük: "org.kde.kfind" → "kfind", "org.kde.konsole.desktop" → "konsole".
QString searchTermFor(QString componentId)
{
    if (componentId.endsWith(QStringLiteral(".desktop")))
        componentId.chop(8);
    const QString last = componentId.section(QLatin1Char('.'), -1);
    return last.isEmpty() ? componentId : last;
}

} // namespace

LinkRouter::LinkRouter(QObject *parent) : QObject(parent) {}

LinkRouter::~LinkRouter()
{
#ifdef RO_STORE_HAS_APPSTREAM
    AppStreamPoolGuard::releasePoolSafely(m_pool, this);
#endif
}

QStringList LinkRouter::linkArguments(const QStringList &arguments)
{
    QStringList links;
    for (int i = 1; i < arguments.size(); ++i) {
        const QString &arg = arguments.at(i);
        if (arg.startsWith(QStringLiteral("--")))
            continue;
        const QString lower = arg.toLower();
        const bool scheme = lower.startsWith(QStringLiteral("appstream:"))
            || lower.startsWith(QStringLiteral("flatpak+https://"));
        const bool file = (lower.startsWith(QLatin1Char('/')) || lower.startsWith(QStringLiteral("file://")))
            && (lower.endsWith(QStringLiteral(".rpm")) || lower.endsWith(QStringLiteral(".flatpakref"))
                || lower.endsWith(QStringLiteral(".flatpakrepo")));
        if (scheme || file)
            links.append(arg);
    }
    return links;
}

QString LinkRouter::componentIdFromUrl(const QString &url)
{
    if (!url.startsWith(QStringLiteral("appstream:"), Qt::CaseInsensitive))
        return QString();
    QString id = url.mid(10);
    while (id.startsWith(QLatin1Char('/')))
        id.remove(0, 1);
    id = QUrl::fromPercentEncoding(id.section(QLatin1Char('?'), 0, 0).toUtf8());
    while (id.endsWith(QLatin1Char('/')))
        id.chop(1);
    return kComponentId.match(id).hasMatch() ? id : QString();
}

void LinkRouter::setUiReady(bool ready)
{
    if (m_uiReady == ready)
        return;
    m_uiReady = ready;
    emit uiReadyChanged();
    if (!ready)
        return;
    const QList<Pending> pending = std::exchange(m_pending, {});
    for (const Pending &item : pending)
        deliver(item);
}

void LinkRouter::open(const QStringList &uris)
{
    for (const QString &uri : uris)
        openOne(uri.trimmed());
}

void LinkRouter::openOne(const QString &uri)
{
    if (uri.isEmpty())
        return;
    if (uri.startsWith(QStringLiteral("appstream:"), Qt::CaseInsensitive)) {
        const QString id = componentIdFromUrl(uri);
        if (id.isEmpty()) {
            post(QStringLiteral("unsupported"), {uri});
            return;
        }
        post(QStringLiteral("component"), {id, QStringList(), QString(), searchTermFor(id), false});
        return;
    }
    if (uri.startsWith(QStringLiteral("flatpak+https://"), Qt::CaseInsensitive)) {
        // flatpak+https://dl.flathub.org/repo/appstream/x.flatpakref → https adresi.
        const QUrl url(QStringLiteral("https://") + uri.mid(16));
        if (url.isValid() && !url.host().isEmpty() && hasSuffix(url.path(), QStringLiteral(".flatpakref")))
            post(QStringLiteral("flatpakRef"), {url.toString(QUrl::FullyEncoded)});
        else
            post(QStringLiteral("unsupported"), {uri});
        return;
    }
    const QString path = localPath(uri);
    const QFileInfo info(path);
    if (path.isEmpty() || !info.isFile() || !info.isReadable()) {
        post(QStringLiteral("unsupported"), {uri});
        return;
    }
    const QString canonical = info.canonicalFilePath();
    if (hasSuffix(canonical, QStringLiteral(".rpm")))
        post(QStringLiteral("rpmFile"), {canonical});
    else if (hasSuffix(canonical, QStringLiteral(".flatpakref")))
        post(QStringLiteral("flatpakRef"), {canonical});
    else if (hasSuffix(canonical, QStringLiteral(".flatpakrepo")))
        post(QStringLiteral("flatpakRepo"), {canonical});
    else
        post(QStringLiteral("unsupported"), {uri});
}

void LinkRouter::resolveComponent(const QString &componentId)
{
    if (!kComponentId.match(componentId).hasMatch())
        return;
#ifdef RO_STORE_HAS_APPSTREAM
    if (m_poolLoaded || m_poolFailed) {
        finishComponent(componentId);
        return;
    }
    m_waitingComponents.append(componentId);
    if (m_pool)
        return;
    // Sistem (Fedora RPM) ve Flatpak AppStream verisi. Yükleme birkaç saniye sürer;
    // yalnız ilk bağlantıda yapılır.
    m_pool = AppStreamPoolGuard::createPool(this);
    m_pool->setFlags(AppStream::Pool::Flags(AppStream::Pool::FlagLoadOsCatalog)
                     | AppStream::Pool::FlagLoadOsMetainfo
                     | AppStream::Pool::FlagLoadFlatpak);
    connect(m_pool, &AppStream::Pool::loadFinished, this, [this](bool success) {
        m_poolLoaded = success;
        m_poolFailed = !success;
        if (!success)
            qWarning() << "LINK ROUTER: AppStream metadata unavailable:" << m_pool->lastError();
        const QStringList waiting = std::exchange(m_waitingComponents, {});
        for (const QString &id : waiting)
            finishComponent(id);
    });
    m_pool->loadAsync();
#else
    finishComponent(componentId);
#endif
}

void LinkRouter::finishComponent(const QString &componentId)
{
    QStringList packages;
    QString flatpakId;
    QString query = searchTermFor(componentId);
#ifdef RO_STORE_HAS_APPSTREAM
    if (m_poolLoaded && m_pool) {
        QString bare = componentId;
        if (bare.endsWith(QStringLiteral(".desktop")))
            bare.chop(8);
        QList<AppStream::Component> found;
        for (const QString &candidate : {componentId, bare, bare + QStringLiteral(".desktop")}) {
            found = m_pool->componentsById(candidate).toList();
            if (!found.isEmpty())
                break;
        }
        if (found.isEmpty())
            found = m_pool->componentsByLaunchable(AppStream::Launchable::KindDesktopId,
                                                   bare + QStringLiteral(".desktop")).toList();
        for (const AppStream::Component &component : std::as_const(found)) {
            for (const QString &pkg : component.packageNames())
                if (!packages.contains(pkg))
                    packages.append(pkg);
            const AppStream::Bundle bundle = component.bundle(AppStream::Bundle::KindFlatpak);
            if (flatpakId.isEmpty() && !bundle.isEmpty())
                flatpakId = bundle.id().section(QLatin1Char('/'), 1, 1);
            if (!component.name().isEmpty())
                query = component.name();
        }
    }
#endif
    post(QStringLiteral("component"), {componentId, packages, flatpakId, query, true});
}

void LinkRouter::openPackage(const QString &packageName, const QString &fallbackQuery)
{
    if (m_navigation)
        m_navigation->openLocal(QStringLiteral("package"), packageName, fallbackQuery);
}

void LinkRouter::inspectRpm(const QString &path)
{
    auto *query = new QProcess(this);
    query->setProgram(QStringLiteral("rpm"));
    query->setArguments({QStringLiteral("-qp"), QStringLiteral("--nosignature"),
                         QStringLiteral("--qf"),
                         QStringLiteral("%{NAME}\\t%{VERSION}-%{RELEASE}\\t%{ARCH}\\t%{SUMMARY}\\n"),
                         QStringLiteral("--"), path});
    connect(query, &QProcess::finished, this, [this, query, path](int code, QProcess::ExitStatus status) {
        query->deleteLater();
        QVariantMap info{{QStringLiteral("path"), path}, {QStringLiteral("ok"), false}};
        const QStringList fields = QString::fromUtf8(query->readAllStandardOutput())
                                       .section(QLatin1Char('\n'), 0, 0).split(QLatin1Char('\t'));
        if (status != QProcess::NormalExit || code != 0 || fields.size() < 4
            || !QRegularExpression(QStringLiteral("^[A-Za-z0-9][A-Za-z0-9._+-]*$")).match(fields.at(0)).hasMatch()) {
            info.insert(QStringLiteral("error"), QStringLiteral("Dosya okunamadı ya da geçerli bir RPM paketi değil."));
            emit rpmInspected(info);
            return;
        }
        info.insert(QStringLiteral("name"), fields.at(0));
        info.insert(QStringLiteral("version"), fields.at(1));
        info.insert(QStringLiteral("arch"), fields.at(2));
        info.insert(QStringLiteral("summary"), fields.mid(3).join(QLatin1Char(' ')));
        // İmza: rpm -K çıktısı "digests signatures OK" / "SIGNATURES NOT OK" / "digests OK".
        auto *check = new QProcess(this);
        check->setProgram(QStringLiteral("rpm"));
        check->setArguments({QStringLiteral("-K"), QStringLiteral("--"), path});
        check->setProcessChannelMode(QProcess::MergedChannels);
        connect(check, &QProcess::finished, this, [this, check, info](int, QProcess::ExitStatus) mutable {
            check->deleteLater();
            const QString out = QString::fromUtf8(check->readAll()).toLower();
            QString signature = QStringLiteral("unsigned");
            if (out.contains(QStringLiteral("signatures ok")))
                signature = QStringLiteral("ok");
            else if (out.contains(QStringLiteral("not ok")) && out.contains(QStringLiteral("key")))
                signature = QStringLiteral("missing-key");
            else if (out.contains(QStringLiteral("not ok")))
                signature = QStringLiteral("bad");
            info.insert(QStringLiteral("signature"), signature);
            info.insert(QStringLiteral("ok"), signature != QStringLiteral("bad"));
            if (signature == QStringLiteral("bad"))
                info.insert(QStringLiteral("error"), QStringLiteral("Paketin bütünlük denetimi başarısız: dosya bozuk ya da değiştirilmiş."));
            emit rpmInspected(info);
        });
        check->start();
    });
    query->start();
}

void LinkRouter::post(const QString &signal, const QVariantList &args)
{
    const Pending pending{signal, args};
    if (m_uiReady)
        deliver(pending);
    else
        m_pending.append(pending);
}

void LinkRouter::deliver(const Pending &p)
{
    qInfo() << "LINK ROUTER:" << p.signal << p.args;
    if (p.signal == QStringLiteral("component"))
        emit componentRequested(p.args.value(0).toString(), p.args.value(1).toStringList(),
                                p.args.value(2).toString(), p.args.value(3).toString(),
                                p.args.value(4).toBool());
    else if (p.signal == QStringLiteral("flatpakRef"))
        emit flatpakRefRequested(p.args.value(0).toString());
    else if (p.signal == QStringLiteral("flatpakRepo"))
        emit flatpakRepoRequested(p.args.value(0).toString());
    else if (p.signal == QStringLiteral("rpmFile"))
        emit rpmFileRequested(p.args.value(0).toString());
    else
        emit unsupportedRequested(p.args.value(0).toString());
}
