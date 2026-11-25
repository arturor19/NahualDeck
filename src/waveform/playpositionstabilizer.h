#pragma once

#include <cstddef>
#include <vector>

namespace mixxx {
namespace waveform {

/// Smooths the jittery play position of a moving deck.
///
/// The position handed to the waveform renderers is extrapolated to the time the frame will be
/// shown, using the end time of the previous frame. That time is jittery (render thread
/// scheduling), so on a phone the waveform advanced by 7..31 ms of audio on frames that are
/// 16 ms apart, which looks like stuttering.
///
/// While the deck moves smoothly, the raw value is replaced by a straight line fitted through
/// the last second of positions: the slope from the whole history (up to 64 samples), the
/// offset from the most recent 16. A jump (seek, loop wrap, scratch, new track) is detected by
/// the raw value leaving that line and resets the filter, so no lag is added there.
///
/// Positions are in audio samples. Pure logic, no clock of its own: times are passed in.
class PlayPositionSmoother {
  public:
    static constexpr std::size_t kMaxHistory = 64;
    static constexpr std::size_t kMinHistory = 20;
    static constexpr std::size_t kOffsetWindow = 16;
    /// A gap between two samples longer than this starts a new history.
    static constexpr double kStallSecs = 0.2;
    /// A raw value further than this (in seconds of audio) from the fitted line is a jump
    /// (seek, loop wrap, scratch, finger drag). Small enough that a drag starting from rest is
    /// followed within a couple of frames, large enough for the +-10 ms timing jitter of a
    /// steady deck.
    static constexpr double kJumpSecs = 0.020;
    /// The speed over the last kSteadyWindow samples must match the speed over the whole
    /// history, or the deck is accelerating, stopping or being dragged and smoothing would only
    /// add lag: the filter then starts over (and returns the raw position).
    static constexpr std::size_t kSteadyWindow = 12;
    /// Allowed difference between the two speeds: this fraction of the longer-term speed, but
    /// never less than kSteadyMinTolerance of normal playback speed.
    static constexpr double kSteadyRelativeTolerance = 0.2;
    static constexpr double kSteadyMinTolerance = 0.15;
    /// Stereo samples per second at normal speed (44.1 kHz). Used to turn kJumpSecs into
    /// samples, and as a floor so a paused deck (slope 0) still has a threshold.
    static constexpr double kSamplesPerSecond = 88200.0;

    /// Feeds one raw position seen at `nowSecs` and returns the smoothed position.
    double smooth(double rawSamples, double nowSecs);

    /// Where the fitted line puts the position at `nowSecs`, without adding a sample. Returns
    /// false when there is not enough (or too old) history to say.
    bool predict(double nowSecs, double* pSamples) const;

    void reset() {
        m_history.clear();
    }
    std::size_t historySize() const {
        return m_history.size();
    }

  private:
    struct Sample {
        double timeSecs;
        double samples;
    };
    struct Fit {
        double slope;  // samples per second
        double offset; // position at the reference time
    };
    Fit fitAt(double nowSecs) const;
    /// Least squares speed (samples per second) over history[first, size).
    double slopeFrom(std::size_t first, double nowSecs) const;
    bool isSteady(double nowSecs, const Fit& fit) const;

    std::vector<Sample> m_history;
};

/// Keeps the waveform from flashing to the start of the track when the position lookup fails.
///
/// `VisualPlayPosition::getPlaySlipAtNextVSync()` occasionally finds no usable audio buffer
/// for a frame (about 1 in 9 on a phone, even while paused). The renderer then used position 0
/// and, for that one frame, the whole waveform jumped to the beginning of the track.
///
/// For up to kMaxMissedFrames consecutive failures the stabilizer substitutes a stand-in (the
/// smoother's prediction while the deck moves, the last good position otherwise). If the
/// lookup stays unavailable (new track, no audio running) it gives up and reports "no
/// position" (0), like before. It also owns the PlayPositionSmoother, so callers do one call
/// per frame.
class PlayPositionStabilizer {
  public:
    static constexpr int kMaxMissedFrames = 8;
    /// Play and slip positions closer than this (fractions of the track) count as equal.
    static constexpr double kSlipEqualEpsilon = 1e-12;

    /// Call once per frame. `pPlay` and `pSlip` are fractions of the track (0..1), in/out:
    /// on entry the lookup result (only meaningful if `havePosition`), on return the position
    /// to draw. `trackSamples` identifies the track (a change drops the held position).
    ///
    /// `allowSmoothing` is true only while the deck is playing normally (play on, no scratch or
    /// finger drag). Paused, the position does not move and needs no smoothing; being dragged,
    /// its motion is not a straight line and smoothing could only add lag. Either way the raw
    /// position is used, as before.
    void stabilize(bool havePosition,
            double* pPlay,
            double* pSlip,
            double trackSamples,
            double nowSecs,
            bool allowSmoothing = true);

    void reset();

    const PlayPositionSmoother& smoother() const {
        return m_smoother;
    }

  private:
    PlayPositionSmoother m_smoother;
    double m_lastPlay{0};
    double m_lastSlip{0};
    double m_lastTrackSamples{0};
    int m_missedFrames{0};
    bool m_haveLast{false};
    /// The last good lookup had slip == play (the deck is not in slip mode).
    bool m_slipFollowsPlay{true};
};

} // namespace waveform
} // namespace mixxx
