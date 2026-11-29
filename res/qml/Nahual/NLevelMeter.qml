import Mixxx 1.0 as Mixxx
import QtQuick

/// Level of a deck, measured after its gain, equalizer and FX knob but before its volume
/// fader: two songs can be matched while one of them is still faded out. The lamp on top
/// turns red when the deck clips.
Item {
    id: root

    required property string group
    property color accent: "#6a9fd8"
    property color clipColor: "#ff4d57"
    readonly property bool clipping: peakControl.value > 0

    Mixxx.ControlProxy {
        id: levelControl

        group: root.group
        key: "vu_meter"
    }
    Mixxx.ControlProxy {
        id: peakControl

        group: root.group
        key: "peak_indicator"
    }
    Rectangle {
        id: lamp

        color: root.clipping ? root.clipColor : "#3a2327"
        height: 9
        radius: 2
        width: parent.width
    }
    Rectangle {
        id: track

        anchors.bottom: parent.bottom
        anchors.top: lamp.bottom
        anchors.topMargin: 3
        color: "#222831"
        radius: 2
        width: parent.width

        Rectangle {
            anchors.bottom: parent.bottom
            color: root.accent
            height: Math.round(Math.max(0, Math.min(levelControl.value, 1)) * parent.height)
            radius: 2
            width: parent.width
        }
        // marks to compare the two meters against
        Repeater {
            model: 3

            Rectangle {
                required property int index

                color: "#0b0d10"
                height: 1
                width: track.width
                y: Math.round(track.height * (index + 1) / 4)
            }
        }
    }
}
