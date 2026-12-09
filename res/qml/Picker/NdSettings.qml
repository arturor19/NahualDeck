pragma Singleton
import QtQuick

/// The NahualDeck settings window (Nahual/NSettingsSheet.qml) is open.
QtObject {
    property bool open: false
    // the music folders window (Nahual/NFolderSheet.qml)
    property bool foldersOpen: false
    // the section shown in the settings window
    property string section: "audio"
    // time of the track on the decks: 0 remaining, 1 elapsed, 2 both
    property int timeMode: 0
}
