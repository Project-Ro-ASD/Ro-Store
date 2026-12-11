import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import RoStore 1.0
import "../components"

// Ayarlar › İşlem geçmişi: güne göre gruplanmış zaman çizelgesi (dnf ve Flatpak).
// Her satırda işlem simgesi (anlamsal renk), komut/uygulama, paket sayısı, kim ve saat vardır;
// dnf satırına tıklayınca DNF5 işlem ayrıntıları açılır.
Item {
    id: page

    // "all" | "rpm" | "flatpak"
    property string source: "all"
    property int visibleLimit: 60
    // QA: sahte geçmiş (yalnız --qa-fake-catalog önizlemesi).
    property bool qaSample: false
    signal backRequested()

    SoftwareHistoryModel { id: history }

    readonly property color secondaryText: Kirigami.ColorUtils.linearInterpolation(
        Kirigami.Theme.backgroundColor, Kirigami.Theme.textColor, RoMix.mixSecondaryText)
    readonly property color cardColor: Kirigami.ColorUtils.linearInterpolation(
        Kirigami.Theme.backgroundColor, Kirigami.Theme.textColor, RoTokens.opacityMixCard)
    readonly property int sideMargin: width < 640 ? RoTokens.spaceLg : RoTokens.spaceXl

    // İşlem türü → [etiket, anlamsal renk, simge, etiket türü]
    function actionInfo(action) {
        switch (action) {
        case "Install": return ["Kurulum", Kirigami.Theme.positiveTextColor, "list-add", "positive"]
        case "Upgrade":
        case "Upgraded":
        case "Replaced": return ["Güncelleme", Kirigami.Theme.highlightColor, "view-refresh", "accent"]
        case "Remove": return ["Kaldırma", Kirigami.Theme.negativeTextColor, "edit-delete", "negative"]
        case "Downgrade": return ["Sürüm düşürme", Kirigami.Theme.neutralTextColor, "go-down", "warning"]
        case "Reinstall": return ["Yeniden kurulum", Kirigami.Theme.highlightColor, "edit-redo", "accent"]
        default: return [action || "İşlem", page.secondaryText, "dialog-information", "neutral"]
        }
    }

    function flatpakAction(change) {
        if (/uninstall|remove/.test(change)) return "Remove"
        if (/update/.test(change)) return "Upgrade"
        if (/remote/.test(change)) return "Other"
        return "Install"
    }

    function flatpakLabel(change) {
        const map = { "install": "Kurulum", "deploy install": "Kurulum", "update": "Güncelleme",
                      "deploy update": "Güncelleme", "uninstall": "Kaldırma",
                      "add remote": "Depo eklendi", "remove remote": "Depo kaldırıldı",
                      "modify remote": "Depo değişti" }
        return map[change] || change
    }

    // Süzülmüş ve zamana göre sıralı satırlar.
    readonly property var entries: {
        const out = []
        if (page.source === "all" || page.source === "rpm") {
            const rows = history.rpmHistory
            for (let i = 0; i < rows.length; ++i) {
                const h = rows[i]
                const acts = h.actions || []
                out.push({ kind: "rpm", epoch: h.epoch || 0, id: h.id,
                           action: acts.length > 0 ? acts[0] : "Install",
                           title: h.command || "dnf",
                           mono: true,
                           count: h.alteredCount,
                           who: h.userId === 0 ? "sistem" : (h.userId > 0 ? "kullanıcı" : ""),
                           ok: h.status === "Ok" || !h.status })
            }
        }
        if (page.source === "all" || page.source === "flatpak") {
            const rows = history.flatpakHistory
            for (let i = 0; i < rows.length; ++i) {
                const h = rows[i]
                out.push({ kind: "flatpak", epoch: h.epoch || 0, id: -1,
                           action: page.flatpakAction(h.change),
                           actionLabel: page.flatpakLabel(h.change),
                           title: (page.flatpakLabel(h.change)) + (h.application ? ": " + h.application
                                   : (h.remote ? ": " + h.remote : "")),
                           mono: !!h.application,
                           count: -1, scope: h.scope, remote: h.remote,
                           who: h.scope === "Sistem" ? "sistem" : "kullanıcı", ok: true })
            }
        }
        out.sort(function(a, b) { return b.epoch - a.epoch })
        return out.slice(0, page.visibleLimit)
    }
    readonly property int totalEntries: (page.source !== "flatpak" ? history.rpmHistory.length : 0)
                                        + (page.source !== "rpm" ? history.flatpakHistory.length : 0)

    function dayLabel(epoch) {
        if (!epoch) return "Tarih bilinmiyor"
        return new Date(epoch * 1000).toLocaleDateString(Qt.locale(), "d MMMM yyyy")
    }
    function timeLabel(epoch) {
        return epoch ? new Date(epoch * 1000).toLocaleTimeString(Qt.locale(), "HH:mm") : ""
    }

    Dialog {
        id: detailDialog
        parent: Overlay.overlay
        anchors.centerIn: parent
        modal: true
        title: "DNF5 işlem ayrıntıları"
        width: Math.min(600, page.width - 28)
        height: Math.min(500, page.height - 28)
        standardButtons: Dialog.Close
        ScrollView {
            anchors.fill: parent
            clip: true
            TextEdit {
                width: parent.width
                readOnly: true
                selectByMouse: true
                wrapMode: TextEdit.Wrap
                color: Kirigami.Theme.textColor
                text: history.detailsLoading ? "Ayrıntılar okunuyor..." : history.details
            }
        }
    }

    Component.onCompleted: {
        if (qaSample) history.loadQaSample()
        else history.refresh()
    }
    onSourceChanged: visibleLimit = 60

    ScrollView {
        id: view
        anchors.fill: parent
        clip: true
        contentWidth: availableWidth

        ColumnLayout {
            x: page.sideMargin
            y: RoTokens.spaceLg
            width: Math.max(0, view.availableWidth - page.sideMargin * 2)
            spacing: RoTokens.spaceMd

            RowLayout {
                Layout.fillWidth: true
                spacing: RoTokens.spaceMd
                Label {
                    Layout.fillWidth: true
                    text: "Bu cihazdaki dnf ve Flatpak işlemleri, en yeniden eskiye. Flatpak geçmişi başarısız işlemleri kaydetmeyebilir."
                    wrapMode: Text.WordWrap
                    color: page.secondaryText
                }
                TabBar {
                    id: filterBar
                    currentIndex: page.source === "all" ? 0 : page.source === "rpm" ? 1 : 2
                    TabButton { text: "Tümü"; width: implicitWidth; onClicked: page.source = "all" }
                    TabButton { text: "dnf"; width: implicitWidth; onClicked: page.source = "rpm" }
                    TabButton { text: "Flatpak"; width: implicitWidth; onClicked: page.source = "flatpak" }
                }
                Button {
                    icon.name: "view-refresh"
                    display: AbstractButton.IconOnly
                    text: "Yenile"
                    Accessible.name: "Geçmişi yenile"
                    enabled: !history.loading
                    onClicked: page.qaSample ? history.loadQaSample() : history.refresh()
                }
            }

            Label {
                Layout.fillWidth: true
                visible: history.error.length > 0
                text: history.error
                wrapMode: Text.WordWrap
                color: Kirigami.Theme.negativeTextColor
            }
            Label {
                Layout.fillWidth: true
                visible: history.loading
                text: "Geçmiş okunuyor..."
                color: page.secondaryText
            }
            Label {
                Layout.fillWidth: true
                visible: !history.loading && page.entries.length === 0
                text: "Bu kaynakta görüntülenecek kayıt bulunamadı."
                color: page.secondaryText
            }

            // Zaman çizelgesi
            Repeater {
                model: page.entries
                delegate: ColumnLayout {
                    id: entry
                    required property var modelData
                    required property int index
                    readonly property var info: page.actionInfo(modelData.action)
                    readonly property bool newDay: index === 0
                        || page.dayLabel(page.entries[index - 1].epoch) !== page.dayLabel(modelData.epoch)
                    Layout.fillWidth: true
                    spacing: 0

                    // Gün başlığı
                    Rectangle {
                        visible: entry.newDay
                        Layout.topMargin: index === 0 ? 0 : RoTokens.spaceLg
                        Layout.bottomMargin: RoTokens.spaceSm
                        implicitWidth: dayText.implicitWidth + RoTokens.spaceMd * 2
                        implicitHeight: dayText.implicitHeight + RoTokens.spaceXs
                        radius: RoTokens.radiusXs
                        color: page.cardColor
                        Label {
                            id: dayText
                            anchors.centerIn: parent
                            text: page.dayLabel(entry.modelData.epoch)
                            font.family: Kirigami.Theme.smallFont.family
                            font.pointSize: Kirigami.Theme.smallFont.pointSize
                            font.bold: true
                            color: page.secondaryText
                        }
                    }

                    // Satır: solda zaman çizgisi ve işlem simgesi
                    Item {
                        Layout.fillWidth: true
                        implicitHeight: Math.max(rowLayout.implicitHeight, Kirigami.Units.gridUnit * 3)

                        Rectangle {
                            x: RoTokens.spaceLg
                            width: 2
                            height: parent.height
                            color: Qt.alpha(Kirigami.Theme.textColor, RoTokens.opacitySeparator)
                        }
                        Rectangle {
                            id: dot
                            x: RoTokens.spaceLg + 1 - width / 2
                            anchors.verticalCenter: parent.verticalCenter
                            width: Kirigami.Units.gridUnit * 1.8
                            height: width
                            radius: width / 2
                            color: Kirigami.ColorUtils.linearInterpolation(
                                Kirigami.Theme.backgroundColor, entry.info[1], RoMix.mixTintStrong)
                            Kirigami.Icon {
                                anchors.centerIn: parent
                                width: Kirigami.Units.iconSizes.small
                                height: width
                                source: entry.info[2]
                                isMask: true
                                color: entry.info[1]
                            }
                        }

                        AbstractButton {
                            id: rowButton
                            anchors.left: dot.right
                            anchors.leftMargin: RoTokens.spaceMd
                            anchors.right: parent.right
                            anchors.top: parent.top
                            anchors.bottom: parent.bottom
                            // Yalnız dnf satırlarının ayrıntısı vardır (Flatpak satırı bilgi amaçlıdır).
                            readonly property bool interactive: entry.modelData.kind === "rpm"
                            hoverEnabled: interactive
                            Accessible.name: entry.modelData.title
                            onClicked: {
                                if (!interactive)
                                    return
                                history.loadDetails(entry.modelData.id)
                                detailDialog.open()
                            }
                            background: Rectangle {
                                radius: RoTokens.radiusSm
                                color: Kirigami.ColorUtils.linearInterpolation(
                                    Kirigami.Theme.backgroundColor, Kirigami.Theme.textColor,
                                    rowButton.down && rowButton.interactive ? RoTokens.opacityMixPressed
                                                   : (rowButton.hovered && rowButton.interactive
                                                      ? RoTokens.opacityHover : 0))
                            }
                            contentItem: RowLayout {
                                id: rowLayout
                                spacing: RoTokens.spaceMd
                                ColumnLayout {
                                    Layout.fillWidth: true
                                    Layout.leftMargin: RoTokens.spaceSm
                                    spacing: Kirigami.Units.smallSpacing / 2
                                    Label {
                                        Layout.fillWidth: true
                                        text: entry.modelData.title
                                        font.family: entry.modelData.mono ? Kirigami.Theme.fixedWidthFont.family
                                                                          : Kirigami.Theme.defaultFont.family
                                        font.bold: !entry.modelData.mono
                                        elide: Text.ElideRight
                                    }
                                    Label {
                                        Layout.fillWidth: true
                                        text: entry.modelData.kind === "rpm"
                                              ? "dnf #" + entry.modelData.id + " · " + entry.modelData.count
                                                + " paket" + (entry.modelData.who ? " · " + entry.modelData.who : "")
                                              : "Flatpak · " + entry.modelData.scope
                                                + (entry.modelData.remote ? " · " + entry.modelData.remote : "")
                                        font: Kirigami.Theme.smallFont
                                        color: page.secondaryText
                                        elide: Text.ElideRight
                                    }
                                }
                                Tag {
                                    text: entry.modelData.ok
                                          ? (entry.modelData.actionLabel || entry.info[0]) : "Hata"
                                    kind: entry.modelData.ok ? entry.info[3] : "warning"
                                }
                                Label {
                                    text: page.timeLabel(entry.modelData.epoch)
                                    font: Kirigami.Theme.smallFont
                                    color: page.secondaryText
                                    Layout.rightMargin: RoTokens.spaceSm
                                }
                            }
                        }
                    }
                }
            }

            Button {
                Layout.alignment: Qt.AlignHCenter
                visible: page.totalEntries > page.visibleLimit
                text: "Daha fazla göster"
                onClicked: page.visibleLimit += 60
            }
            Item { Layout.fillWidth: true; Layout.preferredHeight: RoTokens.spaceLg }
        }
    }
}
