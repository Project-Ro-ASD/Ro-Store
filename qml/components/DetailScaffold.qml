import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import RoStore 1.0

// Uygulama ayrıntı sayfasının ortak gövdesi (RPM ve Flatpak sayfaları paylaşır):
// konum çubuğu, başlık bloğu, bilgi kutuları, not, ekran görüntüleri, Hakkında + Bilgiler,
// benzer uygulamalar. Kurulum/kaldırma gibi eylemler sayfalara özgüdür ve `cta`,
// `statusContent`, `aboutContent` yuvalarına konur; bu bileşen yalnız sunumdur.
Item {
    id: scaffold

    property string appName: ""
    property string developer: ""
    property string iconUrl: ""
    property string summaryText: ""
    property string aboutText: ""
    property string categoryKey: ""
    property string categoryName: ""
    property string subcategory: ""
    property string homeLabel: "Keşfet"
    // Etiketler: [{text, kind}]
    property var tags: []
    // Bilgi kutuları: [[etiket, değer], ...]; boş değerler gösterilmez.
    property var stats: []
    property var infoRows: []
    property var links: []
    property var screenshots: []
    property string screenshotsEmptyText: "Bu uygulama için ekran görüntüsü yayınlanmamış."
    property var similarApps: []
    property var sources: []
    property string currentSource: ""
    property bool compactHero: width < 640
    // Durum yuvası görünür mü? Sayfa belirler. (Önceki "implicitHeight > 0" bağı, yuva bir
    // kez gizlenince içeriği hiç ölçülmediği için bir daha görünmüyordu.)
    property bool statusVisible: true

    // Yuvalar.
    property alias cta: ctaColumn.data
    property alias statusContent: statusColumn.data
    property alias aboutContent: aboutColumn.data
    property alias infoContent: infoPanel.extraContent

    signal backRequested()
    signal homeRequested()
    signal categoryRequested(string key)
    signal screenshotRequested(int index)
    signal similarRequested(var app)
    signal sourcePicked(string source)

    readonly property int sideMargin: width < 640 ? RoTokens.spaceLg : RoTokens.spaceXl
    readonly property bool wideColumns: width >= 860
    readonly property color secondaryColor: Kirigami.ColorUtils.linearInterpolation(
        Kirigami.Theme.backgroundColor, Kirigami.Theme.textColor, RoMix.mixSecondaryText)
    readonly property color cardColor: Kirigami.ColorUtils.linearInterpolation(
        Kirigami.Theme.backgroundColor, Kirigami.Theme.textColor, RoTokens.opacityMixCard)

    readonly property var shownStats: {
        const out = []
        for (let i = 0; i < stats.length; ++i)
            if (stats[i][1] && String(stats[i][1]).length > 0)
                out.push(stats[i])
        return out
    }
    readonly property var shownRows: {
        const out = []
        for (let i = 0; i < infoRows.length; ++i)
            if (infoRows[i][1] && String(infoRows[i][1]).length > 0)
                out.push(infoRows[i])
        return out
    }
    readonly property var shownLinks: {
        const out = []
        for (let i = 0; i < links.length; ++i)
            if (links[i][1] && /^https:\/\//.test(links[i][1]))
                out.push(links[i])
        return out
    }

    function scrollToTop() { flick.contentY = 0 }

    Flickable {
        id: flick
        anchors.fill: parent
        clip: true
        contentWidth: width
        contentHeight: content.implicitHeight + scaffold.sideMargin * 2
        boundsBehavior: Flickable.StopAtBounds
        flickableDirection: Flickable.VerticalFlick
        QQC2.ScrollBar.vertical: QQC2.ScrollBar { policy: QQC2.ScrollBar.AsNeeded }

        ColumnLayout {
            id: content
            x: scaffold.sideMargin
            y: scaffold.sideMargin
            width: Math.max(0, flick.width - scaffold.sideMargin * 2)
            spacing: RoTokens.spaceXl

            // Konum çubuğu: Geri + Keşfet/Ana sayfa › Kategori › Ad
            RowLayout {
                Layout.fillWidth: true
                spacing: RoTokens.spaceXs
                QQC2.ToolButton {
                    icon.name: "go-previous"
                    display: QQC2.AbstractButton.IconOnly
                    text: "Geri"
                    Accessible.name: "Geri"
                    onClicked: scaffold.backRequested()
                }
                Flow {
                    Layout.fillWidth: true
                    spacing: 0
                    QQC2.Button {
                        flat: true
                        text: scaffold.homeLabel
                        onClicked: scaffold.homeRequested()
                    }
                    QQC2.Label {
                        visible: scaffold.categoryName.length > 0
                        text: "›"
                        color: scaffold.secondaryColor
                        padding: RoTokens.spaceXs
                    }
                    QQC2.Button {
                        visible: scaffold.categoryName.length > 0
                        flat: true
                        text: scaffold.categoryName
                        onClicked: scaffold.categoryRequested(scaffold.categoryKey)
                    }
                    QQC2.Label {
                        text: "›"
                        color: scaffold.secondaryColor
                        padding: RoTokens.spaceXs
                    }
                    QQC2.Label {
                        text: scaffold.appName
                        font.bold: true
                        padding: RoTokens.spaceSm
                        elide: Text.ElideRight
                        Accessible.role: Accessible.StaticText
                    }
                }
            }

            // Başlık bloğu
            Rectangle {
                Layout.fillWidth: true
                implicitHeight: hero.implicitHeight + RoTokens.spaceXl * 2
                radius: RoTokens.radiusLg
                color: scaffold.cardColor

                GridLayout {
                    id: hero
                    anchors.fill: parent
                    anchors.margins: RoTokens.spaceXl
                    columns: scaffold.compactHero ? 1 : 3
                    columnSpacing: RoTokens.spaceXl
                    rowSpacing: RoTokens.spaceLg

                    AppIconFrame {
                        Layout.preferredWidth: scaffold.compactHero ? Kirigami.Units.gridUnit * 5
                                                                    : Kirigami.Units.gridUnit * 7
                        Layout.preferredHeight: Layout.preferredWidth
                        Layout.alignment: scaffold.compactHero ? Qt.AlignHCenter : Qt.AlignVCenter
                        iconUrl: scaffold.iconUrl
                        appName: scaffold.appName
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        Layout.alignment: Qt.AlignVCenter
                        spacing: RoTokens.spaceXs
                        Kirigami.Heading {
                            level: 1
                            text: scaffold.appName
                            Layout.fillWidth: true
                            wrapMode: Text.WordWrap
                            font.bold: true
                            horizontalAlignment: scaffold.compactHero ? Text.AlignHCenter : Text.AlignLeft
                        }
                        QQC2.Label {
                            visible: scaffold.developer.length > 0
                            text: scaffold.developer
                            color: scaffold.secondaryColor
                            Layout.fillWidth: true
                            elide: Text.ElideRight
                            horizontalAlignment: scaffold.compactHero ? Text.AlignHCenter : Text.AlignLeft
                        }
                        QQC2.Label {
                            visible: scaffold.summaryText.length > 0
                            text: scaffold.summaryText
                            Layout.fillWidth: true
                            wrapMode: Text.WordWrap
                            maximumLineCount: 3
                            elide: Text.ElideRight
                            horizontalAlignment: scaffold.compactHero ? Text.AlignHCenter : Text.AlignLeft
                        }
                        Flow {
                            Layout.fillWidth: true
                            Layout.topMargin: RoTokens.spaceXs
                            spacing: RoTokens.spaceXs
                            layoutDirection: Qt.LeftToRight
                            Repeater {
                                model: scaffold.tags
                                delegate: Tag {
                                    required property var modelData
                                    text: modelData.text
                                    kind: modelData.kind || "neutral"
                                }
                            }
                        }
                    }

                    ColumnLayout {
                        Layout.alignment: scaffold.compactHero ? Qt.AlignHCenter : Qt.AlignVCenter | Qt.AlignRight
                        Layout.fillWidth: scaffold.compactHero
                        spacing: RoTokens.spaceSm
                        ColumnLayout {
                            id: ctaColumn
                            Layout.alignment: scaffold.compactHero ? Qt.AlignHCenter : Qt.AlignRight
                            spacing: RoTokens.spaceSm
                        }
                        SourcePicker {
                            Layout.alignment: scaffold.compactHero ? Qt.AlignHCenter : Qt.AlignRight
                            sources: scaffold.sources
                            current: scaffold.currentSource
                            onPicked: function(source) { scaffold.sourcePicked(source) }
                        }
                    }
                }
            }

            // İşlem durumu, güvenlik uyarıları, günlük (sayfaya özgü)
            ColumnLayout {
                id: statusColumn
                Layout.fillWidth: true
                spacing: RoTokens.spaceMd
                visible: scaffold.statusVisible
            }

            // Bilgi kutuları
            GridLayout {
                Layout.fillWidth: true
                visible: scaffold.shownStats.length > 0
                columns: Math.max(1, Math.min(scaffold.shownStats.length,
                                              Math.floor(content.width / (Kirigami.Units.gridUnit * 9))))
                columnSpacing: RoTokens.spaceSm
                rowSpacing: RoTokens.spaceSm
                Repeater {
                    model: scaffold.shownStats
                    delegate: FactBox {
                        required property var modelData
                        Layout.fillWidth: true
                        Layout.preferredWidth: 1
                        label: modelData[0]
                        value: modelData[1]
                    }
                }
            }

            ScreenshotGallery {
                Layout.fillWidth: true
                urls: scaffold.screenshots
                emptyText: scaffold.screenshotsEmptyText
                onActivated: function(index) { scaffold.screenshotRequested(index) }
            }

            // Hakkında + Bilgiler
            GridLayout {
                Layout.fillWidth: true
                columns: scaffold.wideColumns ? 2 : 1
                columnSpacing: RoTokens.spaceXl
                rowSpacing: RoTokens.spaceXl

                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.alignment: Qt.AlignTop
                    spacing: RoTokens.spaceMd
                    Kirigami.Heading {
                        level: 2
                        text: "Hakkında"
                    }
                    QQC2.Label {
                        Layout.fillWidth: true
                        text: scaffold.aboutText.length > 0 ? scaffold.aboutText
                              : "Bu uygulama için ayrıntılı açıklama henüz sağlanmadı."
                        wrapMode: Text.WordWrap
                        lineHeight: 1.25
                        color: scaffold.aboutText.length > 0 ? Kirigami.Theme.textColor
                                                             : scaffold.secondaryColor
                    }
                    ColumnLayout {
                        id: aboutColumn
                        Layout.fillWidth: true
                        spacing: RoTokens.spaceMd
                    }
                }

                InfoPanel {
                    id: infoPanel
                    Layout.fillWidth: !scaffold.wideColumns
                    Layout.preferredWidth: scaffold.wideColumns ? Kirigami.Units.gridUnit * 20 : -1
                    Layout.alignment: Qt.AlignTop
                    rows: scaffold.shownRows
                    links: scaffold.shownLinks
                }
            }

            AppStrip {
                Layout.fillWidth: true
                title: "Benzer uygulamalar"
                apps: scaffold.similarApps
                onAppClicked: function(app) { scaffold.similarRequested(app) }
            }
        }
    }
}
