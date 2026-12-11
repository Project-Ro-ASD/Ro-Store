import QtQuick
import QtQuick.Controls as QQC2
import org.kde.kirigami as Kirigami
import RoStore 1.0

// Kaynak seçici: uygulama birden çok kaynakta (Ro-ASD / Fedora / Flathub) varsa
// hangisinden kurulacağını seçtirir. Tek kaynakta görünmez. Hazır QQC2.TabBar kullanır;
// masaüstü stili boş TabBar'da uyarı verdiği için yalnız birden çok kaynak varken oluşturulur.
Loader {
    id: picker

    property var sources: []
    property string current: ""
    readonly property var labels: ({ roasd: "Ro-ASD", fedora: "Fedora", flathub: "Flathub" })

    signal picked(string source)

    active: !!sources && sources.length > 1
    visible: active

    sourceComponent: QQC2.TabBar {
        currentIndex: {
            const list = picker.sources || []
            const i = list.indexOf(picker.current)
            return i < 0 ? 0 : i
        }

        QQC2.TabButton {
            text: picker.labels[picker.sources[0]] || picker.sources[0]
            width: implicitWidth
            onClicked: picker.picked(picker.sources[0])
        }
        Repeater {
            model: picker.sources.slice(1)
            delegate: QQC2.TabButton {
                required property string modelData
                text: picker.labels[modelData] || modelData
                width: implicitWidth
                onClicked: picker.picked(modelData)
            }
        }
    }
}
