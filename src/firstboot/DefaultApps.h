#pragma once

#include <QByteArray>
#include <QJsonValue>
#include <QString>
#include <QStringList>
#include <QVector>

// İlk kurulumda seçilen tarayıcı ve ofis uygulamasını kullanıcının varsayılanı yapar:
// ~/.config/mimeapps.list ([Default Applications] ve [Added Associations]) ve tarayıcı için
// kdeglobals [General] BrowserApplication. Dosyaların geri kalanı olduğu gibi korunur.
namespace DefaultApps {

struct Assignment {
    QString mimeType;
    QString desktopId;
};

QStringList browserMimeTypes();
// rol: document | spreadsheet | presentation
QStringList officeMimeTypes(const QString &role);

// Kategori ("browser" | "office") ve katalogdaki desktop değeri (dosya adı ya da {rol: dosya}).
QVector<Assignment> assignments(const QString &category, const QJsonValue &desktop);

// INI biçimli metinde bir anahtarı yazar; grup ve anahtar yoksa ekler, öteki satırlar aynen kalır.
QByteArray setIniValue(const QByteArray &text, const QString &group, const QString &key,
                       const QString &value);
QString iniValue(const QByteArray &text, const QString &group, const QString &key);

// mimeapps.list: varsayılanı yazar ve ilişkilendirme listesinin başına ekler.
QByteArray applyToMimeApps(const QByteArray &text, const QVector<Assignment> &assignments);

// Kullanıcının dosyalarına uygular. Yalnız sistemde bulunan .desktop dosyaları için;
// uygulananların listesini döner.
QStringList apply(const QString &category, const QJsonValue &desktop, const QString &configDir);

} // namespace DefaultApps
