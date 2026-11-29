import "Lang"
import "." as Skin
import "Picker"
import "Theme"
import Mixxx 1.0 as Mixxx
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

/// Popup to choose the effect of the focused slot of the Beat FX unit.
///  - FX SELECT (controller)  -> opens the popup on the current effect
///  - BROWSE knob (turn)      -> move through the effects
///  - FX SELECT again / knob press -> apply the highlighted effect and close
///  - SHIFT+FX SELECT / SHIFT+knob press -> close without changing anything
/// By touch: tap an effect to apply it, X to close.
Item {
    id: root

    // 1 = effect unit of deck 1, 2 = unit of deck 2: chosen with < and > of the controller
    readonly property int unitNumber: skinProxies.item && skinProxies.item.unitValue >= 2 ? 2 : 1
    property bool open: false
    property int slotNumber: 1
    property int currentRow: 0
    readonly property var slot: Mixxx.EffectsManager.getEffectSlot(unitNumber, slotNumber)
    readonly property var effects: Mixxx.EffectsManager.visibleEffectsModel
    readonly property color accent: unitNumber === 2 ? "#ff8a3d" : "#3d8bff"

    function currentEffectRow() {
        const id = root.slot ? root.slot.effectId : "";
        for (let i = 0; i < effects.rowCount(); ++i) {
            if ((effects.get(i).effectId || "") === (id || ""))
                return i;
        }
        return 0;
    }
    function focusedSlot() {
        return Math.round(unitNumber === 2 ? focusedProxy2.value : focusedProxy1.value);
    }
    function openPicker() {
        PickerState.close(); // the knob must only drive one browser
        const f = focusedSlot();
        root.slotNumber = f >= 1 && f <= 3 ? f : 1;
        root.currentRow = currentEffectRow();
        root.open = true;
        openTimer.restart();
    }
    function closePicker() {
        root.open = false;
    }
    function applyCurrent() {
        const n = effects.rowCount();
        if (n > 0 && root.slot) {
            const id = effects.get(Math.max(0, Math.min(root.currentRow, n - 1))).effectId || "";
            if (root.slot.effectId !== id)
                root.slot.effectId = id;
        }
        root.open = false;
    }
    function move(offset) {
        const n = effects.rowCount();
        if (n === 0 || offset === 0)
            return;
        root.currentRow = Mixxx.MathUtils.positiveModulo(root.currentRow + offset, n);
        list.positionViewAtIndex(root.currentRow, ListView.Contain);
    }

    anchors.fill: parent
    z: 1100

    onUnitNumberChanged: {
        if (open) {
            const f = focusedSlot();
            slotNumber = f >= 1 && f <= 3 ? f : 1;
            currentRow = currentEffectRow();
            openTimer.restart();
        }
    }
    onOpenChanged: {
        if (skinProxies.item)
            skinProxies.item.openValue = open ? 1 : 0;
    }

    Timer {
        id: openTimer

        interval: 60

        onTriggered: list.positionViewAtIndex(root.currentRow, ListView.Center)
    }

    // ---- controls shared with the controller script -------------------------
    Mixxx.SkinControlCreator {
        buttonMode: Mixxx.SkinControlCreator.ButtonMode.Push
        defaultValue: 1
        group: "[Skin]"
        key: "fx_picker_available"
    }
    Mixxx.SkinControlCreator {
        buttonMode: Mixxx.SkinControlCreator.ButtonMode.Push
        group: "[Skin]"
        key: "fx_picker_press"
    }
    Mixxx.SkinControlCreator {
        buttonMode: Mixxx.SkinControlCreator.ButtonMode.Push
        group: "[Skin]"
        key: "fx_picker_cancel"
    }
    // Pad mode of each deck reported by the controller script: 1 = Loop, 2 = Beat Jump, 3 = CUE.
    // The Loop / Beat Jump / CUE tabs of the deck (Deck/ControlTabs.qml) follow it.
    Mixxx.SkinControlCreator {
        buttonMode: Mixxx.SkinControlCreator.ButtonMode.Push
        group: "[Skin]"
        key: "pad_tab_1"
    }
    Mixxx.SkinControlCreator {
        buttonMode: Mixxx.SkinControlCreator.ButtonMode.Push
        group: "[Skin]"
        key: "pad_tab_2"
    }
    // Beat Jump pad pressed on the controller (1..8): the Beat Jump panel flashes that jump
    Mixxx.SkinControlCreator {
        buttonMode: Mixxx.SkinControlCreator.ButtonMode.Push
        group: "[Skin]"
        key: "beatjump_flash_1"
    }
    Mixxx.SkinControlCreator {
        buttonMode: Mixxx.SkinControlCreator.ButtonMode.Push
        group: "[Skin]"
        key: "beatjump_flash_2"
    }
    Mixxx.SkinControlCreator {
        buttonMode: Mixxx.SkinControlCreator.ButtonMode.Push
        group: "[Skin]"
        key: "fx_picker_open"
    }
    // effect unit (deck) driven by the controller: shared with the script
    Mixxx.SkinControlCreator {
        buttonMode: Mixxx.SkinControlCreator.ButtonMode.Push
        defaultValue: 1
        group: "[Skin]"
        key: "fx_unit"
    }
    // QML finishes the objects of a component in reverse order, so a ControlProxy declared
    // next to the SkinControlCreators above would look for its control before it exists
    // and never connect. These proxies are created only once everything is complete.
    Loader {
        id: skinProxies

        active: false
        sourceComponent: skinProxiesComponent
    }
    Component {
        id: skinProxiesComponent

        Item {
            readonly property bool connected: pressProxy.initialized && cancelProxy.initialized && openProxy.initialized
            property alias openValue: openProxy.value
            property alias unitValue: unitProxy.value

            Mixxx.ControlProxy {
                id: unitProxy

                group: "[Skin]"
                key: "fx_unit"
            }
            Mixxx.ControlProxy {
                id: openProxy

                group: "[Skin]"
                key: "fx_picker_open"
            }
            Mixxx.ControlProxy {
                id: pressProxy

                group: "[Skin]"
                key: "fx_picker_press"

                onValueChanged: value => {
                    if (value === 0)
                        return;
                    toastTimer.restart(); // shows that the controller press arrived
                    if (root.open)
                        root.applyCurrent();
                    else
                        root.openPicker();
                }
            }
            Mixxx.ControlProxy {
                id: cancelProxy

                group: "[Skin]"
                key: "fx_picker_cancel"

                onValueChanged: value => {
                    if (value !== 0 && root.open)
                        root.closePicker();
                }
            }
        }
    }
    Component.onCompleted: skinProxies.active = true
    // The FLX4 script turns this on when it starts: shows whether the script runs at all
    Mixxx.ControlProxy {
        id: scriptProbe

        group: "[EffectRack1_EffectUnit1]"
        key: "show_focus"
    }
    Mixxx.ControlProxy {
        id: focusedProxy1

        group: "[EffectRack1_EffectUnit1]"
        key: "focused_effect"
    }
    Mixxx.ControlProxy {
        id: focusedProxy2

        group: "[EffectRack1_EffectUnit2]"
        key: "focused_effect"
    }
    Mixxx.ControlProxy {
        group: "[Library]"
        key: "MoveVertical"

        onValueChanged: value => {
            if (value !== 0 && root.open)
                root.move(value);
        }
    }
    Mixxx.ControlProxy {
        group: "[Library]"
        key: "MoveDown"

        onValueChanged: value => {
            if (value !== 0 && root.open)
                root.move(1);
        }
    }
    Mixxx.ControlProxy {
        group: "[Library]"
        key: "MoveUp"

        onValueChanged: value => {
            if (value !== 0 && root.open)
                root.move(-1);
        }
    }
    Mixxx.ControlProxy {
        group: "[Library]"
        key: "GoToItem"

        onValueChanged: value => {
            if (value !== 0 && root.open)
                root.applyCurrent();
        }
    }
    Mixxx.ControlProxy {
        group: "[Library]"
        key: "MoveFocusBackward"

        onValueChanged: value => {
            if (value !== 0 && root.open)
                root.closePicker();
        }
    }

    // ---- look ---------------------------------------------------------------
    Timer {
        id: toastTimer

        interval: 1500
    }
    Rectangle {
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.top: parent.top
        anchors.topMargin: 10
        color: "#ee16161a"
        border.color: root.accent
        height: 40
        radius: 20
        visible: toastTimer.running
        width: toastLabel.implicitWidth + 40

        Text {
            id: toastLabel

            anchors.centerIn: parent
            color: "white"
            font.bold: true
            font.pixelSize: 16
            text: qsTr("FX SELECT ✓")
        }
    }
    Rectangle {
        anchors.fill: parent
        color: "#aa000000"
        visible: root.open

        MouseArea {
            anchors.fill: parent

            onClicked: root.closePicker()
        }
    }
    Rectangle {
        anchors.centerIn: parent
        visible: root.open
        border.color: root.accent
        border.width: 2
        color: "#ee16161a"
        height: Math.min(parent.height - 40, 640)
        radius: 18
        width: Math.min(parent.width - 60, 760)

        MouseArea {
            anchors.fill: parent // swallow taps so they do not close the popup
        }
        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 16
            spacing: 10

            RowLayout {
                Layout.fillWidth: true
                spacing: 12

                Rectangle {
                    Layout.preferredHeight: 44
                    Layout.preferredWidth: 190
                    color: root.accent
                    radius: 22

                    Text {
                        anchors.centerIn: parent
                        color: "#101014"
                        font.bold: true
                        font.family: Theme.fontFamily
                        font.pixelSize: 18
                        text: Lang.t("DECK %1 · EFFECT %2", "DECK %1 · EFECTO %2").arg(root.unitNumber).arg(root.slotNumber)
                    }
                }
                Text {
                    Layout.fillWidth: true
                    color: Theme.lightGray2
                    elide: Text.ElideRight
                    font.family: Theme.fontFamily
                    font.pixelSize: 15
                    text: root.slot && root.slot.loaded ? Lang.t("Current: %1", "Actual: %1").arg(root.slot.effectName) : Lang.t("No effect", "Sin efecto")
                }
                Repeater {
                    model: 2

                    Rectangle {
                        id: deckChip

                        required property int index
                        readonly property bool active: root.unitNumber === index + 1

                        Layout.preferredHeight: 44
                        Layout.preferredWidth: 44
                        border.color: index === 0 ? "#3d8bff" : "#ff8a3d"
                        border.width: 2
                        color: active ? border.color : "#2b2b31"
                        radius: 22

                        Text {
                            anchors.centerIn: parent
                            color: deckChip.active ? "#101014" : "white"
                            font.bold: true
                            font.pixelSize: 18
                            text: deckChip.index + 1
                        }
                        MouseArea {
                            anchors.fill: parent

                            onClicked: {
                                if (skinProxies.item)
                                    skinProxies.item.unitValue = deckChip.index + 1;
                            }
                        }
                    }
                }
                Rectangle {
                    Layout.preferredHeight: 44
                    Layout.preferredWidth: 44
                    color: "#2b2b31"
                    radius: 22

                    Text {
                        anchors.centerIn: parent
                        color: "white"
                        font.pixelSize: 22
                        text: "✕"
                    }
                    MouseArea {
                        anchors.fill: parent

                        onClicked: root.closePicker()
                    }
                }
            }
            ListView {
                id: list

                Layout.fillHeight: true
                Layout.fillWidth: true
                clip: true
                model: root.effects
                spacing: 6

                ScrollBar.vertical: ScrollBar {
                    policy: ScrollBar.AsNeeded
                }
                delegate: Rectangle {
                    id: row

                    required property int index
                    required property string display
                    required property string effectId
                    readonly property bool selected: index === root.currentRow
                    readonly property bool isCurrent: root.slot && (root.slot.effectId || "") === (effectId || "")

                    border.color: root.accent
                    border.width: selected ? 2 : 0
                    color: selected ? Qt.alpha(root.accent, 0.22) : "#1f1f24"
                    height: 52
                    radius: 10
                    width: list.width

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 14
                        anchors.rightMargin: 14
                        spacing: 10

                        Text {
                            Layout.fillWidth: true
                            color: "white"
                            elide: Text.ElideRight
                            font.family: Theme.fontFamily
                            font.pixelSize: 18
                            font.weight: row.selected ? Font.Bold : Font.DemiBold
                            text: row.display === "" ? Lang.t("— None —", "— Ninguno —") : row.display
                        }
                        Text {
                            color: root.accent
                            font.bold: true
                            font.pixelSize: 14
                            text: Lang.t("● ACTIVE", "● ACTIVO")
                            visible: row.isCurrent
                        }
                    }
                    MouseArea {
                        anchors.fill: parent

                        onClicked: {
                            root.currentRow = row.index;
                            root.applyCurrent();
                        }
                    }
                }
            }
            Text {
                Layout.fillWidth: true
                color: Theme.lightGray2
                elide: Text.ElideRight
                font.family: Theme.fontFamily
                font.pixelSize: 13
                text: Lang.t("Turn knob: choose   FX SELECT: apply   ◀ ▶: deck 1 / 2   SHIFT+FX SELECT: cancel   ·   Script %1   ·   Signal %2", "Girar perilla: elegir   FX SELECT: aplicar   ◀ ▶: deck 1 / 2   SHIFT+FX SELECT: cancelar   ·   Script %1   ·   Señal %2").arg(scriptProbe.value > 0 ? qsTr("OK") : qsTr("NO"))
                    .arg(skinProxies.item && skinProxies.item.connected ? qsTr("OK") : qsTr("NO"))
            }
        }
    }
}
