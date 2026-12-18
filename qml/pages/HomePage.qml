pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import RoStore 1.0
import "../components"

// Ana sayfa = "Bu cihaz": kurulu uygulamalar, bekleyen güncellemeler, Ro-ASD vitrini
// ve kurulu uygulamaların kategorilerine göre öneriler. Arama üst çubuktadır.
Item {
    id: page

    property var catalog                 // UnifiedCatalogModel
    property var roCatalog               // CatalogModel (yükleme/hata durumu için)
    property var sourceManager: null
    property int updateCount: 0
    // Kurulu uygulamalar: [{name, appId, iconUrl, source: "rpm"|"flatpak", ...}]
    property var installedApps: []
    // Ro-ASD sürüm duyurusu; veri kaynağı yokken boş kalır ve kart görünmez.
    property var releaseInfo: null
    property bool fedoraLoading: false

    signal updatesRequested()
    signal installedRequested()
    signal exploreRequested(string category)
    signal appRequested(var app)            // katalog kaydı (vitrin, öneriler)
    signal installedAppRequested(var app)   // başlatıcı ızgarasından
    signal launchRequested(var app)
    signal reloadRequested()
    signal repositoryActionRequested()
    signal releaseDetailsRequested()

    readonly property int sideMargin: width < 640 ? RoTokens.spaceLg : RoTokens.spaceXl
    readonly property color secondaryText: Kirigami.ColorUtils.linearInterpolation(
        Kirigami.Theme.backgroundColor, Kirigami.Theme.textColor, RoMix.mixSecondaryText)
    readonly property color cardColor: Kirigami.ColorUtils.linearInterpolation(
        Kirigami.Theme.backgroundColor, Kirigami.Theme.textColor, RoTokens.opacityMixCard)
    readonly property bool catalogReady: catalog ? catalog.totalCount > 0 : false

    // Kaynak dağılımı: kurulu uygulamaları RPM ve Flatpak olarak say.
    readonly property var sourceChips: {
        let rpm = 0
        let flatpak = 0
        const apps = installedApps || []
        for (let i = 0; i < apps.length; ++i) {
            if (apps[i].source === "flatpak")
                ++flatpak
            else
                ++rpm
        }
        const chips = []
        if (rpm > 0) chips.push({ label: "RPM · " + rpm })
        if (flatpak > 0) chips.push({ label: "Flatpak · " + flatpak })
        return chips
    }
    readonly property var topCategories: catalog && catalog.totalCount >= 0
                                         ? catalog.topInstalledCategories(3) : []
    readonly property int installedCategoryCount: catalog && catalog.totalCount >= 0
                                                  ? catalog.topInstalledCategories(100).length : 0
    readonly property var featured: catalog && catalog.totalCount >= 0 ? catalog.roAsdFeatured(5) : []

    // Vitrin slaytları: Ro-ASD kataloğundakiler + "Keşfet'e göz at".
    readonly property var slides: {
        if (!catalogReady)
            return []
        const list = []
        for (let i = 0; i < featured.length; ++i)
            list.push({ kind: "app", app: featured[i] })
        list.push({ kind: "explore" })
        return list
    }

    function formatCount(n) {
        return n.toLocaleString(Qt.locale("tr_TR"), "f", 0)
    }

    Flickable {
        id: flick
        anchors.fill: parent
        clip: true
        contentWidth: width
        contentHeight: column.implicitHeight + RoTokens.spaceXl * 2
        boundsBehavior: Flickable.StopAtBounds
        QQC2.ScrollBar.vertical: QQC2.ScrollBar {}

        ColumnLayout {
            id: column
            x: page.sideMargin
            y: RoTokens.spaceLg
            width: flick.width - page.sideMargin * 2
            spacing: RoTokens.spaceXl

            // Bu cihaz başlığı + güncelleme düğmesi.
            RowLayout {
                Layout.fillWidth: true
                spacing: RoTokens.spaceLg

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: RoTokens.spaceXs
                    Kirigami.Heading {
                        level: 1
                        text: "Bu cihaz"
                    }
                    QQC2.Label {
                        Layout.fillWidth: true
                        color: page.secondaryText
                        elide: Text.ElideRight
                        text: page.installedApps.length + " uygulama kurulu"
                              + (page.installedCategoryCount > 0
                                 ? " · " + page.installedCategoryCount + " kategori" : "")
                    }
                    Flow {
                        Layout.fillWidth: true
                        spacing: RoTokens.spaceSm
                        visible: page.sourceChips.length > 0
                        Repeater {
                            model: page.sourceChips
                            // Bilgi çipi (etkileşimsiz): tek başına çipte hap biçim serbesttir.
                            delegate: Rectangle {
                                required property var modelData
                                implicitWidth: chipLabel.implicitWidth + RoTokens.spaceMd * 2
                                implicitHeight: chipLabel.implicitHeight + RoTokens.spaceXs * 2
                                radius: height / 2
                                color: Kirigami.ColorUtils.linearInterpolation(
                                    Kirigami.Theme.backgroundColor, Kirigami.Theme.textColor,
                                    RoTokens.opacityMixPressed)
                                QQC2.Label {
                                    id: chipLabel
                                    anchors.centerIn: parent
                                    text: parent.modelData.label
                                    font: Kirigami.Theme.smallFont
                                }
                            }
                        }
                    }
                }
                QQC2.Button {
                    Layout.alignment: Qt.AlignTop
                    icon.name: "view-refresh"
                    highlighted: page.updateCount > 0
                    text: page.updateCount > 0 ? page.formatCount(page.updateCount) + " güncelleme bekliyor"
                                               : "Sistem güncel"
                    onClicked: page.updatesRequested()
                }
            }

            // Ro-ASD sürüm duyurusu (veri bağlanana kadar görünmez).
            ReleaseAnnouncement {
                Layout.fillWidth: true
                releaseInfo: page.releaseInfo
                onDetailsRequested: page.releaseDetailsRequested()
            }

            // Ro-ASD deposu hazır değilse eylem kartı (var olan akış korunur).
            Rectangle {
                Layout.fillWidth: true
                visible: page.sourceManager && !page.sourceManager.checking
                         && !page.sourceManager.roAsdReady
                implicitHeight: repoLayout.implicitHeight + RoTokens.spaceLg * 2
                radius: RoTokens.radiusMd
                color: page.cardColor
                RowLayout {
                    id: repoLayout
                    anchors.fill: parent
                    anchors.margins: RoTokens.spaceLg
                    spacing: RoTokens.spaceLg
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: RoTokens.spaceXs
                        QQC2.Label {
                            text: "Ro-ASD uygulama kaynağı"
                            font.bold: true
                        }
                        QQC2.Label {
                            Layout.fillWidth: true
                            wrapMode: Text.WordWrap
                            color: page.secondaryText
                            text: page.sourceManager ? page.sourceManager.roAsdStatusText : ""
                        }
                        QQC2.Label {
                            Layout.fillWidth: true
                            visible: page.sourceManager && page.sourceManager.repositoryActionError.length > 0
                            wrapMode: Text.WordWrap
                            color: Kirigami.Theme.negativeTextColor
                            text: page.sourceManager ? page.sourceManager.repositoryActionError : ""
                        }
                    }
                    QQC2.Button {
                        visible: page.sourceManager && page.sourceManager.roAsdActionAvailable
                        text: page.sourceManager && page.sourceManager.repositoryActionRunning
                              ? "İşlem sürüyor…"
                              : (page.sourceManager ? page.sourceManager.roAsdActionText : "")
                        enabled: page.sourceManager && !page.sourceManager.repositoryActionRunning
                        onClicked: {
                            if (!page.sourceManager) return
                            if (page.sourceManager.roAsdActionText === "Tekrar Dene")
                                page.sourceManager.refresh()
                            else
                                page.repositoryActionRequested()
                        }
                    }
                }
            }

            // Katalog yokken: yükleniyor ya da hata durumu.
            Rectangle {
                Layout.fillWidth: true
                visible: !page.catalogReady
                implicitHeight: stateColumn.implicitHeight + RoTokens.spaceXl * 2
                radius: RoTokens.radiusLg
                color: page.cardColor
                ColumnLayout {
                    id: stateColumn
                    anchors.centerIn: parent
                    width: Math.min(parent.width - RoTokens.spaceXl * 2, Kirigami.Units.gridUnit * 28)
                    spacing: RoTokens.spaceMd
                    readonly property bool busy: (page.roCatalog && page.roCatalog.loading) || page.fedoraLoading
                    QQC2.BusyIndicator {
                        Layout.alignment: Qt.AlignHCenter
                        running: stateColumn.busy
                        visible: stateColumn.busy
                    }
                    Kirigami.Heading {
                        Layout.fillWidth: true
                        level: 3
                        horizontalAlignment: Text.AlignHCenter
                        text: stateColumn.busy ? "Katalog yükleniyor…" : "Katalog şu an alınamıyor"
                    }
                    QQC2.Label {
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignHCenter
                        wrapMode: Text.WordWrap
                        color: page.secondaryText
                        text: stateColumn.busy
                              ? "Vitrin ve öneriler katalog hazır olunca burada görünür."
                              : (page.roCatalog && page.roCatalog.error.length > 0
                                 ? page.roCatalog.error
                                 : "Bağlantını kontrol edip yeniden dene. Kurulu uygulamaların aşağıda görünmeye devam eder.")
                    }
                    QQC2.Button {
                        Layout.alignment: Qt.AlignHCenter
                        visible: !stateColumn.busy
                        text: "Yeniden dene"
                        icon.name: "view-refresh"
                        onClicked: page.reloadRequested()
                    }
                }
            }

            // Vitrin.
            Rectangle {
                id: showcase
                Layout.fillWidth: true
                Layout.preferredHeight: Math.round(Kirigami.Units.gridUnit * 11)
                visible: page.slides.length > 0
                radius: RoTokens.radiusLg
                color: page.cardColor
                clip: true

                property int current: 0
                readonly property int count: page.slides.length

                function goTo(i) {
                    if (count === 0) return
                    current = (i + count) % count
                    slideTimer.restart()
                }
                onCountChanged: if (current >= count) current = 0

                HoverHandler { id: showcaseHover }
                // Fare üstündeyken ya da sayfa görünmezken otomatik geçiş durur.
                Timer {
                    id: slideTimer
                    interval: 6500
                    repeat: true
                    running: showcase.count > 1 && !showcaseHover.hovered && page.visible
                    onTriggered: showcase.current = (showcase.current + 1) % showcase.count
                }

                Repeater {
                    model: page.slides
                    delegate: Item {
                        id: slide
                        required property var modelData
                        required property int index
                        readonly property bool isApp: modelData.kind === "app"
                        readonly property var app: isApp ? modelData.app : null
                        anchors.fill: parent
                        opacity: showcase.current === index ? 1 : 0
                        visible: opacity > 0
                        Behavior on opacity {
                            NumberAnimation { duration: Kirigami.Units.longDuration }
                        }

                        RowLayout {
                            anchors.fill: parent
                            anchors.margins: RoTokens.spaceXl
                            anchors.bottomMargin: RoTokens.spaceXl + RoTokens.spaceLg
                            spacing: RoTokens.spaceXl

                            // Büyük simge (uygulama) ya da simge yığını (Keşfet slaydı).
                            Item {
                                // Keşfet slaydında genişlik simge yığınının gerçek genişliğidir;
                                // sabit değer yığını metnin üzerine taşırıyordu.
                                Layout.preferredWidth: slide.isApp ? Kirigami.Units.gridUnit * 5
                                                                   : iconStack.implicitWidth
                                Layout.preferredHeight: Kirigami.Units.gridUnit * 5
                                Layout.alignment: Qt.AlignVCenter
                                visible: page.width > 560

                                Rectangle {
                                    anchors.fill: parent
                                    visible: slide.isApp
                                    radius: RoTokens.radiusLg
                                    color: Kirigami.ColorUtils.linearInterpolation(
                                        Kirigami.Theme.backgroundColor, Kirigami.Theme.textColor,
                                        RoTokens.opacityMixPressed)
                                    QQC2.Label {
                                        anchors.centerIn: parent
                                        visible: appIcon.status !== Image.Ready
                                        text: slide.app && slide.app.name ? slide.app.name.charAt(0).toUpperCase() : ""
                                        font.bold: true
                                        font.pointSize: Kirigami.Theme.defaultFont.pointSize * 2
                                        color: page.secondaryText
                                    }
                                    Image {
                                        id: appIcon
                                        anchors.fill: parent
                                        anchors.margins: RoTokens.spaceMd
                                        source: slide.app ? slide.app.iconUrl : ""
                                        asynchronous: true
                                        fillMode: Image.PreserveAspectFit
                                        sourceSize.width: 256
                                        sourceSize.height: 256
                                    }
                                }
                                Row {
                                    id: iconStack
                                    anchors.verticalCenter: parent.verticalCenter
                                    visible: !slide.isApp
                                    spacing: RoTokens.spaceSm
                                    Repeater {
                                        model: slide.isApp || !page.catalog ? [] : page.catalog.recommendations("", 4)
                                        delegate: Rectangle {
                                            required property var modelData
                                            width: Kirigami.Units.gridUnit * 3.4
                                            height: width
                                            radius: RoTokens.radiusMd
                                            color: Kirigami.ColorUtils.linearInterpolation(
                                                Kirigami.Theme.backgroundColor, Kirigami.Theme.textColor,
                                                RoTokens.opacityMixPressed)
                                            Image {
                                                anchors.fill: parent
                                                anchors.margins: RoTokens.spaceSm
                                                source: parent.modelData.iconUrl
                                                asynchronous: true
                                                fillMode: Image.PreserveAspectFit
                                                sourceSize.width: 128
                                                sourceSize.height: 128
                                            }
                                        }
                                    }
                                }
                            }

                            ColumnLayout {
                                Layout.fillWidth: true
                                Layout.alignment: Qt.AlignVCenter
                                spacing: RoTokens.spaceSm
                                QQC2.Label {
                                    font: Kirigami.Theme.smallFont
                                    color: Kirigami.Theme.highlightColor
                                    text: slide.isApp
                                          ? "Ro-ASD deposunda" + (slide.app.version ? " · sürüm " + slide.app.version : "")
                                          : "Keşfet"
                                }
                                Kirigami.Heading {
                                    Layout.fillWidth: true
                                    level: 1
                                    elide: Text.ElideRight
                                    text: slide.isApp ? slide.app.name
                                                      : (page.catalog ? page.formatCount(page.catalog.mainCount) : "0")
                                                        + " uygulama seni bekliyor"
                                }
                                QQC2.Label {
                                    Layout.fillWidth: true
                                    wrapMode: Text.WordWrap
                                    maximumLineCount: 2
                                    elide: Text.ElideRight
                                    color: page.secondaryText
                                    text: slide.isApp ? slide.app.summary
                                                      : "Ro-ASD ve Fedora uygulamalarına göz at; Flathub ayrı bölümde."
                                }
                                QQC2.Button {
                                    Layout.topMargin: RoTokens.spaceSm
                                    highlighted: true
                                    text: slide.isApp ? "İncele" : "Keşfet'e git"
                                    onClicked: {
                                        if (slide.isApp)
                                            page.appRequested(slide.app)
                                        else
                                            page.exploreRequested("")
                                    }
                                }
                            }
                        }
                    }
                }

                // Nokta göstergeleri (tek slaytta gereksiz).
                Row {
                    visible: showcase.count > 1
                    anchors.left: parent.left
                    anchors.bottom: parent.bottom
                    anchors.margins: RoTokens.spaceLg
                    spacing: RoTokens.spaceSm
                    Repeater {
                        model: showcase.count
                        delegate: QQC2.AbstractButton {
                            id: dot
                            required property int index
                            readonly property bool active: showcase.current === index
                            width: active ? Kirigami.Units.gridUnit * 1.6 : Kirigami.Units.gridUnit * 0.6
                            height: Kirigami.Units.gridUnit * 0.6
                            Behavior on width { NumberAnimation { duration: Kirigami.Units.shortDuration } }
                            Accessible.name: (index + 1) + ". slayt"
                            onClicked: showcase.goTo(index)
                            background: Rectangle {
                                radius: height / 2
                                color: dot.active
                                       ? Kirigami.Theme.highlightColor
                                       : Kirigami.ColorUtils.linearInterpolation(
                                             Kirigami.Theme.backgroundColor, Kirigami.Theme.textColor, 0.3)
                            }
                        }
                    }
                }
                Row {
                    anchors.right: parent.right
                    anchors.bottom: parent.bottom
                    anchors.margins: RoTokens.spaceMd
                    spacing: RoTokens.spaceXs
                    visible: showcase.count > 1
                    QQC2.ToolButton {
                        icon.name: "go-previous"
                        display: QQC2.AbstractButton.IconOnly
                        text: "Önceki"
                        onClicked: showcase.goTo(showcase.current - 1)
                    }
                    QQC2.ToolButton {
                        icon.name: "go-next"
                        display: QQC2.AbstractButton.IconOnly
                        text: "Sonraki"
                        onClicked: showcase.goTo(showcase.current + 1)
                    }
                }
            }

            // Uygulamaların: başlatıcı ızgarası.
            ColumnLayout {
                Layout.fillWidth: true
                spacing: RoTokens.spaceMd

                RowLayout {
                    Layout.fillWidth: true
                    Kirigami.Heading {
                        level: 2
                        text: "Uygulamaların"
                        Layout.fillWidth: true
                    }
                    QQC2.Button {
                        flat: true
                        text: "Tümü"
                        onClicked: page.installedRequested()
                    }
                }
                QQC2.Label {
                    visible: page.installedApps.length === 0
                    text: "Henüz kurulu uygulama listesi okunamadı."
                    color: page.secondaryText
                }
                Flow {
                    id: launcher
                    Layout.fillWidth: true
                    spacing: RoTokens.spaceSm
                    readonly property int columns: Math.max(2, Math.floor((width + spacing) / (Kirigami.Units.gridUnit * 6 + spacing)))
                    readonly property real cellWidth: Math.floor((width - (columns - 1) * spacing) / columns)

                    Repeater {
                        model: page.installedApps.slice(0, 16)
                        delegate: QQC2.AbstractButton {
                            id: lapp
                            required property var modelData
                            width: launcher.cellWidth
                            height: Math.round(Kirigami.Units.gridUnit * 6)
                            hoverEnabled: true
                            Accessible.name: modelData.name
                            onClicked: page.installedAppRequested(modelData)

                            background: Rectangle {
                                radius: RoTokens.radiusMd
                                color: lapp.down ? Kirigami.ColorUtils.linearInterpolation(
                                                       Kirigami.Theme.backgroundColor, Kirigami.Theme.textColor,
                                                       RoTokens.opacityMixPressed)
                                     : (lapp.hovered || lapp.visualFocus)
                                       ? Kirigami.ColorUtils.linearInterpolation(
                                             Kirigami.Theme.backgroundColor, Kirigami.Theme.textColor,
                                             RoTokens.opacityHover)
                                       : "transparent"
                                Behavior on color { ColorAnimation { duration: Kirigami.Units.shortDuration } }
                                Rectangle {
                                    anchors.fill: parent
                                    radius: parent.radius
                                    visible: lapp.visualFocus
                                    color: "transparent"
                                    border.width: 2
                                    border.color: Kirigami.Theme.focusColor
                                }
                            }
                            contentItem: Column {
                                spacing: RoTokens.spaceSm
                                topPadding: RoTokens.spaceSm
                                Item {
                                    anchors.horizontalCenter: parent.horizontalCenter
                                    width: Kirigami.Units.iconSizes.large
                                    height: width
                                    Kirigami.Icon {
                                        id: themeIcon
                                        anchors.fill: parent
                                        source: lapp.modelData.appId || "application-x-executable"
                                        fallback: "application-x-executable"
                                        visible: launcherImage.status !== Image.Ready && valid
                                    }
                                    // Simge bulunamazsa baş harf.
                                    Rectangle {
                                        anchors.fill: parent
                                        radius: RoTokens.radiusSm
                                        visible: launcherImage.status !== Image.Ready && !themeIcon.valid
                                        color: Kirigami.ColorUtils.linearInterpolation(
                                            Kirigami.Theme.backgroundColor, Kirigami.Theme.textColor,
                                            RoTokens.opacityMixPressed)
                                        QQC2.Label {
                                            anchors.centerIn: parent
                                            text: lapp.modelData.name.charAt(0).toUpperCase()
                                            font.bold: true
                                            color: page.secondaryText
                                        }
                                    }
                                    Image {
                                        id: launcherImage
                                        anchors.fill: parent
                                        source: lapp.modelData.iconUrl || ""
                                        asynchronous: true
                                        fillMode: Image.PreserveAspectFit
                                        sourceSize.width: 128
                                        sourceSize.height: 128
                                    }
                                }
                                QQC2.Label {
                                    width: lapp.width - RoTokens.spaceSm * 2
                                    anchors.horizontalCenter: parent.horizontalCenter
                                    horizontalAlignment: Text.AlignHCenter
                                    text: lapp.modelData.name
                                    elide: Text.ElideRight
                                    maximumLineCount: 2
                                    wrapMode: Text.WordWrap
                                    font: Kirigami.Theme.smallFont
                                }
                            }

                            // Fare ya da klavye odağı üstteyken hızlı "Aç".
                            QQC2.ToolButton {
                                anchors.top: parent.top
                                anchors.right: parent.right
                                visible: lapp.hovered || activeFocus
                                icon.name: "media-playback-start"
                                display: QQC2.AbstractButton.IconOnly
                                text: "Aç"
                                Accessible.name: lapp.modelData.name + " uygulamasını aç"
                                onClicked: page.launchRequested(lapp.modelData)
                            }
                        }
                    }
                }
            }

            // Kurulu uygulamaların en çok olduğu kategorilerden öneriler.
            Repeater {
                model: page.topCategories
                delegate: AppStrip {
                    required property var modelData
                    Layout.fillWidth: true
                    title: modelData.name + " için öneriler"
                    note: "Bu kategoride " + modelData.count + " uygulaman var"
                    actionText: "Keşfet'te aç"
                    apps: page.catalog && page.catalog.totalCount >= 0
                          ? page.catalog.recommendations(modelData.key, 14) : []
                    onAppClicked: function(app) { page.appRequested(app) }
                    onActionClicked: page.exploreRequested(modelData.key)
                }
            }
        }
    }
}
