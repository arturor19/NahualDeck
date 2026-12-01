import Mixxx 1.0 as Mixxx
import Mixxx.Controls 1.0 as MixxxControls
import QtQuick

/// Fader that only moves by dragging (a tap never makes it jump). With `resetOnDoubleTap`
/// two quick taps send it back to its default (center for tempo and crossfader).
MixxxControls.Slider {
    id: root

    required property string group
    required property string key
    property color accent: "#6a9fd8"
    property real handleLength: 34
    property bool fill: false // colored bar from the bottom up to the handle
    property bool centerMark: false
    property real handleWidth: 38
    property bool resetOnDoubleTap: false
    // only a finger that starts on the handle takes the fader: one that lands beside the
    // line, aiming at a knob next to it, leaves the level alone
    property bool handleOnly: false
    // how far around the handle still counts as the handle
    property real grabMargin: 6

    bottomPadding: vertical ? handleLength / 2 : 0
    leftPadding: horizontal ? handleLength / 2 : 0
    rightPadding: horizontal ? handleLength / 2 : 0
    topPadding: vertical ? handleLength / 2 : 0
    value: control.parameter
    wheelEnabled: false
    dragStartsAt: handleOnly ? point => root.onHandle(point) : null

    // whether `point` is on the handle, or just above or below it
    function onHandle(point) {
        const along = root.vertical ? point.y : point.x;
        const across = root.vertical ? point.x : point.y;
        const start = root.visualPosition * (root.vertical ? root.availableHeight : root.availableWidth);
        const side = root.vertical ? root.width : root.height;
        const breadth = root.vertical ? Math.min(root.width, root.handleWidth) : Math.min(root.height - 4, 32);
        return along >= start - root.grabMargin && along <= start + root.handleLength + root.grabMargin && Math.abs(across - side / 2) <= breadth / 2;
    }

    background: Item {
        anchors.fill: parent

        Rectangle {
            color: "#2b333d"
            height: root.vertical ? parent.height : 6
            radius: 3
            width: root.vertical ? 6 : parent.width
            x: root.vertical ? (parent.width - width) / 2 : 0
            y: root.vertical ? 0 : (parent.height - height) / 2
        }
        Rectangle {
            color: root.accent
            height: parent.height - y
            radius: 3
            visible: root.fill && root.vertical
            width: 6
            x: (parent.width - width) / 2
            y: root.topPadding + root.visualPosition * root.availableHeight
        }
        Rectangle {
            color: "#aab4bf"
            height: root.vertical ? 1 : 18
            visible: root.centerMark
            width: root.vertical ? 24 : 1
            x: (parent.width - width) / 2
            y: (parent.height - height) / 2
        }
    }
    handle: Item {
        anchors.fill: parent

        Rectangle {
            border.color: root.accent
            border.width: 2
            color: "#222831"
            height: root.vertical ? root.handleLength : Math.min(parent.height - 4, 32)
            radius: 8
            width: root.vertical ? Math.min(parent.width, root.handleWidth) : root.handleLength
            x: root.vertical ? (parent.width - width) / 2 : root.visualPosition * root.availableWidth
            y: root.vertical ? root.visualPosition * root.availableHeight : (parent.height - height) / 2

            Rectangle {
                anchors.centerIn: parent
                color: "#f2f5f7"
                height: root.vertical ? 2 : parent.height - 12
                width: root.vertical ? parent.width - 16 : 2
            }
        }
    }

    onMoved: value => control.parameter = value

    Mixxx.ControlProxy {
        id: control

        group: root.group
        key: root.key
    }
    TapHandler {
        enabled: root.resetOnDoubleTap

        onDoubleTapped: control.reset()
    }
}
