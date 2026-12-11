import QtQuick
import QtQuick.Controls as QQC2
import org.kde.kirigami as Kirigami
import RoStore 1.0

// Hafif uygulama kartı: ızgara ve şeritlerde binlerce örnek olabileceği için
// yalnız Rectangle/Image/Label kullanır. Renkler Kirigami rollerinden, ölçüler RoTokens'tan.
QQC2.AbstractButton {
    id: tile

    property string appName: ""
    property string summary: ""
    property string iconUrl: ""
    property var sources: []
    property bool installed: false

    // Izgara ve şerit aynı yüksekliği paylaşır.
    readonly property real tileHeight: Math.round(Kirigami.Units.gridUnit * 5.5)
    readonly property var sourceLabels: ({ roasd: "Ro-ASD", fedora: "Fedora", flathub: "Flathub" })
    readonly property string sourceText: {
        const list = tile.sources || []
        const names = []
        for (let i = 0; i < list.length; ++i)
            names.push(tile.sourceLabels[list[i]] || list[i])
        return names.join(" · ")
    }

    implicitHeight: tileHeight
    hoverEnabled: true
    Accessible.role: Accessible.Button
    Accessible.name: appName + (installed ? ", kurulu" : "")
    Accessible.description: summary

    readonly property color secondaryText: Kirigami.ColorUtils.linearInterpolation(
        Kirigami.Theme.backgroundColor, Kirigami.Theme.textColor, RoMix.mixSecondaryText)

    background: Rectangle {
        radius: RoTokens.radiusMd
        color: Kirigami.ColorUtils.linearInterpolation(
            Kirigami.Theme.backgroundColor, Kirigami.Theme.textColor,
            tile.down ? RoTokens.opacityMixPressed
                      : (tile.hovered || tile.visualFocus ? RoTokens.opacityHover
                                                          : RoTokens.opacityMixCard))
        Behavior on color { ColorAnimation { duration: Kirigami.Units.shortDuration } }
        // Klavye odağı halkası (fare ile gelinen durumda çizilmez).
        Rectangle {
            anchors.fill: parent
            radius: parent.radius
            visible: tile.visualFocus
            color: "transparent"
            border.width: 2
            border.color: Kirigami.Theme.focusColor
        }
    }

    contentItem: Item {
        Item {
            id: iconBox
            x: RoTokens.spaceMd
            anchors.verticalCenter: parent.verticalCenter
            width: Kirigami.Units.iconSizes.large + RoTokens.spaceSm
            height: width

            // Simge yüklenene ya da hiç gelmediğine kadar baş harf.
            Rectangle {
                anchors.fill: parent
                radius: RoTokens.radiusSm
                visible: iconImage.status !== Image.Ready
                color: Kirigami.ColorUtils.linearInterpolation(
                    Kirigami.Theme.backgroundColor, Kirigami.Theme.textColor,
                    RoTokens.opacityMixPressed)
                QQC2.Label {
                    anchors.centerIn: parent
                    text: tile.appName.length > 0 ? tile.appName.charAt(0).toUpperCase() : "?"
                    font.bold: true
                    font.pointSize: Kirigami.Theme.defaultFont.pointSize * 1.3
                    color: tile.secondaryText
                }
            }
            Image {
                id: iconImage
                anchors.fill: parent
                source: tile.iconUrl
                asynchronous: true
                cache: true
                fillMode: Image.PreserveAspectFit
                sourceSize.width: width * 2
                sourceSize.height: height * 2
            }
        }

        Column {
            anchors.left: iconBox.right
            anchors.leftMargin: RoTokens.spaceMd
            anchors.right: parent.right
            anchors.rightMargin: RoTokens.spaceMd
            anchors.verticalCenter: parent.verticalCenter
            spacing: Kirigami.Units.smallSpacing / 2

            Item {
                width: parent.width
                height: nameLabel.implicitHeight
                QQC2.Label {
                    id: nameLabel
                    anchors.left: parent.left
                    anchors.right: installedLabel.visible ? installedLabel.left : parent.right
                    anchors.rightMargin: installedLabel.visible ? RoTokens.spaceXs : 0
                    text: tile.appName
                    font.bold: true
                    elide: Text.ElideRight
                }
                QQC2.Label {
                    id: installedLabel
                    anchors.right: parent.right
                    visible: tile.installed
                    text: "Kurulu"
                    font: Kirigami.Theme.smallFont
                    color: Kirigami.Theme.positiveTextColor
                }
            }
            QQC2.Label {
                width: parent.width
                visible: text.length > 0
                text: tile.summary
                font: Kirigami.Theme.smallFont
                color: tile.secondaryText
                wrapMode: Text.WordWrap
                maximumLineCount: 2
                elide: Text.ElideRight
            }
            QQC2.Label {
                width: parent.width
                text: tile.sourceText
                font: Kirigami.Theme.smallFont
                color: tile.secondaryText
                elide: Text.ElideRight
            }
        }
    }
}
