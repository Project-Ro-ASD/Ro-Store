#include "FirmwareManager.h"

#include "QaMode.h"

#include <QDebug>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>

namespace {

// fwupd aygıt kimliği: 40 karakter onaltılık SHA1.
const QRegularExpression kDeviceId(QStringLiteral("^[0-9a-f]{40}$"));

bool hasFlag(const QJsonValue &flags, const QString &flag)
{
    return flags.toArray().contains(QJsonValue(flag));
}

QString plainText(QString html)
{
    html.replace(QRegularExpression(QStringLiteral("<li>")), QStringLiteral("• "));
    html.replace(QRegularExpression(QStringLiteral("</(p|li)>")), QStringLiteral("\n"));
    html.remove(QRegularExpression(QStringLiteral("<[^>]*>")));
    return html.trimmed();
}

} // namespace

FirmwareManager::FirmwareManager(QObject *parent) : QObject(parent)
{
    m_program = QStandardPaths::findExecutable(QStringLiteral("fwupdmgr"));
}

FirmwareManager::~FirmwareManager()
{
    // Süren bir donanım yazılımı yazımı asla kesilmez: süreç ayrılır.
    if (m_process && m_busy) {
        m_process->setParent(nullptr);
        connect(m_process, &QProcess::finished, m_process, &QObject::deleteLater);
    }
}

QVariantList FirmwareManager::parseUpdates(const QByteArray &json)
{
    QVariantList rows;
    const QJsonArray devices = QJsonDocument::fromJson(json).object()
                                   .value(QStringLiteral("Devices")).toArray();
    for (const QJsonValue &value : devices) {
        const QJsonObject device = value.toObject();
        const QString id = device.value(QStringLiteral("DeviceId")).toString();
        const QJsonArray releases = device.value(QStringLiteral("Releases")).toArray();
        if (!kDeviceId.match(id).hasMatch() || releases.isEmpty())
            continue;
        // get-updates en yeni sürümü ilk sırada verir.
        const QJsonObject release = releases.first().toObject();
        const QJsonValue flags = device.value(QStringLiteral("Flags"));
        rows.append(QVariantMap{
            {QStringLiteral("deviceId"), id},
            {QStringLiteral("name"), device.value(QStringLiteral("Name")).toString()},
            {QStringLiteral("vendor"), device.value(QStringLiteral("Vendor")).toString()},
            {QStringLiteral("currentVersion"), device.value(QStringLiteral("Version")).toString()},
            {QStringLiteral("version"), release.value(QStringLiteral("Version")).toString()},
            {QStringLiteral("summary"), release.value(QStringLiteral("Summary")).toString()},
            {QStringLiteral("description"),
             plainText(release.value(QStringLiteral("Description")).toString())},
            {QStringLiteral("size"), release.value(QStringLiteral("Size")).toVariant()},
            {QStringLiteral("urgency"), release.value(QStringLiteral("Urgency")).toString()},
            {QStringLiteral("needsReboot"), hasFlag(flags, QStringLiteral("needs-reboot"))},
            {QStringLiteral("requireAc"), hasFlag(flags, QStringLiteral("require-ac"))},
            {QStringLiteral("affectsFde"), hasFlag(flags, QStringLiteral("affects-fde"))},
        });
    }
    return rows;
}

void FirmwareManager::refresh()
{
    if (!available() || m_loading || m_busy)
        return;
    m_loading = true;
    emit changed();
    auto *process = new QProcess(this);
    m_process = process;
    process->setProgram(m_program);
    // Önbellekteki LVFS üst verisiyle (fwupd-refresh.timer günceller); salt okunur.
    process->setArguments({QStringLiteral("get-updates"), QStringLiteral("--json"),
                           QStringLiteral("--no-unreported-check"),
                           QStringLiteral("--no-metadata-check"),
                           QStringLiteral("--no-remote-check")});
    process->setStandardInputFile(QProcess::nullDevice());
    connect(process, &QProcess::finished, this, [this, process](int code, QProcess::ExitStatus status) {
        process->deleteLater();
        m_loading = false;
        const QByteArray output = process->readAllStandardOutput();
        // Çıkış kodu 2: güncellenecek bir şey yok.
        if (status != QProcess::NormalExit || (code != 0 && code != 2)) {
            // fwupd hizmeti yoksa ya da LVFS üst verisi henüz inmediyse bölüm gizli kalır.
            m_updates.clear();
            qWarning() << "FIRMWARE CHECK FAILED:" << code << process->readAllStandardError().left(400);
        } else {
            m_updates = parseUpdates(output);
            if (!m_rebootRequired)
                m_message.clear();
        }
        emit changed();
    });
    process->start();
}

void FirmwareManager::update(const QString &deviceId)
{
    if (QaMode::rejectMutation("FirmwareManager::update")) {
        m_message = QaMode::message();
        emit changed();
        return;
    }
    if (!available() || m_busy || m_loading || !kDeviceId.match(deviceId).hasMatch())
        return;
    QVariantMap row;
    for (const QVariant &value : std::as_const(m_updates))
        if (value.toMap().value(QStringLiteral("deviceId")) == deviceId)
            row = value.toMap();
    if (row.isEmpty())
        return;

    m_busy = true;
    m_activeDevice = deviceId;
    m_message = QStringLiteral("%1 güncelleniyor. Bilgisayarı kapatmayın ve aygıtı çıkarmayın.")
                    .arg(row.value(QStringLiteral("name")).toString());
    emit changed();

    auto *process = new QProcess(this);
    m_process = process;
    process->setProgram(m_program);
    process->setArguments({QStringLiteral("update"), deviceId, QStringLiteral("--json"),
                           QStringLiteral("--no-reboot-check"),
                           QStringLiteral("--no-unreported-check"),
                           QStringLiteral("--no-metadata-check"),
                           QStringLiteral("--no-remote-check")});
    process->setStandardInputFile(QProcess::nullDevice());
    process->setProcessChannelMode(QProcess::MergedChannels);
    const bool needsReboot = row.value(QStringLiteral("needsReboot")).toBool();
    const QString name = row.value(QStringLiteral("name")).toString();
    qInfo() << "FIRMWARE UPDATE: explicitly approved by user for" << deviceId;
    connect(process, &QProcess::finished, this,
            [this, process, needsReboot, name](int code, QProcess::ExitStatus status) {
        process->deleteLater();
        m_busy = false;
        m_activeDevice.clear();
        const QString output = QString::fromUtf8(process->readAll()).trimmed();
        if (status == QProcess::NormalExit && code == 0) {
            m_rebootRequired = m_rebootRequired || needsReboot;
            m_message = needsReboot
                ? QStringLiteral("%1 güncellemesi hazır; bilgisayar yeniden başlatıldığında uygulanacak.").arg(name)
                : QStringLiteral("%1 güncellendi.").arg(name);
        } else {
            qWarning() << "FIRMWARE UPDATE FAILED:" << code << output.right(800);
            const QString reason = output.section(QLatin1Char('\n'), -1).left(200);
            m_message = QStringLiteral("%1 güncellenemedi%2").arg(name,
                reason.isEmpty() ? QStringLiteral(".") : QStringLiteral(": ") + reason);
        }
        emit changed();
        refresh();
    });
    connect(process, &QProcess::errorOccurred, this, [this, process](QProcess::ProcessError error) {
        if (error != QProcess::FailedToStart)
            return;
        process->deleteLater();
        m_busy = false;
        m_activeDevice.clear();
        m_message = QStringLiteral("fwupdmgr başlatılamadı.");
        emit changed();
    });
    process->start();
}
