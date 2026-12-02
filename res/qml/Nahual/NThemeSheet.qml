import "../Lang"
import "../Picker"
import QtQuick
import QtQuick.Layouts

/// The window to choose the colours of the screens, opened from the VIEW menu. Every
/// change shows at once behind it and is remembered; "Done" or a tap outside closes it.
Loader {
    id: root

    active: NdTheme.sheetOpen
    anchors.fill: parent
    sourceComponent: sheetComponent
    z: 1100

    Component {
        id: sheetComponent

        Item {
            Rectangle {
                anchors.fill: parent
                color: "#b0000000"

                MouseArea {
                    anchors.fill: parent

                    onClicked: NdTheme.sheetOpen = false
                }
            }
            Rectangle {
                anchors.fill: parent
                anchors.margins: 14
                border.color: NdTheme.brand
                border.width: 2
                color: "#101318"
                radius: 16

                // the card takes the touches: nothing behind it closes the window
                MouseArea {
                    anchors.fill: parent
                }
                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: 14
                    spacing: 10

                    RowLayout {
                        Layout.fillWidth: true

                        Text {
                            Layout.fillWidth: true
                            color: "#f2f5f7"
                            font.bold: true
                            font.pixelSize: 18
                            text: Lang.t("COLORS", "COLORES")
                        }
                        NButton {
                            Layout.preferredHeight: 36
                            Layout.preferredWidth: 110
                            accent: NdTheme.brand
                            lit: true
                            objectName: "themeDone"
                            text: Lang.t("Done", "Listo")

                            onTapped: NdTheme.sheetOpen = false
                        }
                    }
                    NThemeEditor {
                        Layout.fillHeight: true
                        Layout.fillWidth: true
                    }
                }
            }
        }
    }
}
