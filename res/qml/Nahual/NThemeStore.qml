import "../Picker"
import Mixxx 1.0 as Mixxx
import QtQuick

/// Keeps the colours of NdTheme in `[NdTheme]` (saved by the program at once, see
/// ThemeOptions). Created once, by the main window.
Item {
    id: root

    property bool loading: true

    function load() {
        root.loading = true;
        // a colour that is not there (black) leaves the one the theme already has
        if (accent1.value > 0)
            NdTheme.accent1 = NdTheme.fromNumber(accent1.value);
        if (accent2.value > 0)
            NdTheme.accent2 = NdTheme.fromNumber(accent2.value);
        if (brand.value > 0)
            NdTheme.brand = NdTheme.fromNumber(brand.value);
        root.loading = false;
    }

    Mixxx.ControlProxy {
        id: accent1

        group: "[NdTheme]"
        key: "accent1"
    }
    Mixxx.ControlProxy {
        id: accent2

        group: "[NdTheme]"
        key: "accent2"
    }
    Mixxx.ControlProxy {
        id: brand

        group: "[NdTheme]"
        key: "brand"
    }
    Connections {
        function onAccent1Changed() {
            if (!root.loading)
                accent1.value = NdTheme.toNumber(NdTheme.accent1);
        }
        function onAccent2Changed() {
            if (!root.loading)
                accent2.value = NdTheme.toNumber(NdTheme.accent2);
        }
        function onBrandChanged() {
            if (!root.loading)
                brand.value = NdTheme.toNumber(NdTheme.brand);
        }

        target: NdTheme
    }
    Component.onCompleted: root.load()
}
