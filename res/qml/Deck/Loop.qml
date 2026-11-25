import ".." as Skin
import Mixxx 1.0 as Mixxx
import QtQuick
import QtQuick.Layouts
import "../Theme"

/// Loop panel: IN / OUT / RECALL and the 8 beatloop sizes laid out like the 8 pads of the
/// controller's BEAT LOOP mode. The size whose loop is running is lit.
Rectangle {
    id: root

    property color buttonColor: trackLoadedControl.value > 0 ? Theme.buttonActiveColor : Theme.buttonDisableColor
    required property string group
    readonly property color accent: {
        const m = /Channel(\d)/.exec(group);
        const n = m ? parseInt(m[1]) : 1;
        return ["#3d8bff", "#ff8a3d", "#3fd68f", "#c07bff"][n - 1];
    }
    readonly property var sizes: [0.25, 0.5, 1, 2, 4, 8, 16, 32]
    readonly property var sizeLabels: ["1/4", "1/2", "1", "2", "4", "8", "16", "32"]

    color: Theme.deckLoopBackgroundColor

    Mixxx.ControlProxy {
        id: trackLoadedControl

        group: root.group
        key: "track_loaded"
    }
    Mixxx.ControlProxy {
        id: loopEnabled

        group: root.group
        key: "loop_enabled"
    }
    Mixxx.ControlProxy {
        id: beatloopSize

        group: root.group
        key: "beatloop_size"
    }
    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 6
        spacing: 6

        RowLayout {
            Layout.fillWidth: true
            spacing: 4

            Skin.ControlButton {
                Layout.fillWidth: true
                Layout.minimumWidth: 28
                activeColor: root.buttonColor
                group: root.group
                implicitHeight: 30
                key: "loop_in"
                normalColor: root.buttonColor
                text: "In"
            }
            Skin.ControlButton {
                Layout.fillWidth: true
                Layout.minimumWidth: 28
                activeColor: root.buttonColor
                group: root.group
                implicitHeight: 30
                key: "loop_out"
                normalColor: root.buttonColor
                text: "Out"
            }
            Skin.ControlButton {
                Layout.fillWidth: true
                Layout.minimumWidth: 40
                activeColor: root.buttonColor
                group: root.group
                implicitHeight: 30
                key: loopEnabled.value ? "loop_enabled" : "reloop_toggle"
                normalColor: root.buttonColor
                text: loopEnabled.value ? "exit" : "Recall"
                toggleable: loopEnabled.value
            }
        }
        GridLayout {
            Layout.fillHeight: true
            Layout.fillWidth: true
            columnSpacing: 4
            columns: 4
            rowSpacing: 4

            Repeater {
                model: root.sizes.length

                Rectangle {
                    id: chip

                    required property int index
                    readonly property real size: root.sizes[index]
                    // the loop of this size is the one running
                    readonly property bool running: enabledProxy.value > 0
                    // the size that a new loop would get
                    readonly property bool chosen: !running && beatloopSize.value === size

                    Layout.fillHeight: true
                    Layout.fillWidth: true
                    Layout.preferredHeight: 1
                    Layout.preferredWidth: 1
                    border.color: running || chosen ? root.accent : "#3a3a44"
                    border.width: running ? 0 : (chosen ? 2 : 1)
                    color: running ? root.accent : "#26262c"
                    opacity: trackLoadedControl.value > 0 ? (tapArea.pressed ? 0.7 : 1) : 0.45
                    radius: 8

                    Mixxx.ControlProxy {
                        id: enabledProxy

                        group: root.group
                        key: `beatloop_${chip.size}_enabled`
                    }
                    Mixxx.ControlProxy {
                        id: toggleProxy

                        group: root.group
                        key: `beatloop_${chip.size}_toggle`
                    }
                    Text {
                        anchors.centerIn: parent
                        color: chip.running ? "#101014" : "white"
                        font.bold: chip.running || chip.chosen
                        font.family: Theme.fontFamily
                        font.pixelSize: 14
                        text: root.sizeLabels[chip.index]
                    }
                    MouseArea {
                        id: tapArea

                        anchors.fill: parent
                        enabled: trackLoadedControl.value > 0
                        preventStealing: true

                        onPressed: toggleProxy.trigger()
                    }
                }
            }
        }
    }
}
