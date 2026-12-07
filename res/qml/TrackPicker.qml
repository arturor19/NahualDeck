import "Nahual" as Nahual
import "Nahual/TrackMatch.mjs" as TrackMatch
import "Lang"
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
    // 1-8 when the audio chosen goes to a SAMPLER pad instead of a deck, otherwise 0
    readonly property int sampleNumber: {
        const m = /Sampler(\d+)/.exec(PickerState.group);
        return m ? parseInt(m[1]) : 0;
    }
    // the copies that the sample pads keep are not part of the music library
    readonly property string hiddenQuery: "-location:nahual_samples"
    readonly property int deckNumber: {
        const m = /Channel(\d)/.exec(PickerState.group);
        return m ? parseInt(m[1]) : 1;
    }
    readonly property color deckColor: sampleNumber > 0 ? "#62c4b0" : ["#3d8bff", "#ff8a3d", "#3fd68f", "#c07bff"][deckNumber - 1]
    property var tracks: null
    property int currentRow: -1
    // browser state
    property string page: "tracks" // "tracks" | "sources"
    property string sourceKind: "all" // "all" | "device" | "playlist" | "crate"
    property int sourceId: -1
    // a memory is identified by its path: its position in the list changes when sticks are swapped
    property string sourcePath: ""
    property string sourceName: Lang.t("Whole library", "Toda la biblioteca")
    property int sourceRow: 0
    // search: filters the songs of the current source as you type
    property string searchText: ""
    property bool oskVisible: false

    function loadCurrent() {
        let url;
        if (root.suggestOn) {
            if (root.suggestRow < 0 || root.suggestRow >= root.suggestions.length)
                return;
            url = root.suggestions[root.suggestRow].url;
        } else {
            if (!root.tracks || root.currentRow < 0)
                return;
            url = root.tracks.getUrl(root.currentRow);
        }
        if (isPlaying(PickerState.group)) {
            askBeforeLoading(url);
            return;
        }
        loadInto(PickerState.group, url);
    }
    function loadInto(group, url) {
        cancelLoadWarning();
        if (group.startsWith("[Sampler")) {
            // the pad keeps its own copy: it must work with the USB stick unplugged
            const copy = Mixxx.Application.importSample(url);
            if (String(copy) === "") {
                showBanner(Lang.t("The sample could not be copied", "No se pudo copiar el sample"), false);
                return;
            }
            Mixxx.PlayerManager.getPlayer(group).loadTrackFromLocationUrl(copy, false);
            PickerState.close();
            return;
        }
        Mixxx.PlayerManager.getPlayer(group).loadTrackFromLocationUrl(url, false);
        PickerState.close();
    }
    function isPlaying(group) {
        for (let i = 0; i < playStates.count; ++i) {
            const state = playStates.objectAt(i);
            if (state.group === group)
                return state.value > 0;
        }
        return false;
    }
    function askBeforeLoading(url) {
        root.oskVisible = false;
        root.warnUrl = url;
        root.warnGroup = PickerState.group;
        warnGuard.restart();
    }
    function cancelLoadWarning() {
        root.warnGroup = "";
        root.warnUrl = "";
    }
    // "load anyway". Ignored right after the warning appears, so that a double press of
    // the knob or a double tap cannot go through it.
    function acceptLoadWarning() {
        if (root.warnGroup === "" || warnGuard.running)
            return;
        // read before loadInto() clears them
        const group = root.warnGroup;
        const url = root.warnUrl;
        loadInto(group, url);
    }
    function move(offset) {
        if (offset === 0)
            return;
        // turning the knob means "not that one": back to the list
        if (root.warnGroup !== "") {
            cancelLoadWarning();
            return;
        }
        if (root.page === "sources") {
            const n = sourcesModel.count;
            if (n === 0)
                return;
            root.sourceRow = Mixxx.MathUtils.positiveModulo(root.sourceRow + offset, n);
            sourcesList.positionViewAtIndex(root.sourceRow, ListView.Contain);
            return;
        }
        if (root.suggestOn) {
            const total = root.suggestions.length;
            if (total > 0) {
                root.suggestRow = Mixxx.MathUtils.positiveModulo(root.suggestRow + offset, total);
                suggestList.positionViewAtIndex(root.suggestRow, ListView.Contain);
            }
            return;
        }
        if (!root.tracks)
            return;
        selectRow(Math.max(0, root.currentRow) + offset);
    }
    function refreshSources() {
        sourcesModel.clear();
        sourcesModel.append({
            "grp": Lang.t("LIBRARY", "BIBLIOTECA"),
            "kind": "all",
            "path": "",
            "srcId": -1,
            "name": Lang.t("Whole library", "Toda la biblioteca"),
            "total": -1
        });
        const devices = pickerTree.devices();
        for (let d = 0; d < devices.length; d++) {
            sourcesModel.append({
                "grp": Lang.t("USB DRIVES", "MEMORIAS"),
                "kind": "device",
                "srcId": -1,
                // generic name the C++ gives a drive without label or maker name
                "name": devices[d].name === "Memoria USB" ? Lang.t("USB drive", "Memoria USB") : devices[d].name,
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
            "grp": Lang.t("TOOLS", "HERRAMIENTAS"),
            "kind": "action",
            "path": "",
            "srcId": -2,
            "name": Lang.t("Create playlists from folders", "Crear playlists desde las carpetas"),
            "total": -1
        });
        sourcesModel.append({
            "grp": Lang.t("TOOLS", "HERRAMIENTAS"),
            "kind": "action",
            "path": "",
            "srcId": -3,
            "name": Lang.t("Refresh USB drives and clean missing tracks", "Actualizar memorias y limpiar lo que ya no está"),
            "total": -1
        });
    }
    function loadTracks(kind, id, path) {
        const model = sourceTracks(kind, id, path);
        if (model)
            model.search(root.hiddenQuery);
        return model;
    }
    function sourceTracks(kind, id, path) {
        if (kind === "device")
            return pickerTree.deviceTracks(path);
        if (kind === "playlist")
            return pickerTree.playlistTracks(id);
        if (kind === "crate")
            return pickerTree.crateTracks(id);
        return pickerTree.allTracks();
    }
    // ---- BPM filter and suggestions ------------------------------------
    property bool bpmOpen: false
    property string bpmId: ""
    // part of a Mixxx search, such as "bpm:136-139.99"
    property string bpmQuery: ""
    property string bpmLabel: ""
    property bool suggestOn: false
    property var suggestions: []
    property int suggestRow: -1
    property string suggestNote: ""

    function searchString() {
        return [root.searchText, root.bpmQuery, root.hiddenQuery].filter(part => part !== "").join(" ");
    }
    // text typed and BPM range are applied together
    function applySearch() {
        if (!root.tracks)
            return;
        root.tracks.search(searchString());
        root.currentRow = -1;
        openTimer.restart(); // select the first result once the list has been refilled
    }
    function setBpmFilter(id, query, label) {
        turnSuggestionsOff();
        root.bpmId = id;
        root.bpmQuery = query;
        root.bpmLabel = label;
        root.bpmOpen = false;
        applySearch();
    }
    function clearFilters() {
        turnSuggestionsOff();
        root.bpmOpen = false;
        root.bpmId = "";
        root.bpmQuery = "";
        root.bpmLabel = "";
    }
    function turnSuggestionsOff() {
        suggestTimer.stop();
        root.suggestOn = false;
        root.suggestions = [];
        root.suggestRow = -1;
        root.suggestNote = "";
    }
    function otherDeck(group) {
        const number = Number(group.replace(/\D/g, ""));
        return "[Channel" + (number % 2 === 1 ? number + 1 : number - 1) + "]";
    }
    function deckState(group) {
        for (let i = 0; i < deckStates.count; ++i) {
            const state = deckStates.objectAt(i);
            if (state.group === group)
                return state;
        }
        return null;
    }
    // what the suggestions are compared with: the other deck or, if it is empty, the
    // track that is in the deck being loaded. Tempo and key as they sound now.
    function referenceDeck() {
        // a sample is not mixed against a deck
        if (PickerState.group === "" || root.sampleNumber > 0)
            return null;
        for (const group of [otherDeck(PickerState.group), PickerState.group]) {
            const state = deckState(group);
            if (state && state.bpm > 0)
                return {"group": group, "bpm": state.bpm, "key": TrackMatch.keyFromId(state.keyId)};
        }
        return null;
    }
    function toggleSuggestions() {
        if (root.suggestOn) {
            turnSuggestionsOff();
            return;
        }
        // suggestions look at the whole source: no text or BPM filter on top
        clearFilters();
        root.searchText = "";
        root.oskVisible = false;
        applySearch();
        root.suggestOn = true;
        root.suggestNote = Lang.t("Looking…", "Buscando…");
        suggestTimer.restart();
    }
    function computeSuggestions() {
        const reference = referenceDeck();
        const model = view.model;
        if (!reference || !model) {
            root.suggestions = [];
            root.suggestRow = -1;
            root.suggestNote = Lang.t("Load a track with BPM in the other deck to get suggestions.", "Carga en el otro deck una canción con BPM para ver sugerencias.");
            return;
        }
        // tracks already in a deck are not suggestions
        const inDecks = [];
        for (const group of [PickerState.group, otherDeck(PickerState.group)]) {
            const track = Mixxx.PlayerManager.getPlayer(group).currentTrack;
            if (track)
                inDecks.push(String(track.trackLocationUrl));
        }
        const found = [];
        const count = model.rowCount();
        for (let row = 0; row < count; ++row) {
            const bpmText = String(model.data(model.index(row, 5), 0));
            const keyText = String(model.data(model.index(row, 6), 0) || "");
            const match = TrackMatch.score(reference.bpm, reference.key, parseFloat(bpmText), keyText);
            if (match)
                found.push({"row": row, "match": match, "bpm": bpmText, "keyText": keyText});
        }
        found.sort((a, b) => a.match.value - b.match.value);
        const list = [];
        for (const item of found) {
            if (list.length >= 40)
                break;
            const url = root.tracks.getUrl(item.row);
            if (inDecks.indexOf(String(url)) >= 0)
                continue;
            const track = root.tracks.getTrack(item.row);
            list.push({
                "url": url,
                "title": String(model.data(model.index(item.row, 1), 0) || ""),
                "artist": track ? track.artist : "",
                "bpm": item.bpm,
                "keyText": item.keyText,
                "distance": item.match.distance,
                "diff": item.match.diff
            });
        }
        root.suggestions = list;
        root.suggestRow = list.length > 0 ? 0 : -1;
        root.suggestNote = list.length > 0 ? Lang.t("To mix with %1 · %2 BPM", "Para mezclar con %1 · %2 BPM").arg(deckLabel(reference.group)).arg(reference.bpm.toFixed(1)) : Lang.t("No track here is within 6 % of %1 BPM. Try another source.", "Aquí no hay canciones a menos de 6 % de %1 BPM. Prueba con otro origen.").arg(reference.bpm.toFixed(1));
    }
    function matchName(distance) {
        if (distance === 0)
            return Lang.t("Same key", "Misma tonalidad");
        if (distance === 1)
            return Lang.t("Good key", "Tonalidad compatible");
        if (distance === 2)
            return Lang.t("Careful: key", "Tonalidad: con cuidado");
        return Lang.t("Tempo only", "Solo el BPM");
    }

    Timer {
        id: suggestTimer

        // gives the table time to refill after clearing the search
        interval: 150

        onTriggered: root.computeSuggestions()
    }
    Instantiator {
        id: deckStates

        model: 4

        delegate: QtObject {
            id: deckInfo

            required property int index
            readonly property string group: "[Channel" + (index + 1) + "]"
            readonly property real bpm: bpmProxy.value
            readonly property real keyId: keyProxy.value
            property Mixxx.ControlProxy bpmProxy: Mixxx.ControlProxy {
                group: deckInfo.group
                key: "visual_bpm"
            }
            property Mixxx.ControlProxy keyProxy: Mixxx.ControlProxy {
                group: deckInfo.group
                key: "key"
            }
        }
    }

    // Fills the table again with the current source, keeping the search
    function reloadSource() {
        turnSuggestionsOff();
        root.tracks = loadTracks(root.sourceKind, root.sourceId, root.sourcePath);
        if (root.tracks)
            root.tracks.search(searchString());
        root.currentRow = -1;
        openTimer.restart(); // select the first row once the list has been filled
    }
    function resetToLibrary() {
        root.searchText = "";
        root.sourceKind = "all";
        root.sourceId = -1;
        root.sourcePath = "";
        root.sourceName = Lang.t("Whole library", "Toda la biblioteca");
        reloadSource();
    }
    // To be called after every sync of the memories, with its result {added, hidden}. Only an
    // open memory that is no longer connected sends the DJ back to the whole library; any other
    // source stays, and is loaded again if its contents may have changed
    function applySync(sync) {
        if (root.sourceKind === "device" && !pickerTree.devices().some(device => device.path === root.sourcePath))
            resetToLibrary();
        else if (root.tracks && (sync.added > 0 || sync.hidden > 0))
            reloadSource();
    }
    // Swapped sticks: add the ones just plugged in, hide the tracks of the unplugged ones and
    // rescan so that files that no longer exist disappear from the lists
    function cleanMissing() {
        const r = pickerTree.cleanMissing();
        applySync(r);
        const keepRow = root.sourceRow;
        refreshSources();
        root.sourceRow = Math.min(keepRow, sourcesModel.count - 1);
        const parts = [];
        if (r.added > 0)
            parts.push(Lang.t("%1 new drive(s)", "%1 memoria(s) nueva(s)").arg(r.added));
        if (r.hidden > 0)
            parts.push(Lang.t("%1 drive(s) removed", "%1 memoria(s) quitada(s)").arg(r.hidden));
        let text = parts.length > 0 ? qsTr("✔ ") + parts.join(", ") : Lang.t("✔ Drives up to date", "✔ Memorias al día");
        if (r.scanning)
            text += Lang.t(" · looking for missing files…", " · buscando archivos que ya no están…");
        showBanner(text, false, 5000);
    }
    function createPlaylistsFromFolders() {
        const r = pickerTree.syncPlaylistsFromFolders();
        const keepRow = root.sourceRow;
        refreshSources();
        root.sourceRow = Math.min(keepRow, sourcesModel.count - 1);
        let text;
        if (r.folders === 0)
            text = Lang.t("No folders with tracks found", "No encontré carpetas con canciones");
        else if (r.created === 0 && r.added === 0)
            text = Lang.t("Playlists up to date (%1 folders)", "Playlists al día (%1 carpetas)").arg(r.folders);
        else
            text = Lang.t("✔ %1 new playlists, %2 tracks added", "✔ %1 playlists nuevas, %2 canciones agregadas").arg(r.created).arg(r.added);
        showBanner(text, false, 5000);
    }
    function showSources() {
        // sticks plugged in or removed since the last time are picked up here
        applySync(pickerTree.syncDevices());
        refreshSources();
        let row = 0;
        for (let i = 0; i < sourcesModel.count; i++) {
            const e = sourcesModel.get(i);
            if (e.kind === root.sourceKind && (e.kind === "device" ? e.path === root.sourcePath : e.srcId === root.sourceId)) {
                row = i;
                break;
            }
        }
        root.sourceRow = row;
        root.page = "sources";
        sourcesList.positionViewAtIndex(row, ListView.Contain);
    }
    function openSource(row) {
        turnSuggestionsOff();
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
        root.sourcePath = e.path;
        root.sourceName = e.name;
        root.tracks = loadTracks(e.kind, e.srcId, e.path);
        root.currentRow = -1;
        root.page = "tracks";
        openTimer.restart();
    }
    // Knob press / LOAD: open the highlighted source or load the highlighted track
    function confirm() {
        if (root.warnGroup !== "")
            acceptLoadWarning();
        else if (root.page === "sources")
            openSource(root.sourceRow);
        else
            loadCurrent();
    }
    // SHIFT+knob / back button: tracks -> sources -> close
    function back() {
        if (root.warnGroup !== "")
            cancelLoadWarning();
        else if (root.page === "tracks" && (root.suggestOn || root.bpmOpen)) {
            turnSuggestionsOff();
            root.bpmOpen = false;
        } else if (root.page === "tracks")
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
    property bool rowLongPressDone: false
    // bumped when the data of the songs may have changed (analysis done, picker opened):
    // the BPM / key cells re-read the model instead of keeping what they first showed
    property int refreshTick: 0
    property string longPressConsumed: ""
    property real holdProgress: 0
    property string reanalyzeGroup: "[Channel1]"
    property string bannerText: ""
    property bool bannerShown: false
    // only the banner of a deck re-analysis shows (and is rewritten with) the analyzer progress
    property bool bannerFollowsDeck: false
    readonly property var reanalyzePlayer: bannerFollowsDeck ? Mixxx.PlayerManager.getPlayer(reanalyzeGroup) : null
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
        showBanner(Lang.t("Re-analyzing “%1”…", "Reanalizando «%1»…").arg(track.title || track.artist || ""), false);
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
            showBanner(Lang.t("%1: no track loaded", "%1: no hay canción cargada").arg(deckLabel(group)), false);
            return;
        }
        root.reanalyzeGroup = group;
        reanalyzeTimer.pendingTrack = track;
        reanalyzeTimer.restart();
        showBanner(Lang.t("Re-analyzing %1…", "Reanalizando %1…").arg(deckLabel(group)), true);
    }
    function showBanner(text, followsDeck, duration = 6000) {
        // stop following first, so that the progress cannot overwrite the new text
        root.bannerFollowsDeck = false;
        root.bannerText = text;
        root.bannerShown = true;
        bannerHideTimer.interval = duration;
        bannerHideTimer.restart();
        root.bannerFollowsDeck = followsDeck;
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
        if (root.searchText !== "")
            turnSuggestionsOff();
        applySearch();
    }
    // Physical keyboard (USB): type to search, arrows to move, Enter to load, Esc to back out.
    Keys.onPressed: event => {
        if (!root.open)
            return;
        const plain = !(event.modifiers & (Qt.ControlModifier | Qt.AltModifier | Qt.MetaModifier));
        if (event.key === Qt.Key_Escape) {
            if (root.warnGroup !== "")
                root.cancelLoadWarning();
            else if (root.searchText !== "")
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
        cancelLoadWarning();
        if (!open) {
            clearFilters();
            root.searchText = "";
            root.oskVisible = false;
            return;
        }
        root.forceActiveFocus();
        root.refreshTick++;
        // sticks swapped since the last time are picked up here
        applySync(pickerTree.syncDevices());
        // reopen where the DJ left off (same playlist/crate), library the first time
        if (!root.tracks)
            resetToLibrary();
        root.page = "tracks";
        openTimer.restart();
    }

    // pending "this deck is playing" question: where and what would be loaded
    property string warnGroup: ""
    property var warnUrl: ""

    // pressing LOAD of the other deck changes the target: the question no longer applies
    Connections {
        target: PickerState

        function onGroupChanged() {
            root.cancelLoadWarning();
        }
    }
    Timer {
        id: warnGuard

        interval: 600
    }
    Mixxx.ControlProxy {
        group: "[NdSamples]"
        key: "pick"

        onValueChanged: value => {
            if (value > 0 && PickerState.enabled)
                PickerState.openFor("[Sampler" + Math.round(value) + "]");
        }
    }
    Instantiator {
        id: playStates

        model: 4

        delegate: Mixxx.ControlProxy {
            required property int index

            group: "[Channel" + (index + 1) + "]"
            key: "play"
        }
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

        onTriggered: {
            root.bannerShown = false;
            root.bannerFollowsDeck = false;
        }
    }
    onAnalyzerProgressChanged: {
        if (!bannerFollowsDeck)
            return;
        if (analyzerProgress >= 1) {
            root.refreshTick++;
            root.bannerText = Lang.t("✔ %1: grid and bar line ready", "✔ %1: rejilla y barra del compás listas").arg(deckLabel(reanalyzeGroup));
            bannerHideTimer.interval = 2500;
            bannerHideTimer.restart();
        } else if (analyzerProgress >= 0) {
            root.bannerText = Lang.t("Re-analyzing %1… %2%", "Reanalizando %1… %2%").arg(deckLabel(reanalyzeGroup)).arg(Math.round(analyzerProgress * 100));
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

    // ---- warning before loading over a playing deck ------------------------
    Rectangle {
        anchors.fill: parent
        color: "#c0000000"
        visible: root.open && root.warnGroup !== ""
        z: 20

        // nothing behind the question can be touched
        MouseArea {
            anchors.fill: parent
        }
        Rectangle {
            anchors.centerIn: parent
            border.color: "#e0606a"
            border.width: 2
            color: "#161a20"
            height: warnColumn.implicitHeight + 28
            radius: 16
            width: Math.min(parent.width - 24, 460)

            Column {
                id: warnColumn

                anchors.centerIn: parent
                spacing: 12
                width: parent.width - 28

                Text {
                    color: "#f2f5f7"
                    font.bold: true
                    font.family: Theme.fontFamily
                    font.pixelSize: 18
                    horizontalAlignment: Text.AlignHCenter
                    text: Lang.t("%1 is playing", "El %1 está sonando").arg(root.deckLabel(root.warnGroup))
                    width: parent.width
                    wrapMode: Text.WordWrap
                }
                Text {
                    color: "#aab4bf"
                    font.family: Theme.fontFamily
                    font.pixelSize: 13
                    horizontalAlignment: Text.AlignHCenter
                    text: Lang.t("Loading another track will cut the one that is playing.", "Cargar otra canción cortará la que está sonando.")
                    width: parent.width
                    wrapMode: Text.WordWrap
                }
                Row {
                    spacing: 12
                    width: parent.width

                    Nahual.NButton {
                        accent: "#62bfa9"
                        fontSize: 15
                        height: 48
                        text: Lang.t("Cancel", "Cancelar")
                        width: (parent.width - parent.spacing) / 2

                        onTapped: root.cancelLoadWarning()
                    }
                    Nahual.NButton {
                        accent: "#e0606a"
                        fontSize: 15
                        height: 48
                        lit: true
                        text: Lang.t("Load anyway", "Cargar de todos modos")
                        width: (parent.width - parent.spacing) / 2

                        onTapped: root.acceptLoadWarning()
                    }
                }
                Text {
                    color: "#7d8792"
                    font.family: Theme.fontFamily
                    font.pixelSize: 11
                    horizontalAlignment: Text.AlignHCenter
                    text: Lang.t("Controller: press the knob again to load · turn it or SHIFT+press to cancel", "Controlador: pulsa otra vez la perilla para cargar · gírala o SHIFT+pulsar para cancelar")
                    width: parent.width
                    wrapMode: Text.WordWrap
                }
            }
        }
    }

    // ---- hold / re-analysis banner (always on top of the window) -----------
    Rectangle {
        id: banner

        readonly property bool holding: root.holdGroup !== "" && root.holdProgress > 0.12
        readonly property bool shown: holding || root.bannerShown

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
            text: banner.holding ? (root.holdTrack ? Lang.t("Keep holding to re-analyze this track…", "Mantén presionado para reanalizar esta canción…") : Lang.t("Hold LOAD to re-analyze %1…", "Mantén LOAD para reanalizar %1…").arg(root.deckLabel(root.holdGroup))) : root.bannerText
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
                        text: root.sampleNumber > 0 ? "SAMPLE " + root.sampleNumber : "DECK " + root.deckNumber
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
                        text: root.page === "tracks" ? Lang.t("◀  Sources", "◀  Orígenes") : Lang.t("✕  Close", "✕  Cerrar")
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
                    text: root.page === "sources" ? Lang.t("Choose source", "Elegir origen") : (root.sourceKind === "all" ? "♫  " + Lang.t("Whole library", "Toda la biblioteca") : root.sourceName)
                }
                Rectangle {
                    Layout.preferredHeight: 34
                    Layout.preferredWidth: 130
                    color: cleanArea.pressed ? "#3a3a40" : "#26262b"
                    radius: 17

                    Row {
                        anchors.centerIn: parent
                        spacing: 8

                        // Trash can drawn with shapes (font glyphs are missing on Android)
                        Item {
                            anchors.verticalCenter: parent.verticalCenter
                            height: 16
                            width: 14

                            Rectangle { color: "white"; height: 2; radius: 1; width: 14; y: 2 }
                            Rectangle { color: "white"; height: 2; radius: 1; width: 6; x: 4; y: 0 }
                            Rectangle {
                                border.color: "white"
                                border.width: 2
                                color: "transparent"
                                height: 11
                                radius: 2
                                width: 10
                                x: 2
                                y: 5
                            }
                        }
                        Text {
                            anchors.verticalCenter: parent.verticalCenter
                            color: "white"
                            font.family: Theme.fontFamily
                            font.pixelSize: 14
                            font.weight: Font.DemiBold
                            text: Lang.t("Clean", "Limpiar")
                        }
                    }
                    MouseArea {
                        id: cleanArea

                        anchors.fill: parent

                        onClicked: root.cleanMissing()
                    }
                }
                Text {
                    color: Theme.lightGray2
                    font.family: Theme.fontFamily
                    font.pixelSize: 14
                    text: root.page !== "tracks" ? "" : root.suggestOn ? (root.suggestRow >= 0 ? (root.suggestRow + 1) + " / " + root.suggestions.length : "") : view.model && root.currentRow >= 0 ? (root.currentRow + 1) + " / " + view.model.rowCount() : ""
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
                        text: root.searchText === "" ? Lang.t("Search tracks…", "Buscar canción…") : root.searchText + (root.oskVisible ? "|" : "")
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
                Nahual.NButton {
                    Layout.preferredHeight: 38
                    Layout.preferredWidth: 118
                    accent: root.deckColor
                    fontSize: 13
                    glow: root.bpmQuery !== "" || root.bpmOpen
                    lit: root.bpmQuery !== ""
                    radius: 19
                    text: root.bpmQuery !== "" ? root.bpmLabel : "BPM"

                    onTapped: {
                        root.turnSuggestionsOff();
                        root.oskVisible = false;
                        root.bpmOpen = !root.bpmOpen;
                    }
                }
                Nahual.NButton {
                    Layout.preferredHeight: 38
                    Layout.preferredWidth: 124
                    accent: "#62bfa9"
                    fontSize: 13
                    glow: root.suggestOn
                    lit: root.suggestOn
                    radius: 19
                    text: Lang.t("Suggestions", "Sugerencias")
                    visible: root.sampleNumber === 0

                    onTapped: root.toggleSuggestions()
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
                        text: root.oskVisible ? Lang.t("Hide", "Ocultar") : Lang.t("Keyboard", "Teclado")
                    }
                    MouseArea {
                        id: kbToggle

                        anchors.fill: parent

                        onClicked: root.oskVisible = !root.oskVisible
                    }
                }
            }

            // BPM ranges
            RowLayout {
                id: bpmRow

                // tempo of the other deck at the moment the row is opened
                readonly property var reference: root.bpmOpen ? root.referenceDeck() : null

                Layout.fillWidth: true
                spacing: 6
                visible: root.page === "tracks" && root.bpmOpen

                Repeater {
                    model: {
                        const ranges = [{"id": "all", "label": Lang.t("All", "Todas"), "query": ""}];
                        const ref = bpmRow.reference;
                        if (ref)
                            ranges.push({
                                "id": "near",
                                "label": "≈ " + Math.round(ref.bpm) + " (" + root.deckLabel(ref.group) + ")",
                                "query": "bpm:" + (ref.bpm * 0.96).toFixed(1) + "-" + (ref.bpm * 1.04).toFixed(1)
                            });
                        return ranges.concat([
                            {"id": "low", "label": "< 128", "query": "bpm:<128"},
                            {"id": "128", "label": "128–135", "query": "bpm:128-135.99"},
                            {"id": "136", "label": "136–139", "query": "bpm:136-139.99"},
                            {"id": "140", "label": "140–144", "query": "bpm:140-144.99"},
                            {"id": "145", "label": "145+", "query": "bpm:>=145"}
                        ]);
                    }

                    Nahual.NButton {
                        required property var modelData
                        readonly property bool chosen: modelData.id === "all" ? root.bpmQuery === "" : root.bpmId === modelData.id

                        Layout.fillWidth: true
                        Layout.preferredHeight: 36
                        Layout.preferredWidth: modelData.id === "near" ? 2 : 1
                        accent: root.deckColor
                        fontSize: 13
                        glow: chosen
                        lit: chosen
                        radius: 18
                        text: modelData.label

                        onTapped: {
                            if (modelData.id === "all")
                                root.setBpmFilter("", "", "");
                            else
                                root.setBpmFilter(modelData.id, modelData.query, "BPM " + (modelData.id === "near" ? "≈ " + Math.round(bpmRow.reference.bpm) : modelData.label));
                        }
                    }
                }
            }
            Text {
                Layout.fillWidth: true
                color: "#62bfa9"
                elide: Text.ElideRight
                font.family: Theme.fontFamily
                font.pixelSize: 13
                text: root.suggestNote
                visible: root.page === "tracks" && root.suggestOn
            }

            // body: sources list or tracks table, and the keyboard beside the tracks
            RowLayout {
                Layout.fillHeight: true
                Layout.fillWidth: true
                spacing: 8

            StackLayout {
                Layout.fillHeight: true
                Layout.fillWidth: true
                currentIndex: root.page === "sources" ? 0 : root.suggestOn ? 2 : 1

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
                    required property int srcId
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
                            visible: srcCell.kind !== "playlist" && srcCell.kind !== "action"
                            text: srcCell.kind === "crate" ? "▤" : "♫"
                        }
                        Item {
                            Layout.preferredHeight: 16
                            Layout.preferredWidth: 24
                            visible: srcCell.kind === "action" && srcCell.srcId === -3

                            Rectangle { color: srcCell.current ? root.deckColor : Theme.lightGray2; height: 2; radius: 1; width: 14; x: 5; y: 2 }
                            Rectangle { color: srcCell.current ? root.deckColor : Theme.lightGray2; height: 2; radius: 1; width: 6; x: 9; y: 0 }
                            Rectangle {
                                border.color: srcCell.current ? root.deckColor : Theme.lightGray2
                                border.width: 2
                                color: "transparent"
                                height: 11
                                radius: 2
                                width: 10
                                x: 7
                                y: 5
                            }
                        }
                        // Playlist icon drawn with shapes (font glyph for ☰ is missing on Android)
                        Column {
                            Layout.preferredWidth: 24
                            spacing: 4
                            visible: srcCell.kind === "playlist" || (srcCell.kind === "action" && srcCell.srcId === -2)

                            Repeater {
                                model: 3

                                Row {
                                    spacing: 4

                                    Rectangle {
                                        color: srcCell.current ? root.deckColor : Theme.lightGray2
                                        height: 3
                                        radius: 1.5
                                        width: 3
                                    }
                                    Rectangle {
                                        color: srcCell.current ? root.deckColor : Theme.lightGray2
                                        height: 3
                                        radius: 1.5
                                        width: 15
                                    }
                                }
                            }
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
            ListView {
                id: suggestList

                Layout.fillHeight: true
                Layout.fillWidth: true
                boundsBehavior: Flickable.StopAtBounds
                clip: true
                model: root.suggestions
                spacing: 4

                ScrollBar.vertical: ScrollBar {
                    policy: ScrollBar.AsNeeded
                }
                delegate: Rectangle {
                    id: suggestion

                    required property int index
                    required property var modelData
                    readonly property bool chosen: root.suggestRow === index

                    border.color: root.deckColor
                    border.width: chosen ? 2 : 0
                    color: chosen ? Qt.alpha(root.deckColor, 0.2) : "#1f1f24"
                    height: 52
                    radius: 10
                    width: ListView.view.width

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 12
                        anchors.rightMargin: 12
                        spacing: 10

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 1

                            Text {
                                Layout.fillWidth: true
                                color: "white"
                                elide: Text.ElideRight
                                font.family: Theme.fontFamily
                                font.pixelSize: 15
                                font.weight: suggestion.chosen ? Font.Bold : Font.DemiBold
                                text: suggestion.modelData.title
                                textFormat: Text.PlainText
                            }
                            Text {
                                Layout.fillWidth: true
                                color: Theme.lightGray2
                                elide: Text.ElideRight
                                font.family: Theme.fontFamily
                                font.pixelSize: 12
                                text: suggestion.modelData.artist
                                textFormat: Text.PlainText
                            }
                        }
                        Text {
                            color: suggestion.modelData.distance <= 1 ? "#62bfa9" : suggestion.modelData.distance === 2 ? "#e3c062" : "#aab4bf"
                            font.bold: true
                            font.family: Theme.fontFamily
                            font.pixelSize: 11
                            text: root.matchName(suggestion.modelData.distance)
                        }
                        Text {
                            Layout.preferredWidth: 52
                            color: "white"
                            font.pixelSize: 13
                            horizontalAlignment: Text.AlignRight
                            text: suggestion.modelData.bpm
                        }
                        Text {
                            Layout.preferredWidth: 64
                            color: root.deckColor
                            font.bold: true
                            font.pixelSize: 13
                            horizontalAlignment: Text.AlignHCenter
                            text: suggestion.modelData.keyText
                        }
                    }
                    MouseArea {
                        anchors.fill: parent

                        onClicked: root.suggestRow = suggestion.index
                        onDoubleClicked: {
                            root.suggestRow = suggestion.index;
                            root.loadCurrent();
                        }
                    }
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
                    text: root.page === "sources" ? Lang.t("Turn knob: choose     Press knob or LOAD: open     SHIFT+press: close", "Girar perilla: elegir     Pulsar perilla o LOAD: abrir     SHIFT+pulsar: cerrar") : Lang.t("Turn knob: choose     Press knob or LOAD: load     SHIFT+press: sources", "Girar perilla: elegir     Pulsar perilla o LOAD: cargar     SHIFT+pulsar: orígenes")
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
                        text: root.page === "sources" ? Lang.t("OPEN", "ABRIR") : Lang.t("LOAD", "CARGAR")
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
