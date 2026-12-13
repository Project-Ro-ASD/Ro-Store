#include "PackageLookup.h"

#include <QProcess>
#include <QSysInfo>
#include <QTimer>

namespace {

QString nativeArchitecture()
{
    QString arch = QSysInfo::currentCpuArchitecture();
    if (arch == QStringLiteral("arm64"))
        arch = QStringLiteral("aarch64");
    if (arch == QStringLiteral("amd64"))
        arch = QStringLiteral("x86_64");
    return arch;
}

// İşlemi zaman aşımıyla sınırlar; geri çağrı tam bir kez çalışır.
void runBounded(QObject *owner, const QString &program, const QStringList &arguments,
                int timeoutMs,
                std::function<void(bool started, bool timedOut, int exitCode,
                                   const QByteArray &output)> done)
{
    auto *process = new QProcess(owner);
    auto *timer = new QTimer(process);
    auto finished = std::make_shared<bool>(false);
    auto finish = [process, timer, finished, done](bool started, bool timedOut, int code,
                                                   const QByteArray &output) {
        if (*finished)
            return;
        *finished = true;
        timer->stop();
        done(started, timedOut, code, output);
        process->deleteLater();
    };

    timer->setSingleShot(true);
    QObject::connect(timer, &QTimer::timeout, process, [process, finish]() {
        process->kill();
        finish(true, true, -1, {});
    });
    QObject::connect(process, &QProcess::errorOccurred, process,
                     [process, finish](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart)
            finish(false, false, -1, {});
        Q_UNUSED(process);
    });
    QObject::connect(process, &QProcess::finished, process,
                     [process, finish](int code, QProcess::ExitStatus status) {
        finish(true, false, status == QProcess::NormalExit ? code : -1,
               process->readAllStandardOutput());
    });

    process->setProcessChannelMode(QProcess::SeparateChannels);
    process->setProgram(program);
    process->setArguments(arguments);
    timer->start(timeoutMs);
    process->start();
}

} // namespace

PackageLookup::PackageLookup(QObject *parent)
    : QObject(parent)
{
}

void PackageLookup::setDnfProgram(const QString &program)
{
    m_dnfProgram = program;
}

void PackageLookup::setRpmProgram(const QString &program)
{
    m_rpmProgram = program;
}

void PackageLookup::setTimeoutMs(int milliseconds)
{
    m_timeoutMs = qMax(100, milliseconds);
}

QStringList PackageLookup::parseRepositories(const QByteArray &output, const QString &packageId)
{
    QStringList repositories;
    const QList<QByteArray> lines = output.split('\n');
    for (const QByteArray &rawLine : lines) {
        const QList<QByteArray> fields = rawLine.trimmed().split('\t');
        if (fields.size() < 2)
            continue;
        // Desen tam ad olsa da dnf sağlayıcı eşleşmeleri döndürebilir; yalnız aynı ad sayılır.
        if (QString::fromUtf8(fields.at(0)) != packageId)
            continue;
        const QString repository = QString::fromUtf8(fields.at(1)).trimmed();
        if (!repository.isEmpty() && !repository.startsWith(QLatin1Char('@'))
            && !repositories.contains(repository))
            repositories.append(repository);
    }
    repositories.sort();
    return repositories;
}

void PackageLookup::lookup(const QString &packageId, Callback done)
{
    const QString arch = nativeArchitecture();
    const QStringList arguments = {
        QStringLiteral("repoquery"),
        QStringLiteral("--available"),
        QStringLiteral("--arch=") + arch + QStringLiteral(",noarch"),
        QStringLiteral("--queryformat=%{name}\t%{repoid}\\n"),
        packageId
    };

    runBounded(this, m_dnfProgram, arguments, m_timeoutMs,
               [this, packageId, done](bool started, bool timedOut, int code,
                                       const QByteArray &output) {
        PackageLookupResult result;
        if (!started) {
            result.status = PackageLookupResult::Status::Failed;
            result.message = QStringLiteral("dnf5 could not be started");
            done(result);
            return;
        }
        if (timedOut || code != 0) {
            result.status = PackageLookupResult::Status::Unavailable;
            result.message = timedOut
                ? QStringLiteral("package metadata query timed out")
                : QStringLiteral("package metadata is temporarily unavailable");
            done(result);
            return;
        }
        result.repositories = parseRepositories(output, packageId);
        queryInstalled(packageId, result, done);
    });
}

void PackageLookup::queryInstalled(const QString &packageId, PackageLookupResult result,
                                   Callback done)
{
    runBounded(this, m_rpmProgram,
               {QStringLiteral("-q"), QStringLiteral("--qf"), QStringLiteral("%{NAME}\\n"),
                packageId},
               m_timeoutMs,
               [packageId, result, done](bool started, bool timedOut, int code,
                                         const QByteArray &output) mutable {
        result.installed = started && !timedOut && code == 0
            && QString::fromUtf8(output).split(QLatin1Char('\n')).contains(packageId);
        const bool found = !result.repositories.isEmpty() || result.installed;
        result.status = found ? PackageLookupResult::Status::Found
                              : PackageLookupResult::Status::NotFound;
        if (!found)
            result.message = QStringLiteral("package is not available from enabled repositories");
        done(result);
    });
}
