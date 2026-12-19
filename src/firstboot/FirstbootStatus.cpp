#include "firstboot/FirstbootStatus.h"

#include <QDir>
#include <QFileInfo>
#include <QFileSystemWatcher>
#include <QSettings>
#include <QTimer>
#include <QUrl>

namespace Firstboot {

QString progressTitle(const Status &status)
{
    if (status.state == QLatin1String("waiting-network"))
        return QStringLiteral("İlk kurulum: bağlantı bekleniyor");
    return QStringLiteral("İlk kurulum %1/%2").arg(status.completed()).arg(status.total());
}

QString progressText(const Status &status)
{
    if (status.state == QLatin1String("waiting-network")) {
        return QStringLiteral("İnternete bağlanınca %1 uygulama kurulacak.")
            .arg(status.total() - status.completed());
    }
    const QString current = status.currentName();
    return current.isEmpty() ? QStringLiteral("Uygulamalar kuruluyor.")
                             : QStringLiteral("Kuruluyor: %1").arg(current);
}

QString summaryTitle(const Status &status)
{
    // Kenar çubuğu kartına iki satırda sığmalı; ayrıntı (kurulamayanlar) metindedir.
    if (status.failed() > 0)
        return QStringLiteral("İlk kurulum eksik kaldı");
    return QStringLiteral("İlk kurulum tamamlandı");
}

QString summaryText(const Status &status)
{
    QStringList parts;
    parts.append(QStringLiteral("%1/%2 uygulama kuruldu.").arg(status.installed()).arg(status.total()));
    const QStringList failedNames = status.failedNames();
    if (!failedNames.isEmpty()) {
        parts.append(QStringLiteral("Kurulamayan: %1. Uygulama Mağazası'ndan yeniden deneyebilirsiniz.")
                         .arg(failedNames.join(QStringLiteral(", "))));
    }
    const QStringList removed = status.removedNames();
    if (!removed.isEmpty())
        parts.append(QStringLiteral("Kaldırıldı: %1.").arg(removed.join(QStringLiteral(", "))));
    const QStringList kept = status.keptNames();
    if (!kept.isEmpty())
        parts.append(QStringLiteral("Kaldırılmadı: %1.").arg(kept.join(QStringLiteral(", "))));
    return parts.join(QLatin1Char(' '));
}

} // namespace Firstboot

namespace {
QSettings cardState()
{
    return QSettings(QSettings::IniFormat, QSettings::UserScope, QStringLiteral("ro-store"),
                     QStringLiteral("firstboot"));
}
} // namespace

FirstbootStatus::FirstbootStatus(QObject *parent, const QString &stateDir)
    : QObject(parent)
    , m_stateDir(!stateDir.isEmpty() ? stateDir
                 : !qEnvironmentVariableIsEmpty("RO_STORE_FIRSTBOOT_STATE_DIR")
                     ? qEnvironmentVariable("RO_STORE_FIRSTBOOT_STATE_DIR")
                     : Firstboot::defaultStateDir())
{
    m_dismissed = cardState().value(QStringLiteral("cardDismissed"), false).toBool();
    m_debounce = new QTimer(this);
    m_debounce->setSingleShot(true);
    m_debounce->setInterval(300);
    connect(m_debounce, &QTimer::timeout, this, &FirstbootStatus::reload);
    reload();
}

bool FirstbootStatus::rootFinished() const
{
    return QFileInfo::exists(QDir(m_stateDir).filePath(Firstboot::finishedFileName()));
}

void FirstbootStatus::watch()
{
    // Durum dosyası her yazımda yeniden adlandırılarak değişir: dizin izlenir. Dizin henüz yoksa
    // üst dizin (servis ilk kez çalışınca oluşturur).
    if (!m_watcher) {
        m_watcher = new QFileSystemWatcher(this);
        connect(m_watcher, &QFileSystemWatcher::directoryChanged, m_debounce, qOverload<>(&QTimer::start));
        connect(m_watcher, &QFileSystemWatcher::fileChanged, m_debounce, qOverload<>(&QTimer::start));
    }
    const QString status = QDir(m_stateDir).filePath(Firstboot::statusFileName());
    QStringList wanted;
    if (QFileInfo(m_stateDir).isDir()) {
        wanted << m_stateDir;
        if (QFileInfo::exists(status))
            wanted << status;
    } else if (QFileInfo(m_stateDir).absoluteDir().exists()) {
        wanted << QFileInfo(m_stateDir).absolutePath();
    }
    const QStringList current = m_watcher->files() + m_watcher->directories();
    for (const QString &path : current) {
        if (!wanted.contains(path))
            m_watcher->removePath(path);
    }
    for (const QString &path : std::as_const(wanted)) {
        if (!current.contains(path))
            m_watcher->addPath(path);
    }
}

void FirstbootStatus::reload()
{
    Firstboot::Status status;
    const bool present = Firstboot::Status::load(QDir(m_stateDir).filePath(Firstboot::statusFileName()), &status);
    if (!present)
        status = Firstboot::Status();
    const bool same = present == m_present && status.toJson() == m_status.toJson();
    m_present = present;
    m_status = status;
    watch();
    if (!same)
        emit changed();
}

bool FirstbootStatus::active() const
{
    return m_present && m_status.total() > 0
        && (m_status.state == QLatin1String("running") || m_status.state == QLatin1String("waiting-network"));
}

bool FirstbootStatus::visible() const
{
    if (!m_present || m_status.total() == 0)
        return false;
    return active() || (m_status.state == QLatin1String("finished") && !m_dismissed);
}

QString FirstbootStatus::title() const
{
    return active() ? Firstboot::progressTitle(m_status) : Firstboot::summaryTitle(m_status);
}

QString FirstbootStatus::detail() const
{
    return active() ? Firstboot::progressText(m_status) : Firstboot::summaryText(m_status);
}

QString FirstbootStatus::icon() const
{
    QString source;
    const QString current = m_status.currentName();
    for (const Firstboot::ItemStatus &item : m_status.items) {
        if (item.name == current) {
            source = item.icon;
            break;
        }
    }
    if (source.startsWith(QLatin1Char('/')))
        return QUrl::fromLocalFile(source).toString();
    return source;
}

QVariantList FirstbootStatus::items() const
{
    QVariantList result;
    for (const Firstboot::ItemStatus &item : m_status.items) {
        result.append(QVariantMap{
            {QStringLiteral("id"), item.id},
            {QStringLiteral("name"), item.name},
            {QStringLiteral("icon"), item.icon.startsWith(QLatin1Char('/'))
                                         ? QUrl::fromLocalFile(item.icon).toString() : item.icon},
            {QStringLiteral("source"), item.source},
            {QStringLiteral("state"), item.state},
            {QStringLiteral("error"), item.error}});
    }
    return result;
}

void FirstbootStatus::dismiss()
{
    if (m_dismissed)
        return;
    m_dismissed = true;
    QSettings state = cardState();
    state.setValue(QStringLiteral("cardDismissed"), true);
    emit changed();
}
