import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import RoStore 1.0

// Başlıklı yatay uygulama şeridi ("Son güncellenenler", "… için öneriler").
// `apps`, UnifiedCatalogModel'in get/byIds gibi çağrılarından gelen kayıt listesidir.
ColumnLayout {
    id: strip

    property string title: ""
    // Başlığın yanında sönük açıklama ve isteğe bağlı bağlantı düğmesi.
    property string note: ""
    property string actionText: ""
    property var apps: []
    property int tileWidth: Math.round(Kirigami.Units.gridUnit * 16)

    signal appClicked(var app)
    signal actionClicked()

    visible: apps && apps.length > 0
    spacing: RoTokens.spaceMd

    RowLayout {
        Layout.fillWidth: true
        spacing: RoTokens.spaceMd
        Kirigami.Heading {
            level: 2
            text: strip.title
            Layout.alignment: Qt.AlignBaseline
        }
        QQC2.Label {
            visible: strip.note.length > 0
            text: strip.note
            font: Kirigami.Theme.smallFont
            color: Kirigami.ColorUtils.linearInterpolation(
                Kirigami.Theme.backgroundColor, Kirigami.Theme.textColor, RoMix.mixSecondaryText)
            elide: Text.ElideRight
            Layout.fillWidth: true
        }
        Item { Layout.fillWidth: !strip.note.length }
        QQC2.ToolButton {
            visible: list.contentWidth > list.width
            enabled: list.contentX > 0
            icon.name: "go-previous"
            display: QQC2.AbstractButton.IconOnly
            text: "Geri kaydır"
            onClicked: list.scrollBy(-list.width * 0.8)
        }
        QQC2.ToolButton {
            visible: list.contentWidth > list.width
            enabled: list.contentX < list.contentWidth - list.width
            icon.name: "go-next"
            display: QQC2.AbstractButton.IconOnly
            text: "İleri kaydır"
            onClicked: list.scrollBy(list.width * 0.8)
        }
        QQC2.Button {
            visible: strip.actionText.length > 0
            flat: true
            text: strip.actionText
            onClicked: strip.actionClicked()
        }
    }

    ListView {
        id: list
        Layout.fillWidth: true
        Layout.preferredHeight: Math.round(Kirigami.Units.gridUnit * 5.5)
        orientation: ListView.Horizontal
        spacing: RoTokens.spaceMd
        clip: true
        model: strip.apps
        boundsBehavior: Flickable.StopAtBounds
        // Yatay çubuk kartların üstüne bineceğinden kaydırma düğmeleri başlıkta (sürükleme ve
        // tekerlek de çalışır).
        NumberAnimation {
            id: scrollAnimation
            target: list
            property: "contentX"
            duration: Kirigami.Units.longDuration
            easing.type: Easing.InOutQuad
        }
        function scrollBy(delta) {
            scrollAnimation.stop()
            const max = Math.max(0, list.contentWidth - list.width)
            scrollAnimation.from = list.contentX
            scrollAnimation.to = Math.max(0, Math.min(max, list.contentX + delta))
            scrollAnimation.start()
        }

        delegate: AppTile {
            required property var modelData
            width: strip.tileWidth
            height: list.height
            appName: modelData.name
            summary: modelData.summary
            iconUrl: modelData.iconUrl
            sources: modelData.sources
            installed: modelData.installed
            onClicked: strip.appClicked(modelData)
        }
    }
}
