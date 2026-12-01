#include "track/barline.h"

#include <QStringList>
#include <cmath>

namespace mixxx {

std::optional<int> barOffsetFromSavedLine(
        const Beats& beats, audio::SampleRate sampleRate, const QString& saved) {
    const QStringList parts = saved.split(QLatin1Char('|'));
    bool ok = false;
    const double savedPos = parts.value(0).toDouble(&ok);
    if (!ok) {
        return std::nullopt;
    }
    double target = savedPos;
    // If the grid has the same tempo but was moved, move the saved beat with it
    // (the same beat of the grid keeps being the start of the bar). Otherwise,
    // fall back to the beat closest to the saved position.
    if (parts.size() == 3) {
        const double savedFirst = parts.value(1).toDouble();
        const double savedBpm = parts.value(2).toDouble();
        const double bpm = beats.getBpmAroundPosition(audio::FramePos(savedPos), 1).value();
        if (savedBpm > 0 && std::abs(bpm - savedBpm) < 0.01) {
            const double period = 60.0 * sampleRate / bpm;
            double shift = std::fmod((*beats.cfirstmarker()).value() - savedFirst, period);
            if (shift > period / 2) {
                shift -= period;
            } else if (shift < -period / 2) {
                shift += period;
            }
            target = savedPos + shift;
        }
    }
    const auto position = audio::FramePos(target);
    auto next = beats.iteratorFrom(position);
    auto prev = next - 1;
    const auto closest = (*next - position) < (position - *prev) ? next : prev;
    const int beatIndex = closest - beats.cfirstmarker();
    return ((beatIndex % 4) + 4) % 4;
}

int beatNumberInBar(int index, int barOffset) {
    return (((index - barOffset) % 4) + 4) % 4 + 1;
}

} // namespace mixxx
