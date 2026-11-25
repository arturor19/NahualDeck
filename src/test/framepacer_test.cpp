#include "waveform/framepacer.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstdint>
#include <random>
#include <vector>

namespace {

using mixxx::waveform::FramePacer;
using Action = FramePacer::Action;

FramePacer makePacer(double refreshHz, int fps) {
    FramePacer pacer;
    pacer.setRefreshRate(refreshHz);
    pacer.setTargetFrameRate(fps);
    return pacer;
}

} // namespace

TEST(FramePacerTest, RefreshesPerFrameIsRefreshOverTargetRounded) {
    EXPECT_EQ(2, makePacer(120, 60).refreshesPerFrame());
    EXPECT_EQ(4, makePacer(120, 30).refreshesPerFrame());
    EXPECT_EQ(2, makePacer(60, 30).refreshesPerFrame());
    EXPECT_EQ(2, makePacer(144, 60).refreshesPerFrame()); // 2.4 -> 2
    EXPECT_EQ(1, makePacer(60, 45).refreshesPerFrame());  // 1.33 -> 1
}

TEST(FramePacerTest, NeverPacesBelowOneRefreshPerFrame) {
    // Asking for more frames than the display has refreshes: the display is the limit.
    EXPECT_EQ(1, makePacer(60, 120).refreshesPerFrame());
    EXPECT_EQ(1, makePacer(120, 240).refreshesPerFrame());
    EXPECT_TRUE(makePacer(60, 60).drawsOnEveryRefresh());
    EXPECT_FALSE(makePacer(120, 60).drawsOnEveryRefresh());
}

TEST(FramePacerTest, DrawsImmediatelyWhenTheDisplayIsTheLimit) {
    FramePacer pacer = makePacer(60, 60);
    for (std::int64_t now : {1000, 17000, 33000}) {
        EXPECT_EQ(Action::UpdateNow, pacer.request(now).action);
    }
}

TEST(FramePacerTest, InvalidRefreshRateFallsBackTo60Hz) {
    for (double bad : {0.0, -5.0, 10.0, 1000.0, std::nan("")}) {
        FramePacer pacer;
        pacer.setRefreshRate(bad);
        EXPECT_DOUBLE_EQ(60.0, pacer.refreshRate()) << bad;
    }
}

TEST(FramePacerTest, TargetFrameRateIsAtLeastOne) {
    FramePacer pacer;
    pacer.setTargetFrameRate(0);
    EXPECT_EQ(1, pacer.targetFrameRate());
    pacer.setTargetFrameRate(-3);
    EXPECT_EQ(1, pacer.targetFrameRate());
}

TEST(FramePacerTest, FirstRequestWaitsOneIntervalMinusHalfARefresh) {
    FramePacer pacer = makePacer(120, 60);
    const std::int64_t refresh = pacer.refreshMicros();       // 8333
    const std::int64_t interval = 2 * refresh;                // 16666
    const FramePacer::Decision d = pacer.request(1'000'000);
    ASSERT_EQ(Action::WaitThenUpdate, d.action);
    EXPECT_EQ(interval - refresh / 2, d.delayMicros);
}

namespace {

/// Models the render loop: a request made at `fireAt` is drawn on the next display refresh
/// (refreshes happen at multiples of `refresh`), and the "frame finished" callback arrives
/// `renderMicros` after that refresh.
struct SimulatedFrame {
    std::int64_t refreshAt;
    std::int64_t finishedAt;
};

SimulatedFrame renderFrame(std::int64_t fireAt, std::int64_t refresh, std::int64_t renderMicros) {
    const std::int64_t refreshAt = ((fireAt + refresh - 1) / refresh) * refresh;
    return {refreshAt, refreshAt + renderMicros};
}

} // namespace

// The point of the class: frames are drawn exactly one interval apart, whatever the render
// time of each frame is (as long as the frame fits in its budget).
TEST(FramePacerTest, FramesAreExactlyOneIntervalApartDespiteRenderJitter) {
    FramePacer pacer = makePacer(120, 60);
    const std::int64_t refresh = pacer.refreshMicros();
    const std::int64_t interval = 2 * refresh;

    std::mt19937 rng(42);
    std::uniform_int_distribution<int> renderMicros(1500, 8000); // well below the budget

    std::int64_t now = 5'000'000;
    std::vector<std::int64_t> drawnAt;
    for (int frame = 0; frame < 200; ++frame) {
        const FramePacer::Decision d = pacer.request(now);
        const std::int64_t fireAt = now + (d.action == Action::WaitThenUpdate ? d.delayMicros : 0);
        const SimulatedFrame f = renderFrame(fireAt, refresh, renderMicros(rng));
        drawnAt.push_back(f.refreshAt);
        now = f.finishedAt;
    }
    for (std::size_t i = 1; i < drawnAt.size(); ++i) {
        EXPECT_EQ(interval, drawnAt[i] - drawnAt[i - 1]) << "frame " << i;
    }
}

// The old millisecond-timer approach alternated between two cadences; check that ours never
// produces anything but the exact interval for a 30 fps waveform on a 120 Hz display (4 refreshes).
TEST(FramePacerTest, ThirtyFpsOn120HzIsAlwaysFourRefreshes) {
    FramePacer pacer = makePacer(120, 30);
    const std::int64_t refresh = pacer.refreshMicros();
    const std::int64_t interval = 4 * refresh;
    std::mt19937 rng(3);
    std::uniform_int_distribution<int> renderMicros(2000, 14000);

    std::int64_t now = 100;
    std::int64_t previous = -1;
    for (int frame = 0; frame < 300; ++frame) {
        const FramePacer::Decision d = pacer.request(now);
        const std::int64_t fireAt = now + (d.action == Action::WaitThenUpdate ? d.delayMicros : 0);
        const SimulatedFrame f = renderFrame(fireAt, refresh, renderMicros(rng));
        if (previous >= 0) {
            EXPECT_EQ(interval, f.refreshAt - previous) << "frame " << frame;
        }
        previous = f.refreshAt;
        now = f.finishedAt;
    }
}

TEST(FramePacerTest, ALateFrameStaysOnTheRefreshGrid) {
    FramePacer pacer = makePacer(120, 60);
    const std::int64_t refresh = pacer.refreshMicros();
    const std::int64_t interval = 2 * refresh;
    std::int64_t now = 1000;
    FramePacer::Decision d = pacer.request(now);
    const std::int64_t anchorTarget = now + d.delayMicros + refresh / 2; // wanted frame time

    // The first frame is about one interval late (less than the two intervals after which the
    // pacer re-anchors). There is nothing left to wait for: it must ask for the frame now.
    now = now + d.delayMicros + interval + refresh / 3;
    d = pacer.request(now);
    EXPECT_EQ(Action::UpdateNow, d.action);

    // The frame is drawn on the next refresh and finishes shortly after; the frame after that
    // must be back on the grid anchored by the very first one.
    const SimulatedFrame late = renderFrame(now, refresh, 3000);
    d = pacer.request(late.finishedAt);
    ASSERT_EQ(Action::WaitThenUpdate, d.action);
    const std::int64_t target = late.finishedAt + d.delayMicros + refresh / 2;
    EXPECT_EQ(0, (target - anchorTarget) % interval);
    EXPECT_GT(target, late.finishedAt);
}

TEST(FramePacerTest, ReanchorsAfterALongStall) {
    FramePacer pacer = makePacer(120, 60);
    const std::int64_t refresh = pacer.refreshMicros();
    const std::int64_t interval = 2 * refresh;
    pacer.request(1'000'000);
    // Ten seconds later (app was in the background).
    const FramePacer::Decision d = pacer.request(11'000'000);
    ASSERT_EQ(Action::WaitThenUpdate, d.action);
    EXPECT_EQ(interval - refresh / 2, d.delayMicros);
}

TEST(FramePacerTest, ReanchorsWhenTheClockGoesBackwards) {
    FramePacer pacer = makePacer(120, 60);
    const std::int64_t refresh = pacer.refreshMicros();
    const std::int64_t interval = 2 * refresh;
    pacer.request(50'000'000);
    const FramePacer::Decision d = pacer.request(1'000);
    ASSERT_EQ(Action::WaitThenUpdate, d.action);
    EXPECT_EQ(interval - refresh / 2, d.delayMicros);
}

TEST(FramePacerTest, ChangingTheTargetRestartsTheSchedule) {
    FramePacer pacer = makePacer(120, 60);
    pacer.request(1'000);
    pacer.setTargetFrameRate(30);
    const std::int64_t refresh = pacer.refreshMicros();
    const FramePacer::Decision d = pacer.request(2'000);
    ASSERT_EQ(Action::WaitThenUpdate, d.action);
    EXPECT_EQ(4 * refresh - refresh / 2, d.delayMicros);
}

TEST(FramePacerTest, RequestingWhenAlreadyLateUpdatesNow) {
    FramePacer pacer = makePacer(120, 60);
    const std::int64_t refresh = pacer.refreshMicros();
    const std::int64_t interval = 2 * refresh;
    pacer.request(0 + 1);
    // Next wanted frame time is ~interval; a request made just before it has less than half a
    // refresh left, so there is nothing to wait for.
    const FramePacer::Decision d = pacer.request(1 + interval - refresh / 4);
    // (the schedule moved on by one interval, so this is a normal wait for the following one)
    // Now request again immediately after the half-refresh mark of the *next* target:
    const FramePacer::Decision d2 = pacer.request(1 + 2 * interval - refresh / 4);
    EXPECT_TRUE(d.action == Action::WaitThenUpdate || d.action == Action::UpdateNow);
    EXPECT_EQ(Action::UpdateNow, d2.action);
}

// Regression guard for the model itself: the previous implementation waited `interval - elapsed`
// with a millisecond timer, aimed at the refresh and not before it. Under the same render model
// it must produce an uneven cadence; if this ever passes "too well", the simulation above no
// longer proves anything about FramePacer.
TEST(FramePacerTest, TheOldMillisecondTimerApproachAlternatesCadence) {
    const std::int64_t refresh = 8333; // 120 Hz
    const std::int64_t interval = 33333; // 30 fps wanted
    std::mt19937 rng(11);
    std::uniform_int_distribution<int> renderMicros(2000, 9000);

    std::int64_t lastRequest = 0;
    std::int64_t now = 100;
    std::vector<std::int64_t> drawnAt;
    for (int frame = 0; frame < 200; ++frame) {
        const std::int64_t elapsed = now - lastRequest;
        const std::int64_t remaining = interval - elapsed;
        // QTimer with millisecond granularity, rounded up, started at the end of the frame.
        const std::int64_t waitMicros = remaining > 0 ? ((remaining + 999) / 1000) * 1000 : 0;
        const std::int64_t fireAt = now + waitMicros;
        lastRequest = fireAt;
        const SimulatedFrame f = renderFrame(fireAt, refresh, renderMicros(rng));
        drawnAt.push_back(f.refreshAt);
        now = f.finishedAt;
    }
    std::vector<std::int64_t> distinct;
    for (std::size_t i = 1; i < drawnAt.size(); ++i) {
        const std::int64_t gap = drawnAt[i] - drawnAt[i - 1];
        if (std::find(distinct.begin(), distinct.end(), gap) == distinct.end()) {
            distinct.push_back(gap);
        }
    }
    EXPECT_GE(distinct.size(), 2u) << "the old approach should not give one fixed cadence";
}
