import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import RoStore 1.0

// Ro-ASD sürüm duyurusu kartı için yer tutucu. Veri kaynağı bağlanana kadar
// (`releaseInfo` boş) hiç görünmez. Aşama 3 / sonrası: sürüm yükseltme akışına bağlanacak.
//
// releaseInfo biçimi: { name: "Ro-ASD v2", version: "v2", current: "v1", summary: "…" }
Rectangle {
    id: card

    property var releaseInfo: null
    readonly property bool hasInfo: releaseInfo !== null && releaseInfo !== undefined
                                    && String(releaseInfo.name || "").length > 0
    property bool dismissed: false

    signal detailsRequested()
    signal dismissRequested()

    visible: hasInfo && !dismissed
    implicitHeight: visible ? layout.implicitHeight + RoTokens.spaceLg * 2 : 0
    radius: RoTokens.radiusLg
    color: Kirigami.ColorUtils.linearInterpolation(
        Kirigami.Theme.backgroundColor, Kirigami.Theme.textColor, RoTokens.opacityMixCard)

    RowLayout {
        id: layout
        anchors.fill: parent
        anchors.margins: RoTokens.spaceLg
        spacing: RoTokens.spaceLg

        Kirigami.Icon {
            source: "software-update-available"
            Layout.preferredWidth: Kirigami.Units.iconSizes.large
            Layout.preferredHeight: Kirigami.Units.iconSizes.large
            color: Kirigami.Theme.highlightColor
            isMask: true
        }
        ColumnLayout {
            Layout.fillWidth: true
            spacing: RoTokens.spaceXs
            QQC2.Label {
                text: "YENİ RO-ASD SÜRÜMÜ"
                font: Kirigami.Theme.smallFont
                color: Kirigami.Theme.highlightColor
            }
            Kirigami.Heading {
                level: 3
                text: card.hasInfo ? card.releaseInfo.name + " yayında" : ""
                Layout.fillWidth: true
                elide: Text.ElideRight
            }
            QQC2.Label {
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                text: card.hasInfo && card.releaseInfo.summary
                      ? card.releaseInfo.summary
                      : "Yeni sürüme yükseltmeye hazırsın. Uygulamaların, dosyaların ve ayarların korunur."
            }
        }
        QQC2.Button {
            text: "Yükseltmeyi incele"
            highlighted: true
            onClicked: card.detailsRequested()
        }
        QQC2.ToolButton {
            icon.name: "window-close"
            display: QQC2.AbstractButton.IconOnly
            text: "Duyuruyu kapat"
            Accessible.name: "Duyuruyu kapat"
            onClicked: {
                card.dismissed = true
                card.dismissRequested()
            }
        }
    }
}
