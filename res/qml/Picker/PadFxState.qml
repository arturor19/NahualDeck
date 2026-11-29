pragma Singleton
import QtQuick

/// Which PAD FX pad is being edited (see Nahual/NPadFxSheet.qml).
QtObject {
    id: root

    /// 1-16 while the editor is open, 0 otherwise
    property int pad: 0
    /// deck whose pad was tapped: the one that "hold to test" plays on
    property string group: ""

    function openFor(deckGroup, padNumber) {
        PickerState.close();
        group = deckGroup;
        pad = padNumber;
    }
    function close() {
        pad = 0;
    }
}
