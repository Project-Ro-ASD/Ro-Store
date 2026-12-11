import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import RoStore 1.0
import "../components"

Item {
    id: page

    property var sourceManager: null
    property var flatpak: null
    property var packageTransactionManager: null
    property int selectedGroup: 0
    property string searchText: ""
    property string pendingKind: ""
    property string pendingId: ""
    property string pendingScope: ""
    property string pendingName: ""

    signal backRequested()
    signal historyRequested()

    SystemPalette { id: palette }
    ThemeMetrics { id: metrics }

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
            spacing: metrics.spaceMedium
            Label {
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                text: "“" + page.pendingName + "” kaynağı kapatılacak. Bu kaynaktan kurulu uygulamalar silinmez; bu kaynaktan yeni kurulum ve güncelleme alınamaz."
                color: palette.text
            }
            RowLayout {
                Layout.fillWidth: true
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
        anchors.fill: parent
        clip: true
        contentWidth: availableWidth

        ColumnLayout {
            width: Math.max(0, parent.availableWidth - metrics.spaceLarge * 2)
            x: metrics.spaceLarge
            y: metrics.spaceLarge
            spacing: metrics.spaceMedium

            RowLayout {
                Layout.fillWidth: true
                ThemedIconButton {
                    text: "Geri"
                    themedIconName: "go-previous"
                    Layout.preferredHeight: Math.max(40, implicitHeight)
                    onClicked: page.backRequested()
                }
                Label {
                    Layout.fillWidth: true
                    text: "Yazılım kaynakları"
                    font.pixelSize: metrics.fontPageTitle
                    font.bold: true
                    color: palette.windowText
                    elide: Text.ElideRight
                }
                ThemedIconButton {
                    text: "İşlem geçmişi"
                    themedIconName: "view-history"
                    Layout.preferredHeight: Math.max(40, implicitHeight)
                    onClicked: page.historyRequested()
                }
                ThemedIconButton {
                    text: "Yenile"
                    themedIconName: "view-refresh"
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
                text: "Bu bilgisayarda yapılandırılmış RPM depolarını ve Flatpak kaynaklarını seçin. Fedora’nın temel RPM depoları korunur."
                wrapMode: Text.WordWrap
                color: palette.windowText
            }

            TextField {
                Layout.fillWidth: true
                placeholderText: "Kaynak adına veya kimliğine göre ara"
                text: page.searchText
                onTextChanged: page.searchText = text
            }

            RowLayout {
                Layout.fillWidth: true
                ThemedActionButton {
                    Layout.fillWidth: true
                    text: "RPM depoları"
                    accented: page.selectedGroup === 0
                    onClicked: page.selectedGroup = 0
                }
                ThemedActionButton {
                    Layout.fillWidth: true
                    text: "Flatpak kaynakları"
                    accented: page.selectedGroup === 1
                    onClicked: page.selectedGroup = 1
                }
            }

            Label {
                Layout.fillWidth: true
                visible: page.sourceManager && page.sourceManager.rpmRepositoriesLoading
                text: "RPM depoları okunuyor…"
                color: palette.windowText
            }
            Label {
                Layout.fillWidth: true
                visible: page.selectedGroup === 0 && page.sourceManager
                         && page.sourceManager.rpmRepositoriesError.length > 0
                text: page.sourceManager ? page.sourceManager.rpmRepositoriesError : ""
                wrapMode: Text.WordWrap
                color: palette.text
            }
            Label {
                Layout.fillWidth: true
                visible: page.selectedGroup === 0 && page.sourceManager
                         && !page.sourceManager.rpmRepositoriesLoading
                         && page.sourceManager.rpmRepositories.length === 0
                         && page.sourceManager.rpmRepositoriesError.length === 0
                text: "Bu sistemde yapılandırılmış RPM deposu bulunamadı."
                color: palette.windowText
            }

            Repeater {
                model: page.selectedGroup === 0 && page.sourceManager
                       ? page.sourceManager.rpmRepositories : []
                delegate: Rectangle {
                    required property var modelData
                    Layout.fillWidth: true
                    Layout.preferredHeight: visible ? 76 : 0
                    visible: page.matches(modelData.name + " " + modelData.id)
                    radius: metrics.radiusMedium
                    color: palette.base
                    border.color: palette.mid

                    RowLayout {
                        anchors.fill: parent
                        anchors.margins: metrics.spaceMedium
                        spacing: metrics.spaceMedium
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 2
                            Label {
                                Layout.fillWidth: true
                                text: modelData.name
                                color: palette.text
                                font.bold: true
                                elide: Text.ElideRight
                            }
                            Label {
                                Layout.fillWidth: true
                                text: modelData.id + (modelData.protected ? " · Fedora tarafından korunuyor" : "")
                                color: palette.text
                                opacity: 0.72
                                font.pixelSize: metrics.fontBodySmall
                                elide: Text.ElideRight
                            }
                        }
                        Label {
                            visible: page.sourceManager
                                     && page.sourceManager.rpmRepositoryMutationId === modelData.id
                            text: "Uygulanıyor…"
                            color: palette.text
                        }
                        Switch {
                            id: rpmSwitch
                            checked: modelData.enabled
                            enabled: !modelData.protected && page.sourceManager
                                     && !page.sourceManager.rpmRepositoriesLoading
                                     && !(page.packageTransactionManager
                                          && page.packageTransactionManager.busy)
                                     && page.sourceManager.rpmRepositoryMutationId.length === 0
                            Accessible.name: modelData.name + " deposunu etkinleştir"
                            onToggled: page.requestRpm(modelData, checked)
                            Binding {
                                target: rpmSwitch
                                property: "checked"
                                value: modelData.enabled
                            }
                        }
                    }
                }
            }

            Label {
                Layout.fillWidth: true
                visible: page.selectedGroup === 1 && page.flatpak
                         && (page.flatpak.loading || page.flatpak.sources.length === 0)
                text: page.flatpak && page.flatpak.loading
                      ? "Flatpak kaynakları okunuyor…"
                      : "Bu sistemde yapılandırılmış Flatpak kaynağı bulunamadı."
                color: palette.windowText
            }
            Label {
                Layout.fillWidth: true
                visible: page.selectedGroup === 1 && page.flatpak
                         && page.flatpak.remoteMutationError.length > 0
                text: page.flatpak ? page.flatpak.remoteMutationError : ""
                wrapMode: Text.WordWrap
                color: palette.text
            }

            Repeater {
                model: page.selectedGroup === 1 && page.flatpak ? page.flatpak.sources : []
                delegate: Rectangle {
                    required property var modelData
                    Layout.fillWidth: true
                    Layout.preferredHeight: visible ? 82 : 0
                    visible: page.matches(modelData.name + " " + modelData.url + " " + modelData.scope)
                    radius: metrics.radiusMedium
                    color: palette.base
                    border.color: palette.mid

                    RowLayout {
                        anchors.fill: parent
                        anchors.margins: metrics.spaceMedium
                        spacing: metrics.spaceMedium
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 2
                            Label {
                                Layout.fillWidth: true
                                text: modelData.name + " · " + (modelData.scope === "user" ? "Kullanıcı" : "Sistem")
                                color: palette.text
                                font.bold: true
                                elide: Text.ElideRight
                            }
                            Label {
                                Layout.fillWidth: true
                                text: modelData.url
                                color: palette.text
                                opacity: 0.72
                                font.pixelSize: metrics.fontBodySmall
                                elide: Text.ElideMiddle
                            }
                        }
                        Label {
                            visible: page.flatpak && page.flatpak.remoteMutationRunning
                                     && page.flatpak.remoteMutationKey
                                        === modelData.scope + ":" + modelData.name
                            text: "Uygulanıyor…"
                            color: palette.text
                        }
                        Switch {
                            id: flatpakSwitch
                            checked: modelData.enabled
                            enabled: page.flatpak && !page.flatpak.loading && !page.flatpak.busy
                                     && !page.flatpak.remoteMutationRunning
                                     && !(page.packageTransactionManager
                                          && page.packageTransactionManager.busy)
                                     && !(modelData.scope === "system" && modelData.name === "fedora")
                            Accessible.name: modelData.name + " Flatpak kaynağını etkinleştir"
                            onToggled: page.requestFlatpak(modelData, checked)
                            Binding {
                                target: flatpakSwitch
                                property: "checked"
                                value: modelData.enabled
                            }
                        }
                    }
                }
            }

            Label {
                Layout.fillWidth: true
                visible: (page.selectedGroup === 0 && page.sourceManager
                          && page.sourceManager.rpmRepositoryMutationId.length > 0)
                         || (page.selectedGroup === 1 && page.flatpak
                             && page.flatpak.remoteMutationRunning)
                text: "Kaynak ayarı uygulanıyor. Sistem kaynaklarındaki değişiklikler yönetici onayı ister."
                wrapMode: Text.WordWrap
                color: palette.windowText
            }
        }
    }
}
