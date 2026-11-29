import ".." as Skin
import "../Lang"
import Mixxx 1.0 as Mixxx
import QtQuick

/// One hot cue: tap to set or play it. While deleting (armed from the HOT CUE button) a
/// tap on a pad that has a cue clears it, without ever jumping to it.
NButton {
    id: root

    required property string group
    required property int number
    required property color baseAccent
    required property bool trackLoaded
    required property bool deleting
    property color deleteColor: "#e0606a"
    readonly property bool erasable: deleting && behavior.isSet
    // what the touch in progress started as: it is decided when the finger goes down, so
    // arming the deletion with another finger cannot change it
    property bool playing: false
    property bool erasing: false

    signal cueDeleted

    accent: erasable ? deleteColor : baseAccent
    // while deleting, empty pads do nothing so that no cue is set by mistake
    enabled: trackLoaded && (!deleting || behavior.isSet)
    fontSize: 17
    glow: behavior.isSet
    lit: behavior.isSet
    radius: 10
    text: erasable ? number + " " + Lang.t("DEL", "BORRAR") : number

    onDown: {
        erasing = erasable;
        playing = !deleting;
        if (playing)
            behavior.pressPrimary();
    }
    onTapped: {
        if (erasing && erasable) {
            clearControl.trigger();
            root.cueDeleted();
        }
    }
    onUp: {
        if (playing) {
            behavior.releasePrimary();
            playing = false;
        }
    }

    Mixxx.ControlProxy {
        id: clearControl

        group: root.group
        key: "hotcue_" + root.number + "_clear"
    }
    Skin.HotcueButtonBehavior {
        id: behavior

        group: root.group
        handlePointerInput: false
        hotcueNumber: root.number
    }
}
