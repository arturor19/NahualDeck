pragma Singleton
import QtQuick

/// What the touch mixer and the decks beside it share.
QtObject {
    id: root

    // SHIFT of each deck: while it is on, tapping H, M or L cuts that band
    property bool shift1: false
    property bool shift2: false
    /// the big equalizer of each deck is open on its own: opening one never closes the other
    property bool eq1: false
    property bool eq2: false

    function shifted(group) {
        return group === "[Channel2]" ? root.shift2 : root.shift1;
    }
    function eqOpen(group) {
        return group === "[Channel2]" ? root.eq2 : root.eq1;
    }
    function toggleEq(group) {
        if (group === "[Channel2]")
            root.eq2 = !root.eq2;
        else
            root.eq1 = !root.eq1;
    }
    /// closes the equalizer of one deck, or of both when no deck is given
    function closeEq(group) {
        if (group === undefined || group === "[Channel1]")
            root.eq1 = false;
        if (group === undefined || group === "[Channel2]")
            root.eq2 = false;
    }
}
