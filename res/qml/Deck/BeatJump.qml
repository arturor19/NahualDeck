import Mixxx 1.0 as Mixxx
import QtQuick
import QtQuick.Layouts
import "../Theme"

/// Beat Jump panel: the 8 jumps laid out like the 8 pads of the controller's BEAT JUMP mode
/// (-1 +1 -2 +2 / -4 +4 -8 +8). The jump that was just made flashes.
Rectangle {
    id: root

    required property string group
    readonly property int deckNumber: {
        const m = /Channel(\d)/.exec(group);
        return m ? parseInt(m[1]) : 1;
    }
    readonly property color accent: ["#3d8bff", "#ff8a3d", "#3fd68f", "#c07bff"][deckNumber - 1]
    // pad order of the controller: jump size and direction
    readonly property var jumps: [
        {"size": 1, "forward": false},
        {"size": 1, "forward": true},
        {"size": 2, "forward": false},
        {"size": 2, "forward": true},
        {"size": 4, "forward": false},
        {"size": 4, "forward": true},
        {"size": 8, "forward": false},
        {"size": 8, "forward": true}
    ]

    color: Theme.deckBeatjumpBackgroundColor

    Mixxx.ControlProxy {
        id: trackLoadedControl

        group: root.group
        key: "track_loaded"
    }
    // pad pressed on the controller (1..8): created by FxPicker.qml
    Mixxx.ControlProxy {
        id: flashProxy

        group: "[Skin]"
        key: "beatjump_flash_" + root.deckNumber

        onValueChanged: value => {
            if (value >= 1 && value <= 8)
                chips.itemAt(value - 1).flash();
        }
    }
    GridLayout {
        anchors.fill: parent
        anchors.margins: 6
        columnSpacing: 4
        columns: 4
        rowSpacing: 4

        Repeater {
            id: chips

            model: root.jumps.length

            Rectangle {
                id: chip

                required property int index
                readonly property var jump: root.jumps[index]

                function flash() {
                    flashAnimation.restart();
                }

                Layout.fillHeight: true
                Layout.fillWidth: true
                Layout.preferredHeight: 1
                Layout.preferredWidth: 1
                border.color: jump.forward ? root.accent : "#6b6b78"
                border.width: 1
                color: "#26262c"
                opacity: trackLoadedControl.value > 0 ? (tapArea.pressed ? 0.7 : 1) : 0.45
                radius: 8

                Mixxx.ControlProxy {
                    id: jumpProxy

                    group: root.group
                    key: `beatjump_${chip.jump.size}_${chip.jump.forward ? "forward" : "backward"}`
                }
                // bright overlay that fades out
                Rectangle {
                    id: flashLayer

                    anchors.fill: parent
                    color: root.accent
                    opacity: 0
                    radius: parent.radius
                }
                SequentialAnimation {
                    id: flashAnimation

                    PropertyAction {
                        property: "opacity"
                        target: flashLayer
                        value: 1
                    }
                    NumberAnimation {
                        duration: 380
                        easing.type: Easing.OutQuad
                        property: "opacity"
                        target: flashLayer
                        to: 0
                    }
                }
                Text {
                    anchors.centerIn: parent
                    color: flashLayer.opacity > 0.5 ? "#101014" : "white"
                    font.bold: true
                    font.family: Theme.fontFamily
                    font.pixelSize: 16
                    text: (chip.jump.forward ? "+" : "−") + chip.jump.size
                }
                MouseArea {
                    id: tapArea

                    anchors.fill: parent
                    enabled: trackLoadedControl.value > 0
                    preventStealing: true

                    onPressed: {
                        jumpProxy.trigger();
                        chip.flash();
                    }
                }
            }
        }
    }
}
