#include "OfflineOutcome.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QStandardPaths>

namespace OfflineOutcome {
namespace {

// libdnf5/transaction/offline.hpp
const QString kStartedId = QStringLiteral("3e0a5636d16b4ca4bbe5321d06c6aa62");
const QString kFinishedId = QStringLiteral("8cec00a1566f4d3594f116450395f06c");

struct Entry
{
    qint64 usec = 0;
    QString bootId;
};

// nullopt yerine ok bayrağı: journalctl çalışmadıysa false.
bool readEntries(const QString &messageId, const QDateTime &since, QList<Entry> *out)
{
    const QString journalctl = QStandardPaths::findExecutable(QStringLiteral("journalctl"));
    if (journalctl.isEmpty())
        return false;
    QProcess process;
    process.setProgram(journalctl);
    process.setArguments({QStringLiteral("--system"), QStringLiteral("--quiet"),
                          QStringLiteral("--no-pager"), QStringLiteral("--output=json"),
                          QStringLiteral("--output-fields=__REALTIME_TIMESTAMP,_BOOT_ID"),
                          QStringLiteral("--since=@%1").arg(since.toSecsSinceEpoch()),
                          QStringLiteral("MESSAGE_ID=") + messageId});
    process.setStandardInputFile(QProcess::nullDevice());
    process.start();
    if (!process.waitForStarted(3000) || !process.waitForFinished(10000)) {
        process.kill();
        process.waitForFinished(1000);
        return false;
    }
    if (process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0)
        return false;
    const QList<QByteArray> lines = process.readAllStandardOutput().split('\n');
    for (const QByteArray &line : lines) {
        const QJsonObject obj = QJsonDocument::fromJson(line).object();
        if (obj.isEmpty())
            continue;
        Entry entry;
        entry.usec = obj.value(QStringLiteral("__REALTIME_TIMESTAMP")).toString().toLongLong();
        entry.bootId = obj.value(QStringLiteral("_BOOT_ID")).toString();
        if (entry.usec > 0)
            out->append(entry);
    }
    return true;
}

} // namespace

Attempt latestSince(const QDateTime &since)
{
    Attempt attempt;
    QList<Entry> started;
    QList<Entry> finished;
    if (!readEntries(kStartedId, since, &started) || !readEntries(kFinishedId, since, &finished)) {
        attempt.result = Result::Unknown;
        return attempt;
    }
    if (started.isEmpty())
        return attempt;   // None: günlükte deneme yok (ya da günlük okunamıyor)
    const Entry last = started.constLast();
    attempt.startedUsec = last.usec;
    attempt.bootId = last.bootId;
    attempt.result = Result::Failed;
    for (const Entry &end : std::as_const(finished)) {
        if (end.bootId == last.bootId && end.usec >= last.usec) {
            attempt.result = Result::Succeeded;
            break;
        }
    }
    return attempt;
}

bool scheduledForNextBoot()
{
    return QFileInfo(QStringLiteral("/system-update")).isSymLink();
}

bool settleFinishedJournal()
{
    const QString path = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation)
                         + QStringLiteral("/pending-offline-system-upgrade.json");
    QFile journal(path);
    if (!journal.exists() || !journal.open(QIODevice::ReadOnly))
        return false;
    const QJsonObject obj = QJsonDocument::fromJson(journal.read(64 * 1024)).object();
    journal.close();
    QFile bootFile(QStringLiteral("/proc/sys/kernel/random/boot_id"));
    if (!bootFile.open(QIODevice::ReadOnly))
        return false;
    const QString currentBoot = QString::fromLatin1(bootFile.readAll()).trimmed();
    const QString journalBoot = obj.value(QStringLiteral("boot_id")).toString();
    const QDateTime started = QDateTime::fromString(obj.value(QStringLiteral("started_utc")).toString(),
                                                    Qt::ISODate);
    if (obj.value(QStringLiteral("type")).toString() != QStringLiteral("offline-system-upgrade")
        || journalBoot.isEmpty() || journalBoot == currentBoot || !started.isValid()
        || scheduledForNextBoot())
        return false;
    const Attempt attempt = latestSince(started);
    if (attempt.result != Result::Succeeded || attempt.bootId == journalBoot)
        return false;
    return QFile::remove(path);
}

} // namespace OfflineOutcome
