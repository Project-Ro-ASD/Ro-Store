import QtQuick
import QtQuick.Controls as QQC2
import org.kde.kirigami as Kirigami
import RoStore 1.0

// Uygulama simgesi: halka çerçeveli daire (Ro-Store imzası). Simge yüklenene ya da hiç
// gelmediğine kadar uygulama adının baş harfi gösterilir. Halka rengi vurgu renginden
// türer; kenar çizgisi/gölge yoktur.
Item {
    id: frame

    property string iconUrl: ""
    property string appName: ""
    // true: tam daire (ayrıntı sayfası); false: yuvarlatılmış kare (önizleme paneli).
    property bool round: true
    property real ringWidth: 2

    implicitWidth: Kirigami.Units.gridUnit * 6
    implicitHeight: implicitWidth

    Rectangle {
        id: disc
        anchors.fill: parent
        radius: frame.round ? width / 2 : RoTokens.radiusLg
        color: frame.round ? Kirigami.Theme.backgroundColor
                           : Kirigami.ColorUtils.linearInterpolation(
                                 Kirigami.Theme.backgroundColor, Kirigami.Theme.textColor,
                                 RoTokens.opacityMixCard)
        border.width: frame.round ? frame.ringWidth : 0
        border.color: Qt.alpha(Kirigami.Theme.highlightColor, 0.45)
    }

    Image {
        id: image
        anchors.centerIn: parent
        width: Math.round(parent.width * 0.7)
        height: width
        source: frame.iconUrl
        asynchronous: true
        cache: true
        fillMode: Image.PreserveAspectFit
        sourceSize.width: width * 2
        sourceSize.height: height * 2
        visible: status === Image.Ready
    }

    QQC2.Label {
        anchors.centerIn: parent
        visible: image.status !== Image.Ready
        text: frame.appName.length > 0 ? frame.appName.charAt(0).toUpperCase() : "?"
        font.bold: true
        font.pointSize: Kirigami.Theme.defaultFont.pointSize * 2.2
        color: Kirigami.ColorUtils.linearInterpolation(
            Kirigami.Theme.backgroundColor, Kirigami.Theme.textColor, RoMix.mixSecondaryText)
    }
}
