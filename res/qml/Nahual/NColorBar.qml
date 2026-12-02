import QtQuick

/// A bar to choose one number between 0 and 1 by dragging a finger along it: a rainbow
/// for the hue, or the colours the other two values give for the rest. `stops` are
/// the colours from the start to the end of the bar.
Item {
    id: root

    property var stops: []
    property real value: 0
    property color handleColor: "#f2f5f7"

    signal moved(real value)

    function setFrom(x) {
        root.moved(Math.max(0, Math.min(1, x / Math.max(1, root.width))));
    }

    Rectangle {
        anchors.fill: parent
        border.color: "#333c47"
        border.width: 1
        radius: height / 2

        gradient: Gradient {
            orientation: Gradient.Horizontal
            stops: root.stops.map((c, i) => stopComponent.createObject(null, {
                        "position": root.stops.length > 1 ? i / (root.stops.length - 1) : 0,
                        "color": c
                    }))
        }
    }
    Component {
        id: stopComponent

        GradientStop {
        }
    }
    Rectangle {
        anchors.verticalCenter: parent.verticalCenter
        border.color: root.handleColor
        border.width: 3
        color: "transparent"
        height: parent.height + 6
        radius: height / 2
        width: height
        x: root.value * (root.width - width)
    }
    MouseArea {
        anchors.fill: parent
        anchors.margins: -6
        preventStealing: true

        onPositionChanged: mouse => root.setFrom(mouse.x - 6)
        onPressed: mouse => root.setFrom(mouse.x - 6)
    }
}
