import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import RoStore 1.0

// Tek bir kaynak satırı: ad, ayrıntı, etiket, açma/kapama anahtarı (Ayarlar › Depolar).
Rectangle {
    id: row

    property string title: ""
    property string detail: ""
    property string tagText: ""
    property string busyText: ""
    property bool checked: false
    property bool switchEnabled: true
    property int elideMode: Text.ElideRight
    property string switchName: ""
    signal toggled(bool value)

    readonly property color secondaryText: Kirigami.ColorUtils.linearInterpolation(
        Kirigami.Theme.backgroundColor, Kirigami.Theme.textColor, RoMix.mixSecondaryText)

    Layout.fillWidth: true
    implicitHeight: rowLayout.implicitHeight + RoTokens.spaceMd * 2
    radius: RoTokens.radiusMd
    color: Kirigami.ColorUtils.linearInterpolation(
        Kirigami.Theme.backgroundColor, Kirigami.Theme.textColor, RoTokens.opacityMixCard)

    RowLayout {
        id: rowLayout
        anchors.fill: parent
        anchors.margins: RoTokens.spaceMd
        spacing: RoTokens.spaceMd
        ColumnLayout {
            Layout.fillWidth: true
            spacing: Kirigami.Units.smallSpacing / 2
            Label {
                Layout.fillWidth: true
                text: row.title
                font.bold: true
                elide: Text.ElideRight
            }
            Label {
                Layout.fillWidth: true
                visible: text.length > 0
                text: row.detail
                color: row.secondaryText
                font: Kirigami.Theme.smallFont
                elide: row.elideMode
            }
        }
        Tag {
            visible: row.tagText.length > 0
            text: row.tagText
        }
        Label {
            visible: row.busyText.length > 0
            text: row.busyText
            color: row.secondaryText
        }
        Switch {
            id: sw
            checked: row.checked
            enabled: row.switchEnabled
            Accessible.name: row.switchName
            onToggled: row.toggled(checked)
            Binding {
                target: sw
                property: "checked"
                value: row.checked
            }
        }
    }
}
