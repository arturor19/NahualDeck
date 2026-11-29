#include "effects/padfx.h"

#include <QDataStream>
#include <QTemporaryDir>
#include <cmath>
#include <random>
#include <vector>

#include "test/signalpathtest.h"

// Plays real audio through the engine and the effects, and measures what PAD FX changes.
namespace {

constexpr int kSampleRate = 44100;
// pads are pressed after this many buffers, so that the deck is playing steadily
constexpr int kLeadBuffers = 100;
constexpr int kHoldBuffers = 200;

// Noise plus a bass tone, with a click on every beat at 120 BPM: nothing in it repeats,
// so loops, delays and filters all show.
void writeTestWave(const QString& path) {
    constexpr int kSeconds = 30;
    constexpr int kFrames = kSampleRate * kSeconds;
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
    std::mt19937 random(1234);
    std::uniform_real_distribution<double> noise(-1.0, 1.0);
    for (int i = 0; i < kFrames; ++i) {
        const int sinceBeat = i % (kSampleRate / 2);
        const double click = sinceBeat < 2000 ? noise(random) * (1.0 - sinceBeat / 2000.0) : 0;
        const double value = 0.12 * noise(random) +
                0.2 * std::sin(2 * M_PI * 110.0 * i / kSampleRate) + 0.4 * click;
        const auto sample = static_cast<qint16>(value * 30000);
        out << sample << sample;
    }
}

} // namespace

class PadFxTest : public BaseSignalPathTest {
  protected:
    void SetUp() override {
        BaseSignalPathTest::SetUp();
        m_pEffectsManager->setup();
        // the fixture does not own the manager through a shared pointer
        m_pPadFx = std::make_unique<PadFx>(std::shared_ptr<EffectsManager>(
                m_pEffectsManager.get(), [](EffectsManager*) {}));
        m_wave = m_directory.filePath(QStringLiteral("padfx.wav"));
        writeTestWave(m_wave);
    }

    void TearDown() override {
        m_pPadFx.reset();
        BaseSignalPathTest::TearDown();
    }

    void start(Deck* pDeck, const QString& group) {
        TrackPointer pTrack = Track::newTemporary(m_wave);
        loadTrack(pDeck, pTrack);
        pTrack->trySetBpm(120.0);
        QCoreApplication::processEvents();
        ControlObject::set(ConfigKey(group, "play"), 1.0);
    }

    std::vector<CSAMPLE> record(int buffers) {
        std::vector<CSAMPLE> samples;
        for (int i = 0; i < buffers; ++i) {
            ProcessBuffer();
            const auto main = m_pEngineMixer->getMainBuffer();
            samples.insert(samples.end(), main.begin(), main.begin() + kProcessBufferSize);
            QCoreApplication::processEvents();
            QTest::qSleep(1); // let the reader thread keep up
        }
        return samples;
    }

    static void pad(const QString& group, int number, bool held) {
        ControlObject::set(ConfigKey(group, QStringLiteral("padfx_%1").arg(number)), held);
    }

    static double setting(const QString& item, int number) {
        return ControlObject::get(ConfigKey(
                QStringLiteral("[NdPadFx]"), QStringLiteral("%1_%2").arg(item).arg(number)));
    }

    // as the editor screen does it: through the controls
    static void change(const QString& item, int number, double value) {
        ControlObject::set(ConfigKey(QStringLiteral("[NdPadFx]"),
                                   QStringLiteral("%1_%2").arg(item).arg(number)),
                value);
    }

    static void reset(int number) {
        ControlObject::set(
                ConfigKey(QStringLiteral("[NdPadFx]"), QStringLiteral("reset")), number);
    }

    void createPadFx(UserSettingsPointer pConfig) {
        m_pPadFx.reset(); // the controls must be gone before they are created again
        m_pPadFx = std::make_unique<PadFx>(std::shared_ptr<EffectsManager>(
                                                   m_pEffectsManager.get(),
                                                   [](EffectsManager*) {}),
                pConfig);
    }

    static double slotEnabled(int unit) {
        return ControlObject::get(ConfigKey(
                QStringLiteral("[EffectRack1_EffectUnit%1_Effect1]").arg(unit),
                QStringLiteral("enabled")));
    }

    // how different `a` is from `b` in [from, to) buffers, relative to the level of `b`
    static double difference(const std::vector<CSAMPLE>& a,
            const std::vector<CSAMPLE>& b,
            int from,
            int to) {
        double error = 0;
        double level = 0;
        for (int i = from * kProcessBufferSize; i < to * kProcessBufferSize; ++i) {
            error += (a[i] - b[i]) * (a[i] - b[i]);
            level += b[i] * b[i];
        }
        return level > 0 ? std::sqrt(error / level) : -1;
    }

    // plays from the start; presses and releases `number` (0: none) at fixed moments
    std::vector<CSAMPLE> run(int number, int tailMillis) {
        pad(m_sGroup1, 1, false);
        ControlObject::set(ConfigKey(m_sGroup1, "play"), 0.0);
        ProcessBuffer();
        start(m_pMixerDeck1.get(), m_sGroup1);
        auto samples = record(kLeadBuffers);
        const auto append = [&samples](const std::vector<CSAMPLE>& more) {
            samples.insert(samples.end(), more.begin(), more.end());
        };
        if (number > 0) {
            pad(m_sGroup1, number, true);
        }
        append(record(kHoldBuffers));
        if (number > 0) {
            pad(m_sGroup1, number, false);
        }
        append(record(20)); // right after the release
        if (tailMillis > 0) {
            // Qt may be off by 5% on a long timer
            QTest::qWait(tailMillis + tailMillis / 10 + 200);
        }
        append(record(60)); // later
        return samples;
    }

    QTemporaryDir m_directory;
    QString m_wave;
    std::unique_ptr<PadFx> m_pPadFx;
};

TEST_F(PadFxTest, everyPadChangesTheSoundOnlyWhileItIsUsed) {
    constexpr int kHeld = kLeadBuffers + kHoldBuffers;
    run(0, 0); // warm up
    const auto dry = run(0, 0);
    const auto dryAgain = run(0, 0);
    // the measurement only means something if two plays are alike
    ASSERT_LT(difference(dryAgain, dry, 0, kHeld + 80), 0.01);

    for (int number = 1; number <= PadFx::kNumPads; ++number) {
        const int tail = number == 5 || number == 9 || number == 10 ? 4500
                : number == 6                                       ? 3500
                                                                    : 0;
        const auto wet = run(number, tail);
        const double before = difference(wet, dry, 20, kLeadBuffers);
        const double held = difference(wet, dry, kLeadBuffers + 30, kHeld);
        const double released = difference(wet, dry, kHeld + 4, kHeld + 20);
        const double later = difference(wet, dry, kHeld + 40, kHeld + 80);
        printf("pad %2d  before %.3f  held %.3f  just released %.3f  later %.3f\n",
                number,
                before,
                held,
                released,
                later);
        EXPECT_LT(before, 0.01) << "pad " << number;
        EXPECT_GT(held, 0.10) << "pad " << number << " is not heard";
        EXPECT_LT(later, 0.02) << "pad " << number << " stays on";
        if (tail > 0) {
            EXPECT_GT(released, 0.03) << "pad " << number << " has no tail";
        }
        if (number > 4) {
            EXPECT_EQ(0.0, slotEnabled(3)) << "pad " << number;
        }
    }
}

TEST_F(PadFxTest, aDeckDoesNotTouchTheOtherUnit) {
    start(m_pMixerDeck1.get(), m_sGroup1);
    record(20);
    pad(m_sGroup1, 6, true);
    record(10);
    EXPECT_EQ(1.0, slotEnabled(3));
    EXPECT_EQ(0.0, slotEnabled(4));
    const QString unit3 = QStringLiteral("[EffectRack1_EffectUnit3]");
    EXPECT_EQ(1.0, ControlObject::get(ConfigKey(unit3, "group_[Channel1]_enable")));
    EXPECT_EQ(0.0, ControlObject::get(ConfigKey(unit3, "group_[Channel2]_enable")));
    pad(m_sGroup2, 7, true);
    record(10);
    EXPECT_EQ(1.0, slotEnabled(3));
    EXPECT_EQ(1.0, slotEnabled(4));
    pad(m_sGroup1, 6, false);
    pad(m_sGroup2, 7, false);
}

TEST_F(PadFxTest, theLastPadWinsAndANewTrackReleasesIt) {
    start(m_pMixerDeck1.get(), m_sGroup1);
    record(20);
    pad(m_sGroup1, 7, true);
    pad(m_sGroup1, 8, true);
    record(10);
    pad(m_sGroup1, 7, false); // the older pad: the newer one keeps sounding
    EXPECT_EQ(1.0, slotEnabled(3));
    loadTrack(m_pMixerDeck1.get(), Track::newTemporary(m_wave));
    QCoreApplication::processEvents();
    EXPECT_EQ(0.0, slotEnabled(3));
    EXPECT_EQ(0.0, ControlObject::get(ConfigKey(m_sGroup1, "padfx_8")));
}

TEST_F(PadFxTest, everyOptionOfEveryKindIsHeardAndGoesAway) {
    constexpr int kHeld = kLeadBuffers + kHoldBuffers;
    constexpr int kPad = 5;
    run(0, 0); // warm up
    const auto dry = run(0, 0);

    for (int kind = 1; kind < PadFx::kNumKinds; ++kind) {
        const auto type = static_cast<PadFx::Kind>(kind);
        change("kind", kPad, kind);
        for (int choice = 0; choice < PadFx::numChoices(type); ++choice) {
            change("choice", kPad, choice);
            ASSERT_EQ(choice, setting("choice", kPad));
            // long enough for the longest tail
            const int tail = type == PadFx::Kind::Echo ? 9000
                    : type == PadFx::Kind::Reverb      ? 5000
                                                       : 0;
            const auto wet = run(kPad, tail);
            const double held = difference(wet, dry, kLeadBuffers + 30, kHeld);
            const double later = difference(wet, dry, kHeld + 40, kHeld + 80);
            printf("kind %2d choice %d  held %.3f  later %.3f\n", kind, choice, held, later);
            EXPECT_GT(held, 0.05) << "kind " << kind << " choice " << choice << " is not heard";
            EXPECT_LT(later, 0.02) << "kind " << kind << " choice " << choice << " stays on";
        }
    }

    // an empty pad does nothing
    change("kind", kPad, static_cast<int>(PadFx::Kind::None));
    const auto empty = run(kPad, 0);
    EXPECT_LT(difference(empty, dry, 0, kHeld + 80), 0.01);
}

TEST_F(PadFxTest, changingAPadLetsGoOfItFirst) {
    start(m_pMixerDeck1.get(), m_sGroup1);
    record(40);
    const ConfigKey roll(m_sGroup1, "beatlooproll_0.0625_activate");
    const ConfigKey looping(m_sGroup1, "loop_enabled");
    pad(m_sGroup1, 1, true);
    record(10);
    ASSERT_EQ(1.0, ControlObject::get(looping));
    change("kind", 1, static_cast<int>(PadFx::Kind::Flanger));
    record(10);
    EXPECT_EQ(0.0, ControlObject::get(looping));
    EXPECT_EQ(0.0, ControlObject::get(roll));
    EXPECT_EQ(0.0, ControlObject::get(ConfigKey(m_sGroup1, "padfx_1")));

    pad(m_sGroup1, 7, true);
    record(10);
    ASSERT_EQ(1.0, slotEnabled(3));
    change("choice", 7, 0);
    EXPECT_EQ(0.0, slotEnabled(3));
    EXPECT_EQ(0.0, ControlObject::get(ConfigKey(m_sGroup1, "padfx_7")));
}

TEST_F(PadFxTest, assignmentsAreSavedRestoredAndReset) {
    createPadFx(config());
    EXPECT_EQ(static_cast<int>(PadFx::Kind::Roll), setting("kind", 1));
    EXPECT_EQ(static_cast<int>(PadFx::Kind::Echo), setting("kind", 5));

    // a new kind starts with its own values
    change("kind", 1, static_cast<int>(PadFx::Kind::Pitch));
    EXPECT_EQ(3, setting("choice", 1));
    change("choice", 1, 5);
    change("intensity", 5, 0.35);
    change("kind", 16, static_cast<int>(PadFx::Kind::None));
    // out of range
    change("choice", 7, 99);
    change("intensity", 7, 0.0);
    EXPECT_EQ(PadFx::numChoices(PadFx::Kind::Flanger) - 1, setting("choice", 7));
    EXPECT_DOUBLE_EQ(PadFx::kMinIntensity, setting("intensity", 7));

    // written to disk at once
    const UserSettings onDisk(
            getTestDataDir().filePath(QStringLiteral("test.cfg")));
    EXPECT_EQ(QStringLiteral("pitch;5;1"),
            onDisk.getValueString(ConfigKey("[NdPadFx]", "pad_1")));

    createPadFx(config());
    EXPECT_EQ(static_cast<int>(PadFx::Kind::Pitch), setting("kind", 1));
    EXPECT_EQ(5, setting("choice", 1));
    EXPECT_DOUBLE_EQ(0.35, setting("intensity", 5));
    EXPECT_EQ(static_cast<int>(PadFx::Kind::None), setting("kind", 16));
    EXPECT_EQ(static_cast<int>(PadFx::Kind::Reverb), setting("kind", 6));

    reset(1);
    EXPECT_EQ(static_cast<int>(PadFx::Kind::Roll), setting("kind", 1));
    EXPECT_EQ(1, setting("choice", 1));
    EXPECT_DOUBLE_EQ(0.35, setting("intensity", 5));
    reset(-1);
    EXPECT_DOUBLE_EQ(0.8, setting("intensity", 5));
    EXPECT_EQ(static_cast<int>(PadFx::Kind::Pitch), setting("kind", 16));
    // the same request twice is obeyed twice
    change("kind", 16, static_cast<int>(PadFx::Kind::None));
    reset(-1);
    EXPECT_EQ(static_cast<int>(PadFx::Kind::Pitch), setting("kind", 16));
}
