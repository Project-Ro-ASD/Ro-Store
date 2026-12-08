import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "../components"

Item {
    id: page

    ThemeMetrics {
        id: metrics

        onFontScaleChanged: {
            // The home page may be inactive behind another StackView page.
            // Its GridView and Flickable must not retain the previous font's
            // geometry or scroll offset after switching back to small fonts.
            Qt.callLater(page.refreshFontLayout)
        }
    }

    function refreshFontLayout() {
        if (flick) {
            flick.contentY = 0
            flick.returnToBounds()
        }

        if (appsGrid)
            appsGrid.forceLayout()
    }

    SystemPalette {
        id: themePalette
    }

    // System-controlled readable secondary labels (not QPalette.mid).
    readonly property color secondaryText: Qt.rgba(
        themePalette.text.r, themePalette.text.g, themePalette.text.b, 0.76)
    readonly property color secondaryWindowText: Qt.rgba(
        themePalette.windowText.r, themePalette.windowText.g, themePalette.windowText.b, 0.76)

    // Blend the active accent with the foreground to keep meaningful labels
    // colored but comfortable in both light and dark color schemes.
    readonly property color mutedAccent: Qt.rgba(
        themePalette.highlight.r * 0.6 + themePalette.text.r * 0.4,
        themePalette.highlight.g * 0.6 + themePalette.text.g * 0.4,
        themePalette.highlight.b * 0.6 + themePalette.text.b * 0.4,
        1.0)
    property var catalog
    property var packageTransactionManager: null
    property var sourceManager: null

    // Ana sayfa her tekrar aktif olduğunda kartların RPM durumunu yeniler.
    property int packageStatusRefreshSerial: 0

    property bool narrow: width < Math.max(900, Math.ceil(760 * metrics.fontScale))
    property int sideMargin: Math.min(narrow ? 24 : 36,
                                      Math.max(8, Math.floor(width / 12)))
    property int contentWidth: Math.max(0, width - sideMargin * 2)

    signal reloadRequested()
    signal downloadsRequested()
    signal fedoraCatalogRequested()
    signal unifiedSearchRequested(string query)
    signal systemUpdatesRequested()
    signal flatpakRequested()
    signal installedSoftwareRequested()
    signal softwareHistoryRequested()
    signal sourceSettingsRequested()
    signal repositoryActionRequested()

    StackView.onActivated: {
        Qt.callLater(page.refreshFontLayout)
        page.packageStatusRefreshSerial += 1

        console.log(
            "HOME PACKAGE STATUS REFRESH:",
            page.packageStatusRefreshSerial
        )

        if (page.sourceManager) {
            page.sourceManager.refresh()
        }
    }
    signal appSelected(
        string title,
        string summary,
        string description,
        string category,
        string version,
        string packageName,
        string iconUrl
    )

    Flickable {
        id: flick

        anchors.fill: parent
        clip: true

        contentWidth: width
        contentHeight: contentColumn.implicitHeight + 32

        boundsBehavior: Flickable.StopAtBounds
        flickableDirection: Flickable.VerticalFlick

        ScrollBar.vertical: ScrollBar {
            policy: ScrollBar.AsNeeded
        }

        Column {
            id: contentColumn

            width: flick.width
            spacing: metrics.spaceLarge

            Item {
                width: parent.width
                height: 26
            }

            // ÜST BAR
            Item {
                width: page.contentWidth
                height: Math.max(page.narrow ? 78 : 70, headerTitleColumn.implicitHeight + metrics.spaceNormal * 2)
                x: page.sideMargin

                Column {
                    id: headerTitleColumn
                    anchors.left: parent.left
                    anchors.verticalCenter: parent.verticalCenter
                    width: page.narrow ? parent.width
                                       : Math.max(0, parent.width - headerControlsWide.width
                                                     - metrics.spaceLarge)
                    spacing: metrics.spaceCompact

                    Text {
                        width: parent.width
                        text: "Ro-Store"
                        color: themePalette.windowText
                        font.family: metrics.systemFont.family
                        font.pixelSize: page.narrow ? metrics.fontPx(28) : metrics.fontPx(32)
                        font.bold: true
                    }

                    Text {
                        width: parent.width
                        text: "Project Ro resmi uygulama mağazası"
                        wrapMode: Text.WordWrap
                        color: page.secondaryWindowText
                        font.family: metrics.systemFont.family
                        font.pixelSize: metrics.fontBodyLarge
                    }
                }

                Row {
                    id: headerControlsWide
                    visible: !page.narrow
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: metrics.spaceMedium

                    TextField {
                        id: searchFieldWide
                        width: 240
                        height: 36
                        placeholderText: "Uygulama ara..."
                        text: page.catalog ? page.catalog.searchText : ""

                        onTextChanged: {
                            if (page.catalog) {
                                page.catalog.searchText = text
                            }
                        }
                        onAccepted: page.unifiedSearchRequested(text)
                    }

                    ComboBox {
                        id: categoryBoxWide
                        width: 145
                        height: 36
                        model: page.catalog ? page.catalog.categories : ["Tümü"]

                        onActivated: {
                            if (page.catalog) {
                                page.catalog.categoryFilter = currentText
                            }
                        }
                    }

                    ThemedIconButton {
                        text: "Yenile"
                        themedIconName: "view-refresh"
                        icon.width: 16
                        icon.height: 16
                        width: 96
                        height: 36
                        onClicked: page.reloadRequested()
                    }

                    ThemedIconButton {
                        text: "Yüklemeler"
                        themedIconName: "folder-download"
                        icon.width: 16
                        icon.height: 16
                        width: 128
                        height: 36
                        onClicked: page.downloadsRequested()
                    }
                }
            }

            // KÜÇÜK EKRAN KONTROLLERİ
            Item {
                visible: page.narrow
                width: page.contentWidth
                height: visible ? downloadsButtonNarrow.y + downloadsButtonNarrow.height : 0
                x: page.sideMargin

                TextField {
                    id: searchFieldNarrow
                    x: 0
                    y: 0
                    width: parent.width
                    height: Math.max(38, implicitHeight)
                    placeholderText: "Uygulama ara..."
                    text: page.catalog ? page.catalog.searchText : ""

                    onTextChanged: {
                        if (page.catalog) {
                            page.catalog.searchText = text
                        }
                    }
                    onAccepted: page.unifiedSearchRequested(text)
                }

                Row {
                    id: filterRowNarrow
                    x: 0
                    y: searchFieldNarrow.height + metrics.spaceMedium
                    width: parent.width
                    height: Math.max(categoryBoxNarrow.height, refreshButtonNarrow.height)
                    spacing: metrics.spaceMedium

                    ComboBox {
                        id: categoryBoxNarrow
                        width: Math.max(0, parent.width - refreshButtonNarrow.width - parent.spacing)
                        height: Math.max(38, implicitHeight)
                        model: page.catalog ? page.catalog.categories : ["Tümü"]

                        onActivated: {
                            if (page.catalog) {
                                page.catalog.categoryFilter = currentText
                            }
                        }
                    }

                    KeyboardActionButton {
                        id: refreshButtonNarrow
                        text: "Yenile"
                        width: Math.max(90, implicitWidth)
                        height: Math.max(38, implicitHeight)
                        onClicked: page.reloadRequested()
                    }
                }

                ThemedIconButton {
                    id: downloadsButtonNarrow
                    x: 0
                    y: filterRowNarrow.y + filterRowNarrow.height + metrics.spaceMedium
                    width: parent.width
                    height: Math.max(38, implicitHeight)

                    text: "Yüklemeler"
                    themedIconName: "folder-download"
                    icon.width: 16
                    icon.height: 16
                    onClicked: page.downloadsRequested()
                }
            }

            ThemedActionButton {
                x: page.sideMargin
                width: page.contentWidth
                height: Math.max(42, metrics.fontPx(42))
                text: "Tüm kaynaklarda ara  →"
                accented: true
                onClicked: page.unifiedSearchRequested(page.catalog ? page.catalog.searchText : "")
            }

            ThemedActionButton {
                x: page.sideMargin
                width: page.contentWidth
                height: Math.max(42, metrics.fontPx(42))
                text: "Fedora RPM kataloğunu keşfet  →"
                accented: true
                onClicked: page.fedoraCatalogRequested()
            }

            ThemedActionButton {
                x: page.sideMargin
                width: page.contentWidth
                height: Math.max(42, metrics.fontPx(42))
                text: "Sistem Güncellemelerini Denetle  →"
                onClicked: page.systemUpdatesRequested()
            }

            ThemedActionButton {
                x: page.sideMargin
                width: page.contentWidth
                height: Math.max(42, metrics.fontPx(42))
                text: "Flatpak / Flathub mağazasını keşfet  →"
                onClicked: page.flatpakRequested()
            }

            ThemedActionButton {
                x: page.sideMargin
                width: page.contentWidth
                height: Math.max(42, metrics.fontPx(42))
                text: "Yazılım kaynaklarını yönet  →"
                onClicked: page.sourceSettingsRequested()
            }

            ThemedActionButton {
                x: page.sideMargin
                width: page.contentWidth
                height: Math.max(42, metrics.fontPx(42))
                text: "Kurulu yazılımları göster  →"
                onClicked: page.installedSoftwareRequested()
            }

            ThemedActionButton {
                x: page.sideMargin
                width: page.contentWidth
                height: Math.max(42, metrics.fontPx(42))
                text: "İşlem geçmişini göster  →"
                onClicked: page.softwareHistoryRequested()
            }

            // RO-ASD REPOSITORY DURUMU
            Rectangle {
                visible: page.sourceManager
                         && !page.sourceManager.checking
                         && !page.sourceManager.roAsdReady

                width: page.contentWidth
                height: visible
                        ? (
                            page.narrow
                            ? (
                                page.sourceManager
                                && page.sourceManager.repositoryActionError.length > 0
                                ? 190
                                : 150
                              )
                            : (
                                page.sourceManager
                                && page.sourceManager.repositoryActionError.length > 0
                                ? 132
                                : 104
                              )
                          )
                        : 0
                x: page.sideMargin

                radius: metrics.radiusPanel
                color: themePalette.window
                border.color: page.secondaryText
                border.width: 1
                antialiasing: true

                Column {
                    visible: page.narrow
                    anchors.fill: parent
                    anchors.margins: metrics.spaceLarge
                    spacing: metrics.spaceMedium

                    Text {
                        width: parent.width
                        text: "Ro-ASD Uygulama Deposu"
                        color: themePalette.windowText
                        font.family: metrics.systemFont.family
                        font.pixelSize: metrics.fontPx(17)
                        font.bold: true
                    }

                    Text {
                        width: parent.width
                        text: page.sourceManager
                              ? page.sourceManager.roAsdStatusText
                              : ""
                        color: themePalette.text
                        font.family: metrics.systemFont.family
                        font.pixelSize: metrics.fontSmall
                        wrapMode: Text.WordWrap
                    }

                    Text {
                        visible: page.sourceManager
                                 && page.sourceManager.repositoryActionError.length > 0

                        width: parent.width

                        text: page.sourceManager
                              ? page.sourceManager.repositoryActionError
                              : ""

                        color: themePalette.text
                        font.family: metrics.systemFont.family
                        font.pixelSize: metrics.fontCaption
                        wrapMode: Text.WordWrap
                    }

                    KeyboardActionButton {
                        visible: page.sourceManager
                                 && page.sourceManager.roAsdActionAvailable

                        width: parent.width
                        height: 36

                        text: page.sourceManager
                              ? (
                                  page.sourceManager.repositoryActionRunning
                                  ? "İşlem yapılıyor..."
                                  : page.sourceManager.roAsdActionText
                                )
                              : ""

                        enabled: page.sourceManager
                                 && !page.sourceManager.repositoryActionRunning

                        onClicked: {
                            if (!page.sourceManager)
                                return

                            if (page.sourceManager.roAsdActionText === "Tekrar Dene") {
                                page.sourceManager.refresh()
                                return
                            }

                            page.repositoryActionRequested()
                        }
                    }
                }

                Item {
                    visible: !page.narrow
                    anchors.fill: parent

                    Column {
                        anchors.left: parent.left
                        anchors.leftMargin: metrics.spaceExtraLarge
                        anchors.verticalCenter: parent.verticalCenter
                        width: parent.width
                               - 40
                               - (repoActionWide.visible ? 210 : 0)
                        spacing: metrics.spaceNormal

                        Text {
                            width: parent.width
                            text: "Ro-ASD Uygulama Deposu"
                            color: themePalette.windowText
                            font.family: metrics.systemFont.family
                            font.pixelSize: metrics.fontPx(17)
                            font.bold: true
                        }

                        Text {
                            width: parent.width
                            text: page.sourceManager
                                  ? page.sourceManager.roAsdStatusText
                                  : ""
                            color: themePalette.text
                            font.family: metrics.systemFont.family
                            font.pixelSize: metrics.fontSmall
                            wrapMode: Text.WordWrap
                        }

                        Text {
                            visible: page.sourceManager
                                     && page.sourceManager.repositoryActionError.length > 0

                            width: parent.width

                            text: page.sourceManager
                                  ? page.sourceManager.repositoryActionError
                                  : ""

                            color: themePalette.text
                            font.family: metrics.systemFont.family
                            font.pixelSize: metrics.fontCaption
                            wrapMode: Text.WordWrap
                        }
                    }

                    KeyboardActionButton {
                        id: repoActionWide

                        visible: page.sourceManager
                                 && page.sourceManager.roAsdActionAvailable

                        anchors.right: parent.right
                        anchors.rightMargin: metrics.spaceExtraLarge
                        anchors.verticalCenter: parent.verticalCenter

                        width: 190
                        height: 38

                        text: page.sourceManager
                              ? (
                                  page.sourceManager.repositoryActionRunning
                                  ? "İşlem yapılıyor..."
                                  : page.sourceManager.roAsdActionText
                                )
                              : ""

                        enabled: page.sourceManager
                                 && !page.sourceManager.repositoryActionRunning

                        onClicked: {
                            if (!page.sourceManager)
                                return

                            if (page.sourceManager.roAsdActionText === "Tekrar Dene") {
                                page.sourceManager.refresh()
                                return
                            }

                            page.repositoryActionRequested()
                        }
                    }
                }
            }

            // HERO ALANI
            Rectangle {
                width: page.contentWidth
                height: page.narrow
                        ? Math.max(285, heroNarrowColumn.implicitHeight
                                       + metrics.spaceExtraLarge * 2)
                        : Math.max(132, heroBadgesWide.y + heroBadgesWide.height
                                       + metrics.spaceNormal)
                x: page.sideMargin

                radius: metrics.radiusCard
                color: themePalette.base
                border.color: page.secondaryText
                border.width: 1
                antialiasing: true
                clip: true

                // Geniş ekran düzeni
                Item {
                    visible: !page.narrow
                    anchors.fill: parent

                    Rectangle {
                        x: 20
                        y: 30
                        width: 72
                        height: 72
                        radius: metrics.radiusPanel
                        color: metrics.iconTileColor(themePalette.base, themePalette.text)
                        border.width: 1
                        border.color: metrics.iconTileBorderColor(themePalette.mid, themePalette.text)
                        antialiasing: true

                        Text {
                            anchors.centerIn: parent
                            text: "R"
                            color: themePalette.highlight
                            font.family: metrics.systemFont.family
                            font.pixelSize: metrics.fontPx(36)
                            font.bold: true
                        }
                    }

                    Text {
                        id: heroTitleWide
                        x: 112
                        y: 24
                        width: parent.width - 140
                        text: "Ro uygulamalarını keşfet"
                        color: themePalette.text
                        font.family: metrics.systemFont.family
                        font.pixelSize: metrics.fontPx(24)
                        font.bold: true
                        elide: Text.ElideRight
                    }

                    Text {
                        id: heroSummaryWide
                        x: 112
                        y: heroTitleWide.y + heroTitleWide.height + metrics.spaceCompact
                        width: parent.width - 140
                        text: "Ro-Repo içindeki resmi Project Ro uygulamalarını terminal kullanmadan görüntüle, kur, güncelle veya kaldır."
                        color: themePalette.text
                        font.family: metrics.systemFont.family
                        font.pixelSize: metrics.fontBodyLarge
                        elide: Text.ElideRight
                    }

                    Row {
                        id: heroBadgesWide
                        x: 112
                        y: heroSummaryWide.y + heroSummaryWide.height + metrics.spaceNormal
                        spacing: metrics.spaceMedium

                        Rectangle {
                            radius: metrics.radiusControl
                            color: themePalette.button
                            border.color: themePalette.mid
                            border.width: 1
                            height: Math.max(32, appCountLabelWide.implicitHeight + 10)
                            width: appCountLabelWide.implicitWidth + 24

                            Text {
                                id: appCountLabelWide
                                anchors.centerIn: parent
                                text: appsGrid.count + " uygulama"
                                color: themePalette.buttonText
                                font.family: metrics.systemFont.family
                                font.pixelSize: metrics.fontSmall
                                font.bold: true
                            }
                        }

                        Rectangle {
                            radius: metrics.radiusControl
                            color: themePalette.button
                            border.color: themePalette.mid
                            border.width: 1
                            height: Math.max(32, repoLabelWide.implicitHeight + 10)
                            width: repoLabelWide.implicitWidth + 24

                            Text {
                                id: repoLabelWide
                                anchors.centerIn: parent
                                text: "Kaynak: Ro-Repo"
                                color: page.mutedAccent
                                font.family: metrics.systemFont.family
                                font.pixelSize: metrics.fontSmall
                                font.bold: true
                            }
                        }
                    }
                }

                // Küçük ekran düzeni
                Column {
                    id: heroNarrowColumn
                    visible: page.narrow
                    anchors.fill: parent
                    anchors.margins: metrics.spaceExtraLarge
                    spacing: metrics.spaceMedium

                    Rectangle {
                        width: 78
                        height: 78
                        radius: metrics.radiusCard
                        color: metrics.iconTileColor(themePalette.base, themePalette.text)
                        border.width: 1
                        border.color: metrics.iconTileBorderColor(themePalette.mid, themePalette.text)
                        antialiasing: true
                        anchors.horizontalCenter: parent.horizontalCenter

                        Text {
                            anchors.centerIn: parent
                            text: "R"
                            color: themePalette.highlight
                            font.family: metrics.systemFont.family
                            font.pixelSize: metrics.fontPx(38)
                            font.bold: true
                        }
                    }

                    Text {
                        width: parent.width
                        text: "Ro uygulamalarını keşfet"
                        color: themePalette.text
                        font.family: metrics.systemFont.family
                        font.pixelSize: metrics.fontPx(23)
                        font.bold: true
                        horizontalAlignment: Text.AlignHCenter
                        wrapMode: Text.WordWrap
                    }

                    Text {
                        width: parent.width
                        text: "Ro-Repo içindeki resmi Project Ro uygulamalarını terminal kullanmadan görüntüle, kur, güncelle veya kaldır."
                        color: themePalette.text
                        font.family: metrics.systemFont.family
                        font.pixelSize: metrics.fontBody
                        horizontalAlignment: Text.AlignHCenter
                        wrapMode: Text.WordWrap
                    }

                    Row {
                        spacing: metrics.spaceMedium
                        anchors.horizontalCenter: parent.horizontalCenter

                        Rectangle {
                            radius: metrics.radiusControl
                            color: themePalette.button
                            border.color: themePalette.mid
                            border.width: 1
                            height: Math.max(32, appCountLabelNarrow.implicitHeight + 10)
                            width: appCountLabelNarrow.implicitWidth + 24

                            Text {
                                id: appCountLabelNarrow
                                anchors.centerIn: parent
                                text: appsGrid.count + " uygulama"
                                color: themePalette.buttonText
                                font.family: metrics.systemFont.family
                                font.pixelSize: metrics.fontSmall
                                font.bold: true
                            }
                        }

                        Rectangle {
                            radius: metrics.radiusControl
                            color: themePalette.button
                            border.color: themePalette.mid
                            border.width: 1
                            height: Math.max(32, repoLabelNarrow.implicitHeight + 10)
                            width: repoLabelNarrow.implicitWidth + 24

                            Text {
                                id: repoLabelNarrow
                                anchors.centerIn: parent
                                text: "Ro-Repo"
                                color: page.mutedAccent
                                font.family: metrics.systemFont.family
                                font.pixelSize: metrics.fontSmall
                                font.bold: true
                            }
                        }
                    }
                }
            }

            // BAŞLIK
            Item {
                width: page.contentWidth
                height: Math.max(32, metrics.fontPx(32))
                x: page.sideMargin

                Text {
                    anchors.left: parent.left
                    anchors.verticalCenter: parent.verticalCenter
                    text: "Öne çıkan Ro uygulamaları"
                    color: themePalette.text
                    font.family: metrics.systemFont.family
                    font.pixelSize: page.narrow ? metrics.fontTitle : metrics.fontPx(20)
                    font.bold: true
                }

                Text {
                    visible: !page.narrow
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    text: page.catalog && page.catalog.loading ? "Katalog yükleniyor..." : ""
                    color: page.secondaryText
                    font.family: metrics.systemFont.family
                    font.pixelSize: metrics.fontSmall
                }
            }

            Text {
                visible: page.catalog && page.catalog.error.length > 0
                width: page.contentWidth
                x: page.sideMargin
                text: page.catalog ? page.catalog.error : ""
                color: themePalette.text
                font.family: metrics.systemFont.family
                font.pixelSize: metrics.fontBodyLarge
                wrapMode: Text.WordWrap
            }

            Text {
                visible: page.catalog && !page.catalog.loading && page.catalog.error.length === 0 && appsGrid.count === 0
                width: page.contentWidth
                x: page.sideMargin
                text: "Sonuç bulunamadı."
                color: page.secondaryText
                font.family: metrics.systemFont.family
                font.pixelSize: metrics.fontBodyLarge
            }

            // UYGULAMA KARTLARI
            Item {
                id: gridArea

                width: page.contentWidth
                x: page.sideMargin

                property int cardWidth: Math.max(300, Math.ceil(300 * metrics.fontScale))
                // Keep the grid cell in sync with the theme-sized AppCard.
                property int cardHeight: Math.ceil(metrics.applicationCardHeight)
                property int gap: Math.ceil(metrics.spaceExtraLarge)
                property int columns: page.narrow ? 1 : Math.max(1, Math.floor((width + gap) / (cardWidth + gap)))
                property int rows: Math.max(1, Math.ceil(appsGrid.count / columns))

                height: rows * (cardHeight + gap) + 10

                GridView {
                    id: appsGrid

                    anchors.fill: parent

                    cellWidth: page.narrow ? parent.width : gridArea.cardWidth + gridArea.gap
                    cellHeight: gridArea.cardHeight + gridArea.gap

                    model: page.catalog
                    clip: false
                    interactive: false

                    delegate: Item {
                        width: appsGrid.cellWidth
                        height: appsGrid.cellHeight

                        AppCard {
                            anchors.horizontalCenter: page.narrow ? parent.horizontalCenter : undefined
                            width: Math.min(gridArea.cardWidth, parent.width)

                            titleText: model.appName
                            summaryText: model.summary
                            descriptionText: model.description
                            categoryText: model.category
                            versionText: model.latestVersion
                            packageText: model.packageName
                            iconUrl: model.iconUrl
                            packageTransactionManager:
                                page.packageTransactionManager

                            statusRefreshSerial:
                                page.packageStatusRefreshSerial

                            onDetailRequested: function(title, summary, description, category, version, packageName, iconUrl) {
                                page.appSelected(title, summary, description, category, version, packageName, iconUrl)
                            }
                        }
                    }
                }
            }

            Item {
                width: parent.width
                height: 32
            }
        }
    }
}
