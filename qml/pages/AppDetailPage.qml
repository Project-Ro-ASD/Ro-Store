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

    TransferEstimator {
        id: heroEstimator
        transaction: page.transactionRunning ? page.trackedTransaction : null
    }

    // Başlık kartındaki yüzde: hazırlık/onay aşamasında bilinmez (-1, belirsiz çubuk).
    readonly property int heroPercent: {
        if (!page.transactionRunning)
            return -1
        const st = page.trackedTransaction.state
        if (st === PackageTransaction.Queued || st === PackageTransaction.Resolving
                || st === PackageTransaction.Ready)
            return -1
        return heroEstimator.percent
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
            page.startRemoveTransaction()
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
        if (depsDialog.opened) {
            depsDialog.close()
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
            [packageStatus.installed ? "Diskte" : "Boyut", page.sizeStatText],
            ["Kaynak", page.sourceSummary]
        ]
        infoRows: [
            ["Paket", page.packageName],
            ["Sürüm", page.versionText],
            ["Kurulu sürüm", packageStatus.installedVersion],
            ["İndirme boyutu", packageStatus.installed ? "" : page.sizeText(page.planDownloadBytes)],
            [packageStatus.installed ? "Diskte kapladığı" : "Kurulunca kaplayacağı",
             page.sizeText(page.planInstallBytes)],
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
        statusVisible: (!page.transactionRunning && page.lastActionMessage.length > 0)
                       || page.repositoryBlocked || page.trackedTransaction !== null
        sources: page.effectiveSources
        currentSource: page.currentSource

        onBackRequested: page.backRequested()
        onHomeRequested: page.homeRequested()
        onCategoryRequested: function(key) { page.categoryRequested(key) }
        onScreenshotRequested: function(index) { screenshotViewer.openAt(index) }
        onSimilarRequested: function(app) { page.similarRequested(app) }
        onSourcePicked: function(source) { page.sourceRequested(source) }

        cta: [
            // İşlem sürerken: ilerleme, hız, kalan süre ve İptal başlık kartında (indirme
            // kartıyla aynı TransferEstimator verisi; iki yerde aynı sayılar görünür).
            ColumnLayout {
                visible: page.transactionRunning
                Layout.preferredWidth: Kirigami.Units.gridUnit * 18
                Layout.maximumWidth: Kirigami.Units.gridUnit * 18
                spacing: RoTokens.spaceXs
                RowLayout {
                    Layout.fillWidth: true
                    Label {
                        Layout.fillWidth: true
                        text: page.transactionPhaseText
                        font.bold: true
                        elide: Text.ElideRight
                    }
                    Label {
                        visible: page.heroPercent >= 0
                        text: "%" + page.heroPercent
                        font.bold: true
                    }
                }
                ProgressBar {
                    Layout.fillWidth: true
                    from: 0
                    to: 100
                    value: Math.max(0, page.heroPercent)
                    indeterminate: page.heroPercent < 0
                }
                RowLayout {
                    Layout.fillWidth: true
                    spacing: RoTokens.spaceSm
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 0
                        Label {
                            Layout.fillWidth: true
                            visible: heroEstimator.hasBytes
                            text: (heroEstimator.speedText.length > 0 ? heroEstimator.speedText : "—")
                                  + (heroEstimator.etaText.length > 0
                                     ? "  ·  " + (heroEstimator.etaSeconds >= 0 ? "kalan " : "")
                                       + heroEstimator.etaText
                                     : "")
                            font: Kirigami.Theme.smallFont
                            elide: Text.ElideRight
                        }
                        Label {
                            Layout.fillWidth: true
                            visible: heroEstimator.hasBytes
                            text: heroEstimator.sizeText
                            font: Kirigami.Theme.smallFont
                            color: page.secondaryText
                            elide: Text.ElideRight
                        }
                    }
                    ThemedActionButton {
                        text: page.trackedTransaction && page.trackedTransaction.cancelRequested
                              ? "İptal kaydedildi"
                              : page.canCancelTransaction ? "İptal" : "İptal edilemez"
                        enabled: page.canCancelTransaction
                        onClicked: page.packageTransactionManager.cancelTransaction(page.trackedTransaction)
                    }
                }
            },
            RowLayout {
                visible: !page.transactionRunning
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
                    Layout.minimumWidth: Kirigami.Units.gridUnit * 6
                    Layout.preferredHeight: Kirigami.Units.gridUnit * 2.4
                    enabled: !packageStatus.checking
                    // Kaldırılacak paketlerin listesiyle tek onay penceresi ana pencerede açılır.
                    onClicked: page.startRemoveTransaction()
                }
            }
        ]

        statusContent: [
            // İşlem durumu: ilerleme, iptal ve sonuç iletisi.
            Rectangle {
                Layout.fillWidth: true
                visible: (!page.transactionRunning && page.lastActionMessage.length > 0)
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

        // Bilgiler panelinin altında: kurulumda gelecek (kuruluysa kaldırmada gidecek) paketler.
        infoContent: [
            Kirigami.Separator { Layout.fillWidth: true },
            Button {
                Layout.fillWidth: true
                flat: true
                icon.name: "view-list-details"
                text: (packageStatus.installed ? "Birlikte kaldırılacakları listele"
                                               : "Bağımlılıkları listele")
                      + (page.planReady && page.depsRows.length > 0 ? " (" + page.depsRows.length + ")" : "")
                enabled: !packageStatus.checking
                onClicked: page.openDependencies()
            }
        ]
    }

    // Paket planı: ayrı bir DNF5 oturumunda yalnız çözülür; hiçbir şey kurulmaz/kaldırılmaz.
    // Sayfa açılınca bir kez hesaplanır: boyut bilgisi ve bağımlılık listesi buradan gelir.
    // Kurulu değilse kurulum planı (indirilecekler), kuruluysa kaldırma planı (gidecekler).
    property bool planLoading: false
    property bool planReady: false
    property bool planForRemove: false
    property string planError: ""
    property var depsRows: []
    property real planDownloadBytes: 0
    property real planInstallBytes: 0
    property real appInstallBytes: 0
    property bool planRequested: false

    readonly property string sizeStatText: {
        if (page.planLoading) return "Hesaplanıyor…"
        if (!page.planReady) return ""
        if (packageStatus.installed)
            return page.sizeText(page.appInstallBytes)
        return page.sizeText(page.planDownloadBytes)
    }

    function sizeText(bytes) {
        var size = Number(bytes)
        if (!isFinite(size) || size <= 0) return ""
        if (size < 1024 * 1024) return Math.max(1, Math.round(size / 1024)) + " KB"
        if (size < 1024 * 1024 * 1024)
            return (size / (1024 * 1024)).toLocaleString(Qt.locale("tr_TR"), "f", 1) + " MB"
        return (size / (1024 * 1024 * 1024)).toLocaleString(Qt.locale("tr_TR"), "f", 2) + " GB"
    }

    function requestPlan() {
        if (page.planLoading || page.packageName.length === 0 || packageStatus.checking
                || page.transactionRunning)
            return
        page.planRequested = true
        page.planLoading = true
        page.planReady = false
        page.planError = ""
        page.planForRemove = packageStatus.installed
        depsBackend.resolveTransaction(page.packageName,
            page.planForRemove ? Dnf5Backend.Remove : Dnf5Backend.Install,
            page.planForRemove ? "" : page.transactionRepositoryId)
    }

    function openDependencies() {
        if (!page.planReady || page.planForRemove !== packageStatus.installed)
            page.requestPlan()
        depsDialog.open()
    }

    // Durum denetimi bitince (ve her kurma/kaldırma sonrası yeniden) plan hesaplanır.
    Connections {
        target: packageStatus
        function onCheckingChanged() {
            if (!packageStatus.checking
                    && (!page.planRequested || page.planForRemove !== packageStatus.installed))
                page.requestPlan()
        }
    }

    Dnf5Backend {
        id: depsBackend
        onTransactionResolved: function(operation, packageName, result, items, totalBytes) {
            const rows = []
            let download = 0, install = 0, own = 0
            for (let i = 0; i < items.length; ++i) {
                const pkg = items[i].object || {}
                const dl = Number(pkg.download_size || 0)
                const inst = Number(pkg.install_size || 0)
                download += dl
                install += inst
                if (pkg.name === page.packageName) {
                    own += inst
                    continue
                }
                if (!pkg.name)
                    continue
                const reason = String(items[i].reason || "")
                rows.push({
                    name: pkg.name,
                    version: pkg.version || "",
                    note: reason === "Weak Dependency" ? "isteğe bağlı"
                        : reason === "Dependency" ? "bağımlılık"
                        : reason === "Clean" ? "artık gereksiz" : "",
                    size: page.sizeText(operation === Dnf5Backend.Remove ? inst : dl)
                })
            }
            rows.sort(function(a, b) { return a.name.localeCompare(b.name) })
            page.depsRows = rows
            page.planDownloadBytes = download
            page.planInstallBytes = install
            page.appInstallBytes = own
            page.planLoading = false
            page.planReady = true
            depsBackend.closeSession()
        }
        onTransactionResolveFailed: function(operation, packageName, error) {
            page.planError = error
            page.planLoading = false
            page.planReady = false
            depsBackend.closeSession()
        }
    }

    Dialog {
        id: depsDialog
        parent: Overlay.overlay
        anchors.centerIn: parent
        modal: true
        title: page.planForRemove ? page.appName + " ile birlikte kaldırılacaklar"
                                  : page.appName + " — bağımlılıklar"
        width: Math.max(0, Math.min(560, page.width - RoTokens.spaceXl * 2))
        height: Math.max(0, Math.min(560, page.height - RoTokens.spaceXl * 2))
        standardButtons: Dialog.Close

        ColumnLayout {
            anchors.fill: parent
            spacing: RoTokens.spaceMd

            Label {
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                color: page.planError.length > 0 ? Kirigami.Theme.negativeTextColor : Kirigami.Theme.textColor
                text: page.planLoading ? "Paket planı hesaplanıyor…"
                    : page.planError.length > 0 ? "Paket planı hesaplanamadı: " + page.planError
                    : !page.planReady ? ""
                    : page.planForRemove
                      ? (page.depsRows.length === 0
                         ? "Yalnız bu paket kaldırılır."
                         : page.depsRows.length + " paket daha birlikte kaldırılır. Toplam "
                           + page.sizeText(page.planInstallBytes) + " yer açılır.")
                      : (page.depsRows.length === 0
                         ? "Ek paket gerekmiyor. İndirme: " + page.sizeText(page.planDownloadBytes)
                         : page.depsRows.length + " ek paket kurulacak. Toplam indirme "
                           + page.sizeText(page.planDownloadBytes) + ", diskte "
                           + page.sizeText(page.planInstallBytes) + ".")
            }

            BusyIndicator {
                Layout.alignment: Qt.AlignHCenter
                visible: page.planLoading
                running: visible
            }

            ScrollView {
                Layout.fillWidth: true
                Layout.fillHeight: true
                visible: page.planReady && page.depsRows.length > 0
                clip: true
                ListView {
                    model: page.depsRows
                    spacing: RoTokens.spaceXs
                    delegate: RowLayout {
                        required property var modelData
                        width: ListView.view.width
                        spacing: RoTokens.spaceSm
                        Label {
                            Layout.fillWidth: true
                            text: modelData.name
                            elide: Text.ElideRight
                        }
                        Label {
                            visible: modelData.note.length > 0
                            text: modelData.note
                            color: page.secondaryText
                            font: Kirigami.Theme.smallFont
                        }
                        Label {
                            Layout.minimumWidth: Kirigami.Units.gridUnit * 4
                            horizontalAlignment: Text.AlignRight
                            text: modelData.size
                            color: page.secondaryText
                            font: Kirigami.Theme.smallFont
                        }
                    }
                }
            }
        }
    }
}
