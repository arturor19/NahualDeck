// How well a track mixes after the one that is playing, from its tempo and its key.
// Pure functions: no QML here, so they can be tested on their own.

const MAX_BPM_DIFF = 6; // percent, the default range of Mixxx's own BPM search

const NOTES = {"C": 0, "D": 2, "E": 4, "F": 5, "G": 7, "A": 9, "B": 11};

// Position on the Camelot wheel: {number: 1..12, minor: bool}
function fromPitch(pitchClass, minor) {
    // a minor key sits with its relative major, three semitones up
    const major = minor ? (pitchClass + 3) % 12 : pitchClass;
    return {number: (major * 7 + 7) % 12 + 1, minor: minor};
}

// Value of Mixxx's "key" control: 1..12 = C..B major, 13..24 = C..B minor
export function keyFromId(id) {
    const n = Math.round(id);
    if (!(n >= 1 && n <= 24))
        return null;
    return fromPitch((n - 1) % 12, n > 12);
}

// Key as the library shows it: traditional (Am, F#, D♯m/E♭m), Lancelot (8A) or Open Key (1m)
export function parseKey(text) {
    const first = String(text || "").trim().split("/")[0].trim();
    let m = /^(1[0-2]|[1-9])\s*([ABab])$/.exec(first);
    if (m)
        return {number: Number(m[1]), minor: m[2].toUpperCase() === "A"};
    m = /^(1[0-2]|[1-9])\s*([dm])$/.exec(first);
    if (m)
        return {number: (Number(m[1]) + 6) % 12 + 1, minor: m[2] === "m"};
    m = /^([A-Ga-g])\s*([#♯b♭]?)\s*(m|min|minor|maj|major)?$/.exec(first);
    if (!m)
        return null;
    let pitch = NOTES[m[1].toUpperCase()];
    if (m[2] === "#" || m[2] === "♯")
        pitch += 1;
    else if (m[2] !== "")
        pitch += 11;
    const suffix = m[3] || "";
    // a lower case note without suffix is how some taggers write minor keys
    const minor = suffix === "m" || suffix.startsWith("min") || (suffix === "" && m[1] === m[1].toLowerCase());
    return fromPitch(pitch % 12, minor);
}

// 0 same key, 1 neighbour or relative (the safe mixes), 2 usable with care, 3 clash
export function keyDistance(a, b) {
    if (!a || !b)
        return 3;
    const steps = ((b.number - a.number) % 12 + 12) % 12;
    const near = steps === 1 || steps === 11;
    if (a.minor === b.minor)
        return steps === 0 ? 0 : near ? 1 : steps === 2 ? 2 : 3;
    return steps === 0 ? 1 : near ? 2 : 3;
}

// Tempo difference in percent, also trying half and double time
export function bpmDiff(reference, bpm) {
    if (!(reference > 0) || !(bpm > 0))
        return Infinity;
    return Math.min(...[1, 2, 0.5].map(f => Math.abs(bpm * f - reference) / reference * 100));
}

// Lower is better; null if the tempo is too far to be a suggestion.
export function score(refBpm, refKey, bpm, keyText) {
    const diff = bpmDiff(refBpm, bpm);
    if (diff > MAX_BPM_DIFF)
        return null;
    const distance = keyDistance(refKey, parseKey(keyText));
    // each key step weighs like some percent of tempo difference
    return {value: diff + [0, 1, 3, 8][distance], distance: distance, diff: diff};
}
