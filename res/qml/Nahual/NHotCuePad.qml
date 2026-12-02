import ".." as Skin
import "../Lang"
import "../Theme"
import Mixxx 1.0 as Mixxx
import QtQuick

/// One hot cue: tap to set or play it. While deleting (armed from the HOT CUE button) a
/// tap on a pad that has a cue clears it, without ever jumping to it. With SHIFT on, a
/// tap on an empty pad marks the position and asks for the length of a loop to save
/// there (NLoopSaveSheet); tapping the pad later plays that loop.
NButton {
    id: root

    required property string group
    required property int number
    required property color baseAccent
    required property bool trackLoaded
    required property bool deleting
    property bool shifting: false
    property color deleteColor: "#e0606a"
    readonly property bool erasable: deleting && behavior.isSet
    // a saved loop (Mixxx cue type 4)
    readonly property bool isLoop: behavior.isSet && typeControl.value === 4
    readonly property bool loopable: shifting && !deleting && !behavior.isSet
    property color loopColor: "#7fd6c2"
    // the number with the loop icon under it: the pads are too narrow for the word
    readonly property bool showsLoop: !erasable && (loopable || isLoop)
    // what the touch in progress started as: it is decided when the finger goes down, so
    // arming the deletion with another finger cannot change it
    property bool playing: false
    property bool erasing: false

    signal cueDeleted
    /// SHIFT + empty pad: the start is marked, the length has to be chosen
    signal loopRequested

    accent: erasable ? deleteColor : loopable ? loopColor : baseAccent
    // while deleting, empty pads do nothing so that no cue is set by mistake
    enabled: trackLoaded && (!deleting || behavior.isSet)
    fontSize: 17
    glow: behavior.isSet || loopable
    lit: behavior.isSet
    radius: 10
    text: erasable ? number + " " + Lang.t("DEL", "BORRAR") : showsLoop ? "" : number

    onDown: {
        erasing = erasable;
        if (loopable) {
            playing = false;
            markControl.trigger();
            root.loopRequested();
            return;
        }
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

    Column {
        anchors.centerIn: parent
        spacing: 1
        visible: root.showsLoop

        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            color: root.textColor
            font.bold: true
            font.family: Theme.fontFamily
            font.pixelSize: 15
            text: root.number
        }
        NLoopIcon {
            anchors.horizontalCenter: parent.horizontalCenter
            color: root.loopable ? root.loopColor : root.textColor
            height: 16
            objectName: "loopIcon"
            width: 18
        }
    }
    Mixxx.ControlProxy {
        id: markControl

        group: root.group
        key: "hotcue_loop_mark"
    }
    Mixxx.ControlProxy {
        id: typeControl

        group: root.group
        key: "hotcue_" + root.number + "_type"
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
