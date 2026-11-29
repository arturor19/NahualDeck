import "../Lang"
import Mixxx 1.0 as Mixxx
import QtQuick

/// Keeps Lang.index in a persistent skin control. Created once, by the main window.
Item {
    id: root

    Mixxx.SkinControlCreator {
        buttonMode: Mixxx.SkinControlCreator.ButtonMode.Push
        defaultValue: 0
        group: "[Skin]"
        key: "nahual_language"
        persist: true
    }
    // created once the control above exists (see the note in FxPicker.qml)
    Loader {
        id: proxies

        active: false
        sourceComponent: Component {
            Item {
                Connections {
                    target: Lang

                    function onIndexChanged() {
                        control.value = Lang.index;
                    }
                }
                Mixxx.ControlProxy {
                    id: control

                    group: "[Skin]"
                    key: "nahual_language"
                }
                Component.onCompleted: Lang.index = Math.round(control.value) === 1 ? 1 : 0
            }
        }
    }
    Component.onCompleted: proxies.active = true
}
