import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "../components"

Item {
    id: page

    ThemeMetrics { id: metrics }
    SystemPalette { id: themePalette }

    property var catalog
    property var packageTransactionManager: null
    property var sourceManager: null
    property int packageStatusRefreshSerial: 0
    readonly property bool narrow: width < Math.max(760, Math.ceil(700 * metrics.fontScale))
    readonly property int sideMargin: Math.min(narrow ? 18 : 34,
                                                Math.max(8, Math.floor(width / 18)))
    readonly property int contentWidth: Math.max(0, width - sideMargin * 2)
    readonly property color secondaryText: Qt.rgba(themePalette.text.r,
                                                    themePalette.text.g,
                                                    themePalette.text.b, 0.74)
    readonly property color accentText: metrics.readableText(
        themePalette.highlight, themePalette.highlightedText, themePalette.text)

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
    signal appSelected(string title, string summary, string description,
                       string category, string version, string packageName,
                       string iconUrl)

    function refreshFontLayout() {
        if (appsGrid)
            appsGrid.forceLayout()
        if (flick)
            flick.returnToBounds()
    }

    ThemeMetrics {
        onFontScaleChanged: Qt.callLater(page.refreshFontLayout)
    }

    StackView.onActivated: {
        Qt.callLater(page.refreshFontLayout)
        page.packageStatusRefreshSerial += 1
        if (page.sourceManager)
            page.sourceManager.refresh()
    }

    Flickable {
        id: flick
        anchors.fill: parent
        clip: true
        contentWidth: width
        contentHeight: contentColumn.implicitHeight + metrics.spaceLarge
        boundsBehavior: Flickable.StopAtBounds
        flickableDirection: Flickable.VerticalFlick
        ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

        Column {
            id: contentColumn
            width: flick.width
            spacing: metrics.spaceLarge

            Item { width: 1; height: metrics.spaceCompact }

            RowLayout {
                x: page.sideMargin
                width: page.contentWidth
                height: implicitHeight
                spacing: metrics.spaceNormal

                Rectangle {
                    Layout.preferredWidth: 54
                    Layout.preferredHeight: 54
                    radius: metrics.radiusPanel
                    color: metrics.iconTileColor(themePalette.base, themePalette.text)
                    border.color: metrics.iconTileBorderColor(themePalette.mid, themePalette.text)
                    border.width: 1
                    Image {
                        anchors.centerIn: parent
                        width: 40
                        height: 40
                        source: "qrc:/branding/ro-store.svg"
                        sourceSize.width: 80
                        sourceSize.height: 80
                        fillMode: Image.PreserveAspectFit
                        smooth: true
                    }
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 2
                    Label {
                        text: "Ro-Store"
                        font.family: metrics.systemFont.family
                        font.pixelSize: metrics.fontPx(25)
                        font.bold: true
                        color: themePalette.windowText
                    }
                    Label {
                        text: "Project Ro uygulamalarını keşfet"
                        font.family: metrics.systemFont.family
                        font.pixelSize: metrics.fontBody
                        color: page.secondaryText
                    }
                }

                ThemedIconButton {
                    text: page.narrow ? "" : "Yüklemeler"
                    themedIconName: "folder-download"
                    icon.width: 18
                    icon.height: 18
                    Accessible.name: "Yüklemeler"
                    onClicked: page.downloadsRequested()
                }
                ThemedIconButton {
                    text: page.narrow ? "" : "Yenile"
                    themedIconName: "view-refresh"
                    icon.width: 18
                    icon.height: 18
                    Accessible.name: "Kataloğu yenile"
                    onClicked: page.reloadRequested()
                }
            }

            Rectangle {
                x: page.sideMargin
                width: page.contentWidth
                height: heroContent.implicitHeight + metrics.spaceExtraLarge * 2
                radius: metrics.radiusCard
                antialiasing: true
                clip: true
                gradient: Gradient {
                    GradientStop { position: 0.0; color: Qt.tint(themePalette.base, Qt.rgba(themePalette.highlight.r, themePalette.highlight.g, themePalette.highlight.b, 0.17)) }
                    GradientStop { position: 1.0; color: themePalette.base }
                }
                border.color: metrics.iconTileBorderColor(themePalette.mid, themePalette.highlight)
                border.width: 1

                ColumnLayout {
                    id: heroContent
                    anchors.fill: parent
                    anchors.margins: metrics.spaceExtraLarge
                    spacing: metrics.spaceNormal

                    Label {
                        text: "UYGULAMA MAĞAZASI"
                        color: page.accentText
                        font.family: metrics.systemFont.family
                        font.pixelSize: metrics.fontCaption
                        font.bold: true
                    }
                    Label {
                        Layout.fillWidth: true
                        text: "Yeni favorini keşfet."
                        color: themePalette.windowText
                        font.family: metrics.systemFont.family
                        font.pixelSize: metrics.fontPx(page.narrow ? 26 : 32)
                        font.bold: true
                        wrapMode: Text.WordWrap
                    }
                    Label {
                        Layout.fillWidth: true
                        text: "Ro-ASD ve Fedora uygulamalarına göz at, Flatpak seçeneklerini keşfet ve yazılımlarını tek bir yerden yönet."
                        color: page.secondaryText
                        font.family: metrics.systemFont.family
                        font.pixelSize: metrics.fontBodyLarge
                        wrapMode: Text.WordWrap
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: metrics.spaceNormal
                        ThemedActionButton {
                            text: "Uygulamaları keşfet"
                            accented: true
                            Layout.preferredHeight: Math.max(42, implicitHeight)
                            onClicked: page.unifiedSearchRequested(page.catalog ? page.catalog.searchText : "")
                        }
                        Label {
                            text: appsGrid.count + " uygulama"
                            color: page.secondaryText
                            font.family: metrics.systemFont.family
                            font.pixelSize: metrics.fontSmall
                            Layout.fillWidth: true
                        }
                    }
                }
            }

            RowLayout {
                x: page.sideMargin
                width: page.contentWidth
                height: implicitHeight
                spacing: metrics.spaceNormal

                TextField {
                    id: searchField
                    Layout.fillWidth: true
                    Layout.preferredHeight: Math.max(42, implicitHeight)
                    placeholderText: "Uygulama adı, açıklama veya paket ara"
                    text: page.catalog ? page.catalog.searchText : ""
                    onTextChanged: if (page.catalog) page.catalog.searchText = text
                    onAccepted: page.unifiedSearchRequested(text)
                    Accessible.name: "Uygulama ara"
                }
                ComboBox {
                    id: categoryBox
                    Layout.preferredWidth: Math.min(220, page.contentWidth * 0.34)
                    Layout.preferredHeight: Math.max(42, implicitHeight)
                    model: page.catalog ? page.catalog.categories : ["Tümü"]
                    onActivated: if (page.catalog) page.catalog.categoryFilter = currentText
                    Accessible.name: "Kategori filtresi"
                }
                ThemedIconButton {
                    text: page.narrow ? "" : "Ara"
                    themedIconName: "system-search"
                    icon.width: 18
                    icon.height: 18
                    Accessible.name: "Tüm kaynaklarda ara"
                    onClicked: page.unifiedSearchRequested(searchField.text)
                }
            }

            Rectangle {
                visible: page.sourceManager && !page.sourceManager.checking
                         && !page.sourceManager.roAsdReady
                x: page.sideMargin
                width: page.contentWidth
                implicitHeight: repoLayout.implicitHeight + metrics.spaceLarge * 2
                height: visible ? implicitHeight : 0
                radius: metrics.radiusPanel
                color: themePalette.alternateBase
                border.color: themePalette.mid
                border.width: 1
                RowLayout {
                    id: repoLayout
                    anchors.fill: parent
                    anchors.margins: metrics.spaceLarge
                    spacing: metrics.spaceNormal
                    ColumnLayout {
                        Layout.fillWidth: true
                        Label {
                            text: "Ro-ASD uygulama kaynağı"
                            font.bold: true
                            color: themePalette.windowText
                        }
                        Label {
                            Layout.fillWidth: true
                            text: page.sourceManager ? page.sourceManager.roAsdStatusText : ""
                            color: page.secondaryText
                            wrapMode: Text.WordWrap
                        }
                        Label {
                            visible: page.sourceManager && page.sourceManager.repositoryActionError.length > 0
                            Layout.fillWidth: true
                            text: page.sourceManager ? page.sourceManager.repositoryActionError : ""
                            color: themePalette.text
                            wrapMode: Text.WordWrap
                        }
                    }
                    ThemedActionButton {
                        visible: page.sourceManager && page.sourceManager.roAsdActionAvailable
                        text: page.sourceManager && page.sourceManager.repositoryActionRunning
                              ? "İşlem sürüyor…" : (page.sourceManager ? page.sourceManager.roAsdActionText : "")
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

            Column {
                x: page.sideMargin
                width: page.contentWidth
                height: implicitHeight
                spacing: metrics.spaceNormal

                RowLayout {
                    width: parent.width
                    height: implicitHeight
                    Label {
                        Layout.fillWidth: true
                        text: "Mağazan"
                        color: themePalette.windowText
                        font.family: metrics.systemFont.family
                        font.pixelSize: metrics.fontSection
                        font.bold: true
                    }
                    Label {
                        text: page.catalog && page.catalog.loading ? "Katalog yenileniyor…" : ""
                        color: page.secondaryText
                    }
                }

                Flow {
                    id: actionFlow
                    width: parent.width
                    height: implicitHeight
                    spacing: metrics.spaceNormal
                    property int columns: page.narrow ? 2 : 4
                    property int tileWidth: Math.max(0, Math.floor((width - (columns - 1) * spacing) / columns))

                    ThemedActionButton {
                        width: actionFlow.tileWidth; height: 52
                        text: "Tüm kaynaklarda ara"
                        accented: true
                        onClicked: page.unifiedSearchRequested(searchField.text)
                    }
                    ThemedActionButton {
                        width: actionFlow.tileWidth; height: 52
                        text: "Fedora uygulamaları"
                        outlined: true
                        onClicked: page.fedoraCatalogRequested()
                    }
                    ThemedActionButton {
                        width: actionFlow.tileWidth; height: 52
                        text: "Flatpak / Flathub"
                        outlined: true
                        onClicked: page.flatpakRequested()
                    }
                    ThemedActionButton {
                        width: actionFlow.tileWidth; height: 52
                        text: "Sistem güncellemeleri"
                        outlined: true
                        onClicked: page.systemUpdatesRequested()
                    }
                    ThemedActionButton {
                        width: actionFlow.tileWidth; height: 52
                        text: "Kurulu yazılımlar"
                        outlined: true
                        onClicked: page.installedSoftwareRequested()
                    }
                    ThemedActionButton {
                        width: actionFlow.tileWidth; height: 52
                        text: "Yazılım kaynakları"
                        outlined: true
                        onClicked: page.sourceSettingsRequested()
                    }
                    ThemedActionButton {
                        width: actionFlow.tileWidth; height: 52
                        text: "İşlem geçmişi"
                        outlined: true
                        onClicked: page.softwareHistoryRequested()
                    }
                    ThemedActionButton {
                        width: actionFlow.tileWidth; height: 52
                        text: "İndirme kuyruğu"
                        outlined: true
                        onClicked: page.downloadsRequested()
                    }
                }
            }

            Column {
                x: page.sideMargin
                width: page.contentWidth
                height: implicitHeight
                spacing: metrics.spaceNormal

                RowLayout {
                    width: parent.width
                    height: implicitHeight
                    Label {
                        Layout.fillWidth: true
                        text: "Öne çıkan Ro uygulamaları"
                        color: themePalette.windowText
                        font.family: metrics.systemFont.family
                        font.pixelSize: metrics.fontSection
                        font.bold: true
                    }
                    Label {
                        text: page.sourceManager && page.sourceManager.roAsdReady ? "Ro-Repo" : ""
                        color: page.accentText
                        font.bold: true
                    }
                }
                Label {
                    visible: page.catalog && page.catalog.error.length > 0
                    width: parent.width
                    text: page.catalog ? page.catalog.error : ""
                    color: themePalette.text
                    wrapMode: Text.WordWrap
                }
                Label {
                    visible: page.catalog && !page.catalog.loading
                             && page.catalog.error.length === 0 && appsGrid.count === 0
                    width: parent.width
                    text: "Aramanla eşleşen uygulama bulunamadı."
                    color: page.secondaryText
                }
                Item {
                    id: gridArea
                    width: parent.width
                    property int cardWidth: Math.max(280, Math.ceil(300 * metrics.fontScale))
                    property int cardHeight: Math.ceil(metrics.applicationCardHeight)
                    property int gap: Math.ceil(metrics.spaceNormal)
                    property int columns: page.narrow ? 1 : Math.max(1, Math.floor((width + gap) / (cardWidth + gap)))
                    property int rows: Math.max(1, Math.ceil(appsGrid.count / columns))
                    height: appsGrid.count === 0 ? 0 : rows * (cardHeight + gap)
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
                                packageTransactionManager: page.packageTransactionManager
                                statusRefreshSerial: page.packageStatusRefreshSerial
                                onDetailRequested: function(title, summary, description, category, version, packageName, iconUrl) {
                                    page.appSelected(title, summary, description, category, version, packageName, iconUrl)
                                }
                            }
                        }
                    }
                }
            }
            Item { width: 1; height: metrics.spaceLarge }
        }
    }
}
