import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import RoStore 1.0

// Ekran görüntüsü galerisi: yatay şerit, 16:10 kartlar, başlıkta kaydırma düğmeleri.
// Karta tıklayınca activated(index) gelir (tam ekran görüntüleyici sayfada açılır).
// Görüntü yüklenemezse karta tıklamak tarayıcıda açar (eski davranış korunur).
ColumnLayout {
    id: gallery

    property var urls: []
    // Liste boşken gösterilecek açıklama ("yükleniyor", "yayınlanmamış"...).
    property string emptyText: "Bu uygulama için ekran görüntüsü yayınlanmamış."
    property string title: "Ekran görüntüleri"

    signal activated(int index)

    spacing: RoTokens.spaceMd

    readonly property color secondaryColor: Kirigami.ColorUtils.linearInterpolation(
        Kirigami.Theme.backgroundColor, Kirigami.Theme.textColor, RoMix.mixSecondaryText)

    RowLayout {
        Layout.fillWidth: true
        spacing: RoTokens.spaceMd
        Kirigami.Heading {
            level: 2
            text: gallery.title
            Layout.fillWidth: true
        }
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
    }

    QQC2.Label {
        Layout.fillWidth: true
        visible: !gallery.urls || gallery.urls.length === 0
        text: gallery.emptyText
        wrapMode: Text.WordWrap
        color: gallery.secondaryColor
    }

    ListView {
        id: list
        Layout.fillWidth: true
        Layout.preferredHeight: Math.round(Kirigami.Units.gridUnit * 11)
        visible: !!gallery.urls && gallery.urls.length > 0
        orientation: ListView.Horizontal
        spacing: RoTokens.spaceMd
        clip: true
        model: gallery.urls || []
        boundsBehavior: Flickable.StopAtBounds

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

        delegate: Rectangle {
            id: shot
            required property string modelData
            required property int index
            width: Math.round(list.height * 1.6)
            height: list.height
            radius: RoTokens.radiusMd
            clip: true
            color: Kirigami.ColorUtils.linearInterpolation(
                Kirigami.Theme.backgroundColor, Kirigami.Theme.textColor, RoTokens.opacityMixCard)

            // Klavye: Tab ile odaklanır, Enter/Boşluk ile açılır; odak halkası görünür.
            activeFocusOnTab: true
            Accessible.role: Accessible.Button
            Accessible.name: "Ekran görüntüsü " + (shot.index + 1) + " / " + list.count
            Accessible.description: shotImage.status === Image.Error
                                    ? "Görüntü açılamadı; tarayıcıda açmak için etkinleştirin"
                                    : "Büyütmek için etkinleştirin"
            Accessible.onPressAction: shot.activate()
            function activate() {
                if (shotImage.status === Image.Error)
                    Qt.openUrlExternally(shot.modelData)
                else
                    gallery.activated(shot.index)
            }
            onActiveFocusChanged: if (activeFocus) list.positionViewAtIndex(shot.index, ListView.Contain)
            Keys.onReturnPressed: function(event) { shot.activate(); event.accepted = true }
            Keys.onEnterPressed: function(event) { shot.activate(); event.accepted = true }
            Keys.onSpacePressed: function(event) { shot.activate(); event.accepted = true }

            Image {
                id: shotImage
                anchors.fill: parent
                source: shot.modelData
                asynchronous: true
                fillMode: Image.PreserveAspectCrop
                sourceSize.width: 720
                opacity: status === Image.Ready ? 1 : 0
                Behavior on opacity { NumberAnimation { duration: Kirigami.Units.shortDuration } }
            }
            QQC2.Label {
                anchors.centerIn: parent
                width: parent.width - RoTokens.spaceLg * 2
                visible: shotImage.status !== Image.Ready
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.WordWrap
                color: gallery.secondaryColor
                font: Kirigami.Theme.smallFont
                text: shotImage.status === Image.Error
                      ? "Görüntü uygulamada açılamadı.\nTarayıcıda açmak için tıklayın."
                      : "Yükleniyor…"
            }
            // Tam kart dokunuşu yatay kaydırmayı engellemesin diye TapHandler.
            TapHandler {
                onTapped: shot.activate()
            }
            HoverHandler { cursorShape: Qt.PointingHandCursor }
            // Odak halkası.
            Rectangle {
                anchors.fill: parent
                radius: shot.radius
                visible: shot.activeFocus
                color: "transparent"
                border.width: RoTokens.borderWidth * 2
                border.color: Kirigami.Theme.focusColor
            }
        }
    }
}
