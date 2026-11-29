import ".." as Skin
import "../Lang"
import "../Picker"
import "../Theme"
import Mixxx 1.0 as Mixxx
import QtQuick
import QtQuick.Layouts

/// What the beat grid editor shows for one deck (see NBeatEditor.qml). It is a file of
/// its own so that its inline components can reach the root, `panel`. It must not be
/// called `content`: every NButton has a property of that name, which would hide it.
Rectangle {
    id: panel

    // fixed while the editor exists
    readonly property string deckGroup: BeatEditState.group
    readonly property int deckNumber: deckGroup === "[Channel2]" ? 2 : 1
    readonly property color accent: deckNumber === 2 ? "#ff8a3d" : "#3d8bff"
    readonly property var deckPlayer: Mixxx.PlayerManager.getPlayer(deckGroup)
    readonly property var track: deckPlayer ? deckPlayer.currentTrack : null
    property var openedTrack: null
    property bool ready: false
    readonly property bool locked: lockControl.value > 0
    readonly property bool metronomeOn: metronomeSlot.value > 0
    readonly property var zoomLevels: [0.25, 0.5, 1, 2, 3, 5]
    property int zoomIndex: 2
    // what dragging the waveform moves: the grid, or the song as on a deck
    property bool dragGrid: true
    // a loop started here is ended on the way out
    property bool startedLoop: false
    // waiting for the second tap of the verified button
    property bool confirming: false

    function changed() {
        saveTimer.restart();
    }

    color: "#f70b0d10"

    Component.onCompleted: {
        panel.openedTrack = panel.track;
        numbersControl.value = 1;
        panel.ready = true;
    }
    Component.onDestruction: {
        previewControl.value = 0;
        numbersControl.value = 0;
        if (panel.metronomeOn)
            metronomeControl.value = 0;
        if (panel.startedLoop && loopControl.value > 0)
            loopToggle.value = 1;
        saveControl.value = 1;
    }
    // another song: this editor was for the previous one
    onTrackChanged: {
        if (panel.ready && panel.track !== panel.openedTrack)
            BeatEditState.close();
    }

    MouseArea {
        anchors.fill: parent // nothing underneath takes a touch
    }
    Timer {
        id: saveTimer

        interval: 700

        onTriggered: saveControl.value = 1
    }
    Mixxx.ControlProxy {
        id: numbersControl

        group: panel.deckGroup
        key: "beatedit_numbers"
    }
    // VerifiedGrids::Status: 0 no, 1 verified, 2 changed since, -1 could not be saved
    Mixxx.ControlProxy {
        id: verifiedControl

        group: panel.deckGroup
        key: "beatedit_verified"

        onValueChanged: panel.confirming = false
    }
    Mixxx.ControlProxy {
        id: verifyControl

        group: panel.deckGroup
        key: "beatedit_verify"
    }
    Mixxx.ControlProxy {
        id: verifiedCount

        group: "[NdBeatEdit]"
        key: "verified_count"
    }
    Timer {
        id: confirmTimer

        interval: 3000

        onTriggered: panel.confirming = false
    }
    Mixxx.ControlProxy {
        id: previewControl

        group: panel.deckGroup
        key: "beatedit_preview"
    }
    Mixxx.ControlProxy {
        id: shiftControl

        group: panel.deckGroup
        key: "beatedit_shift"
    }
    Mixxx.ControlProxy {
        id: saveControl

        group: panel.deckGroup
        key: "beatedit_save"
    }
    Mixxx.ControlProxy {
        id: metronomeControl

        group: panel.deckGroup
        key: "beatedit_metronome"
    }
    // PAD FX takes over the unit and switches the click off: show what is true
    Mixxx.ControlProxy {
        id: metronomeSlot

        group: "[EffectRack1_EffectUnit" + (panel.deckNumber + 2) + "_Effect2]"
        key: "enabled"
    }
    Mixxx.ControlProxy {
        id: playControl

        group: panel.deckGroup
        key: "play"
    }
    Mixxx.ControlProxy {
        id: bpmControl

        group: panel.deckGroup
        key: "file_bpm"
    }
    Mixxx.ControlProxy {
        id: lockControl

        group: panel.deckGroup
        key: "bpmlock"
    }
    Mixxx.ControlProxy {
        id: undoPossible

        group: panel.deckGroup
        key: "beats_undo_possible"
    }
    Mixxx.ControlProxy {
        id: loopControl

        group: panel.deckGroup
        key: "loop_enabled"
    }
    Mixxx.ControlProxy {
        id: loopToggle

        group: panel.deckGroup
        key: "beatloop_4_toggle"
    }
    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 8
        spacing: 6

        // ---- what is being edited ---------------------------------
        RowLayout {
            Layout.fillWidth: true
            Layout.maximumHeight: 34
            spacing: 8

            Rectangle {
                Layout.preferredHeight: 30
                Layout.preferredWidth: 76
                color: panel.accent
                radius: 15

                Text {
                    anchors.centerIn: parent
                    color: "#101014"
                    font.bold: true
                    font.family: Theme.fontFamily
                    font.pixelSize: 13
                    text: "DECK " + panel.deckNumber
                }
            }
            Text {
                Layout.fillWidth: true
                color: "#f2f5f7"
                elide: Text.ElideRight
                font.bold: true
                font.family: Theme.fontFamily
                font.pixelSize: 15
                text: Lang.t("Beat grid", "Rejilla de beats") + (panel.track ? " · " + panel.track.title : "")
            }
            Text {
                color: "#f2f5f7"
                font.bold: true
                font.family: Theme.fontFamily
                font.pixelSize: 17
                text: bpmControl.value.toFixed(2) + " BPM"
            }
            Key {
                Layout.fillWidth: false
                Layout.preferredWidth: 150
                accent: "#e0606a"
                lit: true
                text: Lang.t("LOCKED · UNLOCK", "BLOQUEADA · LIBERAR")
                visible: panel.locked

                // the engine toggles the lock whatever is written
                onTapped: lockControl.value = 0
            }
            // "I checked this grid and it is right": kept to study the analyzer with.
            // Two taps, so that it is never recorded by accident
            Key {
                readonly property int gridStatus: Math.round(verifiedControl.value)
                readonly property string count: " (" + Math.round(verifiedCount.value) + ")"

                Layout.fillWidth: false
                Layout.preferredWidth: 178
                accent: gridStatus < 0 ? "#e0606a" : panel.confirming || gridStatus === 2 ? "#e8c35a" : "#62c4b0"
                enabled: bpmControl.value > 0
                lit: panel.confirming
                solid: gridStatus === 1 && !panel.confirming
                text: {
                    if (panel.confirming)
                        return gridStatus === 1 ? Lang.t("TAP AGAIN TO REMOVE", "TOCA OTRA VEZ PARA QUITAR") : Lang.t("SURE? TAP AGAIN", "¿SEGURO? TOCA OTRA VEZ");
                    if (gridStatus < 0)
                        return Lang.t("COULD NOT SAVE", "NO SE PUDO GUARDAR");
                    if (gridStatus === 1)
                        return Lang.t("✓ VERIFIED", "✓ VERIFICADA") + count;
                    if (gridStatus === 2)
                        return Lang.t("CHANGED · VERIFY", "CAMBIÓ · VERIFICAR") + count;
                    return Lang.t("MARK VERIFIED", "MARCAR VERIFICADA") + count;
                }

                onTapped: {
                    if (!panel.confirming) {
                        panel.confirming = true;
                        confirmTimer.restart();
                        return;
                    }
                    panel.confirming = false;
                    verifyControl.value = gridStatus === 1 ? -1 : 1;
                    // the track itself is stored too
                    panel.changed();
                }
            }
            PulseKey {
                Layout.fillWidth: false
                Layout.preferredWidth: 96
                ctrl: "beats_undo_adjustment"
                enabled: undoPossible.value > 0
                text: Lang.t("UNDO", "DESHACER")
            }
            Key {
                Layout.fillWidth: false
                Layout.preferredWidth: 44
                accent: "#8b96a3"
                text: "✕"

                onTapped: BeatEditState.close()
            }
        }

        // ---- the waveform ------------------------------------------
        Rectangle {
            Layout.fillHeight: true
            Layout.fillWidth: true
            border.color: Qt.alpha(panel.accent, 0.6)
            border.width: 1
            color: "#101318"
            radius: 8

            Skin.WaveformDisplay {
                id: waveform

                anchors.fill: parent
                anchors.margins: 2
                fixedZoom: panel.zoomLevels[panel.zoomIndex]
                group: panel.deckGroup
            }
            // dragging here moves the grid: it is shown where the finger takes it
            // and applied when the finger lifts, as one step for undo
            MouseArea {
                property real startX: 0

                anchors.fill: waveform
                enabled: panel.dragGrid
                preventStealing: true
                visible: panel.dragGrid

                onCanceled: previewControl.value = 0
                onPositionChanged: mouse => {
                    if (!panel.locked)
                        previewControl.value = waveform.framesForPixels(mouse.x - startX);
                }
                onPressed: mouse => startX = mouse.x
                onReleased: mouse => {
                    // a tap is not a drag
                    if (panel.locked || Math.abs(mouse.x - startX) < 3) {
                        previewControl.value = 0;
                    } else {
                        shiftControl.value = waveform.framesForPixels(mouse.x - startX);
                        panel.changed();
                    }
                }
            }
            Key {
                accent: panel.accent
                height: 30
                lit: panel.dragGrid
                text: panel.dragGrid ? Lang.t("DRAG MOVES: GRID", "ARRASTRAR MUEVE: REJILLA") : Lang.t("DRAG MOVES: SONG", "ARRASTRAR MUEVE: CANCIÓN")
                width: 190
                x: 8
                y: 8

                onTapped: panel.dragGrid = !panel.dragGrid
            }
            Row {
                anchors.right: parent.right
                anchors.rightMargin: 8
                spacing: 8
                y: 8

                Key {
                    enabled: panel.zoomIndex < panel.zoomLevels.length - 1
                    fontSize: 20
                    height: 36
                    text: "−"
                    width: 48

                    onTapped: panel.zoomIndex++
                }
                Key {
                    enabled: panel.zoomIndex > 0
                    fontSize: 20
                    height: 36
                    text: "+"
                    width: 48

                    onTapped: panel.zoomIndex--
                }
            }
        }

        // ---- listen and move around ---------------------------------
        RowLayout {
            Layout.fillWidth: true
            Layout.maximumHeight: 36
            spacing: 6

            PulseKey {
                ctrl: "beatjump_4_backward"
                saves: false
                text: Lang.t("« 1 BAR", "« 1 COMPÁS")
            }
            PulseKey {
                ctrl: "beatjump_1_backward"
                saves: false
                text: "‹ 1 BEAT"
            }
            // the one to find at once: twice as wide and filled
            Key {
                Layout.preferredWidth: 2
                accent: "#62c4b0"
                fontSize: 15
                solid: true
                text: playControl.value > 0 ? Lang.t("PAUSE", "PAUSA") : "▶ PLAY"

                onDown: playControl.value = playControl.value > 0 ? 0 : 1
            }
            PulseKey {
                ctrl: "beatjump_1_forward"
                saves: false
                text: "1 BEAT ›"
            }
            PulseKey {
                ctrl: "beatjump_4_forward"
                saves: false
                text: Lang.t("1 BAR »", "1 COMPÁS »")
            }
            Key {
                lit: loopControl.value > 0
                text: Lang.t("LOOP 1 BAR", "LOOP 1 COMPÁS")

                onDown: {
                    panel.startedLoop = loopControl.value <= 0;
                    loopToggle.value = 1;
                }
                onUp: loopToggle.value = 0
            }
            Key {
                accent: panel.metronomeOn ? "#e8c35a" : panel.accent
                lit: panel.metronomeOn
                text: Lang.t("METRONOME", "METRÓNOMO")

                onTapped: metronomeControl.value = panel.metronomeOn ? 0 : 1
            }
        }
        // the click is added after the volume fader
        Text {
            Layout.fillWidth: true
            color: "#e8c35a"
            elide: Text.ElideRight
            font.bold: true
            font.family: Theme.fontFamily
            font.pixelSize: 12
            horizontalAlignment: Text.AlignHCenter
            text: Lang.t("⚠ The click goes to the MAIN output, even with the fader down", "⚠ El clic sale por la salida PRINCIPAL, aun con el fader abajo")
            visible: panel.metronomeOn
        }

        // ---- adjust --------------------------------------------------
        RowLayout {
            Layout.fillWidth: true
            spacing: 14

            Group {
                Layout.preferredWidth: 3
                title: Lang.t("BAR: where the 1 is", "COMPÁS: dónde va el 1")

                PulseKey {
                    ctrl: "beats_bar_shift_earlier"
                    text: "‹ BEAT"
                }
                PulseKey {
                    accent: "#e0606a"
                    ctrl: "beats_bar_set_here"
                    text: Lang.t("1 HERE", "1 AQUÍ")
                }
                PulseKey {
                    ctrl: "beats_bar_shift_later"
                    text: "BEAT ›"
                }
            }
            Group {
                Layout.preferredWidth: 5
                title: Lang.t("MOVE THE GRID", "MOVER LA REJILLA")

                PulseKey {
                    ctrl: "beats_translate_half_earlier"
                    enabled: !panel.locked
                    text: "‹ ½"
                }
                PulseKey {
                    ctrl: "beats_translate_earlier"
                    enabled: !panel.locked
                    text: Lang.t("‹ FINE", "‹ FINO")
                }
                PulseKey {
                    ctrl: "beats_translate_curpos"
                    enabled: !panel.locked
                    text: Lang.t("BEAT HERE", "BEAT AQUÍ")
                }
                PulseKey {
                    ctrl: "beats_translate_later"
                    enabled: !panel.locked
                    text: Lang.t("FINE ›", "FINO ›")
                }
                PulseKey {
                    ctrl: "beats_translate_half_later"
                    enabled: !panel.locked
                    text: "½ ›"
                }
            }
        }
        RowLayout {
            Layout.fillWidth: true
            spacing: 14

            Group {
                Layout.preferredWidth: 5
                title: Lang.t("GRID TEMPO (TAP: 4 times or more)", "TEMPO DE LA REJILLA (TAP: 4 veces o más)")

                PulseKey {
                    ctrl: "beats_adjust_slower"
                    enabled: !panel.locked
                    text: "BPM −"
                }
                PulseKey {
                    ctrl: "beats_adjust_faster"
                    enabled: !panel.locked
                    text: "BPM +"
                }
                PulseKey {
                    ctrl: "beats_set_halve"
                    enabled: !panel.locked
                    text: Lang.t("HALF", "MITAD")
                }
                PulseKey {
                    ctrl: "beats_set_double"
                    enabled: !panel.locked
                    text: Lang.t("DOUBLE", "DOBLE")
                }
                PulseKey {
                    ctrl: "bpm_tap"
                    enabled: !panel.locked
                    text: "TAP"
                }
            }
            Group {
                Layout.preferredWidth: 3
                title: Lang.t("AUTOMATIC", "AUTOMÁTICO")

                PulseKey {
                    ctrl: "beats_fit_to_detected"
                    enabled: !panel.locked
                    text: Lang.t("FIT TO HITS", "AJUSTAR A GOLPES")
                }
                Key {
                    enabled: !panel.locked
                    text: Lang.t("RE-ANALYZE", "REANALIZAR")

                    onTapped: {
                        PickerState.reanalyzeRequested(panel.deckGroup);
                        BeatEditState.close();
                    }
                }
            }
        }
    }

    component Group: ColumnLayout {
        id: group

        default property alias keys: row.data
        required property string title

        Layout.fillWidth: true
        spacing: 2

        Text {
            Layout.fillWidth: true
            color: "#b8c2cc"
            elide: Text.ElideRight
            font.bold: true
            font.family: Theme.fontFamily
            font.pixelSize: 11
            text: group.title
        }
        RowLayout {
            id: row

            Layout.fillWidth: true
            spacing: 5
        }
    }
    component Key: NButton {
        Layout.fillWidth: true
        Layout.preferredHeight: 36
        Layout.preferredWidth: 1
        accent: panel.accent
        fontSize: 11
        radius: 9
    }
    // presses one of the engine's buttons for the deck
    component PulseKey: Key {
        id: pulseKey

        required property string ctrl
        property bool saves: true

        onDown: pulse.value = 1
        onUp: {
            pulse.value = 0;
            if (pulseKey.saves)
                panel.changed();
        }

        Mixxx.ControlProxy {
            id: pulse

            group: panel.deckGroup
            key: pulseKey.ctrl
        }
    }
}
