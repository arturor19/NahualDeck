#include <gtest/gtest.h>

#include <QVector>
#include <algorithm>
#include <cmath>

#include "audio/types.h"
#include "track/beatutils.h"

namespace {
constexpr mixxx::audio::SampleRate kSampleRate(44100);

QVector<mixxx::audio::FramePos> makeOnsets(
        double bpm, double firstFrame, int count, double jitterFrames = 0) {
    QVector<mixxx::audio::FramePos> onsets;
    const double period = 60.0 * kSampleRate / bpm;
    for (int i = 0; i < count; ++i) {
        // deterministic alternating jitter
        const double jitter = (i % 2 ? 1 : -1) * jitterFrames;
        onsets.append(mixxx::audio::FramePos(firstFrame + i * period + jitter));
    }
    return onsets;
}
} // namespace

TEST(BeatUtilsFitTest, FitsCleanRun) {
    const auto fit = BeatUtils::fitConstGridToOnsets(makeOnsets(128.0, 10000, 12), kSampleRate);
    ASSERT_TRUE(fit.has_value());
    EXPECT_NEAR(128.0, fit->bpm.value(), 0.01);
    EXPECT_NEAR(10000, fit->firstBeat.value(), 1.0);
    EXPECT_EQ(12, fit->beatCount);
}

TEST(BeatUtilsFitTest, ToleratesJitter) {
    // +-5 ms of jitter
    const auto fit = BeatUtils::fitConstGridToOnsets(
            makeOnsets(120.0, 5000, 16, 0.005 * kSampleRate), kSampleRate);
    ASSERT_TRUE(fit.has_value());
    EXPECT_NEAR(120.0, fit->bpm.value(), 1.0);
    EXPECT_NEAR(5000, fit->firstBeat.value(), 0.01 * kSampleRate);
}

TEST(BeatUtilsFitTest, RejectsFourBeatsOrFewer) {
    EXPECT_FALSE(BeatUtils::fitConstGridToOnsets(makeOnsets(128.0, 0, 4), kSampleRate));
}

TEST(BeatUtilsFitTest, IgnoresExtraOnsetsBetweenBeats) {
    auto onsets = makeOnsets(100.0, 0, 10);
    const double period = 60.0 * kSampleRate / 100.0;
    for (int i = 0; i < 9; ++i) {
        onsets.append(mixxx::audio::FramePos((i + 0.5) * period));
    }
    std::sort(onsets.begin(), onsets.end());
    const auto fit = BeatUtils::fitConstGridToOnsets(onsets, kSampleRate);
    ASSERT_TRUE(fit.has_value());
    EXPECT_NEAR(100.0, fit->bpm.value(), 0.5);
}

TEST(BeatUtilsFitTest, PicksLongestRunAfterTempoChange) {
    auto onsets = makeOnsets(120.0, 0, 6);
    // second section: different tempo and phase, longer
    const auto second = makeOnsets(140.0, 600000, 12);
    for (const auto& o : second) {
        onsets.append(o);
    }
    const auto fit = BeatUtils::fitConstGridToOnsets(onsets, kSampleRate);
    ASSERT_TRUE(fit.has_value());
    EXPECT_NEAR(140.0, fit->bpm.value(), 0.1);
    EXPECT_NEAR(600000, fit->firstBeat.value(), 10.0);
}

TEST(BeatUtilsFitTest, DetectsOnsetsFromSyntheticEnvelope) {
    // Envelope sampled at 441 Hz (100 frames each) with a pulse every 0.5 s (120 BPM)
    const double framesPerSample = 100.0;
    std::vector<float> envelope(441 * 12, 5.0f);
    for (int i = 0; i * 220 + 50 < static_cast<int>(envelope.size()); ++i) {
        const int p = 50 + i * 220;
        envelope[p] = 200.0f;
        envelope[p + 1] = 120.0f;
        envelope[p + 2] = 60.0f;
    }
    const auto onsets = BeatUtils::detectOnsets(
            envelope, framesPerSample, mixxx::audio::FramePos(0), kSampleRate);
    const auto fit = BeatUtils::fitConstGridToOnsets(onsets, kSampleRate);
    ASSERT_TRUE(fit.has_value());
    EXPECT_NEAR(120.0, fit->bpm.value(), 0.5);
    EXPECT_GE(fit->beatCount, 15);
}

namespace {
// Energy that changes every 32 beats, with the first change at beat `phase`
std::vector<float> sectionedEnergy(int beats, int phase) {
    std::vector<float> e(beats);
    for (int i = 0; i < beats; ++i) {
        const int section = (i - phase + 64 * 100) / 32;
        e[i] = (section % 2 == 0) ? 0.2f : 1.0f;
    }
    return e;
}
} // namespace

TEST(BeatUtilsBarPhaseTest, FindsPhaseFromSectionChanges) {
    for (int phase = 0; phase < 4; ++phase) {
        const auto e = sectionedEnergy(400, phase);
        const auto residue = BeatUtils::findBarPhase({e, e});
        ASSERT_TRUE(residue.has_value()) << "phase " << phase;
        EXPECT_EQ(phase, *residue);
    }
}

TEST(BeatUtilsBarPhaseTest, FlatEnergyIsAmbiguous) {
    const std::vector<float> e(400, 1.0f);
    EXPECT_FALSE(BeatUtils::findBarPhase({e, e}).has_value());
}

TEST(BeatUtilsBarPhaseTest, TooShortTrackIsAmbiguous) {
    const std::vector<float> e(8, 1.0f);
    EXPECT_FALSE(BeatUtils::findBarPhase({e}).has_value());
}

TEST(BeatUtilsBarPhaseTest, SmallHitBeforeDropDoesNotMoveItOneBeatEarly) {
    // quiet intro, a small hit one beat before a drop at beat 64
    std::vector<float> e(300, 0.02f);
    e[63] = 0.08f;
    for (int i = 64; i < 300; ++i) {
        e[i] = 1.0f;
    }
    // more drops every 32 beats to make a clear structure
    for (int i = 96; i < 300; i += 64) {
        for (int j = 0; j < 32 && i + j < 300; ++j) {
            e[i + j] = 0.3f;
        }
    }
    const auto residue = BeatUtils::findBarPhase({e, e});
    ASSERT_TRUE(residue.has_value());
    EXPECT_EQ(0, *residue);
}

TEST(BeatUtilsBarPhaseTest, ShortStabBeforeTheEntryIsNotTheBarStart) {
    // Every drop has a short stab two beats before the full entry:
    // stab at 63, gap at 64, full entry at 65 (and again 128 beats later)
    std::vector<float> e(400, 0.02f);
    for (const int drop : {65, 193, 321}) {
        e[drop - 2] = 0.4f;
        e[drop - 1] = 0.05f;
        for (int i = drop; i < drop + 40 && i < 400; ++i) {
            e[i] = 1.0f;
        }
    }
    const auto residue = BeatUtils::findBarPhase({e, e});
    ASSERT_TRUE(residue.has_value());
    EXPECT_EQ(1, *residue);
}

TEST(BeatUtilsLoopTest, FindsTheFirstSteadyBarAlignedSection) {
    std::vector<float> low(200, 0.05f);
    std::vector<float> all(200, 0.1f);
    for (int i = 50; i < 200; ++i) { // rhythm enters at beat 50 (not on a bar start)
        low[i] = 1.0f;
        all[i] = 1.0f;
    }
    // bars start at indices 3, 7, 11... (residue 3): the first aligned beat is 51
    const auto start = BeatUtils::findFirstSteadyLoopStart(low, all, 3);
    ASSERT_TRUE(start.has_value());
    EXPECT_EQ(51, *start);
}

TEST(BeatUtilsLoopTest, RhythmFromTheStart) {
    const std::vector<float> e(100, 1.0f);
    EXPECT_EQ(0, BeatUtils::findFirstSteadyLoopStart(e, e, 0).value());
    EXPECT_EQ(2, BeatUtils::findFirstSteadyLoopStart(e, e, 2).value());
}

TEST(BeatUtilsLoopTest, ShortBurstsAreNotALoop) {
    std::vector<float> e(120, 0.05f);
    for (int i = 20; i < 30; ++i) { // only 10 beats of rhythm
        e[i] = 1.0f;
    }
    for (int i = 100; i < 112; ++i) { // 12 beats: still short
        e[i] = 1.0f;
    }
    EXPECT_FALSE(BeatUtils::findFirstSteadyLoopStart(e, e, 0).has_value());
}

TEST(BeatUtilsLoopTest, UnsteadyRhythmIsSkipped) {
    std::vector<float> e(200, 1.0f);
    for (int i = 0; i < 60; ++i) {
        e[i] = (i % 2) ? 0.3f : 1.0f; // every other beat is too weak
    }
    const auto start = BeatUtils::findFirstSteadyLoopStart(e, e, 0);
    ASSERT_TRUE(start.has_value());
    EXPECT_EQ(60, *start); // right after the unsteady part
}

TEST(BeatUtilsLoopTest, NothingToFind) {
    const std::vector<float> e(100, 0.0f);
    EXPECT_FALSE(BeatUtils::findFirstSteadyLoopStart(e, e, 0).has_value());
    EXPECT_FALSE(BeatUtils::findFirstSteadyLoopStart({}, {}, 0).has_value());
}

TEST(BeatUtilsLoopTest, SecondSteadySectionStartsAfterTheFirst) {
    const std::vector<float> e(200, 1.0f);
    const auto first = BeatUtils::findFirstSteadyLoopStart(e, e, 0);
    ASSERT_TRUE(first.has_value());
    const auto second = BeatUtils::findFirstSteadyLoopStart(e, e, 0, 16, 0.45, 0.4, 0.45, 0.0f, *first + 16);
    ASSERT_TRUE(second.has_value());
    EXPECT_EQ(*first + 16, *second);
}

namespace {
// Envelope at 441 Hz with a short loud pulse at every beat, `shiftMs` after the beat
std::vector<float> pulseEnvelope(double bpm, double shiftMs, int beats, std::vector<double>* pBeats) {
    constexpr double kFps = 100.0; // frames per sample (44.1 kHz / 441 Hz)
    const double period = 60.0 * 44100.0 / bpm;
    std::vector<float> env(static_cast<size_t>((beats + 4) * period / kFps), 20.0f);
    for (int k = 0; k < beats; ++k) {
        const double beat = 5000.0 + k * period;
        pBeats->push_back(beat);
        const int at = static_cast<int>((beat + shiftMs * 44.1) / kFps);
        for (int j = 0; j < 12 && at + j < static_cast<int>(env.size()); ++j) {
            env[at + j] = (j == 0) ? 120.0f : 220.0f - j * 4.0f;
        }
    }
    return env;
}
} // namespace

TEST(BeatUtilsLoopTest, MeasuresHowEarlyTheHitsAre) {
    std::vector<double> beats;
    const auto env = pulseEnvelope(123.0, -21.0, 16, &beats);
    const auto offset = BeatUtils::medianOnsetOffset(env, 100.0, beats, 0.2 * 21512, 0.006 * 44100);
    ASSERT_TRUE(offset.has_value());
    EXPECT_NEAR(-21.0 * 44.1, *offset, 2.5 * 100.0); // +-2.5 ms
}

TEST(BeatUtilsLoopTest, OnTheBeatMeansNoOffset) {
    std::vector<double> beats;
    const auto env = pulseEnvelope(123.0, 0.0, 16, &beats);
    const auto offset = BeatUtils::medianOnsetOffset(env, 100.0, beats, 0.2 * 21512, 0.006 * 44100);
    ASSERT_TRUE(offset.has_value());
    EXPECT_NEAR(0.0, *offset, 2.5 * 44.1);
}

TEST(BeatUtilsLoopTest, NoClearOnsetsGivesNoOffset) {
    std::vector<double> beats;
    auto env = pulseEnvelope(123.0, -21.0, 16, &beats);
    std::fill(env.begin(), env.end(), 150.0f); // flat: nothing to measure
    EXPECT_FALSE(BeatUtils::medianOnsetOffset(env, 100.0, beats, 0.2 * 21512, 0.006 * 44100).has_value());
}

namespace {
// Features: 12 values per beat. `pattern(beat)` returns the sound of a beat.
template<typename F>
std::vector<std::vector<float>> makeFeatures(int beats, F pattern) {
    std::vector<std::vector<float>> features(beats);
    for (int b = 0; b < beats; ++b) {
        features[b] = pattern(b);
    }
    return features;
}
const std::vector<float> kBeatSound = {1, 0.2f, 0.5f, 0.1f, 0.6f, 0.3f, 0.5f, 0.2f, 0.4f, 0.1f, 0.3f, 0.1f};
} // namespace

TEST(BeatUtilsLoopTest, RepeatingSectionsAreFoundInOrder) {
    const std::vector<float> e(200, 1.0f);
    const auto features = makeFeatures(200, [](int) { return kBeatSound; });
    EXPECT_EQ(0, BeatUtils::findRepeatingLoopStart(e, e, features, 0, 1).value());
    EXPECT_EQ(16, BeatUtils::findRepeatingLoopStart(e, e, features, 0, 2).value());
}

TEST(BeatUtilsLoopTest, ASectionThatDoesNotRepeatIsSkipped) {
    const std::vector<float> e(200, 1.0f);
    // beats 0..31 are followed by different material; from beat 32 on the sound repeats
    const auto features = makeFeatures(200, [](int b) {
        auto v = kBeatSound;
        if (b >= 16 && b < 32) {
            for (auto& x : v) {
                x = 1.0f - x * 0.8f; // another sound
            }
        }
        return v;
    });
    // starting at 0 the next block (16..31) is different, at 16 the next block (32..47) too
    const auto start = BeatUtils::findRepeatingLoopStart(e, e, features, 0, 1);
    ASSERT_TRUE(start.has_value());
    EXPECT_GE(*start, 32);
}

TEST(BeatUtilsLoopTest, AFillAtTheEndMakesTheLoopBad) {
    // Only one start is possible (34 beats): the 16 beats end with a fill
    const std::vector<float> e(34, 1.0f);
    const auto features = makeFeatures(34, [](int b) {
        auto v = kBeatSound;
        if (b % 16 >= 14) {
            for (auto& x : v) {
                x *= 2.5f;
            }
        }
        return v;
    });
    EXPECT_FALSE(BeatUtils::findRepeatingLoopStart(e, e, features, 0, 1).has_value());
}

TEST(BeatUtilsLoopTest, NoSecondSectionWhenTheTrackIsTooShort) {
    const std::vector<float> e(40, 1.0f);
    const auto features = makeFeatures(40, [](int) { return kBeatSound; });
    EXPECT_TRUE(BeatUtils::findRepeatingLoopStart(e, e, features, 0, 1).has_value());
    EXPECT_FALSE(BeatUtils::findRepeatingLoopStart(e, e, features, 0, 2).has_value());
}

TEST(BeatUtilsLoopTest, SectionsWithABadHighSeamAreSkippedWhenThereAreBetterOnes) {
    const std::vector<float> e(200, 1.0f);
    const auto features = makeFeatures(200, [](int) { return kBeatSound; });
    // the section at 0 has a loud cymbal cut at the loop point, the others are smooth
    const auto jump = [](int start) { return start == 0 ? 0.9 : 0.1; };
    EXPECT_EQ(16, BeatUtils::findRepeatingLoopStart(e, e, features, 0, 1, 0.0f, jump).value());
    EXPECT_EQ(32, BeatUtils::findRepeatingLoopStart(e, e, features, 0, 2, 0.0f, jump).value());
}

TEST(BeatUtilsLoopTest, TheHighSeamIsOnlyAPreference) {
    const std::vector<float> e(200, 1.0f);
    const auto features = makeFeatures(200, [](int) { return kBeatSound; });
    // every section jumps: the good ones are used anyway
    const auto jump = [](int) { return 0.9; };
    EXPECT_EQ(0, BeatUtils::findRepeatingLoopStart(e, e, features, 0, 1, 0.0f, jump).value());
    EXPECT_EQ(16, BeatUtils::findRepeatingLoopStart(e, e, features, 0, 2, 0.0f, jump).value());
}

TEST(BeatUtilsLoopTest, SeamJumpMeasuresTheLevelChangeAtTheLoopPoint) {
    // quiet for the first 5000 frames (at 100 frames per value), then loud
    std::vector<float> env(100, 10.0f);
    for (int i = 50; i < 100; ++i) {
        env[i] = 200.0f;
    }
    // loop from the quiet part to the loud end: before the end it is loud, after the start quiet
    EXPECT_GT(BeatUtils::seamJump(env, 100.0, 1000.0, 9800.0, 1000.0), 0.8);
    // same level on both sides: no jump
    EXPECT_LT(BeatUtils::seamJump(env, 100.0, 6000.0, 9800.0, 1000.0), 0.05);
    // silence on both sides is not a jump
    const std::vector<float> silent(100, 0.0f);
    EXPECT_LT(BeatUtils::seamJump(silent, 100.0, 1000.0, 9000.0, 1000.0), 0.05);
}
