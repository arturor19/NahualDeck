#include <gtest/gtest.h>

#include "control/controlobject.h"
#include "engine/enginebuffer.h"
#include "test/mockedenginebackendtest.h"
#include "track/beats.h"
#include "track/track.h"

class BarPersistenceTest : public MockedEngineBackendTest {
  protected:
    TrackPointer makeTrack(int id, double firstBeat) {
        TrackPointer pTrack = Track::newDummy(QStringLiteral("/tmp/bar_persistence_test.mp3"), TrackId(QVariant(id)));
        pTrack->setAudioProperties(mixxx::kEngineChannelOutputCount,
                mixxx::audio::SampleRate(44100),
                mixxx::audio::Bitrate(),
                mixxx::Duration::fromSeconds(60));
        pTrack->trySetBeats(mixxx::Beats::fromConstTempo(
                mixxx::audio::SampleRate(44100),
                mixxx::audio::FramePos(firstBeat),
                mixxx::Bpm(128.0)));
        return pTrack;
    }
    void load(const TrackPointer& pTrack) {
        m_pChannel1->getEngineBuffer()->loadFakeTrack(pTrack, false);
    }
    double barOffset() {
        return ControlObject::get(ConfigKey(m_sGroup1, QStringLiteral("beats_bar_offset")));
    }
    void press(const QString& name) {
        ControlObject::set(ConfigKey(m_sGroup1, name), 1.0);
        ControlObject::set(ConfigKey(m_sGroup1, name), 0.0);
    }
};

TEST_F(BarPersistenceTest, ShiftedBarIsRestoredOnReload) {
    const auto pTrack = makeTrack(777, 1000.0);
    load(pTrack);
    EXPECT_EQ(0.0, barOffset());
    press(QStringLiteral("beats_bar_shift_later"));
    press(QStringLiteral("beats_bar_shift_later"));
    EXPECT_EQ(2.0, barOffset());
    EXPECT_FALSE(config()->getValue(ConfigKey(QStringLiteral("[BarOffset]"), QStringLiteral("777")), QString()).isEmpty());

    // Load another track, then the first one again
    load(makeTrack(778, 1000.0));
    EXPECT_EQ(0.0, barOffset());
    load(pTrack);
    EXPECT_EQ(2.0, barOffset());
}

TEST_F(BarPersistenceTest, SetHereIsRestoredOnReload) {
    const auto pTrack = makeTrack(779, 1000.0);
    load(pTrack);
    // The play position is at the start, beat 0 is the closest one
    press(QStringLiteral("beats_bar_shift_earlier"));
    EXPECT_EQ(3.0, barOffset());
    load(makeTrack(780, 1000.0));
    load(pTrack);
    EXPECT_EQ(3.0, barOffset());
}

TEST_F(BarPersistenceTest, SurvivesSmallGridShift) {
    const auto pTrack = makeTrack(781, 1000.0);
    load(pTrack);
    press(QStringLiteral("beats_bar_shift_later"));
    EXPECT_EQ(1.0, barOffset());
    // The grid moves a few milliseconds (for instance after a re-analysis)
    pTrack->trySetBeats(mixxx::Beats::fromConstTempo(mixxx::audio::SampleRate(44100),
            mixxx::audio::FramePos(1000.0 + 441.0),
            mixxx::Bpm(128.0)));
    load(makeTrack(782, 1000.0));
    load(pTrack);
    EXPECT_EQ(1.0, barOffset());
}

TEST_F(BarPersistenceTest, HalfBeatGridShiftKeepsTheSameBeat) {
    const auto pTrack = makeTrack(783, 1000.0);
    load(pTrack);
    press(QStringLiteral("beats_bar_shift_later"));
    press(QStringLiteral("beats_bar_shift_later"));
    EXPECT_EQ(2.0, barOffset());
    // The analysis moves the grid by half a beat
    const double beat = 60.0 * 44100 / 128.0;
    pTrack->trySetBeats(mixxx::Beats::fromConstTempo(mixxx::audio::SampleRate(44100),
            mixxx::audio::FramePos(1000.0 - beat / 2.0),
            mixxx::Bpm(128.0)));
    load(makeTrack(784, 1000.0));
    load(pTrack);
    EXPECT_EQ(2.0, barOffset());
}

TEST_F(BarPersistenceTest, LargeGridShiftKeepsTheSameBeat) {
    const auto pTrack = makeTrack(785, 1000.0);
    load(pTrack);
    press(QStringLiteral("beats_bar_shift_later"));
    EXPECT_EQ(1.0, barOffset());
    const double beat = 60.0 * 44100 / 128.0;
    for (const double shift : {0.3 * beat, -0.3 * beat, 0.49 * beat, -0.49 * beat}) {
        pTrack->trySetBeats(mixxx::Beats::fromConstTempo(mixxx::audio::SampleRate(44100),
                mixxx::audio::FramePos(1000.0 + shift),
                mixxx::Bpm(128.0)));
        load(makeTrack(786, 1000.0));
        load(pTrack);
        EXPECT_EQ(1.0, barOffset()) << "shift " << shift / beat << " beats";
    }
}

TEST_F(BarPersistenceTest, WholeBeatGridShiftKeepsTheSamePositionInTheAudio) {
    const auto pTrack = makeTrack(788, 1000.0);
    load(pTrack);
    press(QStringLiteral("beats_bar_shift_later"));
    EXPECT_EQ(1.0, barOffset());
    // The first beat moves 3 beats later: the same sound now has another index
    const double beat = 60.0 * 44100 / 128.0;
    pTrack->trySetBeats(mixxx::Beats::fromConstTempo(mixxx::audio::SampleRate(44100),
            mixxx::audio::FramePos(1000.0 + 3.0 * beat),
            mixxx::Bpm(128.0)));
    load(makeTrack(789, 1000.0));
    load(pTrack);
    EXPECT_EQ(2.0, barOffset());
}

TEST_F(BarPersistenceTest, OldFormatStillRestores) {
    const auto pTrack = makeTrack(787, 1000.0);
    const double beat = 60.0 * 44100 / 128.0;
    // position of beat 2 (offset 2), saved by an older version without grid information
    config()->setValue(ConfigKey(QStringLiteral("[BarOffset]"), QStringLiteral("787")),
            QString::number(1000.0 + 2 * beat, 'f', 1));
    load(pTrack);
    EXPECT_EQ(2.0, barOffset());
}
