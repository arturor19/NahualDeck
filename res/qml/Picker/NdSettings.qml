pragma Singleton
import QtQuick

/// The NahualDeck settings window (Nahual/NSettingsSheet.qml) is open.
QtObject {
    property bool open: false
    // the music folders window (Nahual/NFolderSheet.qml)
    property bool foldersOpen: false
}
