pragma ComponentBehavior: Bound

import "../Picker"
import QtQuick

/// Full screen beat grid editor of one deck: a large waveform that numbers every beat
/// (1 on the yellow bar line), dragging the grid over the hits, and the fine adjustments.
/// Opened through BeatEditState; what it needs from the engine is in
/// src/mixer/beateditor.h. The grid is saved after every change.
Loader {
    id: root

    active: BeatEditState.group !== ""
    anchors.fill: parent
    sourceComponent: editor
    z: 1050

    Component {
        id: editor

        NBeatEditorPanel {
        }
    }
}
