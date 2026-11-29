import "../Lang"
import "../Theme"
import Mixxx 1.0 as Mixxx
import QtQuick
import QtQuick.Layouts

/// Pad area of the Traktor Kontrol S2 MK2 view. Like the controller: four pads per deck
/// with hot cue, intro/outro (its FLUX button) and sampler (REMIX ON A/B) modes. Below,
/// the loop and beat jump sizes that its two encoders change.
ColumnLayout {
    id: root

    required property string group
    required property color accent
    property bool trackLoaded: false
    // 0 hot cue, 1 intro/outro, 2 sampler
    property int mode: 0
    property bool deleting: false
    readonly property color deleteColor: "#e0606a"

    function selectMode(newMode) {
        root.mode = newMode;
        root.deleting = false;
    }

    spacing: 5

    Mixxx.ControlProxy {
        id: loopSize

        group: root.group
        key: "beatloop_size"
    }
    Mixxx.ControlProxy {
        id: jumpSize

        group: root.group
        key: "beatjump_size"
    }
    Mixxx.ControlProxy {
        id: loopEnabled

        group: root.group
        key: "loop_enabled"
    }

    RowLayout {
        Layout.fillWidth: true
        Layout.maximumHeight: 42
        Layout.preferredHeight: 42
        spacing: 5

        Repeater {
            model: ["HOT CUE", "INTRO / OUTRO", "SAMPLER"]

            NButton {
                required property int index
                required property string modelData
                readonly property bool selected: root.mode === index
                readonly property bool armed: root.deleting && selected && index === 0

                Layout.fillHeight: true
                Layout.fillWidth: true
                Layout.preferredWidth: 1
                accent: armed ? root.deleteColor : root.accent
                fontSize: 11
                glow: selected
                radius: 10
                solid: selected
                text: armed ? "HOT CUE " + Lang.t("DEL", "BORRAR") : modelData

                onTapped: {
                    if (selected && index === 0)
                        root.deleting = !root.deleting;
                    else
                        root.selectMode(index);
                }
            }
        }
    }
    Loader {
        Layout.fillHeight: true
        Layout.fillWidth: true
        sourceComponent: root.mode === 0 ? hotcues : root.mode === 1 ? introOutro : sampler
    }
    Text {
        Layout.fillWidth: true
        color: loopEnabled.value > 0 ? root.accent : "#aab4bf"
        font.bold: true
        font.family: Theme.fontFamily
        font.pixelSize: 12
        horizontalAlignment: Text.AlignHCenter
        text: Lang.t("LOOP %1 beats%2   ·   JUMP %3 beats", "LOOP %1 beats%2   ·   SALTO %3 beats")
                .arg(loopSize.value >= 1 ? loopSize.value : "1/" + Math.round(1 / Math.max(loopSize.value, 0.03125)))
                .arg(loopEnabled.value > 0 ? Lang.t(" (on)", " (activo)") : "")
                .arg(jumpSize.value >= 1 ? jumpSize.value : "1/" + Math.round(1 / Math.max(jumpSize.value, 0.03125)))
    }

    Component {
        id: hotcues

        RowLayout {
            spacing: 6

            Repeater {
                model: 4

                NHotCuePad {
                    required property int index

                    Layout.fillHeight: true
                    Layout.fillWidth: true
                    Layout.preferredWidth: 1
                    baseAccent: root.accent
                    deleting: root.deleting
                    group: root.group
                    number: index + 1
                    trackLoaded: root.trackLoaded

                    onCueDeleted: root.deleting = false
                }
            }
        }
    }
    Component {
        id: introOutro

        RowLayout {
            spacing: 6

            Repeater {
                model: [
                    {"key": "intro_start", "en": "INTRO START", "es": "INTRO INICIO"},
                    {"key": "intro_end", "en": "INTRO END", "es": "INTRO FIN"},
                    {"key": "outro_start", "en": "OUTRO START", "es": "OUTRO INICIO"},
                    {"key": "outro_end", "en": "OUTRO END", "es": "OUTRO FIN"}
                ]

                NHoldButton {
                    id: marker

                    required property var modelData

                    Layout.fillHeight: true
                    Layout.fillWidth: true
                    Layout.preferredWidth: 1
                    accent: root.accent
                    enabled: root.trackLoaded
                    fontSize: 12
                    glow: markerSet.value > 0
                    group: root.group
                    key: modelData.key + "_activate"
                    lit: markerSet.value > 0
                    radius: 10
                    text: Lang.t(modelData.en, modelData.es)

                    Mixxx.ControlProxy {
                        id: markerSet

                        group: root.group
                        key: marker.modelData.key + "_enabled"
                    }
                }
            }
        }
    }
    Component {
        id: sampler

        Rectangle {
            border.color: "#333c47"
            border.width: 1
            color: "#171c22"
            radius: 10

            Text {
                anchors.centerIn: parent
                color: "#aab4bf"
                font.family: Theme.fontFamily
                font.pixelSize: 13
                horizontalAlignment: Text.AlignHCenter
                text: Lang.t("Sampler: coming soon", "Sampler: próximamente")
                width: parent.width - 8
                wrapMode: Text.WordWrap
            }
        }
    }
}
