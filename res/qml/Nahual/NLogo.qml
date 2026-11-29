import QtQuick
import QtQuick.Shapes

/// NahualDeck mask (the same drawing as the Android icon), on a 26 x 26 grid.
Item {
    id: root

    property color color: "#2ee6c0"
    property real size: 120

    implicitHeight: size
    implicitWidth: size

    Shape {
        height: 26
        preferredRendererType: Shape.CurveRenderer
        scale: root.size / 26
        transformOrigin: Item.TopLeft
        width: 26

        ShapePath {
            capStyle: ShapePath.RoundCap
            fillColor: "transparent"
            joinStyle: ShapePath.RoundJoin
            strokeColor: root.color
            strokeWidth: 1.8

            PathSvg {
                path: "M3 3 L10 8 H16 L23 3 L21 15 L13 23 L5 15 Z M8 13 L11 14 M18 13 L15 14"
            }
        }
    }
}
