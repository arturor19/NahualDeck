#include "waveform/framepacer.h"

#include <algorithm>
#include <cmath>

namespace mixxx {
namespace waveform {

void FramePacer::setRefreshRate(double hz) {
    if (!(hz >= kMinRefreshHz && hz <= kMaxRefreshHz)) {
        hz = kFallbackRefreshHz;
    }
    if (hz != m_refreshHz) {
        m_refreshHz = hz;
        reset();
    }
}

void FramePacer::setTargetFrameRate(int fps) {
    fps = std::max(1, fps);
    if (fps != m_targetFps) {
        m_targetFps = fps;
        reset();
    }
}

std::int64_t FramePacer::refreshesPerFrame() const {
    return std::max<std::int64_t>(
            1, std::llround(m_refreshHz / static_cast<double>(m_targetFps)));
}

std::int64_t FramePacer::refreshMicros() const {
    return std::llround(1'000'000.0 / m_refreshHz);
}

FramePacer::Decision FramePacer::request(std::int64_t nowMicros) {
    if (drawsOnEveryRefresh()) {
        return {Action::UpdateNow, 0};
    }

    const std::int64_t refresh = refreshMicros();
    const std::int64_t interval = refreshesPerFrame() * refresh;

    // Re-anchor on the first call, and after a stall or a clock jump either way: a schedule
    // that is more than two frames away from "now" is of no use.
    if (m_nextFrameMicros == 0 || m_nextFrameMicros > nowMicros + 2 * interval ||
            nowMicros > m_nextFrameMicros + 2 * interval) {
        m_nextFrameMicros = nowMicros;
    }
    // Advance by whole intervals (never by "now + interval"): this is what keeps the phase
    // against the refresh grid from drifting.
    while (m_nextFrameMicros <= nowMicros) {
        m_nextFrameMicros += interval;
    }

    // Half a refresh early, so the request is not late for the refresh it targets.
    const std::int64_t delay = m_nextFrameMicros - refresh / 2 - nowMicros;
    if (delay <= 0) {
        return {Action::UpdateNow, 0};
    }
    return {Action::WaitThenUpdate, delay};
}

} // namespace waveform
} // namespace mixxx
