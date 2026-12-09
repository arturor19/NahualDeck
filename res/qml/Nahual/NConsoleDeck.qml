import "../Lang"
import "../Picker"
import "../Theme"
import Mixxx 1.0 as Mixxx
import QtQuick
import QtQuick.Layouts

/// One deck of the console view: pad mode tabs and big pads, PLAY / CUE / SYNC / SHIFT
/// below, and the tempo always at hand in its own lane at the right. Both decks have the
/// same order.
Rectangle {
    id: root

    required property string group
    required property int deckNumber
    required property color accent
    // the panel with gain and effect (the equalizer one is in MixerState)
    property bool fxOpen: false

    signal fxClosed

    readonly property var deckPlayer: Mixxx.PlayerManager.getPlayer(group)
    readonly property var track: deckPlayer.currentTrack
    readonly property bool loaded: trackLoaded.value > 0

    // 0 hot cue, 2 pad fx 1, 3 pad fx 2, 4 beat jump, 5 beat loop, 6 sampler, 7 key shift
    property int mode: 0
    property bool shifted: false
    // tapping the active tab again: the next pad is cleared or edited
    property bool armed: false
    // hot cue pad waiting for the length of its loop, 0 for none
    property int loopSavePad: 0
    // the key panel (SHIFT + KEY, or the key in the top bar)
    property bool keyPanelOpen: false

    Loader {
        active: root.keyPanelOpen
        anchors.fill: parent
        sourceComponent: NKeyPanel {
            accent: root.accent
            deckNumber: root.deckNumber
            group: root.group

            onClosed: root.keyPanelOpen = false
        }
        z: 21
    }

    function cancelPending() {
        armed = false;
        loopSavePad = 0;
    }
    function chooseMode(normal, other) {
        const wanted = shifted && other >= 0 ? other : normal;
        const canArm = mode === 0 || mode === 6 || mode === 2 || mode === 3;
        if (!shifted && (mode === normal || mode === other) && canArm) {
            armed = !armed;
            return;
        }
        mode = wanted;
        armed = false;
        shifted = false;
    }

    onTrackChanged: cancelPending()
    onLoadedChanged: cancelPending()

    border.color: Qt.alpha(accent, 0.6)
    border.width: 1
    color: "#14181e"
    radius: 14

    Mixxx.ControlProxy {
        id: trackLoaded

        group: root.group
        key: "track_loaded"
    }
    Mixxx.ControlProxy {
        id: playControl

        group: root.group
        key: "play"
    }
    Mixxx.ControlProxy {
        id: syncControl

        group: root.group
        key: "sync_enabled"
    }
    Mixxx.ControlProxy {
        id: quantizeControl

        group: root.group
        key: "quantize"
    }
    Mixxx.ControlProxy {
        id: leaderControl

        group: root.group
        key: "sync_leader"
    }
    Mixxx.ControlProxy {
        id: keylockControl

        group: root.group
        key: "keylock"
    }
    Mixxx.ControlProxy {
        id: bpmControl

        group: root.group
        key: "visual_bpm"
    }
    Mixxx.ControlProxy {
        id: rateRatioControl

        group: root.group
        key: "rate_ratio"
    }
    // -1: pushing the tempo fader down makes the song faster
    Mixxx.ControlProxy {
        id: rateDirControl

        group: root.group
        key: "rate_dir"
    }
    Mixxx.ControlProxy {
        id: loopEnabledControl

        group: root.group
        key: "loop_enabled"
    }
    Mixxx.ControlProxy {
        id: reloopControl

        group: root.group
        key: "reloop_toggle"
    }
    NBpmPad {
        id: bpmPad

        accent: root.accent
        deckNumber: root.deckNumber
        group: root.group
    }

    component ModeTab: NButton {
        required property int normal
        property int other: -1
        property string otherText: ""
        readonly property bool selected: root.mode === normal || (other >= 0 && root.mode === other)
        readonly property bool waiting: root.armed && selected

        Layout.fillWidth: true
        Layout.preferredHeight: 44
        Layout.preferredWidth: 1
        accent: waiting ? "#e0606a" : root.accent
        fontSize: 11
        radius: 10
        solid: selected

        onTapped: root.chooseMode(normal, other)
    }
    component StepKey: NHoldButton {
        required property bool faster

        Layout.fillWidth: true
        Layout.preferredHeight: 44
        accent: "#8b96a3"
        fontSize: 24
        group: root.group
        key: faster ? "rate_perm_up_small" : "rate_perm_down_small"
        text: faster ? "+" : "−"
    }

    RowLayout {
        anchors.fill: parent
        anchors.margins: 6
        spacing: 6

        ColumnLayout {
            Layout.fillHeight: true
            Layout.fillWidth: true
            spacing: 6

            // ---- pad modes and pads (the panels cover this part only) ------------------
            Item {
                Layout.fillHeight: true
                Layout.fillWidth: true

                ColumnLayout {
                    anchors.fill: parent
                    spacing: 6

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 3

                        ModeTab {
                            normal: 0
                            text: "HOT CUE"
                        }
                        ModeTab {
                            normal: 5
                            text: "LOOP"
                        }
                        ModeTab {
                            normal: 4
                            text: Lang.t("JUMP", "SALTO")
                        }
                        ModeTab {
                            normal: 2
                            other: 3
                            text: root.mode === 3 || root.shifted ? "FX 2" : "FX"
                        }
                        ModeTab {
                            normal: 6
                            other: 7
                            text: root.mode === 7 || root.shifted ? "KEY" : "SAMPLE"
                        }
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 4
                        visible: root.mode === 5

                        NHoldButton {
                            Layout.fillWidth: true
                            Layout.preferredHeight: 40
                            Layout.preferredWidth: 1
                            accent: root.accent
                            enabled: root.loaded
                            group: root.group
                            key: "loop_in"
                            text: "IN"
                        }
                        NHoldButton {
                            Layout.fillWidth: true
                            Layout.preferredHeight: 40
                            Layout.preferredWidth: 1
                            accent: root.accent
                            enabled: root.loaded
                            group: root.group
                            key: "loop_out"
                            text: "OUT"
                        }
                        NButton {
                            Layout.fillWidth: true
                            Layout.preferredHeight: 40
                            Layout.preferredWidth: 1
                            accent: root.accent
                            enabled: loopEnabledControl.value > 0
                            lit: enabled
                            text: "EXIT"

                            onDown: reloopControl.trigger()
                        }
                    }
                    NPads {
                        Layout.fillHeight: true
                        Layout.fillWidth: true
                        accent: root.accent
                        armed: root.armed
                        group: root.group
                        mode: root.mode
                        shifted: root.shifted
                        trackLoaded: root.loaded

                        onArmedUsed: root.armed = false
                        onLoopRequested: number => {
                            root.shifted = false;
                            root.loopSavePad = number;
                        }
                    }
                }
                Loader {
                    active: MixerState.eqOpen(root.group) || root.fxOpen
                    anchors.fill: parent
                    sourceComponent: MixerState.eqOpen(root.group) ? eqPanel : fxPanel
                }
            }
            // ---- transport -------------------------------------------------------------
            RowLayout {
                // a nested layout fills the height unless told otherwise
                Layout.fillHeight: false
                Layout.fillWidth: true
                Layout.maximumHeight: Math.round(root.height * 0.31)
                Layout.preferredHeight: Math.round(root.height * 0.31)
                spacing: 6

                NButton {
                    Layout.fillHeight: true
                    Layout.fillWidth: true
                    Layout.preferredWidth: 4
                    accent: root.accent
                    enabled: root.loaded
                    fontSize: 20
                    lit: true
                    objectName: "consolePlay"
                    text: playControl.value > 0 ? "❚❚" : "▶"

                    onDown: playControl.value = playControl.value > 0 ? 0 : 1
                }
                NHoldButton {
                    Layout.fillHeight: true
                    Layout.fillWidth: true
                    Layout.preferredWidth: 4
                    accent: root.accent
                    fontSize: 20
                    group: root.group
                    key: "cue_default"
                    text: "CUE"
                }
                ColumnLayout {
                    Layout.fillHeight: true
                    Layout.fillWidth: true
                    Layout.preferredWidth: 2
                    spacing: 6

                    // with SHIFT: the key panel
                    NButton {
                        Layout.fillHeight: true
                        Layout.fillWidth: true
                        Layout.preferredHeight: 1
                        accent: root.accent
                        fontSize: 12
                        lit: root.shifted ? keylockControl.value > 0 : syncControl.value > 0
                        text: root.shifted ? "KEY ±" : leaderControl.value > 0 ? "LEADER" : "SYNC"

                        onLongPressed: leaderControl.value = leaderControl.value > 0 ? 0 : 1
                        onTapped: {
                            if (root.shifted) {
                                root.keyPanelOpen = true;
                                root.shifted = false;
                            } else {
                                syncControl.value = syncControl.value > 0 ? 0 : 1;
                            }
                        }
                    }
                    NButton {
                        Layout.fillHeight: true
                        Layout.fillWidth: true
                        Layout.preferredHeight: 1
                        accent: "#e8edf2"
                        fontSize: 11
                        glow: root.shifted
                        solid: root.shifted
                        text: "SHIFT"

                        onTapped: {
                            root.armed = false;
                            root.shifted = !root.shifted;
                        }
                    }
                    // quantize: cues, loops and jumps land on the beat
                    NButton {
                        Layout.fillHeight: true
                        Layout.fillWidth: true
                        Layout.preferredHeight: 0.7
                        accent: root.accent
                        fontSize: 12
                        objectName: "quantize" + root.deckNumber
                        solid: quantizeControl.value > 0
                        text: "Q"

                        onTapped: quantizeControl.value = quantizeControl.value > 0 ? 0 : 1
                    }
                }
            }
        }
        // ---- tempo: always there ------------------------------------------------------------
        Rectangle {
            Layout.fillHeight: true
            Layout.preferredWidth: 72
            border.color: Qt.alpha(root.accent, 0.5)
            border.width: 1
            color: "#101318"
            radius: 10

            ColumnLayout {
                anchors.fill: parent
                anchors.margins: 4
                spacing: 4

                // double tap: type the tempo; without BPM a tap analyzes the song again
                Item {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 36

                    Column {
                        anchors.centerIn: parent

                        Text {
                            anchors.horizontalCenter: parent.horizontalCenter
                            color: root.accent
                            font.bold: true
                            font.family: Theme.fontFamily
                            font.pixelSize: bpmControl.value > 0 || !root.loaded ? 18 : 11
                            text: !root.loaded ? "—" : bpmControl.value > 0 ? bpmControl.value.toFixed(1) : Lang.t("NO BPM", "SIN BPM")
                        }
                        Text {
                            anchors.horizontalCenter: parent.horizontalCenter
                            color: "#aab4bf"
                            font.bold: true
                            font.family: Theme.fontFamily
                            font.pixelSize: 11
                            text: (rateRatioControl.value >= 1 ? "+" : "−") + Math.abs((rateRatioControl.value - 1) * 100).toFixed(1) + " %"
                        }
                    }
                    TapHandler {
                        enabled: root.loaded

                        onDoubleTapped: {
                            if (bpmControl.value > 0)
                                bpmPad.open();
                        }
                        onTapped: {
                            if (bpmControl.value <= 0)
                                PickerState.reanalyzeRequested(root.group);
                        }
                    }
                }
                StepKey {
                    faster: rateDirControl.value > 0
                }
                NFader {
                    Layout.fillHeight: true
                    Layout.fillWidth: true
                    accent: root.accent
                    centerMark: true
                    group: root.group
                    handleLength: 40
                    handleWidth: 60
                    key: "rate"
                    resetOnDoubleTap: true
                }
                StepKey {
                    faster: rateDirControl.value <= 0
                }
            }
        }
    }

    Component {
        id: eqPanel

        NConsolePanel {
            readonly property string eqGroup: "[EqualizerRack1_" + root.group + "_Effect1]"

            accent: root.accent
            bands: [
                {"label": "LOW", "group": eqGroup, "key": "parameter1", "cut": true, "center": true},
                {"label": "MID", "group": eqGroup, "key": "parameter2", "cut": true, "center": true},
                {"label": "HIGH", "group": eqGroup, "key": "parameter3", "cut": true, "center": true}
            ]
            title: "EQ · DECK " + root.deckNumber

            onClosed: MixerState.closeEq(root.group)
        }
    }
    Component {
        id: fxPanel

        NConsolePanel {
            accent: root.accent
            bands: [
                {"label": "GAIN", "group": root.group, "key": "pregain", "cut": false, "center": true},
                {"label": "FX", "group": "[QuickEffectRack1_" + root.group + "]", "key": "super1", "cut": false, "center": true}
            ]
            title: "GAIN · FX · DECK " + root.deckNumber

            onClosed: root.fxClosed()
        }
    }
    Loader {
        active: root.loopSavePad > 0
        anchors.fill: parent
        sourceComponent: NLoopSaveSheet {
            accent: root.accent
            group: root.group
            number: root.loopSavePad

            onClosed: root.loopSavePad = 0
        }
        z: 30
    }
}
