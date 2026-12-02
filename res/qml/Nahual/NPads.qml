import "../Lang"
import "../Picker"
import "../Theme"
import "PadFxCatalog.mjs" as PadFxCatalog
import Mixxx 1.0 as Mixxx
import QtQuick
import QtQuick.Layouts

/// The eight pads of a deck for the mode chosen in NModeRow. The modes follow the pad
/// modes of the DDJ-FLX4; the ones the app cannot do yet say so instead of pretending.
Item {
    id: root

    required property color accent
    // armed from the active mode button: the next pad tapped is cleared (HOT CUE and
    // SAMPLER) or edited (PAD FX) instead of played
    property bool armed: false
    property color deleteColor: "#e0606a"
    property color editColor: "#e8c35a"
    required property string group
    // 0 hot cue, 1 keyboard, 2 pad fx 1, 3 pad fx 2, 4 beat jump, 5 beat loop, 6 sampler, 7 key shift
    required property int mode
    property bool trackLoaded: false
    // SHIFT of the deck is on: an empty hot cue pad saves a loop
    property bool shifted: false

    /// the armed action was carried out
    signal armedUsed
    /// SHIFT + an empty hot cue pad: ask for the loop length; SHIFT is used up
    signal loopRequested(int number)

    Loader {
        anchors.fill: parent
        sourceComponent: root.mode === 0 ? hotcues : root.mode === 2 ? padFx1 : root.mode === 3 ? padFx2 : root.mode === 4 ? jumps : root.mode === 5 ? loops : root.mode === 6 ? sampleBank : root.mode === 7 ? keyShift : soon
    }
    Component {
        id: hotcues

        PadGrid {
            Repeater {
                model: 8

                NHotCuePad {
                    required property int index

                    Layout.fillHeight: true
                    Layout.fillWidth: true
                    Layout.preferredHeight: 1
                    Layout.preferredWidth: 1
                    baseAccent: root.accent
                    deleteColor: root.deleteColor
                    deleting: root.armed
                    group: root.group
                    number: index + 1
                    trackLoaded: root.trackLoaded

                    shifting: root.shifted

                    onCueDeleted: root.armedUsed()
                    onLoopRequested: root.loopRequested(number)
                }
            }
        }
    }
    Component {
        id: padFx1

        FxGrid {
            firstPad: 1
        }
    }
    Component {
        id: padFx2

        FxGrid {
            firstPad: 9
        }
    }
    Component {
        id: jumps

        PadGrid {
            Repeater {
                model: [-1, 1, -2, 2, -4, 4, -8, 8]

                TriggerPad {
                    required property int modelData

                    glow: modelData > 0
                    key: "beatjump_" + Math.abs(modelData) + (modelData > 0 ? "_forward" : "_backward")
                    text: (modelData > 0 ? "+" : "−") + Math.abs(modelData)
                }
            }
        }
    }
    Component {
        id: loops

        PadGrid {
            Repeater {
                model: [
                    {
                        "size": "0.25",
                        "label": "1/4"
                    },
                    {
                        "size": "0.5",
                        "label": "1/2"
                    },
                    {
                        "size": "1",
                        "label": "1"
                    },
                    {
                        "size": "2",
                        "label": "2"
                    },
                    {
                        "size": "4",
                        "label": "4"
                    },
                    {
                        "size": "8",
                        "label": "8"
                    },
                    {
                        "size": "16",
                        "label": "16"
                    },
                    {
                        "size": "32",
                        "label": "32"
                    }
                ]

                TriggerPad {
                    id: loopPad

                    required property var modelData
                    readonly property bool running: enabledControl.value > 0

                    glow: running || sizeControl.value === Number(modelData.size)
                    key: "beatloop_" + modelData.size + "_toggle"
                    lit: running
                    text: modelData.label

                    Mixxx.ControlProxy {
                        id: enabledControl

                        group: root.group
                        key: "beatloop_" + loopPad.modelData.size + "_enabled"
                    }
                    Mixxx.ControlProxy {
                        id: sizeControl

                        group: root.group
                        key: "beatloop_size"
                    }
                }
            }
        }
    }
    Component {
        id: keyShift

        PadGrid {
            // same order as the controller's KEY SHIFT pads: semitones
            Repeater {
                model: [0, 1, 2, 3, -3, -2, -1, 0]

                Pad {
                    id: shiftPad

                    readonly property bool chosen: Math.abs(pitchControl.value - modelData) < 0.05
                    required property int modelData

                    glow: chosen
                    lit: chosen
                    text: (modelData > 0 ? "+" : modelData < 0 ? "−" : "") + Math.abs(modelData)

                    onDown: pitchControl.value = modelData

                    Mixxx.ControlProxy {
                        id: pitchControl

                        group: root.group
                        key: "pitch_adjust"
                    }
                }
            }
        }
    }
    Component {
        id: sampleBank

        NSampleBank {
            deleteColor: root.deleteColor
            deleting: root.armed

            onSampleDeleted: root.armedUsed()
        }
    }
    Component {
        id: soon

        Rectangle {
            border.color: "#333c47"
            border.width: 1
            color: "#171c22"
            radius: 10

            Text {
                anchors.centerIn: parent
                color: "#aab4bf"
                font.family: Theme.fontFamily
                font.pixelSize: 13
                horizontalAlignment: Text.AlignHCenter
                text: Lang.t("Coming soon", "Próximamente")
                width: parent.width - 8
                wrapMode: Text.WordWrap
            }
        }
    }

    component FxGrid: PadGrid {
        id: fxGrid

        required property int firstPad

        Repeater {
            model: 8

            FxPad {
                required property int index

                number: fxGrid.firstPad + index
            }
        }
    }

    // One of the sixteen PAD FX pads (src/effects/padfx.h): sounds while it is held, or
    // opens its editor when armed. It takes the touch itself instead of leaving it to
    // NButton, so that another finger can still move a fader or a knob.
    component FxPad: Item {
        id: fxPad

        required property int number // 1-16
        property bool touching: false
        // an empty pad has nothing to play, but can be edited
        readonly property bool usable: root.armed || (root.trackLoaded && kindControl.value > 0)

        function hold(pressed) {
            if (fxPad.touching === pressed)
                return;
            fxPad.touching = pressed;
            padControl.value = pressed ? 1 : 0;
        }

        Layout.fillHeight: true
        Layout.fillWidth: true
        Layout.preferredHeight: 1
        Layout.preferredWidth: 1

        // the pads can be replaced (other mode) while a finger is still down
        Component.onDestruction: fxPad.hold(false)

        Connections {
            function onArmedChanged() {
                if (root.armed)
                    fxPad.hold(false);
            }

            target: root
        }
        Mixxx.ControlProxy {
            id: kindControl

            group: "[NdPadFx]"
            key: "kind_" + fxPad.number
        }
        Mixxx.ControlProxy {
            id: choiceControl

            group: "[NdPadFx]"
            key: "choice_" + fxPad.number
        }
        Mixxx.ControlProxy {
            id: padControl

            group: root.group
            key: "padfx_" + fxPad.number
        }
        NButton {
            accent: root.armed ? root.editColor : root.accent
            anchors.fill: parent
            enabled: fxPad.usable
            fontSize: 12
            glow: lit || root.armed
            lit: padControl.value > 0
            radius: 10
            text: PadFxCatalog.padLabel(kindControl.value, choiceControl.value, Lang.spanish)
        }
        MultiPointTouchArea {
            anchors.fill: parent
            enabled: fxPad.usable
            maximumTouchPoints: 1
            mouseEnabled: true

            onCanceled: fxPad.hold(false)
            onPressed: {
                if (!root.armed)
                    fxPad.hold(true);
            }
            onReleased: {
                if (fxPad.touching) {
                    fxPad.hold(false);
                } else if (root.armed) {
                    // the pad itself is gone as soon as the action is disarmed
                    PadFxState.openFor(root.group, fxPad.number);
                    root.armedUsed();
                }
            }
        }
    }
    component Pad: NButton {
        Layout.fillHeight: true
        Layout.fillWidth: true
        Layout.preferredHeight: 1
        Layout.preferredWidth: 1
        accent: root.accent
        enabled: root.trackLoaded
        fontSize: 17
        radius: 10
    }
    component PadGrid: GridLayout {
        columnSpacing: 6
        columns: 4
        rowSpacing: 5
    }
    component TriggerPad: Pad {
        id: triggerPad

        required property string key
        property alias proxy: control

        onDown: control.trigger()

        Mixxx.ControlProxy {
            id: control

            group: root.group
            key: triggerPad.key
        }
    }
}
