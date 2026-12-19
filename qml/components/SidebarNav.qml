import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import RoStore 1.0

// Kalıcı sol kenar çubuğu: gezinti, katalog kategorileri ve altta yapışık indirme kartı.
// Hem geniş pencerede sabit panel olarak hem de dar pencerede Drawer içinde kullanılır.
Rectangle {
    id: nav

    // "home", "explore", "installed", "updates", "settings" ya da "" (hiçbiri).
    property string currentSection: "home"
    property string currentCategory: ""
    // Kategoriler: [{key, name, icon, count}] (UnifiedCatalogModel.categoryList).
    property var categories: []
    property int exploreCount: -1
    // Flathub ayrı bölüm: RPM (Ro-ASD + Fedora) öncelikli, Flathub ikinci kaynak.
    property int flathubCount: -1
    // Sayılar: -1 = bilinmiyor (rozet gösterilmez).
    property int installedCount: -1
    property int updateCount: 0
    property var transactionManager: null
    property var flatpak: null
    property var previewTransaction: null
    property var previewQueue: []
    // İndirme kartında uygulama simgesi/adı için birleşik katalog.
    property var catalog: null

    signal sectionRequested(string section)
    signal categoryRequested(string category)
    signal downloadsRequested()

    Kirigami.Theme.colorSet: Kirigami.Theme.Window
    Kirigami.Theme.inherit: false
    color: Kirigami.Theme.backgroundColor

    readonly property var items: [
        { key: "home", label: "Ana sayfa", icon: "go-home" },
        { key: "explore", label: "Keşfet", icon: "view-grid" },
        { key: "flathub", label: "Flathub", icon: "application-vnd.flatpak" },
        { key: "installed", label: "Kurulu", icon: "dialog-ok-apply" },
        { key: "updates", label: "Güncellemeler", icon: "view-refresh" },
        { key: "settings", label: "Ayarlar", icon: "configure" }
    ]

    function countFor(key) {
        if (key === "explore")
            return nav.exploreCount
        if (key === "flathub")
            return nav.flathubCount
        if (key === "installed")
            return nav.installedCount
        if (key === "updates")
            return nav.updateCount
        return -1
    }

    // Seçili / üzerine gelinen / basılı satır zeminleri: Ro token oranları.
    function rowColor(selected, hovered, pressed) {
        const bg = Kirigami.Theme.backgroundColor
        if (selected)
            return Kirigami.ColorUtils.linearInterpolation(bg, Kirigami.Theme.highlightColor,
                                                           RoTokens.opacityListSelected)
        if (pressed)
            return Kirigami.ColorUtils.linearInterpolation(bg, Kirigami.Theme.textColor,
                                                           RoTokens.opacityMixPressed)
        if (hovered)
            return Kirigami.ColorUtils.linearInterpolation(bg, Kirigami.Theme.textColor,
                                                           RoTokens.opacityHover)
        return "transparent"
    }

    readonly property color secondaryText: Kirigami.ColorUtils.linearInterpolation(
        Kirigami.Theme.backgroundColor, Kirigami.Theme.textColor, RoMix.mixSecondaryText)

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: RoTokens.spaceMd
        spacing: RoTokens.spaceXs

        // Marka.
        RowLayout {
            Layout.fillWidth: true
            Layout.bottomMargin: RoTokens.spaceMd
            spacing: RoTokens.spaceMd
            Image {
                Layout.preferredWidth: 40
                Layout.preferredHeight: 40
                source: "qrc:/branding/ro-store.svg"
                sourceSize: Qt.size(80, 80)
                fillMode: Image.PreserveAspectFit
                smooth: true
            }
            ColumnLayout {
                spacing: 0
                QQC2.Label {
                    text: Application.displayName
                    font.bold: true
                    font.pointSize: Kirigami.Theme.defaultFont.pointSize * 1.1
                }
                QQC2.Label {
                    text: "Ro-ASD"
                    font.pointSize: Kirigami.Theme.defaultFont.pointSize * 0.85
                    color: nav.secondaryText
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                }
            }
        }

        // Ana gezinti.
        Repeater {
            model: nav.items
            delegate: QQC2.AbstractButton {
                id: navButton
                required property var modelData
                readonly property bool selected: nav.currentSection === modelData.key
                readonly property int count: nav.countFor(modelData.key)

                Layout.fillWidth: true
                implicitHeight: 40
                hoverEnabled: true
                Accessible.role: Accessible.Button
                Accessible.name: modelData.label + (count > 0 ? ", " + count : "")
                Accessible.selected: selected
                onClicked: nav.sectionRequested(modelData.key)

                background: Rectangle {
                    radius: RoTokens.radiusSm
                    color: nav.rowColor(navButton.selected, navButton.hovered, navButton.down)
                    Rectangle {
                        anchors.fill: parent
                        radius: parent.radius
                        visible: navButton.visualFocus
                        color: "transparent"
                        border.width: 2
                        border.color: Kirigami.Theme.focusColor
                    }
                }
                contentItem: RowLayout {
                    spacing: RoTokens.spaceMd
                    Kirigami.Icon {
                        Layout.preferredWidth: Kirigami.Units.iconSizes.small
                        Layout.preferredHeight: Kirigami.Units.iconSizes.small
                        source: navButton.modelData.icon
                    }
                    QQC2.Label {
                        Layout.fillWidth: true
                        text: navButton.modelData.label
                        font.bold: navButton.selected
                        elide: Text.ElideRight
                    }
                    // Güncelleme rozeti vurgulu, kurulu sayısı sönük.
                    Rectangle {
                        readonly property bool hot: navButton.modelData.key === "updates"
                        visible: navButton.count > 0
                        implicitWidth: Math.max(20, countLabel.implicitWidth + RoTokens.spaceSm * 2)
                        implicitHeight: countLabel.implicitHeight
                        radius: RoTokens.radiusXs
                        color: hot ? Kirigami.Theme.highlightColor : "transparent"
                        QQC2.Label {
                            id: countLabel
                            anchors.centerIn: parent
                            text: navButton.count
                            font.pointSize: Kirigami.Theme.defaultFont.pointSize * 0.85
                            font.bold: true
                            color: parent.hot ? Kirigami.Theme.highlightedTextColor
                                              : nav.secondaryText
                        }
                    }
                }
            }
        }

        QQC2.Label {
            Layout.topMargin: RoTokens.spaceMd
            Layout.leftMargin: RoTokens.spaceMd
            text: "KATALOG"
            font.pointSize: Kirigami.Theme.defaultFont.pointSize * 0.8
            font.bold: true
            color: nav.secondaryText
            visible: categoryList.count > 0
        }

        // Katalog kategorileri (kaydırılabilir).
        ListView {
            id: categoryList
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.minimumHeight: 0
            clip: true
            spacing: 0
            model: nav.categories
            boundsBehavior: Flickable.StopAtBounds
            QQC2.ScrollBar.vertical: QQC2.ScrollBar {}

            delegate: QQC2.AbstractButton {
                id: catButton
                required property var modelData
                readonly property bool selected: nav.currentCategory === modelData.key
                width: ListView.view.width
                implicitHeight: 34
                hoverEnabled: true
                Accessible.role: Accessible.Button
                Accessible.name: modelData.name + (modelData.count > 0 ? ", " + modelData.count : "")
                Accessible.selected: selected
                onClicked: nav.categoryRequested(modelData.key)

                background: Rectangle {
                    radius: RoTokens.radiusSm
                    color: nav.rowColor(catButton.selected, catButton.hovered, catButton.down)
                    Rectangle {
                        anchors.fill: parent
                        radius: parent.radius
                        visible: catButton.visualFocus
                        color: "transparent"
                        border.width: 2
                        border.color: Kirigami.Theme.focusColor
                    }
                }
                contentItem: RowLayout {
                    spacing: RoTokens.spaceMd
                    Kirigami.Icon {
                        Layout.leftMargin: RoTokens.spaceMd
                        Layout.preferredWidth: Kirigami.Units.iconSizes.small
                        Layout.preferredHeight: Kirigami.Units.iconSizes.small
                        source: catButton.modelData.icon
                    }
                    QQC2.Label {
                        Layout.fillWidth: true
                        text: catButton.modelData.name
                        font.bold: catButton.selected
                        elide: Text.ElideRight
                    }
                    QQC2.Label {
                        Layout.rightMargin: RoTokens.spaceMd
                        visible: catButton.modelData.count > 0
                        text: catButton.modelData.count
                        font.pointSize: Kirigami.Theme.defaultFont.pointSize * 0.85
                        color: nav.secondaryText
                    }
                }
            }
        }

        // Boş kategori listesinde kart yine de alta yapışsın.
        Item {
            Layout.fillHeight: categoryList.count === 0
            visible: categoryList.count === 0
        }

        FirstbootCard {
            Layout.fillWidth: true
            Layout.topMargin: RoTokens.spaceSm
            onClicked: nav.sectionRequested("installed")
        }

        DownloadQueueCard {
            Layout.fillWidth: true
            Layout.topMargin: RoTokens.spaceSm
            transactionManager: nav.transactionManager
            flatpak: nav.flatpak
            previewTransaction: nav.previewTransaction
            previewQueue: nav.previewQueue
            catalog: nav.catalog
            onClicked: nav.downloadsRequested()
        }
    }
}
