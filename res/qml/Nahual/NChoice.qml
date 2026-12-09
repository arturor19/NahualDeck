import QtQuick
import QtQuick.Layouts

/// A row of options of the settings window, one of them selected.
RowLayout {
    id: root

    property color accent: "#6a9fd8"
    // [{"value": ..., "label": ...}]
    property var options: []
    property var value
    property string name: ""

    signal picked(var value)

    spacing: 6

    Repeater {
        model: root.options

        NButton {
            required property var modelData

            Layout.fillWidth: true
            Layout.preferredHeight: 44
            Layout.preferredWidth: 1
            accent: root.accent
            glow: false
            objectName: root.name + "_" + modelData.value
            solid: root.value === modelData.value
            text: modelData.label

            onTapped: root.picked(modelData.value)
        }
    }
}
