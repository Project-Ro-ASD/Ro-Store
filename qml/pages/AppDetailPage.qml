import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import "../components"
import RoStore 1.0

Item {
    id: page

    ThemeMetrics { id: metrics }

    readonly property color secondaryText: Kirigami.ColorUtils.linearInterpolation(
        Kirigami.Theme.backgroundColor, Kirigami.Theme.textColor, RoMix.mixSecondaryText)
    readonly property color accentForeground: metrics.readableText(
        Kirigami.Theme.highlightColor, Kirigami.Theme.highlightedTextColor, Kirigami.Theme.textColor)

    property string appName: ""
    property string summaryText: ""
    property string descriptionText: ""
    property string categoryText: ""
    property string versionText: ""
    // true: güncelleme kararı dnf5'in bildirdiği bekleyen güncellemeden gelir
    // (Fedora RPM); versionText karşılaştırılmaz. false: versionText aynı kaynağın sürümüdür.
    property bool versionIsPendingUpdate: false
    property string pendingUpdateVersion: ""
    property string packageName: ""
    property string iconUrl: ""
    property var screenshotUrls: []
    // "ro-asd": Ro-ASD kaynağı. Başka değer: gerçek dnf depo kimliği; boş: depo kısıtı yok
    // (Fedora kaynağı: fedora, updates ve üçüncü taraf depolar birlikte aranır).
    property string packageRepository: "ro-asd"
    readonly property string transactionRepositoryId:
        packageRepository === "ro-asd" ? "ro-asd-beta" : packageRepository
    // Birleşik katalog kaydından gelen ek bilgiler (hepsi isteğe bağlıdır).
    property string developerText: ""
    property string licenseText: ""
    property string dateText: ""
    property string appId: ""
    property string categoryKey: ""
    property string subcategoryText: ""
    property var sourceList: []
    property string homeLabel: "Keşfet"
    property var similarApps: []
    property var appRecord: null
    // Önizleme panelindeki "Kur" ile gelindiyse, durum denetimi bitince kurulum akışı bir kez başlatılır
    // (depo kontrolü, onay penceresi ve güvenlik akışları normal düğmeyle aynıdır).
    property bool autoInstall: false
    property bool autoInstallHandled: false

    property var packageTransactionManager: null
    property var repositorySourceManager: null
    property var trackedTransaction: null
    property var initialTransaction: null

    property bool transactionRunning:
        trackedTransaction !== null
        && trackedTransaction.state !== PackageTransaction.Finished
        && trackedTransaction.state !== PackageTransaction.Failed
        && trackedTransaction.state !== PackageTransaction.OutcomeUnknown
        && trackedTransaction.state !== PackageTransaction.Cancelled

    // Queued transactions can be removed immediately; active transactions
    // can only be cancelled during the backend's safe pre-RPM phases.
    property bool canCancelTransaction: page.transactionRunning
        && page.packageTransactionManager !== null
        && page.trackedTransaction !== null
        && !page.trackedTransaction.cancelRequested
        && (
            page.trackedTransaction.state === PackageTransaction.Queued
            || (
                page.trackedTransaction === page.packageTransactionManager.activeTransaction
                && page.packageTransactionManager.canCancelActive
            )
        )

    function formatBytes(bytes) {
        var size = Number(bytes)
        if (!isFinite(size) || size <= 0) return "0 MB"
        if (size < 1024 * 1024) return (size / 1024).toFixed(1) + " KB"
        if (size < 1024 * 1024 * 1024) return (size / (1024 * 1024)).toFixed(2) + " MB"
        return (size / (1024 * 1024 * 1024)).toFixed(2) + " GB"
    }

    property int transactionProgress:
        trackedTransaction !== null
        ? trackedTransaction.progress
        : 0

    // Kurulum ve güncelleme için Ro-ASD kaynağının hazır
    // olması gerekir. Kaldırma işlemi repository gerektirmez.
    property bool repositoryRequired:
        !packageStatus.installed
        || packageStatus.updateAvailable

    property bool repositoryBlocked:
        packageRepository === "ro-asd"
        && repositoryRequired
        && (
            repositorySourceManager === null
            || !repositorySourceManager.roAsdReady
        )

    property bool repositoryActionAvailable:
        repositorySourceManager !== null
        && repositorySourceManager.roAsdActionAvailable
        && !repositorySourceManager.repositoryActionRunning

    property string repositoryBlockedText: {
        if (!repositoryBlocked)
            return ""

        if (!repositorySourceManager)
            return "Paket kaynağı kullanılamıyor."

        if (repositorySourceManager.repositoryActionError.length > 0)
            return repositorySourceManager.repositoryActionError

        return repositorySourceManager.roAsdStatusText
    }

    property string primaryActionText: {
        if (transactionRunning)
            return narrow ? "İşlem..." : "İşlem sürüyor..."

        if (repositoryBlocked) {
            if (!repositorySourceManager)
                return "Depo hazır değil"

            if (repositorySourceManager.repositoryActionRunning)
                return "Depo hazırlanıyor..."

            if (repositorySourceManager.roAsdActionAvailable)
                return repositorySourceManager.roAsdActionText

            if (repositorySourceManager.roAsdState
                    === SourceManager.InvalidConfiguration)
                return "Depo yapılandırması geçersiz"

            if (repositorySourceManager.roAsdState
                    === SourceManager.Unsupported)
                return "Sistem desteklenmiyor"

            return "Depo hazır değil"
        }

        if (!packageStatus.installed)
            return "Kur"

        if (packageStatus.updateAvailable)
            return "Güncelle"

        return "Kaldır"
    }

    property string transactionPhaseText: {
        if (trackedTransaction === null)
            return ""
        if (trackedTransaction.state === PackageTransaction.Cancelled)
            return "İptal edildi"

        if (trackedTransaction.cancelRequested)
            return "İptal kaydedildi — RPM başlatılmayacak"

        switch (trackedTransaction.state) {
        case PackageTransaction.Queued:
            return "Sırada"
        case PackageTransaction.Resolving:
            return "Hazırlanıyor"
        case PackageTransaction.Ready:
            return "Hazır"
        case PackageTransaction.Downloading:
            return "İndiriliyor"
        case PackageTransaction.Running:
            if (trackedTransaction.operation === PackageTransaction.Remove)
                return "Kaldırılıyor"

            if (trackedTransaction.operation === PackageTransaction.Upgrade)
                return "Güncelleniyor"

            return "Kuruluyor"
        case PackageTransaction.Finished:
            return "Tamamlandı"
        case PackageTransaction.Failed:
            return "Başarısız"
        case PackageTransaction.OutcomeUnknown:
            return "Sonuç belirsiz"
        case PackageTransaction.Cancelled:
            return "İptal edildi"
        }

        return "İşleniyor"
    }

    property string transactionTechnicalText: {
        if (trackedTransaction === null)
            return "Henüz işlem bilgisi yok."

        var lines = []

        lines.push("Paket: " + trackedTransaction.packageName)
        lines.push("Durum: " + transactionPhaseText)
        lines.push("İlerleme: %" + transactionProgress)

        if (trackedTransaction.totalBytes > 0) {
            lines.push(
                "İndirilen: "
                + page.formatBytes(trackedTransaction.downloadedBytes)
                + " / "
                + page.formatBytes(trackedTransaction.totalBytes)
            )
        }

        if (trackedTransaction.errorMessage.length > 0)
            lines.push("Hata: " + trackedTransaction.errorMessage)
        lines.push("")
        lines.push("=== DNF5 İşlem Ayrıntıları ===")
        lines.push(trackedTransaction.technicalLog)

        return lines.join("\n")
    }

    function startInstallTransaction() {
        if (!packageTransactionManager || packageTransactionManager.outcomeUncertain || transactionRunning)
            return

        page.logsExpanded = false
        page.lastActionMessage = ""

        page.trackedTransaction =
            packageTransactionManager.enqueueInstall(
                page.packageName, page.transactionRepositoryId
            )
    }

    function startUpgradeTransaction() {
        if (!packageTransactionManager || packageTransactionManager.outcomeUncertain || transactionRunning)
            return

        page.logsExpanded = false
        page.lastActionMessage = ""

        page.trackedTransaction =
            packageTransactionManager.enqueueUpgrade(
                page.packageName, page.transactionRepositoryId
            )
    }

    function startRemoveTransaction() {
        if (!packageTransactionManager || packageTransactionManager.outcomeUncertain || transactionRunning)
            return

        page.logsExpanded = false
        page.lastActionMessage = ""

        page.trackedTransaction =
            packageTransactionManager.enqueueRemove(
                page.packageName
            )
    }

    property bool narrow: width < Math.max(760, Math.ceil(760 * metrics.fontScale))

    property bool logsExpanded: false
    property string lastActionMessage: ""
    property bool lastActionSuccess: true

    readonly property var effectiveSources: sourceList && sourceList.length > 0
        ? sourceList : [packageRepository === "ro-asd" ? "roasd" : "fedora"]
    readonly property string currentSource: packageRepository === "ro-asd" ? "roasd" : "fedora"
    readonly property var sourceNames: ({ roasd: "Ro-ASD", fedora: "Fedora", flathub: "Flathub" })

    property string displayStatusText:
        page.transactionRunning
        ? page.transactionPhaseText
        : lastActionMessage.length > 0
            ? lastActionMessage
            : page.repositoryBlocked
                ? page.repositoryBlockedText
                : packageStatus.statusText

    // Durum metni bilgi amaçlıdır; seçili bir denetim değil. Vurgu eylemlere ve ilerlemeye ayrılır,
    // başarı/hata anlamsal renklerle gösterilir.
    property color displayStatusColor:
        page.transactionRunning
        ? Kirigami.Theme.highlightColor
        : lastActionMessage.length > 0
            ? (lastActionSuccess ? Kirigami.Theme.positiveTextColor : Kirigami.Theme.negativeTextColor)
            : page.secondaryText

    signal backRequested()
    signal downloadsRequested()
    signal homeRequested()
    signal categoryRequested(string key)
    signal similarRequested(var app)
    // Kaynak seçici: aynı uygulamanın başka kaynaktaki sayfasını ister.
    signal sourceRequested(string source)

    PackageStatus {
        id: packageStatus
    }

    AppLauncher {
        id: appLauncher
    }

    Connections {
        target: page.trackedTransaction

        function onStateChanged() {
            if (!page.trackedTransaction)
                return

            if (page.trackedTransaction.state === PackageTransaction.Finished) {
                if (page.trackedTransaction.operation === PackageTransaction.Remove) {
                    page.lastActionMessage = "Uygulama başarıyla kaldırıldı."
                } else if (page.trackedTransaction.operation === PackageTransaction.Upgrade) {
                    page.lastActionMessage = "Uygulama başarıyla güncellendi."
                } else {
                    page.lastActionMessage = "Uygulama başarıyla kuruldu."
                }

                page.lastActionSuccess = true
                page.logsExpanded = false

                page.refreshPackageStatus()

            } else if (page.trackedTransaction.state === PackageTransaction.OutcomeUnknown) {
                page.lastActionMessage = page.trackedTransaction.errorMessage
                page.lastActionSuccess = false
                page.logsExpanded = true
            } else if (page.trackedTransaction.state === PackageTransaction.Failed) {
                page.lastActionMessage =
                    page.trackedTransaction.errorMessage.length > 0
                    ? page.trackedTransaction.errorMessage
                    : "İşlem başarısız."

                page.lastActionSuccess = false
                page.logsExpanded = true

                page.refreshPackageStatus()

            } else if (page.trackedTransaction.state === PackageTransaction.Cancelled) {
                page.lastActionMessage = "İşlem iptal edildi."
                page.lastActionSuccess = false
                page.logsExpanded = false

                page.refreshPackageStatus()
            }
        }
    }

    Component.onCompleted: {
        if (repositorySourceManager)
            repositorySourceManager.refresh()

        if (packageTransactionManager) {
            var pending =
                packageTransactionManager.pendingTransaction(
                    page.packageName
                )

            page.trackedTransaction = page.initialTransaction || pending
        }

        page.refreshPackageStatus()
    }

    function refreshPackageStatus() {
        if (page.versionIsPendingUpdate)
            packageStatus.checkInstalledPending(page.packageName, page.pendingUpdateVersion)
        else
            packageStatus.checkInstalled(page.packageName, page.versionText)
    }

    // Birincil eylem: kur / güncelle / depo hazırla; kurulu ve güncel ise açar.
    function runPrimaryAction() {
        page.logsExpanded = false
        page.lastActionMessage = ""

        // Repo hazır değilse DNF5 transaction oluşturma.
        // Uygun repo aksiyonu varsa önce onu çalıştır.
        if (page.repositoryBlocked) {
            if (page.repositoryActionAvailable)
                page.repositorySourceManager.executeRoAsdAction()
            return
        }

        if (!packageStatus.installed)
            page.startInstallTransaction()
        else if (packageStatus.updateAvailable)
            page.startUpgradeTransaction()
        else
            removeConfirmDialog.open()
    }

    function launchApp() {
        appLauncher.launch(page.packageName)
        page.lastActionMessage = appLauncher.statusText
        page.lastActionSuccess = true
    }

    // Önizlemeden "Kur" ile gelindiyse, durum ve depo denetimi bitince kurulum bir kez
    // başlatılır. Depo eylemi gerekiyorsa (Ro-ASD deposu kurulu/etkin değil) otomatik
    // eylem ATLANIR: pkexec ile depo kurma/etkinleştirme kullanıcının kendi basışıyla
    // olmalıdır; sayfa yalnız açılır ve düğme "Depoyu hazırla" gibi görünür.
    function tryAutoInstall() {
        if (!page.autoInstall || page.autoInstallHandled || packageStatus.checking)
            return
        if (page.repositorySourceManager && page.repositorySourceManager.checking)
            return
        page.autoInstallHandled = true
        if (page.repositoryBlocked || packageStatus.installed || page.transactionRunning)
            return
        page.runPrimaryAction()
    }

    Connections {
        target: packageStatus
        function onCheckingChanged() { page.tryAutoInstall() }
    }

    Connections {
        target: page.repositorySourceManager
        function onCheckingChanged() { page.tryAutoInstall() }
    }

    // Pencere düzeyindeki Escape önce açık pencereyi kapatsın.
    function dismissOnEscape() {
        if (screenshotViewer.opened) {
            screenshotViewer.close()
            return true
        }
        if (removeConfirmDialog.visible) {
            removeConfirmDialog.close()
            return true
        }
        return false
    }

    readonly property var detailTags: {
        const out = []
        for (let i = 0; i < page.effectiveSources.length; ++i)
            out.push({ text: page.sourceNames[page.effectiveSources[i]] || page.effectiveSources[i],
                       kind: "neutral" })
        if (page.categoryText.length > 0)
            out.push({ text: page.categoryText, kind: "accent" })
        if (page.subcategoryText.length > 0)
            out.push({ text: page.subcategoryText, kind: "neutral" })
        if (packageStatus.installed)
            out.push({ text: "Kurulu", kind: "positive" })
        if (packageStatus.updateAvailable)
            out.push({ text: "Güncelleme var", kind: "warning" })
        return out
    }

    readonly property string sourceSummary: {
        const names = []
        for (let i = 0; i < page.effectiveSources.length; ++i)
            names.push(page.sourceNames[page.effectiveSources[i]] || page.effectiveSources[i])
        return names.join(", ")
    }

    FlatpakScreenshotViewer {
        id: screenshotViewer
        screenshotUrls: page.screenshotUrls || []
        applicationName: page.appName
    }

    DetailScaffold {
        id: scaffold
        anchors.fill: parent

        appName: page.appName
        developer: page.developerText
        iconUrl: page.iconUrl
        summaryText: page.summaryText
        aboutText: page.descriptionText.length > 0 ? page.descriptionText : page.summaryText
        categoryKey: page.categoryKey
        categoryName: page.categoryText
        homeLabel: page.homeLabel
        tags: page.detailTags
        stats: [
            ["Sürüm", page.versionText],
            ["Geliştirici", page.developerText],
            ["Lisans", page.licenseText],
            ["Kurulu sürüm", packageStatus.installedVersion],
            ["Kaynak", page.sourceSummary]
        ]
        infoRows: [
            ["Paket", page.packageName],
            ["Sürüm", page.versionText],
            ["Kurulu sürüm", packageStatus.installedVersion],
            ["Yayın tarihi", page.dateText],
            ["Lisans", page.licenseText],
            ["Kaynak", page.sourceSummary],
            ["Kategori", page.categoryText + (page.subcategoryText.length > 0
                                              ? " › " + page.subcategoryText : "")],
            ["Kimlik", page.appId]
        ]
        links: []
        screenshots: page.screenshotUrls || []
        similarApps: page.similarApps
        sources: page.effectiveSources
        currentSource: page.currentSource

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
                    // Kurulu ve güncel değilse "Aç"; diğer durumlarda ilgili işlem.
                    accented: true
                    text: page.transactionRunning ? page.primaryActionText
                          : page.repositoryBlocked ? page.primaryActionText
                          : !packageStatus.installed ? "Kur"
                          : packageStatus.updateAvailable ? "Güncelle" : "Aç"
                    Layout.minimumWidth: Kirigami.Units.gridUnit * 7
                    Layout.preferredHeight: Kirigami.Units.gridUnit * 2.4
                    enabled: !packageStatus.checking && !page.transactionRunning
                             && (!page.repositoryBlocked || page.repositoryActionAvailable)
                    onClicked: {
                        if (packageStatus.installed && !packageStatus.updateAvailable
                                && !page.repositoryBlocked)
                            page.launchApp()
                        else
                            page.runPrimaryAction()
                    }
                }
                ThemedActionButton {
                    visible: packageStatus.installed && !page.transactionRunning
                             && (packageStatus.updateAvailable || page.repositoryBlocked)
                    text: "Aç"
                    Layout.preferredHeight: Kirigami.Units.gridUnit * 2.4
                    onClicked: page.launchApp()
                }
                ThemedActionButton {
                    visible: packageStatus.installed && !page.transactionRunning
                    outlined: true
                    text: "Kaldır"
                    Layout.preferredHeight: Kirigami.Units.gridUnit * 2.4
                    onClicked: {
                        page.logsExpanded = false
                        page.lastActionMessage = ""
                        removeConfirmDialog.open()
                    }
                }
            }
        ]

        statusContent: [
            // İşlem durumu: ilerleme, iptal ve sonuç iletisi.
            Rectangle {
                Layout.fillWidth: true
                visible: page.transactionRunning || page.lastActionMessage.length > 0
                         || page.repositoryBlocked
                implicitHeight: statusColumn.implicitHeight + RoTokens.spaceMd * 2
                radius: RoTokens.radiusMd
                color: Kirigami.ColorUtils.linearInterpolation(
                    Kirigami.Theme.backgroundColor, Kirigami.Theme.textColor, RoTokens.opacityMixCard)
                ColumnLayout {
                    id: statusColumn
                    anchors.fill: parent
                    anchors.margins: RoTokens.spaceMd
                    spacing: RoTokens.spaceSm
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: RoTokens.spaceMd
                        Label {
                            Layout.fillWidth: true
                            text: page.displayStatusText
                            color: page.displayStatusColor
                            font.bold: true
                            wrapMode: Text.WordWrap
                        }
                        ThemedActionButton {
                            visible: page.transactionRunning
                            text: page.trackedTransaction && page.trackedTransaction.cancelRequested
                                  ? "İptal kaydedildi"
                                  : page.canCancelTransaction ? "İptal Et" : "İptal edilemez"
                            enabled: page.canCancelTransaction
                            onClicked: page.packageTransactionManager.cancelTransaction(page.trackedTransaction)
                        }
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        visible: page.transactionRunning
                        spacing: RoTokens.spaceMd
                        ProgressBar {
                            Layout.fillWidth: true
                            from: 0
                            to: 100
                            value: page.transactionProgress
                        }
                        Label {
                            text: page.transactionPhaseText + "  %" + page.transactionProgress
                            font: Kirigami.Theme.smallFont
                            color: page.secondaryText
                        }
                    }
                }
            },
            // Teknik günlük: varsayılan kapalı.
            ColumnLayout {
                Layout.fillWidth: true
                visible: page.trackedTransaction !== null
                spacing: RoTokens.spaceSm
                Button {
                    flat: true
                    icon.name: page.logsExpanded ? "arrow-down" : "arrow-right"
                    text: page.logsExpanded ? "Teknik işlem günlüklerini gizle"
                                            : "Teknik işlem günlüklerini göster"
                    onClicked: page.logsExpanded = !page.logsExpanded
                }
                Rectangle {
                    Layout.fillWidth: true
                    visible: page.logsExpanded
                    implicitHeight: Math.min(Kirigami.Units.gridUnit * 18,
                                             logColumn.implicitHeight + RoTokens.spaceMd * 2)
                    radius: RoTokens.radiusMd
                    color: Kirigami.ColorUtils.linearInterpolation(
                        Kirigami.Theme.backgroundColor, Kirigami.Theme.textColor,
                        RoTokens.opacityMixCard)
                    clip: true
                    ColumnLayout {
                        id: logColumn
                        anchors.fill: parent
                        anchors.margins: RoTokens.spaceMd
                        spacing: RoTokens.spaceSm
                        RowLayout {
                            Layout.fillWidth: true
                            Label {
                                text: "Teknik İşlem Günlüğü"
                                font.bold: true
                                Layout.fillWidth: true
                                elide: Text.ElideRight
                            }
                            ThemedActionButton {
                                text: "Günlüğü Kopyala"
                                onClicked: {
                                    if (page.trackedTransaction)
                                        page.trackedTransaction.copyTechnicalLog(page.transactionTechnicalText)
                                }
                            }
                        }
                        ScrollView {
                            id: technicalLogScroll
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            Layout.preferredHeight: Kirigami.Units.gridUnit * 12
                            clip: true
                            // Salt okunur TextEdit: metin seçme, sarma ve kaydırma korunur.
                            TextEdit {
                                width: technicalLogScroll.availableWidth
                                text: page.transactionTechnicalText
                                readOnly: true
                                selectByMouse: true
                                wrapMode: TextEdit.Wrap
                                font: Kirigami.Theme.fixedWidthFont
                                color: Kirigami.Theme.textColor
                            }
                        }
                    }
                }
            }
        ]

        aboutContent: [
            RowLayout {
                Layout.fillWidth: true
                spacing: RoTokens.spaceMd
                Label {
                    Layout.fillWidth: true
                    text: page.repositoryBlocked ? page.repositoryBlockedText : packageStatus.statusText
                    color: page.secondaryText
                    wrapMode: Text.WordWrap
                    font: Kirigami.Theme.smallFont
                }
                ThemedActionButton {
                    text: "Durumu Yenile"
                    enabled: !packageStatus.checking && !page.transactionRunning
                    onClicked: page.refreshPackageStatus()
                }
            },
            Label {
                Layout.fillWidth: true
                text: packageStatus.installed
                      ? "Bu uygulama sistemde yüklü."
                      : "Kur/Güncelle/Kaldır işlemleri DNF5 üzerinden yapılır."
                color: page.secondaryText
                font: Kirigami.Theme.smallFont
                wrapMode: Text.WordWrap
            }
        ]
    }

    // KALDIRMA ONAY PENCERESİ
    Dialog {
        id: removeConfirmDialog
        parent: Overlay.overlay
        anchors.centerIn: parent
        modal: true
        closePolicy: Popup.NoAutoClose
        title: "Uygulamayı kaldır"
        width: Math.max(0, Math.min(520, page.width - RoTokens.spaceXl * 2))
        standardButtons: Dialog.NoButton

        onOpened: cancelRemoveButton.forceActiveFocus(Qt.TabFocusReason)

        ColumnLayout {
            width: parent.width
            spacing: RoTokens.spaceMd

            Label {
                Layout.fillWidth: true
                text: page.appName + " uygulamasını sistemden kaldırmak istediğine emin misin?"
                wrapMode: Text.WordWrap
            }
            Label {
                Layout.fillWidth: true
                text: "Bu işlem yalnızca seçili paketi kaldırır. İşlem sırasında sistem yönetici yetkisi isteyebilir."
                wrapMode: Text.WordWrap
                color: page.secondaryText
                font: Kirigami.Theme.smallFont
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: RoTokens.spaceMd
                ThemedActionButton {
                    id: cancelRemoveButton
                    text: "Vazgeç"
                    Layout.fillWidth: true
                    Layout.preferredHeight: Kirigami.Units.gridUnit * 2.4
                    KeyNavigation.tab: confirmRemoveButton
                    KeyNavigation.backtab: confirmRemoveButton
                    onClicked: removeConfirmDialog.close()
                }
                ThemedActionButton {
                    id: confirmRemoveButton
                    text: "Kaldır"
                    accented: true
                    Layout.fillWidth: true
                    Layout.preferredHeight: Kirigami.Units.gridUnit * 2.4
                    KeyNavigation.tab: cancelRemoveButton
                    KeyNavigation.backtab: cancelRemoveButton
                    onClicked: {
                        removeConfirmDialog.close()
                        page.logsExpanded = false
                        page.lastActionMessage = ""
                        page.startRemoveTransaction()
                    }
                }
            }
        }
    }
}
