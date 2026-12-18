import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import RoStore 1.0
import "pages"
import "components"

ApplicationWindow {
    id: root

    // Qt Quick Controls (Button, TextField, ComboBox, etc.) inherit this font.
    // Without an explicit notifying binding, existing controls can retain
    // the previous KDE font after a live 18 pt -> 10 pt change.
    font: SystemFontMonitor.currentFont

    ThemePalette {
        id: themePalette
    }
    // Varsayılan pencere: yazı tipi ölçeğine uyar (gridUnit 18 px iken ~1008 x 648).
    width: Kirigami.Units.gridUnit * 56
    height: Kirigami.Units.gridUnit * 36
    visible: true
    title: Application.displayName
    // QA modu (herhangi bir --qa-* bayrağı): dnf/flatpak/pkexec değişiklik işlemleri arka uçta
    // engellenir (src/QaMode.h). Engellenen her istek burada görünür iletiyle bildirilir.
    property bool qaMode: false
    property string qaBlockedMessage: ""
    onQaBlockedMessageChanged: {
        if (qaBlockedMessage.length > 0)
            qaToastTimer.restart()
    }
    property bool qaSafetyBannerPreview: false
    property bool qaInstalledPreview: false
    property bool qaHistoryPreview: false
    property bool qaUnifiedPreview: false
    property bool qaFlatpakDetailPreview: false
    property bool qaUpdatesPreview: false
    property bool qaSourceSettingsPreview: false
    property bool qaDrawerPreview: false
    // QA: sahte katalog (yalnız --qa-fake-catalog); Keşfet'i doğrudan açma.
    property bool qaFakeCatalog: false
    property bool qaEmptyCatalog: false
    property bool qaOpenExplore: false
    property string qaExploreCategory: ""
    property string qaSearch: ""
    // QA: sahte katalogdaki uygulamanın önizleme paneli / ayrıntı sayfası (ad ya da kimlik).
    property string qaOpenPreview: ""
    property string qaOpenDetail: ""
    property string qaAppSource: ""
    property bool qaOpenDownloads: false
    // QA: sahte indirme kartı (gerçek işlem yok). main.cpp --qa-download-preview ile doldurur.
    property var qaPreviewTransaction: null
    property var qaPreviewQueue: []
    property bool exitingFromTray: false
    property var pendingConfirmation: null

    // Kalıcı kenar çubuğu durumu. Bölüm anahtarları: home, explore, installed,
    // updates, settings. İndirmeler ve ayrıntı sayfaları bölüm vurgusunu değiştirmez.
    property string currentSection: "home"
    property string currentCategory: ""
    readonly property bool compactLayout: width < 760

    // Keşfet hedefi: category bir mağaza kategorisi anahtarıdır ("" = genel bakış).
    signal exploreRequested(string category, string query)

    // Üstte kategori sekmeleri yalnız Keşfet sayfası en üstteyken görünür.
    readonly property bool exploreOnTop: stackView.currentItem !== null
                                         && stackView.currentItem.isExplore === true
    // Sahte katalogda güncelleme sayısı da sahtedir.
    readonly property int shownUpdateCount: root.qaFakeCatalog ? 7 : backgroundUpdates.updateCount

    // section: "explore" (Ro-ASD + Fedora, öncelikli) ya da "flathub" (ayrı Flathub bölümü).
    property string exploreSection: "explore"
    function openExplore(category, query, section) {
        root.exploreSection = section === "flathub" ? "flathub" : "explore"
        root.currentCategory = category || ""
        root.exploreRequested(root.currentCategory, query || "")
    }

    // Bir bölüm sayfasını yığının tabanına yakın açar. Yığın zaten o bölümün
    // sayfasındaysa (derinlik 2) hiçbir şey yapmaz.
    function pushSection(section, component, properties) {
        root.showSectionPage(component, properties)
        root.currentSection = section
    }

    // Kenar çubuğu geçişi: ana sayfanın üstündeki her şey tek adımda yeni bölüm sayfasıyla
    // değiştirilir. Önce tabana inip sonra itmek, ana sayfayı bir an gösteriyor ve
    // derinlik 1'e düşünce seçili bölümü "Ana sayfa"ya çeviriyordu.
    function showSectionPage(component, properties) {
        if (stackView.depth > 1)
            stackView.replace(stackView.get(1), component, properties || {}, StackView.Immediate)
        else
            stackView.push(component, properties || {}, StackView.Immediate)
    }

    // Bölüm ya da dışarıdan açılan sayfaya geçerken eski arama metni kutuda kalmasın.
    function clearSearch() {
        searchDebounce.stop()
        topSearch.text = ""
        unifiedCatalog.searchText = ""
    }

    function openSection(section) {
        if (section !== "explore" && section !== "flathub") {
            root.clearSearch()
            // Flathub bölümünden çıkınca ana katalog (sayılar, kategoriler) geri gelir.
            unifiedCatalog.sourceFilter = ""
            root.exploreSection = "explore"
        }
        if (section === "home") {
            stackView.pop(null)
            root.currentSection = "home"
            return
        }
        // Keşfet kenar çubuğundan her seçildiğinde genel bakışa döner (aramayı temizler).
        if (section !== "explore" && section !== "flathub"
                && root.currentSection === section && stackView.depth === 2)
            return
        switch (section) {
        case "explore":
            root.openExplore("", "")
            break
        case "flathub":
            root.openExplore("", "", "flathub")
            break
        case "installed":
            root.pushSection(section, installedSoftwarePageComponent)
            break
        case "updates":
            root.pushSection(section, systemUpdatesPageComponent)
            break
        case "settings":
            root.pushSection(section, settingsPageComponent)
            break
        }
    }

    // Üst arama kutusu: metin değişince kısa gecikmeyle birleşik kataloğu süzer;
    // Keşfet açık değilse sonuçlar için Keşfet sayfasına geçilir.
    function applySearch() {
        const query = topSearch.text.trim()
        // Yeni arama tüm kaynaklarda başlar: kategori sayfasında seçilmiş kaynak ya da
        // alt kategori süzgeci aramaya fark edilmeden taşınıp "sonuç yok" gösteriyordu.
        // Flathub bölümündeyken arama o bölümde kalır.
        if (unifiedCatalog.searchText.length === 0 && query.length > 0) {
            if (!unifiedCatalog.flathubSection)
                unifiedCatalog.sourceFilter = ""
            unifiedCatalog.subcategory = ""
        }
        unifiedCatalog.searchText = query
        if (query.length > 0 && !root.exploreOnTop)
            root.showExplorePage()
    }

    // QA: sahte katalog yüklenince istenen uygulamanın önizleme/ayrıntı görünümünü açar.
    Timer {
        id: qaAppTimer
        interval: 1500
        onTriggered: {
            const key = root.qaOpenDetail.length > 0 ? root.qaOpenDetail : root.qaOpenPreview
            const app = root.qaFindApp(key)
            if (!app)
                return
            if (root.qaOpenDetail.length > 0)
                root.openUnifiedDetail(app, root.qaAppSource, false, "Keşfet")
            else {
                root.openPreview(app)
                if (root.qaAppSource.length > 0)
                    previewDrawer.source = root.qaAppSource
            }
        }
    }

    Timer {
        id: searchDebounce
        interval: 200
        onTriggered: root.applySearch()
    }

    function openSearch(query) {
        root.showSectionPage(unifiedSearchPageComponent, {initialQuery: query})
        root.currentSection = "explore"
    }

    // Kurulu sayısı: RPM uygulamaları (metadata hazırsa) + Flatpak. Hazır değilse
    // yanıltıcı bir sayı göstermemek için -1 (rozet gizli).
    readonly property int installedBadgeCount: {
        if (!installedRpm.applicationMetadataReady)
            return -1
        let n = 0
        const rows = installedRpm.packages
        for (let i = 0; i < rows.length; ++i)
            if (rows[i].isApplication)
                ++n
        return n + (flatpakManager.installed ? flatpakManager.installed.length : 0)
    }

    // Kenar çubuğu kategorileri: [{key, name, icon, count}].
    readonly property var sidebarCategories: unifiedCatalog.mainCategoryList

    // Ana sayfa başlatıcı ızgarası: kurulu RPM uygulamaları + Flatpak uygulamaları.
    // Simgeler, katalogda eşleşen kayıttan (varsa) alınır.
    readonly property var installedApps: {
        const apps = []
        if (root.qaFakeCatalog) {
            if (unifiedCatalog.totalCount <= 0)
                return apps
            const fake = unifiedCatalog.installedApps(64)
            for (let i = 0; i < fake.length; ++i) {
                const f = fake[i]
                apps.push({ name: f.name, appId: f.appId, iconUrl: f.iconUrl,
                            source: f.primarySource === "flathub" ? "flatpak" : "rpm",
                            packageName: f.rpmPackage || f.roPackage, scope: "user" })
            }
            return apps
        }
        const icons = {}
        const ids = []
        const rpmRows = installedRpm.packages
        for (let i = 0; i < rpmRows.length; ++i) {
            const row = rpmRows[i]
            if (!row.isApplication)
                continue
            const appId = row.appIds && row.appIds.length > 0 ? row.appIds[0] : ""
            apps.push({ name: row.displayName || row.name, appId: appId, iconUrl: "",
                        localIcon: row.iconUrl || "",
                        source: "rpm", packageName: row.name, scope: "" })
            if (appId.length > 0) ids.push(appId)
        }
        const fpRows = flatpakManager.installed || []
        for (let i = 0; i < fpRows.length; ++i) {
            // Flatpak simgeleri dışa aktarılan temada uygulama kimliğiyle bulunur.
            apps.push({ name: fpRows[i].name || fpRows[i].id, appId: fpRows[i].id, iconUrl: "",
                        localIcon: "image://rostore-theme/" + fpRows[i].id,
                        source: "flatpak", packageName: "", scope: fpRows[i].scope || "user" })
            ids.push(fpRows[i].id)
        }
        if (unifiedCatalog.totalCount > 0 && ids.length > 0) {
            const found = unifiedCatalog.byIds(ids)
            for (let i = 0; i < found.length; ++i) {
                if (found[i].iconUrl.length === 0) continue
                icons[found[i].appId.toLowerCase()] = found[i].iconUrl
                if (found[i].flatpakId.length > 0)
                    icons[found[i].flatpakId.toLowerCase()] = found[i].iconUrl
            }
            for (let i = 0; i < apps.length; ++i)
                apps[i].iconUrl = icons[apps[i].appId.toLowerCase()] || ""
        }
        // Katalogda simgesi olmayan (yerel) uygulamalar kendi simgeleriyle görünür.
        for (let i = 0; i < apps.length; ++i)
            if (apps[i].iconUrl.length === 0)
                apps[i].iconUrl = apps[i].localIcon
        apps.sort(function(a, b) { return a.name.localeCompare(b.name, "tr") })
        return apps
    }

    onExploreRequested: function(category, query) {
        unifiedCatalog.subcategory = ""
        unifiedCatalog.sourceFilter = root.exploreSection === "flathub" ? "flathub" : ""
        unifiedCatalog.category = category
        topSearch.text = query
        unifiedCatalog.searchText = query
        root.showExplorePage()
    }

    // Keşfet sayfası zaten en üstteyse dokunmaz; değilse yığını tabana indirip açar.
    function showExplorePage() {
        const top = stackView.currentItem
        if (!(top && top.isExplore === true))
            root.showSectionPage(explorePageComponent)
        root.currentSection = unifiedCatalog.flathubSection ? "flathub" : "explore"
    }

    // Konum çubuğundaki ilk öğe: Keşfet ya da Ana sayfa.
    function detailHome(label) {
        if (label === "Ana sayfa")
            root.openSection("home")
        else
            root.openExplore("", "")
    }

    // Ro-ASD sürüm duyurusu: gerçek veri kaynağı bağlanana kadar yalnız QA önizlemesinde dolar.
    readonly property var releaseInfo: root.qaFakeCatalog
        ? { name: "Ro-ASD v2", version: "v2", current: "v1",
            summary: "Şu an Ro-ASD v1 kullanıyorsun. Uygulamaların, dosyaların ve ayarların korunur." }
        : null

    // Katalogda bir uygulamaya tıklayınca önce sağdan önizleme paneli açılır;
    // panelden "Detaya git" ya da "Kur" ayrıntı sayfasına götürür.
    function openPreview(app) {
        previewDrawer.openFor(app)
    }

    // Kaynak tercih sırası: Ro-ASD, Fedora, Flathub.
    function preferredSource(app) {
        const order = ["roasd", "fedora", "flathub"]
        for (let i = 0; i < order.length; ++i)
            if (app.sources.indexOf(order[i]) >= 0)
                return order[i]
        return ""
    }

    // Benzer uygulamalar şeridi: aynı kategoriden, kurulu olmayan zengin kayıtlar.
    function similarApps(app) {
        const list = unifiedCatalog.recommendations(app.categoryKey || "", 18)
        const out = []
        for (let i = 0; i < list.length && out.length < 14; ++i)
            if (list[i].uid !== app.uid)
                out.push(list[i])
        return out
    }

    // QA: sahte katalogda ağ olmadan ekran görüntüsü galerisi denemek için yerel görüntüler.
    readonly property var qaShots: ["file:///out/asama2-acik-ana.png", "file:///out/asama2-koyu-kesfet.png",
                                    "file:///out/asama2-acik-kategori.png"]

    // dnf5'in bildirdiği bekleyen RPM güncellemesi (yoksa ""). Liste henüz denetlenmediyse boştur.
    function pendingRpmUpdate(pkg) {
        if (!pkg || pkg.length === 0)
            return ""
        const list = backgroundUpdates.items()
        for (let i = 0; i < list.length; ++i)
            if (list[i].name === pkg)
                return list[i].version
        return ""
    }

    // Birleşik katalog kaydından ayrıntı sayfasını açar. source boşsa Ro-ASD > Fedora > Flathub.
    // İndirme kartına tıklanınca: etkin paket işleminin uygulama sayfası açılır (ilerleme,
    // hız, kalan süre ve İptal orada). Uygulama katalogda yoksa ya da iş Flatpak ise
    // Yüklemeler sayfasına gidilir.
    function openActiveDownload() {
        const tx = transactionManager.activeTransaction
        const top = stackView.currentItem
        if (tx && transactionManager.busy) {
            if (top && top.packageName === tx.packageName && top.trackedTransaction !== undefined)
                return
            const app = unifiedCatalog.totalCount > 0 ? unifiedCatalog.byPackage(tx.packageName) : null
            if (app && app.appId) {
                const src = app.rpmPackage === tx.packageName ? "fedora" : "roasd"
                root.openUnifiedDetail(app, src, false, "Keşfet")
                return
            }
        }
        stackView.push(downloadsPageComponent)
    }

    function openUnifiedDetail(app, source, autoInstall, homeLabel) {
        const src = source && app.sources.indexOf(source) >= 0 ? source : root.preferredSource(app)
        const common = {
            appRecord: app,
            sourceList: app.sources,
            categoryKey: app.categoryKey || "",
            subcategoryText: app.subcategory || "",
            developerText: app.developer || "",
            similarApps: root.similarApps(app),
            homeLabel: homeLabel || "Keşfet",
            autoInstall: !!autoInstall
        }
        if (src === "roasd" || src === "fedora") {
            const ro = src === "roasd"
            const pkg = ro ? app.roPackage : app.rpmPackage
            // Sürüm KAYNAK BAŞINA: başka kaynağın sürümü güncelleme kararına karışmaz.
            const srcVersion = (app.versions && app.versions[src]) || ""
            // Fedora RPM'de güncelleme kararını dnf5 verir (bekleyen güncelleme listesi);
            // AppStream sürüm dizesi RPM sürümüyle karşılaştırılmaz.
            const pending = ro ? "" : root.pendingRpmUpdate(pkg)
            const meta = pkg.length > 0 ? fedoraCatalog.appStreamDetails(pkg) : {}
            const props = Object.assign({
                appName: app.name,
                summaryText: app.summary,
                descriptionText: app.description || app.summary,
                categoryText: app.categoryName || (ro ? "Ro-ASD" : "Fedora RPM"),
                versionText: pending.length > 0 ? pending : srcVersion,
                versionIsPendingUpdate: !ro,
                pendingUpdateVersion: pending,
                packageName: pkg,
                // "ro-asd" yalnız Ro-ASD kaynağıdır; Fedora kaynağında depo kısıtı yoktur (boş kimlik:
                // updates ve üçüncü taraf depolar da kullanılır).
                packageRepository: ro ? "ro-asd" : "",
                iconUrl: app.iconUrl,
                screenshotUrls: root.qaFakeCatalog ? root.qaShots : (meta.screenshots || []),
                licenseText: meta.license || "",
                dateText: meta.date || app.date || "",
                appId: app.appId
            }, common)
            stackView.push(detailPageComponent, props)
        } else if (src === "flathub" && app.flatpakId.length > 0) {
            const fpScope = flatpakManager.flathubScope || "user"
            const row = flatpakManager.catalogApp(fpScope, "flathub", app.flatpakId)
            const props = Object.assign({
                appData: row && row.id ? row : { id: app.flatpakId, name: app.name, scope: fpScope,
                                                 origin: "flathub",
                                                 version: (app.versions && app.versions.flathub) || "" },
                categoryName: app.categoryName || ""
            }, common)
            if (root.qaFakeCatalog) {
                props.qaInfo = { metadataStatus: "ready", iconUrl: app.iconUrl, summary: app.summary,
                                 description: app.description || app.summary, screenshots: root.qaShots }
                props.qaPermissions = { status: "ready",
                    summary: "İnternet erişimi · Ekran erişimi · Ses erişimi · Dosya ve klasör erişimi",
                    text: "[Context]\nshared=network;ipc;\nsockets=x11;wayland;pulseaudio;\nfilesystems=xdg-download;" }
            }
            stackView.push(flatpakDetailPageComponent, props)
        }
    }

    // Kaynak seçici: aynı uygulamanın başka kaynaktaki ayrıntı sayfasına geç (yığında yer değiştirir).
    function switchDetailSource(app, source, homeLabel) {
        Qt.callLater(function() {
            stackView.pop(StackView.Immediate)
            root.openUnifiedDetail(app, source, false, homeLabel)
        })
    }

    // Önizleme panelinden "Aç": kaynağa göre başlatır.
    function launchUnifiedApp(app, source) {
        if (source === "flathub") {
            const rows = flatpakManager.installed || []
            let scope = "user"
            for (let i = 0; i < rows.length; ++i)
                if (rows[i].id === app.flatpakId) { scope = rows[i].scope || "user"; break }
            flatpakManager.launch(scope, app.flatpakId)
        } else {
            appLauncher.launch(source === "roasd" ? app.roPackage : app.rpmPackage)
        }
    }

    // QA: ad ya da kimlikle sahte katalogdan kayıt bulur.
    function qaFindApp(key) {
        let hits = unifiedCatalog.byIds([key])
        if (hits.length === 0) {
            unifiedCatalog.searchText = key
            if (unifiedCatalog.count > 0)
                hits = [unifiedCatalog.get(0)]
            unifiedCatalog.searchText = ""
        }
        return hits.length > 0 ? hits[0] : null
    }

    // Başlatıcı ızgarasından: kurulu uygulamanın ayrıntısı.
    function openInstalledApp(app) {
        if (app.source === "flatpak") {
            const rows = flatpakManager.installed || []
            for (let i = 0; i < rows.length; ++i) {
                if (rows[i].id === app.appId) {
                    stackView.push(flatpakDetailPageComponent,
                                   {appData: rows[i], homeLabel: "Ana sayfa"})
                    return
                }
            }
            return
        }
        const hits = app.appId.length > 0 ? unifiedCatalog.byIds([app.appId]) : []
        if (hits.length > 0) {
            root.openUnifiedDetail(hits[0], "", false, "Ana sayfa")
            return
        }
        stackView.push(detailPageComponent, {
            appName: app.name, packageName: app.packageName, packageRepository: "",
            categoryText: "Fedora RPM", summaryText: "", descriptionText: "",
            versionText: "", iconUrl: "", homeLabel: "Ana sayfa"
        })
    }

    function launchInstalledApp(app) {
        if (app.source === "flatpak")
            flatpakManager.launch(app.scope || "user", app.appId)
        else
            appLauncher.launch(app.packageName)
    }


    function formatSize(bytes) {
        var value = Number(bytes)
        if (!isFinite(value) || value <= 0) return "0 MB"
        return value < 1073741824
             ? (value / 1048576).toFixed(2) + " MB"
             : (value / 1073741824).toFixed(2) + " GB"
    }

    function resolvedPlanText(transaction) {
        if (!transaction) return ""
        var items = transaction.resolvedItems
        var lines = []
        for (var i = 0; i < items.length; ++i) {
            var row = items[i]
            var pkg = row.object || {}
            lines.push((i + 1) + ". " + (row.action || "İşlem") + " — "
                       + (pkg.name || "?") + " " + (pkg.version || "")
                       + " [" + (row.reason || "—") + "]")
        }
        return lines.join("\n")
    }


    // Navigation1 (oturum D-Bus): ro-Control gibi bir uygulama paket ayrıntısını ya da
    // aramayı açtırır. Yalnız gezinmedir; hiçbir kurulum ya da onay başlatılmaz (autoInstall
    // her zaman false). Paketin varlığı ve depo ipucu C++ tarafında önceden doğrulanmıştır.
    function bringToFront() {
        if (root.visibility === Window.Minimized || !root.visible)
            root.showNormal()
        root.raise()
        root.requestActivate()
    }

    function openExternalPackage(packageId, repositoryId) {
        const top = stackView.currentItem
        if (top && top.packageName === packageId && top.trackedTransaction !== undefined
                && (repositoryId.length === 0 || top.packageRepository === repositoryId))
            return true
        const app = unifiedCatalog.totalCount > 0 ? unifiedCatalog.byPackage(packageId) : ({})
        if (app && app.appId) {
            const src = app.rpmPackage === packageId ? "fedora" : "roasd"
            root.openUnifiedDetail(app, src, false, "Keşfet")
            // Depo ipucu: kurulum yalnız doğrulanan depodan yapılır.
            if (repositoryId.length > 0 && stackView.currentItem
                    && stackView.currentItem.packageName === packageId)
                stackView.currentItem.packageRepository = repositoryId
        } else {
            // Kataloğu olmayan paketler (sürücü, firmware, kernel-devel...): yalın RPM sayfası.
            stackView.push(detailPageComponent, {
                appName: packageId, packageName: packageId, packageRepository: repositoryId,
                categoryText: "RPM paketi", summaryText: "", descriptionText: "",
                versionText: "", iconUrl: "", homeLabel: "Keşfet"
            })
        }
        root.currentSection = "explore"
        const opened = stackView.currentItem
        return !!opened && opened.packageName === packageId
    }

    function openExternalSearch(packageId) {
        root.openSearch(packageId)
        const opened = stackView.currentItem
        return !!opened && opened.initialQuery === packageId
    }

    Connections {
        target: ExternalNavigation
        function onNavigationRequested(requestId, kind, packageId, repositoryId) {
            root.bringToFront()
            if (previewDrawer.opened)
                previewDrawer.close()
            const opened = kind === "search"
                ? root.openExternalSearch(packageId)
                : root.openExternalPackage(packageId, repositoryId)
            ExternalNavigation.complete(requestId, opened, "")
        }
    }

    // Discover'ın yerine: dışarıdan gelen bağlantı ve dosyalar (LinkRouter).
    // appstream:// → uygulama sayfası (katalog → kurulu Flatpak → doğrulanmış RPM → arama).
    // .rpm / .flatpakref / .flatpakrepo → önce bilgi, sonra kullanıcı onayı; kendiliğinden kurulmaz.
    function openComponentLink(componentId, packageNames, flatpakId, query, resolved) {
        root.bringToFront()
        root.clearSearch()
        if (previewDrawer.opened)
            previewDrawer.close()
        // Katalog henüz yüklenmediyse (soğuk başlangıç) en çok 20 sn bekle.
        if (unifiedCatalog.totalCount === 0 && root.linkWaits < 20) {
            root.linkWaits++
            linkRetry.args = [componentId, packageNames, flatpakId, query, resolved]
            linkRetry.restart()
            return
        }
        root.linkWaits = 0
        const bare = componentId.endsWith(".desktop") ? componentId.slice(0, -8) : componentId
        const hits = unifiedCatalog.totalCount > 0
            ? unifiedCatalog.byIds([componentId, bare, bare + ".desktop"].concat(flatpakId ? [flatpakId] : []))
            : []
        root.currentSection = "explore"
        if (hits.length > 0) {
            root.openUnifiedDetail(hits[0], "", false, "Keşfet")
            return
        }
        const fid = flatpakId || bare
        const rows = flatpakManager.installed || []
        for (let i = 0; i < rows.length; ++i) {
            if (rows[i].id === fid) {
                stackView.push(flatpakDetailPageComponent, {appData: rows[i], homeLabel: "Keşfet"})
                return
            }
        }
        const fpScope = flatpakManager.flathubScope
        if (fpScope.length > 0 && flatpakManager.isCatalogApp(fpScope, "flathub", fid)) {
            stackView.push(flatpakDetailPageComponent,
                           {appData: flatpakManager.catalogApp(fpScope, "flathub", fid), homeLabel: "Keşfet"})
            return
        }
        if (!resolved) {
            ExternalLinks.resolveComponent(componentId)   // AppStream havuzu: RPM adı / Flatpak
            return
        }
        if (packageNames.length > 0) {
            ExternalLinks.openPackage(packageNames[0], query)
            return
        }
        root.openSearch(query)
    }

    property int linkWaits: 0
    Timer {
        id: linkRetry
        property var args: []
        interval: 1000
        onTriggered: root.openComponentLink(args[0], args[1], args[2], args[3], args[4])
    }

    Connections {
        target: ExternalLinks
        function onComponentRequested(componentId, packageNames, flatpakId, query, resolved) {
            root.openComponentLink(componentId, packageNames, flatpakId, query, resolved)
        }
        function onRpmFileRequested(path) {
            root.bringToFront()
            externalConfirm.show("rpm", {path: path, loading: true})
            ExternalLinks.inspectRpm(path)
        }
        function onRpmInspected(info) {
            if (externalConfirm.mode === "rpm" && externalConfirm.info.path === info.path)
                externalConfirm.info = info
        }
        function onFlatpakRefRequested(source) {
            root.bringToFront()
            externalConfirm.show("ref", {source: source, loading: true})
            flatpakManager.inspectDescriptor(source)
        }
        function onFlatpakRepoRequested(path) {
            root.bringToFront()
            externalConfirm.show("repo", {source: path, loading: true})
            flatpakManager.inspectDescriptor(path)
        }
        function onUnsupportedRequested(uri) {
            root.bringToFront()
            root.qaBlockedMessage = "Bu bağlantı ya da dosya açılamadı: " + uri
        }
    }

    Connections {
        target: flatpakManager
        function onDescriptorInspected(info) {
            if ((externalConfirm.mode === "ref" || externalConfirm.mode === "repo")
                    && externalConfirm.info.source === info.source)
                externalConfirm.info = info
        }
    }

    Dialog {
        id: externalConfirm
        property string mode: ""        // "rpm" | "ref" | "repo"
        property var info: ({})
        readonly property bool loading: !!info.loading
        readonly property bool ok: !loading && !!info.ok
        function show(kind, data) {
            mode = kind
            info = data
            open()
        }
        parent: Overlay.overlay
        anchors.centerIn: parent
        modal: true
        standardButtons: Dialog.NoButton
        width: Math.min(480, root.width - 32)
        title: mode === "rpm" ? "Yerel paketi kur"
             : mode === "ref" ? "Flatpak uygulamasını kur"
             : "Flatpak deposu ekle"
        onClosed: { mode = ""; info = ({}) }

        ColumnLayout {
            width: parent.width
            spacing: RoTokens.spaceMd
            Label {
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                visible: externalConfirm.loading
                text: "Dosya okunuyor…"
            }
            Label {
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                font.weight: Font.DemiBold
                visible: externalConfirm.ok
                text: externalConfirm.mode === "rpm"
                      ? (externalConfirm.info.name || "") + " " + (externalConfirm.info.version || "")
                      : (externalConfirm.info.title || externalConfirm.info.name || "")
            }
            Label {
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                visible: externalConfirm.ok
                opacity: 0.75
                text: externalConfirm.mode === "rpm"
                      ? (externalConfirm.info.summary || "")
                      : externalConfirm.mode === "ref"
                        ? (externalConfirm.info.name || "") + " · " + (externalConfirm.info.url || "")
                        : (externalConfirm.info.url || "")
            }
            Kirigami.InlineMessage {
                Layout.fillWidth: true
                visible: text.length > 0
                type: !externalConfirm.loading && !externalConfirm.info.ok
                      ? Kirigami.MessageType.Error : Kirigami.MessageType.Warning
                text: {
                    const i = externalConfirm.info
                    if (externalConfirm.loading) return ""
                    if (!i.ok) return i.error || "Dosya açılamadı."
                    if (externalConfirm.mode === "rpm") {
                        if (i.signature === "missing-key")
                            return "Paket, sistemde anahtarı olmayan bir imzayla imzalanmış. Kaynağına güveniyorsanız kurun."
                        if (i.signature === "unsigned")
                            return "Paket imzasız. Yalnız güvendiğiniz kaynaklardan gelen paketleri kurun."
                        return ""
                    }
                    if (!i.isFlathub)
                        return externalConfirm.mode === "ref"
                            ? "Bu uygulama Flathub dışından geliyor; kurulumla birlikte kaynağı da Flatpak depoları arasına eklenir."
                            : "Flathub dışında bir depo. Yalnız güvendiğiniz depoları ekleyin."
                    return ""
                }
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: RoTokens.spaceMd
                ThemedActionButton {
                    text: "Vazgeç"
                    Layout.fillWidth: true
                    Layout.minimumHeight: Kirigami.Units.gridUnit * 2.4
                    onClicked: externalConfirm.close()
                }
                ThemedActionButton {
                    text: externalConfirm.mode === "repo" ? "Depoyu ekle" : "Kur"
                    accented: true
                    Layout.fillWidth: true
                    Layout.minimumHeight: Kirigami.Units.gridUnit * 2.4
                    enabled: externalConfirm.ok
                             && (externalConfirm.mode === "rpm"
                                 ? !transactionManager.outcomeUncertain
                                 : !flatpakManager.busy && !flatpakManager.loading
                                   && !flatpakManager.outcomeUnknown)
                    onClicked: {
                        const kind = externalConfirm.mode
                        const path = externalConfirm.info.path
                        externalConfirm.close()
                        if (kind === "rpm") {
                            transactionManager.enqueueInstall(path, "")
                            root.openActiveDownload()
                        } else {
                            flatpakManager.applyInspected()
                            stackView.push(flatpakPageComponent)
                        }
                    }
                }
            }
        }
    }

    // The system tray keeps the QML engine and transaction manager alive.
    // If KDE provides no tray, do not allow closing during a package operation.
    onClosing: function(close) {
        if (root.exitingFromTray)
            return
        close.accepted = false
        if (transactionManager.busy || flatpakManager.busy || flatpakManager.verifying
                || flatpakManager.remoteMutationRunning) {
            exitConfirmation.open()
        } else if (TrayController.available) {
            root.hide()
            Notifier.backgrounded(transactionManager.busy || flatpakManager.busy)
        } else {
            root.exitingFromTray = true
            Qt.quit()
        }
    }

    Connections {
        target: Notifier
        function onActivateRequested(section) {
            root.show()
            root.raise()
            root.requestActivate()
            if (section.length > 0)
                root.openSection(section)
        }
    }

    Connections {
        target: TrayController
        function onShowRequested() {
            root.show()
            root.raise()
            root.requestActivate()
        }
        function onQuitRequested() {
            // Tray quit must honor the same Flatpak transaction and
            // verification guard as the window close button.
            if (transactionManager.busy || flatpakManager.busy || flatpakManager.verifying
                    || flatpakManager.remoteMutationRunning) {
                root.show()
                root.raise()
                root.requestActivate()
                exitConfirmation.open()
            } else {
                root.exitingFromTray = true
                Qt.quit()
            }
        }
    }
    color: Kirigami.Theme.backgroundColor

    Dialog {
        id: exitConfirmation
        parent: Overlay.overlay
        anchors.centerIn: parent
        modal: true
        title: "Devam eden işleminiz var"
        standardButtons: Dialog.NoButton
        width: Math.min(440, root.width - 32)
        Column {
            width: parent.width
            spacing: 16
            Label {
                width: parent.width
                wrapMode: Text.WordWrap
                text: flatpakManager.remoteMutationRunning
                      ? "Flatpak kaynak ayarı uygulanıyor. İşlemin tamamlanması için uygulamayı açık tutun."
                      : flatpakManager.busy || flatpakManager.verifying
                      ? "Flatpak işlemi veya sonuç doğrulaması devam ediyor. İşlemi yarıda bırakmamak için uygulamayı açık tutun ya da arka planda sürdürün."
                      : "Paket işlemi veya sistem güncelleme planı / çevrimdışı hazırlığı sürüyor. Uygulamadan tamamen çıkmak DNF5 işlem sonucunu belirsiz bırakabilir. Devam etmek istediğinize emin misiniz?"
            }
            Column {
                width: parent.width
                spacing: 8
                ThemedActionButton {
                    width: parent.width
                    height: Math.max(38, implicitHeight)
                    visible: TrayController.available
                    text: "Arka planda sürdür"
                    onClicked: {
                        exitConfirmation.close()
                        root.hide()
                        Notifier.backgrounded(transactionManager.busy || flatpakManager.busy)
                    }
                }
                ThemedActionButton {
                    width: parent.width
                    height: Math.max(38, implicitHeight)
                    text: "Vazgeç"
                    onClicked: exitConfirmation.close()
                }
                ThemedActionButton {
                    width: parent.width
                    height: Math.max(38, implicitHeight)
                    text: "Yine de çık (işlem kesilebilir)"
                    enabled: !flatpakManager.busy && !flatpakManager.verifying
                             && !flatpakManager.remoteMutationRunning
                    onClicked: {
                        exitConfirmation.close()
                        root.exitingFromTray = true
                        Qt.quit()
                    }
                }
            }
        }
    }

    Dialog {
        id: transactionApproval
        parent: Overlay.overlay
        anchors.centerIn: parent
        modal: true
        closePolicy: Popup.NoAutoClose
        title: "Uygulamayı kaldır"
        width: Math.min(root.width - 24, 610)
        height: Math.min(root.height - 24, 550)
        standardButtons: Dialog.NoButton

        onClosed: {
            if (root.pendingConfirmation) {
                transactionManager.cancelTransaction(root.pendingConfirmation)
                root.pendingConfirmation = null
            }
        }

        ColumnLayout {
            anchors.fill: parent
            spacing: 10
            Label {
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                font.bold: true
                text: root.pendingConfirmation
                      ? root.pendingConfirmation.packageName + " kaldırılacak — toplam "
                        + root.pendingConfirmation.resolvedItemCount + " paket"
                      : ""
            }
            Label {
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                text: "Bu uygulamaya bağlı olan paketler de birlikte kaldırılır. Listeyi inceleyin."
            }
            Label {
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                text: "Uygulamanın kullanıcı ayarları ve verileri silinmez."
                color: themePalette.text
                font: Kirigami.Theme.smallFont
            }
            ScrollView {
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                TextEdit {
                    width: parent.width
                    readOnly: true
                    selectByMouse: true
                    wrapMode: TextEdit.Wrap
                    color: themePalette.text
                    text: root.resolvedPlanText(root.pendingConfirmation)
                }
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: RoTokens.spaceMd
                ThemedActionButton {
                    text: "Vazgeç"
                    Layout.fillWidth: true
                    Layout.minimumHeight: Kirigami.Units.gridUnit * 2.4
                    onClicked: transactionApproval.close()
                }
                ThemedActionButton {
                    text: "Kaldır"
                    accented: true
                    Layout.fillWidth: true
                    Layout.minimumHeight: Kirigami.Units.gridUnit * 2.4
                    onClicked: {
                        if (!root.pendingConfirmation)
                            return
                        root.pendingConfirmation = null
                        transactionApproval.close()
                        transactionManager.executeActive()
                    }
                }
            }
        }
    }

    CatalogModel {
        id: catalogModel
    }

    // Keşfet ve ana sayfa için birleşik katalog: Ro-ASD + Fedora AppStream + Flathub.
    FedoraPackageModel {
        id: fedoraCatalog
    }

    UnifiedCatalogModel {
        id: unifiedCatalog
    }

    UnifiedCatalogFeeder {
        target: unifiedCatalog
        roAsd: catalogModel
        fedora: fedoraCatalog
        flatpak: flatpakManager
        installedRpm: installedRpm
        qaSample: root.qaFakeCatalog
        qaEmpty: root.qaEmptyCatalog
    }

    AppLauncher {
        id: appLauncher
    }

    SystemUpdateModel {
        id: backgroundUpdates
        onUpdatesChanged: {
            if (checked)
                Notifier.updatesAvailable(updateCount)
        }
    }

    // Keşfet aramasındaki "Tüm paketlerde ara (N RPM)" sayısı için ayrı, hafif sorgu modeli.
    // QA sahte katalogunda gerçek dnf sorgusu çalışmaz.
    FedoraPackageModel {
        id: rpmSearchModel
    }
    Timer {
        id: rpmSearchDebounce
        interval: 700
        onTriggered: {
            const query = unifiedCatalog.searchText
            if (query.length >= 2 && !root.qaFakeCatalog)
                rpmSearchModel.search(query)
        }
    }
    Connections {
        target: unifiedCatalog
        function onSearchTextChanged() { rpmSearchDebounce.restart() }
    }

    // Kenar çubuğundaki "Kurulu" sayısı için.
    InstalledRpmModel {
        id: installedRpm
    }

    Timer {
        interval: 30000
        running: true
        repeat: false
        onTriggered: {
            if (!transactionManager.busy && !flatpakManager.busy)
                backgroundUpdates.refresh()
        }
    }

    Timer {
        interval: 2 * 60 * 60 * 1000
        running: true
        repeat: true
        onTriggered: {
            if (!transactionManager.busy && !flatpakManager.busy && !backgroundUpdates.loading)
                backgroundUpdates.refresh()
        }
    }

    Timer {
        interval: 6 * 60 * 60 * 1000
        running: true
        repeat: true
        onTriggered: catalogModel.loadChannel(catalogModel.preferredChannel())
    }

    SourceManager {
        id: sourceManager
        transactionManager: transactionManager
    }
    // Sayfa bileşenlerinde `sourceManager: sourceManager` yazımı, sayfanın aynı adlı özelliğine
    // çözümlenip boş kalır; bu yüzden bileşenlere root üzerinden verilir.
    readonly property var sourceMgr: sourceManager

    FlatpakManager {
        id: flatpakManager
        transactionManager: transactionManager
    }

    Connections {
        target: flatpakManager
        function onInventoryChanged() {
            if (!root.qaFlatpakDetailPreview || flatpakManager.loading) return
            const apps = flatpakManager.installed
            for (let i = 0; i < apps.length; ++i) {
                if (apps[i].origin === "flathub") {
                    root.qaFlatpakDetailPreview = false
                    stackView.push(flatpakDetailPageComponent, {appData: apps[i]})
                    return
                }
            }
        }
    }

    PackageTransactionManager {
        id: transactionManager
        onBusyChanged: TrayController.setBusy(busy)
        onTransactionFinished: function(packageName, operation) {
            Notifier.transactionFinished(packageName, operation)
        }
        onTransactionFailed: function(packageName, operation, errorMessage) {
            Notifier.transactionFailed(packageName, operation, errorMessage)
        }

        onTransactionActivated: function(transaction) {
            console.log(
                "MANAGER ACTIVE:",
                transaction.packageName
            )
        }

        onTransactionResolved: function(transaction) {
            console.log(
                "MANAGER READY:",
                transaction.packageName,
                "state:",
                transaction.state,
                "items:",
                transaction.resolvedItemCount,
                "download:",
                transaction.totalBytes
            )

            if (transactionManager.outcomeUncertain
                    || transaction.state !== PackageTransaction.Ready)
                return
            // Kur/Güncelle: kullanıcı düğmeye bastı; ek onay sorulmaz, doğrudan uygulanır.
            // Bağımlılık listesi ayrıntı sayfasındaki "Bağımlılıkları listele" ile görülebilir.
            // Kaldır: plan, uygulamaya bağımlı başka paketleri de kaldırabileceği için
            // kaldırılacak paketlerin tamamı gösterilip onay istenir (tek onay penceresi).
            if (transaction.operation !== PackageTransaction.Remove) {
                transactionManager.executeActive()
                return
            }
            root.pendingConfirmation = transaction
            transactionApproval.open()
        }

        // Bir paket işlemi bitince kurulu listesi (kenar çubuğu, Kurulu sayfası,
        // ana sayfa başlatıcısı) yenilenir.
        onPackageStateChanged: function(packageName) { installedRpm.refresh() }
    }

    // One window-level Escape handler: dismiss modal first, then Back.
    Shortcut {
        sequence: "Escape"
        context: Qt.WindowShortcut
        enabled: stackView.depth > 1

        onActivated: {
            var current = stackView.currentItem
            if (current && current.dismissOnEscape
                    && current.dismissOnEscape())
                return
            // The manager lives for the whole app lifetime.
            // Escape navigates while operations continue in Downloads.
            stackView.pop()
        }
    }

    Dialog {
        id: recoveryInfoDialog
        parent: Overlay.overlay
        anchors.centerIn: parent
        modal: true
        title: "DNF5 güvenlik kontrolü"
        standardButtons: Dialog.Close
        width: Math.min(root.width - 24, 610)
        height: Math.min(root.height - 24, 450)
        ColumnLayout {
            anchors.fill: parent
            Label {
                text: "Önceki paket işleminin sonucu kesinleşmedi. Yeni işlemler engellendi."
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
            }
            ScrollView {
                Layout.fillWidth: true
                Layout.fillHeight: true
                TextEdit {
                    width: parent.width
                    text: transactionManager.recoveryDetails
                    color: themePalette.text
                    wrapMode: TextEdit.Wrap
                    readOnly: true
                    selectByMouse: true
                }
            }
            ThemedActionButton {
                text: "RPM ve DNF geçmişini tekrar kontrol et"
                Layout.fillWidth: true
                onClicked: transactionManager.recheckRecovery()
            }
            ThemedActionButton {
                visible: transactionManager.recoveryVerified
                text: "Doğrulamayı onayla ve kilidi kaldır"
                Layout.fillWidth: true
                onClicked: {
                    transactionManager.acknowledgeRecovery()
                    if (!transactionManager.outcomeUncertain)
                        recoveryInfoDialog.close()
                }
            }
        }
    }

    Rectangle {
        id: transactionSafetyNotice
        visible: transactionManager.outcomeUncertain || root.qaSafetyBannerPreview
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.right: parent.right
        height: Math.max(66, noticeLabel.implicitHeight + 20)
        z: 100
        color: Kirigami.Theme.negativeBackgroundColor
        Label {
            id: noticeLabel
            anchors.fill: parent
            anchors.margins: 10
            text: root.qaSafetyBannerPreview && !transactionManager.outcomeUncertain
                  ? "ARAYÜZ TESTİ: DNF5 güvenlik uyarısı görünüm önizlemesi. Paket işlemi yapılmıyor."
                  : "DNF5 işlem sonucu belirsiz! Yeni paket işlemleri durduruldu. " +
                    "Önce Yüklemeler ekranındaki teknik günlüğü ve sistem paket durumunu kontrol edin."
            color: themePalette.text
            wrapMode: Text.WordWrap
        }
        MouseArea {
            anchors.fill: parent
            cursorShape: Qt.PointingHandCursor
            onClicked: {
                if (transactionManager.outcomeUncertain)
                    recoveryInfoDialog.open()
            }
        }
    }

    // QA modunda engellenen işlem iletisi (birkaç saniye görünür).
    Rectangle {
        id: qaToast
        visible: root.qaBlockedMessage.length > 0
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: RoTokens.spaceXl
        width: Math.min(parent.width - RoTokens.spaceXl * 2, qaToastLabel.implicitWidth + RoTokens.spaceXl * 2)
        height: qaToastLabel.implicitHeight + RoTokens.spaceMd * 2
        radius: RoTokens.radiusMd
        z: 110
        color: Kirigami.Theme.neutralBackgroundColor
        Accessible.role: Accessible.AlertMessage
        Accessible.name: root.qaBlockedMessage
        Label {
            id: qaToastLabel
            anchors.centerIn: parent
            width: parent.width - RoTokens.spaceXl * 2
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.WordWrap
            text: root.qaBlockedMessage
            color: Kirigami.Theme.neutralTextColor
        }
    }
    Timer {
        id: qaToastTimer
        interval: 6000
        onTriggered: root.qaBlockedMessage = ""
    }

    // Uygulama kabuğu: solda kalıcı kenar çubuğu, sağda üst çubuk + sayfa yığını.
    // Dar pencerede kenar çubuğu gizlenir ve modal çekmecede açılır.
    Item {
        id: shell
        anchors.top: transactionSafetyNotice.visible
                     ? transactionSafetyNotice.bottom : parent.top
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom

        SidebarNav {
            id: sidebar
            visible: !root.compactLayout
            anchors.top: parent.top
            anchors.bottom: parent.bottom
            anchors.left: parent.left
            width: Kirigami.Units.gridUnit * 14
            currentSection: root.currentSection
            currentCategory: root.currentCategory
            categories: root.sidebarCategories
            installedCount: root.installedBadgeCount
            exploreCount: unifiedCatalog.totalCount > 0 ? unifiedCatalog.mainCount : -1
            flathubCount: unifiedCatalog.flathubCount > 0 ? unifiedCatalog.flathubCount : -1
            updateCount: root.shownUpdateCount
            transactionManager: transactionManager
            flatpak: flatpakManager
            catalog: unifiedCatalog
            previewTransaction: root.qaPreviewTransaction
            previewQueue: root.qaPreviewQueue
            onSectionRequested: function(section) { root.openSection(section) }
            onCategoryRequested: function(category) { root.openExplore(category, "") }
            onDownloadsRequested: root.openActiveDownload()
        }

        Rectangle {
            id: content
            anchors.top: parent.top
            anchors.bottom: parent.bottom
            anchors.right: parent.right
            anchors.left: root.compactLayout ? parent.left : sidebar.right
            Kirigami.Theme.colorSet: Kirigami.Theme.View
            Kirigami.Theme.inherit: false
            color: Kirigami.Theme.backgroundColor

            ToolBar {
                id: topBar
                anchors.top: parent.top
                anchors.left: parent.left
                anchors.right: parent.right
                // Sistem araç çubuğu zemini yerine içerik yüzeyi.
                background: Item {}
                implicitHeight: 56

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: RoTokens.spaceLg
                    anchors.rightMargin: RoTokens.spaceLg
                    spacing: RoTokens.spaceMd

                    ToolButton {
                        visible: root.compactLayout
                        icon.name: "application-menu"
                        text: "Menü"
                        display: AbstractButton.IconOnly
                        Accessible.name: "Gezinti menüsünü aç"
                        onClicked: navDrawer.open()
                    }

                    Kirigami.SearchField {
                        id: topSearch
                        Layout.fillWidth: true
                        Layout.maximumWidth: 560
                        placeholderText: "Uygulama adı, açıklama veya paket ara"
                        Accessible.name: "Uygulama ara"
                        onTextChanged: searchDebounce.restart()
                        onAccepted: {
                            searchDebounce.stop()
                            root.applySearch()
                        }
                    }
                    Item { Layout.fillWidth: true }
                }
            }

            // Kategori sekmeleri: yalnız Keşfet sayfası en üstteyken.
            TabBar {
                id: categoryTabs
                anchors.top: topBar.bottom
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.leftMargin: RoTokens.spaceSm
                anchors.rightMargin: RoTokens.spaceSm
                visible: root.exploreOnTop
                height: visible ? implicitHeight : 0
                currentIndex: {
                    // Arama tüm kategorilerde yapılır: seçili kategori sekmesi aramada gösterilmez.
                    if (unifiedCatalog.searchText.length > 0)
                        return 0
                    const list = unifiedCatalog.categoryList
                    for (let i = 0; i < list.length; ++i)
                        if (list[i].key === unifiedCatalog.category)
                            return i + 1
                    return 0
                }

                TabButton {
                    text: "Tümü"
                    icon.name: "view-grid"
                    width: implicitWidth
                    onClicked: root.openExplore("", "", root.exploreSection)
                }
                Repeater {
                    model: unifiedCatalog.categoryList
                    delegate: TabButton {
                        required property var modelData
                        text: modelData.name
                        icon.name: modelData.icon
                        width: implicitWidth
                        onClicked: root.openExplore(modelData.key, "", root.exploreSection)
                    }
                }
            }

            StackView {
                id: stackView
                anchors.top: categoryTabs.bottom
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                onDepthChanged: if (depth === 1) root.currentSection = "home"

                initialItem: HomePage {
                    catalog: unifiedCatalog
                    roCatalog: catalogModel
                    sourceManager: root.sourceMgr
                    updateCount: root.shownUpdateCount
                    installedApps: root.installedApps
                    // Ro-ASD sürüm duyurusu: gerçek veri kaynağı Aşama 3'te bağlanacak.
                    releaseInfo: root.releaseInfo

                    onRepositoryActionRequested: sourceManager.executeRoAsdAction()
                    onReloadRequested: catalogModel.loadChannel(catalogModel.preferredChannel())
                    onUpdatesRequested: root.openSection("updates")
                    onInstalledRequested: root.openSection("installed")
                    onExploreRequested: function(category) { root.openExplore(category, "") }
                    onAppRequested: function(app) { root.openPreview(app) }
                    onInstalledAppRequested: function(app) { root.openInstalledApp(app) }
                    onLaunchRequested: function(app) { root.launchInstalledApp(app) }
                    onReleaseDetailsRequested: root.openSection("updates")
                }
            }
        }
    }

    // Uygulama önizleme paneli (sağdan).
    AppPreviewDrawer {
        id: previewDrawer
        parent: Overlay.overlay
        fedora: fedoraCatalog
        flatpak: flatpakManager
        onDetailRequested: function(app, source, install) {
            root.openUnifiedDetail(app, source, install, "Keşfet")
        }
        onLaunchRequested: function(app, source) { root.launchUnifiedApp(app, source) }
    }

    // Dar pencerede kenar çubuğu çekmecesi.
    Drawer {
        id: navDrawer
        edge: Qt.LeftEdge
        modal: true
        interactive: root.compactLayout
        width: Math.min(280, root.width - 48)
        height: root.height
        // Pencere genişleyince açık çekmece kapansın.
        Connections {
            target: root
            function onCompactLayoutChanged() { if (!root.compactLayout) navDrawer.close() }
        }
        SidebarNav {
            anchors.fill: parent
            currentSection: root.currentSection
            currentCategory: root.currentCategory
            categories: root.sidebarCategories
            installedCount: root.installedBadgeCount
            exploreCount: unifiedCatalog.totalCount > 0 ? unifiedCatalog.mainCount : -1
            flathubCount: unifiedCatalog.flathubCount > 0 ? unifiedCatalog.flathubCount : -1
            updateCount: root.shownUpdateCount
            transactionManager: transactionManager
            flatpak: flatpakManager
            catalog: unifiedCatalog
            previewTransaction: root.qaPreviewTransaction
            previewQueue: root.qaPreviewQueue
            onSectionRequested: function(section) { navDrawer.close(); root.openSection(section) }
            onCategoryRequested: function(category) { navDrawer.close(); root.openExplore(category, "") }
            onDownloadsRequested: { navDrawer.close(); root.openActiveDownload() }
        }
    }

    Component {
        id: explorePageComponent
        ExplorePage {
            catalog: unifiedCatalog
            roCatalog: catalogModel
            // N RPM: arama sonucu sayısı yalnız sorgu eşleşince gösterilir (eski sonuç yanıltmasın).
            rpmSearchCount: root.qaFakeCatalog ? 1284
                : (rpmSearchModel.activeQuery.length > 0
                   && rpmSearchModel.activeQuery === unifiedCatalog.searchText
                   && !rpmSearchModel.loading && rpmSearchModel.error.length === 0
                   ? rpmSearchModel.totalResults : -1)
            onAppRequested: function(app) { root.openPreview(app) }
            onCategoryRequested: function(category) { root.openExplore(category, "", root.exploreSection) }
            onFlathubRequested: function(query) { root.openExplore("", query, "flathub") }
            onAllPackagesRequested: function(query) {
                stackView.push(fedoraCatalogComponent, {initialQuery: query})
            }
            onReloadRequested: catalogModel.loadChannel(catalogModel.preferredChannel())
        }
    }

    Component {
        id: downloadsPageComponent

        DownloadsPage {
            packageTransactionManager: transactionManager
            onPackageRequested: function(tx) {
                // Ro-ASD yalnız "ro-asd-beta" depo kimliğiyle gelir; Fedora işlemlerinde kimlik boş
                // (kısıtsız) ya da gerçek depo kimliğidir.
                var fedoraRepo = tx.repositoryId !== "ro-asd-beta"
                stackView.push(detailPageComponent, {
                    appName: tx.packageName,
                    packageName: tx.packageName,
                    initialTransaction: tx,
                    packageRepository: fedoraRepo ? (tx.repositoryId || "") : "ro-asd",
                    categoryText: fedoraRepo ? "Fedora RPM" : "Ro-ASD",
                    summaryText: "",
                    descriptionText: "",
                    versionText: "",
                    iconUrl: ""
                })
            }

            onBackRequested: {
                stackView.pop()
            }
        }
    }

    Component {
        id: flatpakPageComponent
        FlatpakPage {
            packageTransactionManager: transactionManager
            flatpak: flatpakManager
            onBackRequested: stackView.pop()
            onAppDetailsRequested: function(appData) {
                stackView.push(flatpakDetailPageComponent, {appData: appData})
            }
        }
    }

    Component {
        id: installedSoftwarePageComponent
        InstalledSoftwarePage {
            flatpak: flatpakManager
            installedApps: root.installedApps
            onBackRequested: stackView.pop()
            onFlatpakRequested: stackView.push(flatpakPageComponent)
            onInstalledAppRequested: function(app) { root.openInstalledApp(app) }
        }
    }

    Component {
        id: settingsPageComponent
        SettingsPage {
            sourceManager: root.sourceMgr
            flatpak: flatpakManager
            packageTransactionManager: transactionManager
            initialTab: root.qaHistoryPreview ? 1 : 0
            qaSample: root.qaFakeCatalog
            onBackRequested: stackView.pop()
        }
    }

    Component {
        id: flatpakDetailPageComponent
        FlatpakDetailPage {
            id: flatpakDetail
            flatpak: flatpakManager
            onBackRequested: stackView.pop()
            onRecoveryRequested: stackView.push(flatpakPageComponent)
            onHomeRequested: root.detailHome(homeLabel)
            onCategoryRequested: function(key) { root.openExplore(key, "") }
            onSimilarRequested: function(app) { root.openPreview(app) }
            onSourceRequested: function(source) {
                root.switchDetailSource(flatpakDetail.appRecord, source, flatpakDetail.homeLabel)
            }
        }
    }

    Component {
        id: systemUpdatesPageComponent
        SystemUpdatesPage {
            updates: backgroundUpdates
            packageTransactionManager: transactionManager
            installedApps: root.installedApps
            flatpak: flatpakManager
            releaseInfo: root.releaseInfo
            onBackRequested: stackView.pop()
        }
    }

    Component {
        id: unifiedSearchPageComponent
        UnifiedSearchPage {
            catalog: catalogModel
            flatpak: flatpakManager
            onBackRequested: stackView.pop()
            onRoSelected: function(app) {
                stackView.push(detailPageComponent, {
                    appName: app.name,
                    summaryText: app.summary,
                    descriptionText: app.description,
                    categoryText: app.category,
                    versionText: app.version,
                    packageName: app.packageName,
                    iconUrl: app.iconUrl
                })
            }
            onRpmSelected: function(app) {
                stackView.push(detailPageComponent, {
                    appName: app.displayName || app.name,
                    summaryText: app.summary,
                    descriptionText: app.appDescription || app.summary,
                    screenshotUrls: app.appScreenshotUrls || [],
                    categoryText: app.appCategory || "Fedora RPM",
                    versionText: app.version,
                    packageName: app.name,
                    packageRepository: app.repository,
                    iconUrl: app.appIconUrl || ""
                })
            }
            onFlatpakSelected: function(app) {
                stackView.push(flatpakDetailPageComponent, {appData: app})
            }
        }
    }

    Component {
        id: fedoraCatalogComponent
        FedoraCatalogPage {
            packageTransactionManager: transactionManager
            onBackRequested: stackView.pop()
            onDownloadsRequested: root.openActiveDownload()
            onPackageSelected: function(name, summary, version, repository, displayName, category, iconUrl, description, screenshots) {
                stackView.push(detailPageComponent, {
                    appName: displayName || name,
                    summaryText: summary,
                    descriptionText: description || summary,
                    screenshotUrls: screenshots || [],
                    categoryText: category || "Fedora RPM",
                    versionText: version,
                    packageName: name,
                    packageRepository: repository,
                    iconUrl: iconUrl || ""
                })
            }
        }
    }

    Component {
        id: detailPageComponent

        AppDetailPage {
            id: appDetail
            packageTransactionManager: transactionManager
            repositorySourceManager: sourceManager

            onBackRequested: {
                stackView.pop()
            }
            onHomeRequested: root.detailHome(homeLabel)
            onCategoryRequested: function(key) { root.openExplore(key, "") }
            onSimilarRequested: function(app) { root.openPreview(app) }
            onSourceRequested: function(source) {
                if (appDetail.appRecord)
                    root.switchDetailSource(appDetail.appRecord, source, appDetail.homeLabel)
            }

            onDownloadsRequested: {
                stackView.push(downloadsPageComponent)
            }
        }
    }

    Component.onCompleted: {
        if (qaInstalledPreview)
            root.pushSection("installed", installedSoftwarePageComponent)
        if (qaHistoryPreview)
            root.pushSection("settings", settingsPageComponent)
        if (qaUnifiedPreview)
            root.pushSection("explore", unifiedSearchPageComponent, {initialQuery: "firefox"})
        if (qaFlatpakDetailPreview)
            flatpakManager.refresh()
        if (qaFakeCatalog)
            backgroundUpdates.loadQaSample()
        if (qaUpdatesPreview)
            root.pushSection("updates", systemUpdatesPageComponent)
        if (qaOpenDownloads)
            stackView.push(downloadsPageComponent)
        if (qaSourceSettingsPreview)
            root.pushSection("settings", settingsPageComponent)
        if (qaDrawerPreview)
            navDrawer.open()
        if (qaOpenExplore)
            root.openExplore(qaExploreCategory, "")
        if (qaSearch.length > 0)
            topSearch.text = qaSearch
        if (qaOpenPreview.length > 0 || qaOpenDetail.length > 0)
            qaAppTimer.start()
        sourceManager.refresh()
        installedRpm.refresh()

        // Birleşik katalog Flathub verisini de ister; salt okunur okuma, hiçbir kurulum yapmaz.
        if (!qaFakeCatalog && !flatpakManager.busy && !flatpakManager.loading)
            flatpakManager.refresh()
        if (!qaFakeCatalog)
            catalogModel.loadChannel(catalogModel.preferredChannel())

        // Soğuk başlangıçta bekletilen dış gezinme istekleri artık işlenebilir.
        ExternalNavigation.uiReady = true
        ExternalLinks.uiReady = true
    }
}
