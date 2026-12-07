import "../Lang"
import "../Picker"
import Mixxx 1.0 as Mixxx
import QtQuick
import QtQuick.Layouts

/// The settings of NahualDeck in its own style: language, colours, the touch mixer and
/// the audio buffer. "Advanced" opens the full Mixxx settings for everything else.
Loader {
    id: root

    signal advancedRequested

    active: NdSettings.open
    anchors.fill: parent
    sourceComponent: sheetComponent
    z: 1090

    Component {
        id: sheetComponent

        Item {
            id: sheet

            // the audio buffer sizes at the sample rate in use: index 1 is the smallest
            readonly property real sampleRate: Math.max(8000, Mixxx.SoundManager.getSampleRate())
            property int bufferIndex: Mixxx.SoundManager.getAudioBufferSizeIndex()
            property string audioMessage: ""

            function bufferMillis(index) {
                let frames = 1;
                while (frames / sheet.sampleRate * 1000 < 1.0)
                    frames *= 2;
                return frames * Math.pow(2, index - 1) / sheet.sampleRate * 1000;
            }

            Connections {
                function onCommitted(error) {
                    sheet.bufferIndex = Mixxx.SoundManager.getAudioBufferSizeIndex();
                    sheet.audioMessage = error ? error : Lang.t("Audio restarted with the new buffer.", "Audio reiniciado con el nuevo buffer.");
                }

                target: Mixxx.SoundManager
            }
            Rectangle {
                anchors.fill: parent
                color: "#b0000000"

                MouseArea {
                    anchors.fill: parent

                    onClicked: NdSettings.open = false
                }
            }
            Rectangle {
                anchors.fill: parent
                anchors.margins: 14
                border.color: NdTheme.brand
                border.width: 2
                color: "#101318"
                radius: 16

                MouseArea {
                    anchors.fill: parent
                }
                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: 14
                    spacing: 10

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8

                        Text {
                            Layout.fillWidth: true
                            color: "#f2f5f7"
                            font.bold: true
                            font.pixelSize: 18
                            text: Lang.t("SETTINGS", "AJUSTES")
                        }
                        NButton {
                            Layout.preferredHeight: 36
                            Layout.preferredWidth: 180
                            accent: "#62bfa9"
                            objectName: "settingsFolders"
                            text: Lang.t("Music folders…", "Carpetas de música…")

                            onTapped: NdSettings.foldersOpen = true
                        }
                        NButton {
                            Layout.preferredHeight: 36
                            Layout.preferredWidth: 130
                            accent: "#8b96a3"
                            glow: false
                            objectName: "settingsAdvanced"
                            text: Lang.t("Advanced…", "Avanzado…")

                            onTapped: {
                                NdSettings.open = false;
                                root.advancedRequested();
                            }
                        }
                        NButton {
                            Layout.preferredHeight: 36
                            Layout.preferredWidth: 110
                            accent: NdTheme.brand
                            lit: true
                            objectName: "settingsDone"
                            text: Lang.t("Done", "Listo")

                            onTapped: NdSettings.open = false
                        }
                    }
                    GridLayout {
                        Layout.fillWidth: true
                        columnSpacing: 12
                        columns: 2
                        rowSpacing: 12

                        // language
                        NSettingsCard {
                            Layout.alignment: Qt.AlignTop
                            Layout.fillWidth: true
                            Layout.preferredWidth: 1
                            title: Lang.t("LANGUAGE", "IDIOMA")

                            RowLayout {
                                spacing: 8

                                Repeater {
                                    model: ["English", "Español"]

                                    NButton {
                                        required property int index
                                        required property string modelData

                                        Layout.fillWidth: true
                                        Layout.preferredHeight: 38
                                        Layout.preferredWidth: 1
                                        accent: NdTheme.brand
                                        lit: Lang.index === index
                                        objectName: "language" + index
                                        text: modelData

                                        onTapped: Lang.index = index
                                    }
                                }
                            }
                        }
                        // colours
                        NSettingsCard {
                            Layout.alignment: Qt.AlignTop
                            Layout.fillWidth: true
                            Layout.preferredWidth: 1
                            title: Lang.t("COLORS", "COLORES")

                            RowLayout {
                                spacing: 10

                                Repeater {
                                    model: [NdTheme.accent1, NdTheme.accent2, NdTheme.brand]

                                    Rectangle {
                                        required property color modelData

                                        Layout.preferredHeight: 30
                                        Layout.preferredWidth: 30
                                        color: modelData
                                        radius: 15
                                    }
                                }
                                NButton {
                                    Layout.fillWidth: true
                                    Layout.preferredHeight: 38
                                    accent: NdTheme.brand
                                    objectName: "settingsColors"
                                    text: Lang.t("Change colors…", "Cambiar colores…")

                                    onTapped: NdTheme.sheetOpen = true
                                }
                            }
                        }
                        // the touch mixer
                        NSettingsCard {
                            Layout.alignment: Qt.AlignTop
                            Layout.fillWidth: true
                            Layout.preferredWidth: 1
                            title: Lang.t("TOUCH MIXER", "MIXER TÁCTIL")

                            RowLayout {
                                spacing: 8

                                Repeater {
                                    model: [
                                        {"key": "big_eq", "label": Lang.t("Big EQ", "EQ grande")},
                                        {"key": "wide", "label": Lang.t("Wide mixer", "Mixer ancho")}
                                    ]

                                    NButton {
                                        id: option

                                        required property var modelData
                                        readonly property bool on: optionControl.value > 0

                                        Layout.fillWidth: true
                                        Layout.preferredHeight: 38
                                        Layout.preferredWidth: 1
                                        accent: "#ffd600"
                                        lit: on
                                        objectName: "option_" + modelData.key
                                        text: (on ? "✓ " : "") + modelData.label

                                        onTapped: optionControl.value = on ? 0 : 1

                                        Mixxx.ControlProxy {
                                            id: optionControl

                                            group: "[NdMixer]"
                                            key: option.modelData.key
                                        }
                                    }
                                }
                            }
                        }
                        // audio
                        NSettingsCard {
                            Layout.alignment: Qt.AlignTop
                            Layout.fillWidth: true
                            Layout.preferredWidth: 1
                            title: Lang.t("AUDIO BUFFER", "BUFFER DE AUDIO")

                            RowLayout {
                                spacing: 6

                                Repeater {
                                    model: 7

                                    NButton {
                                        required property int index

                                        Layout.fillWidth: true
                                        Layout.preferredHeight: 38
                                        Layout.preferredWidth: 1
                                        accent: "#6a9fd8"
                                        fontSize: 11
                                        lit: sheet.bufferIndex === index + 1
                                        objectName: "buffer" + (index + 1)
                                        text: sheet.bufferMillis(index + 1).toFixed(sheet.bufferMillis(index + 1) < 10 ? 1 : 0) + " ms"

                                        onTapped: {
                                            sheet.audioMessage = "";
                                            Mixxx.SoundManager.setAudioBufferSizeIndex(index + 1);
                                            Mixxx.SoundManager.commit();
                                        }
                                    }
                                }
                            }
                            Text {
                                Layout.fillWidth: true
                                color: "#aab4bf"
                                font.pixelSize: 11
                                text: sheet.audioMessage !== "" ? sheet.audioMessage : Lang.t("Bigger: fewer crackles, more delay. The sound stops for a moment when it changes.", "Más grande: menos crujidos, más retraso. El sonido se corta un momento al cambiar.")
                                wrapMode: Text.WordWrap
                            }
                        }
                    }
                    Item {
                        Layout.fillHeight: true
                    }
                }
            }
        }
    }
}
