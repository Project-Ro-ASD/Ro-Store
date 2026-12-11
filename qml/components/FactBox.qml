import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import RoStore 1.0

// Bilgi kutusu: sönük başlık + değer (Sürüm, Geliştirici, Lisans...).
Rectangle {
    id: box

    property string label: ""
    property string value: ""

    implicitHeight: column.implicitHeight + RoTokens.spaceMd * 2
    radius: RoTokens.radiusSm
    color: Kirigami.ColorUtils.linearInterpolation(
        Kirigami.Theme.backgroundColor, Kirigami.Theme.textColor, RoTokens.opacityMixCard)

    ColumnLayout {
        id: column
        anchors.fill: parent
        anchors.margins: RoTokens.spaceMd
        spacing: Kirigami.Units.smallSpacing / 2
        QQC2.Label {
            text: box.label
            font: Kirigami.Theme.smallFont
            color: Kirigami.ColorUtils.linearInterpolation(
                Kirigami.Theme.backgroundColor, Kirigami.Theme.textColor, RoMix.mixSecondaryText)
            Layout.fillWidth: true
            elide: Text.ElideRight
        }
        QQC2.Label {
            text: box.value
            font.bold: true
            Layout.fillWidth: true
            wrapMode: Text.WrapAnywhere
            maximumLineCount: 2
            elide: Text.ElideRight
        }
    }
}
