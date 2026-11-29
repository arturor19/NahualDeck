import "../Lang"
import "../Theme"
import Mixxx 1.0 as Mixxx
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

/// Number pad to type the tempo a deck has to play at. It only changes the playing speed
/// (rate_ratio = wanted BPM / BPM of the file): the analyzed BPM and beat grid stay as
/// they are. Its own keys, because the system keyboard covers the whole landscape screen.
Popup {
    id: root

    required property string group
    required property int deckNumber
    required property color accent
    property string entry: ""
    // the first key replaces the value shown when the pad opens
    property bool fresh: true
    readonly property double fileBpm: fileBpmControl.value
    readonly property double wanted: Number(entry)
    readonly property double ratio: fileBpm > 0 ? wanted / fileBpm : 0
    readonly property bool valid: ratio >= 0.5 && ratio <= 1.5

    function press(key) {
        let text = root.fresh ? "" : root.entry;
        root.fresh = false;
        if (key === "<")
            text = text.slice(0, -1);
        else if (key === ".")
            text = text.indexOf(".") < 0 ? (text || "0") + "." : text;
        else if (!/^\d{3}$/.test(text) && !/\.\d\d$/.test(text))
            text += key;
        root.entry = text;
    }

    anchors.centerIn: Overlay.overlay
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
    modal: true
    padding: 10
    parent: Overlay.overlay
    width: 300

    onAboutToShow: {
        root.entry = bpmControl.value > 0 ? bpmControl.value.toFixed(1) : "";
        root.fresh = true;
    }

    background: Rectangle {
        border.color: root.accent
        border.width: 2
        color: "#f414181e"
        radius: 16
    }

    Mixxx.ControlProxy {
        id: bpmControl

        group: root.group
        key: "visual_bpm"
    }
    Mixxx.ControlProxy {
        id: fileBpmControl

        group: root.group
        key: "file_bpm"
    }
    Mixxx.ControlProxy {
        id: ratioControl

        group: root.group
        key: "rate_ratio"
    }

    contentItem: ColumnLayout {
        spacing: 6

        Text {
            Layout.fillWidth: true
            color: "#aab4bf"
            font.family: Theme.fontFamily
            font.pixelSize: 12
            horizontalAlignment: Text.AlignHCenter
            text: Lang.t("Deck %1 BPM · original %2", "BPM del deck %1 · original %2").arg(root.deckNumber).arg(root.fileBpm.toFixed(1))
        }
        Text {
            Layout.fillWidth: true
            color: root.valid ? "#f2f5f7" : "#e39a62"
            font.bold: true
            font.family: Theme.fontFamily
            font.pixelSize: 30
            horizontalAlignment: Text.AlignHCenter
            text: root.entry || "—"
        }
        Text {
            Layout.fillWidth: true
            color: "#aab4bf"
            font.family: Theme.fontFamily
            font.pixelSize: 11
            horizontalAlignment: Text.AlignHCenter
            text: root.valid ? Lang.t("Speed %1 %", "Velocidad %1 %").arg((root.ratio > 1 ? "+" : "") + ((root.ratio - 1) * 100).toFixed(1)) : Lang.t("Between %1 and %2", "Entre %1 y %2").arg(Math.ceil(root.fileBpm * 0.5)).arg(Math.floor(root.fileBpm * 1.5))
        }
        GridLayout {
            Layout.fillWidth: true
            columnSpacing: 8
            columns: 3
            rowSpacing: 6

            Repeater {
                model: ["1", "2", "3", "4", "5", "6", "7", "8", "9", ".", "0", "<"]

                NButton {
                    required property string modelData

                    Layout.fillWidth: true
                    Layout.preferredHeight: 38
                    Layout.preferredWidth: 1
                    accent: root.accent
                    fontSize: modelData === "<" ? 13 : 18
                    glow: false
                    radius: 10
                    text: modelData === "<" ? Lang.t("Delete", "Borrar") : modelData

                    onDown: root.press(modelData)
                }
            }
        }
        RowLayout {
            Layout.fillWidth: true
            spacing: 8

            NButton {
                Layout.fillWidth: true
                Layout.preferredHeight: 42
                Layout.preferredWidth: 1
                accent: root.accent
                glow: false
                text: Lang.t("Cancel", "Cancelar")

                onTapped: root.close()
            }
            NButton {
                Layout.fillWidth: true
                Layout.preferredHeight: 42
                Layout.preferredWidth: 1
                accent: root.accent
                text: qsTr("Original")

                onTapped: {
                    ratioControl.value = 1;
                    root.close();
                }
            }
            NButton {
                Layout.fillWidth: true
                Layout.preferredHeight: 42
                Layout.preferredWidth: 1
                accent: root.accent
                enabled: root.valid
                lit: true
                text: Lang.t("Apply", "Aplicar")

                onTapped: {
                    ratioControl.value = root.ratio;
                    root.close();
                }
            }
        }
    }
}
