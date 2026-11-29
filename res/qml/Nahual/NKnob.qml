import "../Theme"
import Mixxx 1.0 as Mixxx
import Mixxx.Controls 1.0 as MixxxControls
import QtQuick

/// Mixer knob with its name (or equalizer band letter) inside. Double tap returns it to the middle.
MixxxControls.Knob {
    id: root

    required property string group
    required property string key
    required property string letter
    property color accent: "#6a9fd8"

    angle: 130
    height: 44
    value: control.parameter
    width: 44

    background: Rectangle {
        anchors.fill: parent
        border.color: root.accent
        border.width: 2
        color: "#161b21"
        radius: width / 2

        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.verticalCenter: parent.verticalCenter
            anchors.verticalCenterOffset: 6
            color: "#f2f5f7"
            font.bold: true
            font.family: Theme.fontFamily
            font.pixelSize: root.letter.length > 2 ? 9 : 11
            text: root.letter
        }
    }
    foreground: Rectangle {
        color: "#f2f5f7"
        height: 9
        radius: 1.5
        width: 3
        x: (root.width - width) / 2
        y: 3
    }

    onTurned: value => control.parameter = value

    Mixxx.ControlProxy {
        id: control

        group: root.group
        key: root.key
    }
    TapHandler {
        onDoubleTapped: control.reset()
    }
}
