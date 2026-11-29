pragma Singleton
import QtQuick

/// Which deck the beat grid editor is open for (see Nahual/NBeatEditor.qml).
QtObject {
    id: root

    /// "[Channel1]" or "[Channel2]" while the editor is open, "" otherwise
    property string group: ""

    function openFor(deckGroup) {
        PickerState.close();
        PadFxState.close();
        group = deckGroup;
    }
    function close() {
        group = "";
    }
}
