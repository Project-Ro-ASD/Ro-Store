pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import RoStore 1.0
import "../components"

// Keşfet: Ro-ASD, Fedora ve Flathub'ı tek katalogda gösterir.
// Kategori seçili değilken genel bakış (kategori kutuları, seçkiler, şeritler),
// kategori seçiliyken başlık bandı + alt kategori çipleri, arama varken sonuçlar.
// Altta her durumda sanallaştırılmış "Tüm uygulamalar" ızgarası vardır.
Item {
    id: page

    // Ana pencere üst çubuğundaki kategori sekmelerini yalnız bu sayfada gösterir.
    readonly property bool isExplore: true

    property var catalog        // UnifiedCatalogModel
    property var roCatalog      // CatalogModel: yükleme ve hata durumu için
    property bool fedoraLoading: false

    signal appRequested(var app)
    signal reloadRequested()
    signal categoryRequested(string category)
    // Uygulama olmayan RPM paketleri (CLI araçları, kütüphaneler) dahil tüm paketlerde ara.
    signal allPackagesRequested(string query)
    // Ana katalogda ararken "Flathub'da göster": Flathub bölümünde aynı arama.
    signal flathubRequested(string query)

    // Arama sonucundaki RPM paket sayısı; -1: henüz bilinmiyor (sayı gösterilmez).
    property int rpmSearchCount: -1

    readonly property bool searching: catalog ? catalog.searchText.length > 0 : false
    // Katalogda gerçekten uygulaması olan kaynaklar ("Ro-ASD, Fedora ve Flathub");
    // Flathub ekli değilse adı geçmez.
    readonly property var sourceNames: ({ roasd: "Ro-ASD", fedora: "Fedora", flathub: "Flathub" })
    readonly property string sourceSummary: {
        const counts = catalog ? catalog.sourceCounts : ({})
        const names = []
        for (const key of ["roasd", "fedora"])
            if ((counts[key] || 0) > 0)
                names.push(sourceNames[key])
        if (names.length <= 1)
            return names.join("")
        return names.slice(0, -1).join(", ") + " ve " + names[names.length - 1]
    }
    // "Ro-ASD'de", "Fedora'da", "Flathub'da"
    function sourceLocative(key) {
        return key === "roasd" ? "Ro-ASD'de" : key === "fedora" ? "Fedora'da" : "Flathub'da"
    }
    readonly property string category: catalog ? catalog.category : ""
    readonly property bool overview: category.length === 0 && !searching
    // Flathub ayrı bölüm (kullanıcı kararı 2026-12-18: öncelik RPM'de, Flathub ikinci kaynak).
    readonly property bool flathubSection: catalog ? catalog.flathubSection : false
    readonly property bool empty: !catalog || catalog.totalCount === 0

    readonly property int gap: RoTokens.spaceMd
    readonly property int sideMargin: width < 640 ? RoTokens.spaceLg : RoTokens.spaceXl
    readonly property int tileHeight: Math.round(Kirigami.Units.gridUnit * 5.5)
    readonly property int tileMinWidth: Math.round(Kirigami.Units.gridUnit * 15)
    readonly property color secondaryText: Kirigami.ColorUtils.linearInterpolation(
        Kirigami.Theme.backgroundColor, Kirigami.Theme.textColor, RoMix.mixSecondaryText)
    readonly property color cardColor: Kirigami.ColorUtils.linearInterpolation(
        Kirigami.Theme.backgroundColor, Kirigami.Theme.textColor, RoTokens.opacityMixCard)

    // Hazır seçkiler: uygulama kimlikleri (Flathub/AppStream); katalogda bulunanlar gösterilir.
    readonly property var picks: [
        { title: "Oyuncular için", ids: [
            "com.valvesoftware.Steam", "net.lutris.Lutris", "com.heroicgameslauncher.hgl",
            "org.prismlauncher.PrismLauncher", "net.davidotek.pupgui2", "com.usebottles.bottles",
            "org.libretro.RetroArch", "net.pcsx2.PCSX2", "org.DolphinEmu.dolphin-emu",
            "info.cemu.Cemu", "net.supertuxkart.SuperTuxKart", "org.openttd.OpenTTD"] },
        { title: "Geliştirici araç kutusu", ids: [
            "com.visualstudio.code", "dev.zed.Zed", "org.gnome.Builder",
            "com.jetbrains.IntelliJ-IDEA-Community", "io.podman_desktop.PodmanDesktop",
            "io.dbeaver.DBeaverCommunity", "rest.insomnia.Insomnia", "com.getpostman.Postman",
            "org.kde.kate", "io.github.shiftey.Desktop", "re.sonny.Workbench", "com.vscodium.codium"] },
        { title: "Yaratıcılar için", ids: [
            "org.gimp.GIMP", "org.inkscape.Inkscape", "org.kde.krita", "org.blender.Blender",
            "com.obsproject.Studio", "org.kde.kdenlive", "org.audacityteam.Audacity",
            "net.scribus.Scribus", "com.github.PintaProject.Pinta", "org.shotcut.Shotcut",
            "fr.handbrake.ghb"] }
    ]

    // Şeritler katalog yeniden kurulduğunda (catalogChanged) tazelenir.
    readonly property var pickLists: {
        const rev = catalog ? catalog.totalCount : 0
        const out = []
        for (let i = 0; i < picks.length; ++i)
            out.push(catalog && rev >= 0 ? catalog.byIds(picks[i].ids) : [])
        return out
    }
    readonly property var roPicks: catalog && catalog.totalCount >= 0 ? catalog.roAsdFeatured(8) : []
    readonly property var recentList: catalog && catalog.totalCount >= 0 ? catalog.recent(16) : []
    readonly property var subList: catalog && category.length > 0 && catalog.totalCount >= 0
                                   && flathubSection === catalog.flathubSection
                                   ? catalog.subcategories(category, 10) : []
    readonly property var categoryInfo: {
        const list = catalog ? catalog.categoryList : []
        for (let i = 0; i < list.length; ++i)
            if (list[i].key === category)
                return list[i]
        return null
    }

    GridView {
        id: grid
        anchors.fill: parent
        // İçerik kenar boşlukları görünüm içi pay olarak verilir; kaydırma çubuğu pencere kenarında kalır.
        // Hücre başına bırakılan boşluk sağda da kalacağından sağ paydan düşülür.
        leftMargin: page.sideMargin
        rightMargin: page.sideMargin - page.gap
        clip: true
        model: page.catalog
        boundsBehavior: Flickable.StopAtBounds
        cacheBuffer: page.tileHeight * 4
        reuseItems: true
        QQC2.ScrollBar.vertical: QQC2.ScrollBar {}

        // Başlık boyu katalog yüklendikçe değişir; kullanıcı kaydırmadıysa görünüm başta kalır.
        property bool userScrolled: false
        onMovementStarted: userScrolled = true
        function resetScroll() {
            userScrolled = false
            Qt.callLater(positionViewAtBeginning)
        }
        Connections {
            target: page.catalog
            function onCategoryChanged() { grid.resetScroll() }
            function onSearchTextChanged() { grid.resetScroll() }
        }

        readonly property real usableWidth: width - leftMargin - rightMargin
        readonly property int columns: Math.max(1, Math.floor((usableWidth + page.gap) / (page.tileMinWidth + page.gap)))
        cellWidth: Math.floor(usableWidth / columns)
        cellHeight: page.tileHeight + page.gap

        header: Item {
            width: grid.usableWidth - page.gap
            height: headerColumn.implicitHeight + RoTokens.spaceLg
            onHeightChanged: if (!grid.userScrolled) Qt.callLater(grid.positionViewAtBeginning)

            ColumnLayout {
                id: headerColumn
                width: parent.width
                spacing: RoTokens.spaceXl

                // Üst boşluk.
                Item { Layout.preferredHeight: RoTokens.spaceXs }

                // Ro-ASD kataloğu alınamadıysa diğer kaynaklar yine de çalışır.
                Kirigami.InlineMessage {
                    Layout.fillWidth: true
                    visible: page.roCatalog && page.roCatalog.error.length > 0 && !page.empty
                    type: Kirigami.MessageType.Warning
                    text: "Ro-ASD kataloğu şu an alınamadı: " + (page.roCatalog ? page.roCatalog.error : "")
                    actions: [
                        Kirigami.Action {
                            text: "Yeniden dene"
                            onTriggered: page.reloadRequested()
                        }
                    ]
                }

                // Hiç kayıt yok: yükleniyor ya da hata.
                Rectangle {
                    Layout.fillWidth: true
                    visible: page.empty
                    implicitHeight: emptyColumn.implicitHeight + RoTokens.spaceXl * 2
                    radius: RoTokens.radiusLg
                    color: page.cardColor
                    ColumnLayout {
                        id: emptyColumn
                        anchors.centerIn: parent
                        width: Math.min(parent.width - RoTokens.spaceXl * 2, Kirigami.Units.gridUnit * 28)
                        spacing: RoTokens.spaceMd
                        readonly property bool busy: (page.roCatalog && page.roCatalog.loading) || page.fedoraLoading
                        QQC2.BusyIndicator {
                            Layout.alignment: Qt.AlignHCenter
                            running: emptyColumn.busy
                            visible: emptyColumn.busy
                        }
                        Kirigami.Icon {
                            Layout.alignment: Qt.AlignHCenter
                            visible: !emptyColumn.busy
                            source: "dialog-warning"
                            Layout.preferredWidth: Kirigami.Units.iconSizes.large
                            Layout.preferredHeight: Kirigami.Units.iconSizes.large
                        }
                        Kirigami.Heading {
                            Layout.fillWidth: true
                            level: 3
                            horizontalAlignment: Text.AlignHCenter
                            text: emptyColumn.busy ? "Katalog yükleniyor…" : "Katalog şu an boş"
                        }
                        QQC2.Label {
                            Layout.fillWidth: true
                            horizontalAlignment: Text.AlignHCenter
                            wrapMode: Text.WordWrap
                            color: page.secondaryText
                            text: emptyColumn.busy
                                  ? "Uygulama kaynakları okunuyor."
                                  : (page.roCatalog && page.roCatalog.error.length > 0
                                     ? "Ro-ASD kataloğu alınamadı: " + page.roCatalog.error
                                     : "Henüz gösterilecek uygulama yok. Bağlantını kontrol edip yeniden dene.")
                        }
                        QQC2.Button {
                            Layout.alignment: Qt.AlignHCenter
                            visible: !emptyColumn.busy
                            text: "Yeniden dene"
                            icon.name: "view-refresh"
                            onClicked: page.reloadRequested()
                        }
                    }
                }

                // Başlık (genel bakış ve arama).
                ColumnLayout {
                    Layout.fillWidth: true
                    visible: !page.empty && (page.overview || page.searching)
                    spacing: RoTokens.spaceXs
                    Kirigami.Heading {
                        level: 1
                        text: page.flathubSection ? "Flathub" : page.searching ? "Arama" : "Keşfet"
                    }
                    QQC2.Label {
                        Layout.fillWidth: true
                        color: page.secondaryText
                        elide: Text.ElideRight
                        text: page.flathubSection
                              ? (page.searching
                                 ? "“" + page.catalog.searchText + "” için Flathub'da"
                                 : "Flathub'dan " + page.catalog.flathubCount.toLocaleString(Qt.locale("tr_TR"), "f", 0)
                                   + " uygulama · tüm kullanıcılar için kurulur")
                              : page.searching
                              ? "“" + page.catalog.searchText + "” için "
                                + (page.catalog.sourceFilter.length > 0
                                   ? "yalnız " + page.sourceLocative(page.catalog.sourceFilter)
                                   : page.sourceSummary + " kaynaklarında")
                              : page.sourceSummary + " kaynaklarından "
                                + page.catalog.mainCount.toLocaleString(Qt.locale("tr_TR"), "f", 0) + " uygulama"
                    }
                }

                // Katalogda olmayan paketler: AppStream kaydı bulunmayan RPM'ler (komut satırı
                // araçları, kütüphaneler) yalnız buradan aranır ve kurulur.
                CardFrame {
                    id: allPackages
                    Layout.fillWidth: true
                    visible: !page.empty && page.searching && !page.flathubSection
                             && page.catalog.searchText.length >= 2
                    implicitHeight: allPackagesRow.implicitHeight + padding * 2
                    RowLayout {
                        id: allPackagesRow
                        anchors.fill: parent
                        spacing: RoTokens.spaceMd
                        Kirigami.Icon {
                            source: "package-x-generic"
                            Layout.preferredWidth: Kirigami.Units.iconSizes.medium
                            Layout.preferredHeight: Kirigami.Units.iconSizes.medium
                        }
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 0
                            QQC2.Label {
                                Layout.fillWidth: true
                                font.bold: true
                                wrapMode: Text.WordWrap
                                text: "Uygulama olmayan paketleri de ara"
                            }
                            QQC2.Label {
                                Layout.fillWidth: true
                                color: page.secondaryText
                                wrapMode: Text.WordWrap
                                text: "Komut satırı araçları ve kütüphaneler gibi uygulama kaydı olmayan "
                                      + "Fedora paketleri, depo ve mimari süzgeciyle."
                            }
                        }
                        QQC2.Button {
                            text: page.rpmSearchCount >= 0
                                  ? "Tüm paketlerde ara (" + page.rpmSearchCount.toLocaleString(Qt.locale("tr_TR"), "f", 0) + " RPM)"
                                  : "Tüm paketlerde ara"
                            icon.name: "edit-find"
                            Accessible.name: text
                            onClicked: page.allPackagesRequested(page.catalog.searchText)
                        }
                    }
                }

                // Ana katalogda ararken yalnız Flathub'da bulunan sonuçlar ayrı gösterilir:
                // RPM sonuçları önde, Flathub kendi bölümünde.
                CardFrame {
                    id: flathubMatches
                    Layout.fillWidth: true
                    visible: !page.empty && page.searching && !page.flathubSection
                             && page.catalog.flathubMatchCount > 0
                    implicitHeight: flathubMatchesRow.implicitHeight + padding * 2
                    RowLayout {
                        id: flathubMatchesRow
                        anchors.fill: parent
                        spacing: RoTokens.spaceMd
                        Kirigami.Icon {
                            source: "application-vnd.flatpak"
                            Layout.preferredWidth: Kirigami.Units.iconSizes.medium
                            Layout.preferredHeight: Kirigami.Units.iconSizes.medium
                        }
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 0
                            QQC2.Label {
                                Layout.fillWidth: true
                                font.bold: true
                                wrapMode: Text.WordWrap
                                text: "Flathub'da " + page.catalog.flathubMatchCount.toLocaleString(Qt.locale("tr_TR"), "f", 0)
                                      + " uygulama daha"
                            }
                            QQC2.Label {
                                Layout.fillWidth: true
                                color: page.secondaryText
                                wrapMode: Text.WordWrap
                                text: "Ro-ASD ve Fedora depolarında olmayan Flatpak uygulamaları."
                            }
                        }
                        QQC2.Button {
                            text: "Flathub'da göster"
                            icon.name: "go-next"
                            Accessible.name: text
                            onClicked: page.flathubRequested(page.catalog.searchText)
                        }
                    }
                }

                // Kategori kutuları.
                ColumnLayout {
                    Layout.fillWidth: true
                    visible: !page.empty && page.overview
                    spacing: RoTokens.spaceMd
                    Kirigami.Heading { level: 2; text: "Kategoriler" }
                    GridLayout {
                        Layout.fillWidth: true
                        columns: Math.max(1, Math.min(4, Math.floor((width + page.gap) / (Kirigami.Units.gridUnit * 13 + page.gap))))
                        columnSpacing: page.gap
                        rowSpacing: page.gap
                        Repeater {
                            model: page.catalog ? page.catalog.categoryList : []
                            delegate: QQC2.AbstractButton {
                                id: catTile
                                required property var modelData
                                // Örnek simgeler bölüme göre (ana katalog / Flathub) değişir.
                                readonly property var samples: {
                                    const section = page.flathubSection
                                    return page.catalog && page.catalog.totalCount >= 0
                                        ? page.catalog.sampleIcons(modelData.key, 4) : []
                                }
                                Layout.fillWidth: true
                                Layout.preferredWidth: 1
                                Layout.preferredHeight: Math.round(Kirigami.Units.gridUnit * 6.5)
                                hoverEnabled: true
                                Accessible.name: modelData.name + ", " + modelData.count + " uygulama"
                                onClicked: page.categoryRequested(modelData.key)

                                background: Rectangle {
                                    radius: RoTokens.radiusMd
                                    color: Kirigami.ColorUtils.linearInterpolation(
                                        Kirigami.Theme.backgroundColor, Kirigami.Theme.textColor,
                                        catTile.down ? RoTokens.opacityMixPressed
                                                     : (catTile.hovered || catTile.visualFocus
                                                        ? RoTokens.opacityHover : RoTokens.opacityMixCard))
                                    Behavior on color { ColorAnimation { duration: Kirigami.Units.shortDuration } }
                                    // Büyük, soluk kategori simgesi.
                                    // Kartın içinde kalır: köşeli kırpma yuvarlak köşeyi bozuyordu.
                                    Kirigami.Icon {
                                        anchors.right: parent.right
                                        anchors.verticalCenter: parent.verticalCenter
                                        anchors.rightMargin: RoTokens.spaceLg
                                        width: Math.round(parent.height * 0.62)
                                        height: width
                                        source: catTile.modelData.icon
                                        isMask: true
                                        color: Kirigami.Theme.textColor
                                        opacity: 0.1
                                    }
                                    Rectangle {
                                        anchors.fill: parent
                                        radius: parent.radius
                                        visible: catTile.visualFocus
                                        color: "transparent"
                                        border.width: 2
                                        border.color: Kirigami.Theme.focusColor
                                    }
                                }
                                contentItem: Item {
                                    Row {
                                        anchors.left: parent.left
                                        anchors.top: parent.top
                                        anchors.margins: RoTokens.spaceMd
                                        spacing: RoTokens.spaceSm
                                        Repeater {
                                            model: catTile.samples
                                            delegate: Image {
                                                required property string modelData
                                                width: Kirigami.Units.iconSizes.medium
                                                height: width
                                                source: modelData
                                                asynchronous: true
                                                fillMode: Image.PreserveAspectFit
                                                sourceSize.width: width * 2
                                                sourceSize.height: height * 2
                                            }
                                        }
                                    }
                                    Column {
                                        anchors.left: parent.left
                                        anchors.bottom: parent.bottom
                                        anchors.margins: RoTokens.spaceMd
                                        QQC2.Label {
                                            text: catTile.modelData.name
                                            font.bold: true
                                            font.pointSize: Kirigami.Theme.defaultFont.pointSize * 1.1
                                        }
                                        QQC2.Label {
                                            text: catTile.modelData.count.toLocaleString(Qt.locale("tr_TR"), "f", 0) + " uygulama"
                                            font: Kirigami.Theme.smallFont
                                            color: page.secondaryText
                                        }
                                    }
                                }
                            }
                        }
                    }
                }

                // Ro-ASD seçkisi.
                AppStrip {
                    Layout.fillWidth: true
                    visible: !page.empty && page.overview && !page.flathubSection && page.roPicks.length > 0
                    title: "Ro-ASD seçkisi"
                    apps: page.roPicks
                    onAppClicked: function(app) { page.appRequested(app) }
                }

                // Hazır seçkiler.
                Repeater {
                    model: page.picks
                    delegate: AppStrip {
                        required property var modelData
                        required property int index
                        Layout.fillWidth: true
                        visible: !page.empty && page.overview && !page.flathubSection
                                 && page.pickLists[index].length > 0
                        title: modelData.title
                        apps: page.pickLists[index]
                        onAppClicked: function(app) { page.appRequested(app) }
                    }
                }

                AppStrip {
                    Layout.fillWidth: true
                    visible: !page.empty && page.overview && !page.flathubSection && page.recentList.length > 0
                    title: "Son güncellenenler"
                    apps: page.recentList
                    onAppClicked: function(app) { page.appRequested(app) }
                }

                // Kategori başlık bandı.
                Rectangle {
                    Layout.fillWidth: true
                    visible: !page.empty && page.category.length > 0 && !page.searching
                    implicitHeight: heroColumn.implicitHeight + RoTokens.spaceXl * 2
                    radius: RoTokens.radiusLg
                    color: page.cardColor
                    Kirigami.Icon {
                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        anchors.rightMargin: RoTokens.spaceXl
                        width: Math.min(Kirigami.Units.iconSizes.huge * 2,
                                        Math.max(0, parent.height - RoTokens.spaceLg * 2))
                        height: width
                        source: page.categoryInfo ? page.categoryInfo.icon : ""
                        isMask: true
                        color: Kirigami.Theme.textColor
                        opacity: 0.08
                    }
                    ColumnLayout {
                        id: heroColumn
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.top: parent.top
                        anchors.margins: RoTokens.spaceXl
                        spacing: RoTokens.spaceMd
                        ColumnLayout {
                            spacing: RoTokens.spaceXs
                            Kirigami.Heading {
                                level: 1
                                text: page.categoryInfo ? page.categoryInfo.name : ""
                            }
                            QQC2.Label {
                                color: page.secondaryText
                                text: (page.categoryInfo ? page.categoryInfo.count.toLocaleString(Qt.locale("tr_TR"), "f", 0) : "0")
                                      + " uygulama · " + (page.flathubSection ? "Flathub" : page.sourceSummary)
                            }
                        }
                        Flow {
                            Layout.fillWidth: true
                            spacing: RoTokens.spaceSm
                            visible: page.subList.length > 0
                            Kirigami.Chip {
                                text: "Hepsi"
                                checkable: true
                                checked: page.catalog.subcategory.length === 0
                                closable: false
                                onToggled: page.catalog.subcategory = ""
                            }
                            Repeater {
                                model: page.subList
                                delegate: Kirigami.Chip {
                                    required property var modelData
                                    text: modelData.label + " · " + modelData.count
                                    checkable: true
                                    checked: page.catalog.subcategory === modelData.label
                                    closable: false
                                    onToggled: page.catalog.subcategory = checked ? modelData.label : ""
                                }
                            }
                        }
                    }
                }

                // "Tüm uygulamalar" başlığı + araç çubuğu.
                ColumnLayout {
                    Layout.fillWidth: true
                    visible: !page.empty
                    spacing: RoTokens.spaceMd

                    Kirigami.Heading {
                        visible: page.overview
                        level: 2
                        text: "Tüm uygulamalar"
                    }

                    Flow {
                        id: toolbar
                        Layout.fillWidth: true
                        spacing: RoTokens.spaceMd

                        // Kaynak segmenti.
                        Row {
                            spacing: RoTokens.spaceXs
                            Repeater {
                                // Flathub ayrı bölümdür (kenar çubuğu); burada yalnız RPM kaynakları.
                                model: page.flathubSection ? [] : [
                                    { key: "", label: "Tümü" },
                                    { key: "roasd", label: "Ro-ASD" },
                                    { key: "fedora", label: "Fedora" }
                                ]
                                // Seçili kaynak görünür olmalı (alt kategori çipleriyle aynı biçim):
                                // QQC2.Button'ın "highlighted" durumu Ro stilinde ayırt edilmiyordu ve
                                // seçili süzgeç aramada fark edilmeden kalıyordu.
                                delegate: Kirigami.Chip {
                                    required property var modelData
                                    visible: modelData.key === ""
                                             || (page.catalog.sourceCounts[modelData.key] || 0) > 0
                                    text: modelData.label
                                    checkable: true
                                    checked: page.catalog.sourceFilter === modelData.key
                                    closable: false
                                    onClicked: page.catalog.sourceFilter = modelData.key
                                    Accessible.name: "Kaynak: " + modelData.label
                                }
                            }
                        }
                        QQC2.CheckBox {
                            text: "Açık kaynak"
                            checked: page.catalog.openSourceOnly
                            onToggled: page.catalog.openSourceOnly = checked
                        }
                        QQC2.CheckBox {
                            text: "Kurulu olanları gizle"
                            checked: page.catalog.hideInstalled
                            onToggled: page.catalog.hideInstalled = checked
                        }
                        QQC2.Label {
                            height: sortBox.height
                            verticalAlignment: Text.AlignVCenter
                            color: page.secondaryText
                            text: page.catalog.count.toLocaleString(Qt.locale("tr_TR"), "f", 0) + " uygulama"
                        }
                        QQC2.ComboBox {
                            id: sortBox
                            visible: !page.searching
                            textRole: "text"
                            valueRole: "value"
                            model: [
                                { text: "Önerilen", value: "recommended" },
                                { text: "Son güncellenen", value: "recent" },
                                { text: "A–Z", value: "az" }
                            ]
                            currentIndex: Math.max(0, indexOfValue(page.catalog.sortMode))
                            onActivated: page.catalog.sortMode = currentValue
                            Accessible.name: "Sırala"
                        }
                    }
                }
            }
        }

        delegate: Item {
            id: cell
            required property int index
            required property string name
            required property string summary
            required property string iconUrl
            required property var sources
            required property bool installed
            width: grid.cellWidth
            height: grid.cellHeight

            AppTile {
                width: cell.width - page.gap
                height: page.tileHeight
                appName: cell.name
                summary: cell.summary
                iconUrl: cell.iconUrl
                sources: cell.sources
                installed: cell.installed
                onClicked: page.appRequested(page.catalog.get(cell.index))
            }
        }

        footer: Item {
            width: grid.usableWidth - page.gap
            height: Math.max(RoTokens.spaceXl, emptyNote.visible ? emptyNote.implicitHeight + RoTokens.spaceXl : 0)
            QQC2.Label {
                id: emptyNote
                anchors.horizontalCenter: parent.horizontalCenter
                visible: !page.empty && page.catalog.count === 0
                text: page.searching ? "Bu aramaya uyan uygulama yok; yukarıdan tüm paketlerde arayabilirsiniz."
                                     : "Bu filtrelere uyan uygulama yok."
                color: page.secondaryText
            }
        }
    }
}
