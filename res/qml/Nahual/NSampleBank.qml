pragma ComponentBehavior: Bound

import "../Lang"
import "../Theme"
import Mixxx 1.0 as Mixxx
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

/// SAMPLER mode: the eight shared sample pads, plus STOP (all samples) and the volume
/// of the whole bank.
RowLayout {
    id: root

    property color deleteColor: "#e0606a"
    property bool deleting: false

    signal sampleDeleted

    spacing: 6

    GridLayout {
        Layout.fillHeight: true
        Layout.fillWidth: true
        columnSpacing: 6
        columns: 4
        rowSpacing: 5

        Repeater {
            model: 8

            NSamplePad {
                required property int index

                Layout.fillHeight: true
                Layout.fillWidth: true
                Layout.preferredHeight: 1
                Layout.preferredWidth: 1
                deleteColor: root.deleteColor
                deleting: root.deleting
                number: index + 1

                onSampleDeleted: root.sampleDeleted()
            }
        }
    }
    ColumnLayout {
        Layout.fillHeight: true
        Layout.maximumWidth: 46
        Layout.preferredWidth: 46
        spacing: 5

        NButton {
            id: stopButton

            Layout.fillHeight: true
            Layout.fillWidth: true
            Layout.preferredHeight: 1
            accent: root.deleteColor
            fontSize: 11
            radius: 10
            text: "STOP"

            onDown: {
                for (let i = 0; i < samplers.count; ++i)
                    samplers.objectAt(i).value = 0;
            }

            Instantiator {
                id: samplers

                model: 8

                delegate: Mixxx.ControlProxy {
                    required property int index

                    group: "[Sampler" + (index + 1) + "]"
                    key: "play"
                }
            }
        }
        NButton {
            id: volumeButton

            Layout.fillHeight: true
            Layout.fillWidth: true
            Layout.preferredHeight: 1
            accent: "#62c4b0"
            fontSize: 11
            lit: volumePopup.visible
            radius: 10
            text: "VOL\n" + Math.round(volumeControl.parameter * 100)

            onTapped: volumePopup.visible ? volumePopup.close() : volumePopup.open()

            Mixxx.ControlProxy {
                id: volumeControl

                group: "[NdSamples]"
                key: "volume"
            }
            Popup {
                id: volumePopup

                height: 66
                padding: 10
                width: 250
                x: volumeButton.width - width
                y: -height - 6

                background: Rectangle {
                    border.color: "#62c4b0"
                    border.width: 2
                    color: "#f5101318"
                    radius: 12
                }
                contentItem: ColumnLayout {
                    spacing: 2

                    Text {
                        color: "#b8c2cc"
                        font.family: Theme.fontFamily
                        font.pixelSize: 12
                        text: Lang.t("Sample volume", "Volumen de samples")
                    }
                    Slider {
                        Layout.fillWidth: true
                        from: 0
                        to: 1
                        value: volumeControl.parameter

                        onMoved: volumeControl.parameter = value
                    }
                }
            }
        }
    }
}
