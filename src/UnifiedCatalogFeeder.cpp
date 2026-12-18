#include "UnifiedCatalogFeeder.h"

#include "CatalogModel.h"
#include "FedoraPackageModel.h"
#include "InstalledRpmModel.h"
#include "UnifiedCatalogModel.h"
#include "flatpak/FlatpakManager.h"

#ifdef RO_STORE_HAS_APPSTREAM
#include "AppStreamHelpers.h"
#include "AppStreamPoolGuard.h"
#include <AppStreamQt/developer.h>
#include <AppStreamQt/pool.h>
#endif

#include <QDateTime>
#include <QDebug>
#include <QFileInfo>
#include <QSet>
#include <QSysInfo>
#include <algorithm>

namespace {
// Flathub'ın herkese açık simge deposu; ağ yoksa ya da dosya yoksa arayüz harf
// simgesine döner. Yalnız Flathub'ın yayımladığı mimariler için.
QString flathubIconUrl(const QString &appId)
{
    const QString arch = QSysInfo::currentCpuArchitecture();
    const QString flathubArch = arch == QLatin1String("x86_64") ? QStringLiteral("x86_64")
        : (arch == QLatin1String("arm64") || arch == QLatin1String("aarch64")) ? QStringLiteral("aarch64")
        : QString();
    if (flathubArch.isEmpty() || appId.isEmpty())
        return {};
    return QStringLiteral("https://dl.flathub.org/repo/appstream/") + flathubArch
        + QStringLiteral("/icons/128x128/") + appId + QStringLiteral(".png");
}
} // namespace

UnifiedCatalogFeeder::UnifiedCatalogFeeder(QObject *parent)
    : QObject(parent)
{
    m_timer.setSingleShot(true);
    m_timer.setInterval(400);
    connect(&m_timer, &QTimer::timeout, this, &UnifiedCatalogFeeder::flush);
}

void UnifiedCatalogFeeder::setTarget(UnifiedCatalogModel *model)
{
    if (m_target == model)
        return;
    m_target = model;
    emit targetChanged();
    schedule(true, true, true, true);
}

void UnifiedCatalogFeeder::setRoAsd(CatalogModel *model)
{
    if (m_roAsd == model)
        return;
    if (m_roAsd)
        disconnect(m_roAsd, nullptr, this, nullptr);
    m_roAsd = model;
    if (m_roAsd)
        connect(m_roAsd, &CatalogModel::catalogLoaded, this,
                [this]() { schedule(true, false, false, false); });
    emit roAsdChanged();
    schedule(true, false, false, false);
}

void UnifiedCatalogFeeder::setFedora(FedoraPackageModel *model)
{
    if (m_fedora == model)
        return;
    if (m_fedora)
        disconnect(m_fedora, nullptr, this, nullptr);
    m_fedora = model;
    if (m_fedora)
        connect(m_fedora, &FedoraPackageModel::metadataChanged, this,
                [this]() { schedule(false, true, false, false); });
    emit fedoraChanged();
    schedule(false, true, false, false);
}

void UnifiedCatalogFeeder::setFlatpak(FlatpakManager *manager)
{
    if (m_flatpak == manager)
        return;
    if (m_flatpak)
        disconnect(m_flatpak, nullptr, this, nullptr);
    m_flatpak = manager;
    if (m_flatpak) {
        connect(m_flatpak, &FlatpakManager::changed, this, [this]() {
            // changed sık yayılır (işlem ilerlemesi); yalnız liste boyutları değişince çalış.
            const int catalogSize = m_flatpak->catalog().size();
            const int installedSize = m_flatpak->installed().size();
            const bool catalogMoved = catalogSize != m_lastFlatpakCatalogSize;
            const bool installedMoved = installedSize != m_lastFlatpakInstalledSize;
            m_lastFlatpakCatalogSize = catalogSize;
            m_lastFlatpakInstalledSize = installedSize;
            if (catalogMoved || installedMoved)
                schedule(false, false, catalogMoved, installedMoved);
        });
        connect(m_flatpak, &FlatpakManager::inventoryChanged, this,
                [this]() { requestFlathubCatalog(); ensureFlathubMetadata(); });
        connect(m_flatpak, &FlatpakManager::appstreamRefreshed, this,
                [this](bool) { loadFlathubMetadata(); });
    }
    emit flatpakChanged();
    schedule(false, false, true, true);
}

void UnifiedCatalogFeeder::setInstalledRpm(InstalledRpmModel *model)
{
    if (m_installedRpm == model)
        return;
    if (m_installedRpm)
        disconnect(m_installedRpm, nullptr, this, nullptr);
    m_installedRpm = model;
    if (m_installedRpm)
        connect(m_installedRpm, &InstalledRpmModel::changed, this,
                [this]() { schedule(false, false, false, true); });
    emit installedRpmChanged();
    schedule(false, false, false, true);
}

void UnifiedCatalogFeeder::setQaSample(bool value)
{
    if (m_qaSample == value)
        return;
    m_qaSample = value;
    emit qaSampleChanged();
    schedule(true, true, true, true);
}

void UnifiedCatalogFeeder::setQaEmpty(bool value)
{
    if (m_qaEmpty == value)
        return;
    m_qaEmpty = value;
    emit qaEmptyChanged();
    schedule(true, true, true, true);
}

// QA: ağ ve AppStream olmadan ızgara performansını ve görünümü denemek için üretilir.
// Gerçek akışa hiçbir etkisi yoktur; yalnız qaSample açıkken çalışır.
void UnifiedCatalogFeeder::loadQaSample()
{
    struct Seed { const char *id; const char *name; const char *summary; QStringList cats; };
    const QList<Seed> known = {
        {"org.gimp.GIMP", "GIMP", "Görüntü düzenleyici", {"Graphics", "RasterGraphics"}},
        {"org.inkscape.Inkscape", "Inkscape", "Vektör çizim aracı", {"Graphics", "VectorGraphics"}},
        {"org.kde.krita", "Krita", "Dijital resim ve çizim", {"Graphics", "RasterGraphics"}},
        {"org.blender.Blender", "Blender", "3B modelleme ve animasyon", {"Graphics", "3DGraphics"}},
        {"com.obsproject.Studio", "OBS Studio", "Canlı yayın ve ekran kaydı", {"AudioVideo", "Recorder"}},
        {"org.kde.kdenlive", "Kdenlive", "Video kurgu", {"AudioVideo", "AudioVideoEditing"}},
        {"org.audacityteam.Audacity", "Audacity", "Ses kaydı ve düzenleme", {"AudioVideo", "Audio"}},
        {"com.valvesoftware.Steam", "Steam", "Oyun mağazası ve kütüphane", {"Game", "LauncherStore"}},
        {"net.lutris.Lutris", "Lutris", "Oyun kütüphaneni tek yerden yönet", {"Game"}},
        {"org.prismlauncher.PrismLauncher", "Prism Launcher", "Minecraft başlatıcı", {"Game"}},
        {"org.libretro.RetroArch", "RetroArch", "Emülatör arayüzü", {"Game", "Emulator"}},
        {"net.supertuxkart.SuperTuxKart", "SuperTuxKart", "Eğlenceli araba yarışı", {"Game", "ArcadeGame"}},
        {"org.openttd.OpenTTD", "OpenTTD", "Ulaşım simülasyonu", {"Game", "Simulation"}},
        {"com.visualstudio.code", "Visual Studio Code", "Kod düzenleyici", {"Development", "IDE"}},
        {"org.gnome.Builder", "GNOME Builder", "GNOME için IDE", {"Development", "IDE"}},
        {"org.kde.kate", "Kate", "Gelişmiş metin düzenleyici", {"Development", "TextEditor"}},
        {"io.dbeaver.DBeaverCommunity", "DBeaver", "Veritabanı aracı", {"Development", "Database"}},
        {"org.libreoffice.LibreOffice", "LibreOffice", "Ofis paketi", {"Office", "WordProcessor"}},
        {"org.mozilla.firefox", "Firefox", "Hızlı ve özgür web tarayıcı", {"Network", "WebBrowser"}},
        {"org.signal.Signal", "Signal", "Gizli mesajlaşma", {"Network", "InstantMessaging"}},
        {"org.kde.okular", "Okular", "Belge görüntüleyici", {"Office", "Viewer"}},
        {"org.kde.konsole", "Konsole", "Uçbirim", {"System", "TerminalEmulator"}},
        {"org.kde.dolphin", "Dolphin", "Dosya yöneticisi", {"System", "FileManager"}},
        {"org.stellarium.Stellarium", "Stellarium", "Gökyüzü gözlemi", {"Education", "Astronomy"}},
        {"org.kde.kalgebra", "KAlgebra", "Matematik aracı", {"Education", "Math"}},
        {"org.videolan.VLC", "VLC", "Çok biçimli medya oynatıcı", {"AudioVideo", "Player"}}
    };
    QVector<UnifiedEntry> roAsd;
    QVector<UnifiedEntry> fedora;
    QVector<UnifiedEntry> flathub;
    const QStringList roNames = {"Ro-Control", "Ro-Store", "Ro-Gallery", "Ro-Terminal", "Ro-Printer"};
    const QStringList roCats = {"System", "System", "Graphics", "System", "System"};
    for (int i = 0; i < roNames.size(); ++i) {
        UnifiedEntry e;
        e.id = QStringLiteral("org.projectro.") + roNames.at(i).mid(3);
        e.packageName = roNames.at(i).toLower();
        e.name = roNames.at(i);
        e.summary = QStringLiteral("Ro-ASD ile gelen ") + roNames.at(i) + QStringLiteral(" uygulaması");
        e.version = QStringLiteral("1.%1.0").arg(i + 1);
        e.categories = {roCats.at(i)};
        e.featured = i < 3;
        e.priority = i;
        e.iconUrl = QStringLiteral("image://rostore-theme/preferences-system");
        roAsd.append(e);
    }
    int n = 0;
    for (const Seed &seed : known) {
        UnifiedEntry e;
        e.id = QString::fromLatin1(seed.id);
        e.name = QString::fromUtf8(seed.name);
        e.summary = QString::fromUtf8(seed.summary);
        e.description = QStringLiteral("Örnek açıklama.");
        e.iconUrl = QStringLiteral("image://rostore-theme/") + e.id;
        e.categories = seed.cats;
        e.screenshotCount = n % 3;
        e.date = QStringLiteral("2026-%1-%2").arg(1 + n % 11, 2, 10, QLatin1Char('0'))
                     .arg(1 + n % 27, 2, 10, QLatin1Char('0'));
        e.openSource = true;
        e.packageName = e.name.toLower().remove(QLatin1Char(' '));
        (n % 2 ? fedora : flathub).append(e);
        if (n % 3 == 0) {
            e.openSource = false;
            flathub.append(e);
        }
        ++n;
    }
    const QStringList tokens = {"Game", "Graphics", "Development", "AudioVideo", "Office",
                                "Network", "Education", "System"};
    const QStringList subs = {"ActionGame", "VectorGraphics", "IDE", "Player", "Spreadsheet",
                              "Chat", "Science", "Monitor"};
    for (int i = 0; i < 3000; ++i) {
        UnifiedEntry e;
        e.id = QStringLiteral("org.example.App%1").arg(i);
        e.name = QStringLiteral("Örnek uygulama %1").arg(i);
        e.summary = QStringLiteral("Sahte katalog kaydı, ızgara performansı denemesi için.");
        e.categories = {tokens.at(i % 8), subs.at((i / 3) % 8)};
        e.screenshotCount = i % 4 == 0 ? 1 : 0;
        if (i % 2 == 0)
            e.iconUrl = QStringLiteral("image://rostore-theme/application-x-executable");
        e.openSource = i % 3 != 0;
        e.date = QStringLiteral("2025-%1-10").arg(1 + i % 12, 2, 10, QLatin1Char('0'));
        (i % 5 == 0 ? flathub : fedora).append(e);
    }
    m_target->setSourceEntries(QStringLiteral("roasd"), roAsd);
    m_target->setSourceEntries(QStringLiteral("fedora"), fedora);
    m_target->setSourceEntries(QStringLiteral("flathub"), flathub);
    m_target->setInstalledMarkers({QStringLiteral("ro-store"), QStringLiteral("firefox"),
                                   QStringLiteral("gimp"), QStringLiteral("kate"),
                                   QStringLiteral("konsole"), QStringLiteral("dolphin"),
                                   QStringLiteral("vlc"), QStringLiteral("okular")},
                                  {QStringLiteral("com.valvesoftware.Steam"),
                                   QStringLiteral("org.signal.Signal"),
                                   QStringLiteral("com.obsproject.Studio")});
}

void UnifiedCatalogFeeder::requestFlathubCatalog()
{
    // Katalog boşsa ve Flathub (sistem ya da kullanıcı deposu) açıksa bir kez yükle (salt okunur
    // `flatpak remote-ls`; hiçbir kurulum yapmaz).
    if (m_flathubRequested || !m_flatpak || m_flatpak->loading() || m_flatpak->busy()
        || !m_flatpak->catalog().isEmpty())
        return;
    const QString scope = m_flatpak->flathubScope();
    if (scope.isEmpty())
        return;
    m_flathubRequested = true;
    m_flatpak->loadCatalog(scope, QStringLiteral("flathub"));
}

UnifiedCatalogFeeder::~UnifiedCatalogFeeder()
{
#ifdef RO_STORE_HAS_APPSTREAM
    // Eşzamansız AppStream yüklemesi sürerken yok edilirse çökmesin.
    AppStreamPoolGuard::releasePoolsSafely(this);
#endif
}

void UnifiedCatalogFeeder::ensureFlathubMetadata()
{
    if (!m_flatpak || m_qaSample || m_qaEmpty)
        return;
    const QString scope = m_flatpak->flathubScope();
    if (scope.isEmpty())
        return;
    const QString file = FlatpakManager::appstreamFile(scope);
    const bool stale = file.isEmpty()
        || QFileInfo(file).lastModified().secsTo(QDateTime::currentDateTime()) > 24 * 60 * 60;
    if (stale && !m_appstreamRefreshRequested) {
        m_appstreamRefreshRequested = true;
        m_flatpak->refreshAppstream(scope);   // bitince loadFlathubMetadata
        if (file.isEmpty())
            return;
    }
    if (!file.isEmpty() && file != m_flathubMetaFile)
        loadFlathubMetadata();
}

void UnifiedCatalogFeeder::loadFlathubMetadata()
{
#ifdef RO_STORE_HAS_APPSTREAM
    if (!m_flatpak || m_flathubMetaLoading)
        return;
    const QString file = FlatpakManager::appstreamFile(m_flatpak->flathubScope());
    if (file.isEmpty())
        return;
    m_flathubMetaLoading = true;
    auto *pool = AppStreamPoolGuard::createPool(this);
    pool->setFlags(AppStream::Pool::Flags(AppStream::Pool::FlagLoadFlatpak));
    connect(pool, &AppStream::Pool::loadFinished, this, [this, pool, file](bool success) {
        m_flathubMetaLoading = false;
        if (!success) {
            qWarning() << "FLATHUB APPSTREAM UNAVAILABLE:" << pool->lastError();
            return;
        }
        QHash<QString, FlathubMeta> next;
        for (const auto &component : pool->components()) {
            if (component.kind() != AppStream::Component::KindDesktopApp)
                continue;
            QString id = component.id();
            if (id.endsWith(QStringLiteral(".desktop")))
                id.chop(8);
            FlathubMeta meta;
            meta.name = component.name().trimmed();
            meta.summary = component.summary().simplified();
            meta.description = AppStreamHelpers::appStreamPlainDescription(component);
            meta.developer = component.developer().name().trimmed();
            meta.categories = component.categories();
            meta.screenshotCount = AppStreamHelpers::appStreamScreenshots(component).size();
            meta.iconUrl = AppStreamHelpers::appStreamIconSource(component);
            if (meta.iconUrl.startsWith(QStringLiteral("image://")))
                meta.iconUrl.clear();   // tema simgesi yerine Flathub simgesi
            const QString license = component.projectLicense();
            meta.openSource = !license.isEmpty() && !license.contains(QStringLiteral("LicenseRef-proprietary"));
            next.insert(id, meta);
        }
        qInfo() << "FLATHUB APPSTREAM LOADED:" << next.size();
        if (next.isEmpty())
            return;
        m_flathubMeta = std::move(next);
        m_flathubMetaFile = file;
        schedule(false, false, true, false);
    });
    pool->loadAsync();
#endif
}

void UnifiedCatalogFeeder::schedule(bool roAsd, bool fedora, bool flathub, bool installed)
{
    m_dirtyRoAsd = m_dirtyRoAsd || roAsd;
    m_dirtyFedora = m_dirtyFedora || fedora;
    m_dirtyFlathub = m_dirtyFlathub || flathub;
    m_dirtyInstalled = m_dirtyInstalled || installed;
    m_timer.start();
}

void UnifiedCatalogFeeder::flush()
{
    if (!m_target)
        return;
    if (m_qaEmpty) {
        m_dirtyRoAsd = m_dirtyFedora = m_dirtyFlathub = m_dirtyInstalled = false;
        m_target->setSourceEntries(QStringLiteral("roasd"), {});
        m_target->setSourceEntries(QStringLiteral("fedora"), {});
        m_target->setSourceEntries(QStringLiteral("flathub"), {});
        return;
    }
    if (m_qaSample) {
        m_dirtyRoAsd = m_dirtyFedora = m_dirtyFlathub = m_dirtyInstalled = false;
        loadQaSample();
        return;
    }
    const bool roAsd = std::exchange(m_dirtyRoAsd, false);
    const bool fedora = std::exchange(m_dirtyFedora, false);
    const bool flathub = std::exchange(m_dirtyFlathub, false);
    const bool installed = std::exchange(m_dirtyInstalled, false);
    if (roAsd) syncRoAsd();
    if (fedora) syncFedora();
    if (flathub) syncFlathub();
    if (installed || roAsd || fedora || flathub) syncInstalled();
}

void UnifiedCatalogFeeder::syncRoAsd()
{
    if (!m_roAsd)
        return;
    QVector<UnifiedEntry> entries;
    for (const QVariant &value : m_roAsd->allEntries()) {
        const QVariantMap row = value.toMap();
        UnifiedEntry entry;
        entry.id = row.value(QStringLiteral("id")).toString();
        entry.packageName = row.value(QStringLiteral("packageName")).toString();
        entry.name = row.value(QStringLiteral("name")).toString();
        entry.summary = row.value(QStringLiteral("summary")).toString();
        entry.description = row.value(QStringLiteral("description")).toString();
        entry.developer = row.value(QStringLiteral("developer")).toString();
        entry.version = row.value(QStringLiteral("version")).toString();
        entry.iconUrl = row.value(QStringLiteral("iconUrl")).toString();
        entry.featured = row.value(QStringLiteral("featured")).toBool();
        entry.priority = row.value(QStringLiteral("priority")).toInt();
        // Ro-ASD kataloğunda lisans alanı yok; açık kaynak bilgisi Fedora kaydından gelir.
        const QString category = row.value(QStringLiteral("category")).toString();
        if (!category.isEmpty())
            entry.categories = {category};
        entries.append(entry);
    }
    m_target->setSourceEntries(QStringLiteral("roasd"), entries);
}

void UnifiedCatalogFeeder::syncFedora()
{
    if (!m_fedora)
        return;
    QVector<UnifiedEntry> entries;
    for (const QVariant &value : m_fedora->appStreamEntries()) {
        const QVariantMap row = value.toMap();
        UnifiedEntry entry;
        entry.id = row.value(QStringLiteral("appId")).toString();
        entry.packageName = row.value(QStringLiteral("packageName")).toString();
        entry.name = row.value(QStringLiteral("name")).toString();
        entry.summary = row.value(QStringLiteral("summary")).toString();
        entry.description = row.value(QStringLiteral("description")).toString();
        entry.iconUrl = row.value(QStringLiteral("iconUrl")).toString();
        entry.date = row.value(QStringLiteral("date")).toString();
        entry.categories = row.value(QStringLiteral("categories")).toStringList();
        entry.screenshotCount = row.value(QStringLiteral("screenshotCount")).toInt();
        // Fedora depolarındaki paketler özgür yazılım politikasına tabidir.
        entry.openSource = true;
        entries.append(entry);
    }
    // Aynı uygulamanın alt paketleri arasında seçim deterministik olsun.
    std::sort(entries.begin(), entries.end(), [](const UnifiedEntry &a, const UnifiedEntry &b) {
        return a.packageName < b.packageName;
    });
    m_target->setSourceEntries(QStringLiteral("fedora"), entries);
}

void UnifiedCatalogFeeder::syncFlathub()
{
    if (!m_flatpak)
        return;
    QVector<UnifiedEntry> entries;
    for (const QVariant &value : m_flatpak->catalog()) {
        const QVariantMap row = value.toMap();
        if (row.value(QStringLiteral("origin")).toString() != QLatin1String("flathub"))
            continue;
        UnifiedEntry entry;
        entry.id = row.value(QStringLiteral("id")).toString();
        entry.name = row.value(QStringLiteral("name")).toString();
        entry.version = row.value(QStringLiteral("version")).toString();
        entry.iconUrl = flathubIconUrl(entry.id);
        // remote-ls kategori, özet ve lisans vermez: Flathub AppStream verisinden doldurulur.
        const auto meta = m_flathubMeta.constFind(entry.id);
        if (meta != m_flathubMeta.cend()) {
            if (!meta->name.isEmpty())
                entry.name = meta->name;
            entry.summary = meta->summary;
            entry.description = meta->description;
            entry.developer = meta->developer;
            entry.categories = meta->categories;
            entry.screenshotCount = meta->screenshotCount;
            entry.openSource = meta->openSource;
            if (!meta->iconUrl.isEmpty())
                entry.iconUrl = meta->iconUrl;
        }
        entries.append(entry);
    }
    m_target->setSourceEntries(QStringLiteral("flathub"), entries);
}

void UnifiedCatalogFeeder::syncInstalled()
{
    QSet<QString> rpm;
    QSet<QString> ids;
    if (m_installedRpm) {
        for (const QVariant &value : m_installedRpm->packages()) {
            const QVariantMap row = value.toMap();
            if (!row.value(QStringLiteral("isApplication")).toBool())
                continue;
            rpm.insert(row.value(QStringLiteral("name")).toString());
            for (const QString &id : row.value(QStringLiteral("appIds")).toStringList())
                ids.insert(id);   // yalnız RPM kökenli AppStream kimlikleri
        }
    }
    QSet<QString> flatpakIds;
    if (m_flatpak) {
        for (const QVariant &value : m_flatpak->installed())
            flatpakIds.insert(value.toMap().value(QStringLiteral("id")).toString());
    }
    m_target->setInstalledMarkers(rpm, ids, flatpakIds);
}
