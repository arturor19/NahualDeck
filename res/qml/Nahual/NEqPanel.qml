pragma ComponentBehavior: Bound

import "../Lang"
import "../Picker"
import "../Theme"
import "EqCut.mjs" as EqCut
import Mixxx 1.0 as Mixxx
import QtQuick
import QtQuick.Layouts

/// The big equalizer of one deck, over that deck: LOW, MID and HIGH with the whole
/// height, and a cut button under each. Opened by tapping H, M or L in the mixer when
/// the option is on (see MixerState).
Rectangle {
    id: eqPanel

    required property string channel
    required property color accent

    border.color: accent
    border.width: 2
    color: "#101318" // opaque: the deck underneath must not show through
    radius: 14

    MouseArea {
        anchors.fill: parent // nothing underneath takes a touch
    }
    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 10
        spacing: 6

        RowLayout {
            Layout.fillWidth: true

            Text {
                Layout.fillWidth: true
                color: "#f2f5f7"
                font.bold: true
                font.family: Theme.fontFamily
                font.pixelSize: 16
                text: "EQ · DECK " + eqPanel.channel.replace(/\D/g, "")
            }
            NButton {
                Layout.preferredHeight: 34
                Layout.preferredWidth: 44
                accent: "#8b96a3"
                objectName: "eqClose"
                radius: 9
                text: "✕"

                onTapped: MixerState.closeEq(eqPanel.channel)
            }
        }
        RowLayout {
            Layout.fillHeight: true
            Layout.fillWidth: true
            spacing: 10

            Repeater {
                model: [
                    {"name": "LOW", "key": "parameter1"},
                    {"name": "MID", "key": "parameter2"},
                    {"name": "HIGH", "key": "parameter3"}
                ]

                ColumnLayout {
                    id: band

                    required property var modelData
                    readonly property string eqGroup: "[EqualizerRack1_" + eqPanel.channel + "_Effect1]"

                    Layout.fillHeight: true
                    Layout.fillWidth: true
                    Layout.preferredWidth: 1
                    spacing: 5

                    Mixxx.ControlProxy {
                        id: bandControl

                        group: band.eqGroup
                        key: band.modelData.key
                    }
                    Text {
                        Layout.fillWidth: true
                        color: "#f2f5f7"
                        font.bold: true
                        font.family: Theme.fontFamily
                        font.pixelSize: 13
                        horizontalAlignment: Text.AlignHCenter
                        text: band.modelData.name
                    }
                    NFader {
                        Layout.fillHeight: true
                        Layout.fillWidth: true
                        accent: eqPanel.accent
                        centerMark: true
                        group: band.eqGroup
                        handleLength: 34
                        handleWidth: 62
                        key: band.modelData.key
                        objectName: "eqFader" + band.modelData.name
                        resetOnDoubleTap: true
                    }
                    NButton {
                        Layout.fillWidth: true
                        Layout.preferredHeight: 36
                        accent: "#ffd600"
                        fontSize: 12
                        lit: EqCut.isCut(bandControl)
                        objectName: "eqCut" + band.modelData.name
                        radius: 9
                        text: EqCut.isCut(bandControl) ? Lang.t("RESTORE", "RESTAURAR") : Lang.t("CUT", "CORTAR")

                        onTapped: EqCut.toggle(bandControl)
                    }
                }
            }
        }
    }
}
