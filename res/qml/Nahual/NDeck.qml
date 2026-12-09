import "../Lang"
import ".." as Skin
import "../Picker"
import "../Theme"
import Mixxx 1.0 as Mixxx
import QtQuick
import QtQuick.Layouts
import QtQuick.Shapes

/// One deck of the NahualDeck views. Both decks have the same order (no mirroring), like
/// the controller. With `touchLayout` it adds what the DDJ-FLX4 provides in hardware:
/// loop in / out / exit, the tempo fader and bigger transport buttons.
Rectangle {
    id: root

    required property string group
    required property int deckNumber
    required property color accent
    required property bool touchLayout
    // controller view for the Traktor Kontrol S2 MK2 instead of the DDJ-FLX4
    property bool s2Layout: false

    readonly property var deckPlayer: Mixxx.PlayerManager.getPlayer(group)
    readonly property var track: deckPlayer.currentTrack
    readonly property bool loaded: trackLoadedControl.value > 0

    // the key panel (SHIFT + KEY)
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

    // the mixer between the decks needs to know about this SHIFT
    Binding {
        property: "shift" + root.deckNumber
        target: MixerState
        value: modeRow.shifted && root.touchLayout
    }
    Loader {
        active: MixerState.eqOpen(root.group) && root.touchLayout
        anchors.fill: parent
        sourceComponent: NEqPanel {
            accent: root.accent
            channel: root.group
        }
        z: 20
    }

    // hot cue pad waiting for the length of its loop, 0 for none
    property int loopSavePad: 0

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

    // another song: a pending deletion or loop must not apply to it
    onTrackChanged: cancelDeleting()
    onLoadedChanged: cancelDeleting()

    function cancelDeleting() {
        modeRow.armed = false;
        s2Panel.deleting = false;
        loopSavePad = 0;
    }

    function formatTime(seconds) {
        const s = Math.max(0, Math.round(seconds));
        return Math.floor(s / 60) + ":" + String(s % 60).padStart(2, "0");
    }

    border.color: Qt.alpha(accent, 0.6)
    border.width: 1
    color: "#14181e"
    radius: 14

    Mixxx.ControlProxy {
        id: trackLoadedControl

        group: root.group
        key: "track_loaded"
    }
    Mixxx.ControlProxy {
        id: bpmControl

        group: root.group
        key: "visual_bpm"
    }
    Mixxx.ControlProxy {
        id: durationControl

        group: root.group
        key: "duration"
    }
    Mixxx.ControlProxy {
        id: positionControl

        group: root.group
        key: "playposition"
    }
    Mixxx.ControlProxy {
        id: playControl

        group: root.group
        key: "play"
    }
    Mixxx.ControlProxy {
        id: keylockControl

        group: root.group
        key: "keylock"
    }
    Mixxx.ControlProxy {
        id: quantizeControl

        group: root.group
        key: "quantize"
    }
    Mixxx.ControlProxy {
        id: syncControl

        group: root.group
        key: "sync_enabled"
    }
    Mixxx.ControlProxy {
        id: leaderControl

        group: root.group
        key: "sync_leader"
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
    Mixxx.ControlProxy {
        id: rateControl

        group: root.group
        key: "rate"
    }
    Mixxx.ControlProxy {
        id: rateRatioControl

        group: root.group
        key: "rate_ratio"
    }
    // the pad mode buttons of the controller also switch the pads on screen; the control
    // is created by FxPicker.qml, so the proxy is made a moment after everything is loaded
    Loader {
        id: padSync

        active: false
        sourceComponent: padSyncComponent
    }
    Component {
        id: padSyncComponent

        Item {
            Mixxx.ControlProxy {
                group: "[Skin]"
                key: "pad_tab_" + root.deckNumber

                onValueChanged: value => {
                    // value sent by the controller script -> pad mode of this view
                    const mode = {"1": 5, "2": 4, "3": 0, "4": 7, "5": 1, "6": 2, "7": 3, "8": 6}[value];
                    if (mode !== undefined)
                        modeRow.selectMode(mode);
                    // 11-13: pad modes sent by the Traktor S2 MK2 mapping
                    else if (value >= 11 && value <= 13)
                        s2Panel.selectMode(value - 11);
                }
            }
        }
    }
    Timer {
        interval: 800
        running: true

        onTriggered: padSync.active = true
    }
    NBpmPad {
        id: bpmPad

        accent: root.accent
        deckNumber: root.deckNumber
        group: root.group
    }
    component LoadKey: NButton {
        accent: root.accent
        lit: true

        onTapped: PickerState.openFor(root.group)

        Column {
            anchors.centerIn: parent

            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                color: "#f2f5f7"
                font.bold: true
                font.family: Theme.fontFamily
                font.pixelSize: 13
                text: "LOAD"
            }
            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                color: "#aab4bf"
                font.bold: true
                font.family: Theme.fontFamily
                font.pixelSize: 9
                text: "DECK " + root.deckNumber
            }
        }
    }
    component SyncKey: NButton {
        accent: root.accent
        fontSize: 11
        lit: syncControl.value > 0
        radius: 12
        text: leaderControl.value > 0 ? "LEADER" : "SYNC"

        onLongPressed: leaderControl.value = leaderControl.value > 0 ? 0 : 1
        onTapped: syncControl.value = syncControl.value > 0 ? 0 : 1
    }
    // quantize: cues, loops and jumps land on the beat
    component QuantizeKey: NButton {
        accent: root.accent
        fontSize: 13
        objectName: "quantize" + root.deckNumber
        radius: 12
        solid: quantizeControl.value > 0
        text: "Q"

        onTapped: quantizeControl.value = quantizeControl.value > 0 ? 0 : 1
    }
    component LockKey: NButton {
        id: lockKey

        readonly property color ink: solid ? "#0b0d10" : "#aab4bf"

        accent: root.accent
        glow: keylockControl.value > 0
        solid: keylockControl.value > 0

        // with SHIFT: the key panel instead of the lock
        onTapped: {
            if (modeRow.shifted) {
                modeRow.shifted = false;
                root.keyPanelOpen = true;
            } else {
                keylockControl.value = keylockControl.value > 0 ? 0 : 1;
            }
        }

        Row {
            anchors.centerIn: parent
            spacing: 4

            Item {
                anchors.verticalCenter: parent.verticalCenter
                height: 15
                width: 11

                Rectangle {
                    border.color: lockKey.ink
                    border.width: 2
                    color: "transparent"
                    height: 11
                    radius: 4
                    width: 9
                    x: 1
                }
                Rectangle {
                    color: lockKey.ink
                    height: 8
                    radius: 1.5
                    width: 11
                    y: 7
                }
            }
            Text {
                anchors.verticalCenter: parent.verticalCenter
                color: lockKey.ink
                font.bold: true
                font.family: Theme.fontFamily
                font.pixelSize: 10
                text: modeRow.shifted ? "KEY ±" : "KEY"
            }
        }
    }
    component GridKey: NButton {
        accent: root.accent
        radius: height / 2

        onTapped: BeatEditState.openFor(root.group)

        Item {
            anchors.centerIn: parent
            height: 18
            width: 20

            Repeater {
                model: 4

                Rectangle {
                    required property int index

                    color: "#f2f5f7"
                    height: index === 0 || index === 3 ? 18 : 10
                    width: 2
                    x: index * 6
                    y: (18 - height) / 2
                }
            }
            Rectangle {
                color: "#f2f5f7"
                height: 1
                width: 22
                x: -1
                y: 9
            }
        }
    }

    RowLayout {
        anchors.fill: parent
        anchors.margins: 6
        spacing: 8

    ColumnLayout {
        Layout.fillHeight: true
        Layout.fillWidth: true
        spacing: 5

        // ---- header: track and BPM (and load with the controller) ------------------------------------
        RowLayout {
            Layout.fillWidth: true
            Layout.maximumHeight: root.touchLayout ? 36 : 44
            Layout.preferredHeight: root.touchLayout ? 36 : 44
            spacing: 6

            LoadKey {
                Layout.fillHeight: true
                Layout.preferredWidth: 52
                visible: !root.touchLayout
            }
            Column {
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                Layout.preferredWidth: 1

                NMarquee {
                    color: "#f2f5f7"
                    font.bold: true
                    font.family: Theme.fontFamily
                    font.pixelSize: 13
                    text: root.loaded ? (root.track.title || Lang.t("Untitled", "Sin título")) : Lang.t("No track", "Sin pista")
                    width: parent.width
                }
                Text {
                    color: "#aab4bf"
                    elide: Text.ElideRight
                    font.family: Theme.fontFamily
                    font.pixelSize: 11
                    text: {
                        if (!root.loaded)
                            return "";
                        // as chosen in the settings: remaining, elapsed or both
                        const done = root.formatTime(durationControl.value * positionControl.value);
                        const toGo = "−" + root.formatTime(durationControl.value * (1 - positionControl.value));
                        const left = NdSettings.timeMode === 1 ? done : NdSettings.timeMode === 2 ? done + " / " + toGo : toGo;
                        const artist = root.touchLayout ? "" : (root.track.artist || "");
                        return [artist, left].filter(part => part !== "").join(" · ");
                    }
                    textFormat: Text.PlainText
                    width: parent.width
                }
            }
            NKeyBadge {
                Layout.fillHeight: true
                Layout.preferredWidth: 44
                accent: root.accent
                group: root.group
                objectName: "keyBadge" + root.deckNumber
                visible: root.loaded

                onTapped: root.keyPanelOpen = !root.keyPanelOpen
            }
            // double tap: type the tempo; without BPM a single tap analyzes the track again
            Item {
                Layout.fillHeight: true
                Layout.preferredWidth: Math.max(48, bpmText.implicitWidth)

                Text {
                    id: bpmText

                    anchors.centerIn: parent
                    color: bpmControl.value > 0 || !root.loaded ? "#f2f5f7" : "#e39a62"
                    font.bold: true
                    font.family: Theme.fontFamily
                    font.pixelSize: bpmControl.value > 0 || !root.loaded ? 17 : 11
                    text: !root.loaded ? "—" : bpmControl.value > 0 ? bpmControl.value.toFixed(1) : Lang.t("NO BPM", "SIN BPM")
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
            SyncKey {
                Layout.fillHeight: true
                Layout.preferredWidth: 50
                visible: !root.touchLayout
            }
            QuantizeKey {
                Layout.fillHeight: true
                Layout.preferredWidth: 34
                visible: !root.touchLayout
            }
            LockKey {
                Layout.fillHeight: true
                Layout.preferredWidth: 44
                radius: 22
                visible: !root.touchLayout
            }
            GridKey {
                enabled: root.loaded
                Layout.fillHeight: true
                Layout.preferredWidth: root.touchLayout ? 36 : 44
            }
        }

        // ---- the whole song: position, cues and loops; touch it to jump (paused) --
        Rectangle {
            Layout.fillWidth: true
            Layout.maximumHeight: Layout.preferredHeight
            Layout.preferredHeight: root.touchLayout ? 34 : 30
            border.color: "#333c47"
            border.width: 1
            color: "#101319"
            radius: 6

            Skin.WaveformOverview {
                anchors.fill: parent
                anchors.margins: 1
                group: root.group
                // without a song there is nowhere to jump to
                visible: root.loaded
            }
            // while the deck plays, a touch must not move the song: it stops here
            MouseArea {
                anchors.fill: parent
                enabled: playControl.value > 0
                preventStealing: true
            }
        }

        RowLayout {
            Layout.fillHeight: true
            Layout.fillWidth: true
            spacing: 8

            ColumnLayout {
                Layout.fillHeight: true
                Layout.fillWidth: true
                spacing: 5

                // ---- load, loop in / out / exit and key lock (touch view) -
                RowLayout {
                    Layout.fillWidth: true
                    Layout.maximumHeight: 36
                    Layout.preferredHeight: 36
                    spacing: 5
                    visible: root.touchLayout

                    LoadKey {
                        Layout.fillHeight: true
                        Layout.fillWidth: true
                        Layout.preferredWidth: 1
                    }

                    NHoldButton {
                        Layout.fillHeight: true
                        Layout.fillWidth: true
                        Layout.preferredWidth: 1
                        accent: root.accent
                        enabled: root.loaded
                        group: root.group
                        key: "loop_in"
                        text: "IN"
                    }
                    NHoldButton {
                        Layout.fillHeight: true
                        Layout.fillWidth: true
                        Layout.preferredWidth: 1
                        accent: root.accent
                        enabled: root.loaded
                        group: root.group
                        key: "loop_out"
                        text: "OUT"
                    }
                    // only leaves the running loop: it can never start one by mistake
                    NButton {
                        Layout.fillHeight: true
                        Layout.fillWidth: true
                        Layout.preferredWidth: 1
                        accent: root.accent
                        enabled: loopEnabledControl.value > 0
                        lit: enabled
                        text: "EXIT"

                        onDown: reloopControl.trigger()
                    }
                    LockKey {
                        Layout.fillHeight: true
                        Layout.fillWidth: true
                        Layout.preferredWidth: 1
                    }
                }

                // ---- transport at the left, pad modes and pads ------------
                GridLayout {
                    Layout.fillHeight: true
                    Layout.fillWidth: true
                    columnSpacing: 8
                    columns: 2
                    rowSpacing: 5

                    NS2Panel {
                        id: s2Panel

                        Layout.column: 1
                        Layout.fillHeight: true
                        Layout.fillWidth: true
                        Layout.row: 0
                        Layout.rowSpan: 2
                        accent: root.accent
                        group: root.group
                        trackLoaded: root.loaded
                        visible: root.s2Layout
                    }
                    NModeRow {
                        id: modeRow

                        eqButton: root.touchLayout
                        visible: !root.s2Layout

                        onEqRequested: MixerState.toggleEq(root.group)

                        Layout.column: root.touchLayout ? 0 : 1
                        Layout.columnSpan: root.touchLayout ? 2 : 1
                        Layout.fillWidth: true
                        Layout.maximumHeight: root.touchLayout ? 36 : 42
                        Layout.preferredHeight: root.touchLayout ? 36 : 42
                        Layout.row: 0
                        accent: root.accent
                    }
                    ColumnLayout {
                        Layout.column: 0
                        Layout.fillHeight: true
                        Layout.maximumWidth: root.touchLayout ? 62 : 74
                        Layout.preferredWidth: root.touchLayout ? 62 : 74
                        Layout.row: root.touchLayout ? 1 : 0
                        Layout.rowSpan: root.touchLayout ? 1 : 2
                        spacing: 8

                        NHoldButton {
                            Layout.fillHeight: true
                            Layout.fillWidth: true
                            Layout.preferredHeight: 1
                            accent: root.accent
                            fontSize: 16
                            group: root.group
                            key: "cue_default"
                            text: "CUE"
                        }
                        NButton {
                            Layout.fillHeight: true
                            Layout.fillWidth: true
                            Layout.preferredHeight: 1
                            accent: root.accent
                            enabled: root.loaded
                            lit: true

                            onDown: playControl.value = playControl.value > 0 ? 0 : 1

                            Column {
                                anchors.centerIn: parent
                                spacing: 2

                                // drawn: the phone's font has no play / pause glyphs
                                Shape {
                                    anchors.horizontalCenter: parent.horizontalCenter
                                    height: 18
                                    width: 24

                                    ShapePath {
                                        fillColor: "#f2f5f7"
                                        startX: 1
                                        startY: 1
                                        strokeColor: "transparent"

                                        PathLine { x: 14; y: 9 }
                                        PathLine { x: 1; y: 17 }
                                        PathLine { x: 1; y: 1 }
                                    }
                                    ShapePath {
                                        fillColor: "transparent"
                                        strokeColor: "#f2f5f7"
                                        strokeWidth: 2.5

                                        PathMove { x: 17; y: 1 }
                                        PathLine { x: 17; y: 17 }
                                        PathMove { x: 22; y: 1 }
                                        PathLine { x: 22; y: 17 }
                                    }
                                }
                                Text {
                                    anchors.horizontalCenter: parent.horizontalCenter
                                    color: "#f2f5f7"
                                    font.bold: true
                                    font.family: Theme.fontFamily
                                    font.pixelSize: 12
                                    text: playControl.value > 0 ? Lang.t("PAUSE", "PAUSA") : "PLAY"
                                }
                            }
                        }
                    }
                    NPads {
                        visible: !root.s2Layout
                        Layout.column: 1
                        Layout.fillHeight: true
                        Layout.fillWidth: true
                        Layout.row: 1
                        accent: root.accent
                        group: root.group
                        armed: modeRow.armed
                        mode: modeRow.mode
                        shifted: modeRow.shifted
                        trackLoaded: root.loaded

                        onArmedUsed: modeRow.armed = false
                        onLoopRequested: number => {
                            modeRow.shifted = false;
                            root.loopSavePad = number;
                        }
                    }
                }
            }

        }
    }

            // ---- tempo lane, fenced off from the pads (touch view): whole height -
            Rectangle {
                Layout.fillHeight: true
                Layout.preferredWidth: 1
                color: "#333c47"
                visible: root.touchLayout
            }
            ColumnLayout {
                Layout.fillHeight: true
                Layout.maximumWidth: 44
                Layout.preferredWidth: 44
                spacing: 4
                visible: root.touchLayout

                SyncKey {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 36
                }
                QuantizeKey {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 30
                }
                NFader {
                    Layout.fillHeight: true
                    Layout.fillWidth: true
                    accent: root.accent
                    centerMark: true
                    group: root.group
                    handleLength: 34
                    key: "rate"
                    resetOnDoubleTap: true
                }
                // double tap here or on the fader: back to the original speed
                Text {
                    Layout.fillWidth: true
                    color: "#f2f5f7"
                    font.bold: true
                    font.family: Theme.fontFamily
                    font.pixelSize: 11
                    horizontalAlignment: Text.AlignHCenter
                    lineHeight: 0.9
                    text: "TEMPO\n" + ((rateRatioControl.value - 1) * 100).toFixed(1) + "%"

                    TapHandler {
                        onDoubleTapped: rateControl.reset()
                    }
                }
            }
    }
}
