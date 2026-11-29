#include "mixer/beateditor.h"

#include <QDataStream>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <cmath>

#include "test/signalpathtest.h"
#include "track/beats.h"

namespace {

constexpr int kSampleRate = 44100;

// a silent track: whatever is heard comes from the metronome
void writeSilence(const QString& path) {
    constexpr int kFrames = kSampleRate * 30;
    QFile file(path);
    ASSERT_TRUE(file.open(QIODevice::WriteOnly));
    QDataStream out(&file);
    out.setByteOrder(QDataStream::LittleEndian);
    const quint32 dataBytes = kFrames * 4;
    out.writeRawData("RIFF", 4);
    out << quint32(36 + dataBytes);
    out.writeRawData("WAVEfmt ", 8);
    out << quint32(16) << quint16(1) << quint16(2) << quint32(kSampleRate)
        << quint32(kSampleRate * 4) << quint16(4) << quint16(16);
    out.writeRawData("data", 4);
    out << dataBytes;
    file.write(QByteArray(dataBytes, '\0'));
}

} // namespace

class BeatEditorTest : public BaseSignalPathTest {
  protected:
    void SetUp() override {
        BaseSignalPathTest::SetUp();
        m_pEffectsManager->setup();
        m_pBeatEditor = std::make_unique<BeatEditor>(
                // the fixture does not own the manager through a shared pointer
                std::shared_ptr<EffectsManager>(
                        m_pEffectsManager.get(), [](EffectsManager*) {}),
                [this](const TrackPointer& pTrack) { m_saved.push_back(pTrack); },
                verifiedPath());
        const QString path = m_directory.filePath(QStringLiteral("silence.wav"));
        writeSilence(path);
        m_pTrack = Track::newTemporary(path);
        loadTrack(m_pMixerDeck1.get(), m_pTrack);
        m_pTrack->trySetBeats(mixxx::Beats::fromConstTempo(
                mixxx::audio::SampleRate(kSampleRate),
                mixxx::audio::FramePos(1000),
                mixxx::Bpm(120)));
        QCoreApplication::processEvents();
    }

    void TearDown() override {
        m_pBeatEditor.reset();
        BaseSignalPathTest::TearDown();
    }

    QString verifiedPath() const {
        return m_directory.filePath(QStringLiteral("grids/verified.json"));
    }

    // as the app does when it starts again
    void restartBeatEditor() {
        m_pBeatEditor.reset();
        m_pBeatEditor = std::make_unique<BeatEditor>(
                std::shared_ptr<EffectsManager>(
                        m_pEffectsManager.get(), [](EffectsManager*) {}),
                [this](const TrackPointer& pTrack) { m_saved.push_back(pTrack); },
                verifiedPath());
    }

    QByteArray verifiedFile() const {
        QFile file(verifiedPath());
        return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
    }

    QJsonObject verifiedEntry() const {
        const QJsonArray tracks = QJsonDocument::fromJson(verifiedFile())
                                          .object()
                                          .value(QStringLiteral("tracks"))
                                          .toArray();
        EXPECT_EQ(1, tracks.size());
        return tracks.isEmpty() ? QJsonObject() : tracks[0].toObject();
    }

    static double verifiedCount() {
        return ControlObject::get(ConfigKey("[NdBeatEdit]", "verified_count"));
    }

    QString currentBeats() const {
        return QString::fromLatin1(m_pTrack->getBeats()->toByteArray().toBase64());
    }

    void set(const QString& item, double value) {
        ControlObject::set(ConfigKey(m_sGroup1, item), value);
        QCoreApplication::processEvents();
    }

    double get(const QString& item) {
        return ControlObject::get(ConfigKey(m_sGroup1, item));
    }

    // distance from frame 1000 to the nearest beat
    double gridOffset() {
        const auto pBeats = m_pTrack->getBeats();
        return pBeats->findClosestBeat(mixxx::audio::FramePos(1000)).value() - 1000;
    }

    // the loudest sample of the main output during the last call of level()
    double m_peak{0};

    // loudness of the main output over about one and a half seconds
    double level() {
        double sum = 0;
        m_peak = 0;
        constexpr int kBuffers = 250;
        for (int i = 0; i < kBuffers; ++i) {
            ProcessBuffer();
            const auto main = m_pEngineMixer->getMainBuffer();
            for (std::size_t s = 0; s < kProcessBufferSize; ++s) {
                sum += main[s] * main[s];
                m_peak = std::max(m_peak, std::fabs(static_cast<double>(main[s])));
            }
            QCoreApplication::processEvents();
        }
        return std::sqrt(sum / (kBuffers * kProcessBufferSize));
    }

    QTemporaryDir m_directory;
    TrackPointer m_pTrack;
    std::vector<TrackPointer> m_saved;
    std::unique_ptr<BeatEditor> m_pBeatEditor;
};

TEST_F(BeatEditorTest, shiftMovesTheWholeGridAndCanBeUndone) {
    ASSERT_NEAR(0, gridOffset(), 1);
    // changes less than 800 ms apart are one step for undo
    QTest::qWait(900);
    set("beatedit_preview", 300);
    EXPECT_EQ(300, get("beatedit_preview"));
    // looking does not change anything
    EXPECT_NEAR(0, gridOffset(), 1);

    set("beatedit_shift", 300);
    EXPECT_NEAR(300, gridOffset(), 1);
    EXPECT_EQ(0, get("beatedit_preview"));
    EXPECT_NEAR(120, m_pTrack->getBeats()->getBpmAroundPosition(
                                mixxx::audio::FramePos(100000), 4).value(), 0.001);

    set("beats_undo_adjustment", 1);
    set("beats_undo_adjustment", 0);
    ProcessBuffer();
    EXPECT_NEAR(0, gridOffset(), 1);

    // the same distance twice moves twice
    QTest::qWait(900);
    set("beatedit_shift", -200);
    set("beatedit_shift", -200);
    EXPECT_NEAR(-400, gridOffset(), 1);
}

TEST_F(BeatEditorTest, aLockedGridStaysWhereItIs) {
    m_pTrack->setBpmLocked(true);
    set("beatedit_shift", 300);
    EXPECT_NEAR(0, gridOffset(), 1);
    EXPECT_EQ(0, get("beatedit_preview"));
}

TEST_F(BeatEditorTest, saveStoresTheLoadedTrack) {
    set("beatedit_save", 1);
    set("beatedit_save", 0);
    set("beatedit_save", 1);
    ASSERT_EQ(2u, m_saved.size());
    EXPECT_EQ(m_pTrack, m_saved[0]);
}

TEST_F(BeatEditorTest, theMetronomeClicksOnlyWhileItIsOn) {
    set("play", 1);
    const double silent = level();
    EXPECT_LT(silent, 1e-5);

    set("beatedit_metronome", 1);
    const double playing = level();
    const double clickPeak = m_peak;
    // reported, to tell the user where the click can be heard
    set("volume", 0);
    level(); // let the fader ramp
    const double faderDown = level();
    set("volume", 1);
    set("play", 0);
    level(); // let it stop
    const double paused = level();
    printf("metronome on the main output: peak %.3f, playing %.5f, fader down %.5f, "
           "paused %.5f\n",
            clickPeak,
            playing,
            faderDown,
            paused);
    // loud enough to be heard over music: no more than 8 dB below full scale
    EXPECT_GT(clickPeak, 0.4);
    EXPECT_LT(clickPeak, 1.0);
    // the fader does not hold the click back (the editor warns about it)
    EXPECT_NEAR(faderDown, playing, 0.2 * playing);
    EXPECT_LT(paused, 1e-5);

    set("play", 1);
    set("beatedit_metronome", 0);
    level();
    EXPECT_LT(level(), 1e-5);

    set("beatedit_metronome", 1);
    level();
    EXPECT_GT(m_peak, 0.4);
}

TEST_F(BeatEditorTest, aGridChangedAndVerifiedKeepsWhatItWasBefore) {
    const QString original = currentBeats();
    set("beatedit_numbers", 1); // the editor opens
    EXPECT_EQ(0, get("beatedit_verified"));
    EXPECT_TRUE(verifiedEntry().value("verified").isNull());
    EXPECT_EQ(original, verifiedEntry().value("reference").toObject().value("beats").toString());

    set("beatedit_shift", 300);
    set("beatedit_verify", 1);
    EXPECT_EQ(1, get("beatedit_verified"));
    EXPECT_EQ(1, verifiedCount());
    const QJsonObject entry = verifiedEntry();
    EXPECT_EQ(original, entry.value("reference").toObject().value("beats").toString());
    EXPECT_EQ(currentBeats(), entry.value("verified").toObject().value("beats").toString());
    EXPECT_TRUE(entry.value("changed").toBool());
    EXPECT_NEAR(120, entry.value("verified").toObject().value("bpm").toDouble(), 0.001);
    EXPECT_NEAR(1300.0 / 44.1,
            entry.value("verified").toObject().value("first_marker_ms").toDouble(),
            0.1);
    EXPECT_EQ(QStringLiteral("silence.wav"), entry.value("file").toString());

    // moved again after verifying
    set("beatedit_shift", 100);
    set("beatedit_save", 1);
    EXPECT_EQ(2, get("beatedit_verified"));
    set("beatedit_verify", 1);
    EXPECT_EQ(1, get("beatedit_verified"));
    EXPECT_EQ(1, verifiedCount());

    // another bar line is another grid
    set("beats_bar_shift_later", 1);
    set("beats_bar_shift_later", 0);
    ProcessBuffer();
    set("beatedit_save", 0);
    set("beatedit_save", 1);
    EXPECT_EQ(2, get("beatedit_verified"));

    // after a restart the first grid is still the reference
    restartBeatEditor();
    EXPECT_EQ(1, verifiedCount());
    set("beatedit_numbers", 1);
    EXPECT_EQ(original, verifiedEntry().value("reference").toObject().value("beats").toString());

    set("beatedit_verify", -1);
    EXPECT_EQ(0, get("beatedit_verified"));
    EXPECT_EQ(0, verifiedCount());
    EXPECT_EQ(original, verifiedEntry().value("reference").toObject().value("beats").toString());
}

TEST_F(BeatEditorTest, aGridVerifiedAsItWasAlsoCounts) {
    set("beatedit_numbers", 1);
    set("beatedit_verify", 1);
    EXPECT_EQ(1, verifiedCount());
    EXPECT_FALSE(verifiedEntry().value("changed").toBool());
    // the same request twice changes nothing
    set("beatedit_verify", 1);
    EXPECT_EQ(1, verifiedCount());
}

TEST_F(BeatEditorTest, aFileThatCannotBeUnderstoodIsLeftAlone) {
    QDir().mkpath(m_directory.filePath(QStringLiteral("grids")));
    {
        QFile file(verifiedPath());
        ASSERT_TRUE(file.open(QIODevice::WriteOnly));
        file.write("{ half a fi");
    }
    set("beatedit_numbers", 1);
    EXPECT_EQ(-1, get("beatedit_verified"));
    set("beatedit_verify", 1);
    EXPECT_EQ(-1, get("beatedit_verified"));
    set("beatedit_verify", -1);
    EXPECT_EQ(QByteArray("{ half a fi"), verifiedFile());
}
