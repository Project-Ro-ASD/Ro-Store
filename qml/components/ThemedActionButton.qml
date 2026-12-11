import QtQuick
import QtQuick.Controls
import org.kde.kirigami as Kirigami
import RoStore 1.0
import "."

// Ro renklerini Kirigami.Theme'den okuyan eylem düğmesi. "accented" birincil eylemi
// (vurgu rengi), "outlined" yıkıcı eylemleri vurgusuz bırakır. Kenar çizgisi yoktur;
// yalnız klavye odağında halka çizilir (Ro-Theme rehberi 03). "wrapButtonText" uzun
// etiketleri iki satıra sarar.
KeyboardActionButton {
    id: control

    property bool accented: false
    property bool outlined: false
    property bool wrapButtonText: false

    hoverEnabled: true
    // Düğme renk seti: zemin ve metin rolleri Button setinden gelir.
    Kirigami.Theme.colorSet: Kirigami.Theme.Button
    Kirigami.Theme.inherit: false

    ThemeMetrics { id: metrics }

    readonly property color accentForeground: metrics.readableText(
        Kirigami.Theme.highlightColor, Kirigami.Theme.highlightedTextColor,
        Kirigami.Theme.textColor)

    readonly property color surfaceColor: accented
        ? Kirigami.Theme.highlightColor
        : outlined
          ? Kirigami.ColorUtils.linearInterpolation(
                Kirigami.Theme.backgroundColor, Kirigami.Theme.textColor, 0.04)
          : Kirigami.ColorUtils.linearInterpolation(
                Kirigami.Theme.backgroundColor, Kirigami.Theme.textColor, 0.06)

    readonly property color foregroundColor: accented
        ? accentForeground
        : Kirigami.Theme.textColor

    background: Rectangle {
        radius: RoTokens.radiusSm
        color: Kirigami.ColorUtils.linearInterpolation(
            control.surfaceColor, control.foregroundColor,
            control.down ? RoTokens.opacityMixPressed
                         : (control.hovered ? RoTokens.opacityHover : 0))
        opacity: control.enabled ? 1 : RoTokens.opacityDisabled + 0.3
        Behavior on color { ColorAnimation { duration: Kirigami.Units.shortDuration } }

        Rectangle {
            anchors.fill: parent
            radius: parent.radius
            visible: control.visualFocus
            color: "transparent"
            border.width: 2
            border.color: Kirigami.Theme.focusColor
        }
    }

    contentItem: Label {
        text: control.text
        font: control.font
        color: control.foregroundColor
        opacity: control.enabled ? 1 : 0.65
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        wrapMode: control.wrapButtonText ? Text.WordWrap : Text.NoWrap
        maximumLineCount: control.wrapButtonText ? 2 : 1
        elide: Text.ElideRight
        clip: true
    }
}
