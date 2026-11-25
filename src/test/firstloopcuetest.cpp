#include <gtest/gtest.h>

#include <cmath>

#include "control/controlobject.h"
#include "engine/enginebuffer.h"
#include "test/mockedenginebackendtest.h"
#include "track/beats.h"
#include "track/track.h"
#include "waveform/waveform.h"

namespace {
constexpr int kSampleRate = 44100;
constexpr double kBpm = 128.0;
constexpr double kBeat = 60.0 * kSampleRate / kBpm;
constexpr double kFirstBeat = 1000.0;
constexpr int kSeconds = 60;

// Waveform at 441 Hz whose low band and all bands are `quietLevel` before
// `rhythmStartBeat` and `loudLevel` after it
ConstWaveformPointer makeWaveform(int rhythmStartBeat,
        int quietLevel,
        int loudLevel,
        double pulseShiftMs = 0.0,
        bool pulses = false) {
    const SINT frames = kSampleRate * kSeconds;
    auto pWaveform = QSharedPointer<Waveform>::create(kSampleRate, frames, 441, -1, 0);
    const int ratio = kSampleRate / 441;
    const double rhythmStartFrame = kFirstBeat + rhythmStartBeat * kBeat;
    const int count = pWaveform->getDataSize();
    for (int i = 0; i < count; ++i) {
        const double frame = static_cast<double>(i / 2) * ratio;
        int value = frame >= rhythmStartFrame ? loudLevel : quietLevel;
        if (pulses && frame >= rhythmStartFrame) {
            // a short loud hit at every beat, `pulseShiftMs` after the grid
            const double hitStart = kFirstBeat + pulseShiftMs * kSampleRate / 1000.0;
            const double phase = std::fmod(frame - hitStart + 100 * kBeat, kBeat);
            value = phase < 0.04 * kSampleRate ? loudLevel + 60 : loudLevel;
        }
        const auto level = static_cast<unsigned char>(value);
        auto& data = pWaveform->data()[i];
        data.filtered.low = level;
        data.filtered.all = level;
        data.filtered.mid = level;
        data.filtered.high = level;
    }
    pWaveform->setCompletion(count);
    return ConstWaveformPointer(pWaveform);
}
} // namespace

class SteadyLoopCueTest : public MockedEngineBackendTest {
  protected:
    TrackPointer makeTrack(int id, const ConstWaveformPointer& pWaveform) {
        TrackPointer pTrack = Track::newDummy(QStringLiteral("/tmp/steady_loop_cue_test.mp3"),
                TrackId(QVariant(id)));
        pTrack->setAudioProperties(mixxx::kEngineChannelOutputCount,
                mixxx::audio::SampleRate(kSampleRate),
                mixxx::audio::Bitrate(),
                mixxx::Duration::fromSeconds(kSeconds));
        pTrack->trySetBeats(mixxx::Beats::fromConstTempo(mixxx::audio::SampleRate(kSampleRate),
                mixxx::audio::FramePos(kFirstBeat),
                mixxx::Bpm(kBpm)));
        if (!pWaveform.isNull()) {
            pTrack->setWaveform(pWaveform);
        }
        m_pChannel1->getEngineBuffer()->loadFakeTrack(pTrack, false);
        return pTrack;
    }
    void request(int hotcueIndex, int beats, bool second = false) {
        ControlObject::set(ConfigKey(m_sGroup1, QStringLiteral("steady_loop_cue_slot")), hotcueIndex);
        const QString name = second ? QStringLiteral("steady_loop_cue_set_%1_second").arg(beats)
                                    : QStringLiteral("steady_loop_cue_set_%1").arg(beats);
        ControlObject::set(ConfigKey(m_sGroup1, name), 1.0);
        ControlObject::set(ConfigKey(m_sGroup1, name), 0.0);
    }
    double status() {
        return ControlObject::get(ConfigKey(m_sGroup1, QStringLiteral("steady_loop_cue_status")));
    }
    CuePointer hotcue(const TrackPointer& pTrack, int index) {
        for (const CuePointer& pCue : pTrack->getCuePoints()) {
            if (pCue->getHotCue() == index) {
                return pCue;
            }
        }
        return CuePointer();
    }
};

TEST_F(SteadyLoopCueTest, CreatesTheLoopAtTheFirstGoodSection) {
    // Rhythm enters at beat 21 and the bar line follows it: the first good section starts there
    const auto pTrack = makeTrack(901, makeWaveform(21, 5, 200));
    for (const int beats : {16, 8, 4}) {
        request(4, beats);
        EXPECT_EQ(1.0, status()) << beats << " beats";
        const CuePointer pCue = hotcue(pTrack, 4);
        ASSERT_TRUE(pCue) << beats << " beats";
        EXPECT_EQ(mixxx::CueType::Loop, pCue->getType());
        EXPECT_NEAR(kFirstBeat + 21 * kBeat, pCue->getPosition().value(), 1.0);
        EXPECT_NEAR(kFirstBeat + (21 + beats) * kBeat, pCue->getEndPosition().value(), 1.0);
        EXPECT_EQ(QStringLiteral("Loop %1").arg(beats), pCue->getLabel());
    }
}

TEST_F(SteadyLoopCueTest, FollowsTheBarLine) {
    const auto pTrack = makeTrack(902, makeWaveform(21, 5, 200));
    // Bar starts on beats 2, 6, 10...: the loop must start on beat 22
    ControlObject::set(ConfigKey(m_sGroup1, QStringLiteral("beats_bar_offset")), 2);
    request(0, 16);
    EXPECT_EQ(1.0, status());
    const CuePointer pCue = hotcue(pTrack, 0);
    ASSERT_TRUE(pCue);
    EXPECT_NEAR(kFirstBeat + 22 * kBeat, pCue->getPosition().value(), 1.0);
}

TEST_F(SteadyLoopCueTest, ReportsWhenThereIsNoSteadyRhythm) {
    const auto pTrack = makeTrack(903, makeWaveform(100000, 5, 200)); // never starts
    request(4, 16);
    EXPECT_EQ(2.0, status());
    EXPECT_FALSE(hotcue(pTrack, 4));
}

TEST_F(SteadyLoopCueTest, ReportsWhenTheWaveformIsNotReady) {
    const auto pTrack = makeTrack(904, ConstWaveformPointer());
    request(4, 16);
    EXPECT_EQ(3.0, status());
    EXPECT_FALSE(hotcue(pTrack, 4));
}

TEST_F(SteadyLoopCueTest, ManualRequestReplacesTheCue) {
    const auto pTrack = makeTrack(905, makeWaveform(21, 5, 200));
    pTrack->createAndAddCue(mixxx::CueType::HotCue, 4,
            mixxx::audio::FramePos(5000.0), mixxx::audio::FramePos());
    request(4, 8);
    EXPECT_EQ(1.0, status());
    const CuePointer pCue = hotcue(pTrack, 4);
    ASSERT_TRUE(pCue);
    EXPECT_EQ(mixxx::CueType::Loop, pCue->getType());
}

TEST_F(SteadyLoopCueTest, AutoModeFillsOnlyAnEmptySlot) {
    config()->setValue(ConfigKey(QStringLiteral("[Controls]"), QStringLiteral("AutoLoopCueSlot")), 5);
    config()->setValue(ConfigKey(QStringLiteral("[Controls]"), QStringLiteral("AutoLoopCueBeats")), 8);
    const auto pTrack = makeTrack(906, makeWaveform(21, 5, 200));
    const CuePointer pAuto = hotcue(pTrack, 4); // slot 5 is index 4
    ASSERT_TRUE(pAuto);
    EXPECT_EQ(mixxx::CueType::Loop, pAuto->getType());
    EXPECT_NEAR(kFirstBeat + 29 * kBeat, pAuto->getEndPosition().value(), 1.0); // 21 + 8
}

TEST_F(SteadyLoopCueTest, AutoModeUsesFourBeatsByDefault) {
    // only the hotcue is chosen: the length must be 4 beats
    config()->setValue(ConfigKey(QStringLiteral("[Controls]"), QStringLiteral("AutoLoopCueSlot")), 5);
    const auto pTrack = makeTrack(913, makeWaveform(21, 5, 200));
    const CuePointer pAuto = hotcue(pTrack, 4);
    ASSERT_TRUE(pAuto);
    EXPECT_NEAR(kFirstBeat + 25 * kBeat, pAuto->getEndPosition().value(), 1.0); // 21 + 4
    EXPECT_EQ(QStringLiteral("Loop 4"), pAuto->getLabel());
}

TEST_F(SteadyLoopCueTest, AutoModeNeverOverwrites) {
    config()->setValue(ConfigKey(QStringLiteral("[Controls]"), QStringLiteral("AutoLoopCueSlot")), 5);
    TrackPointer pTrack = Track::newDummy(QStringLiteral("/tmp/steady_loop_cue_test.mp3"), TrackId(QVariant(907)));
    pTrack->setAudioProperties(mixxx::kEngineChannelOutputCount,
            mixxx::audio::SampleRate(kSampleRate), mixxx::audio::Bitrate(),
            mixxx::Duration::fromSeconds(kSeconds));
    pTrack->trySetBeats(mixxx::Beats::fromConstTempo(mixxx::audio::SampleRate(kSampleRate),
            mixxx::audio::FramePos(kFirstBeat), mixxx::Bpm(kBpm)));
    pTrack->setWaveform(makeWaveform(21, 5, 200));
    pTrack->createAndAddCue(mixxx::CueType::HotCue, 4,
            mixxx::audio::FramePos(5000.0), mixxx::audio::FramePos());
    m_pChannel1->getEngineBuffer()->loadFakeTrack(pTrack, false);
    const CuePointer pCue = hotcue(pTrack, 4);
    ASSERT_TRUE(pCue);
    EXPECT_EQ(mixxx::CueType::HotCue, pCue->getType());
    EXPECT_EQ(5, status());
}

TEST_F(SteadyLoopCueTest, SecondGoodSectionStartsSixteenBeatsLater) {
    const auto pTrack = makeTrack(911, makeWaveform(21, 5, 200));
    request(4, 16);
    ASSERT_EQ(1.0, status());
    const double firstStart = hotcue(pTrack, 4)->getPosition().value();
    request(5, 16, true);
    ASSERT_EQ(1.0, status());
    const CuePointer pSecond = hotcue(pTrack, 5);
    ASSERT_TRUE(pSecond);
    EXPECT_NEAR(firstStart + 16 * kBeat, pSecond->getPosition().value(), 1.0);
    EXPECT_NEAR(firstStart + 32 * kBeat, pSecond->getEndPosition().value(), 1.0);
    EXPECT_EQ(QStringLiteral("Loop 16 (2nd)"), pSecond->getLabel());
}

TEST_F(SteadyLoopCueTest, AutoModeUsesTheSectionOfThePreferences) {
    config()->setValue(ConfigKey(QStringLiteral("[Controls]"), QStringLiteral("AutoLoopCueSlot")), 5);
    config()->setValue(ConfigKey(QStringLiteral("[Controls]"), QStringLiteral("AutoLoopCueSection")), 2);
    const auto pTrack = makeTrack(912, makeWaveform(21, 5, 200));
    const CuePointer pAuto = hotcue(pTrack, 4);
    ASSERT_TRUE(pAuto);
    EXPECT_NEAR(kFirstBeat + 37 * kBeat, pAuto->getPosition().value(), 1.0);
}

TEST_F(SteadyLoopCueTest, ReportsWhenThereIsNoSecondBlock) {
    // 60 s at 128 BPM is about 128 beats: rhythm from beat 100 leaves room for one block only
    const auto pTrack = makeTrack(909, makeWaveform(100, 5, 200));
    request(5, 16, true);
    EXPECT_EQ(2.0, status());
    EXPECT_FALSE(hotcue(pTrack, 5));
}

TEST_F(SteadyLoopCueTest, LoopFollowsTheRealHitsWhenTheyAreOffTheGrid) {
    // Every hit is 20 ms before the beat: the loop must start and end 20 ms earlier
    const auto pTrack = makeTrack(910, makeWaveform(21, 5, 120, -20.0, true));
    request(4, 16);
    ASSERT_EQ(1.0, status());
    const CuePointer pCue = hotcue(pTrack, 4);
    ASSERT_TRUE(pCue);
    const double shiftFrames = -0.020 * kSampleRate;
    EXPECT_NEAR(kFirstBeat + 21 * kBeat + shiftFrames, pCue->getPosition().value(), 0.004 * kSampleRate);
    EXPECT_NEAR(kFirstBeat + 37 * kBeat + shiftFrames, pCue->getEndPosition().value(), 0.004 * kSampleRate);
}
