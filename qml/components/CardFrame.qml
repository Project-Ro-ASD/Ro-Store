import QtQuick
import org.kde.kirigami as Kirigami
import RoStore 1.0

// Kart yüzeyi: zemin + metin %7 karışımı, radiusMd, kenar çizgisi yok. İçerik (tek bir
// layout) `anchors.fill: parent` ile doldurur; yükseklik içeriğin önerilen yüksekliğinden gelir.
Rectangle {
    id: frame

    default property alias contentData: holder.data
    property real padding: RoTokens.spaceMd

    implicitHeight: (holder.children.length > 0 ? holder.children[0].implicitHeight : 0) + padding * 2
    radius: RoTokens.radiusMd
    color: Kirigami.ColorUtils.linearInterpolation(
        Kirigami.Theme.backgroundColor, Kirigami.Theme.textColor, RoTokens.opacityMixCard)

    Item {
        id: holder
        anchors.fill: parent
        anchors.margins: frame.padding
    }
}
