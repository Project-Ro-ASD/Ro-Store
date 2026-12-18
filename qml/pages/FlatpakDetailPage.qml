import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import RoStore 1.0
import "../components"

Item {
    id: page
    signal backRequested()
    // Güvenlik kilidi etkinse kurtarma denetimi Flatpak ekranında tamamlanır.
    signal recoveryRequested()
    signal homeRequested()
    signal categoryRequested(string key)
    signal similarRequested(var app)
    // Kaynak seçici: aynı uygulamanın başka kaynaktaki sayfasını ister.
    signal sourceRequested(string source)

    // Birleşik katalog kaydından gelen ek bilgiler (hepsi isteğe bağlıdır).
    property string developerText: ""
    property string categoryKey: ""
    property string categoryName: ""
    property string subcategoryText: ""
    property var sourceList: []
    property string homeLabel: "Keşfet"
    property var similarApps: []
    property var appRecord: null
    // Önizleme panelindeki "Kur" ile gelindiyse izinler okununca onay penceresi bir kez açılır.
    property bool autoInstall: false
    property bool autoInstallHandled: false
    // QA: ağ olmadan görünümü denemek için sahte metadata/izin (yalnız --qa-fake-catalog).
    property var qaInfo: null
    property var qaPermissions: null

    // Reuse the window-owned backend. The detail view never creates a second manager.
    property var flatpak: null
    property var appData: ({})
    property string pendingAction: ""
    property bool showPermissionDetails: false

    // Q_INVOKABLE metadata() itself has no QML change notification. Explicitly
    // depend on the revision so late screenshot responses update this page.
    readonly property int metadataRevision: flatpak ? flatpak.metadataRevision : 0
    readonly property int permissionsRevision: flatpak ? flatpak.permissionsRevision : 0
    readonly property var info: {
        var revision = metadataRevision
        if (qaInfo)
            return qaInfo
        return flatpak ? flatpak.metadata(appData.id || "") : ({})
    }
    readonly property var permissions: {
        const revision = permissionsRevision
        if (qaPermissions)
            return qaPermissions
        return flatpak ? flatpak.permissionInfo(appData.id || "") : ({})
    }
    readonly property bool permissionsReady: permissions.status === "ready"
    readonly property int inventoryRevision: flatpak ? flatpak.inventoryRevision : 0
    readonly property bool installed: {
        const revision = inventoryRevision
        return flatpak ? flatpak.isInstalled(appData.scope || "", appData.id || "") : false
    }
    readonly property bool updatable: {
        const revision = inventoryRevision
        return flatpak ? flatpak.hasUpdate(appData.scope || "", appData.id || "") : false
    }
    // QA sahte kataloğunda (qaInfo) uygulama gerçek Flatpak kataloğunda yoktur; görünümü denemek için kurulabilir sayılır.
    readonly property bool installable: flathubApp && (qaInfo !== null
        || (flatpak && flatpak.isCatalogApp(appData.scope || "", appData.origin || "", appData.id || "")))
    // Kurulabilir Flathub uygulaması: katalogun okunduğu Flathub deposundan (sistem ya da kullanıcı).
    readonly property bool flathubApp: appData.origin === "flathub" && !!flatpak
                                       && flatpak.flathubScope.length > 0
                                       && (appData.scope || "") === flatpak.flathubScope
    readonly property bool blocked: !flatpak || flatpak.busy || flatpak.loading || flatpak.outcomeUnknown
    // Kurtarma yalnız işlem bittiği halde sonuç doğrulanamadıysa gerekir (işlem sürerken
    // güvenlik kaydı bilerek açıktır).
    readonly property bool recoveryNeeded: !!flatpak && flatpak.outcomeUnknown && !flatpak.busy
                                           && !flatpak.verifying && !flatpak.loading
    // Kur düğmesi kurulu olmayan her uygulamada görünür; koşullar sağlanmıyorsa
    // devre dışı kalır ve nedeni düğmenin altında yazılır (düğmeyi gizlemek
    // kullanıcıya "bu uygulama kurulamaz" yerine hiçbir ipucu vermiyordu).
    readonly property string installBlockReason: {
        if (installed)
            return ""
        if (!flatpak)
            return "Flatpak arka ucu hazır değil."
        if (!flathubApp)
            return "Flathub deposu açık değil; Ayarlar > Depolar'dan açabilirsiniz."
        // İşlem sürerken güvenlik kaydı bilerek açıktır: "kurtarma" uyarısı yalnız işlem
        // bittikten sonra sonuç doğrulanamadıysa gösterilir.
        if (flatpak.busy || flatpak.verifying)
            return flatpak.operationName.indexOf(appData.id || "~") >= 0
                ? "Kuruluyor…" : "Başka bir Flatpak işlemi sürüyor."
        if (flatpak.outcomeUnknown)
            return "Güvenlik kilidi etkin; önce Flatpak ekranındaki kurtarma denetimini tamamlayın."
        if (!installable)
            return flatpak.loading ? "Flathub kataloğu okunuyor, birazdan kurulabilir."
                                   : "Bu öğe seçili uygulama kataloğunda doğrulanmadı."
        if (flatpak.loading)
            return "Flatpak bilgileri okunuyor."
        if (!permissionsReady)
            return permissions.status === "error" ? "Uygulama izinleri okunamadı; daha sonra tekrar deneyin."
                                                    : "Uygulama izinleri okunuyor..."
        return ""
    }
    readonly property color secondaryText: Kirigami.ColorUtils.linearInterpolation(
        Kirigami.Theme.backgroundColor, Kirigami.Theme.textColor, RoMix.mixSecondaryText)

    ThemeMetrics { id: metrics }

    Component.onCompleted: {
        if (flatpak && appData.id && appData.origin === "flathub") {
            flatpak.requestMetadata(appData.id)
            flatpak.requestPermissions(appData.scope, appData.origin, appData.id)
        }
        tryAutoInstall()
    }

    // "Kur" ile önizlemeden gelindiyse: izinler hazır ve işlem engeli yokken onay penceresini aç.
    function tryAutoInstall() {
        if (!autoInstall || autoInstallHandled || !installable || installed
                || !permissionsReady || blocked)
            return
        autoInstallHandled = true
        confirmAction("install")
    }
    onPermissionsReadyChanged: tryAutoInstall()
    onBlockedChanged: tryAutoInstall()
    onInstallableChanged: tryAutoInstall()

    // Pencere düzeyindeki Escape önce açık pencereyi kapatsın.
    function dismissOnEscape() {
        if (screenshotViewer.opened) {
            screenshotViewer.close()
            return true
        }
        if (actionApproval.visible) {
            actionApproval.close()
            return true
        }
        return false
    }

    function actionDescription(action) {
        switch (action) {
        case "install": return "Kur"
        case "uninstall": return "Kaldır"
        case "update": return "Güncelle"
        default: return ""
        }
    }

    // Kurma: yalnız kullanıcı kapsamındaki Flathub kataloğundan. Kaldırma ve güncelleme:
    // her kapsam ve depodan kurulu uygulamalar (sistem kapsamında flatpak Polkit onayı ister).
    function actionAllowed(action) {
        if (blocked || !appData.id) return false
        if (action === "install") return flathubApp && installable && permissionsReady
        if (action === "uninstall") return installed
        if (action === "update") return installed && updatable
        return false
    }

    function confirmAction(action) {
        if (!actionAllowed(action)) return
        pendingAction = action
        actionApproval.open()
    }

    function executeApproved() {
        if (!actionAllowed(pendingAction)) return
        if (pendingAction === "install")
            flatpak.install(appData.scope, appData.origin, appData.id)
        else if (pendingAction === "uninstall")
            flatpak.uninstall(appData.scope, appData.id)
        else if (pendingAction === "update")
            flatpak.update(appData.scope, appData.id)
    }

    Dialog {
        id: actionApproval
        parent: Overlay.overlay
        anchors.centerIn: parent
        modal: true
        closePolicy: Popup.NoAutoClose
        title: "Flatpak işlemini onayla"
        width: Math.min(560, Math.max(300, page.width - 28))
        standardButtons: Dialog.NoButton
        ColumnLayout {
            width: parent.width
            spacing: metrics.spaceNormal
            Label {
                Layout.fillWidth: true
                font.bold: true
                wrapMode: Text.WordWrap
                text: (page.appData.name || page.appData.id || "Uygulama") + " — "
                      + page.actionDescription(page.pendingAction) + " işlemi"
            }
            Label {
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                text: "Kapsam: " + (page.appData.scope === "user" ? "Kullanıcı" : "Sistem")
                      + "\nKaynak: " + (page.appData.origin || "Bilinmiyor")
                      + "\nKimlik: " + (page.appData.id || "")
                      + "\n\nFlatpak ek çalışma ortamları indirebilir veya mevcut paketleri değiştirebilir."
                      + (page.pendingAction === "uninstall"
                         ? "\nUygulamanın kullanıcı verileri silinmeyecektir." : "")
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: metrics.spaceNormal
                ThemedActionButton {
                    Layout.fillWidth: true
                    Layout.preferredHeight: Math.max(42, metrics.fontPx(42))
                    text: "Vazgeç"
                    onClicked: actionApproval.close()
                }
                ThemedActionButton {
                    Layout.fillWidth: true
                    Layout.preferredHeight: Math.max(42, metrics.fontPx(42))
                    text: "Onayla ve uygula"
                    accented: true
                    enabled: !page.blocked
                    onClicked: {
                        actionApproval.close()
                        page.executeApproved()
                    }
                }
            }
        }
    }

    readonly property string flathubPage: appData.origin === "flathub" && appData.id
        && /^[A-Za-z0-9][A-Za-z0-9_.-]{2,255}$/.test(appData.id)
        ? "https://flathub.org/apps/" + encodeURIComponent(appData.id) : ""
    readonly property string scopeText: appData.scope === "user" ? "Kullanıcı" : "Sistem"
    // Kaynak adı: Flathub büyük harfle gösterilir, diğer kaynaklar olduğu gibi.
    readonly property string originText: appData.origin === "flathub" ? "Flathub"
                                         : (appData.origin || "Bilinmiyor")
    readonly property var permissionChips: {
        const text = permissions.summary || ""
        return permissionsReady && text.length > 0 ? text.split(" · ") : []
    }
    // İzin bölümü yalnız bilgi varsa (okunuyor / okundu / okunamadı) gösterilir.
    readonly property bool permissionsKnown: (flathubApp || installed) && appData.origin === "flathub"
        && (permissions.status === "loading" || permissions.status === "ready"
            || permissions.status === "error")

    readonly property var detailTags: {
        const out = [{ text: "Flathub", kind: "neutral" }]
        if (categoryName.length > 0)
            out.push({ text: categoryName, kind: "accent" })
        if (subcategoryText.length > 0)
            out.push({ text: subcategoryText, kind: "neutral" })
        if (installed)
            out.push({ text: "Kurulu", kind: "positive" })
        if (updatable && installed)
            out.push({ text: "Güncelleme var", kind: "warning" })
        return out
    }

    DetailScaffold {
        id: scaffold
        anchors.fill: parent

        appName: page.appData.name || page.appData.id || "Uygulama"
        developer: page.developerText
        iconUrl: page.info.iconUrl || (page.appRecord ? page.appRecord.iconUrl : "") || ""
        summaryText: page.info.summary || ""
        aboutText: page.info.description || page.info.summary || ""
        categoryKey: page.categoryKey
        categoryName: page.categoryName
        homeLabel: page.homeLabel
        tags: page.detailTags
        stats: [
            ["Sürüm", page.appData.version || ""],
            ["Geliştirici", page.developerText],
            ["Kapsam", page.scopeText],
            ["Kaynak", page.originText]
        ]
        infoRows: [
            ["Sürüm", page.appData.version || "Belirtilmemiş"],
            ["Dal", page.appData.branch || "Belirtilmemiş"],
            ["Kapsam", page.scopeText],
            ["Kaynak", page.originText],
            ["Durum", page.installed ? "Kurulu" : "Kurulu değil"],
            ["Güncelleme", page.updatable ? "Mevcut" : "Yok veya bilinmiyor"],
            ["Kategori", page.categoryName + (page.subcategoryText.length > 0
                                              ? " › " + page.subcategoryText : "")],
            ["Kimlik", page.appData.id || ""]
        ]
        links: page.flathubPage.length > 0 ? [["Flathub sayfası", page.flathubPage]] : []
        screenshots: page.info.screenshots || []
        screenshotsEmptyText: page.info.metadataStatus === "loading"
            ? "Ekran görüntüleri yükleniyor..."
            : page.info.metadataStatus === "error"
              ? "Flathub görsel bilgileri alınamadı. Daha sonra tekrar deneyin."
              : "Bu uygulamanın Flathub metadata kaydında gösterilebilir ekran görüntüsü bulunamadı."
        similarApps: page.similarApps
        sources: page.sourceList
        currentSource: "flathub"

        onBackRequested: page.backRequested()
        onHomeRequested: page.homeRequested()
        onCategoryRequested: function(key) { page.categoryRequested(key) }
        onScreenshotRequested: function(index) { screenshotViewer.openAt(index) }
        onSimilarRequested: function(app) { page.similarRequested(app) }
        onSourcePicked: function(source) { page.sourceRequested(source) }

        cta: [
            RowLayout {
                spacing: RoTokens.spaceSm
                ThemedActionButton {
                    text: "Kur"
                    accented: true
                    visible: !page.installed
                    // Güvenlik: kilit yokken ve izinler okunmuşken kurulabilir (+ diğer engeller).
                    enabled: !page.blocked && page.permissionsReady
                             && page.installBlockReason.length === 0
                    Layout.minimumWidth: Kirigami.Units.gridUnit * 7
                    Layout.preferredHeight: Kirigami.Units.gridUnit * 2.4
                    onClicked: page.confirmAction("install")
                }
                ThemedActionButton {
                    text: "Aç"
                    accented: true
                    visible: page.installed
                    enabled: page.flatpak && !page.flatpak.busy
                    Layout.minimumWidth: Kirigami.Units.gridUnit * 7
                    Layout.preferredHeight: Kirigami.Units.gridUnit * 2.4
                    onClicked: page.flatpak.launch(page.appData.scope, page.appData.id)
                }
                ThemedActionButton {
                    visible: page.updatable && page.installed
                    text: "Güncelle"
                    enabled: !page.blocked
                    Layout.preferredHeight: Kirigami.Units.gridUnit * 2.4
                    onClicked: page.confirmAction("update")
                }
                ThemedActionButton {
                    text: "Kaldır"
                    outlined: true
                    visible: page.installed
                    enabled: !page.blocked
                    Layout.preferredHeight: Kirigami.Units.gridUnit * 2.4
                    onClicked: page.confirmAction("uninstall")
                }
            },
            Label {
                // Kur devre dışıysa nedeni.
                Layout.fillWidth: true
                visible: !page.installed && page.installBlockReason.length > 0
                text: page.installBlockReason
                wrapMode: Text.WordWrap
                color: page.secondaryText
                font: Kirigami.Theme.smallFont
            }
        ]

        statusContent: [
            FlatpakOperationPanel {
                Layout.fillWidth: true
                manager: page.flatpak
            },
            NoteBox {
                Layout.fillWidth: true
                warning: true
                iconName: "dialog-warning"
                text: page.recoveryNeeded
                      ? "Güvenlik kilidi etkin. Önce Flatpak ekranındaki kurtarma denetimini tamamlayın."
                      : ""
            },
            Button {
                visible: page.recoveryNeeded
                text: "Flatpak ekranını aç"
                icon.name: "go-next"
                Accessible.name: "Kurtarma denetimi için Flatpak ekranını aç"
                onClicked: page.recoveryRequested()
            },
            NoteBox {
                Layout.fillWidth: true
                text: !page.installed && !page.installable
                      ? "Bu öğe seçili uygulama kataloğunda doğrulanmadı. Sürücü, codec ve çalışma ortamı uzantıları buradan kurulamaz."
                      : ""
            },
            NoteBox {
                Layout.fillWidth: true
                text: page.installed && page.appData.scope === "system"
                      ? "Bu uygulama tüm kullanıcılar için (sistem kapsamında) kurulu. Kaldırma ve güncelleme için yönetici onayı istenebilir."
                      : ""
            }
        ]

        aboutContent: [
            // İzinler: yalnız Flatpak izin bilgisi okunabildiyse gösterilir.
            ColumnLayout {
                Layout.fillWidth: true
                visible: page.permissionsKnown
                spacing: RoTokens.spaceSm
                Kirigami.Heading {
                    level: 2
                    text: "İzinler"
                    Layout.topMargin: RoTokens.spaceSm
                }
                Label {
                    Layout.fillWidth: true
                    visible: page.permissions.status !== "ready"
                    text: page.permissions.status === "loading"
                          ? "İzinler okunuyor…"
                          : (page.permissions.summary || "İzin bilgileri alınamadı.")
                    wrapMode: Text.WordWrap
                    color: page.secondaryText
                }
                Flow {
                    Layout.fillWidth: true
                    spacing: RoTokens.spaceXs
                    visible: page.permissionsReady
                    Repeater {
                        model: page.permissionChips
                        delegate: Tag {
                            required property string modelData
                            text: modelData
                            kind: modelData.indexOf("Tüm aygıt") === 0 ? "warning" : "neutral"
                        }
                    }
                }
                Label {
                    Layout.fillWidth: true
                    visible: page.permissionsReady && page.permissionChips.length === 0
                    text: "Özel erişim bildirilmiyor."
                    color: page.secondaryText
                }
                RowLayout {
                    spacing: RoTokens.spaceSm
                    ThemedActionButton {
                        visible: page.permissionsReady
                        text: page.showPermissionDetails ? "İzin ayrıntılarını gizle" : "İzin ayrıntılarını göster"
                        onClicked: page.showPermissionDetails = !page.showPermissionDetails
                    }
                    ThemedActionButton {
                        visible: page.permissions.status === "error"
                        text: "İzinleri yeniden denetle"
                        onClicked: page.flatpak.requestPermissions(page.appData.scope,
                                                                   page.appData.origin,
                                                                   page.appData.id)
                    }
                }
                Label {
                    Layout.fillWidth: true
                    visible: page.showPermissionDetails && page.permissionsReady
                    text: page.permissions.text || ""
                    wrapMode: Text.WrapAnywhere
                    color: page.secondaryText
                    font: Kirigami.Theme.fixedWidthFont
                }
            }
        ]
    }

    FlatpakScreenshotViewer {
        id: screenshotViewer
        screenshotUrls: page.info.screenshots || []
        applicationName: page.appData.name || page.appData.id || "Flatpak"
    }
}
