import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import RoStore 1.0

// Kurulum sihirbazında (Plasma Setup > Tercihler) seçilen uygulamaların ilk açılış kurulumu.
// Kurulumu root servisi (ro-store-firstboot) yapar; kart yalnız durum dosyasını gösterir:
// sürerken "İlk kurulum n/m", bitince sonuç (kullanıcı kapatana kadar).
QQC2.AbstractButton {
    id: card

    readonly property bool running: FirstbootStatus.active
    readonly property int percent: FirstbootStatus.total > 0
                                   ? Math.round(FirstbootStatus.completed * 100 / FirstbootStatus.total) : 0

    visible: FirstbootStatus.visible
    implicitHeight: visible ? content.implicitHeight + RoTokens.spaceMd * 2 : 0
    implicitWidth: 240
    padding: RoTokens.spaceMd
    hoverEnabled: true

    Accessible.role: Accessible.Button
    Accessible.name: FirstbootStatus.title + ". " + FirstbootStatus.detail + ". Kurulu uygulamaları göster"

    readonly property color bg: Kirigami.Theme.backgroundColor
    readonly property color fg: Kirigami.Theme.textColor
    readonly property color secondary: Kirigami.ColorUtils.linearInterpolation(bg, fg, RoMix.mixSecondaryText)

    background: Rectangle {
        radius: RoTokens.radiusMd
        color: card.down
               ? Kirigami.ColorUtils.linearInterpolation(card.bg, card.fg, RoTokens.opacityMixPressed)
               : card.hovered
                 ? Kirigami.ColorUtils.linearInterpolation(card.bg, card.fg, 0.12)
                 : Kirigami.ColorUtils.linearInterpolation(card.bg, card.fg, RoTokens.opacityMixCard)
        Behavior on color { ColorAnimation { duration: Kirigami.Units.shortDuration } }

        Rectangle {
            anchors.fill: parent
            radius: parent.radius
            visible: card.visualFocus
            color: "transparent"
            border.width: 2
            border.color: Kirigami.Theme.focusColor
        }
    }

    contentItem: ColumnLayout {
        id: content
        spacing: RoTokens.spaceSm

        RowLayout {
            Layout.fillWidth: true
            spacing: RoTokens.spaceMd

            Item {
                Layout.preferredWidth: Kirigami.Units.gridUnit * 2.5
                Layout.preferredHeight: Kirigami.Units.gridUnit * 2.5
                ProgressRing {
                    anchors.fill: parent
                    visible: card.running
                    value: card.percent / 100
                    indeterminate: FirstbootStatus.state === "waiting-network"
                }
                Kirigami.Icon {
                    anchors.centerIn: parent
                    width: Kirigami.Units.iconSizes.medium
                    height: Kirigami.Units.iconSizes.medium
                    source: card.running && FirstbootStatus.icon.length > 0 ? FirstbootStatus.icon
                          : FirstbootStatus.failed > 0 ? "dialog-warning"
                          : card.running ? "system-software-install" : "checkmark"
                    fallback: "system-software-install"
                }
            }

            QQC2.Label {
                Layout.fillWidth: true
                text: FirstbootStatus.title
                font.bold: true
                color: card.fg
                wrapMode: Text.Wrap
                maximumLineCount: 2
                elide: Text.ElideRight
            }

            QQC2.ToolButton {
                visible: !card.running
                Layout.alignment: Qt.AlignTop
                Layout.preferredWidth: Kirigami.Units.gridUnit * 1.6
                Layout.preferredHeight: Kirigami.Units.gridUnit * 1.6
                icon.name: "window-close"
                icon.cache: false
                text: "Kapat"
                display: QQC2.AbstractButton.IconOnly
                QQC2.ToolTip.text: text
                QQC2.ToolTip.visible: hovered
                onClicked: FirstbootStatus.dismiss()
            }
        }

        QQC2.Label {
            Layout.fillWidth: true
            text: FirstbootStatus.detail
            font.pointSize: Kirigami.Theme.defaultFont.pointSize * 0.85
            color: card.secondary
            wrapMode: Text.Wrap
            maximumLineCount: 4
            elide: Text.ElideRight
        }
    }
}
