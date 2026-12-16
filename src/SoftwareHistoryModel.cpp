#include "SoftwareHistoryModel.h"

#include <QDate>
#include <QDateTime>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QTimer>

SoftwareHistoryModel::SoftwareHistoryModel(QObject *parent) : QObject(parent) {}

SoftwareHistoryModel::~SoftwareHistoryModel()
{
    if (m_process && m_process->state() != QProcess::NotRunning) {
        m_process->kill();
        m_process->waitForFinished(2000);
    }
    if (m_detailProcess && m_detailProcess->state() != QProcess::NotRunning) {
        m_detailProcess->kill();
        m_detailProcess->waitForFinished(2000);
    }
}

void SoftwareHistoryModel::loadDetails(qint64 id)
{
    if (id < 0 || m_detailsLoading) return;
    m_details.clear();
    m_detailsLoading = true;
    emit changed();
    auto *process = new QProcess(this);
    m_detailProcess = process;
    process->setProgram(QStringLiteral("/usr/bin/dnf5"));
    process->setArguments({QStringLiteral("history"), QStringLiteral("info"),
                           QString::number(id), QStringLiteral("--json")});
    process->setStandardInputFile(QProcess::nullDevice());
    QTimer::singleShot(30000, process, [this, process]() {
        if (m_detailProcess != process || process->state() == QProcess::NotRunning) return;
        m_detailProcess = nullptr;
        m_detailsLoading = false;
        m_details = QStringLiteral("DNF5 işlem ayrıntıları 30 saniyede okunamadı.");
        connect(process, &QProcess::finished, process, &QObject::deleteLater);
        process->kill();
        emit changed();
    });
    connect(process, &QProcess::errorOccurred, this, [this, process](QProcess::ProcessError error) {
        if (m_detailProcess != process || error != QProcess::FailedToStart) return;
        m_detailProcess = nullptr;
        m_detailsLoading = false;
        m_details = QStringLiteral("DNF5 işlem ayrıntıları başlatılamadı.");
        process->deleteLater();
        emit changed();
    });
    connect(process, qOverload<int, QProcess::ExitStatus>(&QProcess::finished), this,
            [this, process](int code, QProcess::ExitStatus status) {
        if (m_detailProcess != process) return;
        m_detailProcess = nullptr;
        m_detailsLoading = false;
        const QByteArray bytes = process->readAllStandardOutput();
        process->deleteLater();
        const QJsonDocument document = QJsonDocument::fromJson(bytes);
        if (status != QProcess::NormalExit || code != 0 || bytes.size() > 2 * 1024 * 1024
            || !document.isArray() || document.array().isEmpty()) {
            m_details = QStringLiteral("DNF5 işlem ayrıntıları okunamadı.");
            emit changed();
            return;
        }
        const QJsonObject item = document.array().first().toObject();
        QStringList lines;
        lines << QStringLiteral("Durum: ") + item.value(QStringLiteral("status")).toString();
        lines << QStringLiteral("İşlem: ") + item.value(QStringLiteral("description")).toString();
        const QString comment = item.value(QStringLiteral("comment")).toString();
        if (!comment.isEmpty()) lines << QStringLiteral("Not: ") + comment;
        const QJsonArray packages = item.value(QStringLiteral("packages")).toArray();
        lines << QStringLiteral("Paketler: ") + QString::number(packages.size());
        for (qsizetype i = 0; i < qMin(qsizetype(100), packages.size()); ++i) {
            const QJsonObject pkg = packages.at(i).toObject();
            lines << pkg.value(QStringLiteral("action")).toString() + QStringLiteral(" · ")
                      + pkg.value(QStringLiteral("nevra")).toString() + QStringLiteral(" · ")
                      + pkg.value(QStringLiteral("repository")).toString();
        }
        if (packages.size() > 100) lines << QStringLiteral("İlk 100 paket gösteriliyor.");
        m_details = lines.join(QLatin1Char('\n'));
        emit changed();
    });
    QTimer::singleShot(30000, process, [process]() {
        if (process->state() != QProcess::NotRunning) process->kill();
    });
    process->start();
}

void SoftwareHistoryModel::loadQaSample()
{
    const qint64 now = QDateTime::currentSecsSinceEpoch();
    struct Row { qint64 ago; qint64 id; const char *cmd; const char *status; int n; int user; const char *act; };
    static const Row rows[] = {
        {1800, 124, "dnf5daemon-server", "Ok", 2, 0, "Install"},
        {9000, 123, "dnf upgrade --refresh", "Ok", 31, 1000, "Upgrade"},
        {26000, 122, "dnf install -y gimp", "Ok", 14, 1000, "Install"},
        {95000, 121, "dnf remove vlc", "Ok", 3, 1000, "Remove"},
        {99000, 120, "dnf5daemon-server", "Error", 1, 0, "Install"},
        {190000, 119, "dnf install protobuf-compiler", "Ok", 1, 1000, "Install"},
        {260000, 118, "dnf downgrade mesa-dri-drivers", "Ok", 6, 1000, "Downgrade"}
    };
    m_rpmHistory.clear();
    for (const Row &row : rows) {
        const qint64 t = now - row.ago;
        m_rpmHistory.append(QVariantMap{
            {QStringLiteral("id"), row.id},
            {QStringLiteral("time"), QLocale().toString(QDateTime::fromSecsSinceEpoch(t), QLocale::ShortFormat)},
            {QStringLiteral("status"), QString::fromLatin1(row.status)},
            {QStringLiteral("command"), QString::fromLatin1(row.cmd)},
            {QStringLiteral("alteredCount"), row.n},
            {QStringLiteral("epoch"), t},
            {QStringLiteral("userId"), row.user},
            {QStringLiteral("actions"), QVariantList{QString::fromLatin1(row.act)}}
        });
    }
    struct Fp { qint64 ago; const char *change; const char *app; const char *scope; const char *remote; };
    static const Fp fps[] = {
        {4000, "deploy install", "org.gimp.GIMP", "Kullanıcı", "flathub"},
        {30000, "deploy update", "com.valvesoftware.Steam", "Kullanıcı", "flathub"},
        {100000, "uninstall", "org.audacityteam.Audacity", "Kullanıcı", "flathub"}
    };
    m_flatpakHistory.clear();
    for (const Fp &fp : fps) {
        const qint64 t = now - fp.ago;
        m_flatpakHistory.append(QVariantMap{
            {QStringLiteral("epoch"), t},
            {QStringLiteral("time"), QDateTime::fromSecsSinceEpoch(t).toString(QStringLiteral("MMM d HH:mm:ss"))},
            {QStringLiteral("change"), QString::fromLatin1(fp.change)},
            {QStringLiteral("application"), QString::fromLatin1(fp.app)},
            {QStringLiteral("scope"), QString::fromUtf8(fp.scope)},
            {QStringLiteral("remote"), QString::fromLatin1(fp.remote)}
        });
    }
    m_loading = false;
    m_error.clear();
    emit changed();
}

void SoftwareHistoryModel::refresh()
{
    if (m_loading) return;
    m_loading = true;
    m_step = 0;
    m_error.clear();
    m_rpmHistory.clear();
    m_flatpakHistory.clear();
    emit changed();
    runNext();
}

void SoftwareHistoryModel::runNext()
{
    if (m_step >= 3) {
        m_loading = false;
        emit changed();
        return;
    }
    const int step = m_step++;
    const QString program = step == 0 ? QStringLiteral("/usr/bin/dnf5")
                                      : QStringLiteral("/usr/bin/flatpak");
    if (!QFileInfo::exists(program)) {
        if (step == 0) m_error = QStringLiteral("DNF5 işlem geçmişi bulunamadı.");
        runNext();
        return;
    }
    auto *process = new QProcess(this);
    m_process = process;
    process->setProgram(program);
    process->setArguments(step == 0
        ? QStringList{QStringLiteral("history"), QStringLiteral("list"), QStringLiteral("--json")}
        : QStringList{step == 1 ? QStringLiteral("--user") : QStringLiteral("--system"),
                      QStringLiteral("history"), QStringLiteral("--reverse"), QStringLiteral("--json")});
    process->setStandardInputFile(QProcess::nullDevice());
    QTimer::singleShot(30000, process, [this, process]() {
        if (m_process != process || process->state() == QProcess::NotRunning) return;
        m_process = nullptr;
        m_error = QStringLiteral("Geçmiş kaynaklarından biri 30 saniyede okunamadı; liste eksik olabilir.");
        connect(process, &QProcess::finished, process, &QObject::deleteLater);
        process->kill();
        runNext();
    });
    connect(process, &QProcess::errorOccurred, this, [this, process](QProcess::ProcessError error) {
        if (m_process != process || error != QProcess::FailedToStart) return;
        m_process = nullptr;
        m_error = QStringLiteral("Geçmiş sorgularından biri başlatılamadı.");
        process->deleteLater();
        runNext();
    });
    connect(process, qOverload<int, QProcess::ExitStatus>(&QProcess::finished), this,
            [this, process, step](int code, QProcess::ExitStatus status) {
        if (m_process != process) return;
        m_process = nullptr;
        const QByteArray bytes = process->readAllStandardOutput();
        process->deleteLater();
        if (status != QProcess::NormalExit || code != 0 || bytes.size() > 8 * 1024 * 1024) {
            m_error = QStringLiteral("Geçmiş kaynaklarından biri okunamadı; liste eksik olabilir.");
            runNext();
            return;
        }
        QJsonParseError parseError;
        const QJsonDocument document = QJsonDocument::fromJson(bytes, &parseError);
        if (parseError.error != QJsonParseError::NoError || !document.isArray()) {
            m_error = QStringLiteral("Geçmiş verisinin biçimi beklenenden farklı.");
            runNext();
            return;
        }
        const QJsonArray array = document.array();
        const qsizetype limit = qMin(qsizetype(100), array.size());
        for (qsizetype i = 0; i < limit; ++i) {
            const QJsonObject item = array.at(i).toObject();
            if (step == 0) {
                const qint64 seconds = item.value(QStringLiteral("start_time")).toInteger();
                m_rpmHistory.append(QVariantMap{
                    {QStringLiteral("id"), item.value(QStringLiteral("id")).toInteger()},
                    {QStringLiteral("time"), QLocale().toString(QDateTime::fromSecsSinceEpoch(seconds), QLocale::ShortFormat)},
                    {QStringLiteral("status"), item.value(QStringLiteral("status")).toString()},
                    {QStringLiteral("command"), item.value(QStringLiteral("command_line")).toString()},
                    {QStringLiteral("alteredCount"), item.value(QStringLiteral("altered_count")).toInteger()},
                    // Zaman çizelgesi için: ham zaman, işlemi yapan kullanıcı ve işlem türleri.
                    {QStringLiteral("epoch"), seconds},
                    {QStringLiteral("userId"), item.value(QStringLiteral("user_id")).toInteger(-1)},
                    {QStringLiteral("actions"), item.value(QStringLiteral("actions")).toArray().toVariantList()}
                });
            } else {
                // flatpak history yılı vermez ("Nov 19 16:10:51"); gelecekte kalan tarih önceki yıldır.
                const QString rawTime = item.value(QStringLiteral("time")).toString().simplified();
                QDateTime parsed = QLocale::c().toDateTime(
                    rawTime + QLatin1Char(' ') + QString::number(QDate::currentDate().year()),
                    QStringLiteral("MMM d HH:mm:ss yyyy"));
                if (parsed.isValid() && parsed > QDateTime::currentDateTime().addDays(1))
                    parsed = parsed.addYears(-1);
                m_flatpakHistory.append(QVariantMap{
                    {QStringLiteral("epoch"), parsed.isValid() ? parsed.toSecsSinceEpoch() : qint64(0)},
                    {QStringLiteral("time"), item.value(QStringLiteral("time")).toString()},
                    {QStringLiteral("change"), item.value(QStringLiteral("change")).toString()},
                    {QStringLiteral("application"), item.value(QStringLiteral("application")).toString()},
                    {QStringLiteral("scope"), step == 1 ? QStringLiteral("Kullanıcı") : QStringLiteral("Sistem")},
                    {QStringLiteral("remote"), item.value(QStringLiteral("remote")).toString()}
                });
            }
        }
        emit changed();
        runNext();
    });
    QTimer::singleShot(30000, process, [process]() {
        if (process->state() != QProcess::NotRunning) process->kill();
    });
    process->start();
}
