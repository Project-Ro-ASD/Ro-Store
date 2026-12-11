import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import RoStore 1.0

// Bilgi notu kutusu: vurgu renginin görünüm zeminiyle %16 karışımı + simge + metin.
Rectangle {
    id: note

    property string text: ""
    property string iconName: "dialog-information"
    // true: dikkat gerektiren not (anlamsal uyarı rengi).
    property bool warning: false

    visible: text.length > 0
    implicitHeight: row.implicitHeight + RoTokens.spaceMd * 2
    radius: RoTokens.radiusMd
    color: Kirigami.ColorUtils.linearInterpolation(
        Kirigami.Theme.backgroundColor,
        warning ? Kirigami.Theme.neutralTextColor : Kirigami.Theme.highlightColor, RoMix.mixTint)

    RowLayout {
        id: row
        anchors.fill: parent
        anchors.margins: RoTokens.spaceMd
        spacing: RoTokens.spaceMd
        Kirigami.Icon {
            source: note.iconName
            Layout.preferredWidth: Kirigami.Units.iconSizes.smallMedium
            Layout.preferredHeight: Kirigami.Units.iconSizes.smallMedium
            Layout.alignment: Qt.AlignTop
        }
        QQC2.Label {
            text: note.text
            wrapMode: Text.WordWrap
            Layout.fillWidth: true
        }
    }
}
