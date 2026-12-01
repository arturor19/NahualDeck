#pragma once

#include <QString>
#include <optional>

#include "audio/types.h"
#include "track/beats.h"

namespace mixxx {

/// Where the bar starts, from the bar line kept for a track in the settings
/// ([BarOffset], "beat position|first grid marker|BPM"): 0 to 3 beats after the first
/// marker of the grid. Nothing if there is no usable saved line.
///
/// A grid with the same tempo that has been moved takes the bar line with it.
std::optional<int> barOffsetFromSavedLine(
        const Beats& beats, audio::SampleRate sampleRate, const QString& saved);

/// 1 to 4: which beat of its bar the beat `index` after the first marker is
int beatNumberInBar(int index, int barOffset);

} // namespace mixxx
