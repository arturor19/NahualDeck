#include "mixer/beateditor.h"

#include <QtDebug>

#include "control/controlobject.h"
#include "control/controlpushbutton.h"
#include "effects/backends/effectmanifest.h"
#include "effects/backends/effectsbackendmanager.h"
#include "effects/effectchain.h"
#include "effects/effectparameter.h"
#include "effects/effectslot.h"
#include "effects/effectsmanager.h"
#include "mixer/playerinfo.h"
#include "moc_beateditor.cpp"
#include "track/beats.h"
#include "track/track.h"

namespace {

constexpr int kMetronomeSlot = 1; // second slot, PAD FX uses the first
const QString kMetronomeId = QStringLiteral("org.mixxx.effects.metronome");
// the effect's own level: the click peaks about 4 dB below full scale, to be heard
// over music
constexpr double kClickGainDb = 0.0;

QString deckGroup(int deckIndex) {
    return QStringLiteral("[Channel%1]").arg(deckIndex + 1);
}

int barOffset(int deckIndex) {
    return static_cast<int>(ControlObject::get(
            ConfigKey(deckGroup(deckIndex), QStringLiteral("beats_bar_offset"))));
}

// ControlObject::set (not the object's own set) so that the owner of the control notices
void setControl(const QString& group, const QString& item, double value) {
    ControlObject::set(ConfigKey(group, item), value);
}

} // namespace

BeatEditor::BeatEditor(std::shared_ptr<EffectsManager> pEffectsManager,
        std::function<void(const TrackPointer&)> saveTrack,
        const QString& verifiedGridsPath,
        QObject* pParent)
        : QObject(pParent),
          m_pEffectsManager(std::move(pEffectsManager)),
          m_save(std::move(saveTrack)),
          m_verifiedGrids(verifiedGridsPath),
          m_pVerifiedCount(std::make_unique<ControlObject>(ConfigKey(
                  QStringLiteral("[NdBeatEdit]"), QStringLiteral("verified_count")))) {
    m_pVerifiedCount->set(m_verifiedGrids.count());
    for (int deckIndex = 0; deckIndex < kNumDecks; ++deckIndex) {
        Deck& deck = m_decks[deckIndex];
        const auto create = [deckIndex](const QString& item) {
            // writing the same number twice has to be noticed both times
            return std::make_unique<ControlObject>(
                    ConfigKey(deckGroup(deckIndex), item), false);
        };
        deck.pAvailable = create(QStringLiteral("beatedit_available"));
        deck.pAvailable->set(1);
        deck.pOpen = std::make_unique<ControlPushButton>(
                ConfigKey(deckGroup(deckIndex), QStringLiteral("beatedit_open")));
        deck.pDrag = create(QStringLiteral("beatedit_drag"));
        deck.pNumbers = create(QStringLiteral("beatedit_numbers"));
        deck.pPreview = create(QStringLiteral("beatedit_preview"));
        deck.pShift = create(QStringLiteral("beatedit_shift"));
        deck.pSave = create(QStringLiteral("beatedit_save"));
        deck.pMetronome = create(QStringLiteral("beatedit_metronome"));
        deck.pVerify = create(QStringLiteral("beatedit_verify"));
        deck.pVerified = create(QStringLiteral("beatedit_verified"));
        connect(deck.pNumbers.get(),
                &ControlObject::valueChanged,
                this,
                [this, deckIndex](double value) {
                    if (value > 0) {
                        open(deckIndex);
                    }
                });
        connect(deck.pVerify.get(),
                &ControlObject::valueChanged,
                this,
                [this, deckIndex](double value) {
                    if (value != 0) {
                        verify(deckIndex, value > 0);
                    }
                });
        connect(deck.pShift.get(),
                &ControlObject::valueChanged,
                this,
                [this, deckIndex](double frames) { shift(deckIndex, frames); });
        connect(deck.pSave.get(),
                &ControlObject::valueChanged,
                this,
                [this, deckIndex](double value) {
                    if (value > 0) {
                        save(deckIndex);
                    }
                });
        connect(deck.pMetronome.get(),
                &ControlObject::valueChanged,
                this,
                [this, deckIndex](double value) { setMetronome(deckIndex, value > 0); });
    }
}

BeatEditor::~BeatEditor() {
    // the state of the effect units is saved on exit: do not leave the click on
    for (int deckIndex = 0; deckIndex < kNumDecks; ++deckIndex) {
        if (m_decks[deckIndex].pMetronome->toBool()) {
            setMetronome(deckIndex, false);
        }
    }
}

void BeatEditor::shift(int deckIndex, double frames) {
    const TrackPointer pTrack = PlayerInfo::instance().getTrackInfo(deckGroup(deckIndex));
    const mixxx::BeatsPointer pBeats = pTrack ? pTrack->getBeats() : nullptr;
    if (pBeats && frames != 0) {
        const auto moved = pBeats->tryTranslate(frames);
        if (moved) {
            pTrack->trySetBeats(*moved); // refused while the BPM is locked
        }
    }
    m_decks[deckIndex].pPreview->set(0);
}

void BeatEditor::save(int deckIndex) {
    const TrackPointer pTrack = PlayerInfo::instance().getTrackInfo(deckGroup(deckIndex));
    if (pTrack && m_save) {
        m_save(pTrack);
    }
    // saved after every change: the grid may not be the verified one any more
    publishVerified(deckIndex);
}

void BeatEditor::open(int deckIndex) {
    const TrackPointer pTrack = PlayerInfo::instance().getTrackInfo(deckGroup(deckIndex));
    const bool failed = pTrack && pTrack->getBeats() &&
            !m_verifiedGrids.keepReference(pTrack, barOffset(deckIndex));
    publishVerified(deckIndex, failed);
}

void BeatEditor::verify(int deckIndex, bool right) {
    const TrackPointer pTrack = PlayerInfo::instance().getTrackInfo(deckGroup(deckIndex));
    const bool done = right ? m_verifiedGrids.verify(pTrack, barOffset(deckIndex))
                            : m_verifiedGrids.remove(pTrack);
    publishVerified(deckIndex, !done);
}

void BeatEditor::publishVerified(int deckIndex, bool failed) {
    const TrackPointer pTrack = PlayerInfo::instance().getTrackInfo(deckGroup(deckIndex));
    const auto status = failed ? VerifiedGrids::Status::Error
                               : m_verifiedGrids.status(pTrack, barOffset(deckIndex));
    m_decks[deckIndex].pVerified->set(static_cast<int>(status));
    m_pVerifiedCount->set(m_verifiedGrids.count());
}

void BeatEditor::setMetronome(int deckIndex, bool on) {
    const int unitNumber = deckIndex + 3;
    const QString unit = QStringLiteral("[EffectRack1_EffectUnit%1]").arg(unitNumber);
    const QString slot = QStringLiteral("[EffectRack1_EffectUnit%1_Effect%2]")
                                 .arg(unitNumber)
                                 .arg(kMetronomeSlot + 1);
    if (!on) {
        setControl(slot, QStringLiteral("enabled"), 0);
        return;
    }
    const auto pChain = m_pEffectsManager->getStandardEffectChain(unitNumber - 1);
    const auto pSlot = pChain ? pChain->getEffectSlot(kMetronomeSlot) : nullptr;
    const auto pManifest = m_pEffectsManager->getBackendManager()->getManifest(
            kMetronomeId, EffectBackendType::BuiltIn);
    if (!pSlot || !pManifest) {
        qWarning() << "BeatEditor: the metronome is not available";
        return;
    }
    if (!pSlot->getManifest() || pSlot->getManifest()->uniqueId() != pManifest->uniqueId()) {
        setControl(slot, QStringLiteral("enabled"), 0);
        pSlot->loadEffectWithDefaults(pManifest);
    }
    setControl(unit, QStringLiteral("mix_mode"), 0); // dry/wet
    setControl(unit, QStringLiteral("mix"), 1);
    setControl(unit, QStringLiteral("enabled"), 1);
    // only this deck goes through the unit
    for (int other = 0; other < kNumDecks; ++other) {
        setControl(unit,
                QStringLiteral("group_%1_enable").arg(deckGroup(other)),
                other == deckIndex ? 1 : 0);
    }
    for (const auto& output : {QStringLiteral("[Master]"), QStringLiteral("[Headphone]")}) {
        setControl(unit, QStringLiteral("group_%1_enable").arg(output), 0);
    }
    // after loading: the level is linked to the slot's meta knob, which starts at zero
    // and would leave the click 24 dB down
    for (const auto& parameterMap : {pSlot->getLoadedParameters(), pSlot->getHiddenParameters()}) {
        for (const auto& parameters : parameterMap) {
            for (const auto& pParameter : parameters) {
                if (pParameter->manifest()->id() == QLatin1String("gain")) {
                    pParameter->setValue(kClickGainDb);
                }
            }
        }
    }
    setControl(slot, QStringLiteral("enabled"), 1);
}
