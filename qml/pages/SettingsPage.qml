import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import RoStore 1.0
import "../components"

// Ayarlar: "Depolar" ve "İşlem geçmişi" sekmeleri.
Item {
    id: page

    property var sourceManager: null
    property var flatpak: null
    property var packageTransactionManager: null
    // 0: Depolar, 1: İşlem geçmişi
    property int initialTab: 0
    // QA: sahte geçmiş (yalnız --qa-fake-catalog önizlemesi).
    property bool qaSample: false

    signal backRequested()

    property bool historyVisited: initialTab === 1

    readonly property int sideMargin: width < 640 ? RoTokens.spaceLg : RoTokens.spaceXl

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        Kirigami.Heading {
            level: 1
            text: "Ayarlar"
            font.bold: true
            Layout.leftMargin: page.sideMargin
            Layout.topMargin: RoTokens.spaceLg
            Layout.bottomMargin: RoTokens.spaceSm
        }

        TabBar {
            id: tabs
            Layout.fillWidth: true
            Layout.leftMargin: page.sideMargin - RoTokens.spaceSm
            Layout.rightMargin: page.sideMargin
            currentIndex: page.initialTab
            onCurrentIndexChanged: if (currentIndex === 1) page.historyVisited = true
            TabButton { text: "Depolar"; icon.name: "folder-cloud"; width: implicitWidth }
            TabButton { text: "İşlem geçmişi"; icon.name: "view-history"; width: implicitWidth }
        }

        StackLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            currentIndex: tabs.currentIndex

            SourceSettingsPage {
                sourceManager: page.sourceManager
                flatpak: page.flatpak
                packageTransactionManager: page.packageTransactionManager
            }
            // Geçmiş sekmesi ilk açıldığında okunur (dnf/flatpak sorgusu gereksiz çalışmasın).
            Loader {
                active: page.historyVisited
                sourceComponent: SoftwareHistoryPage {
                    qaSample: page.qaSample
                }
            }
        }
    }
}
