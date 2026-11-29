#include "effects/padfx.h"

#include <QtDebug>
#include <algorithm>
#include <cmath>

#include "control/controlobject.h"
#include "control/controlpushbutton.h"
#include "effects/backends/effectmanifest.h"
#include "effects/backends/effectsbackendmanager.h"
#include "effects/effectchain.h"
#include "effects/effectparameter.h"
#include "effects/effectslot.h"
#include "effects/effectsmanager.h"
#include "mixer/playerinfo.h"
#include "moc_padfx.cpp"

namespace {

using Kind = PadFx::Kind;
using Assignment = PadFx::Assignment;

const QString kSettingsGroup = QStringLiteral("[NdPadFx]");

struct Setting {
    const char* parameter; // id in the effect's manifest
    double value;
};

struct KindInfo {
    const char* name;   // how it is written in the settings file
    const char* effect; // id of a built-in effect, or null
    // what `choice` selects; empty if there is nothing to choose
    std::vector<double> choices;
    int defaultChoice;
    double defaultIntensity;
};

// same order as Kind
const std::vector<KindInfo>& kinds() {
    static const std::vector<KindInfo> kKinds{
            {"none", nullptr, {}, 0, 1.0},
            // length in beats
            {"roll", nullptr, {0.03125, 0.0625, 0.125, 0.25, 0.5, 1, 2, 4}, 3, 1.0},
            // delay in beats. The effect rounds it to quarters of a beat
            {"echo", "org.mixxx.effects.echo", {0.25, 0.5, 0.75, 1, 2}, 1, 0.8},
            // decay: how large the room sounds
            {"reverb", "org.mixxx.effects.reverb", {0.4, 0.65, 0.85}, 1, 0.7},
            // beats per sweep
            {"flanger", "org.mixxx.effects.flanger", {1, 2, 4, 8, 16}, 2, 1.0},
            // index of the corner frequencies in settingsFor()
            {"filter", "org.mixxx.effects.filter", {0, 1, 2, 3, 4}, 1, 0.5},
            // beats per sweep
            {"phaser", "org.mixxx.effects.phaser", {0.5, 1, 2, 4}, 1, 1.0},
            // cuts per beat
            {"tremolo", "org.mixxx.effects.tremolo", {1, 2, 4, 8}, 1, 1.0},
            // bits
            {"bitcrusher", "org.mixxx.effects.bitcrusher", {4, 6, 8, 12}, 1, 0.5},
            // soft or hard clipping
            {"distortion", "org.mixxx.effects.distortion", {0, 1}, 0, 0.6},
            {"noise", "org.mixxx.effects.whitenoise", {}, 0, 0.4},
            // semitones
            {"pitch", "org.mixxx.effects.pitchshift", {-12, -5, -3, 3, 5, 7, 12}, 3, 1.0},
    };
    return kKinds;
}

const KindInfo& infoOf(Kind kind) {
    return kinds()[static_cast<int>(kind)];
}

double choiceValue(const Assignment& assignment) {
    return infoOf(assignment.kind).choices[assignment.choice];
}

Assignment withDefaults(Kind kind) {
    return {kind, infoOf(kind).defaultChoice, infoOf(kind).defaultIntensity};
}

Assignment defaultAssignment(int pad) {
    static const std::vector<Assignment> kPads{
            // PAD FX 1
            {Kind::Roll, 1, 1.0},
            {Kind::Roll, 2, 1.0},
            {Kind::Roll, 3, 1.0},
            {Kind::Roll, 4, 1.0},
            withDefaults(Kind::Echo),
            withDefaults(Kind::Reverb),
            withDefaults(Kind::Flanger),
            withDefaults(Kind::Filter),
            // PAD FX 2
            {Kind::Echo, 0, 0.8},
            {Kind::Echo, 2, 0.8},
            withDefaults(Kind::Phaser),
            withDefaults(Kind::Tremolo),
            withDefaults(Kind::BitCrusher),
            withDefaults(Kind::Distortion),
            withDefaults(Kind::Noise),
            withDefaults(Kind::Pitch),
    };
    DEBUG_ASSERT(static_cast<int>(kPads.size()) == PadFx::kNumPads);
    return kPads[pad];
}

/// Brings any numbers into what the kind accepts
Assignment bounded(Assignment assignment) {
    assignment.choice = std::clamp(assignment.choice, 0, PadFx::numChoices(assignment.kind) - 1);
    assignment.intensity = std::clamp(assignment.intensity, PadFx::kMinIntensity, 1.0);
    return assignment;
}

Kind kindFromNumber(double number) {
    return static_cast<Kind>(std::clamp(static_cast<int>(std::lround(number)),
            0,
            PadFx::kNumKinds - 1));
}

std::vector<Setting> settingsFor(const Assignment& assignment) {
    const double intensity = assignment.intensity;
    switch (assignment.kind) {
    case Kind::Echo:
        return {{"delay_time", choiceValue(assignment)},
                {"feedback_amount", 0.6},
                {"pingpong_amount", 0.0},
                {"quantize", 1.0},
                {"triplet", 0.0},
                {"send_amount", intensity}};
    case Kind::Reverb:
        return {{"decay", choiceValue(assignment)},
                {"bandwidth", 1.0},
                {"damping", 0.2},
                {"send_amount", intensity}};
    case Kind::Flanger:
        return {{"speed", choiceValue(assignment)}, {"regen", 0.6}, {"mix", intensity}};
    case Kind::Filter: {
        // low pass at 300, 700 and 1500 Hz, high pass at 500 and 2000 Hz. 13 and 22050
        // are the ends of the range: that side does nothing
        constexpr double kLowPass[] = {300, 700, 1500, 22050, 22050};
        constexpr double kHighPass[] = {13, 13, 13, 500, 2000};
        // the intensity is the resonance
        return {{"lpf", kLowPass[assignment.choice]},
                {"q", std::max(0.4, 3.6 * intensity)},
                {"hpf", kHighPass[assignment.choice]}};
    }
    case Kind::Phaser:
        return {{"lfo_period", choiceValue(assignment)},
                {"feedback", 0.5},
                {"stages", 7.0},
                {"depth", 0.5 + 0.5 * intensity}};
    case Kind::Tremolo:
        return {{"depth", intensity},
                {"rate", choiceValue(assignment)},
                {"width", 0.5},
                {"waveform", 0.05},
                {"quantize", 1.0},
                {"triplet", 0.0}};
    case Kind::BitCrusher:
        // the intensity lowers the sample rate: 0.15 of it half way
        return {{"bit_depth", choiceValue(assignment)},
                {"downsample",
                        intensity < 0.5 ? 0.5 - 0.7 * intensity
                                        : 0.15 - 0.22 * (intensity - 0.5)}};
    case Kind::Distortion:
        return {{"mode", choiceValue(assignment)}, {"drive", intensity}};
    case Kind::Noise:
        // never more noise than music
        return {{"dry_wet", 0.5 * intensity}};
    case Kind::Pitch:
        return {{"semitonesMode", 1.0},
                {"range", 1.0},
                {"pitch", choiceValue(assignment) / 12.0}};
    case Kind::None:
    case Kind::Roll:
        break;
    }
    return {};
}

/// Effects with a tail: on release they stop being fed, and are switched off this much
/// later. Switching an echo off at once would clear it. 0: no tail.
int tailMillisFor(const Assignment& assignment) {
    switch (assignment.kind) {
    case Kind::Echo:
        // longer delays need longer to fade
        return choiceValue(assignment) >= 2 ? 9000
                : choiceValue(assignment) >= 1 ? 6000
                                               : 4500;
    case Kind::Reverb: {
        constexpr int kTails[] = {2500, 3500, 5000};
        return kTails[assignment.choice];
    }
    default:
        return 0;
    }
}

QString rollControl(const Assignment& assignment) {
    return QStringLiteral("beatlooproll_%1_activate").arg(choiceValue(assignment));
}

// ControlObject::set (not the object's own set) so that the owner of the control notices
void setControl(const QString& group, const QString& item, double value) {
    ControlObject::set(ConfigKey(group, item), value);
}

} // namespace

// static
int PadFx::numChoices(Kind kind) {
    return std::max(1, static_cast<int>(infoOf(kind).choices.size()));
}

PadFx::PadFx(std::shared_ptr<EffectsManager> pEffectsManager,
        UserSettingsPointer pConfig,
        QObject* pParent)
        : QObject(pParent),
          m_pEffectsManager(std::move(pEffectsManager)),
          m_pConfig(std::move(pConfig)) {
    DEBUG_ASSERT(static_cast<int>(kinds().size()) == kNumKinds);
    createAssignmentControls();
    for (int deckIndex = 0; deckIndex < kNumDecks; ++deckIndex) {
        Deck& deck = m_decks[deckIndex];
        deck.group = QStringLiteral("[Channel%1]").arg(deckIndex + 1);
        deck.unitNumber = deckIndex + 3;
        deck.unitGroup = QStringLiteral("[EffectRack1_EffectUnit%1]").arg(deck.unitNumber);
        deck.slotGroup = QStringLiteral("[EffectRack1_EffectUnit%1_Effect1]")
                                 .arg(deck.unitNumber);
        for (int pad = 0; pad < kNumPads; ++pad) {
            auto pControl = std::make_unique<ControlPushButton>(
                    ConfigKey(deck.group, QStringLiteral("padfx_%1").arg(pad + 1)));
            connect(pControl.get(),
                    &ControlObject::valueChanged,
                    this,
                    [this, deckIndex, pad](double value) {
                        slotPad(deckIndex, pad, value > 0);
                    });
            deck.pads.push_back(std::move(pControl));
        }
        deck.pTail = std::make_unique<QTimer>();
        deck.pTail->setSingleShot(true);
        connect(deck.pTail.get(), &QTimer::timeout, this, [this, deckIndex]() {
            silence(&m_decks[deckIndex]);
        });
    }
    // a new or ejected track must not inherit a held effect
    connect(&PlayerInfo::instance(),
            &PlayerInfo::trackChanged,
            this,
            [this](const QString& group, const TrackPointer&, const TrackPointer&) {
                for (int deckIndex = 0; deckIndex < kNumDecks; ++deckIndex) {
                    if (m_decks[deckIndex].group == group) {
                        releaseAll(deckIndex);
                    }
                }
            });
}

PadFx::~PadFx() {
    // the state of the effect units is saved on exit: do not leave a pad sounding there
    for (int deckIndex = 0; deckIndex < kNumDecks; ++deckIndex) {
        releaseAll(deckIndex);
    }
}

void PadFx::createAssignmentControls() {
    for (int pad = 0; pad < kNumPads; ++pad) {
        Assignment assignment = defaultAssignment(pad);
        if (m_pConfig) {
            // "kind;choice;intensity"
            const QStringList saved =
                    m_pConfig->getValueString(ConfigKey(kSettingsGroup,
                                                      QStringLiteral("pad_%1").arg(pad + 1)))
                            .split(QLatin1Char(';'));
            for (int kind = 0; saved.size() == 3 && kind < kNumKinds; ++kind) {
                if (saved[0] == QLatin1String(kinds()[kind].name)) {
                    assignment = bounded({static_cast<Kind>(kind),
                            saved[1].toInt(),
                            saved[2].toDouble()});
                }
            }
        }
        m_assignments[pad] = assignment;

        PadControls& controls = m_padControls[pad];
        const auto create = [pad](const QString& item) {
            return std::make_unique<ControlObject>(
                    ConfigKey(kSettingsGroup, item.arg(pad + 1)));
        };
        controls.pKind = create(QStringLiteral("kind_%1"));
        controls.pChoice = create(QStringLiteral("choice_%1"));
        controls.pIntensity = create(QStringLiteral("intensity_%1"));
        publish(pad);

        connect(controls.pKind.get(), &ControlObject::valueChanged, this, [this, pad](double value) {
            const Kind kind = kindFromNumber(value);
            if (kind != m_assignments[pad].kind) {
                assign(pad, withDefaults(kind));
            }
        });
        connect(controls.pChoice.get(),
                &ControlObject::valueChanged,
                this,
                [this, pad](double value) {
                    Assignment assignment = m_assignments[pad];
                    assignment.choice = static_cast<int>(std::lround(value));
                    assign(pad, assignment);
                });
        connect(controls.pIntensity.get(),
                &ControlObject::valueChanged,
                this,
                [this, pad](double value) {
                    Assignment assignment = m_assignments[pad];
                    assignment.intensity = value;
                    assign(pad, assignment);
                });
    }
    // writing the same number twice has to be noticed both times
    m_pReset = std::make_unique<ControlObject>(
            ConfigKey(kSettingsGroup, QStringLiteral("reset")), false);
    connect(m_pReset.get(), &ControlObject::valueChanged, this, [this](double value) {
        const int number = static_cast<int>(std::lround(value));
        for (int pad = 0; pad < kNumPads; ++pad) {
            if (number == -1 || number == pad + 1) {
                assign(pad, defaultAssignment(pad));
            }
        }
    });
}

void PadFx::assign(int pad, Assignment assignment) {
    // while the old assignment is still known: a roll has to be let go as a roll
    for (int deckIndex = 0; deckIndex < kNumDecks; ++deckIndex) {
        Deck& deck = m_decks[deckIndex];
        if (deck.pads.empty()) {
            continue;
        }
        if (deck.pads[pad]->toBool()) {
            deck.pads[pad]->set(0);
            if (m_assignments[pad].kind == Kind::Roll) {
                slotPad(deckIndex, pad, false);
            }
        }
        if (deck.activePad == pad) {
            silence(&deck);
        }
    }
    m_assignments[pad] = bounded(assignment);
    publish(pad);
    save(pad);
}

void PadFx::publish(int pad) {
    // set() by the owner does not come back to its own connections
    const Assignment& assignment = m_assignments[pad];
    m_padControls[pad].pKind->set(static_cast<int>(assignment.kind));
    m_padControls[pad].pChoice->set(assignment.choice);
    m_padControls[pad].pIntensity->set(assignment.intensity);
}

void PadFx::save(int pad) {
    if (!m_pConfig) {
        return;
    }
    const Assignment& assignment = m_assignments[pad];
    m_pConfig->set(ConfigKey(kSettingsGroup, QStringLiteral("pad_%1").arg(pad + 1)),
            ConfigValue(QStringLiteral("%1;%2;%3")
                                .arg(QLatin1String(infoOf(assignment.kind).name))
                                .arg(assignment.choice)
                                .arg(assignment.intensity)));
    // now, not on exit: Android may end the app without a clean shutdown
    m_pConfig->save();
}

void PadFx::slotPad(int deckIndex, int pad, bool pressed) {
    const Assignment& assignment = m_assignments[pad];
    if (assignment.kind == Kind::Roll) {
        setControl(m_decks[deckIndex].group, rollControl(assignment), pressed ? 1 : 0);
    } else if (assignment.kind == Kind::None) {
        return;
    } else if (pressed) {
        startEffect(deckIndex, pad);
    } else {
        releaseEffect(deckIndex, pad);
    }
}

void PadFx::takeOverUnit(const Deck& deck) {
    // anything else loaded in the unit would sound together with the pads
    for (int slot = 2; slot <= kNumEffectsPerUnit; ++slot) {
        setControl(QStringLiteral("[EffectRack1_EffectUnit%1_Effect%2]")
                           .arg(deck.unitNumber)
                           .arg(slot),
                QStringLiteral("enabled"),
                0);
    }
    setControl(deck.unitGroup, QStringLiteral("mix_mode"), 0); // dry/wet
    setControl(deck.unitGroup, QStringLiteral("mix"), 1);
    setControl(deck.unitGroup, QStringLiteral("enabled"), 1);
    // only this deck goes through the unit
    for (const Deck& other : m_decks) {
        setControl(deck.unitGroup,
                QStringLiteral("group_%1_enable").arg(other.group),
                other.group == deck.group ? 1 : 0);
    }
    for (const auto& output : {QStringLiteral("[Master]"), QStringLiteral("[Headphone]")}) {
        setControl(deck.unitGroup, QStringLiteral("group_%1_enable").arg(output), 0);
    }
}

bool PadFx::setParameter(const Deck& deck, const QString& id, double value) {
    const auto pChain = m_pEffectsManager->getStandardEffectChain(deck.unitNumber - 1);
    const auto pSlot = pChain->getEffectSlot(0);
    for (const auto& parameterMap : {pSlot->getLoadedParameters(), pSlot->getHiddenParameters()}) {
        for (const auto& parameters : parameterMap) {
            for (const auto& pParameter : parameters) {
                if (pParameter->manifest()->id() == id) {
                    pParameter->setValue(value);
                    return true;
                }
            }
        }
    }
    return false;
}

void PadFx::startEffect(int deckIndex, int pad) {
    Deck& deck = m_decks[deckIndex];
    const Assignment& assignment = m_assignments[pad];
    const char* effect = infoOf(assignment.kind).effect;
    const auto pChain = m_pEffectsManager->getStandardEffectChain(deck.unitNumber - 1);
    if (!pChain) {
        return;
    }
    const auto pSlot = pChain->getEffectSlot(0);
    const auto pManifest = m_pEffectsManager->getBackendManager()->getManifest(
            QLatin1String(effect), EffectBackendType::BuiltIn);
    if (!pSlot || !pManifest) {
        qWarning() << "PadFx: effect not available:" << effect;
        return;
    }
    deck.pTail->stop();
    takeOverUnit(deck);
    // the same effect may still be ringing out: then it only has to be fed again
    if (!pSlot->getManifest() || pSlot->getManifest()->uniqueId() != pManifest->uniqueId()) {
        setControl(deck.slotGroup, QStringLiteral("enabled"), 0);
        pSlot->loadEffectWithDefaults(pManifest);
    }
    for (const Setting& setting : settingsFor(assignment)) {
        if (!setParameter(deck, QLatin1String(setting.parameter), setting.value)) {
            qWarning() << "PadFx:" << effect << "has no parameter"
                       << setting.parameter;
        }
    }
    setControl(deck.slotGroup, QStringLiteral("enabled"), 1);
    deck.activePad = pad; // the pad pressed last wins
}

void PadFx::releaseEffect(int deckIndex, int pad) {
    Deck& deck = m_decks[deckIndex];
    if (deck.activePad != pad) {
        return; // another pad took over in the meantime
    }
    const int tailMillis = tailMillisFor(m_assignments[pad]);
    if (tailMillis > 0 && setParameter(deck, QStringLiteral("send_amount"), 0.0)) {
        deck.activePad = -1;
        deck.pTail->start(tailMillis);
    } else {
        silence(&deck);
    }
}

void PadFx::silence(Deck* pDeck) {
    pDeck->pTail->stop();
    pDeck->activePad = -1;
    setControl(pDeck->slotGroup, QStringLiteral("enabled"), 0);
}

void PadFx::releaseAll(int deckIndex) {
    Deck& deck = m_decks[deckIndex];
    for (int pad = 0; pad < kNumPads; ++pad) {
        if (deck.pads[pad]->toBool()) {
            // set() by the owner does not call slotPad
            deck.pads[pad]->set(0);
            if (m_assignments[pad].kind == Kind::Roll) {
                slotPad(deckIndex, pad, false);
            }
        }
    }
    if (deck.activePad >= 0 || deck.pTail->isActive()) {
        silence(&deck);
    }
}
