import QtQuick
import QtQuick.Shapes
import org.kde.kirigami as Kirigami
import RoStore 1.0

// Halka ilerleme göstergesi (Ro-Store imzası: simge etrafında halka).
// Renkler Kirigami rollerinden gelir: dolu yay vurgu rengi, iz metin renginin %15'i.
// "indeterminate" iken yüzde bilinmediği için dönen kısa bir yay çizilir.
Item {
    id: ring

    // 0..1 arası ilerleme.
    property real value: 0
    property bool indeterminate: false
    property real lineWidth: Math.round(Kirigami.Units.gridUnit * RoMix.ringLineRatio)
    property real spin: 0

    implicitWidth: Kirigami.Units.gridUnit * 3.5
    implicitHeight: Kirigami.Units.gridUnit * 3.5

    readonly property real radius: Math.max(0, (Math.min(width, height) - lineWidth) / 2)

    Behavior on value {
        NumberAnimation { duration: Kirigami.Units.shortDuration; easing.type: Easing.Linear }
    }

    NumberAnimation on spin {
        running: ring.indeterminate && ring.visible
        from: 0
        to: 360
        loops: Animation.Infinite
        duration: Kirigami.Units.longDuration * 4
    }

    Shape {
        id: shape
        anchors.fill: parent
        antialiasing: true

        // İz (tam daire).
        ShapePath {
            strokeColor: Qt.alpha(Kirigami.Theme.textColor, RoMix.ringTrackAlpha)
            strokeWidth: ring.lineWidth
            fillColor: "transparent"
            PathAngleArc {
                centerX: ring.width / 2
                centerY: ring.height / 2
                radiusX: ring.radius
                radiusY: ring.radius
                startAngle: 0
                sweepAngle: 360
            }
        }

        // İlerleme yayı: üstten (-90 derece) saat yönünde.
        ShapePath {
            strokeColor: Kirigami.Theme.highlightColor
            strokeWidth: ring.lineWidth
            fillColor: "transparent"
            capStyle: ShapePath.RoundCap
            PathAngleArc {
                centerX: ring.width / 2
                centerY: ring.height / 2
                radiusX: ring.radius
                radiusY: ring.radius
                startAngle: -90
                sweepAngle: ring.indeterminate ? 90
                                               : 360 * Math.max(0, Math.min(1, ring.value))
            }
        }

        // Belirli ilerlemede dönüş uygulanmaz; yalnız belirsiz kipte yay döner.
        rotation: ring.indeterminate ? ring.spin : 0
    }
}
