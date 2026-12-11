import QtQuick
import QtQuick.Controls as QQC2
import org.kde.kirigami as Kirigami
import RoStore 1.0

// Küçük etiket (kaynak, kategori, "Kurulu", "Yeniden başlatma"...). Hap değil, radiusXs.
// kind: "neutral" | "accent" | "positive" | "warning" | "negative". Zemin, anlamsal rengin
// görünüm zeminiyle %16 karışımı; metin anlamsal rengin kendisi (rehber 01).
Rectangle {
    id: tag

    property string text: ""
    property string kind: "neutral"

    readonly property color semantic: kind === "positive" ? Kirigami.Theme.positiveTextColor
                                   : kind === "warning" ? Kirigami.Theme.neutralTextColor
                                   : kind === "negative" ? Kirigami.Theme.negativeTextColor
                                   : kind === "accent" ? Kirigami.Theme.highlightColor
                                   : Kirigami.Theme.textColor

    implicitWidth: label.implicitWidth + RoTokens.spaceSm * 2
    implicitHeight: label.implicitHeight + RoTokens.spaceXs
    radius: RoTokens.radiusXs
    color: kind === "neutral"
           ? Kirigami.ColorUtils.linearInterpolation(
                 Kirigami.Theme.backgroundColor, Kirigami.Theme.textColor, RoTokens.opacityMixPressed)
           : Kirigami.ColorUtils.linearInterpolation(Kirigami.Theme.backgroundColor, semantic, RoMix.mixTint)

    QQC2.Label {
        id: label
        anchors.centerIn: parent
        text: tag.text
        font.family: Kirigami.Theme.smallFont.family
        font.pointSize: Kirigami.Theme.smallFont.pointSize
        font.bold: true
        color: tag.kind === "neutral"
               ? Kirigami.ColorUtils.linearInterpolation(
                     Kirigami.Theme.backgroundColor, Kirigami.Theme.textColor, RoMix.mixSecondaryText)
               : tag.kind === "accent" ? Kirigami.Theme.textColor : tag.semantic
    }
}
