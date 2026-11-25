import "." as Skin
import "Library" as LibraryComponent
import "Picker"
import "Theme"
import Mixxx 1.0 as Mixxx
import QtQml.Models
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

/// Full-window browser to choose the track to load in a deck. Two pages:
///  - tracks  : the songs of the current source (whole library, a playlist or a crate)
///  - sources : the list of sources (library / playlists / crates)
///  - Press LOAD on the controller  -> opens for that deck (on the tracks page)
///  - BROWSE knob (turn)            -> move through the list
///  - BROWSE knob (press) / LOAD    -> load the track (tracks page) or open the source
///  - SHIFT+BROWSE (press)          -> back: tracks -> sources -> close
///  - X / tap outside               -> close
///  - Hold LOAD for 3 s             -> re-analyze the track loaded in that deck
/// Also usable by touch: tap to select, "CARGAR" or double tap to load.
Item {
    id: root

    readonly property bool open: PickerState.active
    readonly property int deckNumber: {
        const m = /Channel(\d)/.exec(PickerState.group);
        return m ? parseInt(m[1]) : 1;
    }
    readonly property color deckColor: ["#3d8bff", "#ff8a3d", "#3fd68f", "#c07bff"][deckNumber - 1]
    property var tracks: null
    property int currentRow: -1
    // browser state
    property string page: "tracks" // "tracks" | "sources"
    property string sourceKind: "all" // "all" | "playlist" | "crate"
    property int sourceId: -1
    property string sourceName: qsTr("Toda la biblioteca")
    property int sourceRow: 0
    // search: filters the songs of the current source as you type
    property string searchText: ""
    property bool oskVisible: false

    function loadCurrent() {
        if (!root.tracks || root.currentRow < 0)
            return;
        const url = root.tracks.getUrl(root.currentRow);
        Mixxx.PlayerManager.getPlayer(PickerState.group).loadTrackFromLocationUrl(url, false);
        PickerState.close();
    }
    function move(offset) {
        if (offset === 0)
            return;
        if (root.page === "sources") {
            const n = sourcesModel.count;
            if (n === 0)
                return;
            root.sourceRow = Mixxx.MathUtils.positiveModulo(root.sourceRow + offset, n);
            sourcesList.positionViewAtIndex(root.sourceRow, ListView.Contain);
            return;
        }
        if (!root.tracks)
            return;
        selectRow(Math.max(0, root.currentRow) + offset);
    }
    function refreshSources() {
        sourcesModel.clear();
        sourcesModel.append({
            "grp": qsTr("BIBLIOTECA"),
            "kind": "all",
            "path": "",
            "srcId": -1,
            "name": qsTr("Toda la biblioteca"),
            "total": -1
        });
        const devices = pickerTree.devices();
        for (let d = 0; d < devices.length; d++) {
            sourcesModel.append({
                "grp": qsTr("MEMORIAS"),
                "kind": "device",
                "srcId": d,
                "name": devices[d].name,
                "path": devices[d].path,
                "total": devices[d].count
            });
        }
        const playlists = pickerTree.playlists();
        for (let i = 0; i < playlists.length; i++) {
            sourcesModel.append({
                "grp": qsTr("PLAYLISTS"),
                "kind": "playlist",
            "path": "",
                "srcId": playlists[i].id,
                "name": playlists[i].name,
                "total": playlists[i].count
            });
        }
        const crates = pickerTree.crates();
        for (let j = 0; j < crates.length; j++) {
            sourcesModel.append({
                "grp": qsTr("CRATES"),
                "kind": "crate",
            "path": "",
                "srcId": crates[j].id,
                "name": crates[j].name,
                "total": crates[j].count
            });
        }
        sourcesModel.append({
            "grp": qsTr("HERRAMIENTAS"),
            "kind": "action",
            "path": "",
            "srcId": -2,
            "name": qsTr("Crear playlists desde las carpetas"),
            "total": -1
        });
        sourcesModel.append({
            "grp": qsTr("HERRAMIENTAS"),
            "kind": "action",
            "path": "",
            "srcId": -3,
            "name": qsTr("Actualizar memorias y limpiar lo que ya no está"),
            "total": -1
        });
    }
    // Swapped sticks: add the ones just plugged in, hide the tracks of the unplugged ones and
    // rescan so that files that no longer exist disappear from the lists
    function cleanMissing() {
        const r = pickerTree.cleanMissing();
        const keepRow = root.sourceRow;
        refreshSources();
        root.sourceRow = Math.min(keepRow, sourcesModel.count - 1);
        const parts = [];
        if (r.added > 0)
            parts.push(qsTr("%1 memoria(s) nueva(s)").arg(r.added));
        if (r.hidden > 0)
            parts.push(qsTr("%1 memoria(s) quitada(s)").arg(r.hidden));
        let text = parts.length > 0 ? qsTr("✔ ") + parts.join(", ") : qsTr("✔ Memorias al día");
        if (r.scanning)
            text += qsTr(" · buscando archivos que ya no están…");
        bannerHideTimer.interval = 5000;
        showBanner(text, r.scanning);
    }
    function createPlaylistsFromFolders() {
        const r = pickerTree.syncPlaylistsFromFolders();
        const keepRow = root.sourceRow;
        refreshSources();
        root.sourceRow = Math.min(keepRow, sourcesModel.count - 1);
        let text;
        if (r.folders === 0)
            text = qsTr("No encontré carpetas con canciones");
        else if (r.created === 0 && r.added === 0)
            text = qsTr("Playlists al día (%1 carpetas)").arg(r.folders);
        else
            text = qsTr("✔ %1 playlists nuevas, %2 canciones agregadas").arg(r.created).arg(r.added);
        bannerHideTimer.interval = 5000;
        showBanner(text, true);
    }
    function showSources() {
        // sticks plugged in or removed since the last time are picked up here
        pickerTree.syncDevices();
        refreshSources();
        let row = 0;
        for (let i = 0; i < sourcesModel.count; i++) {
            const e = sourcesModel.get(i);
            if (e.kind === root.sourceKind && e.srcId === root.sourceId) {
                row = i;
                break;
            }
        }
        root.sourceRow = row;
        root.page = "sources";
        sourcesList.positionViewAtIndex(row, ListView.Contain);
    }
    function openSource(row) {
        if (row < 0 || row >= sourcesModel.count)
            return;
        const e = sourcesModel.get(row);
        if (e.kind === "action") {
            if (e.srcId === -3)
                cleanMissing();
            else
                createPlaylistsFromFolders();
            return;
        }
        // clear the search of the source we leave (a new source starts unfiltered)
        root.searchText = "";
        root.sourceKind = e.kind;
        root.sourceId = e.srcId;
        root.sourceName = e.name;
        root.tracks = e.kind === "device" ? pickerTree.deviceTracks(e.path) : e.kind === "playlist" ? pickerTree.playlistTracks(e.srcId) : e.kind === "crate" ? pickerTree.crateTracks(e.srcId) : pickerTree.allTracks();
        root.currentRow = -1;
        root.page = "tracks";
        openTimer.restart();
    }
    // Knob press / LOAD: open the highlighted source or load the highlighted track
    function confirm() {
        if (root.page === "sources")
            openSource(root.sourceRow);
        else
            loadCurrent();
    }
    // SHIFT+knob / back button: tracks -> sources -> close
    function back() {
        if (root.page === "tracks")
            showSources();
        else
            PickerState.close();
    }
    function selectRow(row) {
        const count = view.model ? view.model.rowCount() : 0;
        if (count === 0) {
            root.currentRow = -1;
            return;
        }
        const newRow = Mixxx.MathUtils.positiveModulo(row, count);
        root.currentRow = newRow;
        selection.select(view.model.index(newRow, 0), ItemSelectionModel.ClearAndSelect | ItemSelectionModel.Rows);
        view.positionViewAtRow(newRow, Qt.AlignVCenter);
    }
    // ---- long press on LOAD: re-analyze --------------------------------
    readonly property int holdMs: 3000
    property string holdGroup: ""
    // long press on a row of the list (touch): re-analyze that song
    property var holdTrack: null
    property bool bannerIsTrack: false
    property bool rowLongPressDone: false
    // bumped when the data of the songs may have changed (analysis done, picker opened):
    // the BPM / key cells re-read the model instead of keeping what they first showed
    property int refreshTick: 0
    property string longPressConsumed: ""
    property real holdProgress: 0
    property string reanalyzeGroup: "[Channel1]"
    property string bannerText: ""
    property bool bannerBusy: false
    readonly property var reanalyzePlayer: bannerBusy && !bannerIsTrack ? Mixxx.PlayerManager.getPlayer(reanalyzeGroup) : null
    readonly property real analyzerProgress: reanalyzePlayer ? reanalyzePlayer.analyzerProgress : -1

    function startHold(group) {
        root.holdGroup = group;
        holdAnim.restart();
    }
    function startRowHold(track) {
        root.holdTrack = track;
        root.holdGroup = PickerState.group;
        holdAnim.restart();
    }
    function reanalyzeTrack(track) {
        root.rowLongPressDone = true;
        root.holdProgress = 0;
        root.holdGroup = "";
        root.holdTrack = null;
        if (!track)
            return;
        // loaded in a deck: use the deck path (it also redoes the bar line live)
        for (const g of ["[Channel1]", "[Channel2]", "[Channel3]", "[Channel4]"]) {
            const p = Mixxx.PlayerManager.getPlayer(g);
            if (p && p.isLoaded && p.currentTrack && p.currentTrack.trackLocationUrl == track.trackLocationUrl) {
                root.reanalyze(g);
                return;
            }
        }
        Mixxx.Library.reanalyze(track);
        showBanner(qsTr("Reanalizando «%1»…").arg(track.title || track.artist || ""), true);
        root.bannerIsTrack = true;
    }
    function endHold() {
        holdAnim.stop();
        root.holdTrack = null;
        root.holdProgress = 0;
        root.holdGroup = "";
    }
    function deckColorFor(group) {
        const m = /Channel(\d)/.exec(group);
        const n = m ? parseInt(m[1]) : 1;
        return ["#3d8bff", "#ff8a3d", "#3fd68f", "#c07bff"][n - 1];
    }
    function deckLabel(group) {
        const m = /Channel(\d)/.exec(group);
        return m ? "DECK " + m[1] : group;
    }
    function reanalyze(group) {
        const player = Mixxx.PlayerManager.getPlayer(group);
        const track = player ? player.currentTrack : null;
        root.holdProgress = 0;
        root.holdGroup = "";
        root.longPressConsumed = group;
        if (!track || !player.isLoaded) {
            showBanner(qsTr("%1: no hay canción cargada").arg(deckLabel(group)), false);
            return;
        }
        root.reanalyzeGroup = group;
        root.bannerIsTrack = false;
        reanalyzeTimer.pendingTrack = track;
        reanalyzeTimer.restart();
        showBanner(qsTr("Reanalizando %1…").arg(deckLabel(group)), true);
    }
    function showBanner(text, busy) {
        root.bannerText = text;
        root.bannerBusy = busy;
        bannerHideTimer.restart();
    }
    // LOAD pressed (short): open the picker for that deck; pressing LOAD of the
    // same deck again loads the highlighted track; LOAD of the other deck
    // switches the target deck.
    function toggleFor(group) {
        if (PickerState.group === group) {
            root.confirm();
        } else {
            PickerState.openFor(group);
        }
    }

    anchors.fill: parent
    z: 1000

    onSearchTextChanged: {
        if (!root.tracks)
            return;
        root.tracks.search(root.searchText);
        root.currentRow = -1;
        openTimer.restart(); // select the first result once the list has been refilled
    }
    // Physical keyboard (USB): type to search, arrows to move, Enter to load, Esc to back out.
    Keys.onPressed: event => {
        if (!root.open)
            return;
        const plain = !(event.modifiers & (Qt.ControlModifier | Qt.AltModifier | Qt.MetaModifier));
        if (event.key === Qt.Key_Escape) {
            if (root.searchText !== "")
                root.searchText = "";
            else if (root.oskVisible)
                root.oskVisible = false;
            else
                PickerState.close();
        } else if (event.key === Qt.Key_Down) {
            root.move(1);
        } else if (event.key === Qt.Key_Up) {
            root.move(-1);
        } else if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter) {
            root.oskVisible = false;
            root.confirm();
        } else if (event.key === Qt.Key_Backspace) {
            root.searchText = root.searchText.slice(0, -1);
        } else if (plain && root.page === "tracks" && event.text.length > 0 && event.text >= " " && event.text !== "\x7f" && !(event.text === " " && root.searchText === "")) {
            root.searchText += event.text;
        } else {
            return;
        }
        event.accepted = true;
    }

    onOpenChanged: {
        if (!open) {
            root.searchText = "";
            root.oskVisible = false;
            return;
        }
        root.forceActiveFocus();
        root.refreshTick++;
        // reopen where the DJ left off (same playlist/crate), library the first time
        if (!root.tracks)
            root.tracks = pickerTree.allTracks();
        root.page = "tracks";
        openTimer.restart();
    }

    LibraryComponent.SourceTree {
        id: pickerTree
    }
    ListModel {
        id: sourcesModel
    }
    Timer {
        id: openTimer

        interval: 60

        onTriggered: root.selectRow(root.currentRow >= 0 ? root.currentRow : 0)
    }

    NumberAnimation {
        id: holdAnim

        duration: root.holdMs
        from: 0
        property: "holdProgress"
        target: root
        to: 1

        onFinished: root.holdTrack ? root.reanalyzeTrack(root.holdTrack) : root.reanalyze(root.holdGroup)
    }
    Mixxx.ControlProxy {
        id: prepareProxy

        group: root.reanalyzeGroup
        key: "beats_reanalyze_prepare"
    }
    Timer {
        id: reanalyzeTimer

        property var pendingTrack: null

        interval: 60 // let the proxy follow the deck group first

        onTriggered: {
            prepareProxy.value = 1;
            prepareProxy.value = 0;
            Mixxx.Library.analyze(pendingTrack);
        }
    }
    Timer {
        id: bannerHideTimer

        interval: 6000

        onTriggered: root.bannerBusy = false
    }
    onAnalyzerProgressChanged: {
        if (!bannerBusy)
            return;
        if (analyzerProgress >= 1) {
            root.refreshTick++;
            root.bannerText = qsTr("✔ %1: rejilla y barra roja listas").arg(deckLabel(reanalyzeGroup));
            bannerHideTimer.interval = 2500;
            bannerHideTimer.restart();
        } else if (analyzerProgress >= 0) {
            root.bannerText = qsTr("Reanalizando %1… %2%").arg(deckLabel(reanalyzeGroup)).arg(Math.round(analyzerProgress * 100));
            bannerHideTimer.interval = 6000;
            bannerHideTimer.restart();
        }
    }

    Connections {
        function onReanalyzeRequested(deckGroup) {
            root.reanalyze(deckGroup);
        }

        target: PickerState
    }

    // ---- controller inputs ------------------------------------------------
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
        key: "MoveFocusForward"

        onValueChanged: value => {
            if (value !== 0 && root.open)
                root.confirm();
        }
    }
    Mixxx.ControlProxy {
        group: "[Library]"
        key: "GoToItem"

        onValueChanged: value => {
            if (value !== 0 && root.open)
                root.confirm();
        }
    }
    Mixxx.ControlProxy {
        group: "[Library]"
        key: "MoveFocusBackward"

        onValueChanged: value => {
            if (value !== 0 && root.open)
                root.back();
        }
    }
    Instantiator {
        model: 4

        delegate: Item {
            id: loadHandler

            required property int index

            // The control reports its initial value (0) when the proxy is
            // created: only a 0 that follows a real press counts as a release.
            property bool pressed: false

            Mixxx.ControlProxy {
                group: "[Channel" + (loadHandler.index + 1) + "]"
                key: "LoadSelectedTrack"

                onValueChanged: value => {
                    if (!PickerState.enabled)
                        return;
                    if (value !== 0) {
                        loadHandler.pressed = true;
                        root.longPressConsumed = "";
                        root.startHold(group);
                    } else if (loadHandler.pressed) {
                        loadHandler.pressed = false;
                        // released: a short press opens/closes the picker, a
                        // long press (already handled) does nothing more
                        const consumed = root.longPressConsumed === group;
                        root.longPressConsumed = "";
                        root.endHold();
                        if (!consumed)
                            root.toggleFor(group);
                    }
                }
            }
        }
    }

    // ---- hold / re-analysis banner (always on top of the window) -----------
    Rectangle {
        id: banner

        readonly property bool holding: root.holdGroup !== "" && root.holdProgress > 0.12
        readonly property bool shown: holding || root.bannerBusy

        anchors.horizontalCenter: parent.horizontalCenter
        anchors.top: parent.top
        anchors.topMargin: 10
        border.color: Qt.alpha("white", 0.18)
        color: "#ee16161a"
        height: 46
        opacity: shown ? 1 : 0
        radius: 23
        visible: opacity > 0
        width: Math.min(parent.width - 24, 480)
        z: 10

        Behavior on opacity {
            NumberAnimation {
                duration: 150
            }
        }

        Rectangle {
            anchors.bottom: parent.bottom
            anchors.bottomMargin: 6
            anchors.left: parent.left
            anchors.leftMargin: 22
            color: root.deckColorFor(banner.holding ? root.holdGroup : root.reanalyzeGroup)
            height: 3
            radius: 2
            width: (parent.width - 44) * (banner.holding ? root.holdProgress : Math.max(0, root.analyzerProgress))
        }
        Text {
            anchors.centerIn: parent
            anchors.verticalCenterOffset: -3
            color: "white"
            elide: Text.ElideRight
            font.family: Theme.fontFamily
            font.pixelSize: 15
            font.weight: Font.DemiBold
            text: banner.holding ? (root.holdTrack ? qsTr("Mantén presionado para reanalizar esta canción…") : qsTr("Mantén LOAD para reanalizar %1…").arg(root.deckLabel(root.holdGroup))) : root.bannerText
            width: parent.width - 32
            horizontalAlignment: Text.AlignHCenter
        }
    }

    // ---- visuals ----------------------------------------------------------
    Item {
        id: pickerLayer

        anchors.fill: parent
        enabled: root.open
        opacity: root.open ? 1 : 0
        visible: opacity > 0

        Behavior on opacity {
            NumberAnimation {
                duration: 150
                easing.type: Easing.OutCubic
            }
        }

    Rectangle {
        anchors.fill: parent
        color: "#d0000000"

        MouseArea {
            anchors.fill: parent

            onClicked: PickerState.close()
        }
    }
    Rectangle {
        id: card

        anchors.centerIn: parent
        border.color: Qt.alpha(root.deckColor, 0.6)
        border.width: 2
        color: "#16161a"
        height: Math.min(parent.height - 16, 420)
        radius: 16
        scale: root.open ? 1 : 0.94
        width: Math.min(parent.width - 24, 820)

        Behavior on scale {
            NumberAnimation {
                duration: 180
                easing.type: Easing.OutBack
            }
        }

        MouseArea {
            anchors.fill: parent // swallow clicks so the card does not close
        }
        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 12
            spacing: 8

            // header
            RowLayout {
                Layout.fillWidth: true
                spacing: 10

                Rectangle {
                    Layout.preferredHeight: 34
                    Layout.preferredWidth: 96
                    color: root.deckColor
                    radius: 17

                    Text {
                        anchors.centerIn: parent
                        color: "#101014"
                        font.bold: true
                        font.family: Theme.fontFamily
                        font.letterSpacing: 1
                        font.pixelSize: 16
                        text: "DECK " + root.deckNumber
                    }
                }
                Rectangle {
                    Layout.preferredHeight: 34
                    Layout.preferredWidth: 110
                    color: backArea.pressed ? "#3a3a40" : "#26262b"
                    radius: 17

                    Text {
                        anchors.centerIn: parent
                        color: "white"
                        font.family: Theme.fontFamily
                        font.pixelSize: 14
                        font.weight: Font.DemiBold
                        text: root.page === "tracks" ? qsTr("◀  Orígenes") : qsTr("✕  Cerrar")
                    }
                    MouseArea {
                        id: backArea

                        anchors.fill: parent

                        onClicked: root.back()
                    }
                }
                Text {
                    Layout.fillWidth: true
                    color: "white"
                    elide: Text.ElideRight
                    font.family: Theme.fontFamily
                    font.pixelSize: 20
                    font.weight: Font.DemiBold
                    text: root.page === "sources" ? qsTr("Elegir origen") : (root.sourceKind === "playlist" ? "☰  " : root.sourceKind === "crate" ? "▤  " : "♫  ") + root.sourceName
                }
                Text {
                    color: Theme.lightGray2
                    font.family: Theme.fontFamily
                    font.pixelSize: 14
                    text: root.page === "tracks" && view.model && root.currentRow >= 0 ? (root.currentRow + 1) + " / " + view.model.rowCount() : ""
                }
                Rectangle {
                    Layout.preferredHeight: 34
                    Layout.preferredWidth: 34
                    color: closeArea.pressed ? "#3a3a40" : "#26262b"
                    radius: 17

                    Text {
                        anchors.centerIn: parent
                        color: "white"
                        font.pixelSize: 18
                        text: "✕"
                    }
                    MouseArea {
                        id: closeArea

                        anchors.fill: parent

                        onClicked: PickerState.close()
                    }
                }
            }

            // search (tracks page): shows what is typed, tap to open the keyboard
            RowLayout {
                Layout.fillWidth: true
                spacing: 8
                visible: root.page === "tracks"

                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 38
                    border.color: root.oskVisible ? root.deckColor : "#33333a"
                    border.width: root.oskVisible ? 2 : 1
                    color: "#0e0e11"
                    radius: 19

                    Text {
                        anchors.left: parent.left
                        anchors.leftMargin: 16
                        anchors.right: clearSearch.left
                        anchors.verticalCenter: parent.verticalCenter
                        color: root.searchText === "" ? Theme.lightGray2 : "white"
                        elide: Text.ElideLeft
                        font.family: Theme.fontFamily
                        font.pixelSize: 17
                        text: root.searchText === "" ? qsTr("Buscar canción…") : root.searchText + (root.oskVisible ? "|" : "")
                    }
                    MouseArea {
                        anchors.fill: parent

                        onClicked: root.oskVisible = true
                    }
                    Text {
                        id: clearSearch

                        anchors.right: parent.right
                        anchors.rightMargin: 14
                        anchors.verticalCenter: parent.verticalCenter
                        color: "white"
                        font.pixelSize: 18
                        text: "✕"
                        visible: root.searchText !== ""

                        MouseArea {
                            anchors.fill: parent
                            anchors.margins: -10

                            onClicked: root.searchText = ""
                        }
                    }
                }
                Rectangle {
                    Layout.preferredHeight: 38
                    Layout.preferredWidth: 110
                    color: kbToggle.pressed ? "#3a3a40" : (root.oskVisible ? Qt.darker(root.deckColor, 2) : "#26262b")
                    radius: 19

                    Text {
                        anchors.centerIn: parent
                        color: "white"
                        font.family: Theme.fontFamily
                        font.pixelSize: 14
                        font.weight: Font.DemiBold
                        text: root.oskVisible ? qsTr("Ocultar") : qsTr("Teclado")
                    }
                    MouseArea {
                        id: kbToggle

                        anchors.fill: parent

                        onClicked: root.oskVisible = !root.oskVisible
                    }
                }
            }

            // body: sources list or tracks table, and the keyboard beside the tracks
            RowLayout {
                Layout.fillHeight: true
                Layout.fillWidth: true
                spacing: 8

            StackLayout {
                Layout.fillHeight: true
                Layout.fillWidth: true
                currentIndex: root.page === "sources" ? 0 : 1

            ListView {
                id: sourcesList

                boundsBehavior: Flickable.StopAtBounds
                clip: true
                model: sourcesModel
                spacing: 4

                ScrollBar.vertical: ScrollBar {
                    policy: ScrollBar.AsNeeded
                }
                section.criteria: ViewSection.FullString
                section.property: "grp"
                section.delegate: Item {
                    required property string section

                    height: 26
                    width: sourcesList.width

                    Text {
                        anchors.left: parent.left
                        anchors.leftMargin: 6
                        anchors.verticalCenter: parent.verticalCenter
                        color: Theme.lightGray2
                        font.bold: true
                        font.family: Theme.fontFamily
                        font.letterSpacing: 1.5
                        font.pixelSize: 12
                        text: parent.section
                    }
                }
                delegate: Rectangle {
                    id: srcCell

                    required property int index
                    required property string kind
                    required property string name
                    required property int total

                    readonly property bool current: index === root.sourceRow

                    border.color: root.deckColor
                    border.width: current ? 2 : 0
                    color: current ? Qt.alpha(root.deckColor, 0.2) : "#1f1f24"
                    height: 50
                    radius: 10
                    width: sourcesList.width

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 14
                        anchors.rightMargin: 14
                        spacing: 12

                        Text {
                            color: srcCell.current ? root.deckColor : Theme.lightGray2
                            font.pixelSize: 22
                            text: srcCell.kind === "playlist" ? "☰" : srcCell.kind === "crate" ? "▤" : srcCell.kind === "action" ? "⟳" : "♫"
                        }
                        Text {
                            Layout.fillWidth: true
                            color: "white"
                            elide: Text.ElideRight
                            font.family: Theme.fontFamily
                            font.pixelSize: 17
                            font.weight: srcCell.current ? Font.Bold : Font.DemiBold
                            text: srcCell.name
                        }
                        Rectangle {
                            Layout.preferredHeight: 24
                            Layout.preferredWidth: Math.max(44, totalText.implicitWidth + 20)
                            color: "#2b2b31"
                            radius: 12
                            visible: srcCell.total >= 0

                            Text {
                                id: totalText

                                anchors.centerIn: parent
                                color: "white"
                                font.pixelSize: 13
                                text: srcCell.total
                            }
                        }
                    }
                    MouseArea {
                        anchors.fill: parent

                        onClicked: {
                            root.sourceRow = srcCell.index;
                            root.openSource(srcCell.index);
                        }
                    }
                }
            }

            TableView {
                id: view

                Layout.fillHeight: true
                Layout.fillWidth: true
                boundsBehavior: Flickable.StopAtBounds
                clip: true
                columnWidthProvider: function (column) {
                    return column === 1 ? view.width : 0;
                }
                model: root.tracks
                rowHeightProvider: function (row) {
                    return 58;
                }

                ScrollBar.vertical: ScrollBar {
                    policy: ScrollBar.AsNeeded
                }
                delegate: Item {
                    id: cell

                    required property int column
                    required property var display
                    required property int row
                    required property bool selected
                    required property var track

                    // re-evaluated by the bindings that use cellText() when it changes
                    property int rev: 0

                    function cellText(col) {
                        const _tick = cell.rev + root.refreshTick;
                        const m = view.model;
                        if (!m || !m.data)
                            return "";
                        const v = m.data(m.index(cell.row, col), 0);
                        return v === undefined || v === null ? "" : String(v);
                    }

                    implicitHeight: 58
                    implicitWidth: view.width

                    Connections {
                        function onDataChanged() {
                            cell.rev++;
                        }

                        target: view.model
                    }

                    Rectangle {
                        anchors.fill: parent
                        anchors.margins: 3
                        border.color: root.deckColor
                        border.width: cell.selected ? 2 : 0
                        color: cell.selected ? Qt.alpha(root.deckColor, 0.2) : "#1f1f24"
                        radius: 10

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 8
                            anchors.rightMargin: 12
                            spacing: 10

                            Rectangle {
                                Layout.preferredHeight: 42
                                Layout.preferredWidth: 42
                                clip: true
                                color: Theme.darkGray3
                                radius: 6

                                Image {
                                    anchors.fill: parent
                                    asynchronous: true
                                    fillMode: Image.PreserveAspectCrop
                                    source: cell.track ? cell.track.coverArtUrl : ""
                                }
                            }
                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 1

                                Text {
                                    Layout.fillWidth: true
                                    color: "white"
                                    elide: Text.ElideRight
                                    font.family: Theme.fontFamily
                                    font.pixelSize: 16
                                    font.weight: cell.selected ? Font.Bold : Font.DemiBold
                                    text: cell.display ?? ""
                                }
                                Text {
                                    Layout.fillWidth: true
                                    color: Theme.lightGray2
                                    elide: Text.ElideRight
                                    font.family: Theme.fontFamily
                                    font.pixelSize: 12
                                    text: cell.track ? cell.track.artist : ""
                                }
                            }
                            Rectangle {
                                Layout.preferredHeight: 24
                                Layout.preferredWidth: 58
                                color: "#2b2b31"
                                radius: 12
                                visible: bpmText.text !== ""

                                Text {
                                    id: bpmText

                                    anchors.centerIn: parent
                                    color: "white"
                                    font.pixelSize: 13
                                    text: cell.cellText(5)
                                }
                            }
                            Rectangle {
                                Layout.preferredHeight: 24
                                Layout.preferredWidth: 48
                                color: "#2b2b31"
                                radius: 12
                                visible: keyText.text !== ""

                                Text {
                                    id: keyText

                                    anchors.centerIn: parent
                                    color: root.deckColor
                                    font.bold: true
                                    font.pixelSize: 13
                                    text: cell.cellText(6)
                                }
                            }
                        }
                        MouseArea {
                            anchors.fill: parent

                            onCanceled: root.endHold()
                            onClicked: {
                                // a long press already re-analyzed: do not also select/click
                                if (!root.rowLongPressDone)
                                    root.selectRow(cell.row);
                            }
                            onPressed: {
                                root.rowLongPressDone = false;
                                if (cell.track)
                                    root.startRowHold(cell.track);
                            }
                            onReleased: root.endHold()
                            onDoubleClicked: {
                                root.selectRow(cell.row);
                                root.loadCurrent();
                            }
                        }
                    }
                }
                selectionModel: ItemSelectionModel {
                    id: selection

                    model: view.model
                }
            }

            } // StackLayout

            LibraryComponent.OnScreenKeyboard {
                Layout.fillHeight: true
                Layout.preferredWidth: Math.round(card.width * 0.56)
                accent: root.deckColor
                visible: root.oskVisible && root.page === "tracks"

                onAccepted: {
                    root.oskVisible = false;
                    root.selectRow(0);
                }
                onBackspace: root.searchText = root.searchText.slice(0, -1)
                onClearAll: root.searchText = ""
                onCloseRequested: root.oskVisible = false
                onTyped: text => root.searchText += text
            }
            } // body RowLayout

            // footer
            RowLayout {
                Layout.fillWidth: true
                spacing: 14

                Text {
                    Layout.fillWidth: true
                    color: Theme.lightGray2
                    elide: Text.ElideRight
                    font.family: Theme.fontFamily
                    font.pixelSize: 13
                    text: root.page === "sources" ? qsTr("⟳ Perilla: elegir     ⏎ Perilla o LOAD: abrir     SHIFT+Perilla: cerrar") : qsTr("⟳ Perilla: elegir     ⏎ Perilla o LOAD: cargar     SHIFT+Perilla: orígenes")
                }
                Rectangle {
                    Layout.preferredHeight: 38
                    Layout.preferredWidth: 130
                    color: loadArea.pressed ? Qt.darker(root.deckColor, 1.3) : root.deckColor
                    radius: 19

                    Text {
                        anchors.centerIn: parent
                        color: "#101014"
                        font.bold: true
                        font.family: Theme.fontFamily
                        font.pixelSize: 16
                        text: root.page === "sources" ? qsTr("ABRIR") : qsTr("CARGAR")
                    }
                    MouseArea {
                        id: loadArea

                        anchors.fill: parent

                        onClicked: root.confirm()
                    }
                }
            }
        }
    }
    }
}
