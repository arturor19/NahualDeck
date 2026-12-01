import "../Lang"
import QtQuick
import QtQuick.Layouts

/// SHIFT + four pad mode buttons. Each button keeps the last function chosen on it;
/// while SHIFT is on, the four show their other function.
/// Tapping HOT CUE, SAMPLER or PAD FX while it is already the active mode arms an action
/// on one pad: the next hot cue or sample tapped is cleared, or the next PAD FX pad is
/// edited. Tapping the button again cancels.
/// With `eqButton`, SHIFT + HOT CUE shows EQ and asks for the big equalizer (eqRequested).
RowLayout {
    id: root

    required property color accent
    property int mode: 0
    // which of the two functions each button is showing (0 normal, 1 the SHIFT one)
    property var faces: [0, 0, 0, 0]
    property bool shifted: false
    property bool armed: false
    // the touch mixer has a big equalizer: the SHIFT face of HOT CUE opens it instead of
    // the KEYBOARD mode (which has no pads yet)
    property bool eqButton: false
    readonly property color deleteColor: "#e0606a"
    readonly property color editColor: "#e8c35a"
    readonly property var names: [["HOT CUE", root.eqButton ? "EQ" : "KEYBOARD"], ["PAD FX 1", "PAD FX 2"], ["BEAT JUMP", "BEAT LOOP"], ["SAMPLER", "KEY SHIFT"]]

    function isEditMode(mode) {
        return mode === 2 || mode === 3;
    }
    function canArm(mode) {
        return mode === 0 || mode === 6 || root.isEditMode(mode);
    }

    function selectMode(newMode) {
        const button = Math.floor(newMode / 2);
        const copy = root.faces.slice();
        copy[button] = newMode % 2;
        root.faces = copy;
        root.mode = newMode;
        root.shifted = false;
        root.armed = false;
    }

    signal eqRequested

    spacing: 4

    NButton {
        Layout.fillHeight: true
        Layout.preferredWidth: 48
        accent: "#e8edf2"
        fontSize: 11
        glow: root.shifted
        radius: 10
        solid: root.shifted
        text: "SHIFT"

        onTapped: {
            root.armed = false;
            root.shifted = !root.shifted;
        }
    }
    Repeater {
        model: 4

        NButton {
            required property int index
            readonly property int face: root.shifted ? 1 - root.faces[index] : root.faces[index]
            readonly property bool selected: root.mode === index * 2 + face
            readonly property bool waiting: root.armed && selected && root.canArm(root.mode)

            Layout.fillHeight: true
            Layout.fillWidth: true
            Layout.preferredWidth: 1
            accent: waiting ? (root.isEditMode(root.mode) ? root.editColor : root.deleteColor) : root.shifted && !selected ? "#e8edf2" : root.accent
            fontSize: 11
            glow: selected || root.shifted
            radius: 10
            solid: selected
            text: waiting ? root.names[index][face] + " " + (root.isEditMode(root.mode) ? Lang.t("EDIT", "EDITAR") : Lang.t("DEL", "BORRAR")) : root.names[index][face]

            onTapped: {
                if (root.eqButton && index === 0 && face === 1) {
                    // not a pad mode: an action on the mixer
                    root.shifted = false;
                    root.armed = false;
                    root.eqRequested();
                } else if (!root.shifted && selected && root.canArm(root.mode))
                    root.armed = !root.armed;
                else
                    root.selectMode(index * 2 + face);
            }
        }
    }
}
