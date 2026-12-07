import "../Theme"
import "EqCut.mjs" as EqCut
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
    // an equalizer band: with `shifted`, a tap cuts it or brings it back
    property bool cuttable: false
    property bool shifted: false
    // a plain tap emits `opened` (the big equalizer)
    property bool openable: false
    readonly property bool cut: cuttable && EqCut.isCut(control)

    signal opened

    angle: 130
    height: 44
    value: control.parameter
    width: 44

    // bigger letter for bigger knobs
    property real fontScale: 1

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
            font.pixelSize: Math.round((root.letter.length > 2 ? 9 : 11) * root.fontScale)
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
    // a double tap resets: a single one is only acted on once no second one came
    Timer {
        id: openTimer

        interval: 300

        onTriggered: root.opened()
    }
    TapHandler {
        onDoubleTapped: {
            if (root.cuttable && root.shifted)
                return; // two quick taps: cut and back
            openTimer.stop();
            control.reset();
        }
        onTapped: {
            if (root.cuttable && root.shifted)
                EqCut.toggle(control);
            else if (root.openable)
                openTimer.restart();
        }
    }
}
