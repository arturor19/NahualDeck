pragma Singleton
import QtQuick

/// The colours of the NahualDeck screens: one for each deck and the colour of the brand.
/// Nahual/NThemeStore.qml keeps them between sessions; Nahual/NThemeEditor.qml changes them.
QtObject {
    id: root

    property color accent1: "#6a9fd8"
    property color accent2: "#d49a6e"
    property color brand: "#62bfa9"
    /// the colour window (Nahual/NThemeSheet.qml) is open
    property bool sheetOpen: false

    /// The ready-made themes. `pack` is "free" or "supporter" (nothing is locked yet).
    readonly property var presets: [
        {"id": "nahual", "en": "Nahual", "es": "Nahual", "pack": "free", "a1": "#6a9fd8", "a2": "#d49a6e", "brand": "#62bfa9"},
        {"id": "neon", "en": "Neon", "es": "Neón", "pack": "supporter", "a1": "#00e5ff", "a2": "#ff2bd6", "brand": "#b6ff00"},
        {"id": "sunset", "en": "Sunset", "es": "Atardecer", "pack": "supporter", "a1": "#ff7a59", "a2": "#b06cff", "brand": "#ffd166"},
        {"id": "ice", "en": "Ice", "es": "Hielo", "pack": "supporter", "a1": "#8fd3ff", "a2": "#e6f4ff", "brand": "#4fe0d0"},
        {"id": "forest", "en": "Forest", "es": "Bosque", "pack": "supporter", "a1": "#7ddc7a", "a2": "#e0c068", "brand": "#4fd1a1"},
        {"id": "ember", "en": "Ember", "es": "Brasa", "pack": "supporter", "a1": "#ff4d57", "a2": "#ffb020", "brand": "#ff8fa3"},
        {"id": "mono", "en": "Mono", "es": "Mono", "pack": "free", "a1": "#e8edf2", "a2": "#8b96a3", "brand": "#c9d1d9"}
    ]

    function same(a, b) {
        return Qt.colorEqual(a, b);
    }
    function isPreset(preset) {
        return same(root.accent1, preset.a1) && same(root.accent2, preset.a2) && same(root.brand, preset.brand);
    }
    function apply(preset) {
        root.accent1 = preset.a1;
        root.accent2 = preset.a2;
        root.brand = preset.brand;
    }
    /// 0xRRGGBB, the way the colours are stored
    function toNumber(color) {
        return (Math.round(color.r * 255) << 16) | (Math.round(color.g * 255) << 8) | Math.round(color.b * 255);
    }
    function fromNumber(value) {
        return Qt.rgba(((value >> 16) & 255) / 255, ((value >> 8) & 255) / 255, (value & 255) / 255, 1);
    }
}
