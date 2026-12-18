#include "UnifiedCatalogModel.h"

#include <QCollator>
#include <QLocale>
#include <QRegularExpression>
#include <algorithm>

namespace {

struct SubLabel
{
    const char *token;  // küçük harfli freedesktop kategorisi
    const char *label;
};

struct CategoryDef
{
    const char *key;
    const char *name;
    const char *icon;
    QStringList tokens;           // bu kategoriyi seçen freedesktop kategorileri (küçük harf)
    QVector<SubLabel> subs;       // alt kategori etiketleri, öncelik sırasıyla
};

// Gösterim sırası prototipteki gibidir; eşleme önceliği ayrı (aşağıda kuralOrder).
const QVector<CategoryDef> &definitions()
{
    static const QVector<CategoryDef> defs = {
        {"oyun", "Oyun", "applications-games",
         {"game"},
         {{"emulator", "Emülatör"}, {"actiongame", "Aksiyon"}, {"adventuregame", "Macera"},
          {"arcadegame", "Arcade"}, {"boardgame", "Masa oyunu"}, {"blocksgame", "Bloklar"},
          {"cardgame", "Kart"}, {"kidsgame", "Çocuk"}, {"logicgame", "Mantık"},
          {"roleplaying", "Rol yapma"}, {"shooter", "Nişancı"}, {"simulation", "Simülasyon"},
          {"sportsgame", "Spor"}, {"strategygame", "Strateji"}, {"launcherstore", "Oyun mağazası"}}},
        {"tasarim", "Tasarım", "applications-graphics",
         {"graphics", "2dgraphics", "3dgraphics", "vectorgraphics", "rastergraphics",
          "photography", "scanning"},
         {{"vectorgraphics", "Vektör"}, {"rastergraphics", "Raster"}, {"3dgraphics", "3B"},
          {"2dgraphics", "2B"}, {"photography", "Fotoğraf"}, {"scanning", "Tarama"},
          {"ocr", "OCR"}, {"publishing", "Yayıncılık"}, {"viewer", "Görüntüleyici"}}},
        {"gelistirme", "Geliştirme", "applications-development",
         {"development", "ide", "debugger", "webdevelopment", "building", "revisioncontrol",
          "guidesigner", "profiling", "translation"},
         {{"ide", "IDE"}, {"debugger", "Hata ayıklayıcı"}, {"webdevelopment", "Web"},
          {"building", "Derleme"}, {"revisioncontrol", "Sürüm denetimi"},
          {"guidesigner", "Arayüz tasarımı"}, {"translation", "Çeviri"},
          {"profiling", "Profil çıkarma"}, {"database", "Veritabanı"},
          {"texteditor", "Metin düzenleyici"}, {"projectmanagement", "Proje yönetimi"}}},
        {"sistem", "Sistem araçları", "applications-system",
         {"system", "utility", "settings", "monitor", "filemanager", "terminalemulator",
          "packagemanager", "security", "archiving", "compression", "filesystem",
          "hardwaresettings", "desktopsettings", "accessibility", "printing"},
         {{"filemanager", "Dosya yöneticisi"}, {"terminalemulator", "Uçbirim"},
          {"monitor", "İzleme"}, {"packagemanager", "Paket yönetimi"}, {"security", "Güvenlik"},
          {"archiving", "Arşiv"}, {"compression", "Sıkıştırma"}, {"filesystem", "Dosya sistemi"},
          {"hardwaresettings", "Donanım"}, {"desktopsettings", "Masaüstü"},
          {"printing", "Yazdırma"}, {"accessibility", "Erişilebilirlik"},
          {"settings", "Ayarlar"}, {"emulator", "Emülatör"}}},
        {"ofis", "Ofis", "applications-office",
         {"office", "wordprocessor", "spreadsheet", "presentation", "calendar", "finance",
          "contactmanagement", "projectmanagement", "dictionary", "chart", "flowchart"},
         {{"wordprocessor", "Kelime işlemci"}, {"spreadsheet", "Hesap tablosu"},
          {"presentation", "Sunum"}, {"calendar", "Takvim"}, {"contactmanagement", "Kişiler"},
          {"email", "E-posta"}, {"finance", "Finans"}, {"projectmanagement", "Proje"},
          {"dictionary", "Sözlük"}, {"database", "Veritabanı"}, {"chart", "Grafik"},
          {"flowchart", "Akış şeması"}, {"viewer", "Görüntüleyici"}}},
        {"internet", "İnternet", "applications-internet",
         {"network", "webbrowser", "chat", "instantmessaging", "email", "ircclient",
          "filetransfer", "p2p", "remoteaccess", "videoconference", "news", "feed", "telephony"},
         {{"webbrowser", "Tarayıcı"}, {"email", "E-posta"}, {"instantmessaging", "Mesajlaşma"},
          {"chat", "Sohbet"}, {"ircclient", "IRC"}, {"videoconference", "Görüntülü görüşme"},
          {"filetransfer", "Dosya aktarımı"}, {"p2p", "P2P"}, {"remoteaccess", "Uzak erişim"},
          {"news", "Haber"}, {"feed", "Haber akışı"}, {"telephony", "Telefon"}}},
        {"medya", "Multimedya", "applications-multimedia",
         {"audiovideo", "audio", "video", "music", "player", "audiovideoediting", "midi",
          "mixer", "sequencer", "tuner", "tv", "discburning", "recorder"},
         {{"audiovideoediting", "Kurgu"}, {"recorder", "Kayıt"}, {"player", "Oynatıcı"},
          {"midi", "MIDI"}, {"mixer", "Karıştırıcı"}, {"sequencer", "Dizici"},
          {"tuner", "Radyo ve TV"}, {"tv", "Radyo ve TV"}, {"discburning", "Disk yazma"},
          {"music", "Müzik"}, {"video", "Video"}, {"audio", "Ses"}}},
        {"egitim", "Eğitim ve bilim", "applications-education",
         {"education", "science", "math", "astronomy", "physics", "chemistry", "biology",
          "geography", "geology", "languages", "literature", "history", "computerscience",
          "numericalanalysis", "electronics", "datavisualization", "robotics", "art",
          "medicalsoftware", "parallelcomputing", "artificialintelligence"},
         {{"astronomy", "Astronomi"}, {"math", "Matematik"}, {"physics", "Fizik"},
          {"chemistry", "Kimya"}, {"biology", "Biyoloji"}, {"geography", "Coğrafya"},
          {"geology", "Jeoloji"}, {"languages", "Diller"}, {"literature", "Edebiyat"},
          {"history", "Tarih"}, {"computerscience", "Bilgisayar bilimi"},
          {"electronics", "Elektronik"}, {"datavisualization", "Veri görselleştirme"},
          {"robotics", "Robotik"}, {"medicalsoftware", "Tıp"}, {"art", "Sanat"},
          {"science", "Bilim"}}}
    };
    return defs;
}

// Eşleme önceliği: oyun, geliştirme, tasarım, medya, ofis, internet, eğitim, sistem.
const QStringList &ruleOrder()
{
    static const QStringList order = {
        QStringLiteral("oyun"), QStringLiteral("gelistirme"), QStringLiteral("tasarim"),
        QStringLiteral("medya"), QStringLiteral("ofis"), QStringLiteral("internet"),
        QStringLiteral("egitim"), QStringLiteral("sistem")
    };
    return order;
}

const CategoryDef *definitionFor(const QString &key)
{
    for (const CategoryDef &def : definitions())
        if (key == QLatin1String(def.key))
            return &def;
    return nullptr;
}

// Ro-ASD kataloğu kategoriyi hazır bir dizgi olarak verebilir (Türkçe ad ya da anahtar).
QString directKey(const QString &lowered)
{
    static const QHash<QString, QString> synonyms = {
        {QStringLiteral("oyun"), QStringLiteral("oyun")},
        {QStringLiteral("oyunlar"), QStringLiteral("oyun")},
        {QStringLiteral("tasarim"), QStringLiteral("tasarim")},
        {QStringLiteral("tasarım"), QStringLiteral("tasarim")},
        {QStringLiteral("gelistirme"), QStringLiteral("gelistirme")},
        {QStringLiteral("geliştirme"), QStringLiteral("gelistirme")},
        {QStringLiteral("medya"), QStringLiteral("medya")},
        {QStringLiteral("multimedya"), QStringLiteral("medya")},
        {QStringLiteral("ofis"), QStringLiteral("ofis")},
        {QStringLiteral("internet"), QStringLiteral("internet")},
        {QStringLiteral("egitim"), QStringLiteral("egitim")},
        {QStringLiteral("eğitim"), QStringLiteral("egitim")},
        {QStringLiteral("eğitim ve bilim"), QStringLiteral("egitim")},
        {QStringLiteral("eğitim & bilim"), QStringLiteral("egitim")},
        {QStringLiteral("sistem"), QStringLiteral("sistem")},
        {QStringLiteral("sistem araçları"), QStringLiteral("sistem")},
        {QStringLiteral("araçlar"), QStringLiteral("sistem")}
    };
    return synonyms.value(lowered);
}

QStringList splitTokens(const QStringList &raw)
{
    QStringList out;
    for (const QString &item : raw) {
        const auto parts = item.split(QRegularExpression(QStringLiteral("[;,/]")),
                                      Qt::SkipEmptyParts);
        for (const QString &part : parts) {
            const QString token = part.trimmed().toLower();
            if (!token.isEmpty())
                out.append(token);
        }
    }
    return out;
}

QString subLabelFor(const CategoryDef &def, const QStringList &tokens)
{
    for (const SubLabel &sub : def.subs)
        if (tokens.contains(QLatin1String(sub.token)))
            return QString::fromUtf8(sub.label);
    return {};
}

QCollator &turkishCollator()
{
    static QCollator collator = [] {
        QCollator c(QLocale(QLocale::Turkish, QLocale::Turkey));
        c.setCaseSensitivity(Qt::CaseInsensitive);
        return c;
    }();
    return collator;
}

} // namespace

// Yalnız Flathub'da bulunan uygulama: ana katalogda (Ro-ASD + Fedora) gösterilmez, yalnız
// Flathub bölümünde. Hem RPM hem Flathub'da olan uygulama tek kayıttır ve RPM'i öndedir.
static bool flathubOnly(const QStringList &sources)
{
    return sources.size() == 1 && sources.first() == QLatin1String("flathub");
}

QString UnifiedCatalogModel::mapCategory(const QStringList &rawTokens, QString *subcategory)
{
    if (subcategory)
        subcategory->clear();
    const QStringList tokens = splitTokens(rawTokens);
    QString key;
    for (const QString &token : tokens) {
        key = directKey(token);
        if (!key.isEmpty())
            break;
    }
    if (key.isEmpty()) {
        for (const QString &candidate : ruleOrder()) {
            const CategoryDef *def = definitionFor(candidate);
            for (const QString &token : tokens) {
                if (def->tokens.contains(token)) {
                    key = candidate;
                    break;
                }
            }
            if (!key.isEmpty())
                break;
        }
    }
    if (key.isEmpty())
        return {};
    if (subcategory)
        *subcategory = subLabelFor(*definitionFor(key), tokens);
    return key;
}

QStringList UnifiedCatalogModel::categoryKeys()
{
    QStringList keys;
    for (const CategoryDef &def : definitions())
        keys.append(QString::fromLatin1(def.key));
    return keys;
}

QString UnifiedCatalogModel::categoryName(const QString &key)
{
    const CategoryDef *def = definitionFor(key);
    return def ? QString::fromUtf8(def->name) : QString();
}

QString UnifiedCatalogModel::categoryIcon(const QString &key)
{
    const CategoryDef *def = definitionFor(key);
    return def ? QString::fromLatin1(def->icon) : QString();
}

QString UnifiedCatalogModel::normalizedId(const QString &id)
{
    QString out = id.trimmed().toLower();
    if (out.endsWith(QLatin1String(".desktop")))
        out.chop(8);
    return out;
}

UnifiedCatalogModel::UnifiedCatalogModel(QObject *parent)
    : QAbstractListModel(parent)
{
}

int UnifiedCatalogModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : m_view.size();
}

QVariant UnifiedCatalogModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= m_view.size())
        return {};
    const App &app = m_all.at(m_view.at(index.row()));
    switch (role) {
    case UidRole: return app.uid;
    case AppIdRole: return app.id;
    case NameRole: return app.name;
    case SummaryRole: return app.summary;
    case CategoryKeyRole: return app.category;
    case CategoryNameRole: return categoryName(app.category);
    case SubcategoryRole: return app.subcategory;
    case SourcesRole: return app.sources;
    case PrimarySourceRole: return app.sources.value(0);
    case InstalledRole: return app.installed;
    case OpenSourceRole: return app.openSource;
    case IconUrlRole: return app.iconUrl;
    case VersionRole: return app.version;
    case DateRole: return app.date;
    case DeveloperRole: return app.developer;
    default: return {};
    }
}

QHash<int, QByteArray> UnifiedCatalogModel::roleNames() const
{
    return {
        {UidRole, "uid"},
        {AppIdRole, "appId"},
        {NameRole, "name"},
        {SummaryRole, "summary"},
        {CategoryKeyRole, "categoryKey"},
        {CategoryNameRole, "categoryName"},
        {SubcategoryRole, "subcategory"},
        {SourcesRole, "sources"},
        {PrimarySourceRole, "primarySource"},
        {InstalledRole, "installed"},
        {OpenSourceRole, "openSource"},
        {IconUrlRole, "iconUrl"},
        {VersionRole, "version"},
        {DateRole, "date"},
        {DeveloperRole, "developer"}
    };
}

void UnifiedCatalogModel::setCategory(const QString &key)
{
    if (m_category == key)
        return;
    m_category = key;
    emit categoryChanged();
    applyView();
}

void UnifiedCatalogModel::setSubcategory(const QString &label)
{
    if (m_subcategory == label)
        return;
    m_subcategory = label;
    emit subcategoryChanged();
    applyView();
}

void UnifiedCatalogModel::setSourceFilter(const QString &source)
{
    if (m_source == source)
        return;
    const bool sectionChanged = (m_source == QLatin1String("flathub")) != (source == QLatin1String("flathub"));
    m_source = source;
    emit sourceFilterChanged();
    if (sectionChanged)
        emit categoriesChanged();
    applyView();
}

void UnifiedCatalogModel::setOpenSourceOnly(bool value)
{
    if (m_openSourceOnly == value)
        return;
    m_openSourceOnly = value;
    emit openSourceOnlyChanged();
    applyView();
}

void UnifiedCatalogModel::setHideInstalled(bool value)
{
    if (m_hideInstalled == value)
        return;
    m_hideInstalled = value;
    emit hideInstalledChanged();
    applyView();
}

void UnifiedCatalogModel::setSearchText(const QString &text)
{
    const QString trimmed = text.trimmed();
    if (m_search == trimmed)
        return;
    m_search = trimmed;
    emit searchTextChanged();
    applyView();
}

void UnifiedCatalogModel::setSortMode(const QString &mode)
{
    const QString value = (mode == QLatin1String("recent") || mode == QLatin1String("az"))
        ? mode : QStringLiteral("recommended");
    if (m_sort == value)
        return;
    m_sort = value;
    emit sortModeChanged();
    applyView();
}

void UnifiedCatalogModel::setSourceEntries(const QString &source,
                                           const QVector<UnifiedEntry> &entries)
{
    QVector<UnifiedEntry> copy = entries;
    for (UnifiedEntry &entry : copy)
        entry.source = source;
    m_entries.insert(source, copy);
    rebuild();
}

void UnifiedCatalogModel::setInstalledMarkers(const QSet<QString> &rpmPackages,
                                              const QSet<QString> &appIds)
{
    setInstalledMarkers(rpmPackages, appIds, appIds);
}

void UnifiedCatalogModel::setInstalledMarkers(const QSet<QString> &rpmPackages,
                                              const QSet<QString> &appIds,
                                              const QSet<QString> &flatpakIds)
{
    QSet<QString> flatpak;
    for (const QString &id : flatpakIds)
        flatpak.insert(normalizedId(id));
    QSet<QString> rpm;
    for (const QString &name : rpmPackages)
        rpm.insert(name.toLower());
    QSet<QString> ids;
    for (const QString &id : appIds)
        ids.insert(normalizedId(id));
    if (rpm == m_installedRpm && ids == m_installedIds && flatpak == m_installedFlatpak)
        return;
    m_installedRpm = rpm;
    m_installedIds = ids;
    m_installedFlatpak = flatpak;
    refreshInstalledFlags();
}

void UnifiedCatalogModel::rebuild()
{
    // Aynı uygulama: aynı kimlik ya da aynı RPM paket adı. Kaynak işleme sırası
    // sabittir (Ro-ASD > Fedora > Flathub), böylece alanlar öngörülebilir birleşir.
    static const QStringList order = {
        QStringLiteral("roasd"), QStringLiteral("fedora"), QStringLiteral("flathub")
    };
    QStringList sourceOrder = order;
    for (auto it = m_entries.cbegin(); it != m_entries.cend(); ++it)
        if (!sourceOrder.contains(it.key()))
            sourceOrder.append(it.key());

    QVector<App> merged;
    QVector<QStringList> tokens;
    QHash<QString, int> byKey;

    for (const QString &source : std::as_const(sourceOrder)) {
        const auto list = m_entries.value(source);
        for (const UnifiedEntry &entry : list) {
            if (entry.name.trimmed().isEmpty())
                continue;
            const QString idKey = normalizedId(entry.id);
            const QString pkgKey = entry.packageName.isEmpty()
                ? QString() : QStringLiteral("pkg:") + entry.packageName.toLower();
            int index = -1;
            if (!idKey.isEmpty() && byKey.contains(idKey))
                index = byKey.value(idKey);
            else if (!pkgKey.isEmpty() && byKey.contains(pkgKey))
                index = byKey.value(pkgKey);

            if (index < 0) {
                App app;
                app.uid = !idKey.isEmpty() ? idKey : (!pkgKey.isEmpty() ? pkgKey
                          : QStringLiteral("name:") + entry.name.toLower());
                index = merged.size();
                merged.append(app);
                tokens.append(QStringList());
            }
            if (!idKey.isEmpty())
                byKey.insert(idKey, index);
            if (!pkgKey.isEmpty())
                byKey.insert(pkgKey, index);

            App &app = merged[index];
            auto fill = [](QString &target, const QString &value) {
                if (target.isEmpty() && !value.trimmed().isEmpty())
                    target = value.trimmed();
            };
            fill(app.id, entry.id);
            fill(app.name, entry.name);
            fill(app.summary, entry.summary);
            fill(app.description, entry.description);
            fill(app.developer, entry.developer);
            fill(app.iconUrl, entry.iconUrl);
            fill(app.version, entry.version);
            if (source == QLatin1String("roasd"))
                fill(app.roVersion, entry.version);
            else if (source == QLatin1String("fedora"))
                fill(app.rpmVersion, entry.version);
            else if (source == QLatin1String("flathub"))
                fill(app.flatpakVersion, entry.version);
            if (entry.date > app.date)
                app.date = entry.date;
            if (!app.sources.contains(source))
                app.sources.append(source);
            if (source == QLatin1String("roasd"))
                fill(app.roPackage, entry.packageName);
            else if (source == QLatin1String("fedora"))
                fill(app.rpmPackage, entry.packageName);
            else if (source == QLatin1String("flathub"))
                fill(app.flatpakId, entry.id);
            app.openSource = app.openSource || entry.openSource;
            app.featured = app.featured || entry.featured;
            app.priority = std::min(app.priority, entry.priority);
            app.screenshots = std::max(app.screenshots, entry.screenshotCount);
            for (const QString &token : entry.categories)
                if (!tokens[index].contains(token))
                    tokens[index].append(token);
        }
    }

    m_categoryCounts.clear();
    m_subCounts.clear();
    m_flathubCategoryCounts.clear();
    m_flathubSubCounts.clear();
    m_mainCount = 0;
    m_flathubCount = 0;
    QHash<QString, int> perSource;
    for (int i = 0; i < merged.size(); ++i) {
        App &app = merged[i];
        app.category = mapCategory(tokens.at(i), &app.subcategory);
        app.score = (app.screenshots > 0 ? 4 : 0) + (app.iconUrl.isEmpty() ? 0 : 2)
                  + (app.description.isEmpty() ? 0 : 1) + (app.developer.isEmpty() ? 0 : 1);
        app.nameKey = app.name.toLower();
        app.searchBlob = (app.name + QLatin1Char('\n') + app.summary + QLatin1Char('\n')
                          + app.developer + QLatin1Char('\n') + app.roPackage + QLatin1Char('\n')
                          + app.rpmPackage + QLatin1Char('\n') + app.id).toLower();
        const bool inMain = !flathubOnly(app.sources);
        const bool inFlathub = app.sources.contains(QLatin1String("flathub"));
        m_mainCount += inMain ? 1 : 0;
        m_flathubCount += inFlathub ? 1 : 0;
        if (!app.category.isEmpty()) {
            if (inMain) {
                ++m_categoryCounts[app.category];
                if (!app.subcategory.isEmpty())
                    ++m_subCounts[app.category][app.subcategory];
            }
            if (inFlathub) {
                ++m_flathubCategoryCounts[app.category];
                if (!app.subcategory.isEmpty())
                    ++m_flathubSubCounts[app.category][app.subcategory];
            }
        }
        for (const QString &source : std::as_const(app.sources))
            ++perSource[source];
    }
    m_all = merged;

    m_categoryList.clear();
    for (const CategoryDef &def : definitions()) {
        const QString key = QString::fromLatin1(def.key);
        m_categoryList.append(QVariantMap{
            {QStringLiteral("key"), key},
            {QStringLiteral("name"), QString::fromUtf8(def.name)},
            {QStringLiteral("icon"), QString::fromLatin1(def.icon)},
            {QStringLiteral("count"), m_categoryCounts.value(key)}
        });
    }
    m_sourceCounts.clear();
    for (const QString &source : std::as_const(sourceOrder))
        m_sourceCounts.insert(source, perSource.value(source));

    // Kurulu bayrakları birleşik liste hazır olunca hesaplanır; görünüm tek sıfırlamayla.
    for (App &app : m_all) {
        applySourceInstalled(app);
        app.installed = isInstalled(app);
    }
    emit catalogChanged();
    emit categoriesChanged();
    applyView();
}

// Kurulu durumunu kaynak başına hesaplar (kaynaklar arası birleşmez).
void UnifiedCatalogModel::applySourceInstalled(App &app) const
{
    // RPM kaynakları: paket adı ya da kurulu RPM'in AppStream kimliği (m_installedIds).
    const bool idInstalled = !app.id.isEmpty() && m_installedIds.contains(normalizedId(app.id));
    app.roInstalled = !app.roPackage.isEmpty()
        && (m_installedRpm.contains(app.roPackage.toLower()) || idInstalled);
    app.rpmInstalled = !app.rpmPackage.isEmpty()
        && (m_installedRpm.contains(app.rpmPackage.toLower()) || idInstalled);
    app.flatpakInstalled = !app.flatpakId.isEmpty()
        && m_installedFlatpak.contains(normalizedId(app.flatpakId));
}

bool UnifiedCatalogModel::isInstalled(const App &app) const
{
    // Genel "kurulu" bayrağı: herhangi bir kaynakta kurulu (yalnız bilgi amaçlı;
    // düğme ve karar için installedBySource kullanılır).
    return app.roInstalled || app.rpmInstalled || app.flatpakInstalled;
}

void UnifiedCatalogModel::refreshInstalledFlags()
{
    bool changed = false;
    for (App &app : m_all) {
        const bool ro = app.roInstalled, rpm = app.rpmInstalled, fp = app.flatpakInstalled;
        applySourceInstalled(app);
        if (ro != app.roInstalled || rpm != app.rpmInstalled || fp != app.flatpakInstalled)
            changed = true;
        const bool now = isInstalled(app);
        if (now != app.installed) {
            app.installed = now;
            changed = true;
        }
    }
    if (!changed)
        return;
    emit catalogChanged();
    if (m_hideInstalled) {
        applyView();
    } else if (!m_view.isEmpty()) {
        emit dataChanged(index(0), index(m_view.size() - 1), {InstalledRole});
    }
}

QVariantList UnifiedCatalogModel::categoryList() const
{
    const bool flathub = flathubSection();
    QVariantList list;
    for (const QVariant &value : m_categoryList) {
        QVariantMap row = value.toMap();
        const QString key = row.value(QStringLiteral("key")).toString();
        row.insert(QStringLiteral("count"),
                   flathub ? m_flathubCategoryCounts.value(key) : m_categoryCounts.value(key));
        list.append(row);
    }
    return list;
}

bool UnifiedCatalogModel::matches(const App &app) const
{
    if (flathubSection() ? !app.sources.contains(QLatin1String("flathub")) : flathubOnly(app.sources))
        return false;
    const bool searching = !m_search.isEmpty();
    if (!searching && !m_category.isEmpty() && app.category != m_category)
        return false;
    if (!m_subcategory.isEmpty() && app.subcategory != m_subcategory)
        return false;
    if (!m_source.isEmpty() && !app.sources.contains(m_source))
        return false;
    if (m_openSourceOnly && !app.openSource)
        return false;
    if (m_hideInstalled && app.installed)
        return false;
    if (searching && !app.searchBlob.contains(m_search, Qt::CaseInsensitive))
        return false;
    return true;
}

void UnifiedCatalogModel::applyView()
{
    QVector<int> next;
    next.reserve(m_all.size());
    int flathubMatches = 0;
    const bool countFlathub = !m_search.isEmpty() && !flathubSection();
    for (int i = 0; i < m_all.size(); ++i) {
        const App &app = m_all.at(i);
        if (matches(app))
            next.append(i);
        else if (countFlathub && flathubOnly(app.sources)
                 && app.searchBlob.contains(m_search, Qt::CaseInsensitive)
                 && (!m_openSourceOnly || app.openSource) && (!m_hideInstalled || !app.installed))
            ++flathubMatches;
    }

    QCollator &collator = turkishCollator();
    const auto byName = [&](int a, int b) {
        return collator.compare(m_all.at(a).name, m_all.at(b).name) < 0;
    };
    if (!m_search.isEmpty()) {
        const QString needle = m_search.toLower();
        // Sıra: Ro-ASD kaynağı, kurulu, birden çok kaynakta bulunan (Fedora + Flathub: yaygın
        // uygulama; Türkçe adı aranan sözcüğü içermese de kimliği içerir), tam ad eşleşmesi,
        // adın başında eşleşme, sonra zengin üst veri.
        std::stable_sort(next.begin(), next.end(), [&](int a, int b) {
            const App &x = m_all.at(a);
            const App &y = m_all.at(b);
            const bool xr = x.sources.contains(QLatin1String("roasd"));
            const bool yr = y.sources.contains(QLatin1String("roasd"));
            if (xr != yr)
                return xr;
            if (x.installed != y.installed)
                return x.installed;
            if (x.sources.size() != y.sources.size())
                return x.sources.size() > y.sources.size();
            const bool xe = x.nameKey == needle;
            const bool ye = y.nameKey == needle;
            if (xe != ye)
                return xe;
            const bool xs = x.nameKey.startsWith(needle);
            const bool ys = y.nameKey.startsWith(needle);
            if (xs != ys)
                return xs;
            if (x.score != y.score)
                return x.score > y.score;
            return byName(a, b);
        });
    } else if (m_sort == QLatin1String("az")) {
        std::stable_sort(next.begin(), next.end(), byName);
    } else if (m_sort == QLatin1String("recent")) {
        std::stable_sort(next.begin(), next.end(), [&](int a, int b) {
            const App &x = m_all.at(a);
            const App &y = m_all.at(b);
            if (x.date != y.date)
                return x.date > y.date;
            if (x.score != y.score)
                return x.score > y.score;
            return byName(a, b);
        });
    } else {
        std::stable_sort(next.begin(), next.end(), [&](int a, int b) {
            const App &x = m_all.at(a);
            const App &y = m_all.at(b);
            if (x.score != y.score)
                return x.score > y.score;
            return byName(a, b);
        });
    }

    beginResetModel();
    m_view = next;
    endResetModel();
    if (m_lastCount != m_view.size() || m_flathubMatchCount != flathubMatches) {
        m_lastCount = m_view.size();
        m_flathubMatchCount = flathubMatches;
        emit countChanged();
    }
}

QVariantMap UnifiedCatalogModel::toMap(const App &app) const
{
    return {
        {QStringLiteral("uid"), app.uid},
        {QStringLiteral("appId"), app.id},
        {QStringLiteral("name"), app.name},
        {QStringLiteral("summary"), app.summary},
        {QStringLiteral("description"), app.description},
        {QStringLiteral("developer"), app.developer},
        {QStringLiteral("categoryKey"), app.category},
        {QStringLiteral("categoryName"), categoryName(app.category)},
        {QStringLiteral("subcategory"), app.subcategory},
        {QStringLiteral("sources"), app.sources},
        {QStringLiteral("primarySource"), app.sources.value(0)},
        {QStringLiteral("installed"), app.installed},
        {QStringLiteral("openSource"), app.openSource},
        {QStringLiteral("iconUrl"), app.iconUrl},
        {QStringLiteral("version"), app.version},
        // Kaynak başına sürüm ve kurulu durumu (anahtarlar: roasd, fedora, flathub).
        {QStringLiteral("versions"), QVariantMap{
            {QStringLiteral("roasd"), app.roVersion},
            {QStringLiteral("fedora"), app.rpmVersion},
            {QStringLiteral("flathub"), app.flatpakVersion}}},
        {QStringLiteral("installedBySource"), QVariantMap{
            {QStringLiteral("roasd"), app.roInstalled},
            {QStringLiteral("fedora"), app.rpmInstalled},
            {QStringLiteral("flathub"), app.flatpakInstalled}}},
        {QStringLiteral("date"), app.date},
        {QStringLiteral("featured"), app.featured},
        {QStringLiteral("roPackage"), app.roPackage},
        {QStringLiteral("rpmPackage"), app.rpmPackage},
        {QStringLiteral("flatpakId"), app.flatpakId}
    };
}

QVariantList UnifiedCatalogModel::pick(const QVector<int> &indexes, int limit) const
{
    QVariantList out;
    for (int i : indexes) {
        if (out.size() >= limit)
            break;
        out.append(toMap(m_all.at(i)));
    }
    return out;
}

QVariantMap UnifiedCatalogModel::get(int row) const
{
    if (row < 0 || row >= m_view.size())
        return {};
    return toMap(m_all.at(m_view.at(row)));
}

int UnifiedCatalogModel::categoryCount(const QString &category) const
{
    if (category.isEmpty())
        return flathubSection() ? m_flathubCount : m_mainCount;
    return (flathubSection() ? m_flathubCategoryCounts : m_categoryCounts).value(category);
}

QVariantList UnifiedCatalogModel::subcategories(const QString &category, int limit) const
{
    const auto counts = (flathubSection() ? m_flathubSubCounts : m_subCounts).value(category);
    QVector<QPair<QString, int>> rows;
    for (auto it = counts.cbegin(); it != counts.cend(); ++it)
        rows.append(qMakePair(it.key(), it.value()));
    std::sort(rows.begin(), rows.end(), [](const auto &a, const auto &b) {
        return a.second != b.second ? a.second > b.second
                                    : QString::localeAwareCompare(a.first, b.first) < 0;
    });
    QVariantList out;
    for (const auto &row : std::as_const(rows)) {
        if (out.size() >= limit)
            break;
        out.append(QVariantMap{{QStringLiteral("label"), row.first},
                               {QStringLiteral("count"), row.second}});
    }
    return out;
}

QStringList UnifiedCatalogModel::sampleIcons(const QString &category, int limit) const
{
    QVector<int> rows;
    const bool flathub = flathubSection();
    for (int i = 0; i < m_all.size(); ++i) {
        const App &app = m_all.at(i);
        if (app.category != category || app.iconUrl.isEmpty())
            continue;
        if (flathub ? !app.sources.contains(QLatin1String("flathub")) : flathubOnly(app.sources))
            continue;
        rows.append(i);
    }
    std::stable_sort(rows.begin(), rows.end(), [&](int a, int b) {
        if (m_all.at(a).score != m_all.at(b).score)
            return m_all.at(a).score > m_all.at(b).score;
        return m_all.at(a).nameKey < m_all.at(b).nameKey;
    });
    QStringList out;
    for (int i : std::as_const(rows)) {
        if (out.size() >= limit)
            break;
        out.append(m_all.at(i).iconUrl);
    }
    return out;
}

QVariantList UnifiedCatalogModel::byIds(const QStringList &ids) const
{
    QHash<QString, int> index;
    for (int i = 0; i < m_all.size(); ++i) {
        index.insert(normalizedId(m_all.at(i).id), i);
        if (!m_all.at(i).flatpakId.isEmpty())
            index.insert(normalizedId(m_all.at(i).flatpakId), i);
    }
    QVariantList out;
    for (const QString &id : ids) {
        const auto it = index.constFind(normalizedId(id));
        if (it != index.cend())
            out.append(toMap(m_all.at(it.value())));
    }
    return out;
}

QVariantMap UnifiedCatalogModel::byPackage(const QString &packageName) const
{
    const QString name = packageName.trimmed();
    if (name.isEmpty())
        return {};
    for (const auto &entry : m_all) {
        if (entry.rpmPackage == name || entry.roPackage == name)
            return toMap(entry);
    }
    return {};
}

QVariantList UnifiedCatalogModel::recent(int limit) const
{
    QVector<int> rows;
    for (int i = 0; i < m_all.size(); ++i)
        if (!m_all.at(i).date.isEmpty() && !m_all.at(i).iconUrl.isEmpty()
            && !flathubOnly(m_all.at(i).sources))
            rows.append(i);
    std::stable_sort(rows.begin(), rows.end(), [&](int a, int b) {
        if (m_all.at(a).date != m_all.at(b).date)
            return m_all.at(a).date > m_all.at(b).date;
        if (m_all.at(a).score != m_all.at(b).score)
            return m_all.at(a).score > m_all.at(b).score;
        return m_all.at(a).nameKey < m_all.at(b).nameKey;
    });
    return pick(rows, limit);
}

QVariantList UnifiedCatalogModel::roAsdFeatured(int limit) const
{
    QVector<int> rows;
    for (int i = 0; i < m_all.size(); ++i)
        if (m_all.at(i).sources.contains(QStringLiteral("roasd")))
            rows.append(i);
    // Öne çıkarılanlar önce, sonra katalog önceliği (küçük = önde).
    std::stable_sort(rows.begin(), rows.end(), [&](int a, int b) {
        if (m_all.at(a).featured != m_all.at(b).featured)
            return m_all.at(a).featured;
        if (m_all.at(a).priority != m_all.at(b).priority)
            return m_all.at(a).priority < m_all.at(b).priority;
        return m_all.at(a).nameKey < m_all.at(b).nameKey;
    });
    return pick(rows, limit);
}

QVariantList UnifiedCatalogModel::recommendations(const QString &category, int limit) const
{
    QVector<int> rows;
    for (int i = 0; i < m_all.size(); ++i) {
        const App &app = m_all.at(i);
        if (app.installed || app.iconUrl.isEmpty() || flathubOnly(app.sources))
            continue;
        if (!category.isEmpty() && app.category != category)
            continue;
        rows.append(i);
    }
    std::stable_sort(rows.begin(), rows.end(), [&](int a, int b) {
        if (m_all.at(a).score != m_all.at(b).score)
            return m_all.at(a).score > m_all.at(b).score;
        return m_all.at(a).nameKey < m_all.at(b).nameKey;
    });
    return pick(rows, limit);
}

QVariantList UnifiedCatalogModel::topInstalledCategories(int limit) const
{
    QHash<QString, int> counts;
    for (const App &app : m_all)
        if (app.installed && !app.category.isEmpty())
            ++counts[app.category];
    QVector<QPair<QString, int>> rows;
    for (auto it = counts.cbegin(); it != counts.cend(); ++it)
        rows.append(qMakePair(it.key(), it.value()));
    std::sort(rows.begin(), rows.end(), [](const auto &a, const auto &b) {
        if (a.second != b.second)
            return a.second > b.second;
        return categoryKeys().indexOf(a.first) < categoryKeys().indexOf(b.first);
    });
    QVariantList out;
    for (const auto &row : std::as_const(rows)) {
        if (out.size() >= limit)
            break;
        out.append(QVariantMap{{QStringLiteral("key"), row.first},
                               {QStringLiteral("name"), categoryName(row.first)},
                               {QStringLiteral("icon"), categoryIcon(row.first)},
                               {QStringLiteral("count"), row.second}});
    }
    return out;
}

int UnifiedCatalogModel::installedCount() const
{
    int n = 0;
    for (const App &app : m_all)
        if (app.installed)
            ++n;
    return n;
}

QVariantList UnifiedCatalogModel::installedApps(int limit) const
{
    QVector<int> rows;
    for (int i = 0; i < m_all.size(); ++i)
        if (m_all.at(i).installed)
            rows.append(i);
    QCollator &collator = turkishCollator();
    std::stable_sort(rows.begin(), rows.end(), [&](int a, int b) {
        return collator.compare(m_all.at(a).name, m_all.at(b).name) < 0;
    });
    return pick(rows, limit);
}
