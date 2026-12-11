#pragma once
// YALNIZ e2e derlemesi için uyumluluk katmanı.
// Fedora 44'teki AppStreamQt'de ReleaseList range-for ile gezilemez
// (begin()/end() yok); src/FedoraPackageModel.cpp 'for (auto &r : releasesPlain())'
// kullanıyorsa derleme kırılır. ADL ile bulunan begin/end sağlanır; kaynak
// düzeltilince (entries() kullanımı) bu katman devre dışı kalır, zararsızdır.
#include <AppStreamQt/release-list.h>
#include <AppStreamQt/release.h>
#include <QList>

namespace AppStream {
namespace e2e_compat {
inline QList<Release> &snapshot()
{
    static thread_local QList<Release> value;
    return value;
}
}
inline QList<Release>::const_iterator begin(const ReleaseList &list)
{
    e2e_compat::snapshot() = list.entries();
    return e2e_compat::snapshot().cbegin();
}
inline QList<Release>::const_iterator end(const ReleaseList &)
{
    return e2e_compat::snapshot().cend();   // begin() hemen önce çağrılır
}
}
