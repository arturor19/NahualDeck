import "../Lang"
import "../Picker"
import ".." as Skin
import "../Theme"
import Mixxx 1.0 as Mixxx
import QtQuick
import QtQuick.Controls
import QtQuick.Window

/// "View" button of the toolbar: Automatic / Console / Classic / With FLX4 / Touch / With Traktor S2
/// MK2, remembered between sessions. `activeView` is what the main window has to show.
///
/// Mixxx only looks for controllers when it starts, so a controller counts as usable only
/// if it was there at start-up and has not been unplugged since.
Skin.Button {
    id: root

    // 0 automatic, 1 classic, 2 with FLX4, 3 touch, 4 with S2 MK2, 5 console
    // the console view needs a tablet or a laptop: on a phone it does not fit
    readonly property bool tallScreen: Window.height >= 540
    readonly property int mode: proxies.item ? Math.round(proxies.item.value) : 0
    readonly property bool flx4Ready: flx4.ready
    readonly property bool s2Ready: s2.ready
    readonly property bool restartNeeded: flx4.restartNeeded || s2.restartNeeded
    readonly property string activeView: mode === 1 ? "classic" : mode === 2 ? "flx4" : mode === 3 ? "touch" : mode === 4 ? "s2" : mode === 5 ? "console" : s2Ready ? "s2" : flx4Ready ? "flx4" : tallScreen ? "console" : "touch"

    component Presence: QtObject {
        property bool presentNow: false
        property bool presentAtStart: false
        property bool lost: false
        readonly property bool ready: presentAtStart && !lost && presentNow
        readonly property bool restartNeeded: presentNow && !ready

        function update(present) {
            presentNow = present;
            if (presentAtStart && !present)
                lost = true;
        }
    }

    Presence {
        id: flx4
    }
    Presence {
        id: s2
    }

    function checkController() {
        // the DDJ-400 has the same layout: it uses the same view
        flx4.update(Mixxx.Application.isMidiDeviceConnected("FLX4") || Mixxx.Application.isMidiDeviceConnected("DDJ-400"));
        // Native Instruments (0x17cc), Traktor Kontrol S2 MK2 (0x1320)
        s2.update(Mixxx.Application.isUsbDeviceConnected(0x17cc, 0x1320));
    }

    text: Lang.t("View", "Vista")

    onClicked: menu.open()
    Component.onCompleted: {
        checkController();
        flx4.presentAtStart = flx4.presentNow;
        s2.presentAtStart = s2.presentNow;
        proxies.active = true;
    }

    Timer {
        interval: 2000
        repeat: true
        running: true

        onTriggered: root.checkController()
    }
    Mixxx.SkinControlCreator {
        buttonMode: Mixxx.SkinControlCreator.ButtonMode.Push
        defaultValue: 0
        group: "[Skin]"
        key: "nahual_view_mode"
        persist: true
    }
    // created once the control above exists (see the note in FxPicker.qml)
    Loader {
        id: proxies

        active: false
        sourceComponent: Component {
            Item {
                property alias value: modeControl.value

                Mixxx.ControlProxy {
                    id: modeControl

                    group: "[Skin]"
                    key: "nahual_view_mode"
                }
            }
        }
    }
    Popup {
        id: menu

        margins: 4
        padding: 8
        width: 290
        y: root.height + 4

        background: Rectangle {
            border.color: "#62bfa9"
            border.width: 1
            color: "#f2161a20"
            radius: 12
        }
        contentItem: Column {
            spacing: 6

            Repeater {
                model: [
                    {"value": 0, "label": Lang.t("Automatic (follows the controller)", "Automática (según el controlador)")},
                    {"value": 5, "label": Lang.t("Console (tablet and laptop)", "Consola (tablet y laptop)")},
                    {"value": 1, "label": Lang.t("Classic", "Clásica")},
                    {"value": 2, "label": Lang.t("Soft outline: compatible with FLX4 / DDJ-400", "Contorno suave: compatible con FLX4 / DDJ-400")},
                    {"value": 4, "label": Lang.t("Soft outline: for Traktor S2 MK2 (experimental)", "Contorno suave: para Traktor S2 MK2 (en pruebas)")},
                    {"value": 3, "label": Lang.t("Soft outline: touch, no controller", "Contorno suave: táctil, sin controlador")}
                ]

                NButton {
                    required property var modelData

                    accent: "#62bfa9"
                    fontSize: 13
                    glow: root.mode === modelData.value
                    height: 38
                    lit: root.mode === modelData.value
                    text: modelData.label
                    width: parent.width

                    onTapped: {
                        if (proxies.item)
                            proxies.item.value = modelData.value;
                        menu.close();
                    }
                }
            }
            // options of the touch mixer
            Row {
                spacing: 6
                width: parent.width

                Repeater {
                    model: [
                        {"key": "big_eq", "label": Lang.t("Big EQ", "EQ grande")},
                        {"key": "wide", "label": Lang.t("Wide mixer", "Mixer ancho")}
                    ]

                    NButton {
                        id: option

                        required property var modelData
                        readonly property bool on: optionControl.value > 0

                        accent: "#ffd600"
                        fontSize: 13
                        glow: on
                        height: 38
                        lit: on
                        text: (on ? "✓ " : "") + modelData.label
                        width: (menu.availableWidth - 6) / 2

                        onTapped: optionControl.value = on ? 0 : 1

                        Mixxx.ControlProxy {
                            id: optionControl

                            group: "[NdMixer]"
                            key: option.modelData.key
                        }
                    }
                }
            }
            NButton {
                accent: "#62bfa9"
                fontSize: 13
                height: 38
                objectName: "colorsButton"
                text: Lang.t("Colors…", "Colores…")
                width: parent.width

                onTapped: {
                    NdTheme.sheetOpen = true;
                    menu.close();
                }
            }
            // restarts the program, so it takes a second tap
            NButton {
                property bool armed: false

                accent: armed ? "#ff4d57" : "#8b96a3"
                fontSize: 13
                height: 38
                lit: armed
                objectName: "desktopViewButton"
                text: armed ? Lang.t("Tap again: the app restarts", "Toca otra vez: la app se reinicia") : Lang.t("Desktop version", "Versión de escritorio")
                visible: Qt.platform.os !== "android" && Qt.platform.os !== "ios"
                width: parent.width

                onTapped: {
                    if (armed)
                        Mixxx.Application.switchToDesktopView();
                    else
                        armed = true;
                }
                onVisibleChanged: armed = false
            }
            Text {
                color: "#aab4bf"
                font.family: Theme.fontFamily
                font.pixelSize: 11
                text: root.s2Ready ? Lang.t("Controller connected (S2 MK2, experimental)", "Controlador conectado (S2 MK2, en pruebas)") : root.flx4Ready ? Lang.t("Compatible controller connected", "Controlador compatible conectado") : root.restartNeeded ? Lang.t("Controller found: close and reopen the app to use it", "Controlador detectado: cierra y abre la app para usarlo") : Lang.t("No controller", "Sin controlador")
                width: parent.width
                wrapMode: Text.WordWrap
            }
        }
    }
}
