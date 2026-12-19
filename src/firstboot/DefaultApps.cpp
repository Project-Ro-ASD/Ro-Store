#include "firstboot/DefaultApps.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonObject>
#include <QSaveFile>
#include <QStandardPaths>

namespace DefaultApps {

QStringList browserMimeTypes()
{
    return {QStringLiteral("x-scheme-handler/http"), QStringLiteral("x-scheme-handler/https"),
            QStringLiteral("text/html")};
}

QStringList officeMimeTypes(const QString &role)
{
    if (role == QLatin1String("document")) {
        return {QStringLiteral("application/vnd.oasis.opendocument.text"),
                QStringLiteral("application/vnd.openxmlformats-officedocument.wordprocessingml.document"),
                QStringLiteral("application/msword"),
                QStringLiteral("application/rtf")};
    }
    if (role == QLatin1String("spreadsheet")) {
        return {QStringLiteral("application/vnd.oasis.opendocument.spreadsheet"),
                QStringLiteral("application/vnd.openxmlformats-officedocument.spreadsheetml.sheet"),
                QStringLiteral("application/vnd.ms-excel")};
    }
    if (role == QLatin1String("presentation")) {
        return {QStringLiteral("application/vnd.oasis.opendocument.presentation"),
                QStringLiteral("application/vnd.openxmlformats-officedocument.presentationml.presentation"),
                QStringLiteral("application/vnd.ms-powerpoint")};
    }
    return {};
}

QVector<Assignment> assignments(const QString &category, const QJsonValue &desktop)
{
    QVector<Assignment> result;
    if (category == QLatin1String("browser") && desktop.isString()) {
        for (const QString &mime : browserMimeTypes())
            result.append({mime, desktop.toString()});
    } else if (category == QLatin1String("office") && desktop.isObject()) {
        const QJsonObject roles = desktop.toObject();
        for (const QString &role : {QStringLiteral("document"), QStringLiteral("spreadsheet"),
                                    QStringLiteral("presentation")}) {
            const QString id = roles.value(role).toString();
            if (id.isEmpty())
                continue;
            for (const QString &mime : officeMimeTypes(role))
                result.append({mime, id});
        }
    }
    return result;
}

namespace {

QString groupOf(const QString &line)
{
    const QString trimmed = line.trimmed();
    if (trimmed.startsWith(QLatin1Char('[')) && trimmed.endsWith(QLatin1Char(']')))
        return trimmed.mid(1, trimmed.size() - 2);
    return {};
}

bool isKeyLine(const QString &line, const QString &key)
{
    const int equals = line.indexOf(QLatin1Char('='));
    return equals > 0 && line.left(equals).trimmed() == key;
}

} // namespace

QString iniValue(const QByteArray &text, const QString &group, const QString &key)
{
    QString current;
    for (const QString &line : QString::fromUtf8(text).split(QLatin1Char('\n'))) {
        const QString name = groupOf(line);
        if (!name.isEmpty()) {
            current = name;
            continue;
        }
        if (current == group && isKeyLine(line, key))
            return line.mid(line.indexOf(QLatin1Char('=')) + 1).trimmed();
    }
    return {};
}

QByteArray setIniValue(const QByteArray &text, const QString &group, const QString &key,
                       const QString &value)
{
    QStringList lines = QString::fromUtf8(text).split(QLatin1Char('\n'));
    if (!lines.isEmpty() && lines.constLast().isEmpty())
        lines.removeLast();
    const QString entry = key + QLatin1Char('=') + value;

    int groupStart = -1;
    int lastInGroup = -1;
    for (int i = 0; i < lines.size(); ++i) {
        const QString name = groupOf(lines.at(i));
        if (!name.isEmpty()) {
            if (groupStart >= 0)
                break;
            if (name == group) {
                groupStart = i;
                lastInGroup = i;
            }
            continue;
        }
        if (groupStart < 0)
            continue;
        if (isKeyLine(lines.at(i), key)) {
            lines[i] = entry;
            return lines.join(QLatin1Char('\n')).toUtf8() + '\n';
        }
        if (!lines.at(i).trimmed().isEmpty())
            lastInGroup = i;
    }
    if (groupStart >= 0) {
        lines.insert(lastInGroup + 1, entry);
    } else {
        if (!lines.isEmpty() && !lines.constLast().trimmed().isEmpty())
            lines.append(QString());
        lines.append(QLatin1Char('[') + group + QLatin1Char(']'));
        lines.append(entry);
    }
    return lines.join(QLatin1Char('\n')).toUtf8() + '\n';
}

QByteArray applyToMimeApps(const QByteArray &text, const QVector<Assignment> &list)
{
    QByteArray result = text;
    for (const Assignment &assignment : list) {
        result = setIniValue(result, QStringLiteral("Default Applications"), assignment.mimeType,
                             assignment.desktopId + QLatin1Char(';'));
        QStringList added = iniValue(result, QStringLiteral("Added Associations"), assignment.mimeType)
                                .split(QLatin1Char(';'), Qt::SkipEmptyParts);
        added.removeAll(assignment.desktopId);
        added.prepend(assignment.desktopId);
        result = setIniValue(result, QStringLiteral("Added Associations"), assignment.mimeType,
                             added.join(QLatin1Char(';')) + QLatin1Char(';'));
    }
    return result;
}

namespace {

QByteArray readFile(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

bool writeFile(const QString &path, const QByteArray &data)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QSaveFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(data) == data.size() && file.commit();
}

} // namespace

QStringList apply(const QString &category, const QJsonValue &desktop, const QString &configDir)
{
    QVector<Assignment> list;
    for (const Assignment &assignment : assignments(category, desktop)) {
        // Kurulmamış ya da dışa aktarılmamış (.desktop yok) uygulama varsayılan yapılmaz.
        if (!QStandardPaths::locate(QStandardPaths::ApplicationsLocation, assignment.desktopId).isEmpty())
            list.append(assignment);
    }
    if (list.isEmpty())
        return {};

    const QString mimeApps = QDir(configDir).filePath(QStringLiteral("mimeapps.list"));
    if (!writeFile(mimeApps, applyToMimeApps(readFile(mimeApps), list)))
        return {};

    QStringList applied;
    for (const Assignment &assignment : std::as_const(list))
        applied.append(assignment.mimeType);
    if (category == QLatin1String("browser")) {
        const QString kdeglobals = QDir(configDir).filePath(QStringLiteral("kdeglobals"));
        writeFile(kdeglobals, setIniValue(readFile(kdeglobals), QStringLiteral("General"),
                                          QStringLiteral("BrowserApplication"), list.constFirst().desktopId));
    }
    return applied;
}

} // namespace DefaultApps
