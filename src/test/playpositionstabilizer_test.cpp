#include "waveform/playpositionstabilizer.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <random>
#include <vector>

namespace {

using mixxx::waveform::PlayPositionSmoother;
using mixxx::waveform::PlayPositionStabilizer;

constexpr double kRate = 88200.0;         // samples per second at normal speed
constexpr double kFrame = 1.0 / 60.0;     // seconds between frames
constexpr double kTrack = 88200.0 * 300;  // a 5 minute track, in samples

double rms(const std::vector<double>& v) {
    double s = 0;
    for (double x : v) {
        s += x * x;
    }
    return std::sqrt(s / static_cast<double>(v.size()));
}

} // namespace

TEST(PlayPositionSmootherTest, ConstantInputIsReturnedUnchanged) {
    PlayPositionSmoother smoother;
    double out = 0;
    for (int i = 0; i < 100; ++i) {
        out = smoother.smooth(12345.0, 10.0 + i * kFrame);
        EXPECT_NEAR(12345.0, out, 1e-3);
    }
}

TEST(PlayPositionSmootherTest, ReturnsRawUntilThereIsEnoughHistory) {
    PlayPositionSmoother smoother;
    for (std::size_t i = 0; i < PlayPositionSmoother::kMinHistory - 1; ++i) {
        const double raw = 1000.0 + 7.0 * static_cast<double>(i);
        EXPECT_DOUBLE_EQ(raw, smoother.smooth(raw, i * kFrame));
    }
}

TEST(PlayPositionSmootherTest, RemovesTimingJitterFromASteadyDeck) {
    // A deck playing at normal speed, observed at jittery times: the position error of each
    // sample is (jitter * rate). The smoothed output must be much closer to the truth.
    PlayPositionSmoother smoother;
    std::mt19937 rng(7);
    std::uniform_real_distribution<double> jitter(-0.010, 0.010); // +-10 ms

    std::vector<double> rawError;
    std::vector<double> smoothError;
    for (int i = 0; i < 400; ++i) {
        const double t = 100.0 + i * kFrame;
        const double truth = 50000.0 + kRate * (t - 100.0);
        const double raw = truth + kRate * jitter(rng);
        const double out = smoother.smooth(raw, t);
        if (i >= 60) { // after the filter has filled up
            rawError.push_back(raw - truth);
            smoothError.push_back(out - truth);
        }
    }
    EXPECT_LT(rms(smoothError), 0.5 * rms(rawError))
            << "raw " << rms(rawError) << " smooth " << rms(smoothError);
}

TEST(PlayPositionSmootherTest, AJumpResetsTheFilterWithoutLag) {
    PlayPositionSmoother smoother;
    double t = 0;
    for (int i = 0; i < 40; ++i, t += kFrame) {
        smoother.smooth(1000.0 + kRate * t, t);
    }
    ASSERT_GE(smoother.historySize(), PlayPositionSmoother::kMinHistory);
    // Loop wrap / seek: the position jumps back by a lot.
    const double jumped = 5000.0;
    const double out = smoother.smooth(jumped, t);
    EXPECT_DOUBLE_EQ(jumped, out);
    EXPECT_EQ(1u, smoother.historySize());
}

TEST(PlayPositionSmootherTest, AStallLongerThanTheLimitStartsOver) {
    PlayPositionSmoother smoother;
    double t = 0;
    for (int i = 0; i < 40; ++i, t += kFrame) {
        smoother.smooth(1000.0 + kRate * t, t);
    }
    smoother.smooth(2000.0 + kRate * (t + 1.0), t + 1.0);
    EXPECT_EQ(1u, smoother.historySize());
}

TEST(PlayPositionSmootherTest, PausedDeckThresholdStillDetectsJumps) {
    // Slope 0 must not make the jump threshold 0 (everything would be a jump).
    PlayPositionSmoother smoother;
    for (int i = 0; i < 40; ++i) {
        smoother.smooth(4242.0, i * kFrame);
    }
    smoother.smooth(4243.0, 40 * kFrame); // 1 sample of noise is not a jump
    EXPECT_GT(smoother.historySize(), 30u);
}

TEST(PlayPositionSmootherTest, PredictFollowsTheLineAndNeedsHistory) {
    PlayPositionSmoother smoother;
    double predicted = 0;
    EXPECT_FALSE(smoother.predict(0.0, &predicted));

    double t = 0;
    for (int i = 0; i < 40; ++i, t += kFrame) {
        smoother.smooth(1000.0 + kRate * t, t);
    }
    const double last = t - kFrame;
    ASSERT_TRUE(smoother.predict(last + kFrame, &predicted));
    EXPECT_NEAR(1000.0 + kRate * (last + kFrame), predicted, 5.0);
    // Too old: the deck probably stopped being observed.
    EXPECT_FALSE(smoother.predict(last + 5.0, &predicted));
}

TEST(PlayPositionStabilizerTest, PassesThroughAGoodPosition) {
    PlayPositionStabilizer stabilizer;
    double play = 0.25;
    double slip = 0.25;
    stabilizer.stabilize(true, &play, &slip, kTrack, 1.0);
    EXPECT_DOUBLE_EQ(0.25, play);
    EXPECT_DOUBLE_EQ(0.25, slip);
}

// The reported bug: a paused deck, and one frame in nine the lookup fails and the waveform
// was drawn at position 0.
TEST(PlayPositionStabilizerTest, AMissedFrameKeepsThePausedPosition) {
    PlayPositionStabilizer stabilizer;
    double t = 1.0;
    for (int i = 0; i < 30; ++i, t += kFrame) {
        double play = 0.0012269;
        double slip = 0.0012269;
        stabilizer.stabilize(true, &play, &slip, kTrack, t);
    }
    double play = 0; // what the renderer gets when the lookup fails
    double slip = 0;
    stabilizer.stabilize(false, &play, &slip, kTrack, t);
    EXPECT_NEAR(0.0012269, play, 1e-9);
    EXPECT_NEAR(0.0012269, slip, 1e-9);
}

TEST(PlayPositionStabilizerTest, AMissedFrameWhilePlayingFollowsTheMotion) {
    PlayPositionStabilizer stabilizer;
    double t = 1.0;
    double lastGood = 0;
    for (int i = 0; i < 40; ++i, t += kFrame) {
        double play = (20000.0 + kRate * t) / kTrack;
        double slip = play;
        lastGood = play;
        stabilizer.stabilize(true, &play, &slip, kTrack, t);
    }
    double play = 0;
    double slip = 0;
    stabilizer.stabilize(false, &play, &slip, kTrack, t);
    const double expected = (20000.0 + kRate * t) / kTrack;
    // Closer to where the deck really is than the stale last position would be.
    EXPECT_LT(std::abs(play - expected), std::abs(lastGood - expected));
    EXPECT_NEAR(expected, play, 5.0 / kTrack);
}

TEST(PlayPositionStabilizerTest, GivesUpAfterTooManyMissedFrames) {
    PlayPositionStabilizer stabilizer;
    double t = 1.0;
    for (int i = 0; i < 30; ++i, t += kFrame) {
        double play = 0.4;
        double slip = 0.4;
        stabilizer.stabilize(true, &play, &slip, kTrack, t);
    }
    for (int i = 1; i <= PlayPositionStabilizer::kMaxMissedFrames; ++i, t += kFrame) {
        double play = 0;
        double slip = 0;
        stabilizer.stabilize(false, &play, &slip, kTrack, t);
        EXPECT_NEAR(0.4, play, 1e-9) << "missed frame " << i;
    }
    double play = 0;
    double slip = 0;
    stabilizer.stabilize(false, &play, &slip, kTrack, t);
    EXPECT_EQ(0.0, play); // no position: like before the fix
    EXPECT_EQ(0.0, slip);
}

TEST(PlayPositionStabilizerTest, AGoodFrameClearsTheMissedCounter) {
    PlayPositionStabilizer stabilizer;
    double t = 1.0;
    for (int round = 0; round < 5; ++round) {
        for (int i = 0; i < 20; ++i, t += kFrame) {
            double play = 0.5;
            double slip = 0.5;
            stabilizer.stabilize(true, &play, &slip, kTrack, t);
        }
        // Several isolated misses, each followed by a good frame: never gives up.
        for (int i = 0; i < PlayPositionStabilizer::kMaxMissedFrames; ++i, t += kFrame) {
            double play = 0;
            double slip = 0;
            stabilizer.stabilize(false, &play, &slip, kTrack, t);
            EXPECT_NEAR(0.5, play, 1e-9);
            t += kFrame;
            play = 0.5;
            slip = 0.5;
            stabilizer.stabilize(true, &play, &slip, kTrack, t);
        }
    }
}

TEST(PlayPositionStabilizerTest, ANewTrackDropsTheHeldPosition) {
    PlayPositionStabilizer stabilizer;
    double t = 1.0;
    for (int i = 0; i < 30; ++i, t += kFrame) {
        double play = 0.4;
        double slip = 0.4;
        stabilizer.stabilize(true, &play, &slip, kTrack, t);
    }
    double play = 0;
    double slip = 0;
    // Different track length and the lookup has no data yet: do not show the old position.
    stabilizer.stabilize(false, &play, &slip, kTrack * 2, t);
    EXPECT_EQ(0.0, play);
    EXPECT_EQ(0.0, slip);
}

TEST(PlayPositionStabilizerTest, PositionZeroIsNotSmoothed) {
    PlayPositionStabilizer stabilizer;
    double t = 1.0;
    for (int i = 0; i < 40; ++i, t += kFrame) {
        double play = 0.0;
        double slip = 0.0;
        stabilizer.stabilize(true, &play, &slip, kTrack, t);
        EXPECT_EQ(0.0, play);
    }
    EXPECT_EQ(0u, stabilizer.smoother().historySize());
}

// The renderers decide "slip mode is on" with `play != slip`. Outside slip mode the two are
// identical, so smoothing the play position must smooth the slip position identically, or the
// marker labels jump down and the slip renderers run for nothing.
TEST(PlayPositionStabilizerTest, SlipStaysIdenticalToPlayOutsideSlipMode) {
    PlayPositionStabilizer stabilizer;
    std::mt19937 rng(5);
    std::uniform_real_distribution<double> jitter(-0.010, 0.010);
    double t = 1.0;
    for (int i = 0; i < 300; ++i, t += kFrame) {
        const double raw = (30000.0 + kRate * t + kRate * jitter(rng)) / kTrack;
        double play = raw;
        double slip = raw; // not in slip mode: identical
        stabilizer.stabilize(true, &play, &slip, kTrack, t);
        ASSERT_EQ(play, slip) << "frame " << i;
    }
}

TEST(PlayPositionStabilizerTest, SlipStaysIdenticalWhenAFrameIsMissed) {
    PlayPositionStabilizer stabilizer;
    double t = 1.0;
    for (int i = 0; i < 40; ++i, t += kFrame) {
        double play = (30000.0 + kRate * t) / kTrack;
        double slip = play;
        stabilizer.stabilize(true, &play, &slip, kTrack, t);
    }
    double play = 0;
    double slip = 0;
    stabilizer.stabilize(false, &play, &slip, kTrack, t);
    EXPECT_EQ(play, slip);
    EXPECT_GT(play, 0.0);
}

TEST(PlayPositionStabilizerTest, ARealSlipPositionIsLeftAlone) {
    PlayPositionStabilizer stabilizer;
    double t = 1.0;
    for (int i = 0; i < 40; ++i, t += kFrame) {
        double play = 0.3 + 0.0001 * i;
        double slip = 0.9; // slip mode: the ghost position really differs
        stabilizer.stabilize(true, &play, &slip, kTrack, t);
        EXPECT_DOUBLE_EQ(0.9, slip);
    }
}

// A drag starting from rest cannot be told apart from timing jitter at the millisecond level, so
// the smoother alone only guarantees that its lag stays bounded (below the jump threshold) and
// that it converges. The real protection is that PlayPositionStabilizer is told when smoothing
// is not allowed (see the test below).
TEST(PlayPositionSmootherTest, LagDuringAnAcceleratingDragIsBoundedAndConverges) {
    PlayPositionSmoother smoother;
    double t = 0;
    const double rest = 50000.0;
    for (int i = 0; i < 40; ++i, t += kFrame) {
        smoother.smooth(rest, t);
    }
    double position = rest;
    double worst = 0;
    double last = 0;
    for (int i = 0; i < 120; ++i, t += kFrame) {
        const double speed = kRate * std::min(1.0, i / 30.0);
        position += speed * kFrame;
        const double out = smoother.smooth(position, t);
        worst = std::max(worst, std::abs(out - position));
        last = std::abs(out - position);
    }
    EXPECT_LT(worst, 0.021 * kRate) << "worst lag in ms: " << 1000.0 * worst / kRate;
    EXPECT_LT(last, 0.003 * kRate) << "lag at the end in ms: " << 1000.0 * last / kRate;
}

TEST(PlayPositionSmootherTest, AStopAfterPlayingIsNotLagged) {
    PlayPositionSmoother smoother;
    double t = 0;
    double position = 10000.0;
    for (int i = 0; i < 60; ++i, t += kFrame) {
        position += kRate * kFrame;
        smoother.smooth(position, t);
    }
    // The deck stops dead (pause / brake).
    for (int i = 0; i < 20; ++i, t += kFrame) {
        const double out = smoother.smooth(position, t);
        if (i >= 6) {
            EXPECT_NEAR(position, out, 0.002 * kRate) << "frame " << i;
        }
    }
}

// Paused or being dragged: the raw position must come out untouched, bit for bit, at every
// frame (this is what the waveform did before any smoothing existed).
TEST(PlayPositionStabilizerTest, WithSmoothingNotAllowedTheRawPositionIsUsed) {
    PlayPositionStabilizer stabilizer;
    std::mt19937 rng(9);
    std::uniform_real_distribution<double> noise(-0.010, 0.010);
    double t = 1.0;
    for (int i = 0; i < 200; ++i, t += kFrame) {
        const double raw = (30000.0 + 3.0 * kRate * std::sin(t) + kRate * noise(rng)) / kTrack;
        double play = raw;
        double slip = raw;
        stabilizer.stabilize(true, &play, &slip, kTrack, t, /*allowSmoothing=*/false);
        ASSERT_EQ(raw, play) << "frame " << i;
        ASSERT_EQ(raw, slip) << "frame " << i;
    }
    EXPECT_EQ(0u, stabilizer.smoother().historySize());
}

TEST(PlayPositionStabilizerTest, TurningSmoothingOffAndOnAgainStartsCleanly) {
    PlayPositionStabilizer stabilizer;
    double t = 1.0;
    for (int i = 0; i < 40; ++i, t += kFrame) { // playing: history builds up
        double play = (20000.0 + kRate * t) / kTrack;
        double slip = play;
        stabilizer.stabilize(true, &play, &slip, kTrack, t, true);
    }
    EXPECT_GT(stabilizer.smoother().historySize(), 0u);
    double play = 0.3;
    double slip = 0.3;
    stabilizer.stabilize(true, &play, &slip, kTrack, t, false); // the user grabs the waveform
    EXPECT_DOUBLE_EQ(0.3, play);
    EXPECT_EQ(0u, stabilizer.smoother().historySize());
}

TEST(PlayPositionStabilizerTest, ResetForgetsEverything) {
    PlayPositionStabilizer stabilizer;
    double t = 1.0;
    for (int i = 0; i < 30; ++i, t += kFrame) {
        double play = 0.4;
        double slip = 0.4;
        stabilizer.stabilize(true, &play, &slip, kTrack, t);
    }
    stabilizer.reset();
    double play = 0;
    double slip = 0;
    stabilizer.stabilize(false, &play, &slip, kTrack, t);
    EXPECT_EQ(0.0, play); // nothing to hold any more
    EXPECT_EQ(0u, stabilizer.smoother().historySize());
}
