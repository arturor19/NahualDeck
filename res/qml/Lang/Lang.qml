pragma Singleton
import QtQuick

/// Language of the NahualDeck screens: English by default, Spanish from the settings.
/// Both versions of each text live side by side where it is used; a binding that calls
/// t() is evaluated again when the language changes, so the screens switch at once.
/// (Nahual/NLanguageStore.qml remembers the choice between sessions.)
QtObject {
    id: root

    // 0 English, 1 Spanish
    property int index: 0
    readonly property bool spanish: index === 1

    function t(english, spanishText) {
        return root.spanish ? spanishText : english;
    }
}
