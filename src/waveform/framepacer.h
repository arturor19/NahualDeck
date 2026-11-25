#pragma once

#include <cstdint>

namespace mixxx {
namespace waveform {

/// Decides *when* the waveform should ask for its next frame, in whole display refreshes.
///
/// A waveform that is capped below the display refresh rate (e.g. 60 fps on a 120 Hz screen)
/// must be drawn on every N-th refresh with N = refresh / fps. Waiting `1 / fps` seconds with a
/// millisecond timer does not achieve that: the request lands just after a refresh about half
/// of the time, which costs a whole extra refresh and makes the cadence alternate (on a 120 Hz
/// screen a 30 fps waveform alternated between 33 and 42 ms), seen as stuttering scrolling.
///
/// FramePacer keeps an absolute schedule that advances by exactly N refreshes per frame, so the
/// phase against the refresh grid never drifts, and asks for each frame half a refresh *before*
/// the refresh it is meant for, so the request is never late.
///
/// The class is pure logic (no Qt, no clock of its own): the caller passes the current time and
/// owns the timer. That keeps it deterministic and unit-testable.
class FramePacer {
  public:
    enum class Action {
        /// Request the frame right now.
        UpdateNow,
        /// Request the frame after `delayMicros`.
        WaitThenUpdate,
    };

    struct Decision {
        Action action;
        /// Only meaningful for WaitThenUpdate.
        std::int64_t delayMicros;
    };

    /// Sensible bounds for what a display can report; anything else falls back to 60 Hz
    /// (some platforms report 0 or garbage before the screen is known).
    static constexpr double kMinRefreshHz = 24.0;
    static constexpr double kMaxRefreshHz = 480.0;
    static constexpr double kFallbackRefreshHz = 60.0;

    FramePacer() = default;

    /// Refresh rate of the display the waveform is shown on.
    void setRefreshRate(double hz);
    /// Wanted waveform frame rate (clamped to at least 1).
    void setTargetFrameRate(int fps);

    double refreshRate() const {
        return m_refreshHz;
    }
    int targetFrameRate() const {
        return m_targetFps;
    }

    /// Display refreshes between two waveform frames (always >= 1).
    std::int64_t refreshesPerFrame() const;
    /// Duration of one display refresh, in microseconds.
    std::int64_t refreshMicros() const;
    /// True when the display itself is the limit: draw on every refresh, no pacing needed.
    bool drawsOnEveryRefresh() const {
        return refreshesPerFrame() <= 1;
    }

    /// Next frame to schedule, given the current time. Call it once per finished frame (or
    /// when the schedule has to be restarted). Times are on any monotonic clock, in
    /// microseconds, as long as the same clock is used for every call.
    Decision request(std::int64_t nowMicros);

    /// Forget the schedule (window changed, settings changed, long pause).
    void reset() {
        m_nextFrameMicros = 0;
    }

  private:
    double m_refreshHz{kFallbackRefreshHz};
    int m_targetFps{60};
    /// The (refresh aligned) time the next frame is wanted at; 0 = not anchored yet.
    std::int64_t m_nextFrameMicros{0};
};

} // namespace waveform
} // namespace mixxx
