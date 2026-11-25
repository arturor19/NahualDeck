import "." as Skin
import QtQuick 2.12
import QtQuick.Shapes
import "Theme"

/// Headphone monitor (PFL) toggle drawn as a headphone icon instead of text.
Skin.ControlButton {
    id: root

    activeColor: Theme.pflActiveButtonColor
    key: "pfl"
    toggleable: true

    contentItem: Item {
        id: headphoneIcon

        readonly property color iconColor: root.highlight ? Theme.pflActiveButtonColor : Theme.lightGray3

        anchors.fill: parent

        // headband
        Shape {
            anchors.centerIn: parent
            antialiasing: true
            height: 20
            layer.enabled: true
            layer.samples: 4
            width: 20

            ShapePath {
                capStyle: ShapePath.RoundCap
                fillColor: "transparent"
                startX: 3.5
                startY: 12
                strokeColor: headphoneIcon.iconColor
                strokeWidth: 2.2

                PathArc {
                    radiusX: 6.5
                    radiusY: 8
                    x: 16.5
                    y: 12
                }
            }
        }
        // ear cups
        Rectangle {
            anchors.left: parent.left
            anchors.leftMargin: 4
            anchors.verticalCenter: parent.verticalCenter
            anchors.verticalCenterOffset: 3
            color: headphoneIcon.iconColor
            height: 8
            radius: 2
            width: 5
        }
        Rectangle {
            anchors.right: parent.right
            anchors.rightMargin: 4
            anchors.verticalCenter: parent.verticalCenter
            anchors.verticalCenterOffset: 3
            color: headphoneIcon.iconColor
            height: 8
            radius: 2
            width: 5
        }
    }
}
