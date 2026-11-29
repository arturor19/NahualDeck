import "../Lang"
import "../Picker"
import "../Theme"
import Mixxx 1.0 as Mixxx
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

/// Beat grid / bar line adjustment panel for one deck. Big touch buttons:
///  - yellow bar line (bar start) one beat earlier / later, or "here"
///  - half a beat earlier / later (fixes half-beat offset grids)
///  - whole grid a little earlier / later
///  - fit to the detected hits, re-analyze, undo
Popup {
    id: root

    required property string group
    readonly property color accent: group === "[Channel2]" ? "#ff8a3d" : group === "[Channel3]" ? "#3fd68f" : group === "[Channel4]" ? "#c07bff" : "#3d8bff"
    readonly property string deckName: "DECK " + group.replace(/\D/g, "")

    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
    height: Math.min(parent ? parent.height - 12 : 330, 340)
    modal: false
    padding: 12
    parent: Overlay.overlay
    width: Math.min(parent ? parent.width - 24 : 600, 620)
    x: Math.round(((parent ? parent.width : width) - width) / 2)
    y: Math.round(((parent ? parent.height : height) - height) / 2)
    z: 900

    background: Rectangle {
        border.color: Qt.alpha(root.accent, 0.6)
        border.width: 2
        color: "#ee16161a"
        radius: 16
    }
    enter: Transition {
        NumberAnimation {
            duration: 140
            from: 0
            property: "opacity"
            to: 1
        }
    }
    exit: Transition {
        NumberAnimation {
            duration: 100
            property: "opacity"
            to: 0
        }
    }

    component SheetButton: Rectangle {
        id: button

        property color accent: "#3a3a42"
        property string ctrlKey: ""
        property bool oneShot: false // just fires, does not need to be held
        property string label: ""
        signal clicked

        Layout.fillWidth: true
        Layout.preferredHeight: 44
        color: area.pressed ? Qt.lighter(accent, 1.35) : accent
        radius: 10

        Mixxx.ControlProxy {
            id: proxy

            group: root.group
            key: button.ctrlKey !== "" ? button.ctrlKey : "play_indicator"
        }
        Text {
            anchors.centerIn: parent
            color: "white"
            font.family: Theme.fontFamily
            font.pixelSize: 15
            font.weight: Font.DemiBold
            horizontalAlignment: Text.AlignHCenter
            text: button.label
            width: parent.width - 8
            elide: Text.ElideRight
        }
        MouseArea {
            id: area

            anchors.fill: parent

            onPressed: {
                if (button.ctrlKey !== "")
                    proxy.value = 1;
            }
            onReleased: {
                if (button.ctrlKey !== "")
                    proxy.value = 0;
            }
            onClicked: button.clicked()
        }
    }

    contentItem: ColumnLayout {
        spacing: 8

        RowLayout {
            Layout.fillWidth: true

            Rectangle {
                Layout.preferredHeight: 30
                Layout.preferredWidth: 96
                color: root.accent
                radius: 15

                Text {
                    anchors.centerIn: parent
                    color: "#101014"
                    font.bold: true
                    font.pixelSize: 15
                    text: root.deckName
                }
            }
            Text {
                Layout.fillWidth: true
                color: "white"
                font.family: Theme.fontFamily
                font.pixelSize: 19
                font.weight: Font.DemiBold
                text: Lang.t("Beat grid", "Ajuste de rejilla")
            }
            Text {
                color: Theme.lightGray2
                font.pixelSize: 22
                text: "✕"

                MouseArea {
                    anchors.fill: parent
                    anchors.margins: -10

                    onClicked: root.close()
                }
            }
        }

        // bar line
        Text {
            color: "#ffd600"
            font.bold: true
            font.pixelSize: 13
            text: Lang.t("YELLOW LINE (start of the bar)", "BARRA AMARILLA (inicio del compás)")
        }
        RowLayout {
            Layout.fillWidth: true
            spacing: 8

            SheetButton {
                accent: "#5c4d0c"
                ctrlKey: "beats_bar_shift_earlier"
                label: Lang.t("◀  Back 1 beat", "◀  Atrás 1 beat")
            }
            SheetButton {
                accent: "#7d6a10"
                ctrlKey: "beats_bar_set_here"
                label: Lang.t("Here = 1", "Aquí = 1")
            }
            SheetButton {
                accent: "#5c4d0c"
                ctrlKey: "beats_bar_shift_later"
                label: Lang.t("Forward 1 beat  ▶", "Adelante 1 beat  ▶")
            }
        }

        // half beat
        Text {
            color: Theme.lightGray2
            font.bold: true
            font.pixelSize: 13
            text: Lang.t("HALF BEAT (½) — fixes off-beat grids", "MEDIA BEAT (½) — corrige rejillas desfasadas")
        }
        RowLayout {
            Layout.fillWidth: true
            spacing: 8

            SheetButton {
                ctrlKey: "beats_translate_half_earlier"
                label: Lang.t("◀  Back ½", "◀  Atrás ½")
            }
            SheetButton {
                ctrlKey: "beats_translate_half_later"
                label: Lang.t("Forward ½  ▶", "Adelante ½  ▶")
            }
        }

        // whole grid, fine
        Text {
            color: Theme.lightGray2
            font.bold: true
            font.pixelSize: 13
            text: Lang.t("WHOLE GRID (fine tune)", "REJILLA COMPLETA (ajuste fino)")
        }
        RowLayout {
            Layout.fillWidth: true
            spacing: 8

            SheetButton {
                ctrlKey: "beats_translate_earlier"
                label: Lang.t("◀  Back", "◀  Atrás")
            }
            SheetButton {
                ctrlKey: "beats_translate_later"
                label: Lang.t("Forward  ▶", "Adelante  ▶")
            }
        }

        Item {
            Layout.fillHeight: true
        }
        RowLayout {
            Layout.fillWidth: true
            spacing: 8

            SheetButton {
                accent: "#1f5f3f"
                ctrlKey: "beats_fit_to_detected"
                label: Lang.t("Fit to beats", "Ajustar a golpes")
            }
            SheetButton {
                accent: "#4a3a8a"
                label: Lang.t("Re-analyze", "Reanalizar")

                onClicked: {
                    PickerState.reanalyzeRequested(root.group);
                    root.close();
                }
            }
            SheetButton {
                ctrlKey: "beats_undo_adjustment"
                label: Lang.t("Undo", "Deshacer")
            }
        }
    }
}
