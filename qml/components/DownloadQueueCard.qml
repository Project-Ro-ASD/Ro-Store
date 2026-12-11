import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import RoStore 1.0

// Kenar çubuğunun altına yapışan indirme kartı. İş yokken gizlenir; tıklanınca
// Yüklemeler sayfasına gitmek için clicked() yayar.
//
// Veri kaynakları (gerçek API):
//  - PackageTransactionManager.activeTransaction: progress, downloadedBytes,
//    totalBytes, downloadSpeedBytesPerSecond (hız ve kalan süre TransferEstimator'da).
//  - FlatpakManager: busy, operationName, progressAvailable, operationProgress.
//    Flatpak tarafında bayt bilgisi yoktur; yalnız yüzde gösterilir.
QQC2.AbstractButton {
    id: card

    property var transactionManager: null
    property var flatpak: null
    // Yalnız QA önizlemesi (--qa-download-preview): gerçek işlem yapmadan kartı gösterir.
    property var previewTransaction: null
    property var previewQueue: []

    readonly property var tx: previewTransaction ? previewTransaction
                              : (transactionManager ? transactionManager.activeTransaction : null)
    readonly property bool packageActive: tx !== null
                                          && (previewTransaction !== null || transactionManager.busy)
    readonly property bool flatpakActive: !packageActive && flatpak !== null && flatpak.busy
    readonly property bool hasWork: packageActive || flatpakActive

    // Bu kartta gösterilen işin yüzdesi; -1 = bilinmiyor.
    readonly property int percent: {
        if (packageActive) {
            // Çözümleme / onay aşamasında yüzde henüz anlamlı değildir.
            if (tx.state === PackageTransaction.Resolving || tx.state === PackageTransaction.Ready
                    || tx.state === PackageTransaction.Queued)
                return -1
            return estimator.percent
        }
        if (flatpakActive)
            return flatpak.progressAvailable ? flatpak.operationProgress : -1
        return -1
    }

    // Paket adından katalog kaydı bulur (simge ve görünen ad için); yoksa null.
    property var catalog: null
    readonly property var txApp: packageActive && catalog && catalog.totalCount > 0
                                 ? catalog.byPackage(tx.packageName) : null
    readonly property string txIcon: txApp && txApp.iconUrl ? txApp.iconUrl : ""

    readonly property string title: packageActive ? (txApp && txApp.name ? txApp.name : tx.packageName)
                                   : flatpakActive ? (flatpak.operationName || "Flatpak işlemi")
                                   : ""

    readonly property string phaseText: {
        if (!packageActive)
            return flatpakActive ? (flatpak.operationStage || "Flatpak") : ""
        switch (tx.state) {
        case PackageTransaction.Resolving: return "Hazırlanıyor"
        case PackageTransaction.Ready: return "Onay bekliyor"
        case PackageTransaction.Downloading: return "İndiriliyor"
        case PackageTransaction.Running:
            return tx.operation === PackageTransaction.Remove ? "Kaldırılıyor" : "Uygulanıyor"
        }
        return "İşleniyor"
    }

    // Kuyruk: etkin işten sonra bekleyen ilk iş ve kalan sayısı.
    property string nextName: ""
    property int moreCount: 0

    function refreshQueue() {
        const model = transactionManager ? transactionManager.model : null
        const names = []
        if (previewTransaction) {
            for (let k = 0; k < previewQueue.length; ++k)
                names.push(previewQueue[k])
        } else if (model) {
            for (let i = 0; ; ++i) {
                const t = model.get(i)
                if (!t)
                    break
                if (t !== tx && t.state === PackageTransaction.Queued)
                    names.push(t.packageName)
            }
        }
        nextName = names.length > 0 ? names[0] : ""
        moreCount = Math.max(0, names.length - 1)
    }

    TransferEstimator {
        id: estimator
        transaction: card.packageActive ? card.tx : null
    }

    Connections {
        target: card.transactionManager ? card.transactionManager.model : null
        function onRowsInserted() { card.refreshQueue() }
        function onRowsRemoved() { card.refreshQueue() }
        function onModelReset() { card.refreshQueue() }
        function onDataChanged() { card.refreshQueue() }
    }
    Connections {
        target: card.transactionManager
        function onActiveTransactionChanged() { card.refreshQueue() }
        function onQueuedCountChanged() { card.refreshQueue() }
    }
    onPreviewQueueChanged: refreshQueue()
    Component.onCompleted: refreshQueue()

    visible: hasWork
    implicitHeight: visible ? content.implicitHeight + RoTokens.spaceMd * 2 : 0
    implicitWidth: 240
    padding: RoTokens.spaceMd
    hoverEnabled: true

    Accessible.role: Accessible.Button
    Accessible.name: title + " " + phaseText + (percent >= 0 ? ", yüzde " + percent : "")
                     + ". Yüklemeler sayfasını aç"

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

        // Klavye odağı: renk + kalınlık (rehber 03).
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

            // Simge etrafında halka.
            Item {
                Layout.preferredWidth: Kirigami.Units.gridUnit * 3.5
                Layout.preferredHeight: Kirigami.Units.gridUnit * 3.5
                ProgressRing {
                    anchors.fill: parent
                    value: card.percent >= 0 ? card.percent / 100 : 0
                    indeterminate: card.percent < 0
                }
                Kirigami.Icon {
                    anchors.centerIn: parent
                    width: Kirigami.Units.iconSizes.large
                    height: Kirigami.Units.iconSizes.large
                    source: card.txIcon.length > 0 ? card.txIcon
                          : card.flatpakActive ? "flatpak-discover" : "package-x-generic"
                    fallback: "package-x-generic"
                }
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 0
                QQC2.Label {
                    Layout.fillWidth: true
                    visible: card.percent >= 0
                    text: card.percent + "%"
                    font.pointSize: Kirigami.Theme.defaultFont.pointSize * 2
                    font.bold: true
                    color: card.fg
                    elide: Text.ElideRight
                }
                QQC2.Label {
                    Layout.fillWidth: true
                    text: card.percent >= 0 ? card.phaseText : (card.phaseText || "Çalışıyor")
                    font.pointSize: card.percent >= 0
                                    ? Kirigami.Theme.defaultFont.pointSize * 0.85
                                    : Kirigami.Theme.defaultFont.pointSize
                    font.bold: card.percent < 0
                    color: card.percent >= 0 ? card.secondary : card.fg
                    elide: Text.ElideRight
                }
            }
        }

        QQC2.Label {
            Layout.fillWidth: true
            text: card.title
            font.pointSize: Kirigami.Theme.defaultFont.pointSize * 0.9
            font.bold: true
            color: card.fg
            elide: Text.ElideRight
        }

        // Hız ve kalan süre: yalnız toplam bayt biliniyorsa.
        RowLayout {
            Layout.fillWidth: true
            visible: card.packageActive && estimator.hasBytes
                     && card.tx.state === PackageTransaction.Downloading
            spacing: RoTokens.spaceSm
            QQC2.Label {
                text: estimator.speedText.length > 0 ? estimator.speedText : "—"
                font.pointSize: Kirigami.Theme.defaultFont.pointSize * 0.9
                font.bold: true
                color: card.fg
            }
            Item { Layout.fillWidth: true }
            QQC2.Label {
                text: (estimator.etaSeconds >= 0 ? "kalan " : "") + estimator.etaText
                font.pointSize: Kirigami.Theme.defaultFont.pointSize * 0.9
                font.bold: true
                color: card.fg
            }
        }

        QQC2.Label {
            Layout.fillWidth: true
            visible: card.packageActive && estimator.hasBytes
                     && card.tx.state === PackageTransaction.Downloading
            text: estimator.sizeText
            font.pointSize: Kirigami.Theme.defaultFont.pointSize * 0.8
            color: card.secondary
            elide: Text.ElideRight
        }

        // Sıradaki iş.
        Rectangle {
            Layout.fillWidth: true
            implicitHeight: nextRow.implicitHeight + RoTokens.spaceSm * 2
            radius: RoTokens.radiusSm
            color: card.bg

            RowLayout {
                id: nextRow
                anchors.fill: parent
                anchors.margins: RoTokens.spaceSm
                spacing: RoTokens.spaceXs

                QQC2.Label {
                    visible: card.nextName.length > 0
                    text: "Sıradaki:"
                    font.pointSize: Kirigami.Theme.defaultFont.pointSize * 0.85
                    color: card.secondary
                }
                QQC2.Label {
                    Layout.fillWidth: true
                    text: card.nextName.length > 0 ? card.nextName : "Kuyrukta başka iş yok"
                    font.pointSize: Kirigami.Theme.defaultFont.pointSize * 0.85
                    font.bold: card.nextName.length > 0
                    color: card.nextName.length > 0 ? card.fg : card.secondary
                    elide: Text.ElideRight
                }
                // Kalan iş sayısı rozeti.
                Rectangle {
                    visible: card.moreCount > 0
                    implicitWidth: moreLabel.implicitWidth + RoTokens.spaceSm
                    implicitHeight: moreLabel.implicitHeight
                    radius: RoTokens.radiusXs
                    color: Kirigami.Theme.highlightColor
                    QQC2.Label {
                        id: moreLabel
                        anchors.centerIn: parent
                        text: "+" + card.moreCount
                        font.pointSize: Kirigami.Theme.defaultFont.pointSize * 0.8
                        font.bold: true
                        color: Kirigami.Theme.highlightedTextColor
                    }
                }
            }
        }
    }
}
