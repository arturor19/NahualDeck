import "../Lang"
import "../Picker"
import Mixxx 1.0 as Mixxx
import QtQuick

/// One pad of the sample bank shared by both decks ([Sampler1] to [Sampler8], see
/// src/mixer/padsamples.h). Empty: tap to choose its audio. Loaded: plays from the
/// start on every touch. While deleting, a tap removes the sample from the pad (the
/// audio file is not deleted).
NButton {
    id: root

    property color baseAccent: "#62c4b0"
    property color deleteColor: "#e0606a"
    property bool deleting: false
    // taken when the finger goes down: only a touch that started while deleting deletes
    property bool erasing: false
    readonly property bool loaded: loadedControl.value > 0
    required property int number // 1-8
    readonly property var player: Mixxx.PlayerManager.getPlayer(root.samplerGroup)
    readonly property bool playing: playControl.value > 0
    readonly property string samplerGroup: "[Sampler" + root.number + "]"

    signal sampleDeleted

    function sampleName() {
        const track = root.player ? root.player.currentTrack : null;
        if (!track)
            return String(root.number);
        if (track.title !== "")
            return track.title;
        const file = decodeURIComponent(String(track.trackLocationUrl).split("/").pop());
        return file.replace(/\.[^.]*$/, "");
    }

    accent: root.deleting && root.loaded ? root.deleteColor : root.baseAccent
    fontSize: 12
    glow: root.playing || (root.deleting && root.loaded)
    lit: root.playing
    radius: 10
    text: root.loaded ? root.sampleName() : String(root.number) + "  +"
    textColor: root.loaded ? "#f2f5f7" : "#8b96a2"

    onDown: {
        root.erasing = root.deleting;
        if (!root.erasing && root.loaded)
            playStart.value = 1;
    }
    onTapped: {
        if (root.erasing) {
            if (root.loaded) {
                // a playing sampler refuses to eject
                playControl.value = 0;
                ejectControl.value = 1;
                ejectControl.value = 0;
                root.sampleDeleted();
            }
        } else if (!root.loaded) {
            PickerState.openFor(root.samplerGroup);
        }
    }
    onUp: playStart.value = 0

    Mixxx.ControlProxy {
        id: loadedControl

        group: root.samplerGroup
        key: "track_loaded"
    }
    Mixxx.ControlProxy {
        id: playControl

        group: root.samplerGroup
        key: "play"
    }
    Mixxx.ControlProxy {
        id: playStart

        group: root.samplerGroup
        key: "start_play"
    }
    Mixxx.ControlProxy {
        id: ejectControl

        group: root.samplerGroup
        key: "eject"
    }
}
