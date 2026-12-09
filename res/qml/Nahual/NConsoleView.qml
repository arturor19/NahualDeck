import ".." as Skin
import "../Lang"
import "../Picker"
import "../Theme"
import Mixxx 1.0 as Mixxx
import QtQuick
import QtQuick.Layouts

/// The console view, for tablets and touch laptops: a short top bar, tall waveforms, and
/// below them the two decks with the mixer between. Everything used while mixing is big
/// and always in the same place.
Rectangle {
    id: root

    readonly property color accent1: NdTheme.accent1
    readonly property color accent2: NdTheme.accent2
    readonly property color brand: NdTheme.brand
    readonly property bool wide: width >= 1200
    // gain and effect panels of both decks
    property bool fxOpen1: false
    property bool fxOpen2: false

    /// ⋯ : show or hide the bar with view, volumes, effects and audio
    signal toolbarRequested

    color: "#0b0d10"
    Component.onDestruction: MixerState.closeEq()

    component TrackKey: NButton {
        id: trackKey

        required property string group
        // kept in a property: a player asked for and dropped stops telling its changes
        readonly property var deckPlayer: Mixxx.PlayerManager.getPlayer(group)
        readonly property var track: deckPlayer.currentTrack
        readonly property bool loaded: loadedControl.value > 0

        function remaining() {
            const s = Math.max(0, Math.round(durationControl.value * (1 - positionControl.value)));
            return "−" + Math.floor(s / 60) + ":" + String(s % 60).padStart(2, "0");
        }

        Layout.fillHeight: true
        Layout.fillWidth: true
        Layout.preferredWidth: 1

        onTapped: PickerState.openFor(group)

        Mixxx.ControlProxy {
            id: loadedControl

            group: trackKey.group
            key: "track_loaded"
        }
        Mixxx.ControlProxy {
            id: durationControl

            group: trackKey.group
            key: "duration"
        }
        Mixxx.ControlProxy {
            id: positionControl

            group: trackKey.group
            key: "playposition"
        }
        // the whole song behind the title: how far it is and what is coming
        Skin.WaveformOverview {
            anchors.fill: parent
            anchors.margins: 4
            enabled: false
            group: trackKey.group
            opacity: 0.4
            visible: trackKey.loaded
        }
        Text {
            anchors.fill: parent
            anchors.margins: 8
            color: "#f2f5f7"
            elide: Text.ElideRight
            font.bold: true
            font.family: Theme.fontFamily
            font.pixelSize: 15
            horizontalAlignment: Text.AlignHCenter
            style: Text.Outline
            styleColor: "#101318"
            text: trackKey.loaded && trackKey.track ? (trackKey.track.title || Lang.t("Untitled", "Sin título")) + "   " + trackKey.remaining() : Lang.t("Load a song  +", "Cargar canción  +")
            textFormat: Text.PlainText
            verticalAlignment: Text.AlignVCenter
        }
    }
    component GridKey: NButton {
        id: gridKey

        required property string group

        Layout.fillHeight: true
        Layout.preferredWidth: 52
        enabled: gridLoaded.value > 0
        fontSize: 18
        text: "▥"

        onTapped: BeatEditState.openFor(group)

        Mixxx.ControlProxy {
            id: gridLoaded

            group: gridKey.group
            key: "track_loaded"
        }
    }
    component Lane: Item {
        id: lane

        required property string group
        required property color accent

        Layout.fillHeight: true
        Layout.fillWidth: true
        Layout.preferredHeight: 1

        Skin.WaveformDisplay {
            anchors.fill: parent
            group: lane.group
        }
        Skin.BendArrows {
            accent: lane.accent
            anchors.fill: parent
            buttonWidth: 48
            group: lane.group
        }
    }
    // listen to a deck in the headphones before bringing it into the mix
    component CueKey: NButton {
        id: cueKey

        required property string group
        readonly property bool on: pflControl.value > 0

        Layout.fillWidth: true
        Layout.preferredHeight: 46
        Layout.preferredWidth: 1
        glow: on
        solid: on

        onTapped: pflControl.value = on ? 0 : 1

        Mixxx.ControlProxy {
            id: pflControl

            group: cueKey.group
            key: "pfl"
        }
        NHeadphonesIcon {
            anchors.centerIn: parent
            color: cueKey.on ? "#0b0d10" : "#f2f5f7"
            height: 22
            width: 26
        }
    }
    component Side: NButton {
        Layout.fillWidth: true
        Layout.preferredHeight: 44
        Layout.preferredWidth: 1
        accent: root.brand
        fontSize: 15
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 4
        spacing: 4

        RowLayout {
            Layout.fillWidth: true
            Layout.maximumHeight: 48
            Layout.preferredHeight: 48
            spacing: 6

            TrackKey {
                accent: root.accent1
                group: "[Channel1]"
            }
            NKeyBadge {
                Layout.fillHeight: true
                Layout.preferredWidth: 52
                accent: root.accent1
                group: "[Channel1]"
                objectName: "keyBadge1"

                onTapped: deck1.keyPanelOpen = !deck1.keyPanelOpen
            }
            GridKey {
                accent: root.accent1
                group: "[Channel1]"
            }
            NButton {
                Layout.fillHeight: true
                Layout.preferredWidth: 68
                accent: root.brand
                fontSize: 22
                objectName: "consoleMore"
                text: "⋯"

                onTapped: root.toolbarRequested()
            }
            NButton {
                Layout.fillHeight: true
                Layout.preferredWidth: 68
                accent: root.brand
                fontSize: 20
                objectName: "consoleSettings"
                text: "⚙"

                onTapped: NdSettings.open = true
            }
            GridKey {
                accent: root.accent2
                group: "[Channel2]"
            }
            NKeyBadge {
                Layout.fillHeight: true
                Layout.preferredWidth: 52
                accent: root.accent2
                group: "[Channel2]"
                objectName: "keyBadge2"

                onTapped: deck2.keyPanelOpen = !deck2.keyPanelOpen
            }
            TrackKey {
                accent: root.accent2
                group: "[Channel2]"
            }
        }
        ColumnLayout {
            Layout.fillHeight: true
            Layout.fillWidth: true
            spacing: 2

            Lane {
                accent: root.accent1
                group: "[Channel1]"
            }
            Lane {
                accent: root.accent2
                group: "[Channel2]"
            }
        }
        RowLayout {
            Layout.fillWidth: true
            Layout.maximumHeight: Layout.preferredHeight
            Layout.preferredHeight: Math.min(400, Math.round(root.height * 0.6))
            spacing: 4

            NConsoleDeck {
                id: deck1

                Layout.fillHeight: true
                Layout.fillWidth: true
                Layout.preferredWidth: 1
                accent: root.accent1
                deckNumber: 1
                fxOpen: root.fxOpen1
                group: "[Channel1]"

                onFxClosed: root.fxOpen1 = false
            }
            // ---- mixer: the volumes are never covered ------------------------------
            Rectangle {
                Layout.fillHeight: true
                Layout.preferredWidth: root.wide ? 220 : 168
                border.color: "#333c47"
                border.width: 1
                color: "#14181e"
                radius: 14

                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: 6
                    spacing: 6

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 4

                        Side {
                            objectName: "consoleEq"
                            solid: MixerState.eq1 || MixerState.eq2
                            text: "EQ"

                            onTapped: {
                                const open = !(MixerState.eq1 || MixerState.eq2);
                                root.fxOpen1 = false;
                                root.fxOpen2 = false;
                                MixerState.eq1 = open;
                                MixerState.eq2 = open;
                            }
                        }
                        Side {
                            objectName: "consoleFx"
                            solid: root.fxOpen1 || root.fxOpen2
                            text: "FX"

                            onTapped: {
                                const open = !(root.fxOpen1 || root.fxOpen2);
                                MixerState.closeEq();
                                root.fxOpen1 = open;
                                root.fxOpen2 = open;
                            }
                        }
                    }
                    RowLayout {
                        Layout.fillHeight: false
                        Layout.fillWidth: true
                        spacing: 4

                        CueKey {
                            accent: root.accent1
                            group: "[Channel1]"
                            objectName: "consoleCue1"
                        }
                        CueKey {
                            accent: root.accent2
                            group: "[Channel2]"
                            objectName: "consoleCue2"
                        }
                    }
                    RowLayout {
                        Layout.fillHeight: true
                        Layout.fillWidth: true
                        spacing: 4

                        NFader {
                            Layout.fillHeight: true
                            Layout.fillWidth: true
                            accent: root.accent1
                            fill: true
                            group: "[Channel1]"
                            handleLength: 46
                            handleOnly: true
                            handleWidth: 56
                            key: "volume"
                        }
                        NLevelMeter {
                            Layout.fillHeight: true
                            Layout.preferredWidth: 7
                            accent: root.accent1
                            group: "[Channel1]"
                        }
                        NLevelMeter {
                            Layout.fillHeight: true
                            Layout.preferredWidth: 7
                            accent: root.accent2
                            group: "[Channel2]"
                        }
                        NFader {
                            Layout.fillHeight: true
                            Layout.fillWidth: true
                            accent: root.accent2
                            fill: true
                            group: "[Channel2]"
                            handleLength: 46
                            handleOnly: true
                            handleWidth: 56
                            key: "volume"
                        }
                    }
                    NFader {
                        Layout.fillWidth: true
                        Layout.preferredHeight: 46
                        accent: root.brand
                        centerMark: true
                        group: "[Master]"
                        handleLength: 56
                        key: "crossfader"
                        orientation: Qt.Horizontal
                        resetOnDoubleTap: true
                    }
                }
            }
            NConsoleDeck {
                id: deck2

                Layout.fillHeight: true
                Layout.fillWidth: true
                Layout.preferredWidth: 1
                accent: root.accent2
                deckNumber: 2
                fxOpen: root.fxOpen2
                group: "[Channel2]"

                onFxClosed: root.fxOpen2 = false
            }
        }
    }
}
