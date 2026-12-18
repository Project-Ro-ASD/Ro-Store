#pragma once

#ifdef RO_STORE_HAS_APPSTREAM
#include <AppStreamQt/component.h>
#include <QString>
#include <QStringList>

// AppStream bileşeninden arayüze güvenli metin, ekran görüntüsü ve simge çıkarır
// (uygulaması FedoraPackageModel.cpp'de).
namespace AppStreamHelpers {
// Açıklama düz metin (HTML / bağlantı içermez), en çok 4000 karakter.
QString appStreamPlainDescription(const AppStream::Component &component);
// Yalnız https görüntüler.
QStringList appStreamScreenshots(const AppStream::Component &component);
// Yerel/önbellek simge dosyası ya da temadaki simge adı; yoksa boş.
QString appStreamIconSource(const AppStream::Component &component);
} // namespace AppStreamHelpers
#endif
