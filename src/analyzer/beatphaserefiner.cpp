#include <dsp/transforms/FFT.h>

// Class header comes after library includes (see analyzerqueenmarybeats.cpp)
#include "analyzer/beatphaserefiner.h"

#include <QtDebug>
#include <algorithm>
#include <cmath>
#include <limits>

#include "track/bpm.h"

namespace mixxx {

namespace {
constexpr double kLowBandHz = 30.0;
constexpr double kHighBandHz = 200.0;
constexpr double kMidLowHz = 200.0;
constexpr double kMidHighHz = 2000.0;
// Index offset so that flux[j] is centred at (j + 0.5) * hop frames
constexpr int kFluxOffset = (BeatPhaseRefiner::kWindowFrames / 2) / BeatPhaseRefiner::kHopFrames;

double interpolateFlux(const std::vector<float>& flux, double positionFrames) {
    const double x = positionFrames / BeatPhaseRefiner::kHopFrames - 0.5;
    if (x <= 0) {
        return flux.front();
    }
    const double last = static_cast<double>(flux.size() - 1);
    if (x >= last) {
        return flux.back();
    }
    const int i = static_cast<int>(x);
    const double frac = x - i;
    return flux[i] * (1.0 - frac) + flux[i + 1] * frac;
}
} // namespace

BeatPhaseRefiner::BeatPhaseRefiner()
        : m_binLow(1),
          m_binHigh(4),
          m_binMidLow(5),
          m_binMidHigh(46),
          m_hasPrev(false) {
}

BeatPhaseRefiner::~BeatPhaseRefiner() = default;

void BeatPhaseRefiner::initialize(audio::SampleRate sampleRate) {
    m_sampleRate = sampleRate;
    m_pFft = std::make_unique<FFTReal>(kWindowFrames);
    m_hann.resize(kWindowFrames);
    for (int i = 0; i < kWindowFrames; ++i) {
        m_hann[i] = 0.5 - 0.5 * std::cos(2.0 * M_PI * i / kWindowFrames);
    }
    const double binHz = static_cast<double>(sampleRate) / kWindowFrames;
    m_binLow = std::max(1, static_cast<int>(std::ceil(kLowBandHz / binHz)));
    m_binHigh = std::max(m_binLow, static_cast<int>(std::floor(kHighBandHz / binHz)));
    m_mag.assign(kWindowFrames, 0.0);
    m_input.assign(kWindowFrames, 0.0);
    m_binMidLow = std::max(m_binHigh + 1, static_cast<int>(std::ceil(kMidLowHz / binHz)));
    m_binMidHigh = std::max(m_binMidLow, static_cast<int>(std::floor(kMidHighHz / binHz)));
    m_prevLogMag.assign(m_binHigh + 1, 0.0);
    m_prevLogMagMid.assign(m_binMidHigh + 1, 0.0);
    m_hasPrev = false;
    m_pending.clear();
    m_flux.assign(kFluxOffset, 0.0f);
    m_fluxMid.assign(kFluxOffset, 0.0f);
}

void BeatPhaseRefiner::processStereo(const CSAMPLE* pIn, SINT numFrames) {
    if (!m_pFft) {
        return;
    }
    m_pending.reserve(m_pending.size() + numFrames);
    for (SINT i = 0; i < numFrames; ++i) {
        m_pending.push_back(0.5 * (static_cast<double>(pIn[2 * i]) + pIn[2 * i + 1]));
    }
    size_t pos = 0;
    while (pos + kWindowFrames <= m_pending.size()) {
        processWindow(&m_pending[pos]);
        pos += kHopFrames;
    }
    m_pending.erase(m_pending.begin(), m_pending.begin() + pos);
}

void BeatPhaseRefiner::processWindow(const double* pWindow) {
    for (int i = 0; i < kWindowFrames; ++i) {
        m_input[i] = pWindow[i] * m_hann[i];
    }
    m_pFft->forwardMagnitude(m_input.data(), m_mag.data());
    double flux = 0.0;
    for (int b = m_binLow; b <= m_binHigh; ++b) {
        const double logMag = std::log1p(m_mag[b] * 30.0);
        if (m_hasPrev) {
            flux += std::max(0.0, logMag - m_prevLogMag[b]);
        }
        m_prevLogMag[b] = logMag;
    }
    double fluxMid = 0.0;
    for (int b = m_binMidLow; b <= m_binMidHigh; ++b) {
        const double logMag = std::log1p(m_mag[b] * 30.0);
        if (m_hasPrev) {
            fluxMid += std::max(0.0, logMag - m_prevLogMagMid[b]);
        }
        m_prevLogMagMid[b] = logMag;
    }
    m_hasPrev = true;
    m_flux.push_back(static_cast<float>(flux));
    m_fluxMid.push_back(static_cast<float>(fluxMid));
}

// static
std::vector<BeatPhaseRefiner::Section> BeatPhaseRefiner::findSections(
        const std::vector<float>& flux,
        audio::SampleRate sampleRate,
        double bpm,
        double firstBeatFrame,
        int beatCount,
        const Params& params) {
    std::vector<Section> result;
    if (flux.size() < 16 || bpm <= 0 || !sampleRate.isValid() ||
            beatCount < params.windowBeats) {
        return result;
    }
    const double period = 60.0 * sampleRate / bpm;
    const double dStep = kHopFrames / 2.0;
    const double maxShift = params.maxShiftFraction * period;
    const int stateCount = static_cast<int>(2.0 * maxShift / dStep) + 1;
    const auto shiftOf = [&](int j) { return -maxShift + j * dStep; };

    std::vector<int> starts;
    for (int k0 = 0; k0 + params.windowBeats <= beatCount; k0 += params.stepBeats) {
        starts.push_back(k0);
    }
    const int windowCount = static_cast<int>(starts.size());
    if (windowCount < 1) {
        return result;
    }

    // Evidence of every window for every candidate shift
    std::vector<std::vector<double>> evidence(windowCount, std::vector<double>(stateCount));
    for (int w = 0; w < windowCount; ++w) {
        std::vector<double> score(stateCount);
        double mean = 0;
        for (int j = 0; j < stateCount; ++j) {
            double sum = 0;
            for (int k = 0; k < params.windowBeats; ++k) {
                sum += interpolateFlux(flux,
                        firstBeatFrame + (starts[w] + k) * period + shiftOf(j));
            }
            score[j] = sum;
            mean += sum;
        }
        mean /= stateCount;
        double var = 0;
        for (double s : score) {
            var += (s - mean) * (s - mean);
        }
        const double stddev = std::sqrt(var / stateCount) + 1e-9;
        for (int j = 0; j < stateCount; ++j) {
            evidence[w][j] = std::max(0.0, (score[j] - mean) / stddev - params.evidenceThreshold);
        }
    }

    // Viterbi with a constant cost for changing the shift
    std::vector<std::vector<int>> back(windowCount, std::vector<int>(stateCount, 0));
    std::vector<double> best = evidence[0];
    for (int w = 1; w < windowCount; ++w) {
        const int bestState = static_cast<int>(std::max_element(best.begin(), best.end()) - best.begin());
        const double switchScore = best[bestState] - params.switchPenalty;
        for (int j = 0; j < stateCount; ++j) {
            if (switchScore > best[j]) {
                back[w][j] = bestState;
                best[j] = switchScore + evidence[w][j];
            } else {
                back[w][j] = j;
                best[j] += evidence[w][j];
            }
        }
    }
    std::vector<int> path(windowCount);
    path[windowCount - 1] = static_cast<int>(std::max_element(best.begin(), best.end()) - best.begin());
    for (int w = windowCount - 1; w > 0; --w) {
        path[w - 1] = back[w][path[w]];
    }

    // Build sections. The boundary sits in the middle of the overlap of two windows.
    const double deadFrames = params.deadZoneSecs * sampleRate;
    const double ambiguousFrames = params.ambiguousFraction * period;
    const int boundaryOffset = (params.windowBeats - params.stepBeats) / 2;
    int sectionStart = 0;
    for (int w = 1; w <= windowCount; ++w) {
        if (w < windowCount && path[w] == path[w - 1]) {
            continue;
        }
        const int endBeat = (w == windowCount) ? beatCount : starts[w] + boundaryOffset;
        double shift = shiftOf(path[w - 1]);
        // Tiny corrections are noise; shifts at the edge of the search range are
        // ambiguous (probably a different instrument, not the grid being wrong).
        if (std::abs(shift) < deadFrames || std::abs(shift) >= ambiguousFrames) {
            shift = 0.0;
        }
        if (!result.empty() && result.back().shiftFrames == shift) {
            result.back().endBeat = endBeat;
        } else {
            result.push_back({sectionStart, endBeat, shift});
        }
        sectionStart = endBeat;
    }
    return result;
}

// static
std::optional<double> BeatPhaseRefiner::findHalfBeatShift(const std::vector<float>& fluxLow,
        const std::vector<float>& fluxMid,
        audio::SampleRate sampleRate,
        double bpm,
        double firstBeatFrame,
        int beatCount,
        const Params& params) {
    if (fluxLow.size() < 16 || fluxMid.size() < 16 || bpm <= 0 || !sampleRate.isValid() ||
            beatCount < params.halfBeatMinBeats) {
        return std::nullopt;
    }
    const double period = 60.0 * sampleRate / bpm;
    const double dStep = kHopFrames / 2.0;
    const int stateCount = static_cast<int>(period / dStep);
    const auto shiftOf = [&](int j) { return -period / 2.0 + j * dStep; };

    // Best phase of a flux signal over a range of beats, searched over a full beat
    const auto bestPhase = [&](const std::vector<float>& flux, int k0, int k1, double* pZ) {
        std::vector<double> score(stateCount);
        double mean = 0;
        for (int j = 0; j < stateCount; ++j) {
            double sum = 0;
            for (int k = k0; k < k1; ++k) {
                sum += interpolateFlux(flux, firstBeatFrame + k * period + shiftOf(j));
            }
            score[j] = sum;
            mean += sum;
        }
        mean /= stateCount;
        double var = 0;
        for (double s : score) {
            var += (s - mean) * (s - mean);
        }
        const double stddev = std::sqrt(var / stateCount) + 1e-9;
        const int best = static_cast<int>(std::max_element(score.begin(), score.end()) - score.begin());
        *pZ = (score[best] - mean) / stddev;
        return shiftOf(best);
    };

    // The track is checked in three parts: the error must show up in at least two
    std::vector<double> lowPhases;
    const int part = beatCount / 3;
    for (int p = 0; p < 3; ++p) {
        const int k0 = p * part;
        const int k1 = (p == 2) ? beatCount : k0 + part;
        double zLow = 0;
        double zMid = 0;
        const double dLow = bestPhase(fluxLow, k0, k1, &zLow);
        const double dMid = bestPhase(fluxMid, k0, k1, &zMid);
        const double limit = params.halfBeatMinFraction * period;
        if (std::abs(dLow) >= limit && std::abs(dMid) >= limit &&
                zLow >= params.halfBeatMinZ && zMid >= params.halfBeatMinZ) {
            lowPhases.push_back(dLow);
        }
    }
    if (lowPhases.size() < 2) {
        return std::nullopt;
    }
    // Make sure the votes agree, taking into account that +-half a beat are the same point
    double sx = 0;
    double sy = 0;
    for (double d : lowPhases) {
        sx += std::cos(2.0 * M_PI * d / period);
        sy += std::sin(2.0 * M_PI * d / period);
    }
    const double meanPhase = std::atan2(sy, sx) / (2.0 * M_PI) * period;
    return meanPhase;
}

// static
BeatsPointer BeatPhaseRefiner::applySections(const BeatsPointer& pBeats,
        const std::vector<Section>& sections,
        audio::SampleRate sampleRate,
        double bpm,
        double firstBeatFrame,
        int beatCount,
        int rampBeats,
        const QString& subVersion,
        bool forceApply) {
    const bool anyShift = std::any_of(sections.begin(), sections.end(), [](const Section& s) {
        return s.shiftFrames != 0.0;
    });
    if (!anyShift && !forceApply) {
        return pBeats;
    }
    if (sections.size() <= 1) {
        return Beats::fromConstTempo(sampleRate,
                audio::FramePos(firstBeatFrame + (sections.empty() ? 0.0 : sections.front().shiftFrames))
                        .toNearestFrameBoundary(),
                Bpm(bpm),
                subVersion);
    }
    const double period = 60.0 * sampleRate / bpm;
    QVector<audio::FramePos> positions;
    positions.reserve(beatCount + 1);
    for (int k = 0; k <= beatCount; ++k) {
        // shift of the section containing k, blended near the boundaries
        size_t s = 0;
        while (s + 1 < sections.size() && k >= sections[s].endBeat) {
            ++s;
        }
        double shift = sections[s].shiftFrames;
        const double half = rampBeats / 2.0;
        if (s > 0) {
            const double b = sections[s].startBeat;
            if (k < b + half) {
                const double w = (k - (b - half)) / rampBeats;
                shift = sections[s - 1].shiftFrames +
                        (sections[s].shiftFrames - sections[s - 1].shiftFrames) *
                                std::clamp(w, 0.0, 1.0);
            }
        }
        if (s + 1 < sections.size()) {
            const double b = sections[s].endBeat;
            if (k >= b - half) {
                const double w = (k - (b - half)) / rampBeats;
                shift = sections[s].shiftFrames +
                        (sections[s + 1].shiftFrames - sections[s].shiftFrames) *
                                std::clamp(w, 0.0, 1.0);
            }
        }
        positions.append(audio::FramePos(firstBeatFrame + k * period + shift));
    }
    return Beats::fromBeatPositions(sampleRate, positions, subVersion);
}

BeatsPointer BeatPhaseRefiner::refine(const BeatsPointer& pBeats,
        SINT frameCount,
        const QString& subVersion) const {
    if (!pBeats || !pBeats->hasConstantTempo() || !m_sampleRate.isValid()) {
        return pBeats;
    }
    const Bpm bpmValue = pBeats->getBpmInRange(
            audio::kStartFramePos, audio::FramePos(static_cast<double>(frameCount)));
    const audio::FramePos first = pBeats->firstBeat();
    if (!bpmValue.isValid() || !first.isValid()) {
        return pBeats;
    }
    const double bpm = bpmValue.value();
    const double period = 60.0 * m_sampleRate / bpm;
    const int beatCount = static_cast<int>((frameCount - first.value()) / period);
    const Params params;
    const auto halfShift = findHalfBeatShift(
            m_flux, m_fluxMid, m_sampleRate, bpm, first.value(), beatCount, params);
    double base = first.value();
    if (halfShift) {
        base += *halfShift;
        qInfo() << "BeatPhaseRefiner: grid is half a beat off, moving it by"
                << (*halfShift * 1000.0 / m_sampleRate) << "ms";
    }
    const auto sections = findSections(m_flux, m_sampleRate, bpm, base, beatCount, params);
    for (const auto& s : sections) {
        qInfo() << "BeatPhaseRefiner: beats" << s.startBeat << "-" << s.endBeat
                << "shift" << (s.shiftFrames * 1000.0 / m_sampleRate) << "ms";
    }
    if (qEnvironmentVariable("MIXXX_BEAT_PHASE") == QStringLiteral("log")) {
        return pBeats; // only report what would be done
    }
    return applySections(pBeats, sections, m_sampleRate, bpm, base, beatCount, params.rampBeats, subVersion, halfShift.has_value());
}

} // namespace mixxx
