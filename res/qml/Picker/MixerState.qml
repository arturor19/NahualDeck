pragma Singleton
import QtQuick

/// What the touch mixer and the decks beside it share.
QtObject {
    id: root

    // SHIFT of each deck: while it is on, tapping H, M or L cuts that band
    property bool shift1: false
    property bool shift2: false
    /// "[Channel1]" or "[Channel2]" while the big equalizer is open, "" otherwise
    property string eqGroup: ""

    function shifted(group) {
        return group === "[Channel2]" ? root.shift2 : root.shift1;
    }
    function toggleEq(group) {
        root.eqGroup = root.eqGroup === group ? "" : group;
    }
    function closeEq() {
        root.eqGroup = "";
    }
}
