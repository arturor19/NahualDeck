import Qt5Compat.GraphicalEffects
import QtQuick 2
import QtQuick.Controls 2
import "Theme"

// NOTE: this button is instantiated dozens of times. It used to stack a DropShadow,
// two InnerShadows, a Glow and a ColorOverlay on every instance (5 shader-effect
// nodes each). On a phone the Qt render thread spent most of its time walking and
// drawing those nodes, so the look is now flat (Rectangle + border) and the icon
// tint is only created for buttons that really have an icon.
AbstractButton {
    id: root

    property color activeColor: Theme.buttonActiveColor
    property bool highlight: false
    property color normalColor: Theme.buttonNormalColor
    property color pressedColor: activeColor

    implicitHeight: 26
    implicitWidth: 52

    background: Item {
        anchors.fill: parent

        Rectangle {
            id: backgroundImage

            anchors.fill: parent
            border.color: "#353535"
            border.width: 1
            color: '#2B2B2B'
            radius: 2
        }
    }
    contentItem: Item {
        anchors.fill: parent

        Label {
            id: label

            anchors.fill: parent
            color: root.normalColor
            font.bold: true
            font.capitalization: Font.AllUppercase
            font.family: Theme.fontFamily
            font.pixelSize: Theme.buttonFontPixelSize
            horizontalAlignment: Text.AlignHCenter
            text: root.text
            verticalAlignment: Text.AlignVCenter
            visible: root.text != null
        }
        Loader {
            anchors.centerIn: parent
            height: icon.height
            width: icon.width

            active: icon.source != null && icon.source.toString() !== ""

            sourceComponent: Item {
                Image {
                    id: image

                    anchors.fill: parent
                    asynchronous: true
                    fillMode: Image.PreserveAspectFit
                    source: icon.source
                    visible: false
                }
                ColorOverlay {
                    anchors.fill: image
                    antialiasing: true
                    color: root.normalColor
                    source: image
                }
            }
        }
    }
    states: [
        State {
            name: "pressed"
            when: root.pressed

            PropertyChanges {
                color: root.checked ? "#3a60be" : Theme.darkGray3
                target: backgroundImage
            }
            PropertyChanges {
                color: root.pressedColor
                target: label
            }
        },
        State {
            name: "active"
            when: (root.highlight || root.checked) && !root.pressed

            PropertyChanges {
                color: "#2D4EA1"
                target: backgroundImage
            }
            PropertyChanges {
                color: root.activeColor
                target: label
            }
        },
        State {
            name: "inactive"
            when: !root.checked && !root.highlight && !root.pressed

            PropertyChanges {
                color: root.normalColor
                target: label
            }
        }
    ]
}
