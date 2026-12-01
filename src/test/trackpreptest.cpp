#include "library/prep/trackprep.h"

#include <gtest/gtest.h>

#include <QJsonDocument>
#include <QJsonObject>

#include "control/controlobject.h"
#include "engine/enginebuffer.h"
#include "test/mockedenginebackendtest.h"
#include "track/beats.h"
#include "track/cue.h"
#include "track/track.h"

using mixxx::CueType;
using mixxx::TrackPrep;
using mixxx::audio::FramePos;

class TrackPrepTest : public MockedEngineBackendTest {
  protected:
    static TrackPointer makeTrack(int id, int sampleRate = 44100, int seconds = 200) {
        TrackPointer pTrack = Track::newDummy(
                QStringLiteral("/tmp/prep/Artist - Song %1.mp3").arg(id),
                TrackId(QVariant(id)));
        pTrack->setAudioProperties(mixxx::kEngineChannelOutputCount,
                mixxx::audio::SampleRate(sampleRate),
                mixxx::audio::Bitrate(),
                mixxx::Duration::fromSeconds(seconds));
        pTrack->trySetBeats(mixxx::Beats::fromConstTempo(
                mixxx::audio::SampleRate(sampleRate),
                FramePos(1000),
                mixxx::Bpm(120)));
        return pTrack;
    }

    // what the user prepared by hand
    static TrackPointer makePreparedTrack() {
        TrackPointer pTrack = makeTrack(901);
        pTrack->trySetBeats(mixxx::Beats::fromConstTempo(
                mixxx::audio::SampleRate(44100), FramePos(12345.5), mixxx::Bpm(127.97)));
        pTrack->setMainCuePosition(FramePos(12345.5));
        const auto pHot = pTrack->createAndAddCue(CueType::HotCue,
                2,
                FramePos(88200.25),
                mixxx::audio::kInvalidFramePos,
                mixxx::RgbColor(0x12AB34));
        pHot->setLabel(QStringLiteral("Subida ñ"));
        pTrack->createAndAddCue(CueType::Loop,
                0,
                FramePos(441000),
                FramePos(529200),
                mixxx::RgbColor(0xFF0000));
        // an intro with only its end
        pTrack->createAndAddCue(CueType::Intro,
                Cue::kNoHotCue,
                mixxx::audio::kInvalidFramePos,
                FramePos(705600),
                mixxx::RgbColor(0x0000FF));
        pTrack->setBpmLocked(true);
        return pTrack;
    }

    double barOffsetOf(const TrackPointer& pTrack) {
        m_pChannel1->getEngineBuffer()->loadFakeTrack(pTrack, false);
        return ControlObject::get(ConfigKey(m_sGroup1, QStringLiteral("beats_bar_offset")));
    }

    static ConfigKey barKey(int id) {
        return ConfigKey(QStringLiteral("[BarOffset]"), QString::number(id));
    }
};

TEST_F(TrackPrepTest, thePreparationSurvivesTheTripToAnotherTrack) {
    const TrackPointer pSource = makePreparedTrack();
    const auto prep = TrackPrep::fromTrack(pSource, QString());
    ASSERT_TRUE(prep);
    EXPECT_EQ(QStringLiteral("Artist - Song 901.mp3"), prep->file);
    EXPECT_EQ(3, prep->cues.size());

    const auto parsed =
            mixxx::parsePreparations(mixxx::serializePreparations({*prep}));
    ASSERT_TRUE(parsed);
    ASSERT_EQ(1, parsed->size());

    // the destination has its own automatic grid, a cue and a locked tempo
    const TrackPointer pTarget = makeTrack(902);
    pTarget->createAndAddCue(CueType::HotCue,
            5,
            FramePos(100),
            mixxx::audio::kInvalidFramePos);
    pTarget->setBpmLocked(true);
    EXPECT_FALSE(TrackPrep::fromTrack(pTarget, QString())->samePreparation(*prep));

    EXPECT_EQ(QString(), parsed->first().applyTo(pTarget));
    const auto result = TrackPrep::fromTrack(pTarget, QString());
    EXPECT_TRUE(result->samePreparation(*prep));
    EXPECT_EQ(pSource->getBeats()->toByteArray(), pTarget->getBeats()->toByteArray());
    EXPECT_EQ(FramePos(12345.5), pTarget->getMainCuePosition());
    EXPECT_TRUE(pTarget->isBpmLocked());
    EXPECT_FALSE(pTarget->findHotcueByIndex(5));
    ASSERT_TRUE(pTarget->findHotcueByIndex(2));
    EXPECT_EQ(QStringLiteral("Subida ñ"), pTarget->findHotcueByIndex(2)->getLabel());

    // applying it twice changes nothing
    EXPECT_EQ(QString(), prep->applyTo(pTarget));
    EXPECT_TRUE(TrackPrep::fromTrack(pTarget, QString())->samePreparation(*prep));
}

TEST_F(TrackPrepTest, theBarLineArrivesOnTheSameBeat) {
    // the user moves the 1 two beats on the first deck
    const TrackPointer pSource = makeTrack(903);
    barOffsetOf(pSource);
    for (int i = 0; i < 2; ++i) {
        ControlObject::set(ConfigKey(m_sGroup1, "beats_bar_shift_later"), 1);
        ControlObject::set(ConfigKey(m_sGroup1, "beats_bar_shift_later"), 0);
    }
    const QString barLine = config()->getValue(barKey(903), QString());
    ASSERT_FALSE(barLine.isEmpty());
    const auto prep = TrackPrep::fromTrack(pSource, barLine);

    const TrackPointer pTarget = makeTrack(904);
    EXPECT_EQ(QString(), prep->applyTo(pTarget));
    config()->setValue(barKey(904), prep->barLine);
    EXPECT_EQ(2, barOffsetOf(pTarget));
}

TEST_F(TrackPrepTest, anotherFileOrADamagedGridChangesNothing) {
    const auto prep = TrackPrep::fromTrack(makePreparedTrack(), QString());
    for (const TrackPointer& pTarget :
            {makeTrack(905, 48000), makeTrack(906, 44100, 150)}) {
        const auto before = TrackPrep::fromTrack(pTarget, QString());
        EXPECT_NE(QString(), prep->applyTo(pTarget));
        EXPECT_TRUE(TrackPrep::fromTrack(pTarget, QString())->samePreparation(*before));
    }

    TrackPrep damaged = *prep;
    damaged.beatsVersion = QStringLiteral("not a grid");
    const TrackPointer pTarget = makeTrack(907);
    const auto before = TrackPrep::fromTrack(pTarget, QString());
    EXPECT_NE(QString(), damaged.applyTo(pTarget));
    EXPECT_TRUE(TrackPrep::fromTrack(pTarget, QString())->samePreparation(*before));
}

TEST_F(TrackPrepTest, aFileThatCannotBeTrustedIsRefused) {
    const auto prep = TrackPrep::fromTrack(makePreparedTrack(), QString());
    // pointing outside the folder of the export
    for (const char* name : {"../secret.mp3", "/etc/passwd", "a\\b.mp3", "..", ""}) {
        QJsonObject json = prep->toJson();
        json.insert("file", QString::fromLatin1(name));
        EXPECT_FALSE(TrackPrep::fromJson(json)) << name;
    }
    QJsonObject json = prep->toJson();
    json.insert("beats", QStringLiteral("***"));
    EXPECT_FALSE(TrackPrep::fromJson(json));
    json = prep->toJson();
    json.insert("cues", QStringLiteral("none"));
    EXPECT_FALSE(TrackPrep::fromJson(json));

    QByteArray data = mixxx::serializePreparations({*prep});
    EXPECT_TRUE(mixxx::parsePreparations(data));
    EXPECT_FALSE(mixxx::parsePreparations(data.left(data.size() / 2)));
    QJsonObject root = QJsonDocument::fromJson(data).object();
    root.insert("version", 2); // from a newer version
    EXPECT_FALSE(mixxx::parsePreparations(QJsonDocument(root).toJson()));
    EXPECT_FALSE(mixxx::parsePreparations("{}"));
}
