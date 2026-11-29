pragma ComponentBehavior: Bound

import "../Lang"
import "../Picker"
import "../Theme"
import "PadFxCatalog.mjs" as Catalog
import Mixxx 1.0 as Mixxx
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

/// Chooses what one PAD FX pad does (src/effects/padfx.h). It is the same on both
/// decks, and every change is saved at once. Opened through PadFxState.
Loader {
    id: root

    active: PadFxState.pad > 0
    anchors.fill: parent
    sourceComponent: sheet
    z: 1100

    Component {
        id: sheet

        Item {
            id: content

            // fixed while this sheet exists
            readonly property int pad: PadFxState.pad
            readonly property string deckGroup: PadFxState.group
            readonly property int deckNumber: deckGroup === "[Channel2]" ? 2 : 1
            readonly property color accent: deckNumber === 2 ? "#ff8a3d" : "#3d8bff"
            readonly property int kindIndex: Math.round(kindControl.value)
            readonly property var kind: Catalog.kinds[kindIndex] ?? Catalog.kinds[0]
            property bool confirmingReset: false

            Mixxx.ControlProxy {
                id: kindControl

                group: "[NdPadFx]"
                key: "kind_" + content.pad
            }
            Mixxx.ControlProxy {
                id: choiceControl

                group: "[NdPadFx]"
                key: "choice_" + content.pad
            }
            Mixxx.ControlProxy {
                id: intensityControl

                group: "[NdPadFx]"
                key: "intensity_" + content.pad
            }
            Mixxx.ControlProxy {
                id: resetControl

                group: "[NdPadFx]"
                key: "reset"
            }
            Mixxx.ControlProxy {
                id: loadedControl

                group: content.deckGroup
                key: "track_loaded"
            }
            Timer {
                id: confirmTimer

                interval: 3000

                onTriggered: content.confirmingReset = false
            }
            Rectangle {
                anchors.fill: parent
                color: "#b0000000"

                MouseArea {
                    anchors.fill: parent

                    onClicked: PadFxState.close()
                }
            }
            Rectangle {
                anchors.centerIn: parent
                border.color: content.accent
                border.width: 2
                color: "#f5101318"
                height: Math.min(parent.height - 12, column.implicitHeight + 24)
                radius: 16
                width: Math.min(parent.width - 40, 720)

                MouseArea {
                    anchors.fill: parent // taps inside must not close the sheet
                }
                ColumnLayout {
                    id: column

                    anchors.fill: parent
                    anchors.margins: 12
                    spacing: 7

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8

                        Text {
                            Layout.fillWidth: true
                            color: "#f2f5f7"
                            elide: Text.ElideRight
                            font.bold: true
                            font.family: Theme.fontFamily
                            font.pixelSize: 16
                            text: "PAD FX " + (content.pad > 8 ? 2 : 1) + " · PAD " + ((content.pad - 1) % 8 + 1) + Lang.t(" · both decks", " · los dos decks")
                        }
                        // sounds on the deck while it is held, like the pad itself
                        Item {
                            id: tester

                            property bool touching: false

                            function hold(pressed) {
                                if (tester.touching === pressed)
                                    return;
                                tester.touching = pressed;
                                testControl.value = pressed ? 1 : 0;
                            }

                            Layout.preferredHeight: 36
                            Layout.preferredWidth: 210
                            enabled: loadedControl.value > 0 && content.kindIndex > 0

                            Component.onDestruction: tester.hold(false)

                            Mixxx.ControlProxy {
                                id: testControl

                                group: content.deckGroup
                                key: "padfx_" + content.pad
                            }
                            NButton {
                                accent: content.accent
                                anchors.fill: parent
                                enabled: tester.enabled
                                lit: testControl.value > 0
                                radius: 10
                                text: Lang.t("HOLD TO TEST · DECK %1", "MANTÉN PARA PROBAR · DECK %1").arg(content.deckNumber)
                            }
                            MultiPointTouchArea {
                                anchors.fill: parent
                                maximumTouchPoints: 1
                                mouseEnabled: true

                                onCanceled: tester.hold(false)
                                onPressed: tester.hold(true)
                                onReleased: tester.hold(false)
                            }
                        }
                        NButton {
                            Layout.preferredHeight: 36
                            Layout.preferredWidth: 44
                            accent: "#8b96a3"
                            radius: 10
                            text: "✕"

                            onTapped: PadFxState.close()
                        }
                    }
                    GridLayout {
                        Layout.fillWidth: true
                        columnSpacing: 6
                        columns: 6
                        rowSpacing: 6

                        Repeater {
                            model: Catalog.kinds.length

                            NButton {
                                required property int index

                                Layout.fillWidth: true
                                Layout.preferredHeight: 36
                                Layout.preferredWidth: 1
                                accent: content.accent
                                fontSize: 11
                                glow: solid
                                radius: 9
                                solid: content.kindIndex === index
                                text: Catalog.text(Catalog.kinds[index].name, Lang.spanish)

                                onTapped: kindControl.value = index
                            }
                        }
                    }
                    Text {
                        Layout.fillWidth: true
                        color: "#b8c2cc"
                        elide: Text.ElideRight
                        font.family: Theme.fontFamily
                        font.pixelSize: 12
                        text: content.kind.choices ? Catalog.text(content.kind.choiceTitle, Lang.spanish) : content.kindIndex === 0 ? Lang.t("This pad will do nothing", "Este pad no hará nada") : ""
                        visible: text !== ""
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 6
                        visible: !!content.kind.choices

                        Repeater {
                            model: content.kind.choices ? content.kind.choices.length : 0

                            NButton {
                                required property int index

                                Layout.fillWidth: true
                                Layout.preferredHeight: 34
                                Layout.preferredWidth: 1
                                accent: content.accent
                                glow: solid
                                radius: 9
                                solid: Math.round(choiceControl.value) === index
                                text: content.kind.choices ? Catalog.text(content.kind.choices[index] ?? "", Lang.spanish) : ""

                                onTapped: choiceControl.value = index
                            }
                        }
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 10
                        visible: !!content.kind.amountTitle

                        Text {
                            Layout.preferredWidth: 150
                            color: "#b8c2cc"
                            font.family: Theme.fontFamily
                            font.pixelSize: 12
                            text: content.kind.amountTitle ? Catalog.text(content.kind.amountTitle, Lang.spanish) + " " + Math.round(intensity.value * 100) + " %" : ""
                        }
                        Slider {
                            id: intensity

                            Layout.fillWidth: true
                            Layout.preferredHeight: 30
                            from: 0.1
                            to: 1
                            value: intensityControl.value

                            // the style's own groove reads backwards on this dark sheet
                            background: Rectangle {
                                color: "#333c47"
                                height: 6
                                radius: 3
                                width: intensity.availableWidth
                                x: intensity.leftPadding
                                y: intensity.topPadding + (intensity.availableHeight - height) / 2

                                Rectangle {
                                    color: content.accent
                                    height: parent.height
                                    radius: parent.radius
                                    width: intensity.visualPosition * parent.width
                                }
                            }

                            // saved when the finger lifts, not at every step of the way
                            onPressedChanged: {
                                if (!pressed)
                                    intensityControl.value = value;
                            }
                        }
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8

                        NButton {
                            Layout.fillWidth: true
                            Layout.preferredHeight: 34
                            Layout.preferredWidth: 1
                            accent: "#8b96a3"
                            radius: 9
                            text: Lang.t("RESTORE THIS PAD", "RESTAURAR ESTE PAD")

                            onTapped: resetControl.value = content.pad
                        }
                        NButton {
                            Layout.fillWidth: true
                            Layout.preferredHeight: 34
                            Layout.preferredWidth: 1
                            accent: content.confirmingReset ? "#e0606a" : "#8b96a3"
                            lit: content.confirmingReset
                            radius: 9
                            text: content.confirmingReset ? Lang.t("TAP AGAIN TO RESTORE ALL", "TOCA OTRA VEZ PARA RESTAURAR TODO") : Lang.t("RESTORE ALL 16", "RESTAURAR LOS 16")

                            onTapped: {
                                if (content.confirmingReset) {
                                    resetControl.value = -1;
                                    content.confirmingReset = false;
                                } else {
                                    content.confirmingReset = true;
                                    confirmTimer.restart();
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}
