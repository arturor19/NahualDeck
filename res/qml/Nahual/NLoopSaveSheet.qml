pragma ComponentBehavior: Bound

import "../Lang"
import "../Theme"
import Mixxx 1.0 as Mixxx
import QtQuick
import QtQuick.Layouts

/// The small window over one deck that asks how many beats the loop of a hot cue pad
/// lasts (SHIFT + empty pad). The start was marked when the pad was touched, so the song
/// can go on while choosing. The loop is only saved, not turned on. It covers this deck
/// only: the other one stays usable.
Item {
    id: sheet

    required property string group
    required property int number
    required property color accent
    property bool failed: false

    signal closed

    function save(beats) {
        saveControl.value = beats;
        saveControl.value = 0;
        // when the loop is saved the status changes and the window closes
        failed = statusControl.value === 0;
    }

    Mixxx.ControlProxy {
        id: saveControl

        group: sheet.group
        key: "hotcue_" + sheet.number + "_saveloop"
    }
    Mixxx.ControlProxy {
        id: statusControl

        group: sheet.group
        key: "hotcue_" + sheet.number + "_status"

        onValueChanged: {
            if (value !== 0)
                sheet.closed();
        }
    }
    Mixxx.ControlProxy {
        id: bpmControl

        group: sheet.group
        key: "file_bpm"
    }
    Rectangle {
        anchors.fill: parent
        color: "#b0000000"
        radius: 14

        MouseArea {
            anchors.fill: parent // nothing underneath takes a touch

            onClicked: sheet.closed()
        }
    }
    Rectangle {
        anchors.centerIn: parent
        border.color: sheet.accent
        border.width: 2
        color: "#101318"
        height: Math.min(parent.height - 16, 220)
        radius: 14
        width: Math.min(parent.width - 16, 460)

        // the card takes the touches: they do not close the window
        MouseArea {
            anchors.fill: parent
        }
        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 10
            spacing: 8

            RowLayout {
                Layout.fillWidth: true
                spacing: 8

                NLoopIcon {
                    Layout.preferredHeight: 26
                    Layout.preferredWidth: 30
                }
                Text {
                    Layout.fillWidth: true
                    color: "#f2f5f7"
                    elide: Text.ElideRight
                    font.bold: true
                    font.family: Theme.fontFamily
                    font.pixelSize: 15
                    text: Lang.t("LOOP IN PAD ", "LOOP EN PAD ") + sheet.number
                }
                NButton {
                    Layout.preferredHeight: 34
                    Layout.preferredWidth: 44
                    accent: "#8b96a3"
                    objectName: "loopSaveClose"
                    radius: 9
                    text: "✕"

                    onTapped: sheet.closed()
                }
            }
            RowLayout {
                Layout.fillHeight: true
                Layout.fillWidth: true
                spacing: 8

                Repeater {
                    model: [4, 8, 16, 32]

                    NButton {
                        required property int modelData

                        Layout.fillHeight: true
                        Layout.fillWidth: true
                        Layout.preferredWidth: 1
                        accent: "#7fd6c2"
                        enabled: bpmControl.value > 0
                        fontSize: 24
                        objectName: "loopSave" + modelData
                        radius: 10
                        text: modelData

                        onTapped: sheet.save(modelData)
                    }
                }
            }
            Text {
                Layout.fillWidth: true
                color: sheet.failed || bpmControl.value <= 0 ? "#e8c35a" : "#8b96a3"
                font.family: Theme.fontFamily
                font.pixelSize: 12
                horizontalAlignment: Text.AlignHCenter
                text: bpmControl.value <= 0 ? Lang.t("This song has no beat grid", "La canción no tiene rejilla de beats") : sheet.failed ? Lang.t("It does not fit before the end of the song", "No cabe antes del final de la canción") : Lang.t("Beats", "Beats")
                wrapMode: Text.WordWrap
            }
        }
    }
}
