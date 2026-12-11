import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import RoStore 1.0

// Önizleme paneli: katalogda bir uygulamaya tıklayınca sağdan açılır. Büyük simge, ad,
// kaynak/kategori/Kurulu etiketleri, Kur/Aç düğmesi (birden çok kaynakta kaynak seçici),
// özet, ilk üç ekran görüntüsü, geliştirici/sürüm kutuları ve "Detaya git".
// Kurulum işlemini panel başlatmaz: "Kur" ayrıntı sayfasını kurulum akışıyla açar, böylece
// depo kontrolü, onay pencereleri ve güvenlik akışları tek yerden (ayrıntı sayfası) yürür.
QQC2.Drawer {
    id: drawer

    // Birleşik katalog kaydı (UnifiedCatalogModel.get/byIds çıktısı).
    property var app: null
    property var fedora: null      // FedoraPackageModel: Fedora ekran görüntüleri için
    property var flatpak: null     // FlatpakManager: Flathub ekran görüntüleri için
    property string source: ""
    // Seçili kaynakta kurulu mu? (kaynaklar arası birleşik "installed" yerine kaynak başına durum)
    readonly property bool sourceInstalled: !!(app && app.installedBySource && app.installedBySource[source])

    signal detailRequested(var app, string source, bool install)
    signal launchRequested(var app, string source)

    readonly property var sourceNames: ({ roasd: "Ro-ASD", fedora: "Fedora", flathub: "Flathub" })
    readonly property color secondaryColor: Kirigami.ColorUtils.linearInterpolation(
        Kirigami.Theme.backgroundColor, Kirigami.Theme.textColor, RoMix.mixSecondaryText)

    function openFor(record) {
        app = record
        const list = record && record.sources ? record.sources : []
        // Tercih sırası: Ro-ASD, Fedora, Flathub.
        const order = ["roasd", "fedora", "flathub"]
        source = ""
        for (let i = 0; i < order.length; ++i) {
            if (list.indexOf(order[i]) >= 0) { source = order[i]; break }
        }
        if (source === "flathub" && flatpak && record.flatpakId)
            flatpak.requestMetadata(record.flatpakId)
        scroll.contentItem.contentY = 0
        open()
    }

    // Seçili kaynağa göre ekran görüntüleri (ilk üçü).
    readonly property var shots: {
        if (!app)
            return []
        const rev = flatpak ? flatpak.metadataRevision : 0
        let list = []
        if (source === "flathub" && flatpak && app.flatpakId.length > 0) {
            const info = flatpak.metadata(app.flatpakId)
            list = (rev >= 0 && info && info.screenshots) ? info.screenshots : []
        } else if (fedora) {
            const pkg = source === "roasd" ? app.roPackage : app.rpmPackage
            const details = pkg ? fedora.appStreamDetails(pkg) : null
            list = details && details.screenshots ? details.screenshots : []
        }
        return list.slice(0, 3)
    }

    edge: Qt.RightEdge
    modal: true
    width: Math.min(Kirigami.Units.gridUnit * 28, parent ? parent.width : Kirigami.Units.gridUnit * 28)
    height: parent ? parent.height : 600
    padding: 0

    background: Rectangle {
        Kirigami.Theme.colorSet: Kirigami.Theme.View
        Kirigami.Theme.inherit: false
        color: Kirigami.Theme.backgroundColor
    }

    contentItem: Item {
        Kirigami.Theme.colorSet: Kirigami.Theme.View
        Kirigami.Theme.inherit: false

        QQC2.ScrollView {
            id: scroll
            anchors.fill: parent
            contentWidth: availableWidth
            clip: true

            ColumnLayout {
                width: scroll.availableWidth
                spacing: RoTokens.spaceLg

                // Üst bölüm: kapat düğmesi + simge + ad
                Item {
                    Layout.fillWidth: true
                    implicitHeight: hero.implicitHeight + RoTokens.spaceXl * 2
                    ColumnLayout {
                        id: hero
                        anchors.fill: parent
                        anchors.margins: RoTokens.spaceXl
                        spacing: RoTokens.spaceMd

                        AppIconFrame {
                            Layout.preferredWidth: Kirigami.Units.gridUnit * 5.5
                            Layout.preferredHeight: Layout.preferredWidth
                            round: false
                            iconUrl: drawer.app ? drawer.app.iconUrl : ""
                            appName: drawer.app ? drawer.app.name : ""
                        }
                        Kirigami.Heading {
                            level: 2
                            text: drawer.app ? drawer.app.name : ""
                            font.bold: true
                            Layout.fillWidth: true
                            wrapMode: Text.WordWrap
                        }
                        Flow {
                            Layout.fillWidth: true
                            spacing: RoTokens.spaceXs
                            Repeater {
                                model: drawer.app ? drawer.app.sources : []
                                delegate: Tag {
                                    required property string modelData
                                    text: drawer.sourceNames[modelData] || modelData
                                }
                            }
                            Tag {
                                visible: drawer.app && drawer.app.categoryName.length > 0
                                text: drawer.app ? drawer.app.categoryName : ""
                                kind: "accent"
                            }
                            Tag {
                                visible: drawer.sourceInstalled
                                text: "Kurulu"
                                kind: "positive"
                            }
                            Tag {
                                visible: drawer.app && drawer.app.installed && !drawer.sourceInstalled
                                text: "Başka kaynakta kurulu"
                            }
                        }
                        RowLayout {
                            Layout.fillWidth: true
                            Layout.topMargin: RoTokens.spaceXs
                            spacing: RoTokens.spaceMd
                            ThemedActionButton {
                                accented: true
                                text: drawer.sourceInstalled ? "Aç" : "Kur"
                                Layout.minimumWidth: Kirigami.Units.gridUnit * 7
                                Layout.preferredHeight: Kirigami.Units.gridUnit * 2.4
                                enabled: drawer.source.length > 0
                                onClicked: {
                                    const record = drawer.app
                                    const src = drawer.source
                                    const installedHere = drawer.sourceInstalled
                                    drawer.close()
                                    if (installedHere)
                                        drawer.launchRequested(record, src)
                                    else
                                        drawer.detailRequested(record, src, true)
                                }
                            }
                            SourcePicker {
                                sources: drawer.app ? drawer.app.sources : []
                                current: drawer.source
                                onPicked: function(src) {
                                    drawer.source = src
                                    if (src === "flathub" && drawer.flatpak && drawer.app.flatpakId)
                                        drawer.flatpak.requestMetadata(drawer.app.flatpakId)
                                }
                            }
                        }
                    }
                    QQC2.ToolButton {
                        anchors.top: parent.top
                        anchors.right: parent.right
                        anchors.margins: RoTokens.spaceMd
                        icon.name: "window-close"
                        display: QQC2.AbstractButton.IconOnly
                        text: "Kapat"
                        Accessible.name: "Önizlemeyi kapat"
                        onClicked: drawer.close()
                    }
                }

                // Gövde
                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.leftMargin: RoTokens.spaceXl
                    Layout.rightMargin: RoTokens.spaceXl
                    Layout.bottomMargin: RoTokens.spaceXl
                    spacing: RoTokens.spaceLg

                    QQC2.Label {
                        Layout.fillWidth: true
                        visible: text.length > 0
                        text: drawer.app ? drawer.app.summary : ""
                        wrapMode: Text.WordWrap
                        color: drawer.secondaryColor
                        lineHeight: 1.25
                    }

                    Row {
                        id: shotRow
                        Layout.fillWidth: true
                        visible: drawer.shots.length > 0
                        spacing: RoTokens.spaceSm
                        clip: true
                        Repeater {
                            model: drawer.shots
                            delegate: Rectangle {
                                required property string modelData
                                width: Math.floor((shotRow.width - shotRow.spacing * 2) / 3)
                                height: Math.round(width * 0.62)
                                radius: RoTokens.radiusSm
                                clip: true
                                color: Kirigami.ColorUtils.linearInterpolation(
                                    Kirigami.Theme.backgroundColor, Kirigami.Theme.textColor,
                                    RoTokens.opacityMixCard)
                                Image {
                                    anchors.fill: parent
                                    source: parent.modelData
                                    asynchronous: true
                                    fillMode: Image.PreserveAspectCrop
                                    sourceSize.width: 360
                                }
                            }
                        }
                    }

                    GridLayout {
                        Layout.fillWidth: true
                        visible: !!drawer.app && (drawer.app.developer.length > 0 || drawer.app.version.length > 0)
                        columns: 2
                        columnSpacing: RoTokens.spaceSm
                        rowSpacing: RoTokens.spaceSm
                        FactBox {
                            Layout.fillWidth: true
                            Layout.preferredWidth: 1
                            visible: !!drawer.app && drawer.app.developer.length > 0
                            label: "Geliştirici"
                            value: drawer.app ? drawer.app.developer : ""
                        }
                        FactBox {
                            Layout.fillWidth: true
                            Layout.preferredWidth: 1
                            visible: !!drawer.app && drawer.app.version.length > 0
                            label: "Sürüm"
                            value: drawer.app ? drawer.app.version : ""
                        }
                    }

                    QQC2.Button {
                        Layout.fillWidth: true
                        Layout.preferredHeight: Kirigami.Units.gridUnit * 2.4
                        text: "Detaya git"
                        icon.name: "go-next"
                        onClicked: {
                            const record = drawer.app
                            const src = drawer.source
                            drawer.close()
                            drawer.detailRequested(record, src, false)
                        }
                    }
                }
            }
        }
    }
}
