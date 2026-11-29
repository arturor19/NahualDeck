#pragma once

#include <QObject>
#include <QString>
#include <QTimer>
#include <memory>
#include <vector>

#include "effects/defs.h"
#include "preferences/usersettings.h"

class ControlObject;
class ControlPushButton;
class EffectsManager;

/// PAD FX: sixteen momentary pads per deck, `[ChannelN],padfx_1` to `padfx_16`, so the
/// touch screen and a controller share one implementation. A pad sounds while its
/// control is not zero. 1-8 are PAD FX 1, 9-16 are PAD FX 2.
///
/// What each pad does can be changed, and is the same on both decks. By default the
/// first four are loop rolls and the others are effects. For pad n:
///  - `[NdPadFx],kind_n` is a Kind. Writing it also sets the two below to the values
///    that kind starts with.
///  - `[NdPadFx],choice_n` is which of the kind's fixed options is used (a length, a
///    speed, a pitch...). res/qml/Nahual/PadFxCatalog.mjs names them in the same order.
///  - `[NdPadFx],intensity_n` goes from kMinIntensity to 1.
///  - writing n to `[NdPadFx],reset` restores pad n, and -1 restores all of them.
/// Every change is saved at once.
///
/// Effects are loaded into the first slot of an effect unit that is taken over for this: unit 3 for deck 1, unit 4 for deck 2.
/// Nothing in those units is touched until one of these pads is used.
class PadFx : public QObject {
    Q_OBJECT
  public:
    static constexpr int kNumDecks = 2;
    static constexpr int kNumPads = 16;
    static constexpr double kMinIntensity = 0.1;

    enum class Kind {
        None,
        Roll,
        Echo,
        Reverb,
        Flanger,
        Filter,
        Phaser,
        Tremolo,
        BitCrusher,
        Distortion,
        Noise,
        Pitch,
    };
    static constexpr int kNumKinds = static_cast<int>(Kind::Pitch) + 1;

    struct Assignment {
        Kind kind{Kind::None};
        int choice{0};
        double intensity{1.0};
    };

    /// How many options `choice` has for a kind: at least 1
    static int numChoices(Kind kind);

    /// Without `pConfig` the assignments are not remembered
    PadFx(std::shared_ptr<EffectsManager> pEffectsManager,
            UserSettingsPointer pConfig = UserSettingsPointer(),
            QObject* pParent = nullptr);
    ~PadFx() override;

  private:
    struct Deck {
        QString group;
        QString unitGroup;
        QString slotGroup;
        int unitNumber{0};
        // effect pad that is held down, or -1. Rolls are independent and not counted.
        int activePad{-1};
        std::vector<std::unique_ptr<ControlPushButton>> pads;
        std::unique_ptr<QTimer> pTail;
    };

    struct PadControls {
        std::unique_ptr<ControlObject> pKind;
        std::unique_ptr<ControlObject> pChoice;
        std::unique_ptr<ControlObject> pIntensity;
    };

    void createAssignmentControls();
    /// Gives a pad something else to do, letting go of it first where it is in use
    void assign(int pad, Assignment assignment);
    void publish(int pad);
    void save(int pad);
    void slotPad(int deckIndex, int pad, bool pressed);
    void startEffect(int deckIndex, int pad);
    void releaseEffect(int deckIndex, int pad);
    void takeOverUnit(const Deck& deck);
    /// Switches the effect off at once, cutting any tail.
    void silence(Deck* pDeck);
    void releaseAll(int deckIndex);
    bool setParameter(const Deck& deck, const QString& id, double value);

    std::shared_ptr<EffectsManager> m_pEffectsManager;
    UserSettingsPointer m_pConfig;
    Deck m_decks[kNumDecks];
    Assignment m_assignments[kNumPads];
    PadControls m_padControls[kNumPads];
    std::unique_ptr<ControlObject> m_pReset;
};
