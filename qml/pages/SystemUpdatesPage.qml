import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import RoStore 1.0
import "../components"

// Güncellemeler: sürüm yükseltme / çevrimdışı hazırlık kartı, özet kutusu, uygulama
// güncellemeleri, sistem paket grupları ve Flatpak durumu. Güncellemeler yalnız onayla
// hazırlanır (DNF5 tek plan → çevrimdışı hazırlık → ayrı yeniden başlatma onayı); bu sayfa
// akışı değiştirmez, yalnız sunar.
Item {
    id: page
    signal backRequested()
    readonly property int sideMargin: width < 640 ? RoTokens.spaceLg : RoTokens.spaceXl

    ThemeMetrics { id: metrics }
    ThemePalette { id: palette }
    property var updates: null
    property var packageTransactionManager: null
    // Kurulu uygulamalar: [{name, appId, iconUrl, source, packageName}] — uygulama güncellemelerini
    // sistem paketlerinden ayırmak ve simge göstermek için.
    property var installedApps: []
    property var flatpak: null
    // Yeni Ro-ASD sürümü duyurusu (yoksa null): { name, version, current, summary }
    property var releaseInfo: null
    SystemUpdateCache { id: updateCache; packageTransactionManager: page.packageTransactionManager }
    SystemOfflineUpgrade { id: offlineUpdate; transactionManager: page.packageTransactionManager }
    // Fedora sürüm yükseltmesi: yalnız Ro-ASD bir sonraki sürümün kanalını yayınladığında görünür.
    SystemReleaseUpgrade {
        id: releaseUpgrade
        transactionManager: page.packageTransactionManager
        Component.onCompleted: checkAvailability("beta")
    }
    property bool showAdvancedTools: false

    // Donanım yazılımı (LVFS / fwupd): Discover'ın fwupd arka ucunun yerine.
    FirmwareManager { id: firmware }
    property var pendingFirmware: null

    readonly property color secondaryText: Kirigami.ColorUtils.linearInterpolation(
        Kirigami.Theme.backgroundColor, Kirigami.Theme.textColor, RoMix.mixSecondaryText)
    readonly property color cardColor: Kirigami.ColorUtils.linearInterpolation(
        Kirigami.Theme.backgroundColor, Kirigami.Theme.textColor, RoTokens.opacityMixCard)

    Connections {
        target: updates
        function onSelectionChanged() {
            offlineUpdate.invalidateIfSelectionChanged(updates.selectedNevras())
            page.selectionRevision++
        }
        function onUpdatesChanged() {
            offlineUpdate.invalidateIfSelectionChanged(updates.selectedNevras())
            page.itemsRevision++
        }
        // Kurulu sürümler sonradan gelir (rpm -qa); liste yeniden okunur.
        function onDataChanged() { page.itemsRevision++ }
    }
    // Sayfa verisi değişince yeniden hesaplanan özellikler için sayaçlar.
    property int itemsRevision: 0
    property int selectionRevision: 0

    function formatCacheBytes(bytes) {
        if (bytes < 1048576)
            return (bytes / 1024).toFixed(1) + " KB"
        if (bytes < 1073741824)
            return (bytes / 1048576).toFixed(1) + " MB"
        return (bytes / 1073741824).toFixed(2) + " GB"
    }

    // Sistem paket grupları (paket adı regex'leri). Çekirdek ve sürücüler yeniden başlatma ister.
    readonly property var groupDefs: [
        { key: "cekirdek", title: "Çekirdek", detail: "Linux çekirdeği ve modülleri", re: /^kernel/, restart: true, icon: "cpu" },
        { key: "surucu", title: "Sürücüler", detail: "NVIDIA ve donanım sürücüleri", re: /nvidia|akmod|kmod|firmware|hwdata/, restart: true, icon: "video-card" },
        { key: "masaustu", title: "Masaüstü", detail: "GNOME, GTK ve Hyprland bileşenleri", re: /^(gnome|gtk|hypr|mutter|kmscon|gdm|nautilus|xdg)/, icon: "preferences-desktop" },
        { key: "yazdirma", title: "Yazdırma ve tarama", detail: "CUPS, HPLIP, Ghostscript", re: /cups|hplip|gutenprint|ghostscript|libgs|libppd|sane|ipptool/, icon: "printer" },
        { key: "ofis", title: "Ofis", detail: "LibreOffice bileşenleri", re: /libreoffice|autocorr/, icon: "x-office-document" },
        { key: "ag", title: "Ağ ve güvenlik", detail: "curl, Samba, uzak masaüstü, anahtarlar", re: /curl|smb|samba|ldb|freerdp|gpg|nss|openssl|krb|tls/, icon: "security-high" },
        { key: "diger", title: "Diğer sistem paketleri", detail: "Kitaplıklar ve araçlar", re: /./, icon: "package" }
    ]

    // Güncelleme listesi: kurulu bir uygulamaya ait paketler "uygulamalar", kalanlar gruplara düşer.
    readonly property var split: {
        const rev = page.itemsRevision
        const rows = updates ? updates.items() : []
        const byPackage = {}
        for (let i = 0; i < installedApps.length; ++i)
            if (installedApps[i].source === "rpm" && installedApps[i].packageName)
                byPackage[installedApps[i].packageName] = installedApps[i]
        const apps = []
        const groups = {}
        for (let i = 0; i < rows.length; ++i) {
            const u = rows[i]
            const app = byPackage[u.name]
            if (app) {
                apps.push({ u: u, app: app })
                continue
            }
            for (let g = 0; g < groupDefs.length; ++g) {
                if (groupDefs[g].re.test(u.name)) {
                    (groups[groupDefs[g].key] = groups[groupDefs[g].key] || []).push(u)
                    break
                }
            }
        }
        const list = []
        for (let g = 0; g < groupDefs.length; ++g)
            if (groups[groupDefs[g].key])
                list.push({ def: groupDefs[g], rows: groups[groupDefs[g].key] })
        return { apps: apps, groups: list }
    }
    readonly property int appUpdateCount: split.apps.length
    readonly property int systemUpdateCount: (updates ? updates.updateCount : 0) - appUpdateCount
    readonly property bool needsRestart: {
        for (let i = 0; i < split.groups.length; ++i)
            if (split.groups[i].def.restart)
                return true
        return false
    }
    readonly property int pendingCount: updates ? updates.updateCount : 0
    // Plan oluşturma koşulları (eski "Güncelleme planını oluştur" düğmesiyle aynı).
    readonly property bool canPlan: !offlineUpdate.busy && !offlineUpdate.outcomeUnknown
                                    && !offlineUpdate.offlineReady && !updateCache.downloading
                                    && !updates.loading && !updates.previewRunning
                                    && updateCache.transactionAvailable

    // Seçimi verilen paketlere ayarlayıp tek DNF5 planı ister. Plan onay istemeden
    // hiçbir şey indirilmez ya da kurulmaz.
    function planFor(packages) {
        updates.clearSelection()
        for (let i = 0; i < packages.length; ++i)
            updates.setSelected(packages[i].name, packages[i].architecture, true)
        pageScroll.contentY = 0
        offlineUpdate.resolve(updates.selectedNevras())
    }
    function planAll() {
        updates.selectAll()
        pageScroll.contentY = 0
        offlineUpdate.resolve(updates.selectedNevras())
    }

    Dialog {
        id: cacheClearConfirm
        parent: Overlay.overlay
        anchors.centerIn: parent
        width: Math.min(page.width - 24, 440)
        modal: true
        title: "RPM indirme önbelleğini temizle"
        standardButtons: Dialog.Yes | Dialog.No
        onAccepted: updateCache.clear()
        Label {
            width: parent.width
            wrapMode: Text.WordWrap
            text: updateCache.rpmCount + " RPM dosyası silinecek. " +
                  "Bu dosyalar daha sonra yeniden indirilmek zorunda kalabilir. " +
                  "Sistem paketleri ve DNF önbelleği etkilenmez."
        }
    }

    Dialog {
        id: downloadConfirm
        property var packageIds: []
        parent: Overlay.overlay
        anchors.centerIn: parent
        width: Math.min(page.width - 24, 460)
        modal: true
        title: "Seçilen RPM dosyalarını indir"
        standardButtons: Dialog.Yes | Dialog.No
        onAccepted: updateCache.downloadSelected(packageIds, updates.selectedDownloadBytes, updates.selectedUnknownSizes)
        Label {
            width: parent.width
            wrapMode: Text.WordWrap
            text: downloadConfirm.packageIds.length + " RPM seçili; " +
                  updateCache.countCached(downloadConfirm.packageIds) + " doğrulanmış RPM önbellekte, " +
                  (downloadConfirm.packageIds.length -
                   updateCache.countCached(downloadConfirm.packageIds)) + " RPM eksik. " +
                  "Tahmini seçili paket toplamı: " +
                  page.formatCacheBytes(updates.selectedDownloadBytes) +
                  " (bağımlılıklar ve depo verisi hariç; gerçek trafik farklı olabilir). " +
                  "Bu yalnızca indirme testidir; hiçbir RPM kurulmayacak. " +
                  "Sınırlı internet kullanıyorsan toplamı incelemeden onaylama."
        }
    }

    Dialog {
        id: firmwareConfirmation
        parent: Overlay.overlay
        anchors.centerIn: parent
        width: Math.min(page.width - 24, 530)
        modal: true
        title: "Donanım yazılımını güncelle"
        standardButtons: Dialog.Yes | Dialog.No
        onAccepted: if (page.pendingFirmware) firmware.update(page.pendingFirmware.deviceId)
        Label {
            width: parent.width
            wrapMode: Text.WordWrap
            text: {
                const f = page.pendingFirmware
                if (!f) return ""
                let lines = [f.name + ": " + (f.currentVersion || "?") + " → " + f.version]
                if (f.description) lines.push(f.description)
                lines.push("Güncelleme sürerken bilgisayarı kapatmayın ve aygıtı çıkarmayın.")
                if (f.requireAc) lines.push("Bilgisayar prize takılı olmalı.")
                if (f.needsReboot) lines.push("Güncelleme bilgisayar yeniden başlatıldığında uygulanır.")
                if (f.affectsFde) lines.push("Disk şifrelemesi (TPM ile açılan) kullanıyorsanız, kurtarma anahtarınızın elinizde olduğundan emin olun.")
                return lines.join("\n\n")
            }
        }
    }

    Dialog {
        id: offlinePrepareConfirmation
        parent: Overlay.overlay
        anchors.centerIn: parent
        width: Math.min(page.width - 24, 530)
        modal: true
        title: "Sistem güncellemesini çevrimdışı hazırla"
        standardButtons: Dialog.Yes | Dialog.No
        onAccepted: offlineUpdate.stageOffline()
        Label {
            width: parent.width
            wrapMode: Text.WordWrap
            text: "DNF5 tarafından çözülen TEK işlem planı: " +
                  offlineUpdate.planCount + " işlem; " +
                  offlineUpdate.removalCount + " paket kaldırma; " +
                  (offlineUpdate.kernelAffected ? "KERNEL DEĞİŞİKLİĞİ VAR. " : "") +
                  "Yaklaşık " + page.formatCacheBytes(offlineUpdate.planBytes) +
                  " indirme. " +
                  "Paket kaldırmaları dahil bütün DNF5 planını incelemiş olmalısın. " +
                  "İndirilen paketler çevrimdışı uygulama için hazırlanacak. " +
                  "Şimdi RPM KURULMAZ ve bilgisayar YENİDEN BAŞLATILMAZ; güncellemeler " +
                  "bilgisayar bir sonraki kez yeniden başlatıldığında kurulur. " +
                  "İndirme miktarı Uygulama Mağazası'nın bağımsız RPM önbelleğinden düşülmemiştir. " +
                  "Hazırlamayı onaylıyor musun?"
        }
    }

    Dialog {
        id: recoveryConfirm
        parent: Overlay.overlay
        anchors.centerIn: parent
        modal: true
        width: Math.min(page.width - 24, 520)
        title: "Çevrimdışı işlem kurtarma kaydını temizle"
        standardButtons: Dialog.Yes | Dialog.No
        onAccepted: offlineUpdate.acknowledgeRecovery()
        Label {
            width: parent.width
            wrapMode: Text.WordWrap
            text: "Sistem yeniden başlatıldı ve DNF5 bekleyen işlem işareti bulunamadı. " +
                  "Bu, güncellemenin başarılı olduğunu KANITLAMAZ. " +
                  "dnf5 offline log ve dnf5 history çıktısını kontrol ettiyseniz " +
                  "yalnızca Uygulama Mağazası kurtarma kilidini kaldırmayı onaylayabilirsiniz. " +
                  "Bu işlem geçmişini geri almaz veya herhangi bir RPM kurmaz."
        }
    }

    Dialog {
        id: offlineRebootConfirmation
        parent: Overlay.overlay
        anchors.centerIn: parent
        modal: true
        width: Math.min(page.width - 24, 540)
        title: "Yeniden başlat ve çevrimdışı güncellemeyi uygula"
        standardButtons: Dialog.Yes | Dialog.No
        onAccepted: offlineUpdate.requestConfirmedReboot()
        Label {
            width: parent.width
            wrapMode: Text.WordWrap
            text: "UYARI: Bu işlem yönetici onayı isteyebilir ve bilgisayarı hemen " +
                  "yeniden başlatarak DNF5'in hazırladığı bütün RPM değişikliklerini " +
                  "çevrimdışı uygulamaya başlayabilir. Bütün çalışmalarını kaydet, " +
                  "güç ve internet bağlantını kontrol et. İşlem sırasında zorla " +
                  "kapatma yapma. Yeniden başlatmayı şimdi başlatmak istiyor musun?"
        }
    }

    Dialog {
        id: discardOfflineConfirmation
        parent: Overlay.overlay
        anchors.centerIn: parent
        modal: true
        width: Math.min(page.width - 24, 530)
        title: "Hazırlanmış çevrimdışı güncellemeyi iptal et"
        standardButtons: Dialog.Yes | Dialog.No
        onAccepted: offlineUpdate.discardPreparedOffline()
        Label {
            width: parent.width
            wrapMode: Text.WordWrap
            text: "DNF5 tarafından önceden hazırlanmış sistem güncellemesi " +
                  "ve bu işleme ait indirilen DNF5 paket dosyaları temizlenecek. " +
                  "Yeniden indirme gerekebilir. Uygulama Mağazası'nın bağımsız RPM önbelleği " +
                  "ve şu anda kurulu paketler etkilenmez. " +
                  "Yalnızca temizleme sonucu DNF5 tarafından doğrulanırsa " +
                  "güvenlik kaydı kaldırılır. İptal etmeyi onaylıyor musun?"
        }
    }

    Dialog {
        id: releasePrepareConfirmation
        parent: Overlay.overlay
        anchors.centerIn: parent
        width: Math.min(page.width - 24, 540)
        modal: true
        title: releaseUpgrade.targetLabel + " yükseltmesini indir"
        standardButtons: Dialog.Yes | Dialog.No
        onAccepted: releaseUpgrade.stageOffline()
        Label {
            width: parent.width
            wrapMode: Text.WordWrap
            text: "Yaklaşık " + page.formatCacheBytes(releaseUpgrade.planBytes) + " indirilecek. " +
                  releaseUpgrade.planCount + " paket değişecek" +
                  (releaseUpgrade.removalCount > 0
                       ? ", " + releaseUpgrade.removalCount + " paket kaldırılacak: " + releaseUpgrade.removalText
                       : "") + ". " +
                  "İndirme sırasında bilgisayarı kullanmaya devam edebilirsin; şimdi hiçbir şey kurulmaz. " +
                  "Yükseltme, ayrıca onay verdiğin yeniden başlatmada uygulanır."
        }
    }

    Dialog {
        id: releaseRebootConfirmation
        parent: Overlay.overlay
        anchors.centerIn: parent
        modal: true
        width: Math.min(page.width - 24, 540)
        title: "Yeniden başlat ve " + releaseUpgrade.targetLabel + " sürümüne geç"
        standardButtons: Dialog.Yes | Dialog.No
        onAccepted: releaseUpgrade.requestConfirmedReboot()
        Label {
            width: parent.width
            wrapMode: Text.WordWrap
            text: "Bilgisayar yeniden başlayacak ve yükseltme uygulanacak. Bu, internet hızından " +
                  "bağımsız olarak uzun sürebilir. Çalışmalarını kaydet, dizüstü bilgisayarı prize tak " +
                  "ve işlem bitene kadar kapatma. Şimdi yeniden başlatılsın mı?"
        }
    }

    Dialog {
        id: releaseDiscardConfirmation
        parent: Overlay.overlay
        anchors.centerIn: parent
        modal: true
        width: Math.min(page.width - 24, 520)
        title: "Hazırlanan yükseltmeyi iptal et"
        standardButtons: Dialog.Yes | Dialog.No
        onAccepted: releaseUpgrade.discardPrepared()
        Label {
            width: parent.width
            wrapMode: Text.WordWrap
            text: "İndirilen " + releaseUpgrade.targetLabel + " paketleri silinecek ve sistem " +
                  releaseUpgrade.currentLabel + " olarak kalacak. İptal edilsin mi?"
        }
    }

    Component.onCompleted: {
        if (updates && !updates.checked && !updates.loading)
            updates.refresh()
        firmware.refresh()
    }

    // Tek bir güncelleme satırı gövdesi için ortak parçalar.
    Flickable {
        id: pageScroll
        anchors.fill: parent
        clip: true
        contentWidth: width
        contentHeight: pageContent.implicitHeight + RoTokens.spaceLg * 2
        flickableDirection: Flickable.VerticalFlick
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar {
            policy: ScrollBar.AsNeeded
        }

        ColumnLayout {
            id: pageContent
            x: page.sideMargin
            y: RoTokens.spaceLg
            width: Math.max(0, pageScroll.width - page.sideMargin * 2)
            spacing: RoTokens.spaceXl

            // Başlık
            RowLayout {
                Layout.fillWidth: true
                spacing: RoTokens.spaceMd
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: Kirigami.Units.smallSpacing / 2
                    Kirigami.Heading {
                        level: 1
                        text: "Güncellemeler"
                        font.bold: true
                    }
                    Label {
                        Layout.fillWidth: true
                        text: updates.loading ? "Sistem güncellemeleri denetleniyor..."
                              : updates.checked
                                ? "Son denetim: " + Qt.formatDateTime(updates.lastChecked, "HH:mm") + " · dnf ve Flatpak"
                                : "Henüz güncelleme denetlenmedi."
                        color: page.secondaryText
                        wrapMode: Text.WordWrap
                    }
                }
                Button {
                    icon.name: "view-refresh"
                    text: pageContent.width < 530 ? "Denetle" : "Yeniden denetle"
                    Accessible.name: "Yeniden denetle"
                    enabled: !updates.loading
                    onClicked: {
                        updates.refresh()
                        firmware.refresh()
                        if (page.flatpak && page.flatpak.available && !page.flatpak.busy && !page.flatpak.loading)
                            page.flatpak.refresh()
                    }
                }
                Button {
                    flat: true
                    text: page.showAdvancedTools ? "Gelişmiş araçları gizle" : "Gelişmiş"
                    Accessible.name: page.showAdvancedTools
                        ? "Gelişmiş seçenekleri gizle" : "Gelişmiş seçenekleri göster"
                    onClicked: page.showAdvancedTools = !page.showAdvancedTools
                }
            }

            NoteBox {
                Layout.fillWidth: true
                warning: true
                iconName: "dialog-warning"
                text: updates.error
            }

            // Fedora sürüm yükseltme kartı: SystemReleaseUpgrade durumuna bağlıdır.
            CardFrame {
                id: releaseCard
                Layout.fillWidth: true
                // Yalnız akış başladıktan sonra; yeni sürümü ReleaseAnnouncement duyurur.
                visible: releaseUpgrade.busy || releaseUpgrade.offlineReady || releaseUpgrade.message.length > 0
                         || releaseUpgrade.outcomeUnknown || releaseUpgrade.completed
                padding: RoTokens.spaceLg
                radius: RoTokens.radiusLg

                ColumnLayout {
                    anchors.fill: parent
                    spacing: RoTokens.spaceSm
                    Label {
                        text: "SÜRÜM YÜKSELTME"
                        font: Kirigami.Theme.smallFont
                        color: Kirigami.Theme.highlightColor
                    }
                    Kirigami.Heading {
                        level: 3
                        Layout.fillWidth: true
                        wrapMode: Text.WordWrap
                        text: releaseUpgrade.completed ? "Yükseltme tamamlandı"
                              : releaseUpgrade.outcomeUnknown ? "Yükseltme uygulanmadı"
                              : releaseUpgrade.offlineReady ? "Yeniden başlatmaya hazır"
                              : releaseUpgrade.preparing ? releaseUpgrade.targetLabel + " indiriliyor"
                              : releaseUpgrade.ready ? releaseUpgrade.targetLabel + " planı hazır"
                              : releaseUpgrade.busy ? "Yükseltme hesaplanıyor"
                              : releaseUpgrade.targetLabel + " yayında"
                    }
                    Label {
                        Layout.fillWidth: true
                        text: releaseUpgrade.message.length > 0 ? releaseUpgrade.message
                              : "Şu an " + releaseUpgrade.currentLabel + " kullanıyorsun. Önce ne değişeceğini "
                                + "görürsün; onaylamadan hiçbir şey indirilmez ya da kurulmaz."
                        wrapMode: Text.WordWrap
                        color: page.secondaryText
                    }
                    ProgressBar {
                        Layout.fillWidth: true
                        visible: releaseUpgrade.preparing || (releaseUpgrade.busy && !releaseUpgrade.ready)
                        indeterminate: !releaseUpgrade.preparing
                        from: 0
                        to: 100
                        value: releaseUpgrade.progressPercent
                    }
                    Flow {
                        Layout.fillWidth: true
                        spacing: RoTokens.spaceSm
                        ThemedActionButton {
                            visible: releaseUpgrade.available && !releaseUpgrade.busy && !releaseUpgrade.offlineReady
                                     && !releaseUpgrade.outcomeUnknown
                            accented: true
                            text: "Neler değişeceğini göster"
                            onClicked: releaseUpgrade.resolve()
                        }
                        ThemedActionButton {
                            visible: releaseUpgrade.ready
                            accented: true
                            text: "İndir ve hazırla"
                            enabled: releaseUpgrade.ready && !releaseUpgrade.unsafePlan
                            onClicked: releasePrepareConfirmation.open()
                        }
                        ThemedActionButton {
                            visible: releaseUpgrade.busy && !releaseUpgrade.preparing
                                     && (releaseUpgrade.ready || releaseUpgrade.unsafePlan)
                            text: "Vazgeç"
                            onClicked: releaseUpgrade.abandonPlan()
                        }
                        ThemedActionButton {
                            visible: releaseUpgrade.offlineReady
                            accented: true
                            text: releaseUpgrade.rebootRequestRunning ? "Yeniden başlatılıyor..."
                                                                      : "Yeniden başlat ve yükselt"
                            enabled: !releaseUpgrade.rebootRequestRunning
                            onClicked: releaseRebootConfirmation.open()
                        }
                        ThemedActionButton {
                            visible: releaseUpgrade.offlineReady
                            text: "Yükseltmeyi iptal et"
                            enabled: !releaseUpgrade.rebootRequestRunning
                            onClicked: releaseDiscardConfirmation.open()
                        }
                        ThemedActionButton {
                            visible: releaseUpgrade.outcomeUnknown
                            text: "Kalanları temizle"
                            enabled: !releaseUpgrade.busy
                            onClicked: releaseDiscardConfirmation.open()
                        }
                        ThemedActionButton {
                            visible: releaseUpgrade.outcomeUnknown
                            text: "Kaydı kapat"
                            enabled: !releaseUpgrade.busy
                            onClicked: releaseUpgrade.acknowledgeNotApplied()
                        }
                    }
                    Button {
                        visible: (releaseUpgrade.ready || releaseUpgrade.unsafePlan || releaseUpgrade.preparing)
                                 && releaseUpgrade.planCount > 0
                        flat: true
                        icon.name: releasePlanView.visible ? "arrow-down" : "arrow-right"
                        text: releasePlanView.visible ? "Ayrıntıları gizle"
                                                      : "Ayrıntıları göster (" + releaseUpgrade.planCount + " paket)"
                        onClicked: releasePlanView.visible = !releasePlanView.visible
                    }
                    ScrollView {
                        id: releasePlanView
                        visible: false
                        Layout.fillWidth: true
                        Layout.preferredHeight: Kirigami.Units.gridUnit * 12
                        TextArea {
                            readOnly: true
                            wrapMode: Text.NoWrap
                            text: releaseUpgrade.planText
                            font.family: "monospace"
                        }
                    }
                }
            }

            // Sürüm yükseltme / çevrimdışı hazırlık kartı: SystemOfflineUpgrade durumuna bağlıdır.
            CardFrame {
                id: stageCard
                Layout.fillWidth: true
                readonly property bool active: offlineUpdate.busy || offlineUpdate.ready
                                               || offlineUpdate.offlineReady || offlineUpdate.preparing
                                               || offlineUpdate.outcomeUnknown
                                               || offlineUpdate.message.length > 0
                visible: active
                padding: RoTokens.spaceLg
                radius: RoTokens.radiusLg

                RowLayout {
                    anchors.fill: parent
                    spacing: RoTokens.spaceLg

                    Item {
                        Layout.preferredWidth: Kirigami.Units.gridUnit * 4.5
                        Layout.preferredHeight: Layout.preferredWidth
                        Layout.alignment: Qt.AlignTop
                        ProgressRing {
                            anchors.fill: parent
                            value: offlineUpdate.offlineReady ? 1
                                   : offlineUpdate.preparing ? offlineUpdate.progressPercent / 100
                                   : offlineUpdate.ready ? 1 : 0
                            indeterminate: offlineUpdate.busy && !offlineUpdate.preparing
                                           && !offlineUpdate.ready && !offlineUpdate.offlineReady
                            lineWidth: 6
                        }
                        Label {
                            anchors.centerIn: parent
                            text: offlineUpdate.preparing ? offlineUpdate.progressPercent + "%"
                                  : offlineUpdate.offlineReady ? "✓" : ""
                            font.bold: true
                            font.pointSize: Kirigami.Theme.defaultFont.pointSize * 1.2
                        }
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: RoTokens.spaceSm
                        Label {
                            text: "SİSTEM GÜNCELLEMESİ"
                            font: Kirigami.Theme.smallFont
                            color: Kirigami.Theme.highlightColor
                        }
                        Kirigami.Heading {
                            level: 3
                            Layout.fillWidth: true
                            wrapMode: Text.WordWrap
                            text: offlineUpdate.outcomeUnknown ? "Önceki işlemin sonucu kesinleşmedi"
                                  : offlineUpdate.offlineReady ? "Yeniden başlatmaya hazır"
                                  : offlineUpdate.preparing ? "Güncelleme dosyaları indiriliyor"
                                  : offlineUpdate.ready ? "Güncelleme planı hazır"
                                  : "Güncelleme planı hazırlanıyor"
                        }
                        Label {
                            Layout.fillWidth: true
                            visible: offlineUpdate.message.length > 0
                            text: offlineUpdate.message
                            wrapMode: Text.WordWrap
                            color: page.secondaryText
                        }
                        Label {
                            Layout.fillWidth: true
                            visible: offlineUpdate.preparing
                            text: "DNF5 indirilen veri: " + page.formatCacheBytes(offlineUpdate.downloadedBytes)
                                  + " / tahmini " + page.formatCacheBytes(offlineUpdate.planBytes)
                                  + " (%" + offlineUpdate.progressPercent + "). "
                                  + "Gerçek aktarılan miktar DNF5'in bildirdiği değerlere dayanır."
                            wrapMode: Text.WordWrap
                            color: page.secondaryText
                            font: Kirigami.Theme.smallFont
                        }
                        Label {
                            Layout.fillWidth: true
                            visible: offlineUpdate.offlineReady
                            text: "Çevrimdışı hazırlama kaydı oluşturuldu. Şimdi kurulum yapılmadı. "
                                  + "Yeniden başlatma, geçmiş ve kurtarma kontrolü ayrı onay gerektirir; "
                                  + "DNF5 durumunu doğrulamadan bir kez daha hazırlama başlatmayın. "
                                  + "Hazırlanan işlemi ayrıca başlatmak isterseniz terminalde "
                                  + "sudo dnf5 offline reboot komutu kullanılır. "
                                  + "Bu komut bilgisayarı yeniden başlatıp güncelleme işlemini uygulamaya başlayabilir; "
                                  + "kullanmadan önce çalışmalarınızı kaydedin."
                            wrapMode: Text.WordWrap
                            font: Kirigami.Theme.smallFont
                        }

                        // Eylemler (eski akışla aynı koşullar ve onaylar)
                        Flow {
                            Layout.fillWidth: true
                            spacing: RoTokens.spaceSm
                            ThemedActionButton {
                                visible: offlineUpdate.ready || offlineUpdate.preparing
                                accented: true
                                text: "Güncelleme dosyalarını hazırla"
                                enabled: offlineUpdate.ready && !offlineUpdate.preparing
                                         && !offlineUpdate.checkingPreparation && !offlineUpdate.unsafePlan
                                onClicked: offlinePrepareConfirmation.open()
                            }
                            ThemedActionButton {
                                visible: offlineUpdate.ready && !offlineUpdate.preparing
                                text: "Planı iptal et"
                                onClicked: offlineUpdate.abandonPlan()
                            }
                            ThemedActionButton {
                                visible: offlineUpdate.preparing
                                text: "İptal iste"
                                onClicked: offlineUpdate.requestCancellation()
                            }
                            ThemedActionButton {
                                visible: offlineUpdate.offlineReady
                                accented: true
                                text: offlineUpdate.rebootRequestRunning
                                      ? "Yeniden başlatma isteği yürütülüyor..."
                                      : "Yeniden başlat ve güncellemeleri uygula"
                                enabled: offlineUpdate.offlineReady
                                         && !offlineUpdate.rebootRequestRunning
                                         && !offlineUpdate.outcomeUnknown
                                         && !offlineUpdate.clearingPrepared
                                onClicked: offlineRebootConfirmation.open()
                            }
                            ThemedActionButton {
                                visible: offlineUpdate.offlineReady
                                text: offlineUpdate.clearingPrepared
                                      ? "Çevrimdışı hazırlık temizleniyor..."
                                      : "Hazırlanmış güncellemeyi iptal et"
                                enabled: !offlineUpdate.clearingPrepared
                                         && !offlineUpdate.rebootRequestRunning
                                         && !offlineUpdate.outcomeUnknown
                                onClicked: discardOfflineConfirmation.open()
                            }
                            ThemedActionButton {
                                visible: offlineUpdate.outcomeUnknown
                                text: "Kurtarma durumunu denetle"
                                onClicked: offlineUpdate.recheckRecovery()
                            }
                            ThemedActionButton {
                                visible: offlineUpdate.outcomeUnknown
                                text: "Kaydı onayla ve kilidi kaldır"
                                enabled: offlineUpdate.recoveryVerified
                                onClicked: recoveryConfirm.open()
                            }
                        }

                        // Plan ayrıntıları
                        Button {
                            visible: offlineUpdate.ready || offlineUpdate.preparing || offlineUpdate.offlineReady
                            flat: true
                            icon.name: planView.visible ? "arrow-down" : "arrow-right"
                            text: planView.visible ? "Plan ayrıntılarını gizle" : "Plan ayrıntılarını göster ("
                                                     + offlineUpdate.planCount + " işlem)"
                            onClicked: planView.visible = !planView.visible
                        }
                        ScrollView {
                            id: planView
                            visible: false
                            Layout.fillWidth: true
                            Layout.preferredHeight: Kirigami.Units.gridUnit * 12
                            TextArea {
                                text: offlineUpdate.planText
                                readOnly: true
                                selectByMouse: true
                                wrapMode: TextEdit.NoWrap
                                font: Kirigami.Theme.fixedWidthFont
                            }
                        }
                    }
                }
            }

            // Ro-ASD sürüm duyurusu: çevrimdışı hazırlık sürmüyorsa görünür.
            ReleaseAnnouncement {
                Layout.fillWidth: true
                visible: hasInfo && !dismissed && !stageCard.active && !releaseCard.visible
                // QA önizlemesi (page.releaseInfo) yoksa gerçek veri SystemReleaseUpgrade'den gelir.
                releaseInfo: page.releaseInfo ? page.releaseInfo
                             : releaseUpgrade.available ? {
                                   name: releaseUpgrade.targetLabel,
                                   version: releaseUpgrade.targetRelease,
                                   current: releaseUpgrade.currentRelease,
                                   summary: "Şu an " + releaseUpgrade.currentLabel + " kullanıyorsun. "
                                            + "Uygulamaların, dosyaların ve ayarların korunur."
                               }
                             : null
                onDetailsRequested: {
                    if (!page.releaseInfo)
                        releaseUpgrade.resolve()
                    pageScroll.contentY = 0
                }
            }

            // Özet kutusu
            CardFrame {
                Layout.fillWidth: true
                padding: RoTokens.spaceLg
                visible: updates.checked && !updates.loading
                implicitHeight: summaryLayout.implicitHeight + RoTokens.spaceLg * 2

                RowLayout {
                    id: summaryLayout
                    anchors.fill: parent
                    spacing: RoTokens.spaceLg

                    Rectangle {
                        Layout.preferredWidth: Kirigami.Units.gridUnit * 3.2
                        Layout.preferredHeight: Layout.preferredWidth
                        radius: width / 2
                        color: Kirigami.ColorUtils.linearInterpolation(
                            Kirigami.Theme.backgroundColor,
                            page.pendingCount > 0 ? Kirigami.Theme.highlightColor
                                                  : Kirigami.Theme.positiveTextColor, 0.16)
                        Label {
                            anchors.centerIn: parent
                            visible: page.pendingCount > 0
                            text: page.pendingCount
                            font.bold: true
                            font.pointSize: Kirigami.Theme.defaultFont.pointSize * 1.2
                        }
                        Kirigami.Icon {
                            anchors.centerIn: parent
                            visible: page.pendingCount === 0
                            width: Kirigami.Units.iconSizes.medium
                            height: width
                            source: "emblem-ok-symbolic"
                            isMask: true
                            color: Kirigami.Theme.positiveTextColor
                        }
                    }
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: Kirigami.Units.smallSpacing / 2
                        Label {
                            text: page.pendingCount > 0 ? page.pendingCount + " güncelleme hazır" : "Sistem güncel"
                            font.bold: true
                            font.pointSize: Kirigami.Theme.defaultFont.pointSize * 1.15
                        }
                        Label {
                            Layout.fillWidth: true
                            wrapMode: Text.WordWrap
                            color: page.secondaryText
                            text: page.pendingCount > 0
                                  ? page.appUpdateCount + " uygulama · " + page.systemUpdateCount + " sistem paketi"
                                    + (page.needsRestart ? " · yeniden başlatma gerekir" : "")
                                  : "Etkin depolarda kurulu RPM paketleri için güncelleme adayı bulunamadı."
                        }
                        Label {
                            Layout.fillWidth: true
                            visible: page.pendingCount > 0
                            wrapMode: Text.WordWrap
                            color: page.secondaryText
                            font: Kirigami.Theme.smallFont
                            text: {
                                const rev = page.selectionRevision
                                return updates.selectedCount + " paket seçili"
                                    + (updates.selectedCount > 0
                                       ? " · tahmini indirme " + page.formatCacheBytes(updates.selectedDownloadBytes)
                                         + (updates.selectedUnknownSizes > 0 ? " (bazı boyutlar bilinmiyor)" : "")
                                       : "")
                            }
                        }
                    }
                    ColumnLayout {
                        visible: page.pendingCount > 0
                        spacing: RoTokens.spaceXs
                        ThemedActionButton {
                            accented: true
                            text: "Tümünü güncelle"
                            Layout.minimumWidth: Kirigami.Units.gridUnit * 9
                            Layout.preferredHeight: Kirigami.Units.gridUnit * 2.4
                            enabled: page.canPlan && page.pendingCount > 0
                            onClicked: page.planAll()
                        }
                        ThemedActionButton {
                            visible: updates.selectedCount > 0 && updates.selectedCount < page.pendingCount
                            text: "Seçilenleri güncelle (" + updates.selectedCount + ")"
                            Layout.fillWidth: true
                            enabled: page.canPlan
                            onClicked: { pageScroll.contentY = 0; offlineUpdate.resolve(updates.selectedNevras()) }
                        }
                        Button {
                            visible: updates.selectedCount > 0
                            flat: true
                            text: "Seçimi temizle"
                            Layout.fillWidth: true
                            onClicked: updates.clearSelection()
                        }
                    }
                }
            }

            // Uygulamalar
            ColumnLayout {
                Layout.fillWidth: true
                visible: page.appUpdateCount > 0
                spacing: RoTokens.spaceMd
                RowLayout {
                    spacing: RoTokens.spaceSm
                    Kirigami.Heading { level: 2; text: "Uygulamalar" }
                    Label { text: page.appUpdateCount; color: page.secondaryText }
                }
                Repeater {
                    model: page.split.apps
                    delegate: Rectangle {
                        id: appRow
                        required property var modelData
                        readonly property bool selected: {
                            const rev = page.selectionRevision
                            return updates.isSelected(modelData.u.name, modelData.u.architecture)
                        }
                        Layout.fillWidth: true
                        implicitHeight: appLayout.implicitHeight + RoTokens.spaceMd * 2
                        radius: RoTokens.radiusMd
                        color: page.cardColor
                        RowLayout {
                            id: appLayout
                            anchors.fill: parent
                            anchors.margins: RoTokens.spaceMd
                            spacing: RoTokens.spaceMd
                            CheckBox {
                                checked: appRow.selected
                                onToggled: updates.setSelected(appRow.modelData.u.name,
                                                               appRow.modelData.u.architecture, checked)
                                Accessible.name: appRow.modelData.app.name + " güncellemesini seç"
                            }
                            AppIconFrame {
                                Layout.preferredWidth: Kirigami.Units.iconSizes.large
                                Layout.preferredHeight: Layout.preferredWidth
                                round: false
                                iconUrl: appRow.modelData.app.iconUrl
                                appName: appRow.modelData.app.name
                            }
                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: Kirigami.Units.smallSpacing / 2
                                Label {
                                    Layout.fillWidth: true
                                    text: appRow.modelData.app.name
                                    font.bold: true
                                    elide: Text.ElideRight
                                }
                                Label {
                                    Layout.fillWidth: true
                                    text: (appRow.modelData.u.installedVersion.length > 0
                                           ? appRow.modelData.u.installedVersion : "?")
                                          + "  →  " + appRow.modelData.u.version
                                    font: Kirigami.Theme.smallFont
                                    color: page.secondaryText
                                    elide: Text.ElideRight
                                }
                            }
                            Label {
                                visible: pageContent.width > 560
                                text: appRow.modelData.u.repository
                                font: Kirigami.Theme.smallFont
                                color: page.secondaryText
                            }
                            ThemedActionButton {
                                text: "Güncelle"
                                enabled: page.canPlan
                                onClicked: page.planFor([appRow.modelData.u])
                            }
                        }
                    }
                }
            }

            // Sistem güncellemeleri
            ColumnLayout {
                Layout.fillWidth: true
                visible: page.split.groups.length > 0
                spacing: RoTokens.spaceMd
                Kirigami.Heading { level: 2; text: "Sistem güncellemeleri" }
                Repeater {
                    model: page.split.groups
                    delegate: Rectangle {
                        id: group
                        required property var modelData
                        property bool expanded: false
                        Layout.fillWidth: true
                        implicitHeight: groupColumn.implicitHeight
                        radius: RoTokens.radiusMd
                        color: page.cardColor
                        clip: true

                        ColumnLayout {
                            id: groupColumn
                            width: parent.width
                            spacing: 0

                            AbstractButton {
                                id: groupHeader
                                Layout.fillWidth: true
                                implicitHeight: Math.max(Kirigami.Units.gridUnit * 3.4, headerRow.implicitHeight + RoTokens.spaceMd * 2)
                                hoverEnabled: true
                                Accessible.name: group.modelData.def.title + ", " + group.modelData.rows.length + " paket"
                                onClicked: group.expanded = !group.expanded
                                background: Rectangle {
                                    color: Kirigami.ColorUtils.linearInterpolation(
                                        Kirigami.Theme.backgroundColor, Kirigami.Theme.textColor,
                                        groupHeader.down ? RoTokens.opacityMixPressed
                                                         : (groupHeader.hovered ? RoTokens.opacityHover : 0))
                                    opacity: groupHeader.hovered || groupHeader.down ? 1 : 0
                                }
                                contentItem: RowLayout {
                                    id: headerRow
                                    spacing: RoTokens.spaceMd
                                    Rectangle {
                                        Layout.leftMargin: RoTokens.spaceLg
                                        Layout.preferredWidth: Kirigami.Units.gridUnit * 2.2
                                        Layout.preferredHeight: Layout.preferredWidth
                                        radius: RoTokens.radiusSm
                                        color: Kirigami.ColorUtils.linearInterpolation(
                                            Kirigami.Theme.backgroundColor, Kirigami.Theme.highlightColor, RoMix.mixTint)
                                        Kirigami.Icon {
                                            anchors.centerIn: parent
                                            width: Kirigami.Units.iconSizes.smallMedium
                                            height: width
                                            source: group.modelData.def.icon
                                            fallback: "package"
                                            isMask: true
                                            color: Kirigami.Theme.highlightColor
                                        }
                                    }
                                    ColumnLayout {
                                        Layout.fillWidth: true
                                        spacing: 0
                                        Label {
                                            text: group.modelData.def.title
                                            font.bold: true
                                            Layout.fillWidth: true
                                            elide: Text.ElideRight
                                        }
                                        Label {
                                            text: group.modelData.def.detail
                                            font: Kirigami.Theme.smallFont
                                            color: page.secondaryText
                                            Layout.fillWidth: true
                                            elide: Text.ElideRight
                                        }
                                    }
                                    Tag {
                                        visible: !!group.modelData.def.restart
                                        text: "Yeniden başlatma"
                                        kind: "warning"
                                    }
                                    Tag { text: group.modelData.rows.length + " paket" }
                                    Kirigami.Icon {
                                        Layout.rightMargin: RoTokens.spaceLg
                                        Layout.preferredWidth: Kirigami.Units.iconSizes.small
                                        Layout.preferredHeight: Layout.preferredWidth
                                        source: group.expanded ? "arrow-down" : "arrow-right"
                                        isMask: true
                                        color: page.secondaryText
                                    }
                                }
                            }

                            Repeater {
                                model: group.expanded ? group.modelData.rows : []
                                delegate: RowLayout {
                                    id: pkgRow
                                    required property var modelData
                                    readonly property bool selected: {
                                        const rev = page.selectionRevision
                                        return updates.isSelected(modelData.name, modelData.architecture)
                                    }
                                    Layout.fillWidth: true
                                    Layout.leftMargin: RoTokens.spaceMd
                                    Layout.rightMargin: RoTokens.spaceLg
                                    spacing: RoTokens.spaceMd
                                    CheckBox {
                                        checked: pkgRow.selected
                                        onToggled: updates.setSelected(pkgRow.modelData.name,
                                                                       pkgRow.modelData.architecture, checked)
                                        Accessible.name: pkgRow.modelData.name + " güncellemesini seç"
                                    }
                                    Label {
                                        Layout.fillWidth: true
                                        text: pkgRow.modelData.name + "." + pkgRow.modelData.architecture
                                        font: Kirigami.Theme.fixedWidthFont
                                        elide: Text.ElideRight
                                    }
                                    Label {
                                        text: (pkgRow.modelData.installedVersion.length > 0
                                               ? pkgRow.modelData.installedVersion : "?")
                                              + "  →  " + pkgRow.modelData.version
                                        font: Kirigami.Theme.smallFont
                                        color: page.secondaryText
                                        visible: pageContent.width > 640
                                    }
                                    Label {
                                        text: pkgRow.modelData.repository
                                        font: Kirigami.Theme.smallFont
                                        color: page.secondaryText
                                        visible: pageContent.width > 820
                                    }
                                }
                            }
                            Item { Layout.preferredHeight: group.expanded ? RoTokens.spaceSm : 0 }
                        }
                    }
                }
            }

            // Flatpak
            ColumnLayout {
                Layout.fillWidth: true
                spacing: RoTokens.spaceMd
                Kirigami.Heading { level: 2; text: "Flatpak" }
                CardFrame {
                    Layout.fillWidth: true
                    padding: RoTokens.spaceMd
                    RowLayout {
                        anchors.fill: parent
                        spacing: RoTokens.spaceMd
                        Tag { text: "FP"; kind: "accent" }
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: Kirigami.Units.smallSpacing / 2
                            Label {
                                Layout.fillWidth: true
                                font.bold: true
                                wrapMode: Text.WordWrap
                                text: !page.flatpak || !page.flatpak.available
                                      ? "Flatpak bu sistemde kullanılamıyor"
                                      : page.flatpak.updates.length === 0
                                        ? "Flatpak uygulamaları güncel"
                                        : page.flatpak.updates.length + " Flatpak uygulamasının güncellemesi var"
                            }
                            Label {
                                Layout.fillWidth: true
                                wrapMode: Text.WordWrap
                                color: page.secondaryText
                                font: Kirigami.Theme.smallFont
                                text: !page.flatpak || !page.flatpak.available ? ""
                                      : page.flatpak.updatingAll || page.flatpak.busy || page.flatpak.verifying
                                        ? (page.flatpak.operationName + " · " + page.flatpak.operationStage)
                                      : page.flatpak.outcomeUnknown
                                        ? "Önceki Flatpak işleminin sonucu doğrulanmadı. Flatpak sayfasından denetleyin."
                                      : page.flatpak.updates.length === 0
                                        ? "Kurulu Flatpak uygulamaları için bekleyen güncelleme bildirilmedi."
                                        : "Uygulamalar ve gerektirdikleri çalışma ortamları birlikte güncellenir; "
                                          + "sistem kapsamındakiler için yönetici onayı istenebilir."
                            }
                        }
                        // Discover'ın yerine: tüm kapsamlarda uygulama + runtime güncellemesi,
                        // ardından kullanılmayan runtime temizliği (FlatpakManager.updateAll).
                        ThemedActionButton {
                            visible: !!page.flatpak && page.flatpak.available
                                     && page.flatpak.updates.length > 0
                            text: page.flatpak && page.flatpak.updatingAll ? "Güncelleniyor…" : "Tümünü güncelle"
                            accented: true
                            enabled: !!page.flatpak && !page.flatpak.busy && !page.flatpak.loading
                                     && !page.flatpak.verifying && !page.flatpak.outcomeUnknown
                                     && !page.flatpak.updatingAll
                            onClicked: page.flatpak.updateAll()
                        }
                    }
                }
                Repeater {
                    model: page.flatpak && page.flatpak.available ? page.flatpak.updates : []
                    delegate: Rectangle {
                        id: fpRow
                        required property var modelData
                        Layout.fillWidth: true
                        implicitHeight: fpLayout.implicitHeight + RoTokens.spaceMd * 2
                        radius: RoTokens.radiusMd
                        color: page.cardColor
                        RowLayout {
                            id: fpLayout
                            anchors.fill: parent
                            anchors.margins: RoTokens.spaceMd
                            spacing: RoTokens.spaceMd
                            Label {
                                Layout.fillWidth: true
                                text: fpRow.modelData.name || fpRow.modelData.id
                                font.bold: true
                                elide: Text.ElideRight
                            }
                            Label {
                                text: (fpRow.modelData.version || "") + (fpRow.modelData.origin ? " · " + fpRow.modelData.origin : "")
                                font: Kirigami.Theme.smallFont
                                color: page.secondaryText
                            }
                            Label {
                                text: fpRow.modelData.scope === "system" ? "sistem" : "kullanıcı"
                                font: Kirigami.Theme.smallFont
                                color: page.secondaryText
                            }
                        }
                    }
                }
            }

            // Donanım yazılımı (fwupd). Aygıt yoksa ya da güncelleme yoksa bölüm gizlenir.
            ColumnLayout {
                Layout.fillWidth: true
                visible: firmware.available
                         && (firmware.updates.length > 0 || firmware.busy || firmware.message.length > 0)
                spacing: RoTokens.spaceMd
                Kirigami.Heading { level: 2; text: "Donanım yazılımı" }
                Kirigami.InlineMessage {
                    Layout.fillWidth: true
                    visible: firmware.message.length > 0
                    type: firmware.rebootRequired ? Kirigami.MessageType.Warning : Kirigami.MessageType.Information
                    text: firmware.message
                }
                Repeater {
                    model: firmware.updates
                    delegate: Rectangle {
                        id: fwRow
                        required property var modelData
                        Layout.fillWidth: true
                        implicitHeight: fwLayout.implicitHeight + RoTokens.spaceMd * 2
                        radius: RoTokens.radiusMd
                        color: page.cardColor
                        RowLayout {
                            id: fwLayout
                            anchors.fill: parent
                            anchors.margins: RoTokens.spaceMd
                            spacing: RoTokens.spaceMd
                            Kirigami.Icon {
                                source: "cpu"
                                Layout.preferredWidth: Kirigami.Units.iconSizes.medium
                                Layout.preferredHeight: Layout.preferredWidth
                            }
                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: Kirigami.Units.smallSpacing / 2
                                Label {
                                    Layout.fillWidth: true
                                    text: fwRow.modelData.name
                                    font.bold: true
                                    elide: Text.ElideRight
                                }
                                Label {
                                    Layout.fillWidth: true
                                    text: (fwRow.modelData.currentVersion || "?") + "  →  " + fwRow.modelData.version
                                          + (fwRow.modelData.summary ? " · " + fwRow.modelData.summary : "")
                                    font: Kirigami.Theme.smallFont
                                    color: page.secondaryText
                                    elide: Text.ElideRight
                                }
                            }
                            ThemedActionButton {
                                text: firmware.activeDevice === fwRow.modelData.deviceId ? "Güncelleniyor…" : "Güncelle"
                                enabled: !firmware.busy && !firmware.loading
                                onClicked: {
                                    page.pendingFirmware = fwRow.modelData
                                    firmwareConfirmation.open()
                                }
                            }
                        }
                    }
                }
            }

            // Gelişmiş araçlar (eski sayfadaki plan önizleme, RPM indirme testi, çevrimdışı durum)
            ColumnLayout {
                Layout.fillWidth: true
                visible: page.showAdvancedTools
                spacing: RoTokens.spaceMd

                Kirigami.Heading { level: 2; text: "Gelişmiş araçlar" }
                RowLayout {
                    Layout.fillWidth: true
                    spacing: RoTokens.spaceSm
                    Flow {
                        Layout.fillWidth: true
                        spacing: RoTokens.spaceSm
                        ThemedActionButton {
                            text: "Tümünü seç"
                            enabled: !updates.loading && updates.updateCount > 0
                            onClicked: updates.selectAll()
                        }
                        ThemedActionButton {
                            text: "Seçimi temizle"
                            enabled: !updates.loading && updates.selectedCount > 0
                            onClicked: updates.clearSelection()
                        }
                        ThemedActionButton {
                            text: updates.previewRunning ? "Plan sorgusunu iptal et" : "Seçilenlerin planını incele"
                            enabled: updates.previewRunning
                                     || (!updates.loading && updates.selectedCount > 0)
                            onClicked: {
                                if (updates.previewRunning) {
                                    updates.cancelPreview()
                                } else {
                                    previewFrame.collapsed = false
                                    updates.previewPlan()
                                }
                            }
                        }
                    }
                }
                Label {
                    Layout.fillWidth: true
                    visible: updates.previewRunning
                    text: "DNF5 bağımlılık planı hazırlanıyor..."
                    color: page.secondaryText
                    wrapMode: Text.WordWrap
                }
                Label {
                    Layout.fillWidth: true
                    visible: updates.previewError.length > 0
                    text: updates.previewError
                    wrapMode: Text.WordWrap
                    color: Kirigami.Theme.negativeTextColor
                }
        CardFrame {
            id: previewFrame
            visible: page.showAdvancedTools && updates.previewText.length > 0
            property bool collapsed: false
            Layout.fillWidth: true
            // Collapsing keeps the heading and toggle visible while allowing
            // the RPM list to reclaim most of the window's vertical space.
            Layout.preferredHeight: collapsed
                                    ? Math.max(52, previewHeader.implicitHeight + 20)
                                    : Math.min(300, Math.max(180, page.height * 0.42))

            ColumnLayout {
                anchors.fill: parent
                spacing: metrics.spaceCompact

                RowLayout {
                    id: previewHeader
                    Layout.fillWidth: true
                    spacing: metrics.spaceMedium

                    Label {
                        text: "DNF5 planı · " + updates.previewSelectionCount + " paket" + (updates.previewAllUpdates ? " · Tüm sistem" : " · Seçili paketler")
                        color: palette.text
                        font.family: metrics.systemFont.family
                        font.pixelSize: metrics.fontBody
                        font.bold: true
                        Layout.fillWidth: true
                        wrapMode: Text.WordWrap
                    }

                    ThemedActionButton {
                wrapButtonText: true
                        text: previewFrame.collapsed ? "Büyüt" : "Küçült"
                        Layout.preferredWidth: Math.max(100, implicitWidth + 16)
                        Layout.preferredHeight: Math.max(38, metrics.fontPx(38))
                        font.pixelSize: metrics.fontBody
                        Accessible.name: previewFrame.collapsed
                                         ? "Güncelleme planını büyüt"
                                         : "Güncelleme planını küçült"
                        onClicked: previewFrame.collapsed = !previewFrame.collapsed
                    }
                }

                ScrollView {
                    visible: !previewFrame.collapsed
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    TextArea {
                        readOnly: true
                        selectByMouse: true
                        wrapMode: TextEdit.NoWrap
                        text: updates.previewText
                        font.family: "monospace"
                        font.pixelSize: metrics.fontSmall
                    }
                }
            }
        }

        CardFrame {
            visible: page.showAdvancedTools
            Layout.fillWidth: true
            ColumnLayout {
                anchors.fill: parent
                spacing: metrics.spaceCompact

                RowLayout {
                    Layout.fillWidth: true
                    Label {
                        Layout.fillWidth: true
                        text: pageContent.width < 850 ? "RPM önbelleği" : "İndirme önbelleği (isteğe bağlı test aracı)"
                        Accessible.name: "İndirme önbelleği (isteğe bağlı test aracı)"
                        font.family: metrics.systemFont.family
                        font.pixelSize: metrics.fontBody
                        font.bold: true
                        color: palette.text
                        wrapMode: Text.WordWrap
                    }
                    ThemedActionButton {
                wrapButtonText: true
                        text: "Kontrol"
                        Accessible.name: "Dosyaları kontrol et"
                        Layout.minimumWidth: 0
                        Layout.preferredHeight: Math.max(34, metrics.fontPx(34))
                        Layout.preferredWidth: Math.min(Math.max(82, implicitWidth + 12), Math.max(65, pageContent.width * 0.16))
                        font.pixelSize: metrics.fontSmall
                        onClicked: updateCache.refresh()
                    }
                    ThemedActionButton {
                wrapButtonText: true
                        text: updateCache.downloading ? "Durdur" : "RPM indir"
                        Accessible.name: updateCache.downloading ? "İndirmeyi durdur" : "Yalnızca RPM dosyalarını indir"
                        Layout.minimumWidth: 0
                        Layout.preferredHeight: Math.max(34, metrics.fontPx(34))
                        Layout.preferredWidth: Math.min(Math.max(145, implicitWidth + 12), Math.max(75, pageContent.width * 0.21))
                        font.pixelSize: metrics.fontSmall
                        enabled: updateCache.downloading ||
                                 (updateCache.transactionAvailable && !updates.loading && !updates.previewRunning
                                  && updates.selectedCount > 0 && updates.selectedCount <= updateCache.maximumBatch
                                  && updates.previewText.length > 0
                                  && updates.previewError.length === 0
                                  && updates.previewSelectionCount === updates.selectedCount
                                  && !updates.previewAllUpdates
                                  && updates.selectedUnknownSizes === 0
                                  && updates.selectedDownloadBytes <= 52428800)
                        onClicked: {
                            if (updateCache.downloading) {
                                updateCache.cancelDownload()
                            } else {
                                downloadConfirm.packageIds = updates.selectedNevras()
                                if (downloadConfirm.packageIds.length > 0)
                                    downloadConfirm.open()
                            }
                        }
                    }
                    ThemedActionButton {
                wrapButtonText: true
                        text: "Sil"
                        Accessible.name: "İndirilen dosyaları sil"
                        Layout.minimumWidth: 0
                        Layout.preferredHeight: Math.max(34, metrics.fontPx(34))
                        Layout.preferredWidth: Math.min(Math.max(90, implicitWidth + 12), Math.max(46, pageContent.width * 0.10))
                        font.pixelSize: metrics.fontSmall
                        enabled: updateCache.rpmCount > 0
                        onClicked: cacheClearConfirm.open()
                    }
                }

                Label {
                    Layout.fillWidth: true
                    visible: updates.selectedCount > 0 && updates.selectedCount <= updateCache.maximumBatch
                    text: "Seçimdeki doğrulanmış RPM: " +
                          updateCache.countCached(updates.selectedNevras()) + " / " +
                          updates.selectedCount + " · Eksik: " +
                          (updates.selectedCount - updateCache.countCached(updates.selectedNevras()))
                    font.pixelSize: metrics.fontSmall
                    color: palette.text
                    wrapMode: Text.WordWrap
                }
                Label {
                    Layout.fillWidth: true
                    visible: updates.selectedCount > 0
                             && (updates.selectedUnknownSizes > 0
                                 || updates.selectedDownloadBytes > 52428800)
                    text: updates.selectedUnknownSizes > 0
                          ? "Bazı seçili RPM dosyalarının boyutu bilinmiyor; güvenli indirme testi başlatılmayacak."
                          : "Seçili RPM tahmini 50 MiB test sınırını aşıyor. Daha küçük bir grup seçin."
                    color: palette.text
                    font.pixelSize: metrics.fontSmall
                    wrapMode: Text.WordWrap
                }
                Label {
                    Layout.fillWidth: true
                    text: updateCache.rpmCount + " RPM · " + page.formatCacheBytes(updateCache.bytes)
                          + " · İndirme yalnızca onayla başlar; kurulum yapılmaz."
                    font.family: metrics.systemFont.family
                    font.pixelSize: metrics.fontSmall
                    color: palette.text
                    wrapMode: Text.WordWrap
                }
                Label {
                    Layout.fillWidth: true
                    visible: !updateCache.downloading && updates.selectedCount > 0
                             && !(updates.previewText.length > 0
                                  && updates.previewError.length === 0
                                  && updates.previewSelectionCount === updates.selectedCount
                                  && !updates.previewAllUpdates
                                  && updates.selectedCount <= updateCache.maximumBatch)
                    text: updates.selectedCount > updateCache.maximumBatch
                          ? "Toplu indirme testinde en fazla " + updateCache.maximumBatch + " paket seçin."
                          : "İndirme için önce seçili paketlerin planını inceleyin ve sorgunun bitmesini bekleyin."
                    font.family: metrics.systemFont.family
                    font.pixelSize: metrics.fontSmall
                    color: palette.text
                    wrapMode: Text.WordWrap
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    visible: updateCache.downloading || updateCache.downloadLog.length > 0
                    spacing: metrics.spaceCompact

                    RowLayout {
                        Layout.fillWidth: true
                        Label {
                            Layout.fillWidth: true
                            text: updateCache.downloading ? "RPM indiriliyor" : "Son indirme"
                            font.bold: true
                            font.pixelSize: metrics.fontSmall
                            color: palette.text
                        }
                        Label {
                            text: updateCache.elapsedSeconds + " sn"
                            font.pixelSize: metrics.fontSmall
                            color: palette.text
                        }
                        ThemedActionButton {
                wrapButtonText: true
                            text: downloadDetails.expanded ? "Günlüğü gizle" : "Günlüğü göster"
                            Layout.preferredHeight: Math.max(42, metrics.fontPx(42))
                            Layout.preferredWidth: Math.max(142, implicitWidth + 12)
                            font.pixelSize: metrics.fontSmall
                            onClicked: downloadDetails.expanded = !downloadDetails.expanded
                        }
                    }

                    Label {
                        Layout.fillWidth: true
                        text: updateCache.downloadFile.length > 0
                              ? updateCache.downloadFile : "DNF5 hazırlığı / depo denetimi"
                        font.pixelSize: metrics.fontSmall
                        color: palette.text
                        elide: Text.ElideMiddle
                    }
                    ProgressBar {
                        Layout.fillWidth: true
                        from: 0
                        to: 100
                        value: Math.max(0, updateCache.downloadPercent)
                        indeterminate: updateCache.downloading && updateCache.downloadPercent < 0
                    }
                    Label {
                        Layout.fillWidth: true
                        text: (updateCache.downloadPercent >= 0
                               ? "Son bildirilen RPM ilerlemesi: %" + updateCache.downloadPercent + " · "
                               : "Toplam ilerleme henüz belirlenemiyor · ")
                              + "Geçici dosyalar: " + page.formatCacheBytes(updateCache.stagedBytes)
                        font.pixelSize: metrics.fontSmall
                        color: palette.text
                        wrapMode: Text.WordWrap
                    }

                    ColumnLayout {
                        id: downloadDetails
                        property bool expanded: false
                        Layout.fillWidth: true
                        visible: expanded
                        ScrollView {
                            Layout.fillWidth: true
                            Layout.preferredHeight: 160
                            TextArea {
                                text: updateCache.downloadLog
                                readOnly: true
                                selectByMouse: true
                                wrapMode: TextEdit.WrapAnywhere
                                font.family: "monospace"
                                font.pixelSize: metrics.fontSmall
                            }
                        }
                    }
                }

                Label {
                    Layout.fillWidth: true
                    visible: updateCache.hasDownloadResult
                    text: "Son indirme: " + updateCache.lastNewCount + " yeni RPM · "
                          + updateCache.lastReusedCount + " önbellekten · "
                          + updateCache.lastRejectedCount + " doğrulanamayan dosya"
                    font.family: metrics.systemFont.family
                    font.pixelSize: metrics.fontSmall
                    font.bold: true
                    color: palette.text
                    wrapMode: Text.WordWrap
                }
                Label {
                    Layout.fillWidth: true
                    visible: updateCache.downloadStatus.length > 0
                    text: updateCache.downloadStatus
                    font.family: metrics.systemFont.family
                    font.pixelSize: metrics.fontSmall
                    color: palette.text
                    wrapMode: Text.WordWrap
                }
                Label {
                    Layout.fillWidth: true
                    text: updateCache.path
                    font.family: metrics.systemFont.family
                    font.pixelSize: metrics.fontSmall
                    color: palette.text
                    elide: Text.ElideMiddle
                }
                Label {
                    Layout.fillWidth: true
                    visible: updateCache.error.length > 0
                    text: updateCache.error
                    color: palette.text
                    wrapMode: Text.WordWrap
                }
            }
        }

        CardFrame {
            visible: page.showAdvancedTools
            Layout.fillWidth: true
            ColumnLayout {
                anchors.fill: parent
                spacing: metrics.spaceCompact
                RowLayout {
                    Layout.fillWidth: true
                    Label {
                        Layout.fillWidth: true
                        text: "Gelişmiş: Sistem güncelleme durumu"
                        font.family: metrics.systemFont.family
                        font.pixelSize: metrics.fontBody
                        font.bold: true
                        color: palette.text
                        wrapMode: Text.WordWrap
                    }
                    ThemedActionButton {
                wrapButtonText: true
                        text: updateCache.offlineCheckRunning ? "Denetleniyor..." : "Durumu denetle"
                        enabled: !updateCache.offlineCheckRunning && !updateCache.downloading
                        Layout.minimumWidth: 0
                        Layout.preferredWidth: Math.min(Math.max(150, implicitWidth + 14), Math.max(100, pageContent.width * 0.45))
                        Layout.preferredHeight: Math.max(44, metrics.fontPx(44))
                        font.pixelSize: metrics.fontSmall
                        onClicked: updateCache.checkOfflineStatus()
                    }
                }
                Label {
                    Layout.fillWidth: true
                    text: "Sistem paketleri ve kernel güncellemelerinin güvenli uygulanması için çevrimdışı DNF5 işlemi ayrıca hazırlanmalıdır. Bu alan yalnızca mevcut durumu okur; yeniden başlatmaz veya paket kurmaz."
                    font.pixelSize: metrics.fontSmall
                    color: palette.text
                    wrapMode: Text.WordWrap
                }
                Label {
                    Layout.fillWidth: true
                    visible: updateCache.offlineStatus.length > 0
                    text: updateCache.offlineStatus
                    font.pixelSize: metrics.fontSmall
                    color: palette.text
                    wrapMode: Text.WordWrap
                }
            }
        }

            }
            Item { Layout.fillWidth: true; Layout.preferredHeight: RoTokens.spaceLg }
        }
    }
}
