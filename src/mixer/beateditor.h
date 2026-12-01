#pragma once

#include <QObject>
#include <QString>
#include <functional>
#include <memory>
#include <vector>

#include "mixer/verifiedgrids.h"
#include "track/track_decl.h"

class ControlObject;
class ControlPushButton;
class EffectsManager;

/// What the full screen beat grid editor (res/qml/Nahual/NBeatEditor.qml) needs on top
/// of the grid controls of the engine. Controls of decks 1 and 2:
///
///  - `beatedit_available` is 1: skins show the button of the editor only where it is;
///    pressing `beatedit_open` asks the desktop application to open it;
///  - while `beatedit_drag` is not zero, dragging the waveform of the deck in a skin
///    moves the grid instead of the song;
///  - `beatedit_numbers`: while not zero the waveforms number every beat 1 to 4;
///  - `beatedit_preview`: frames the beat lines are drawn away from where they are,
///    to see a drag before it is applied;
///  - writing a number of frames to `beatedit_shift` moves the whole grid that far
///    (one step for undo) and ends the preview;
///  - `beatedit_save` stores the track and the bar line at once (Android may end the
///    app without the clean shutdown or track change that would otherwise do it);
///  - `beatedit_metronome` switches a click that follows the grid. It uses the second
///    slot of the effect unit of PAD FX (unit 3 for deck 1, unit 4 for deck 2);
///  - writing 1 to `beatedit_verify` records the grid as checked by the user (see
///    VerifiedGrids), -1 takes that back. `beatedit_verified` tells the result, a
///    VerifiedGrids::Status, and `[NdBeatEdit],verified_count` how many there are.
///    Setting `beatedit_numbers` records the grid the track has before any change.
class BeatEditor : public QObject {
    Q_OBJECT
  public:
    static constexpr int kNumDecks = 2;

    BeatEditor(std::shared_ptr<EffectsManager> pEffectsManager,
            std::function<void(const TrackPointer&)> saveTrack,
            const QString& verifiedGridsPath,
            QObject* pParent = nullptr);
    ~BeatEditor() override;

  private:
    struct Deck {
        std::unique_ptr<ControlObject> pAvailable;
        std::unique_ptr<ControlPushButton> pOpen;
        std::unique_ptr<ControlObject> pDrag;
        std::unique_ptr<ControlObject> pNumbers;
        std::unique_ptr<ControlObject> pPreview;
        std::unique_ptr<ControlObject> pShift;
        std::unique_ptr<ControlObject> pSave;
        std::unique_ptr<ControlObject> pMetronome;
        std::unique_ptr<ControlObject> pVerify;
        std::unique_ptr<ControlObject> pVerified;
    };

    void shift(int deckIndex, double frames);
    void save(int deckIndex);
    void setMetronome(int deckIndex, bool on);
    void open(int deckIndex);
    void verify(int deckIndex, bool right);
    /// Brings `beatedit_verified` and the count up to date
    void publishVerified(int deckIndex, bool failed = false);

    std::shared_ptr<EffectsManager> m_pEffectsManager;
    std::function<void(const TrackPointer&)> m_save;
    VerifiedGrids m_verifiedGrids;
    std::unique_ptr<ControlObject> m_pVerifiedCount;
    Deck m_decks[kNumDecks];
};
