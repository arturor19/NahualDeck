#include "waveform/playpositionstabilizer.h"

#include <algorithm>
#include <cmath>

namespace mixxx {
namespace waveform {

double PlayPositionSmoother::slopeFrom(std::size_t first, double nowSecs) const {
    const std::size_t n = m_history.size() - first;
    if (n < 2) {
        return 0.0;
    }
    double sumT = 0;
    double sumP = 0;
    double sumTT = 0;
    double sumTP = 0;
    for (std::size_t i = first; i < m_history.size(); ++i) {
        const double t = m_history[i].timeSecs - nowSecs;
        sumT += t;
        sumP += m_history[i].samples;
        sumTT += t * t;
        sumTP += t * m_history[i].samples;
    }
    const double count = static_cast<double>(n);
    const double denom = count * sumTT - sumT * sumT;
    return denom > 1e-12 ? (count * sumTP - sumT * sumP) / denom : 0.0;
}

PlayPositionSmoother::Fit PlayPositionSmoother::fitAt(double nowSecs) const {
    const std::size_t n = m_history.size();
    // Least squares slope over the whole history, with time relative to `nowSecs` (keeps the
    // sums small and the offset directly "the position now").
    const double slope = slopeFrom(0, nowSecs);

    // Offset from the most recent samples only, so it follows slow changes of speed.
    const std::size_t first = n > kOffsetWindow ? n - kOffsetWindow : 0;
    double acc = 0;
    for (std::size_t i = first; i < n; ++i) {
        acc += m_history[i].samples - slope * (m_history[i].timeSecs - nowSecs);
    }
    return {slope, acc / static_cast<double>(n - first)};
}

bool PlayPositionSmoother::isSteady(double nowSecs, const Fit& fit) const {
    if (m_history.size() < kSteadyWindow) {
        return true;
    }
    const double shortSlope = slopeFrom(m_history.size() - kSteadyWindow, nowSecs);
    const double tolerance = std::max(kSteadyRelativeTolerance * std::abs(fit.slope),
            kSteadyMinTolerance * kSamplesPerSecond);
    return std::abs(shortSlope - fit.slope) <= tolerance;
}

double PlayPositionSmoother::smooth(double rawSamples, double nowSecs) {
    if (!m_history.empty() && nowSecs - m_history.back().timeSecs > kStallSecs) {
        m_history.clear();
    }

    if (m_history.size() >= kMinHistory) {
        const Fit fit = fitAt(nowSecs);
        const double threshold = kJumpSecs * std::max(std::abs(fit.slope), kSamplesPerSecond);
        if (std::abs(rawSamples - fit.offset) > threshold || !isSteady(nowSecs, fit)) {
            m_history.clear();
        }
    }

    m_history.push_back({nowSecs, rawSamples});
    if (m_history.size() > kMaxHistory) {
        m_history.erase(m_history.begin());
    }
    if (m_history.size() < kMinHistory) {
        return rawSamples;
    }
    return fitAt(nowSecs).offset;
}

bool PlayPositionSmoother::predict(double nowSecs, double* pSamples) const {
    if (m_history.size() < kMinHistory || nowSecs - m_history.back().timeSecs > kStallSecs) {
        return false;
    }
    *pSamples = fitAt(nowSecs).offset;
    return true;
}

void PlayPositionStabilizer::stabilize(bool havePosition,
        double* pPlay,
        double* pSlip,
        double trackSamples,
        double nowSecs,
        bool allowSmoothing) {
    if (havePosition) {
        m_lastPlay = *pPlay;
        m_lastSlip = *pSlip;
        m_slipFollowsPlay = std::abs(*pSlip - *pPlay) < kSlipEqualEpsilon;
        m_lastTrackSamples = trackSamples;
        m_haveLast = true;
        m_missedFrames = 0;
    } else if (m_haveLast && m_lastTrackSamples == trackSamples &&
            ++m_missedFrames <= kMaxMissedFrames) {
        // Stand-in for the missing position. Prefer the smoother's prediction (it keeps
        // following a deck that is playing); otherwise the last good value (paused deck).
        double predicted = 0;
        if (trackSamples > 0 && m_smoother.predict(nowSecs, &predicted)) {
            *pPlay = predicted / trackSamples;
        } else {
            *pPlay = m_lastPlay;
        }
        *pSlip = m_slipFollowsPlay ? *pPlay : m_lastSlip;
        // The stand-in must not be fed back into the smoother as if it were a measurement.
        return;
    } else {
        // Really no position (new track, no audio): report 0 like before and start over.
        m_haveLast = false;
        m_smoother.reset();
        *pPlay = 0;
        *pSlip = 0;
        return;
    }

    if (allowSmoothing && trackSamples > 0 && *pPlay > 0) {
        *pPlay = m_smoother.smooth(*pPlay * trackSamples, nowSecs) / trackSamples;
        if (m_slipFollowsPlay) {
            *pSlip = *pPlay; // not in slip mode: both positions must stay identical
        }
    } else {
        m_smoother.reset();
    }
}

void PlayPositionStabilizer::reset() {
    m_smoother.reset();
    m_lastPlay = 0;
    m_lastSlip = 0;
    m_lastTrackSamples = 0;
    m_missedFrames = 0;
    m_haveLast = false;
    m_slipFollowsPlay = true;
}

} // namespace waveform
} // namespace mixxx
