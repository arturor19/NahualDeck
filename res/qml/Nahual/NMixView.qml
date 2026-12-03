import ".." as Skin
import "../Picker"
import "../Theme"
import Mixxx 1.0 as Mixxx
import QtQuick
import QtQuick.Layouts

/// The NahualDeck mixing screens. `touchLayout` false: a controller (DDJ-FLX4, or Traktor
/// S2 MK2 with `s2Layout`) does the mixing,
/// the screen favours information and pads. True: everything needed to mix by touch.
Rectangle {
    id: root

    required property bool touchLayout
    property bool s2Layout: false
    readonly property color accent1: NdTheme.accent1
    readonly property color accent2: NdTheme.accent2
    readonly property color brand: NdTheme.brand
    // A tablet or a laptop is much taller than a phone: the decks keep a height that suits
    // the fingers and the rest goes to the waveforms, instead of stretching every pad.
    readonly property bool tall: height >= 500
    // the mixer gets wider with the screen: 0 phone, 1 tablet, 2 wide screen (laptop)
    readonly property int mixerSize: !tall ? 0 : width < 1200 ? 1 : 2
    // on a tablet the decks are narrow: lower ones keep the pads close to square
    readonly property real deckHeight: mixerSize === 1 ? Math.min(320, Math.round(height * 0.52)) : Math.min(400, Math.round(height * 0.62))

    color: "#0b0d10"

    Mixxx.ControlProxy {
        id: wideControl

        group: "[NdMixer]"
        key: "wide"
    }
    Mixxx.ControlProxy {
        id: bigEqControl

        group: "[NdMixer]"
        key: "big_eq"

        onValueChanged: value => {
            if (value <= 0)
                MixerState.closeEq();
        }
    }
    // the equalizer belongs to the touch mixer
    onTouchLayoutChanged: MixerState.closeEq()

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        Item {
            Layout.fillWidth: true
            Layout.maximumHeight: Layout.preferredHeight
            Layout.preferredHeight: root.tall ? root.height - root.deckHeight - 8 : root.touchLayout ? 80 : 108

            Column {
                anchors.fill: parent
                spacing: 2

                Repeater {
                    model: 2

                    Item {
                        id: lane

                        required property int index
                        readonly property string group: "[Channel" + (index + 1) + "]"

                        height: (parent.height - parent.spacing) / 2
                        width: parent.width

                        Skin.WaveformDisplay {
                            anchors.fill: parent
                            group: lane.group
                        }
                        // hold to slow down / speed up a deck: only needed without jog wheels
                        Skin.BendArrows {
                            accent: lane.index === 0 ? root.accent1 : root.accent2
                            anchors.fill: parent
                            buttonWidth: 48
                            group: lane.group
                            shown: root.touchLayout
                        }
                    }
                }
            }
        }
        RowLayout {
            Layout.bottomMargin: 4
            Layout.fillHeight: true
            Layout.fillWidth: true
            Layout.leftMargin: 4
            Layout.rightMargin: 4
            Layout.topMargin: 4
            spacing: 6

            NDeck {
                Layout.fillHeight: true
                Layout.fillWidth: true
                Layout.preferredWidth: 1
                accent: root.accent1
                deckNumber: 1
                group: "[Channel1]"
                s2Layout: root.s2Layout
                touchLayout: root.touchLayout
            }
            NMixer {
                Layout.fillHeight: true
                // option of the View menu: more room between knobs and volume faders
                Layout.maximumWidth: Layout.preferredWidth
                Layout.preferredWidth: (wideControl.value > 0 ? 224 : 158) + [0, 42, 90][root.mixerSize]
                size: root.mixerSize
                bigEq: bigEqControl.value > 0
                accent1: root.accent1
                accent2: root.accent2
                brand: root.brand
                visible: root.touchLayout
            }
            NDeck {
                Layout.fillHeight: true
                Layout.fillWidth: true
                Layout.preferredWidth: 1
                accent: root.accent2
                deckNumber: 2
                group: "[Channel2]"
                s2Layout: root.s2Layout
                touchLayout: root.touchLayout
            }
        }
    }
}
