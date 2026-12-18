#include "InstalledRpmModel.h"

#include <QFileInfo>
#include <QRegularExpression>
#include <QTimer>
#include <algorithm>

#ifdef RO_STORE_HAS_APPSTREAM
#include <AppStreamQt/pool.h>
#include <AppStreamQt/component.h>
#include <AppStreamQt/launchable.h>
#include "AppStreamPoolGuard.h"
#include "AppStreamHelpers.h"
#endif

InstalledRpmModel::InstalledRpmModel(QObject *parent) : QObject(parent)
{
#ifdef RO_STORE_HAS_APPSTREAM
    auto *pool = AppStreamPoolGuard::createPool(this);
    pool->setFlags(AppStream::Pool::Flags(AppStream::Pool::FlagLoadOsCatalog)
                   | AppStream::Pool::FlagLoadOsMetainfo
                   | AppStream::Pool::FlagLoadOsDesktopFiles);
    connect(pool, &AppStream::Pool::loadFinished, this, [this, pool](bool success) {
        if (!success) return;
        // Paket adı yalnız depo kataloğunda (libdnf5-plugin-appstream / appstream-data) olur.
        // Katalog yoksa ya da uygulama orada değilse sahibi .desktop dosyasından bulunur.
        QHash<QString, QStringList> byDesktopFile;
        for (const auto &component : pool->components()) {
            if (component.kind() != AppStream::Component::KindDesktopApp) continue;
            const QString title = component.name().trimmed();
            QString appId = component.id().trimmed();
            if (appId.endsWith(QStringLiteral(".desktop")))
                appId.chop(8);
            const QString icon = AppStreamHelpers::appStreamIconSource(component);
            if (component.packageNames().isEmpty()) {
                const QStringList desktops = component.launchable(AppStream::Launchable::KindDesktopId).entries();
                for (const QString &desktop : desktops) {
                    const QString path = QStringLiteral("/usr/share/applications/") + desktop;
                    if (!desktop.contains(QLatin1Char('/')) && QFileInfo::exists(path))
                        byDesktopFile.insert(path, {title, appId, icon});
                }
            }
            for (const QString &name : component.packageNames()) {
                if (name.isEmpty()) continue;
                if (!m_applicationNames.contains(name))
                    m_applicationNames.insert(name, title.isEmpty() ? name : title);
                if (!appId.isEmpty() && !m_applicationIds[name].contains(appId))
                    m_applicationIds[name].append(appId);
                if (!icon.isEmpty() && !m_applicationIcons.contains(name))
                    m_applicationIcons.insert(name, icon);
            }
        }
        m_applicationMetadataReady = !m_applicationNames.isEmpty();
        annotateApplications();
        emit changed();
        if (!byDesktopFile.isEmpty())
            resolveDesktopOwners(byDesktopFile);
    });
    pool->loadAsync();
#endif
}

void InstalledRpmModel::resolveDesktopOwners(const QHash<QString, QStringList> &byDesktopFile)
{
    const QStringList paths = byDesktopFile.keys();
    auto *process = new QProcess(this);
    process->setProgram(QStringLiteral("/usr/bin/rpm"));
    process->setArguments(QStringList{QStringLiteral("--query"), QStringLiteral("--file"),
                                      QStringLiteral("--queryformat"), QStringLiteral("%{NAME}\\n"),
                                      QStringLiteral("--")} + paths);
    process->setStandardInputFile(QProcess::nullDevice());
    connect(process, qOverload<int, QProcess::ExitStatus>(&QProcess::finished), this,
            [this, process, paths, byDesktopFile](int, QProcess::ExitStatus status) {
        process->deleteLater();
        if (status != QProcess::NormalExit)
            return;
        // rpm -qf her dosya için bir satır yazar (sahipsizse "file … is not owned …").
        const QStringList lines = QString::fromUtf8(process->readAllStandardOutput())
                                      .split(QLatin1Char('\n'));
        static const QRegularExpression packageName(QStringLiteral("^[A-Za-z0-9][A-Za-z0-9._+-]*$"));
        bool added = false;
        for (int i = 0; i < paths.size() && i < lines.size(); ++i) {
            const QString name = lines.at(i).trimmed();
            if (!packageName.match(name).hasMatch())
                continue;
            const QStringList info = byDesktopFile.value(paths.at(i));
            const QString title = info.value(0);
            const QString appId = info.value(1);
            const QString icon = info.value(2);
            if (!icon.isEmpty() && !m_applicationIcons.contains(name))
                m_applicationIcons.insert(name, icon);
            if (!m_applicationNames.contains(name)) {
                m_applicationNames.insert(name, title.isEmpty() ? name : title);
                added = true;
            }
            if (!appId.isEmpty() && !m_applicationIds[name].contains(appId))
                m_applicationIds[name].append(appId);
        }
        if (!added)
            return;
        m_applicationMetadataReady = true;
        annotateApplications();
        emit changed();
    });
    QTimer::singleShot(30000, process, [process] {
        if (process->state() != QProcess::NotRunning) process->kill();
    });
    process->start();
}

void InstalledRpmModel::annotateApplications()
{
    for (QVariant &value : m_packages) {
        QVariantMap row = value.toMap();
        const QString name = row.value(QStringLiteral("name")).toString();
        const auto it = m_applicationNames.constFind(name);
        row.insert(QStringLiteral("isApplication"), it != m_applicationNames.cend());
        row.insert(QStringLiteral("displayName"), it == m_applicationNames.cend() ? name : it.value());
        row.insert(QStringLiteral("appIds"), m_applicationIds.value(name));
        row.insert(QStringLiteral("iconUrl"), m_applicationIcons.value(name));
        value = row;
    }
}

InstalledRpmModel::~InstalledRpmModel()
{
#ifdef RO_STORE_HAS_APPSTREAM
    // Eşzamansız AppStream yüklemesi sürerken yok edilirse çökmesin.
    AppStreamPoolGuard::releasePoolsSafely(this);
#endif
    if (m_process && m_process->state() != QProcess::NotRunning) {
        m_process->kill();
        m_process->waitForFinished(2000);
    }
}

void InstalledRpmModel::refresh()
{
    if (m_loading) {
        m_refreshPending = true;
        return;
    }
    m_loading = true;
    m_refreshPending = false;
    m_error.clear();
    emit changed();

    auto *process = new QProcess(this);
    m_process = process;
    process->setProgram(QStringLiteral("/usr/bin/rpm"));
    process->setArguments({QStringLiteral("--query"), QStringLiteral("--all"),
                           QStringLiteral("--queryformat"),
                           QStringLiteral("%{NAME}\t%{VERSION}-%{RELEASE}\t%{ARCH}\t%{SIZE}\n")});

    connect(process, &QProcess::errorOccurred, this, [this, process](QProcess::ProcessError error) {
        if (m_process != process || error != QProcess::FailedToStart) return;
        m_loading = false;
        m_error = QStringLiteral("Kurulu RPM paketleri okunamadı: rpm başlatılamadı.");
        m_process = nullptr;
        process->deleteLater();
        emit changed();
    });
    connect(process, qOverload<int, QProcess::ExitStatus>(&QProcess::finished), this,
            [this, process](int code, QProcess::ExitStatus status) {
        if (m_process != process) return;
        m_process = nullptr;
        m_loading = false;
        const QByteArray output = process->readAllStandardOutput();
        process->deleteLater();
        if (status != QProcess::NormalExit || code != 0 || output.size() > 8 * 1024 * 1024) {
            m_error = QStringLiteral("Kurulu RPM paketleri okunamadı. Önceki liste korunuyor.");
            emit changed();
            return;
        }

        QVariantList next;
        const QList<QByteArray> lines = output.split('\n');
        for (const QByteArray &line : lines) {
            if (line.isEmpty()) continue;
            const QList<QByteArray> columns = line.split('\t');
            if (columns.size() != 4) continue;
            const QString name = QString::fromUtf8(columns.at(0)).trimmed();
            bool sizeOk = false;
            const qlonglong size = columns.at(3).toLongLong(&sizeOk);
            if (name.isEmpty() || !sizeOk || size < 0) continue;
            next.append(QVariantMap{
                {QStringLiteral("name"), name},
                {QStringLiteral("version"), QString::fromUtf8(columns.at(1)).trimmed()},
                {QStringLiteral("architecture"), QString::fromUtf8(columns.at(2)).trimmed()},
                {QStringLiteral("installedSize"), size}
            });
        }
        std::sort(next.begin(), next.end(), [](const QVariant &a, const QVariant &b) {
            return a.toMap().value(QStringLiteral("name")).toString().compare(
                       b.toMap().value(QStringLiteral("name")).toString(), Qt::CaseInsensitive) < 0;
        });
        m_packages = next;
        annotateApplications();
        m_error.clear();
        emit changed();
        if (m_refreshPending)
            QTimer::singleShot(0, this, &InstalledRpmModel::refresh);
    });
    QTimer::singleShot(30000, process, [process]() {
        if (process->state() != QProcess::NotRunning) process->kill();
    });
    process->start();
}
