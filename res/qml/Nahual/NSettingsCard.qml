import QtQuick
import QtQuick.Layouts

/// One block of the settings window: a title and what goes in it.
Rectangle {
    id: root

    property color accent: "#62bfa9"
    property alias title: titleText.text
    default property alias content: body.data

    border.color: Qt.alpha(accent, 0.5)
    border.width: 1
    color: "#161b21"
    implicitHeight: column.implicitHeight + 24
    radius: 12

    ColumnLayout {
        id: column

        anchors.fill: parent
        anchors.margins: 12
        spacing: 8

        Text {
            id: titleText

            color: root.accent
            font.bold: true
            font.pixelSize: 12
        }
        ColumnLayout {
            id: body

            Layout.fillWidth: true
            spacing: 8
        }
    }
}
