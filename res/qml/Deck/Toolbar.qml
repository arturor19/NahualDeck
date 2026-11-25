import Mixxx 1.0 as Mixxx
import QtQuick.Shapes
import QtQuick 2.12
import ".." as Skin
import "../Picker"
import "../Theme"

Item {
    id: root

    property color buttonColor: trackLoadedControl.value > 0 ? Theme.buttonActiveColor : Theme.buttonDisableColor
    required property string group

    Mixxx.ControlProxy {
        id: trackLoadedControl

        group: root.group
        key: "track_loaded"
    }
    Skin.ControlButton {
        id: reverseButton

        activeColor: Theme.deckActiveColor
        group: root.group
        implicitHeight: 22
        implicitWidth: 22
        key: "reverse"

        contentItem: Shape {
            anchors.fill: parent
            antialiasing: true
            layer.enabled: true
            layer.samples: 4

            ShapePath {
                fillColor: root.buttonColor
                startX: 5
                startY: 11
                strokeColor: 'transparent'

                PathLine {
                    x: 20
                    y: 4
                }
                PathLine {
                    x: 20
                    y: 18
                }
                PathLine {
                    x: 5
                    y: 11
                }
            }
        }
    }
    // Quantize on/off: magnet icon, green and with a blue background while active.
    Skin.ControlButton {
        id: quantizeButton

        activeColor: Theme.green
        anchors.right: beatgridButton.left
        anchors.rightMargin: 5
        group: root.group
        implicitHeight: 22
        implicitWidth: 26
        key: "quantize"
        toggleable: true
        visible: beatgridButton.visible

        contentItem: Item {
            id: magnetIcon

            readonly property color iconColor: quantizeButton.highlight ? Theme.green : Theme.lightGray2

            anchors.fill: parent

            Shape {
                anchors.centerIn: parent
                antialiasing: true
                height: 18
                layer.enabled: true
                layer.samples: 4
                width: 18

                ShapePath {
                    capStyle: ShapePath.FlatCap
                    fillColor: "transparent"
                    startX: 4
                    startY: 3
                    strokeColor: magnetIcon.iconColor
                    strokeWidth: 3.2

                    PathLine {
                        x: 4
                        y: 9
                    }
                    PathArc {
                        direction: PathArc.Counterclockwise
                        radiusX: 5
                        radiusY: 5
                        x: 14
                        y: 9
                    }
                    PathLine {
                        x: 14
                        y: 3
                    }
                }
                // pole tips
                ShapePath {
                    fillColor: "transparent"
                    startX: 4
                    startY: 3
                    strokeColor: quantizeButton.highlight ? "#ffffff" : Theme.lightGray3
                    strokeWidth: 3.2

                    PathLine {
                        x: 4
                        y: 5
                    }
                }
                ShapePath {
                    fillColor: "transparent"
                    startX: 14
                    startY: 3
                    strokeColor: quantizeButton.highlight ? "#ffffff" : Theme.lightGray3
                    strokeWidth: 3.2

                    PathLine {
                        x: 14
                        y: 5
                    }
                }
            }
        }
    }
    // Load: tray with a down arrow. Opens the song browser for this deck.
    Skin.Button {
        id: loadButton

        anchors.right: quantizeButton.left
        anchors.rightMargin: 5
        implicitHeight: 22
        implicitWidth: 26
        visible: beatgridButton.visible

        contentItem: Shape {
            anchors.fill: parent
            antialiasing: true
            layer.enabled: true
            layer.samples: 4

            ShapePath {
                capStyle: ShapePath.RoundCap
                fillColor: "transparent"
                joinStyle: ShapePath.RoundJoin
                startX: 13
                startY: 3
                strokeColor: Theme.buttonActiveColor
                strokeWidth: 2.2

                PathLine {
                    x: 13
                    y: 12
                }
            }
            ShapePath {
                capStyle: ShapePath.RoundCap
                fillColor: "transparent"
                joinStyle: ShapePath.RoundJoin
                startX: 9
                startY: 8.5
                strokeColor: Theme.buttonActiveColor
                strokeWidth: 2.2

                PathLine {
                    x: 13
                    y: 12.5
                }
                PathLine {
                    x: 17
                    y: 8.5
                }
            }
            ShapePath {
                capStyle: ShapePath.RoundCap
                fillColor: "transparent"
                joinStyle: ShapePath.RoundJoin
                startX: 7
                startY: 14
                strokeColor: Theme.buttonActiveColor
                strokeWidth: 2.2

                PathLine {
                    x: 7
                    y: 18
                }
                PathLine {
                    x: 19
                    y: 18
                }
                PathLine {
                    x: 19
                    y: 14
                }
            }
        }

        onClicked: PickerState.openFor(root.group)
    }
    Skin.Button {
        id: beatgridButton

        anchors.right: parent.right
        anchors.rightMargin: 5
        implicitHeight: 22
        text: "Beatgrid"
        visible: root.width > 165

        onClicked: gridSheet.open()
    }
    BeatgridSheet {
        id: gridSheet

        group: root.group
    }
}
