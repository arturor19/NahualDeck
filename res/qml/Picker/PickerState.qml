pragma Singleton
import QtQuick

/// Shared state of the track picker overlay (see TrackPicker.qml).
/// When `enabled`, pressing LOAD on a controller opens the picker for that deck
/// instead of loading the selected library track right away.
QtObject {
    id: root

    property bool enabled: true
    /// "[Channel1]".."[Channel4]" while the picker is open, "" otherwise
    property string group: ""
    readonly property bool active: group !== ""

    signal reanalyzeRequested(string deckGroup)

    function openFor(deckGroup) {
        group = deckGroup;
    }
    function close() {
        group = "";
    }
}
