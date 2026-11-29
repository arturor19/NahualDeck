// Names for what a PAD FX pad can do. The order of the kinds, and of the options of
// each one, is the one in src/effects/padfx.cpp: the app stores and exchanges their
// positions. Texts that change with the language are [English, Spanish].

export const kinds = [
    {name: ["EMPTY", "VACÍO"]},
    {
        name: ["ROLL", "ROLL"],
        choiceTitle: ["Length in beats", "Duración en beats"],
        choices: ["1/32", "1/16", "1/8", "1/4", "1/2", "1", "2", "4"],
        padPrefix: "ROLL "
    },
    {
        name: ["ECHO", "ECHO"],
        choiceTitle: ["Delay in beats", "Retardo en beats"],
        choices: ["1/4", "1/2", "3/4", "1", "2"],
        padPrefix: "ECHO ",
        amountTitle: ["Intensity", "Intensidad"]
    },
    {
        name: ["REVERB", "REVERB"],
        choiceTitle: ["Room size", "Tamaño de la sala"],
        choices: [["SMALL", "CHICA"], ["MEDIUM", "MEDIANA"], ["LARGE", "GRANDE"]],
        defaultChoice: 1,
        amountTitle: ["Intensity", "Intensidad"]
    },
    {
        name: ["FLANGER", "FLANGER"],
        choiceTitle: ["Beats per sweep", "Beats por barrido"],
        choices: ["1", "2", "4", "8", "16"],
        defaultChoice: 2,
        amountTitle: ["Intensity", "Intensidad"]
    },
    {
        name: ["FILTER", "FILTRO"],
        choiceTitle: ["Cuts highs (LOW) or lows (HIGH), at this frequency",
            "Quita agudos (LOW) o graves (HIGH), en esta frecuencia"],
        choices: ["LOW 300", "LOW 700", "LOW 1.5k", "HIGH 500", "HIGH 2k"],
        defaultChoice: 1,
        amountTitle: ["Resonance", "Resonancia"]
    },
    {
        name: ["PHASER", "PHASER"],
        choiceTitle: ["Beats per sweep", "Beats por barrido"],
        choices: ["1/2", "1", "2", "4"],
        defaultChoice: 1,
        amountTitle: ["Intensity", "Intensidad"]
    },
    {
        name: ["TREMOLO", "TREMOLO"],
        choiceTitle: ["Cuts per beat", "Cortes por beat"],
        choices: ["1", "2", "4", "8"],
        defaultChoice: 1,
        amountTitle: ["Intensity", "Intensidad"]
    },
    {
        name: ["BIT\nCRUSH", "BIT\nCRUSH"],
        choiceTitle: ["Bits (fewer is rougher)", "Bits (menos suena más áspero)"],
        choices: ["4", "6", "8", "12"],
        defaultChoice: 1,
        amountTitle: ["Intensity", "Intensidad"]
    },
    {
        name: ["DISTORT", "DISTORSIÓN"],
        choiceTitle: ["Clipping", "Tipo de recorte"],
        choices: [["SOFT", "SUAVE"], ["HARD", "DURO"]],
        defaultChoice: 0,
        amountTitle: ["Intensity", "Intensidad"]
    },
    {
        name: ["NOISE", "RUIDO"],
        amountTitle: ["Intensity", "Intensidad"]
    },
    {
        name: ["PITCH", "PITCH"],
        choiceTitle: ["Semitones", "Semitonos"],
        choices: ["−12", "−5", "−3", "+3", "+5", "+7", "+12"],
        padPrefix: "PITCH "
    }
];

export function text(value, spanish) {
    return Array.isArray(value) ? value[spanish ? 1 : 0] : value;
}

// What is written on a pad. Kinds with a prefix always show their option; the others
// only when it is not the usual one.
export function padLabel(kindIndex, choice, spanish) {
    const kind = kinds[Math.round(kindIndex)] ?? kinds[0];
    if (Math.round(kindIndex) === 0)
        return "—";
    const option = kind.choices ? text(kind.choices[Math.round(choice)] ?? "", spanish) : "";
    if (kind.padPrefix)
        return kind.padPrefix + option;
    if (kind.choices && Math.round(choice) !== kind.defaultChoice)
        return text(kind.name, spanish).replace("\n", " ") + "\n" + option;
    return text(kind.name, spanish);
}
