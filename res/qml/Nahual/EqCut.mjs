// The quick cut of an equalizer band, for SHIFT + tap and the buttons of the big
// equalizer: a band that sounds, at any level, is cut; a cut band goes back to
// normal (the middle). `control` is the ControlProxy of the band.
export function isCut(control) {
    return control.parameter <= 0.001;
}

export function toggle(control) {
    if (isCut(control))
        control.reset();
    else
        control.parameter = 0;
}
