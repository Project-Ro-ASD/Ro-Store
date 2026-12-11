import QtQuick
import org.kde.kirigami as Kirigami
import RoStore 1.0

// Eski sayfaların SystemPalette kullanımını Kirigami.Theme rollerine taşıyan köprü.
// Aynı özellik adlarını verir (text, base, button, mid, highlight...); renkler etkin
// renk şemasından (açık/koyu, vurgu rengi) gelir, sabit değer yoktur.
// base/alternateBase "içerik yüzeyi" anlamında kullanıldığından kart karışımı (zemin + metin
// %7 / %12) döner; mid/dark ince ayırıcı çizgi tonlarıdır (Ro-Theme rehberi 01 · COL-33).
Item {
    id: palette
    width: 0
    height: 0

    Kirigami.Theme.colorSet: Kirigami.Theme.View
    Kirigami.Theme.inherit: false

    readonly property color window: windowSet.Kirigami.Theme.backgroundColor
    readonly property color windowText: Kirigami.Theme.textColor
    readonly property color text: Kirigami.Theme.textColor
    readonly property color base: Kirigami.ColorUtils.linearInterpolation(
        Kirigami.Theme.backgroundColor, Kirigami.Theme.textColor, RoTokens.opacityMixCard)
    readonly property color alternateBase: Kirigami.ColorUtils.linearInterpolation(
        Kirigami.Theme.backgroundColor, Kirigami.Theme.textColor, 0.12)
    readonly property color button: buttonSet.Kirigami.Theme.backgroundColor
    readonly property color buttonText: buttonSet.Kirigami.Theme.textColor
    readonly property color mid: Kirigami.ColorUtils.linearInterpolation(
        Kirigami.Theme.backgroundColor, Kirigami.Theme.textColor, RoTokens.opacitySeparator)
    readonly property color dark: Kirigami.ColorUtils.linearInterpolation(
        Kirigami.Theme.backgroundColor, Kirigami.Theme.textColor, 0.30)
    readonly property color highlight: Kirigami.Theme.highlightColor
    readonly property color highlightedText: Kirigami.Theme.highlightedTextColor
    readonly property color shadow: Kirigami.Theme.backgroundColor

    Item {
        id: windowSet
        Kirigami.Theme.colorSet: Kirigami.Theme.Window
        Kirigami.Theme.inherit: false
    }
    Item {
        id: buttonSet
        Kirigami.Theme.colorSet: Kirigami.Theme.Button
        Kirigami.Theme.inherit: false
    }
}
