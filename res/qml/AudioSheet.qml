import "Lang"
import "Theme"
import Mixxx 1.0 as Mixxx
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

/// Audio panel: which output plays the main mix and which one the headphones (automatic
/// by default, follows the connected devices), plus the delay alignment. With the master
/// on USB (which arrives late) and the monitor on the 3.5 mm jack, delay the headphones
/// until both sound together. Bluetooth is not offered (see SoundManager).
/// Delays are stored by Mixxx ([Master],headDelay / delay, 0-500 ms).
Popup {
    id: root

    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
    height: Math.min(parent ? parent.height - 12 : 480, 560)
    modal: false
    padding: 14
    parent: Overlay.overlay
    width: Math.min(parent ? parent.width - 24 : 640, 660)
    x: Math.round(((parent ? parent.width : width) - width) / 2)
    y: Math.round(((parent ? parent.height : height) - height) / 2)
    z: 900

    background: Rectangle {
        border.color: Qt.alpha(Theme.blue, 0.55)
        border.width: 2
        color: "#f016161a"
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

    // --- Output routing -----------------------------------------------------------
    property bool autoRouting: true
    // 0 = the rate of the output device; 5 / 6 / 7 = 1024 / 2048 / 4096 frames (23 / 46 / 93 ms at 44.1 kHz)
    property int bufferIndex: 6
    property int sampleRatePref: 0
    property var choices: []
    property string headName: ""
    property string mainName: ""
    property bool splitCable: false

    function refresh() {
        choices = Mixxx.SoundManager.simpleOutputChoices();
        mainName = Mixxx.SoundManager.simpleMainOutput();
        headName = Mixxx.SoundManager.simpleHeadphoneOutput();
        autoRouting = Mixxx.SoundManager.autoRouting();
        splitCable = Mixxx.SoundManager.splitCable();
        sampleRatePref = Mixxx.SoundManager.preferredSampleRate();
        bufferIndex = Mixxx.SoundManager.audioBuffer();
    }
    function channelsOf(name) {
        for (let i = 0; i < choices.length; ++i) {
            if (choices[i].name === name)
                return choices[i].channels;
        }
        return 0;
    }
    function kindLabel(kind) {
        switch (kind) {
        case "usb":
            return qsTr("🔌 USB");
        case "jack":
            return qsTr("🎧 Jack 3.5 mm");
        case "speaker":
            return Lang.t("📱 Phone speaker", "📱 Bocina del celular");
        case "hdmi":
            return qsTr("📺 HDMI");
        default:
            return Lang.t("🔈 Output", "🔈 Salida");
        }
    }
    // Two roles can share a device only if it has 4 channels (main 1-2, headphones 3-4).
    function conflicts(name, otherName) {
        return name === otherName && channelsOf(name) < 4;
    }

    // Picking the output the other role has swaps them.
    function pickMain(name) {
        if (splitCable) {
            useSplitCable(name);
            return;
        }
        const head = conflicts(name, headName) ? mainName : headName;
        Mixxx.SoundManager.setSimpleRouting(name, head);
    }
    function pickHead(name) {
        const main = conflicts(name, mainName) ? headName : mainName;
        Mixxx.SoundManager.setSimpleRouting(main, name);
    }

    function useSplitCable(name) {
        Mixxx.SoundManager.setSimpleRouting(name, "");
        Mixxx.SoundManager.setSplitCable(true);
    }
    // the 3.5 mm jack if there is one, else the output of the master
    function toggleSplitCable() {
        if (splitCable) {
            Mixxx.SoundManager.setSplitCable(false);
            return;
        }
        const jack = choices.find(choice => choice.kind === "jack");
        useSplitCable(jack ? jack.name : mainName);
    }

    onAboutToShow: refresh()

    Connections {
        function onRoutingChanged() {
            root.refresh();
        }

        target: Mixxx.SoundManager
    }

    /// A selectable output: kind + device name
    component OutputChip: Rectangle {
        id: chip

        property color accent: Theme.blue
        property bool disabled: false
        property string kind: ""
        property string label: ""
        property bool selected: false

        signal clicked

        // implicit size for use inside a Flow (Layout.* is ignored there), Layout.* for
        // use inside a RowLayout
        Layout.preferredHeight: 52
        Layout.preferredWidth: 168
        border.color: selected ? accent : "#3a3a44"
        implicitHeight: 52
        implicitWidth: 168
        border.width: selected ? 2 : 1
        color: chipArea.pressed ? "#3a3a42" : (selected ? Qt.alpha(accent, 0.18) : "#2a2a30")
        opacity: disabled ? 0.35 : 1
        radius: 10

        Column {
            anchors.centerIn: parent
            spacing: 1
            width: parent.width - 16

            Text {
                color: "white"
                elide: Text.ElideRight
                font.pixelSize: 14
                font.weight: Font.DemiBold
                horizontalAlignment: Text.AlignHCenter
                text: chip.kind
                width: parent.width
            }
            Text {
                color: Theme.lightGray2
                elide: Text.ElideRight
                font.pixelSize: 11
                horizontalAlignment: Text.AlignHCenter
                text: chip.label
                visible: text.length > 0
                width: parent.width
            }
        }
        MouseArea {
            id: chipArea

            anchors.fill: parent
            enabled: !chip.disabled

            onClicked: chip.clicked()
        }
    }

    /// Role row: title + wrapping list of chips
    component RoleRow: ColumnLayout {
        id: role

        property color accent: Theme.blue
        property bool allowNone: false
        property string current: ""
        property string otherName: ""
        required property string title

        signal picked(string name)

        Layout.fillWidth: true
        spacing: 6

        Text {
            color: "white"
            font.family: Theme.fontFamily
            font.pixelSize: 16
            font.weight: Font.DemiBold
            text: role.title
        }
        Flow {
            Layout.fillWidth: true
            // A Flow inside a layout reports 0 height until it knows its width: follow the
            // laid out children instead.
            Layout.preferredHeight: childrenRect.height
            spacing: 8

            OutputChip {
                accent: role.accent
                kind: Lang.t("— None", "— Ninguno")
                selected: role.current === ""
                visible: role.allowNone

                onClicked: role.picked("")
            }
            Repeater {
                model: root.choices

                delegate: OutputChip {
                    required property var modelData

                    accent: role.accent
                    // the master cannot be left without an output
                    disabled: role.allowNone && role.current === "" && root.conflicts(modelData.name, role.otherName)
                    kind: root.kindLabel(modelData.kind)
                    label: modelData.name
                    selected: role.current === modelData.name

                    onClicked: role.picked(modelData.name)
                }
            }
        }
    }

    /// One delay control: big value, -10/-1/+1/+10 and a slider
    component DelayRow: ColumnLayout {
        id: row

        property color accent: Theme.blue
        required property string ctrlKey
        required property string subtitle
        required property string title

        Layout.fillWidth: true
        spacing: 4

        Mixxx.ControlProxy {
            id: proxy

            group: "[Master]"
            key: row.ctrlKey
        }
        function nudge(d) {
            proxy.value = Math.max(0, Math.min(500, Math.round(proxy.value) + d));
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 8

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 0

                Text {
                    color: "white"
                    font.family: Theme.fontFamily
                    font.pixelSize: 16
                    font.weight: Font.DemiBold
                    text: row.title
                }
                Text {
                    Layout.fillWidth: true
                    color: Theme.lightGray2
                    elide: Text.ElideRight
                    font.pixelSize: 12
                    text: row.subtitle
                }
            }
            Repeater {
                model: [-10, -1]

                delegate: Rectangle {
                    required property int modelData

                    Layout.preferredHeight: 40
                    Layout.preferredWidth: 52
                    color: minusArea.pressed ? "#3a3a42" : "#2a2a30"
                    radius: 10

                    Text {
                        anchors.centerIn: parent
                        color: "white"
                        font.pixelSize: 16
                        font.weight: Font.DemiBold
                        text: parent.modelData
                    }
                    MouseArea {
                        id: minusArea

                        anchors.fill: parent

                        onClicked: row.nudge(parent.modelData)
                    }
                }
            }
            Rectangle {
                Layout.preferredHeight: 40
                Layout.preferredWidth: 96
                border.color: row.accent
                border.width: 2
                color: "#101014"
                radius: 10

                Text {
                    anchors.centerIn: parent
                    color: "white"
                    font.bold: true
                    font.pixelSize: 20
                    text: Math.round(proxy.value) + " ms"
                }
            }
            Repeater {
                model: [1, 10]

                delegate: Rectangle {
                    required property int modelData

                    Layout.preferredHeight: 40
                    Layout.preferredWidth: 52
                    color: plusArea.pressed ? "#3a3a42" : "#2a2a30"
                    radius: 10

                    Text {
                        anchors.centerIn: parent
                        color: "white"
                        font.pixelSize: 16
                        font.weight: Font.DemiBold
                        text: "+" + parent.modelData
                    }
                    MouseArea {
                        id: plusArea

                        anchors.fill: parent

                        onClicked: row.nudge(parent.modelData)
                    }
                }
            }
        }
        Slider {
            Layout.fillWidth: true
            from: 0
            stepSize: 1
            to: 500
            value: proxy.value

            onMoved: proxy.value = value
        }
    }

    contentItem: Flickable {
        clip: true
        contentHeight: column.implicitHeight
        contentWidth: width
        boundsBehavior: Flickable.StopAtBounds

        ScrollBar.vertical: ScrollBar {
        }

        ColumnLayout {
            id: column

            spacing: 10
            width: parent.width - 12

            RowLayout {
                Layout.fillWidth: true

                Text {
                    Layout.fillWidth: true
                    color: "white"
                    font.family: Theme.fontFamily
                    font.pixelSize: 20
                    font.weight: Font.DemiBold
                    text: qsTr("Audio")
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

            // Automatic / manual
            RowLayout {
                Layout.fillWidth: true
                spacing: 8

                OutputChip {
                    Layout.preferredWidth: 200
                    accent: "#3fd68f"
                    kind: Lang.t("⚡ Automatic", "⚡ Automático")
                    label: Lang.t("Follows what you plug in", "Sigue lo que conectes")
                    selected: root.autoRouting

                    onClicked: Mixxx.SoundManager.applyAutoRouting()
                }
                OutputChip {
                    Layout.preferredWidth: 200
                    accent: Theme.blue
                    kind: qsTr("🎛 Manual")
                    label: Lang.t("You pick the outputs", "Tú eliges las salidas")
                    selected: !root.autoRouting

                    onClicked: {
                        Mixxx.SoundManager.setAutoRouting(false);
                        root.autoRouting = false;
                    }
                }
            }
            Text {
                Layout.fillWidth: true
                color: Theme.lightGray2
                font.pixelSize: 12
                text: root.autoRouting ? Lang.t("When you plug in a compatible controller, a USB sound card or headphones, NahualDeck picks where the master and the cue are heard.", "Al conectar un controlador compatible, una tarjeta USB o audífonos, NahualDeck elige solo dónde suena el master y dónde el monitoreo.") : Lang.t("Pick below one output for the master and another for the headphones. Tap Automatic to let NahualDeck decide again.", "Elige abajo una salida para el master y otra para los audífonos. Pulsa Automático para volver a que NahualDeck decida.")
                wrapMode: Text.WordWrap
            }
            OutputChip {
                Layout.preferredWidth: 408
                accent: "#ff8a3d"
                kind: Lang.t("✂ Single cable (3.5 mm)", "✂ Un solo cable (3.5 mm)")
                label: Lang.t("Left: master · Right: headphones", "Izquierdo: master · Derecho: audífonos")
                selected: root.splitCable
                visible: !root.autoRouting

                onClicked: root.toggleSplitCable()
            }
            Text {
                Layout.fillWidth: true
                color: "#ff8a3d"
                font.pixelSize: 12
                text: Lang.t("Both in mono on one output; you need a splitter cable. If you unplug it, the cue is heard on the phone speaker too.", "Los dos en mono por una sola salida; necesitas un cable divisor. Si lo desconectas, el CUE también sonará en la bocina del celular.")
                visible: root.splitCable && !root.autoRouting
                wrapMode: Text.WordWrap
            }
            Text {
                Layout.fillWidth: true
                color: "#ffb84d"
                font.pixelSize: 12
                text: Lang.t("No audio outputs found.", "No se detectaron salidas de audio.")
                visible: root.choices.length === 0
            }
            RoleRow {
                accent: Theme.blue
                current: root.mainName
                otherName: root.headName
                title: Lang.t("🔊  Master (what the crowd hears)", "🔊  Master (lo que escucha el público)")

                onPicked: name => root.pickMain(name)
            }
            RoleRow {
                accent: "#3fd68f"
                allowNone: true
                visible: !root.splitCable
                current: root.headName
                otherName: root.mainName
                title: Lang.t("🎧  Headphones (monitor / cue)", "🎧  Auriculares (monitoreo / cue)")

                onPicked: name => root.pickHead(name)
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 1
                color: "#3a3a44"
            }
            Text {
                color: "white"
                font.pixelSize: 15
                font.weight: Font.DemiBold
                text: Lang.t("🎚  Audio quality", "🎚  Calidad del audio")
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: 8

                Text {
                    Layout.preferredWidth: 90
                    color: Theme.lightGray2
                    font.pixelSize: 13
                    text: Lang.t("Sample rate", "Frecuencia")
                }
                OutputChip {
                    Layout.preferredWidth: 130
                    accent: Theme.blue
                    kind: qsTr("Auto")
                    label: Lang.t("Device default", "La del dispositivo")
                    selected: root.sampleRatePref === 0

                    onClicked: {
                        Mixxx.SoundManager.setPreferredSampleRate(0);
                        root.sampleRatePref = 0;
                    }
                }
                OutputChip {
                    Layout.preferredWidth: 130
                    accent: Theme.blue
                    kind: qsTr("44.1 kHz")
                    selected: root.sampleRatePref === 44100

                    onClicked: {
                        Mixxx.SoundManager.setPreferredSampleRate(44100);
                        root.sampleRatePref = 44100;
                    }
                }
                OutputChip {
                    Layout.preferredWidth: 130
                    accent: Theme.blue
                    kind: qsTr("48 kHz")
                    selected: root.sampleRatePref === 48000

                    onClicked: {
                        Mixxx.SoundManager.setPreferredSampleRate(48000);
                        root.sampleRatePref = 48000;
                    }
                }
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: 8

                Text {
                    Layout.preferredWidth: 90
                    color: Theme.lightGray2
                    font.pixelSize: 13
                    text: qsTr("Buffer")
                }
                OutputChip {
                    Layout.preferredWidth: 130
                    accent: "#3fd68f"
                    kind: qsTr("23 ms")
                    label: Lang.t("Less delay", "Menos retraso")
                    selected: root.bufferIndex === 5

                    onClicked: {
                        Mixxx.SoundManager.setAudioBuffer(5);
                        root.bufferIndex = 5;
                    }
                }
                OutputChip {
                    Layout.preferredWidth: 130
                    accent: "#3fd68f"
                    kind: qsTr("46 ms")
                    label: Lang.t("Balanced", "Equilibrado")
                    selected: root.bufferIndex === 6

                    onClicked: {
                        Mixxx.SoundManager.setAudioBuffer(6);
                        root.bufferIndex = 6;
                    }
                }
                OutputChip {
                    Layout.preferredWidth: 130
                    accent: "#3fd68f"
                    kind: qsTr("93 ms")
                    label: Lang.t("Fewer dropouts", "Menos cortes")
                    selected: root.bufferIndex === 7

                    onClicked: {
                        Mixxx.SoundManager.setAudioBuffer(7);
                        root.bufferIndex = 7;
                    }
                }
            }
            Text {
                Layout.fillWidth: true
                color: Theme.lightGray2
                font.pixelSize: 12
                text: Lang.t("Bigger buffer = fewer dropouts but more delay. Changing either one reopens the audio (a few seconds of silence).", "Más buffer = menos cortes pero más retraso al tocar. Cambiar cualquiera reabre el audio (unos segundos sin sonido).")
                wrapMode: Text.WordWrap
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 1
                color: "#3a3a44"
            }
            Text {
                Layout.fillWidth: true
                color: Theme.lightGray2
                font.pixelSize: 12
                text: Lang.t("Alignment: USB arrives later than the jack. Delay the headphones until they sound in time with the master.", "Alineación: el USB llega más tarde que el jack. Retrasa los audífonos hasta que suenen parejos con el master.")
                wrapMode: Text.WordWrap
            }
            DelayRow {
                accent: "#3fd68f"
                ctrlKey: "headDelay"
                subtitle: Lang.t("Raise it if the headphones are heard BEFORE the master", "Súbelo si los audífonos se escuchan ANTES que el master")
                title: Lang.t("🎧  Headphone delay", "🎧  Retraso de audífonos")
            }
            DelayRow {
                accent: "#ff8a3d"
                ctrlKey: "delay"
                subtitle: Lang.t("To line up the master with a slower output", "Para alinear el master con otra salida más lenta")
                title: Lang.t("🔊  Master delay", "🔊  Retraso del master")
            }
        }
    }
}
