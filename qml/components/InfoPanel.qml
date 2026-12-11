import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import RoStore 1.0

// "Bilgiler" yan paneli: etiket/değer satırları + yalnız https bağlantıları.
// rows: [[etiket, değer], ...]; links: [[ad, adres], ...].
Rectangle {
    id: panel

    property var rows: []
    property var links: []
    // Satırların altına eklenen içerik (ör. "Bağımlılıkları listele").
    property alias extraContent: extraColumn.data

    implicitHeight: column.implicitHeight + RoTokens.spaceLg * 2
    radius: RoTokens.radiusMd
    color: Kirigami.ColorUtils.linearInterpolation(
        Kirigami.Theme.backgroundColor, Kirigami.Theme.textColor, RoTokens.opacityMixCard)

    readonly property color secondaryColor: Kirigami.ColorUtils.linearInterpolation(
        Kirigami.Theme.backgroundColor, Kirigami.Theme.textColor, RoMix.mixSecondaryText)

    ColumnLayout {
        id: column
        anchors.fill: parent
        anchors.margins: RoTokens.spaceLg
        spacing: RoTokens.spaceSm

        Kirigami.Heading {
            level: 2
            text: "Bilgiler"
            Layout.fillWidth: true
        }

        Repeater {
            model: panel.rows
            delegate: ColumnLayout {
                required property var modelData
                required property int index
                Layout.fillWidth: true
                spacing: 0
                Kirigami.Separator {
                    Layout.fillWidth: true
                    visible: index > 0
                    Layout.bottomMargin: RoTokens.spaceSm
                }
                RowLayout {
                    Layout.fillWidth: true
                    spacing: RoTokens.spaceMd
                    QQC2.Label {
                        text: modelData[0]
                        color: panel.secondaryColor
                        Layout.alignment: Qt.AlignTop
                    }
                    QQC2.Label {
                        text: modelData[1]
                        font.bold: true
                        horizontalAlignment: Text.AlignRight
                        wrapMode: Text.WrapAnywhere
                        Layout.fillWidth: true
                    }
                }
            }
        }

        Repeater {
            model: panel.links
            delegate: QQC2.Button {
                required property var modelData
                Layout.fillWidth: true
                flat: true
                icon.name: "document-open-remote"
                text: modelData[0]
                Accessible.name: modelData[0] + " bağlantısını tarayıcıda aç"
                // Yalnız https bağlantıları dışarıda açılır.
                onClicked: if (/^https:\/\//.test(modelData[1])) Qt.openUrlExternally(modelData[1])
            }
        }

        ColumnLayout {
            id: extraColumn
            Layout.fillWidth: true
            visible: children.length > 0
            spacing: RoTokens.spaceSm
        }
    }
}
