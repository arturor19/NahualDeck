#include <gtest/gtest.h>

#include <cmath>
#include <vector>

#include "analyzer/beatphaserefiner.h"
#include "audio/types.h"

namespace {
constexpr mixxx::audio::SampleRate kSampleRate(44100);
constexpr double kBpm = 128.0;
constexpr int kHop = mixxx::BeatPhaseRefiner::kHopFrames;

// Flux pulses at every beat of a grid. shiftFn(k) gives the real onset shift
// (in frames) of beat k relative to the grid.
template<typename F>
std::vector<float> makeFlux(int beats, double first, F shiftFn) {
    const double period = 60.0 * kSampleRate / kBpm;
    std::vector<float> flux(static_cast<size_t>((first + (beats + 2) * period) / kHop), 0.05f);
    for (int k = 0; k < beats; ++k) {
        const double pos = first + k * period + shiftFn(k);
        const int idx = static_cast<int>(pos / kHop - 0.5 + 0.5);
        flux[idx - 1] += 1.0f;
        flux[idx] += 3.0f;
        flux[idx + 1] += 1.0f;
    }
    return flux;
}
} // namespace

TEST(BeatPhaseRefinerTest, AlignedGridIsNotChanged) {
    const int beats = 256;
    const auto flux = makeFlux(beats, 10000, [](int) { return 0.0; });
    const auto sections = mixxx::BeatPhaseRefiner::findSections(
            flux, kSampleRate, kBpm, 10000, beats);
    for (const auto& s : sections) {
        EXPECT_EQ(0.0, s.shiftFrames);
    }
}

TEST(BeatPhaseRefinerTest, WholeTrackShifted) {
    const int beats = 256;
    const double shift = 0.030 * kSampleRate; // onsets are 30 ms after the grid
    const auto flux = makeFlux(beats, 10000, [&](int) { return shift; });
    const auto sections = mixxx::BeatPhaseRefiner::findSections(
            flux, kSampleRate, kBpm, 10000, beats);
    ASSERT_EQ(1u, sections.size());
    EXPECT_NEAR(shift, sections[0].shiftFrames, kHop);
}

TEST(BeatPhaseRefinerTest, TwoSectionsWithDifferentPhase) {
    const int beats = 384;
    const double shiftA = 0.0;
    const double shiftB = -0.060 * kSampleRate;
    const auto flux = makeFlux(beats, 10000, [&](int k) { return k < 192 ? shiftA : shiftB; });
    const auto sections = mixxx::BeatPhaseRefiner::findSections(
            flux, kSampleRate, kBpm, 10000, beats);
    ASSERT_EQ(2u, sections.size());
    EXPECT_EQ(0.0, sections[0].shiftFrames);
    EXPECT_NEAR(shiftB, sections[1].shiftFrames, kHop);
    EXPECT_NEAR(192, sections[1].startBeat, 16);
}

TEST(BeatPhaseRefinerTest, ShortGlitchDoesNotSwitchPhase) {
    const int beats = 384;
    const double glitch = -0.050 * kSampleRate;
    // 12 beats (less than a window) with a different phase
    const auto flux = makeFlux(beats, 10000, [&](int k) { return (k >= 150 && k < 162) ? glitch : 0.0; });
    const auto sections = mixxx::BeatPhaseRefiner::findSections(
            flux, kSampleRate, kBpm, 10000, beats);
    for (const auto& s : sections) {
        EXPECT_EQ(0.0, s.shiftFrames);
    }
}

TEST(BeatPhaseRefinerTest, SilenceDoesNothing) {
    const std::vector<float> flux(40000, 0.0f);
    const auto sections = mixxx::BeatPhaseRefiner::findSections(
            flux, kSampleRate, kBpm, 10000, 200);
    for (const auto& s : sections) {
        EXPECT_EQ(0.0, s.shiftFrames);
    }
}

TEST(BeatPhaseRefinerTest, StreamingFluxPeaksOnKick) {
    // A 60 Hz kick burst every 0.5 s must produce flux peaks right at the kicks
    mixxx::BeatPhaseRefiner refiner;
    refiner.initialize(kSampleRate);
    const int seconds = 8;
    std::vector<CSAMPLE> pcm(kSampleRate * seconds * 2, 0.0f);
    for (int k = 0; k < seconds * 2; ++k) {
        const int start = k * kSampleRate / 2 + 5000;
        for (int i = 0; i < 4000; ++i) {
            const float v = 0.8f * std::sin(2 * M_PI * 60.0 * i / kSampleRate) *
                    std::exp(-i / 1200.0f);
            pcm[2 * (start + i)] = v;
            pcm[2 * (start + i) + 1] = v;
        }
    }
    refiner.processStereo(pcm.data(), static_cast<SINT>(pcm.size() / 2));
    const auto& flux = refiner.flux();
    ASSERT_GT(flux.size(), 1000u);
    // Peak of the flux around the 3rd kick must be within 15 ms after the kick start
    const double kick = 2 * kSampleRate / 2 + 5000;
    size_t best = 0;
    for (size_t j = static_cast<size_t>((kick - 4000) / kHop);
            j < static_cast<size_t>((kick + 8000) / kHop);
            ++j) {
        if (flux[j] > flux[best] || best == 0) {
            best = j;
        }
    }
    const double peakFrame = (best + 0.5) * kHop;
    EXPECT_NEAR(kick, peakFrame, 0.025 * kSampleRate);
}

TEST(BeatPhaseRefinerTest, HalfBeatOffIsDetected) {
    // kick (low) and mids both half a beat after the grid
    const int beats = 256;
    const double period = 60.0 * kSampleRate / kBpm;
    const auto low = makeFlux(beats, 10000, [&](int) { return period / 2; });
    const auto mid = makeFlux(beats, 10000, [&](int) { return period / 2; });
    const auto shift = mixxx::BeatPhaseRefiner::findHalfBeatShift(
            low, mid, kSampleRate, kBpm, 10000, beats);
    ASSERT_TRUE(shift.has_value());
    EXPECT_NEAR(period / 2, std::abs(*shift), 2 * kHop);
}

TEST(BeatPhaseRefinerTest, AlignedGridHasNoHalfBeatError) {
    const int beats = 256;
    const auto low = makeFlux(beats, 10000, [](int) { return 0.0; });
    const auto mid = makeFlux(beats, 10000, [](int) { return 0.0; });
    EXPECT_FALSE(mixxx::BeatPhaseRefiner::findHalfBeatShift(
            low, mid, kSampleRate, kBpm, 10000, beats)
                         .has_value());
}

TEST(BeatPhaseRefinerTest, OffBeatBassAloneIsNotHalfBeatError) {
    // Only the low band is off by half a beat (rolling bass), mids are on the grid
    const int beats = 256;
    const double period = 60.0 * kSampleRate / kBpm;
    const auto low = makeFlux(beats, 10000, [&](int) { return period / 2; });
    const auto mid = makeFlux(beats, 10000, [](int) { return 0.0; });
    EXPECT_FALSE(mixxx::BeatPhaseRefiner::findHalfBeatShift(
            low, mid, kSampleRate, kBpm, 10000, beats)
                         .has_value());
}

// Diagnostic for tuning with real audio. Skipped unless these variables are set:
//   PHASE_RAW=<file with interleaved stereo float32 44.1 kHz>  PHASE_BPM=138  PHASE_FIRST=9500
#include <QFile>
#include <QtGlobal>
TEST(BeatPhaseRefinerTest, RealAudioDiagnostic) {
    const QString path = qEnvironmentVariable("PHASE_RAW");
    if (path.isEmpty()) {
        GTEST_SKIP() << "PHASE_RAW not set";
    }
    QFile file(path);
    ASSERT_TRUE(file.open(QIODevice::ReadOnly));
    const QByteArray bytes = file.readAll();
    const auto* pcm = reinterpret_cast<const CSAMPLE*>(bytes.constData());
    const SINT frames = bytes.size() / (sizeof(CSAMPLE) * 2);
    const double bpm = qEnvironmentVariable("PHASE_BPM").toDouble();
    const double first = qEnvironmentVariable("PHASE_FIRST").toDouble();
    mixxx::BeatPhaseRefiner refiner;
    refiner.initialize(kSampleRate);
    for (SINT pos = 0; pos < frames; pos += 8192) {
        refiner.processStereo(pcm + 2 * pos, std::min<SINT>(8192, frames - pos));
    }
    const double period = 60.0 * kSampleRate / bpm;
    const int beatCount = static_cast<int>((frames - first) / period);
    const auto half = mixxx::BeatPhaseRefiner::findHalfBeatShift(
            refiner.flux(), refiner.fluxMid(), kSampleRate, bpm, first, beatCount);
    std::printf("HALFBEAT %s\n", half ? std::to_string(*half * 1000.0 / kSampleRate).c_str() : "none");
    const auto sections = mixxx::BeatPhaseRefiner::findSections(
            refiner.flux(), kSampleRate, bpm, first + half.value_or(0.0), beatCount);
    for (const auto& s : sections) {
        std::printf("SECTION beats %4d-%4d (%4.0fs-%4.0fs) shift %+6.1f ms\n",
                s.startBeat,
                s.endBeat,
                s.startBeat * period / kSampleRate,
                s.endBeat * period / kSampleRate,
                s.shiftFrames * 1000.0 / kSampleRate);
    }
}
