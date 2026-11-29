import "../Lang"
import QtQuick
import QtQuick.Layouts
import "../Theme"

/// On-screen keyboard for typing a song name by touch, shared by the library and the Load picker.
///
/// Android's own keyboard cannot be used here: in landscape it takes over the whole screen and
/// hides the results. This one sits beside the results instead. It only reports what was pressed;
/// the owner keeps the text.
///
///     typed("a")  backspace()  clearAll()  accepted()  closeRequested()
///
/// (Words rather than symbols on the special keys: the phone's default font lacks many glyphs.)
Rectangle {
    id: root

    property color accent: Theme.blue
    readonly property var letterRows: ["1234567890", "qwertyuiop", "asdfghjklñ", "zxcvbnm"]

    signal accepted
    signal backspace
    signal clearAll
    signal closeRequested
    signal typed(string text)

    /// One key. `repeats` makes it auto-repeat while held (backspace).
    component Key: Rectangle {
        id: key

        property bool repeats: false
        property bool highlighted: false
        property alias label: keyText.text
        property real fontSize: 20

        signal activated

        Layout.fillHeight: true
        Layout.fillWidth: true
        Layout.preferredWidth: 1
        color: area.pressed ? Qt.alpha(root.accent, 0.85) : (key.highlighted ? Qt.darker(root.accent, 1.8) : "#2a2a30")
        radius: 6

        Text {
            id: keyText

            anchors.centerIn: parent
            color: area.pressed ? "#101014" : "white"
            font.family: Theme.fontFamily
            font.pixelSize: key.fontSize
            font.weight: Font.DemiBold
        }
        MouseArea {
            id: area

            anchors.fill: parent

            onPressed: {
                key.activated();
                if (key.repeats)
                    repeatDelay.restart();
            }
            onReleased: {
                repeatDelay.stop();
                repeatTick.stop();
            }
            onCanceled: {
                repeatDelay.stop();
                repeatTick.stop();
            }
        }
        Timer {
            id: repeatDelay

            interval: 380

            onTriggered: repeatTick.start()
        }
        Timer {
            id: repeatTick

            interval: 70
            repeat: true

            onTriggered: key.activated()
        }
    }

    color: "#16161a"
    radius: 8

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 4
        spacing: 3

        Repeater {
            model: root.letterRows

            RowLayout {
                id: letterRow

                required property int index
                required property string modelData

                Layout.fillHeight: true
                Layout.fillWidth: true
                spacing: 3

                Repeater {
                    model: letterRow.modelData.length

                    Key {
                        required property int index

                        label: letterRow.modelData.charAt(index)

                        onActivated: root.typed(letterRow.modelData.charAt(index))
                    }
                }
                // the last letter row also carries the delete key
                Key {
                    Layout.preferredWidth: 1.6
                    fontSize: 15
                    label: Lang.t("Delete", "Borrar")
                    repeats: true
                    visible: letterRow.index === root.letterRows.length - 1

                    onActivated: root.backspace()
                }
            }
        }
        RowLayout {
            Layout.fillHeight: true
            Layout.fillWidth: true
            spacing: 3

            Key {
                Layout.preferredWidth: 1.4
                fontSize: 15
                label: Lang.t("Close", "Cerrar")

                onActivated: root.closeRequested()
            }
            Key {
                Layout.preferredWidth: 1.4
                fontSize: 15
                label: Lang.t("Clear", "Limpiar")

                onActivated: root.clearAll()
            }
            Key {
                Layout.preferredWidth: 4
                fontSize: 15
                label: Lang.t("Space", "Espacio")

                onActivated: root.typed(" ")
            }
            Key {
                Layout.preferredWidth: 1.8
                fontSize: 16
                highlighted: true
                label: Lang.t("Search", "Buscar")

                onActivated: root.accepted()
            }
        }
    }
}
