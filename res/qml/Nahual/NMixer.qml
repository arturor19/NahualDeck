import "../Picker"
import "../Theme"
import Mixxx 1.0 as Mixxx
import QtQuick
import QtQuick.Layouts

/// Two-channel touch mixer: gain, equalizer and effect knobs on the outer sides, the volume faders
/// in the middle with all the height there is, the two level meters between them, the crossfader at
/// the bottom.
Rectangle {
    id: root

    required property color accent1
    required property color accent2
    required property color brand
    // 0 phone, 1 tablet, 2 wide screen: bigger knobs and fader handles
    property int size: 0
    // option of the View menu: a tap on H, M or L opens the big equalizer of that deck
    property bool bigEq: false
    // same distance above the controls (to the frame) and below them (to the line)
    readonly property real rowMargin: 8

    border.color: "#333c47"
    border.width: 1
    color: "#14181e"
    radius: 14

    // The four columns have the same width. The knobs are spread with one and the same gap:
    // frame to GAIN, between knobs, and from the last one (FX) to the line above the crossfader.
    component EqSide: Item {
        id: side

        required property string channel
        required property color accent
        readonly property string eqGroup: "[EqualizerRack1_" + channel + "_Effect1]"
        required property bool clipping
        // smaller on a screen too short for five knobs of the usual size
        readonly property real knobSize: Math.min([34, 32, 48][root.size], (height + 2 * root.rowMargin - 24) / 5)
        // the space between the frame and the line also counts the margins around the row
        readonly property real gap: (height + 2 * root.rowMargin - 5 * knobSize) / 6
        // the deck's quick effect (the "Filter" knob of the classic view)
        readonly property string fxGroup: "[QuickEffectRack1_" + channel + "]"

        Mixxx.ControlProxy {
            id: fxEnabled

            group: side.fxGroup
            key: "enabled"
        }

        Layout.fillHeight: true
        Layout.fillWidth: true
        Layout.preferredWidth: 1

        Repeater {
            model: [
                {"letter": "GAIN", "key": "pregain"},
                {"letter": "H", "key": "parameter3"},
                {"letter": "M", "key": "parameter2"},
                {"letter": "L", "key": "parameter1"},
                {"letter": "FX", "key": "super1"}
            ]

            NKnob {
                id: knob

                required property var modelData
                required property int index
                readonly property bool isFx: modelData.letter === "FX"
                readonly property bool isGain: modelData.key === "pregain"

                readonly property bool isBand: !isFx && !isGain

                // red: the deck clips and this is the knob to turn down, or the band is
                // cut. White while SHIFT makes a tap cut it
                accent: isFx ? root.brand : isGain && side.clipping || cut ? "#ff4d57" : isBand && shifted ? "#e8edf2" : side.accent
                cuttable: isBand
                openable: isBand && root.bigEq
                shifted: MixerState.shifted(side.channel)

                onOpened: MixerState.toggleEq(side.channel)
                group: isFx ? side.fxGroup : isGain ? side.channel : side.eqGroup
                fontScale: [1, 1, 1.25][root.size]
                height: side.knobSize
                key: modelData.key
                letter: modelData.letter
                width: side.knobSize
                x: Math.round((side.width - width) / 2)
                y: Math.round(side.gap * (index + 1) + side.knobSize * index - root.rowMargin)
                // dimmed while the effect is switched off; moving the knob switches it on
                opacity: isFx && fxEnabled.value <= 0 ? 0.4 : 1

                onTurned: {
                    if (knob.isFx && fxEnabled.value <= 0)
                        fxEnabled.value = 1;
                }
            }
        }
    }
    component LevelMeter: NLevelMeter {
        Layout.bottomMargin: 4
        Layout.fillHeight: true
        Layout.preferredWidth: 6
        Layout.topMargin: 4
    }
    // the volume of a deck, and above it the button to listen to that deck in the
    // headphones before bringing it into the mix
    component Volume: ColumnLayout {
        id: strip

        required property string group
        required property color accent
        readonly property bool cued: pflControl.value > 0

        Layout.fillHeight: true
        Layout.fillWidth: true
        Layout.preferredWidth: 1
        spacing: 4

        NButton {
            Layout.alignment: Qt.AlignHCenter
            Layout.preferredHeight: [30, 38, 44][root.size]
            Layout.preferredWidth: Math.min([34, 40, 52][root.size], strip.width)
            accent: strip.accent
            glow: strip.cued
            objectName: "headphones" + strip.group
            radius: 8
            solid: strip.cued

            onTapped: pflControl.value = strip.cued ? 0 : 1

            Mixxx.ControlProxy {
                id: pflControl

                group: strip.group
                key: "pfl"
            }
            NHeadphonesIcon {
                anchors.centerIn: parent
                color: strip.cued ? "#0b0d10" : "#f2f5f7"
                height: 16
                width: 19
            }
        }
        NFader {
            Layout.fillHeight: true
            Layout.fillWidth: true
            accent: strip.accent
            fill: true
            group: strip.group
            handleLength: [40, 48, 52][root.size]
            handleOnly: true
            handleWidth: [28, 30, 36][root.size]
            key: "volume"
        }
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.bottomMargin: 6
        anchors.leftMargin: 4
        anchors.rightMargin: 4
        anchors.topMargin: root.rowMargin
        spacing: root.rowMargin

        RowLayout {
            Layout.fillHeight: true
            Layout.fillWidth: true
            spacing: 0

            EqSide {
                accent: root.accent1
                channel: "[Channel1]"
                clipping: meter1.clipping
            }
            Volume {
                accent: root.accent1
                group: "[Channel1]"
            }
            // side by side, to compare the two decks at a glance
            LevelMeter {
                id: meter1

                accent: root.accent1
                group: "[Channel1]"
            }
            LevelMeter {
                id: meter2

                Layout.leftMargin: 3
                accent: root.accent2
                group: "[Channel2]"
            }
            Volume {
                accent: root.accent2
                group: "[Channel2]"
            }
            EqSide {
                accent: root.accent2
                channel: "[Channel2]"
                clipping: meter2.clipping
            }
        }
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 1
            color: "#333c47"
        }
        NFader {
            Layout.fillWidth: true
            Layout.preferredHeight: root.size > 0 ? 46 : 38
            accent: root.brand
            centerMark: true
            group: "[Master]"
            handleLength: [46, 54, 60][root.size]
            key: "crossfader"
            orientation: Qt.Horizontal
            resetOnDoubleTap: true
        }
    }
}
