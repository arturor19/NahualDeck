import "../Lang"
import "../Picker"
import QtQuick
import QtQuick.Layouts

/// The inside of the colour window: ready-made themes on the left, your own colours on
/// the right (three bars for each of the two decks and the brand), and under both a
/// small mixer that shows the result while you move the bars.
ColumnLayout {
    id: root

    // 0 deck 1, 1 deck 2, 2 brand
    property int slot: 0
    readonly property var slotNames: [Lang.t("Deck 1", "Deck 1"), Lang.t("Deck 2", "Deck 2"), Lang.t("Brand", "Marca")]
    readonly property color current: slot === 0 ? NdTheme.accent1 : slot === 1 ? NdTheme.accent2 : NdTheme.brand
    readonly property real hue: Math.max(0, current.hsvHue)
    // brightness never goes so low that a colour is lost on the dark screen
    readonly property real minValue: 0.45

    function setCurrent(color) {
        if (slot === 0)
            NdTheme.accent1 = color;
        else if (slot === 1)
            NdTheme.accent2 = color;
        else
            NdTheme.brand = color;
    }
    function change(hue, saturation, value) {
        root.setCurrent(Qt.hsva(hue, saturation, Math.max(root.minValue, value), 1));
    }
    function hex(color) {
        return "#" + ((1 << 24) | NdTheme.toNumber(color)).toString(16).slice(1).toUpperCase();
    }

    spacing: 10

    RowLayout {
        Layout.alignment: Qt.AlignTop
        Layout.fillWidth: true
        spacing: 18

        // ready-made themes
        ColumnLayout {
            Layout.alignment: Qt.AlignTop
            Layout.fillWidth: true
            Layout.preferredWidth: 1
            spacing: 8

            Text {
                color: "#aab4bf"
                font.bold: true
                font.pixelSize: 12
                text: Lang.t("THEMES", "TEMAS")
            }
            GridLayout {
                Layout.fillWidth: true
                columnSpacing: 8
                columns: 4
                rowSpacing: 8

                Repeater {
                    model: NdTheme.presets

                    NButton {
                        id: preset

                        required property var modelData

                        Layout.fillWidth: true
                        Layout.preferredHeight: 50
                        Layout.preferredWidth: 1
                        accent: modelData?.a1 ?? "#6a9fd8"
                        lit: NdTheme.isPreset(modelData)
                        text: Lang.spanish ? modelData.es : modelData.en

                        onTapped: NdTheme.apply(modelData)

                        Row {
                            anchors.bottom: parent.bottom
                            anchors.bottomMargin: 6
                            anchors.horizontalCenter: parent.horizontalCenter
                            spacing: 4

                            Repeater {
                                model: [preset.modelData.a1, preset.modelData.a2, preset.modelData.brand]

                                Rectangle {
                                    required property string modelData

                                    color: modelData
                                    height: 6
                                    radius: 3
                                    width: 20
                                }
                            }
                        }
                    }
                }
                // in the free cell, so the themes take only two rows
                NButton {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 50
                    Layout.preferredWidth: 1
                    accent: "#8b96a3"
                    glow: false
                    text: Lang.t("Reset", "Restablecer")

                    onTapped: NdTheme.apply(NdTheme.presets[0])
                }
            }
        }
        // your own colours
        ColumnLayout {
            Layout.alignment: Qt.AlignTop
            Layout.fillWidth: true
            Layout.preferredWidth: 1
            spacing: 8

            RowLayout {
                Layout.fillWidth: true

                Text {
                    Layout.fillWidth: true
                    color: "#aab4bf"
                    font.bold: true
                    font.pixelSize: 12
                    text: Lang.t("YOUR OWN COLORS", "TUS PROPIOS COLORES")
                }
                Text {
                    color: "#aab4bf"
                    font.family: "monospace"
                    font.pixelSize: 12
                    text: root.slotNames[root.slot] + "  " + root.hex(root.current)
                }
            }
            RowLayout {
                spacing: 8

                Repeater {
                    model: 3

                    NButton {
                        required property int index

                        Layout.fillWidth: true
                        Layout.preferredHeight: 34
                        Layout.preferredWidth: 1
                        accent: index === 0 ? NdTheme.accent1 : index === 1 ? NdTheme.accent2 : NdTheme.brand
                        lit: root.slot === index
                        text: root.slotNames[index]

                        onTapped: root.slot = index
                    }
                }
            }
            Repeater {
                model: [
                    {"label": Lang.t("Hue", "Tono"), "bar": 0},
                    {"label": Lang.t("Color", "Color"), "bar": 1},
                    {"label": Lang.t("Brightness", "Brillo"), "bar": 2}
                ]

                RowLayout {
                    id: barRow

                    required property var modelData

                    Layout.fillWidth: true
                    spacing: 10

                    Text {
                        Layout.preferredWidth: 70
                        color: "#f2f5f7"
                        font.pixelSize: 13
                        text: barRow.modelData.label
                    }
                    NColorBar {
                        Layout.fillWidth: true
                        Layout.preferredHeight: 24
                        stops: barRow.modelData.bar === 0 ? [0, 1 / 6, 2 / 6, 3 / 6, 4 / 6, 5 / 6, 1].map(h => Qt.hsva(h, 1, 1, 1)) : barRow.modelData.bar === 1 ? [Qt.hsva(root.hue, 0, root.current.hsvValue, 1), Qt.hsva(root.hue, 1, root.current.hsvValue, 1)] : [Qt.hsva(root.hue, root.current.hsvSaturation, root.minValue, 1), Qt.hsva(root.hue, root.current.hsvSaturation, 1, 1)]
                        value: barRow.modelData.bar === 0 ? root.hue : barRow.modelData.bar === 1 ? root.current.hsvSaturation : (root.current.hsvValue - root.minValue) / (1 - root.minValue)

                        onMoved: v => {
                            if (barRow.modelData.bar === 0)
                                root.change(v, root.current.hsvSaturation, root.current.hsvValue);
                            else if (barRow.modelData.bar === 1)
                                root.change(root.hue, v, root.current.hsvValue);
                            else
                                root.change(root.hue, root.current.hsvSaturation, root.minValue + v * (1 - root.minValue));
                        }
                    }
                }
            }
        }
    }
    // the result, as a small mixer
    RowLayout {
        objectName: "themePreview"

        Layout.fillHeight: true
        Layout.fillWidth: true
        Layout.maximumHeight: 190
        Layout.minimumHeight: 70
        Layout.preferredHeight: 120
        spacing: 10

        Repeater {
            model: [NdTheme.accent1, NdTheme.accent2]

            Rectangle {
                id: deckPreview

                required property color modelData
                required property int index

                Layout.fillHeight: true
                Layout.fillWidth: true
                Layout.preferredWidth: 1
                border.color: modelData
                border.width: 2
                color: "#0b0d10"
                radius: 12

                RowLayout {
                    anchors.fill: parent
                    anchors.margins: 10
                    spacing: 10

                    ColumnLayout {
                        Layout.alignment: Qt.AlignTop
                        Layout.maximumWidth: 80
                        Layout.preferredWidth: 80
                        spacing: 4

                        Text {
                            color: "#f2f5f7"
                            font.bold: true
                            font.pixelSize: 13
                            text: "DECK " + (deckPreview.index + 1)
                        }
                        Rectangle {
                            Layout.fillWidth: true
                            Layout.preferredHeight: 28
                            border.color: deckPreview.modelData
                            border.width: 2
                            color: Qt.alpha(deckPreview.modelData, 0.22)
                            radius: 8

                            Text {
                                anchors.centerIn: parent
                                color: "#f2f5f7"
                                font.bold: true
                                font.pixelSize: 12
                                text: "PLAY"
                            }
                        }
                    }
                    GridLayout {
                        Layout.fillHeight: true
                        Layout.fillWidth: true
                        Layout.preferredWidth: 1
                        columnSpacing: 5
                        columns: 4
                        rowSpacing: 5

                        Repeater {
                            model: 8

                            Rectangle {
                                required property int index

                                Layout.fillHeight: true
                                Layout.fillWidth: true
                                border.color: deckPreview.modelData
                                border.width: 2
                                color: index < 3 ? Qt.alpha(deckPreview.modelData, 0.35) : "#161b21"
                                opacity: index < 3 ? 1 : 0.6
                                radius: 6
                            }
                        }
                    }
                    Rectangle {
                        Layout.fillHeight: true
                        Layout.preferredWidth: 10
                        color: deckPreview.modelData
                        radius: 5
                    }
                }
            }
        }
        Rectangle {
            Layout.fillHeight: true
            Layout.preferredWidth: 96
            border.color: NdTheme.brand
            border.width: 2
            color: "#0b0d10"
            radius: 12

            Text {
                anchors.centerIn: parent
                color: NdTheme.brand
                font.bold: true
                font.pixelSize: 18
                text: "FX"
            }
        }
    }
}
