pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import RoStore 1.0
import "../components"

// Kurulu: kaynak süzgeci (Tümü / RPM / Flatpak) + kart ızgarası. Uygulamalar ana pencerenin
// başlatıcı listesinden gelir (simgeleriyle); "Tüm paketler" kipi sistem bileşenlerini de
// gösterir. Karta tıklayınca uygulamanın ayrıntı sayfası açılır.
Item {
    id: page

    property var flatpak: null
    // Ana pencerenin kurulu uygulama listesi: [{name, appId, iconUrl, source, packageName, scope}]
    property var installedApps: []
    property string source: "all"       // all | rpm | flatpak
    property bool allPackages: false
    property int visibleLimit: 120
    property string query: ""

    signal backRequested()
    signal flatpakRequested()
    signal installedAppRequested(var app)

    InstalledRpmModel { id: rpm }

    readonly property int gap: RoTokens.spaceMd
    readonly property int sideMargin: width < 640 ? RoTokens.spaceLg : RoTokens.spaceXl
    readonly property int tileHeight: Math.round(Kirigami.Units.gridUnit * 5.5)
    readonly property int tileMinWidth: Math.round(Kirigami.Units.gridUnit * 15)
    readonly property color secondaryText: Kirigami.ColorUtils.linearInterpolation(
        Kirigami.Theme.backgroundColor, Kirigami.Theme.textColor, RoMix.mixSecondaryText)

    property int rpmRevision: 0
    Connections {
        target: rpm
        function onChanged() { page.rpmRevision++ }
    }

    readonly property var allRows: {
        const rev = page.rpmRevision
        const out = []
        const apps = page.installedApps || []
        for (let i = 0; i < apps.length; ++i) {
            if (apps[i].source === "flatpak" || !page.allPackages)
                out.push({ name: apps[i].name, appId: apps[i].appId, iconUrl: apps[i].iconUrl,
                           source: apps[i].source, packageName: apps[i].packageName,
                           scope: apps[i].scope || "", version: "", system: false })
        }
        if (page.allPackages) {
            const rows = rpm.packages
            for (let i = 0; i < rows.length; ++i)
                out.push({ name: rows[i].displayName || rows[i].name, appId: "", iconUrl: "",
                           source: "rpm", packageName: rows[i].name, scope: "",
                           version: rows[i].version || "", system: !rows[i].isApplication })
        }
        return out
    }
    readonly property var visibleRows: {
        const q = page.query.trim().toLocaleLowerCase()
        const out = []
        for (let i = 0; i < allRows.length; ++i) {
            const r = allRows[i]
            if (page.source !== "all" && r.source !== page.source)
                continue
            if (q.length > 0 && (r.name + " " + r.packageName + " " + r.appId).toLocaleLowerCase().indexOf(q) < 0)
                continue
            out.push(r)
        }
        return out
    }
    readonly property int rpmCount: {
        let n = 0
        for (let i = 0; i < allRows.length; ++i) if (allRows[i].source === "rpm") ++n
        return n
    }
    readonly property int flatpakCount: allRows.length - rpmCount

    Component.onCompleted: {
        rpm.refresh()
        if (flatpak && !flatpak.loading && !flatpak.busy)
            flatpak.refresh()
    }

    GridView {
        id: grid
        anchors.fill: parent
        leftMargin: page.sideMargin
        rightMargin: page.sideMargin - page.gap
        clip: true
        model: page.visibleRows.slice(0, page.visibleLimit)
        boundsBehavior: Flickable.StopAtBounds
        reuseItems: true
        QQC2.ScrollBar.vertical: QQC2.ScrollBar {}

        readonly property real usableWidth: width - leftMargin - rightMargin
        readonly property int columns: Math.max(1, Math.floor((usableWidth + page.gap) / (page.tileMinWidth + page.gap)))
        cellWidth: Math.floor(usableWidth / columns)
        cellHeight: page.tileHeight + page.gap

        header: ColumnLayout {
            width: grid.usableWidth - page.gap
            spacing: RoTokens.spaceLg

            Item { Layout.preferredHeight: RoTokens.spaceXs }

            RowLayout {
                Layout.fillWidth: true
                spacing: RoTokens.spaceMd
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: Kirigami.Units.smallSpacing / 2
                    Kirigami.Heading {
                        level: 1
                        text: "Kurulu uygulamalar"
                        font.bold: true
                    }
                    QQC2.Label {
                        text: page.visibleRows.length + " kayıt"
                              + (rpm.loading || (page.flatpak && page.flatpak.loading) ? " · okunuyor…" : "")
                        color: page.secondaryText
                    }
                }
                QQC2.Button {
                    icon.name: "view-refresh"
                    text: "Yenile"
                    enabled: !rpm.loading && !!page.flatpak && !page.flatpak.loading && !page.flatpak.busy
                    onClicked: {
                        rpm.refresh()
                        page.flatpak.refresh()
                    }
                }
                QQC2.Button {
                    text: "Flatpak yönetimi"
                    onClicked: page.flatpakRequested()
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: RoTokens.spaceMd
                QQC2.TabBar {
                    currentIndex: page.source === "all" ? 0 : page.source === "rpm" ? 1 : 2
                    QQC2.TabButton { text: "Tümü"; width: implicitWidth; onClicked: page.source = "all" }
                    QQC2.TabButton { text: "RPM (" + page.rpmCount + ")"; width: implicitWidth; onClicked: page.source = "rpm" }
                    QQC2.TabButton { text: "Flatpak (" + page.flatpakCount + ")"; width: implicitWidth; onClicked: page.source = "flatpak" }
                }
                Kirigami.SearchField {
                    Layout.fillWidth: true
                    Layout.maximumWidth: Kirigami.Units.gridUnit * 20
                    placeholderText: "Kurulu yazılım ara..."
                    Accessible.name: "Kurulu yazılım ara"
                    onTextChanged: { page.query = text; page.visibleLimit = 120 }
                }
                Item { Layout.fillWidth: true }
                QQC2.ComboBox {
                    visible: page.source !== "flatpak"
                    model: ["Uygulamalar", "Tüm paketler"]
                    currentIndex: page.allPackages ? 1 : 0
                    onActivated: { page.allPackages = currentIndex === 1; page.visibleLimit = 120 }
                    Accessible.name: "RPM görünümü"
                }
            }

            NoteBox {
                Layout.fillWidth: true
                warning: true
                iconName: "dialog-warning"
                text: rpm.error.length > 0 && page.source !== "flatpak" ? rpm.error : ""
            }
            QQC2.Label {
                Layout.fillWidth: true
                visible: page.source !== "rpm" && !!page.flatpak && !page.flatpak.available
                text: "Flatpak bu sistemde kurulu değil."
                color: page.secondaryText
            }
            QQC2.Label {
                Layout.fillWidth: true
                visible: page.visibleRows.length === 0 && !rpm.loading
                text: "Eşleşen yazılım bulunamadı."
                color: page.secondaryText
                horizontalAlignment: Text.AlignHCenter
                topPadding: RoTokens.spaceXl
            }
            Item { Layout.preferredHeight: RoTokens.spaceXs }
        }

        delegate: Item {
            id: cell
            required property var modelData
            width: grid.cellWidth
            height: grid.cellHeight
            AppTile {
                width: parent.width - page.gap
                height: page.tileHeight
                appName: cell.modelData.name
                iconUrl: cell.modelData.iconUrl
                summary: cell.modelData.system ? "Sistem bileşeni · " + cell.modelData.version
                         : (cell.modelData.version ? "Sürüm " + cell.modelData.version : "")
                sources: [cell.modelData.source === "flatpak" ? "Flatpak" : "RPM"]
                installed: false
                onClicked: page.installedAppRequested(cell.modelData)
            }
        }

        footer: Item {
            width: grid.usableWidth - page.gap
            height: showMore.visible ? showMore.implicitHeight + RoTokens.spaceXl * 2 : RoTokens.spaceXl
            QQC2.Button {
                id: showMore
                anchors.horizontalCenter: parent.horizontalCenter
                anchors.verticalCenter: parent.verticalCenter
                visible: page.visibleRows.length > page.visibleLimit
                text: "Daha fazla göster (" + Math.min(page.visibleLimit, page.visibleRows.length)
                      + " / " + page.visibleRows.length + ")"
                onClicked: page.visibleLimit += 120
            }
        }
    }
}
