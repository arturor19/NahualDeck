import "../Theme"
import Mixxx 1.0 as Mixxx
import QtQuick
import QtQuick.Layouts

/// Panel with three tabs shown as icons on a slim rail: Loop | Beat Jump | CUE (hotcues).
/// The phone screen has room for only one of them at a time.
Item {
    id: root

    property var currentTrack
    required property string group
    property int tab: 2 // CUE: the FLX4 starts in hot cue mode
    readonly property int deckNumber: {
        const m = /Channel(\d)/.exec(group);
        return m ? parseInt(m[1]) : 1;
    }
    readonly property color tabColor: {
        const m = /Channel(\d)/.exec(group);
        const n = m ? parseInt(m[1]) : 1;
        return ["#3d8bff", "#ff8a3d", "#3fd68f", "#c07bff"][n - 1];
    }

    Column {
        id: rail

        anchors.bottom: parent.bottom
        anchors.left: parent.left
        anchors.top: parent.top
        spacing: 5
        width: 42

        Repeater {
            model: 3

            Rectangle {
                id: tabButton

                required property int index
                readonly property bool selected: root.tab === index
                readonly property color iconColor: selected ? "#101014" : "#d8d8e0"

                opacity: tabArea.pressed ? 0.7 : 1
                scale: tabArea.pressed ? 0.94 : 1
                border.color: selected ? root.tabColor : "#3a3a44"
                border.width: 1
                color: selected ? root.tabColor : "#26262c"
                height: (rail.height - 2 * rail.spacing) / 3
                radius: 10
                width: rail.width

                onIconColorChanged: icon.requestPaint()

                Canvas {
                    id: icon

                    anchors.centerIn: parent
                    height: 28
                    width: 28

                    onPaint: {
                        const ctx = getContext("2d");
                        ctx.reset();
                        ctx.strokeStyle = tabButton.iconColor;
                        ctx.fillStyle = tabButton.iconColor;
                        ctx.lineWidth = 3;
                        ctx.lineCap = "round";
                        ctx.lineJoin = "round";
                        if (tabButton.index === 0) {
                            // loop: circular arrow
                            ctx.beginPath();
                            ctx.arc(14, 14, 9, -0.35 * Math.PI, 1.55 * Math.PI, false);
                            ctx.stroke();
                            ctx.beginPath();
                            ctx.moveTo(15, 0);
                            ctx.lineTo(23, 5);
                            ctx.lineTo(14.5, 9);
                            ctx.closePath();
                            ctx.fill();
                        } else if (tabButton.index === 1) {
                            // beat jump: skip forward
                            ctx.beginPath();
                            ctx.moveTo(3, 5);
                            ctx.lineTo(13, 14);
                            ctx.lineTo(3, 23);
                            ctx.closePath();
                            ctx.fill();
                            ctx.beginPath();
                            ctx.moveTo(13, 5);
                            ctx.lineTo(23, 14);
                            ctx.lineTo(13, 23);
                            ctx.closePath();
                            ctx.fill();
                            ctx.beginPath();
                            ctx.moveTo(25.5, 5);
                            ctx.lineTo(25.5, 23);
                            ctx.stroke();
                        } else {
                            // cue: flag
                            ctx.beginPath();
                            ctx.moveTo(6, 3);
                            ctx.lineTo(6, 26);
                            ctx.stroke();
                            ctx.beginPath();
                            ctx.moveTo(6, 4);
                            ctx.lineTo(24, 4);
                            ctx.lineTo(18, 10.5);
                            ctx.lineTo(24, 17);
                            ctx.lineTo(6, 17);
                            ctx.closePath();
                            ctx.fill();
                        }
                    }

                    Component.onCompleted: requestPaint()
                }
                MouseArea {
                    id: tabArea

                    anchors.fill: parent
                    preventStealing: true

                    // switch as soon as the finger touches: a tap that slides a little must still count
                    onPressed: root.tab = tabButton.index
                }
            }
        }
    }
    Item {
        anchors.bottom: parent.bottom
        anchors.left: rail.right
        anchors.leftMargin: 4
        anchors.right: parent.right
        anchors.top: parent.top
        clip: true

        Loader {
            anchors.fill: parent
            sourceComponent: root.tab === 0 ? loopTab : (root.tab === 1 ? beatJumpTab : cueTab)
        }
    }
    // The FLX4 pad mode buttons (HOT CUE / BEAT LOOP / BEAT JUMP) switch the tab. The control
    // is created by FxPicker.qml, so the proxy is made a moment after everything is loaded.
    Loader {
        id: padSync

        active: false
        sourceComponent: padSyncComponent
    }
    Component {
        id: padSyncComponent

        // a Loader only accepts visual items: the proxy goes inside one
        Item {
            Mixxx.ControlProxy {
                group: "[Skin]"
                key: "pad_tab_" + root.deckNumber

                onValueChanged: value => {
                    if (value >= 1 && value <= 3)
                        root.tab = value - 1;
                }
            }
        }
    }
    Timer {
        interval: 800
        running: true

        onTriggered: padSync.active = true
    }
    Component {
        id: loopTab

        Loop {
            group: root.group
        }
    }
    Component {
        id: beatJumpTab

        BeatJump {
            group: root.group
        }
    }
    Component {
        id: cueTab

        HotcueAndStem {
            currentTrack: root.currentTrack
            group: root.group
        }
    }
}
