import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import RoStore 1.0
import "../components"

// Ayarlar › Depolar: Ro-ASD durumu, diğer kaynaklar (Flatpak) ve eski depolar (RPM/dnf).
// Ayarlar sayfasının sekmesi olarak gömülür; kendi başlığı ve geri düğmesi yoktur.
Item {
    id: page

    property var sourceManager: null
    property var flatpak: null
    property var packageTransactionManager: null
    property string searchText: ""
    property string pendingKind: ""
    property string pendingId: ""
    property string pendingScope: ""
    property string pendingName: ""

    signal backRequested()

    readonly property color secondaryText: Kirigami.ColorUtils.linearInterpolation(
        Kirigami.Theme.backgroundColor, Kirigami.Theme.textColor, RoMix.mixSecondaryText)
    readonly property color cardColor: Kirigami.ColorUtils.linearInterpolation(
        Kirigami.Theme.backgroundColor, Kirigami.Theme.textColor, RoTokens.opacityMixCard)
    readonly property int sideMargin: width < 640 ? RoTokens.spaceLg : RoTokens.spaceXl

    function matches(value) {
        const query = searchText.trim().toLocaleLowerCase()
        return query.length === 0 || String(value).toLocaleLowerCase().includes(query)
    }

    function requestRpm(row, enabled) {
        if (!enabled) {
            pendingKind = "rpm"
            pendingId = row.id
            pendingName = row.name
            pendingScope = ""
            disableConfirmation.open()
            return
        }
        sourceManager.setRpmRepositoryEnabled(row.id, true)
    }

    function requestFlatpak(row, enabled) {
        if (!enabled) {
            pendingKind = "flatpak"
            pendingId = row.name
            pendingName = row.name
            pendingScope = row.scope
            disableConfirmation.open()
            return
        }
        flatpak.setRemoteEnabled(row.scope, row.name, true)
    }

    Dialog {
        id: disableConfirmation
        parent: Overlay.overlay
        anchors.centerIn: parent
        modal: true
        title: "Kaynağı devre dışı bırak?"
        width: Math.min(460, page.width - 32)
        standardButtons: Dialog.NoButton

        ColumnLayout {
            width: parent.width
            spacing: RoTokens.spaceMd
            Label {
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                text: "“" + page.pendingName + "” kaynağı kapatılacak. Bu kaynaktan kurulu uygulamalar silinmez; bu kaynaktan yeni kurulum ve güncelleme alınamaz."
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: RoTokens.spaceMd
                ThemedActionButton {
                    Layout.fillWidth: true
                    text: "Vazgeç"
                    onClicked: disableConfirmation.close()
                }
                ThemedActionButton {
                    Layout.fillWidth: true
                    text: "Kaynağı kapat"
                    accented: true
                    onClicked: {
                        disableConfirmation.close()
                        if (page.pendingKind === "rpm")
                            page.sourceManager.setRpmRepositoryEnabled(page.pendingId, false)
                        else if (page.pendingKind === "flatpak")
                            page.flatpak.setRemoteEnabled(page.pendingScope, page.pendingId, false)
                    }
                }
            }
        }
    }

    Component.onCompleted: {
        if (sourceManager) sourceManager.refreshRpmRepositories()
        if (flatpak && !flatpak.loading && !flatpak.busy) flatpak.refresh()
    }

    ScrollView {
        id: view
        anchors.fill: parent
        clip: true
        contentWidth: availableWidth

        ColumnLayout {
            x: page.sideMargin
            y: RoTokens.spaceLg
            width: Math.max(0, view.availableWidth - page.sideMargin * 2)
            spacing: RoTokens.spaceLg

            RowLayout {
                Layout.fillWidth: true
                spacing: RoTokens.spaceMd
                Kirigami.SearchField {
                    Layout.fillWidth: true
                    Layout.maximumWidth: Kirigami.Units.gridUnit * 28
                    placeholderText: "Kaynak adına veya kimliğine göre ara"
                    Accessible.name: "Kaynak ara"
                    text: page.searchText
                    onTextChanged: page.searchText = text
                }
                Item { Layout.fillWidth: true }
                Button {
                    icon.name: "view-refresh"
                    text: "Yenile"
                    enabled: !(page.sourceManager && page.sourceManager.rpmRepositoriesLoading)
                             && !(page.sourceManager
                                  && page.sourceManager.rpmRepositoryMutationId.length > 0)
                             && !(page.flatpak && (page.flatpak.loading || page.flatpak.busy
                                                   || page.flatpak.remoteMutationRunning))
                    onClicked: {
                        if (page.sourceManager) page.sourceManager.refreshRpmRepositories()
                        if (page.flatpak) page.flatpak.refresh()
                    }
                }
            }

            Label {
                Layout.fillWidth: true
                text: "Bu bilgisayarda yapılandırılmış kaynakları seçin. Fedora’nın temel RPM depoları korunur."
                wrapMode: Text.WordWrap
                color: page.secondaryText
            }

            // Ro-ASD
            Kirigami.Heading { level: 2; text: "Ro-ASD" }
            Rectangle {
                Layout.fillWidth: true
                implicitHeight: roLayout.implicitHeight + RoTokens.spaceLg * 2
                radius: RoTokens.radiusMd
                color: page.cardColor
                RowLayout {
                    id: roLayout
                    anchors.fill: parent
                    anchors.margins: RoTokens.spaceLg
                    spacing: RoTokens.spaceLg
                    Kirigami.Icon {
                        source: "folder-cloud"
                        Layout.preferredWidth: Kirigami.Units.iconSizes.large
                        Layout.preferredHeight: Kirigami.Units.iconSizes.large
                    }
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: Kirigami.Units.smallSpacing / 2
                        RowLayout {
                            spacing: RoTokens.spaceSm
                            Label { text: "Ro-ASD kataloğu"; font.bold: true }
                            Tag {
                                visible: !!page.sourceManager
                                text: page.sourceManager && page.sourceManager.roAsdReady ? "Hazır" : "Hazır değil"
                                kind: page.sourceManager && page.sourceManager.roAsdReady ? "positive" : "warning"
                            }
                        }
                        Label {
                            Layout.fillWidth: true
                            text: page.sourceManager
                                  ? (page.sourceManager.repositoryActionError.length > 0
                                     ? page.sourceManager.repositoryActionError
                                     : page.sourceManager.roAsdStatusText)
                                  : "Kaynak yöneticisi kullanılamıyor."
                            wrapMode: Text.WordWrap
                            color: page.secondaryText
                        }
                    }
                    ThemedActionButton {
                        visible: !!page.sourceManager && page.sourceManager.roAsdActionAvailable
                        accented: true
                        text: page.sourceManager && page.sourceManager.repositoryActionRunning
                              ? "Hazırlanıyor…"
                              : (page.sourceManager ? page.sourceManager.roAsdActionText : "")
                        enabled: !!page.sourceManager && !page.sourceManager.repositoryActionRunning
                        onClicked: page.sourceManager.executeRoAsdAction()
                    }
                }
            }

            // Diğer kaynaklar (Flatpak)
            Kirigami.Heading { level: 2; text: "Diğer kaynaklar · Flatpak" }
            Label {
                Layout.fillWidth: true
                visible: !!page.flatpak && (page.flatpak.loading || page.flatpak.sources.length === 0)
                text: page.flatpak && page.flatpak.loading
                      ? "Flatpak kaynakları okunuyor…"
                      : "Bu sistemde yapılandırılmış Flatpak kaynağı bulunamadı."
                color: page.secondaryText
            }
            Label {
                Layout.fillWidth: true
                visible: !!page.flatpak && page.flatpak.remoteMutationError.length > 0
                text: page.flatpak ? page.flatpak.remoteMutationError : ""
                wrapMode: Text.WordWrap
                color: Kirigami.Theme.negativeTextColor
            }
            Repeater {
                model: page.flatpak ? page.flatpak.sources : []
                delegate: SourceRow {
                    required property var modelData
                    visible: page.matches(modelData.name + " " + modelData.url + " " + modelData.scope)
                    Layout.preferredHeight: visible ? implicitHeight : 0
                    title: modelData.name + " · " + (modelData.scope === "user" ? "Kullanıcı" : "Sistem")
                    detail: modelData.url
                    elideMode: Text.ElideMiddle
                    checked: modelData.enabled
                    busyText: page.flatpak && page.flatpak.remoteMutationRunning
                              && page.flatpak.remoteMutationKey === modelData.scope + ":" + modelData.name
                              ? "Uygulanıyor…" : ""
                    switchName: modelData.name + " Flatpak kaynağını etkinleştir"
                    switchEnabled: page.flatpak && !page.flatpak.loading && !page.flatpak.busy
                                   && !page.flatpak.remoteMutationRunning
                                   && !(page.packageTransactionManager
                                        && page.packageTransactionManager.busy)
                                   && !(modelData.scope === "system" && modelData.name === "fedora")
                    onToggled: function(value) { page.requestFlatpak(modelData, value) }
                }
            }

            // Eski depolar (RPM / dnf)
            Kirigami.Heading { level: 2; text: "Eski depolar · RPM" }
            Label {
                Layout.fillWidth: true
                visible: !!page.sourceManager && page.sourceManager.rpmRepositoriesLoading
                text: "RPM depoları okunuyor…"
                color: page.secondaryText
            }
            Label {
                Layout.fillWidth: true
                visible: !!page.sourceManager && page.sourceManager.rpmRepositoriesError.length > 0
                text: page.sourceManager ? page.sourceManager.rpmRepositoriesError : ""
                wrapMode: Text.WordWrap
                color: Kirigami.Theme.negativeTextColor
            }
            Label {
                Layout.fillWidth: true
                visible: !!page.sourceManager && !page.sourceManager.rpmRepositoriesLoading
                         && page.sourceManager.rpmRepositories.length === 0
                         && page.sourceManager.rpmRepositoriesError.length === 0
                text: "Bu sistemde yapılandırılmış RPM deposu bulunamadı."
                color: page.secondaryText
            }
            Repeater {
                model: page.sourceManager ? page.sourceManager.rpmRepositories : []
                delegate: SourceRow {
                    required property var modelData
                    visible: page.matches(modelData.name + " " + modelData.id)
                    Layout.preferredHeight: visible ? implicitHeight : 0
                    title: modelData.name
                    detail: modelData.id
                    tagText: modelData.protected ? "Fedora tarafından korunuyor" : ""
                    checked: modelData.enabled
                    busyText: page.sourceManager
                              && page.sourceManager.rpmRepositoryMutationId === modelData.id
                              ? "Uygulanıyor…" : ""
                    switchName: modelData.name + " deposunu etkinleştir"
                    switchEnabled: !modelData.protected && page.sourceManager
                                   && !page.sourceManager.rpmRepositoriesLoading
                                   && !(page.packageTransactionManager
                                        && page.packageTransactionManager.busy)
                                   && page.sourceManager.rpmRepositoryMutationId.length === 0
                    onToggled: function(value) { page.requestRpm(modelData, value) }
                }
            }

            NoteBox {
                Layout.fillWidth: true
                text: (page.sourceManager && page.sourceManager.rpmRepositoryMutationId.length > 0)
                      || (page.flatpak && page.flatpak.remoteMutationRunning)
                      ? "Kaynak ayarı uygulanıyor. Sistem kaynaklarındaki değişiklikler yönetici onayı ister."
                      : ""
            }
            Item { Layout.fillWidth: true; Layout.preferredHeight: RoTokens.spaceLg }
        }
    }
}
