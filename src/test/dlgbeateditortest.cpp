#include "widget/dlgbeateditor.h"

#include <QCheckBox>
#include <QLabel>
#include <QPushButton>
#include <QTemporaryDir>

#include "mixer/beateditor.h"
#include "test/signalpathtest.h"
#include "track/beats.h"

// The window of the desktop application, used as the user does: by its buttons.
class DlgBeatEditorTest : public BaseSignalPathTest {
  protected:
    void SetUp() override {
        BaseSignalPathTest::SetUp();
        m_pEffectsManager->setup();
        m_pBeatEditor = std::make_unique<BeatEditor>(
                std::shared_ptr<EffectsManager>(
                        m_pEffectsManager.get(), [](EffectsManager*) {}),
                [this](const TrackPointer&) { ++m_saves; },
                m_directory.filePath(QStringLiteral("verified.json")));
        m_pTrack = Track::newTemporary(getTestDir().filePath(QStringLiteral("sine-30.wav")));
        loadTrack(m_pMixerDeck1.get(), m_pTrack);
        m_pTrack->trySetBeats(mixxx::Beats::fromConstTempo(m_pTrack->getSampleRate(),
                mixxx::audio::FramePos(1000),
                mixxx::Bpm(120)));
        QCoreApplication::processEvents();
        config()->setValue(ConfigKey("[Config]", "Locale"), QStringLiteral("es_MX"));
    }

    void TearDown() override {
        m_pDialog.reset();
        m_pBeatEditor.reset();
        BaseSignalPathTest::TearDown();
    }

    void open() {
        m_pDialog = std::make_unique<DlgBeatEditor>(m_sGroup1, config());
        m_pDialog->show();
        settle();
    }

    void settle() {
        ProcessBuffer();
        QCoreApplication::processEvents();
    }

    QPushButton* button(const char* name) {
        auto* pButton = m_pDialog->findChild<QPushButton*>(QString::fromLatin1(name));
        EXPECT_TRUE(pButton) << name;
        return pButton;
    }

    void click(const char* name) {
        button(name)->setDown(true);
        emit button(name)->pressed();
        button(name)->setDown(false);
        emit button(name)->released();
        emit button(name)->clicked();
        settle();
    }

    double get(const QString& item) {
        return ControlObject::get(ConfigKey(m_sGroup1, item));
    }

    // how far the beat nearest to frame 1000 is from it
    double gridOffset() {
        return m_pTrack->getBeats()->findClosestBeat(mixxx::audio::FramePos(1000)).value() -
                1000;
    }

    QTemporaryDir m_directory;
    TrackPointer m_pTrack;
    int m_saves{0};
    std::unique_ptr<BeatEditor> m_pBeatEditor;
    std::unique_ptr<DlgBeatEditor> m_pDialog;
};

TEST_F(DlgBeatEditorTest, whileOpenItShowsTheNumbersAndPutsThingsBack) {
    const double zoom = get("waveform_zoom");
    EXPECT_EQ(1, get("beatedit_available"));
    open();
    EXPECT_EQ(1, get("beatedit_numbers"));
    EXPECT_EQ(1, get("beatedit_drag"));
    EXPECT_TRUE(m_pDialog->findChild<QCheckBox*>("drag")->isChecked());
    m_pDialog->findChild<QCheckBox*>("drag")->setChecked(false);
    EXPECT_EQ(0, get("beatedit_drag"));

    click("zoom_in");
    EXPECT_NE(zoom, get("waveform_zoom"));
    click("metronome");
    EXPECT_TRUE(button("metronome")->isChecked());
    EXPECT_TRUE(m_pDialog->findChild<QLabel*>("warning")->isVisible());

    m_pDialog->reject();
    settle();
    EXPECT_EQ(0, get("beatedit_numbers"));
    EXPECT_EQ(0, get("beatedit_drag"));
    EXPECT_EQ(zoom, get("waveform_zoom"));
    EXPECT_EQ(0.0,
            ControlObject::get(
                    ConfigKey("[EffectRack1_EffectUnit3_Effect2]", "enabled")));
    EXPECT_GE(m_saves, 1);
}

TEST_F(DlgBeatEditorTest, itsButtonsWorkOnTheGridAndVerifyWithTwoClicks) {
    open();
    const QString bpm = m_pDialog->findChild<QLabel*>("bpm")->text();
    EXPECT_TRUE(bpm.contains(QStringLiteral(">120.00<"))) << bpm.toStdString();
    EXPECT_TRUE(bpm.contains(QStringLiteral("BPM")));
    QTest::qWait(900); // changes closer than 800 ms are one step for undo
    click("half_forward");
    EXPECT_NEAR(11025, std::abs(gridOffset()), 2);
    ASSERT_TRUE(button("undo")->isEnabled());
    click("undo");
    EXPECT_NEAR(0, gridOffset(), 2);

    const QString before = button("verify")->text();
    EXPECT_TRUE(before.contains(QStringLiteral("(0)"))) << before.toStdString();
    click("verify"); // only asks
    EXPECT_EQ(0, get("beatedit_verified"));
    EXPECT_NE(before, button("verify")->text());
    click("verify");
    EXPECT_EQ(1, get("beatedit_verified"));
    EXPECT_TRUE(button("verify")->text().contains(QStringLiteral("(1)")));

    // a locked grid cannot be moved until it is unlocked
    EXPECT_FALSE(button("lock")->isVisible());
    m_pTrack->setBpmLocked(true);
    settle();
    EXPECT_FALSE(button("half_forward")->isEnabled());
    ASSERT_TRUE(button("lock")->isVisible());
    click("lock");
    EXPECT_FALSE(m_pTrack->isBpmLocked());
    EXPECT_TRUE(button("half_forward")->isEnabled());
}

TEST_F(DlgBeatEditorTest, itClosesWhenAnotherTrackIsLoaded) {
    open();
    ASSERT_TRUE(m_pDialog->isVisible());
    loadTrack(m_pMixerDeck1.get(),
            Track::newTemporary(getTestDir().filePath(QStringLiteral("sine-30.wav"))));
    settle();
    EXPECT_FALSE(m_pDialog->isVisible());
    EXPECT_EQ(0, get("beatedit_numbers"));
}

TEST_F(DlgBeatEditorTest, itIsInEnglishUnlessSpanishIsChosen) {
    config()->setValue(ConfigKey("[Config]", "Locale"), QString());
    open();
    EXPECT_EQ(QStringLiteral("Metronome"), button("metronome")->text());
    EXPECT_EQ(QStringLiteral("Mark verified (0)"), button("verify")->text());
    EXPECT_TRUE(m_pDialog->windowTitle().startsWith(QStringLiteral("Beat grid · Deck 1")));
    const QString shot = qEnvironmentVariable("ND_DIALOG_SHOT");
    if (!shot.isEmpty()) {
        m_pDialog->adjustSize();
        m_pDialog->grab().save(shot);
    }
}

