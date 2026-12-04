import "../Theme"
import "EqCut.mjs" as EqCut
import Mixxx 1.0 as Mixxx
import QtQuick
import QtQuick.Layouts

/// The panel that covers the pads of one console deck: short faders side by side, for the
/// equalizer (with a loudspeaker button that cuts each band) or for gain and effect. The
/// mixer, the tempo and the transport stay free beside and below it.
Rectangle {
    id: root

    required property color accent
    required property string title
    // [{label, group, key, cut, center}]
    required property var bands

    signal closed

    border.color: accent
    border.width: 2
    color: "#101318" // opaque: nothing underneath shows or is touched
    radius: 12

    MouseArea {
        anchors.fill: parent
    }
    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 6
        spacing: 4

        RowLayout {
            Layout.fillWidth: true

            Text {
                Layout.fillWidth: true
                color: root.accent
                font.bold: true
                font.family: Theme.fontFamily
                font.pixelSize: 13
                text: root.title
            }
            NButton {
                Layout.preferredHeight: 34
                Layout.preferredWidth: 48
                accent: "#8b96a3"
                objectName: "consolePanelClose"
                radius: 9
                text: "✕"

                onTapped: root.closed()
            }
        }
        RowLayout {
            Layout.fillHeight: true
            Layout.fillWidth: true
            spacing: 6

            Repeater {
                model: root.bands

                ColumnLayout {
                    id: band

                    required property var modelData

                    Layout.fillHeight: true
                    Layout.fillWidth: true
                    Layout.preferredWidth: 1
                    spacing: 6

                    Mixxx.ControlProxy {
                        id: control

                        group: band.modelData.group
                        key: band.modelData.key
                    }
                    Text {
                        Layout.alignment: Qt.AlignHCenter
                        color: "#aab4bf"
                        font.bold: true
                        font.family: Theme.fontFamily
                        font.pixelSize: 12
                        text: band.modelData.label
                    }
                    NFader {
                        Layout.fillHeight: true
                        Layout.fillWidth: true
                        accent: root.accent
                        centerMark: band.modelData.center
                        fill: true
                        group: band.modelData.group
                        handleLength: 26
                        handleWidth: 52
                        key: band.modelData.key
                        resetOnDoubleTap: true
                    }
                    NButton {
                        readonly property bool isCut: band.modelData.cut && EqCut.isCut(control)

                        Layout.alignment: Qt.AlignHCenter
                        Layout.preferredHeight: 42
                        Layout.preferredWidth: Math.min(84, band.width)
                        accent: isCut ? "#ff4d57" : "#8b96a3"
                        glow: isCut
                        objectName: "cut_" + band.modelData.label
                        radius: 10
                        solid: isCut
                        visible: band.modelData.cut

                        onDown: EqCut.toggle(control)

                        NSpeakerIcon {
                            anchors.centerIn: parent
                            cut: parent.parent.isCut
                            height: 22
                            width: 29
                        }
                    }
                }
            }
        }
    }
}
