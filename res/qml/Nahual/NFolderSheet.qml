import "../Lang"
import "../Picker"
import Mixxx 1.0 as Mixxx
import QtQuick
import QtQuick.Layouts

/// Where the music is: the folders of the library on one side and, to add another one,
/// a folder browser made for fingers. USB sticks and SD cards are added automatically.
Loader {
    id: root

    active: NdSettings.foldersOpen
    anchors.fill: parent
    sourceComponent: sheetComponent
    z: 1095

    Component {
        id: sheetComponent

        Item {
            id: sheet

            readonly property string base: Mixxx.Library.storageRoot()
            property string current: base
            property var folders: Mixxx.Library.musicFolders()
            property var children_: Mixxx.Library.subFolders(current)
            readonly property int songsHere: Mixxx.Library.audioFileCount(current)
            // the folder of the library that contains the one on screen, if any
            readonly property string includedIn: folders.find(f => current === f || current.startsWith(f + "/")) ?? ""
            property string confirmRemove: ""
            property string message: ""

            function isRemovable(path) {
                return path.startsWith("/storage/") && !path.startsWith("/storage/emulated");
            }
            function pretty(path) {
                const clean = path.replace(/\/+$/, "");
                if (clean === sheet.base)
                    return Lang.t("Phone storage", "Memoria del teléfono");
                return clean.startsWith(sheet.base + "/") ? clean.slice(sheet.base.length + 1) : clean;
            }
            function reload() {
                sheet.folders = Mixxx.Library.musicFolders();
            }
            function add() {
                const result = Mixxx.Library.addSource(Mixxx.Library.folderUrl(sheet.current));
                if (result === 0) {
                    Mixxx.Library.rescanLibrary();
                    sheet.message = Lang.t("Folder added. Looking for songs…", "Carpeta agregada. Buscando canciones…");
                } else {
                    sheet.message = Lang.t("This folder could not be added. Check the file access permission.", "No se pudo agregar. Revisa el permiso de acceso a los archivos.");
                }
                sheet.reload();
            }
            function remove(path) {
                // two taps: the first one only asks
                if (sheet.confirmRemove !== path) {
                    sheet.confirmRemove = path;
                    return;
                }
                sheet.confirmRemove = "";
                // hides its songs but keeps their cues and grids; no file is touched
                Mixxx.Library.removeSource(Mixxx.Library.folderUrl(path), 1);
                sheet.message = Lang.t("Folder removed. Your files were not deleted.", "Carpeta quitada. Tus archivos no se borraron.");
                sheet.reload();
            }

            Rectangle {
                anchors.fill: parent
                color: "#b0000000"

                MouseArea {
                    anchors.fill: parent
                }
            }
            Rectangle {
                anchors.fill: parent
                anchors.margins: 14
                border.color: NdTheme.brand
                border.width: 2
                color: "#101318"
                radius: 16

                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: 14
                    spacing: 10

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8

                        Text {
                            Layout.fillWidth: true
                            color: "#f2f5f7"
                            elide: Text.ElideRight
                            font.bold: true
                            font.pixelSize: 18
                            text: Lang.t("MUSIC FOLDERS", "CARPETAS DE MÚSICA")
                        }
                        Text {
                            color: "#62bfa9"
                            font.pixelSize: 12
                            text: Lang.t("Scanning…", "Escaneando…")
                            visible: Mixxx.Library.libraryScanActive
                        }
                        NButton {
                            Layout.preferredHeight: 36
                            Layout.preferredWidth: 150
                            accent: "#8b96a3"
                            enabled: !Mixxx.Library.libraryScanActive
                            glow: false
                            objectName: "foldersRescan"
                            text: Lang.t("Scan again", "Volver a escanear")

                            onTapped: Mixxx.Library.rescanLibrary()
                        }
                        NButton {
                            Layout.preferredHeight: 36
                            Layout.preferredWidth: 110
                            accent: NdTheme.brand
                            lit: true
                            objectName: "foldersDone"
                            text: Lang.t("Done", "Listo")

                            onTapped: NdSettings.foldersOpen = false
                        }
                    }
                    RowLayout {
                        Layout.fillHeight: true
                        Layout.fillWidth: true
                        spacing: 12

                        // the folders of the library
                        NSettingsCard {
                            Layout.fillHeight: true
                            Layout.fillWidth: true
                            Layout.preferredWidth: 4
                            title: Lang.t("IN YOUR LIBRARY", "EN TU BIBLIOTECA")

                            ListView {
                                Layout.fillWidth: true
                                Layout.preferredHeight: Math.max(60, sheet.height - 190)
                                boundsBehavior: Flickable.StopAtBounds
                                clip: true
                                model: sheet.folders
                                spacing: 6

                                delegate: Rectangle {
                                    id: entry

                                    required property string modelData

                                    color: "#1d242c"
                                    height: 44
                                    radius: 10
                                    width: ListView.view.width

                                    RowLayout {
                                        anchors.fill: parent
                                        anchors.leftMargin: 10
                                        anchors.rightMargin: 6
                                        spacing: 6

                                        Text {
                                            Layout.fillWidth: true
                                            color: "#f2f5f7"
                                            elide: Text.ElideMiddle
                                            font.pixelSize: 13
                                            text: sheet.pretty(entry.modelData)
                                        }
                                        Text {
                                            color: "#8b96a3"
                                            font.pixelSize: 11
                                            text: Lang.t("USB / SD (automatic)", "USB / SD (automática)")
                                            visible: sheet.isRemovable(entry.modelData)
                                        }
                                        NButton {
                                            Layout.preferredHeight: 32
                                            Layout.preferredWidth: 90
                                            accent: "#e5675f"
                                            glow: false
                                            lit: sheet.confirmRemove === entry.modelData
                                            text: lit ? Lang.t("Sure?", "¿Seguro?") : Lang.t("Remove", "Quitar")
                                            visible: !sheet.isRemovable(entry.modelData)

                                            onTapped: sheet.remove(entry.modelData)
                                        }
                                    }
                                }
                            }
                        }
                        // add another one
                        NSettingsCard {
                            Layout.fillHeight: true
                            Layout.fillWidth: true
                            Layout.preferredWidth: 5
                            title: Lang.t("ADD A FOLDER", "AGREGAR UNA CARPETA")

                            RowLayout {
                                spacing: 8

                                NButton {
                                    Layout.preferredHeight: 36
                                    Layout.preferredWidth: 48
                                    accent: "#8b96a3"
                                    enabled: sheet.current !== sheet.base
                                    fontSize: 18
                                    glow: false
                                    objectName: "foldersUp"
                                    text: "↑"

                                    onTapped: sheet.current = sheet.current.slice(0, sheet.current.lastIndexOf("/"))
                                }
                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 0

                                    Text {
                                        Layout.fillWidth: true
                                        color: "#f2f5f7"
                                        elide: Text.ElideLeft
                                        font.bold: true
                                        font.pixelSize: 13
                                        text: sheet.pretty(sheet.current)
                                    }
                                    Text {
                                        color: "#8b96a3"
                                        font.pixelSize: 11
                                        text: sheet.songsHere + Lang.t(" songs here", " canciones aquí")
                                    }
                                }
                                NButton {
                                    Layout.preferredHeight: 36
                                    Layout.preferredWidth: 130
                                    accent: "#62bfa9"
                                    // not the whole storage: ringtones and voice notes are in it
                                    enabled: sheet.current !== sheet.base && sheet.includedIn === ""
                                    lit: enabled
                                    objectName: "foldersAdd"
                                    text: sheet.includedIn !== "" ? Lang.t("✓ Included", "✓ Incluida") : Lang.t("+ Add this one", "+ Agregar esta")

                                    onTapped: sheet.add()
                                }
                            }
                            ListView {
                                Layout.fillWidth: true
                                Layout.preferredHeight: Math.max(60, sheet.height - 235)
                                boundsBehavior: Flickable.StopAtBounds
                                clip: true
                                model: sheet.children_
                                spacing: 4

                                delegate: Rectangle {
                                    id: folder

                                    required property string modelData

                                    color: tap.pressed ? "#2b3540" : "#1d242c"
                                    height: 40
                                    radius: 8
                                    width: ListView.view.width

                                    Text {
                                        anchors.fill: parent
                                        anchors.leftMargin: 10
                                        anchors.rightMargin: 10
                                        color: "#f2f5f7"
                                        elide: Text.ElideRight
                                        font.pixelSize: 13
                                        text: folder.modelData + "  ›"
                                        verticalAlignment: Text.AlignVCenter
                                    }
                                    TapHandler {
                                        id: tap

                                        onTapped: sheet.current = sheet.current + "/" + folder.modelData
                                    }
                                }
                            }
                        }
                    }
                    Text {
                        Layout.fillWidth: true
                        color: "#aab4bf"
                        elide: Text.ElideRight
                        font.pixelSize: 11
                        text: sheet.message !== "" ? sheet.message : Lang.t("Tap a folder to open it. USB sticks and SD cards are added automatically.", "Toca una carpeta para abrirla. Las memorias USB y SD se agregan solas.")
                    }
                }
            }
        }
    }
}
