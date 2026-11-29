import Mixxx 1.0 as Mixxx
import QtQuick

/// NButton bound to a Mixxx push control: 1 while the finger is down, 0 on release.
NButton {
    id: root

    required property string group
    required property string key

    onDown: control.value = 1
    onUp: control.value = 0
    // never leave the control pressed if the button goes away under the finger
    Component.onDestruction: {
        if (held)
            control.value = 0;
    }

    Mixxx.ControlProxy {
        id: control

        group: root.group
        key: root.key
    }
}
