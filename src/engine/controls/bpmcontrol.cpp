#include "engine/controls/bpmcontrol.h"

#include <QPointer>
#include <QThreadPool>

#include "control/controlencoder.h"
#include "control/controllinpotmeter.h"
#include "control/controlproxy.h"
#include "control/controlpushbutton.h"
#include "engine/effects/groupfeaturestate.h"
#include "engine/enginebuffer.h"
#include "moc_bpmcontrol.cpp"
#include "track/beatutils.h"
#include "track/track.h"
#include "waveform/waveform.h"
#include "util/duration.h"
#include "util/logger.h"
#include "util/math.h"

namespace {
const mixxx::Logger kLogger("BpmControl");

constexpr double kBpmRangeMin = 1.0;
// TODO(XXX): Change to mixxx::Bpm::kValueMax? This would affect mappings!
constexpr double kBpmRangeMax = 200.0;
constexpr double kBpmRangeStep = 1.0;
constexpr double kBpmRangeSmallStep = 0.1;

constexpr double kBpmAdjustMin = kBpmRangeMin;
constexpr double kBpmAdjustStep = 0.01;
constexpr double kBpmTapRounding = 1 / 12.0;

// Maximum allowed interval between beats (calculated from kBpmTapMin).
constexpr double kBpmTapMin = 30.0;
const mixxx::Duration kBpmTapMaxInterval = mixxx::Duration::fromMillis(
        static_cast<qint64>(1000.0 * (60.0 / kBpmTapMin)));
constexpr int kBpmTapFilterLength = 80;

// The local_bpm is calculated forward and backward this number of beats, so
// the actual number of beats is this x2.
constexpr int kLocalBpmSpan = 4;

// If we are 1 / 8.0 beat fraction near the previous beat we match that instead
// of the next beat.
constexpr double kPastBeatMatchThreshold = 1 / 8.0;

mixxx::Bpm averageBpmRoundedWithinRange(double averageLength, double rateRatio) {
    // (60 seconds per minute) * (1000 milliseconds per second) /
    //   (X millis per beat)
    // = Y beats/minute
    auto averageBpm = mixxx::Bpm(60.0 * 1000.0 / averageLength / rateRatio);
    averageBpm = BeatUtils::roundBpmWithinRange(averageBpm - kBpmTapRounding,
            averageBpm,
            averageBpm + kBpmTapRounding);
    return averageBpm;
}

} // namespace

BpmControl::BpmControl(const QString& group,
        UserSettingsPointer pConfig)
        : EngineControl(group, pConfig),
          m_reverseButton(group, QStringLiteral("reverse")),
          m_quantize(group, QStringLiteral("quantize")),
          m_nextBeat(group, QStringLiteral("beat_next")),
          m_prevBeat(group, QStringLiteral("beat_prev")),
          m_loopEnabled(group, QStringLiteral("loop_enabled")),
          m_loopStartPosition(group, QStringLiteral("loop_start_position")),
          m_loopEndPosition(group, QStringLiteral("loop_end_position")),
          // Measures distance from last beat in percentage: 0.5 = half-beat away.
          m_pThisBeatDistance(group, QStringLiteral("beat_distance")),
          m_pSyncMode(group, QStringLiteral("sync_mode")),
          m_bpmTapFilter(this, kBpmTapFilterLength, kBpmTapMaxInterval),
          m_tempoTapFilter(this, kBpmTapFilterLength, kBpmTapMaxInterval),
          m_dSyncInstantaneousBpm(0.0),
          m_dLastSyncAdjustment(1.0) {
    m_dSyncTargetBeatDistance.setValue(0.0);
    m_dUserOffset.setValue(0.0);

    m_pRateRatio = std::make_unique<ControlProxy>(group, "rate_ratio", this);
    m_pRateRatio->connectValueChanged(this, &BpmControl::slotUpdateEngineBpm,
                                      Qt::DirectConnection);

    m_pLocalBpm = std::make_unique<ControlObject>(ConfigKey(group, "local_bpm"));
    m_pAdjustBeatsFaster = std::make_unique<ControlPushButton>(
            ConfigKey(group, "beats_adjust_faster"), false);
    m_pAdjustBeatsFaster->setKbdRepeatable(true);
    connect(m_pAdjustBeatsFaster.get(),
            &ControlObject::valueChanged,
            this,
            &BpmControl::slotAdjustBeatsFaster,
            Qt::DirectConnection);
    m_pAdjustBeatsSlower = std::make_unique<ControlPushButton>(
            ConfigKey(group, "beats_adjust_slower"), false);
    m_pAdjustBeatsSlower->setKbdRepeatable(true);
    connect(m_pAdjustBeatsSlower.get(),
            &ControlObject::valueChanged,
            this,
            &BpmControl::slotAdjustBeatsSlower,
            Qt::DirectConnection);
    m_pTranslateBeatsEarlier = std::make_unique<ControlPushButton>(
            ConfigKey(group, "beats_translate_earlier"), false);
    m_pTranslateBeatsEarlier->setKbdRepeatable(true);
    connect(m_pTranslateBeatsEarlier.get(),
            &ControlObject::valueChanged,
            this,
            &BpmControl::slotTranslateBeatsEarlier,
            Qt::DirectConnection);
    m_pTranslateBeatsLater = std::make_unique<ControlPushButton>(
            ConfigKey(group, "beats_translate_later"), false);
    m_pTranslateBeatsLater->setKbdRepeatable(true);
    connect(m_pTranslateBeatsLater.get(),
            &ControlObject::valueChanged,
            this,
            &BpmControl::slotTranslateBeatsLater,
            Qt::DirectConnection);
    m_pTranslateBeatsHalf = std::make_unique<ControlPushButton>(
            ConfigKey(group, "beats_translate_half"), false);
    connect(m_pTranslateBeatsHalf.get(),
            &ControlObject::valueChanged,
            this,
            &BpmControl::slotTranslateBeatsHalf,
            Qt::DirectConnection);
    m_pTranslateBeatsMove = std::make_unique<ControlEncoder>(
            ConfigKey(group, "beats_translate_move"), false);
    connect(m_pTranslateBeatsMove.get(),
            &ControlObject::valueChanged,
            this,
            &BpmControl::slotTranslateBeatsMove,
            Qt::DirectConnection);

    m_pBeatsHalve = std::make_unique<ControlPushButton>(ConfigKey(group, "beats_set_halve"), false);
    connect(m_pBeatsHalve.get(),
            &ControlObject::valueChanged,
            this,
            [this](int value) {
                if (value > 0) {
                    slotScaleBpm(mixxx::Beats::BpmScale::Halve);
                }
            });
    m_pBeatsTwoThirds = std::make_unique<ControlPushButton>(
            ConfigKey(group, "beats_set_twothirds"), false);
    connect(m_pBeatsTwoThirds.get(),
            &ControlObject::valueChanged,
            this,
            [this](int value) {
                if (value > 0) {
                    slotScaleBpm(mixxx::Beats::BpmScale::TwoThirds);
                }
            });
    m_pBeatsThreeFourths = std::make_unique<ControlPushButton>(
            ConfigKey(group, "beats_set_threefourths"), false);
    connect(m_pBeatsThreeFourths.get(),
            &ControlObject::valueChanged,
            this,
            [this](int value) {
                if (value > 0) {
                    slotScaleBpm(mixxx::Beats::BpmScale::ThreeFourths);
                }
            });
    m_pBeatsFourFifths = std::make_unique<ControlPushButton>(
            ConfigKey(group, "beats_set_fourfifths"), false);
    connect(m_pBeatsFourFifths.get(),
            &ControlObject::valueChanged,
            this,
            [this](int value) {
                if (value > 0) {
                    slotScaleBpm(mixxx::Beats::BpmScale::FourFifths);
                }
            });
    m_pBeatsFiveFourths = std::make_unique<ControlPushButton>(
            ConfigKey(group, "beats_set_fivefourths"), false);
    connect(m_pBeatsFiveFourths.get(),
            &ControlObject::valueChanged,
            this,
            [this](int value) {
                if (value > 0) {
                    slotScaleBpm(mixxx::Beats::BpmScale::FiveFourths);
                }
            });
    m_pBeatsFourThirds = std::make_unique<ControlPushButton>(
            ConfigKey(group, "beats_set_fourthirds"), false);
    connect(m_pBeatsFourThirds.get(),
            &ControlObject::valueChanged,
            this,
            [this](int value) {
                if (value > 0) {
                    slotScaleBpm(mixxx::Beats::BpmScale::FourThirds);
                }
            });
    m_pBeatsThreeHalves = std::make_unique<ControlPushButton>(
            ConfigKey(group, "beats_set_threehalves"), false);
    connect(m_pBeatsThreeHalves.get(),
            &ControlObject::valueChanged,
            this,
            [this](int value) {
                if (value > 0) {
                    slotScaleBpm(mixxx::Beats::BpmScale::ThreeHalves);
                }
            });
    m_pBeatsDouble = std::make_unique<ControlPushButton>(
            ConfigKey(group, "beats_set_double"), false);
    connect(m_pBeatsDouble.get(),
            &ControlObject::valueChanged,
            this,
            [this](int value) {
                if (value > 0) {
                    slotScaleBpm(mixxx::Beats::BpmScale::Double);
                }
            });

    // Pick a wide range (kBpmRangeMin to kBpmRangeMax) and allow out of bounds sets. This lets you
    // map a soft-takeover MIDI knob to the BPM. This also creates bpm_up and
    // bpm_down controls.
    // bpm_up / bpm_down steps by kBpmRangeStep
    // bpm_up_small / bpm_down_small steps by kBpmRangeSmallStep
    m_pEngineBpm = std::make_unique<ControlLinPotmeter>(
            ConfigKey(group, "bpm"),
            kBpmRangeMin,
            kBpmRangeMax,
            kBpmRangeStep,
            kBpmRangeSmallStep,
            true);
    m_pEngineBpm->set(0.0);
    connect(m_pEngineBpm.get(),
            &ControlObject::valueChanged,
            this,
            &BpmControl::slotUpdateRateSlider,
            Qt::DirectConnection);

    // Tap the (file) BPM
    m_pBpmTap = std::make_unique<ControlPushButton>(ConfigKey(group, "bpm_tap"));
    connect(m_pBpmTap.get(),
            &ControlObject::valueChanged,
            this,
            &BpmControl::slotBpmTap,
            Qt::DirectConnection);
    connect(&m_bpmTapFilter,
            &TapFilter::tapped,
            this,
            &BpmControl::slotBpmTapFilter,
            Qt::DirectConnection);

    // Tap the tempo (playback speed)
    m_pTempoTap = std::make_unique<ControlPushButton>(ConfigKey(group, "tempo_tap"));
    connect(m_pTempoTap.get(),
            &ControlObject::valueChanged,
            this,
            &BpmControl::slotTempoTap,
            Qt::DirectConnection);
    connect(&m_tempoTapFilter,
            &TapFilter::tapped,
            this,
            &BpmControl::slotTempoTapFilter,
            Qt::DirectConnection);

    m_pTranslateBeats = std::make_unique<ControlPushButton>(
            ConfigKey(group, "beats_translate_curpos"));
    connect(m_pTranslateBeats.get(),
            &ControlObject::valueChanged,
            this,
            &BpmControl::slotBeatsTranslate,
            Qt::DirectConnection);

    m_pBeatsTranslateMatchAlignment = std::make_unique<ControlPushButton>(
            ConfigKey(group, "beats_translate_match_alignment"));
    connect(m_pBeatsTranslateMatchAlignment.get(),
            &ControlObject::valueChanged,
            this,
            &BpmControl::slotBeatsTranslateMatchAlignment,
            Qt::DirectConnection);

    m_pBpmLock = std::make_unique<ControlPushButton>(
            ConfigKey(group, "bpmlock"), false);
    m_pBpmLock->setButtonMode(mixxx::control::ButtonMode::Toggle);
    m_pBpmLock->connectValueChangeRequest(
            this,
            &BpmControl::slotToggleBpmLock,
            Qt::DirectConnection);

    m_pBarOffset = std::make_unique<ControlObject>(
            ConfigKey(group, "beats_bar_offset"));
    m_pBarShiftEarlier = std::make_unique<ControlPushButton>(
            ConfigKey(group, "beats_bar_shift_earlier"));
    connect(m_pBarShiftEarlier.get(),
            &ControlObject::valueChanged,
            this,
            &BpmControl::slotBarShiftEarlier,
            Qt::DirectConnection);
    m_pBarShiftLater = std::make_unique<ControlPushButton>(
            ConfigKey(group, "beats_bar_shift_later"));
    connect(m_pBarShiftLater.get(),
            &ControlObject::valueChanged,
            this,
            &BpmControl::slotBarShiftLater,
            Qt::DirectConnection);

    m_pBarSetHere = std::make_unique<ControlPushButton>(
            ConfigKey(group, "beats_bar_set_here"));
    connect(m_pBarSetHere.get(),
            &ControlObject::valueChanged,
            this,
            &BpmControl::slotBarSetHere,
            Qt::DirectConnection);

    m_pTranslateHalfEarlier = std::make_unique<ControlPushButton>(
            ConfigKey(group, "beats_translate_half_earlier"));
    connect(m_pTranslateHalfEarlier.get(),
            &ControlObject::valueChanged,
            this,
            &BpmControl::slotTranslateHalfBeatEarlier,
            Qt::DirectConnection);
    m_pTranslateHalfLater = std::make_unique<ControlPushButton>(
            ConfigKey(group, "beats_translate_half_later"));
    connect(m_pTranslateHalfLater.get(),
            &ControlObject::valueChanged,
            this,
            &BpmControl::slotTranslateHalfBeatLater,
            Qt::DirectConnection);
    // Cue loop at a good section of the track: steady_loop_cue_slot is the hotcue index
    // (0 based), the *_set_N buttons create a loop of N beats there and
    // steady_loop_cue_status tells the result (see SteadyLoopStatus)
    m_pSteadyLoopSlot = std::make_unique<ControlObject>(ConfigKey(group, "steady_loop_cue_slot"));
    m_pSteadyLoopStatus = std::make_unique<ControlObject>(ConfigKey(group, "steady_loop_cue_status"));
    // steady_loop_cue_set_N creates a loop of N beats at the first good section,
    // steady_loop_cue_set_N_second at the second one
    for (const int section : {1, 2}) {
        for (const int beats : {16, 8, 4}) {
            const QString name = section == 1
                    ? QStringLiteral("steady_loop_cue_set_%1").arg(beats)
                    : QStringLiteral("steady_loop_cue_set_%1_second").arg(beats);
            auto pButton = std::make_unique<ControlPushButton>(ConfigKey(group, name));
            connect(pButton.get(),
                    &ControlObject::valueChanged,
                    this,
                    [this, beats, section](double v) { slotSteadyLoopCue(beats, section, v); },
                    Qt::DirectConnection);
            m_steadyLoopButtons.push_back(std::move(pButton));
        }
    }
    m_pBeatsFitToDetected = std::make_unique<ControlPushButton>(
            ConfigKey(group, "beats_fit_to_detected"));
    connect(m_pBeatsFitToDetected.get(),
            &ControlObject::valueChanged,
            this,
            &BpmControl::slotBeatsFitToDetected,
            Qt::DirectConnection);
    m_pReanalyzePrepare = std::make_unique<ControlPushButton>(
            ConfigKey(group, "beats_reanalyze_prepare"));
    connect(m_pReanalyzePrepare.get(),
            &ControlObject::valueChanged,
            this,
            &BpmControl::slotReanalyzePrepare,
            Qt::DirectConnection);
    m_pBeatsFitPhaseToDetected = std::make_unique<ControlPushButton>(
            ConfigKey(group, "beats_fit_phase_to_detected"));
    connect(m_pBeatsFitPhaseToDetected.get(),
            &ControlObject::valueChanged,
            this,
            &BpmControl::slotBeatsFitPhaseToDetected,
            Qt::DirectConnection);

    m_pBeatsUndo = std::make_unique<ControlPushButton>(
            ConfigKey(group, "beats_undo_adjustment"));
    connect(m_pBeatsUndo.get(),
            &ControlObject::valueChanged,
            this,
            &BpmControl::slotBeatsUndoAdjustment,
            Qt::DirectConnection);

    m_pBeatsUndoPossible = std::make_unique<ControlObject>(
            ConfigKey(group, "beats_undo_possible"));
    m_pBeatsUndoPossible->setReadOnly();
}

mixxx::Bpm BpmControl::getBpm() const {
    return mixxx::Bpm(m_pEngineBpm->get());
}

void BpmControl::adjustBeatsBpm(double deltaBpm) {
    const TrackPointer pTrack = getEngineBuffer()->getLoadedTrack();
    if (!pTrack) {
        return;
    }
    const mixxx::BeatsPointer pBeats = pTrack->getBeats();
    if (!pBeats) {
        return;
    }

    const mixxx::Bpm bpm = pBeats->getBpmInRange(
            mixxx::audio::kStartFramePos, frameInfo().trackEndPosition);
    if (!bpm.isValid()) {
        return;
    }
    const auto centerBpm = mixxx::Bpm(math_max(kBpmAdjustMin, bpm.value() + deltaBpm));
    mixxx::Bpm adjustedBpm = BeatUtils::roundBpmWithinRange(
            centerBpm - kBpmAdjustStep / 2, centerBpm, centerBpm + kBpmAdjustStep / 2);
    const auto newBeats = pBeats->trySetBpm(adjustedBpm);
    if (!newBeats) {
        return;
    }
    pTrack->trySetBeats(*newBeats);
}

void BpmControl::slotAdjustBeatsFaster(double v) {
    if (v <= 0) {
        return;
    }
    adjustBeatsBpm(kBpmAdjustStep);
}

void BpmControl::slotAdjustBeatsSlower(double v) {
    if (v <= 0) {
        return;
    }
    adjustBeatsBpm(-kBpmAdjustStep);
}

void BpmControl::slotTranslateBeatsEarlier(double v) {
    if (v <= 0) {
        return;
    }
    slotTranslateBeatsMove(-1);
}

void BpmControl::slotTranslateBeatsLater(double v) {
    if (v <= 0) {
        return;
    }
    slotTranslateBeatsMove(1);
}

// slotTranslateBeatsHalf works only with constant BPM tracks
void BpmControl::slotTranslateBeatsHalf(double v) {
    if (v <= 0) {
        return;
    }
    const TrackPointer pTrack = getEngineBuffer()->getLoadedTrack();
    if (!pTrack) {
        return;
    }
    const mixxx::BeatsPointer pBeats = pTrack->getBeats();
    if (!pBeats) {
        return;
    }
    const auto translatedBeats = pBeats->tryTranslateBeats(0.5);
    if (!translatedBeats) {
        return;
    }
    pTrack->trySetBeats(*translatedBeats);
}

void BpmControl::slotTranslateBeatsMove(double v) {
    v = std::round(v);
    if (v == 0) {
        return;
    }
    const TrackPointer pTrack = getEngineBuffer()->getLoadedTrack();
    if (!pTrack) {
        return;
    }
    const mixxx::BeatsPointer pBeats = pTrack->getBeats();
    if (pBeats) {
        // TODO(rryan): Track::frameInfo is possibly inaccurate!
        const double sampleOffset = frameInfo().sampleRate * v * 0.01;
        const mixxx::audio::FrameDiff_t frameOffset =
                sampleOffset / mixxx::kEngineChannelOutputCount;
        const auto translatedBeats = pBeats->tryTranslate(frameOffset);
        if (translatedBeats) {
            pTrack->trySetBeats(*translatedBeats);
        }
    }
}

void BpmControl::slotBeatsUndoAdjustment(double v) {
    if (v <= 0) {
        return;
    }
    const TrackPointer pTrack = getEngineBuffer()->getLoadedTrack();
    if (!pTrack) {
        return;
    }
    pTrack->undoBeatsChange();
    m_pBeatsUndoPossible->forceSet(pTrack->canUndoBeatsChange());
}

void BpmControl::slotBpmTap(double v) {
    if (v > 0) {
        m_bpmTapFilter.tap();
    }
}

void BpmControl::slotBpmTapFilter(double averageLength, int numSamples) {
    // averageLength is the average interval in milliseconds tapped over
    // numSamples samples.  Have to convert to BPM now:

    if (averageLength <= 0 || numSamples < 4) {
        return;
    }

    const TrackPointer pTrack = getEngineBuffer()->getLoadedTrack();
    if (!pTrack) {
        return;
    }
    const mixxx::BeatsPointer pBeats = pTrack->getBeats();
    if (!pBeats) {
        return;
    }
    double rateRatio = m_pRateRatio->get();
    if (rateRatio == 0.0) {
        return;
    }

    // (60 seconds per minute) * (1000 milliseconds per second) / (X millis per
    // beat) = Y beats/minute
    auto averageBpm = averageBpmRoundedWithinRange(averageLength, rateRatio);
    const auto newBeats = pBeats->trySetBpm(averageBpm);
    if (!newBeats) {
        return;
    }
    pTrack->trySetBeats(*newBeats);
}

void BpmControl::slotTempoTap(double v) {
    if (v > 0) {
        m_tempoTapFilter.tap();
    }
}

void BpmControl::slotTempoTapFilter(double averageLength, int numSamples) {
    // averageLength is the average interval in milliseconds tapped over
    // numSamples samples. Have to convert to BPM now:
    if (averageLength <= 0 || numSamples < 4) {
        return;
    }

    const TrackPointer pTrack = getEngineBuffer()->getLoadedTrack();
    if (!pTrack) {
        return;
    }

    auto averageBpm = averageBpmRoundedWithinRange(averageLength, 1.0);
    m_pEngineBpm->set(averageBpm.value());
    // NOTE(ronso0) When setting the control, m_pEngineBpm->valueChanged()
    // is not emitted (with Qt6) (it is when setting via a ControlProxy),
    // so call the slot directly.
    slotUpdateRateSlider(averageBpm.value());
}

void BpmControl::slotScaleBpm(mixxx::Beats::BpmScale bpmScale) {
    const TrackPointer pTrack = getEngineBuffer()->getLoadedTrack();
    if (!pTrack) {
        return;
    }
    const mixxx::BeatsPointer pBeats = pTrack->getBeats();
    if (!pBeats) {
        return;
    }
    const auto newBeats = pBeats->tryScale(bpmScale);
    if (!newBeats) {
        return;
    }
    pTrack->trySetBeats(*newBeats);
}

// static
double BpmControl::shortestPercentageChange(const double& current_percentage,
                                            const double& target_percentage) {
    if (current_percentage == target_percentage) {
        return 0.0;
    } else if (current_percentage < target_percentage) {
        // Invariant: forwardDistance - backwardsDistance == 1.0

        // my: 0.01 target:0.99 forwards: 0.98
        // my: 0.25 target: 0.5 forwards: 0.25
        // my: 0.25 target: 0.75 forwards: 0.5
        // my: 0.98 target: 0.99 forwards: 0.01
        const double forwardDistance = target_percentage - current_percentage;

        // my: 0.01 target:0.99 backwards: -0.02
        // my: 0.25 target: 0.5 backwards: -0.75
        // my: 0.25 target: 0.75 backwards: -0.5
        // my: 0.98 target: 0.99 backwards: -0.99
        const double backwardsDistance = target_percentage - current_percentage - 1.0;

        return (fabs(forwardDistance) < fabs(backwardsDistance)) ?
                forwardDistance : backwardsDistance;
    } else { // current_percentage > target_percentage
        // Invariant: forwardDistance - backwardsDistance == 1.0

        // my: 0.99 target: 0.01 forwards: 0.02
        const double forwardDistance = 1.0 - current_percentage + target_percentage;

        // my: 0.99 target:0.01 backwards: -0.98
        const double backwardsDistance = target_percentage - current_percentage;

        return (fabs(forwardDistance) < fabs(backwardsDistance)) ?
                forwardDistance : backwardsDistance;
    }
}

double BpmControl::calcSyncedRate(double userTweak) {
    if (kLogger.traceEnabled()) {
        kLogger.trace() << "calcSyncedRate" << getGroup() << "tweak:" << userTweak;
    }
    double rate = 1.0;
    double localBpm = m_pLocalBpm->get();
    if (localBpm != 0.0) {
        rate = m_dSyncInstantaneousBpm / localBpm;
    }

    // If we are not quantized, or there are no beats, or we're leader,
    // or we're in reverse, just return the rate as-is.
    if (!m_quantize.toBool() || !m_pBeats || m_reverseButton.toBool()) {
        m_resetSyncAdjustment = true;
        return rate + userTweak;
    }

    const auto prevBeatPosition =
            mixxx::audio::FramePos::fromEngineSamplePosMaybeInvalid(
                    m_prevBeat.get());
    const auto nextBeatPosition =
            mixxx::audio::FramePos::fromEngineSamplePosMaybeInvalid(
                    m_nextBeat.get());

    if (!prevBeatPosition.isValid() || !nextBeatPosition.isValid()) {
        m_resetSyncAdjustment = true;
        return rate + userTweak;
    }

    const double beatLengthFrames = nextBeatPosition - prevBeatPosition;

    // Now that we have our beat distance we can also check how large the
    // current loop is.  If we are in a <1 beat loop, don't worry about offset.
    if (m_loopEnabled.toBool()) {
        const auto loopStartPosition =
                mixxx::audio::FramePos::fromEngineSamplePosMaybeInvalid(
                        m_loopStartPosition.get());
        const auto loopEndPosition =
                mixxx::audio::FramePos::fromEngineSamplePosMaybeInvalid(
                        m_loopEndPosition.get());
        // This should always be true when a loop is enabled, but we check it
        // anyway to prevent race conditions.
        if (loopStartPosition.isValid() && loopEndPosition.isValid()) {
            const auto loopSize = (loopEndPosition - loopStartPosition) / beatLengthFrames;
            if (loopSize < 1.0 && loopSize > 0) {
                m_resetSyncAdjustment = true;
                return rate + userTweak;
            }
        }
    }

    // Now we have all we need to calculate the sync adjustment if any.
    double adjustment = calcSyncAdjustment(userTweak != 0.0);
    // This can be used to detect pitch shift issues with cloned decks
    // DEBUG_ASSERT(((rate + userTweak) * adjustment) == 1);
    return (rate + userTweak) * adjustment;
}

double BpmControl::calcSyncAdjustment(bool userTweakingSync) {
    int resetSyncAdjustment = m_resetSyncAdjustment.fetchAndStoreRelaxed(0);
    if (resetSyncAdjustment) {
        m_dLastSyncAdjustment = 1.0;
    }

    // Either shortest distance is directly to the leader or backwards.

    // TODO(rryan): This is kind of backwards because we are measuring distance
    // from leader to my percentage. All of the control code below is based on
    // this point of reference so I left it this way but I think we should think
    // about things in terms of "my percentage-offset setpoint" that the control
    // loop should aim to maintain.
    // TODO(rryan): All of this code is based on the assumption that a track
    // can't pass through multiple beats in one engine callback. Instead our
    // setpoint should be tracking the true offset in "samples traveled" rather
    // than modular 1.0 beat fractions. This will allow sync to work across loop
    // boundaries too.

    const double syncTargetBeatDistance = m_dSyncTargetBeatDistance.getValue();
    const double thisBeatDistance = m_pThisBeatDistance.get();
    const double error = shortestPercentageChange(syncTargetBeatDistance, thisBeatDistance);
    const double curUserOffset = m_dUserOffset.getValue();

    double adjustment = 1.0;

    if (userTweakingSync) {
        // The user is actively adjusting the sync, so take the current error as their preferred
        // user offset.
        adjustment = 1.0;
        // When updating the user offset, make sure to remove the existing offset or else it
        // will get double-applied.
        double offset = std::fmod(error + curUserOffset, 1.0f);
        m_dUserOffset.setValue(offset);
    } else {
        // Threshold above which we do sync adjustment.
        const double kErrorThreshold = 0.01;
        // Threshold above which sync is really, really bad, so much so that we
        // don't even know if we're ahead or behind.  This can occur when quantize was
        // off, but then it gets turned on.
        constexpr double kTrainWreckThreshold = 0.2;
        constexpr double kSyncAdjustmentCap = 0.05;
        if (fabs(error) > kTrainWreckThreshold) {
            // Assume poor reflexes (late button push) -- speed up to catch the other track.
            adjustment = 1.0 + kSyncAdjustmentCap;
        } else if (fabs(error) > kErrorThreshold) {
            // Proportional control constant. The higher this is, the more we
            // influence sync.
            constexpr double kSyncAdjustmentProportional = 0.7;
            constexpr double kSyncDeltaCap = 0.02;

            // TODO(owilliams): There are a lot of "1.0"s in this code -- can we eliminate them?
            const double adjust = 1.0 + (-error * kSyncAdjustmentProportional);
            // Cap the difference between the last adjustment and this one.
            double delta = adjust - m_dLastSyncAdjustment;
            delta = math_clamp(delta, -kSyncDeltaCap, kSyncDeltaCap);

            // Cap the adjustment between -kSyncAdjustmentCap and +kSyncAdjustmentCap
            adjustment = 1.0 + math_clamp(
                    m_dLastSyncAdjustment - 1.0 + delta,
                    -kSyncAdjustmentCap, kSyncAdjustmentCap);
        } else {
            // We are in sync, no adjustment needed.
            adjustment = 1.0;
        }
    }
    m_dLastSyncAdjustment = adjustment;
    if (kLogger.traceEnabled() && adjustment - 1.0 > 0.01) {
        kLogger.trace() << m_group << "****************";
        kLogger.trace() << "target beat distance:" << syncTargetBeatDistance;
        kLogger.trace() << "my     beat distance:" << thisBeatDistance;
        kLogger.trace() << "user offset distance:" << curUserOffset;
        kLogger.trace() << "error               :" << error;
        kLogger.trace() << "adjustment          :" << adjustment;
    }
    return adjustment;
}

double BpmControl::getBeatDistance(mixxx::audio::FramePos thisPosition) const {
    // We have to adjust our reported beat distance by the user offset to
    // preserve comparisons of beat distances.  Specifically, this beat distance
    // is used in synccontrol to update the internal clock beat distance, and if
    // we don't adjust the reported distance the track will try to adjust
    // sync against itself.
    if (kLogger.traceEnabled()) {
        kLogger.trace() << "getBeatDistance" << getGroup()
                        << "thisPosition:"
                        << thisPosition;
    }
    mixxx::audio::FramePos prevBeatPosition =
            mixxx::audio::FramePos::fromEngineSamplePosMaybeInvalid(
                    m_prevBeat.get());
    mixxx::audio::FramePos nextBeatPosition =
            mixxx::audio::FramePos::fromEngineSamplePosMaybeInvalid(
                    m_nextBeat.get());

    if (!prevBeatPosition.isValid() || !nextBeatPosition.isValid()) {
        return 0.0 - m_dUserOffset.getValue();
    }

    const mixxx::audio::FrameDiff_t beatLengthFrames = nextBeatPosition - prevBeatPosition;
    double beatPercentage = (beatLengthFrames == 0.0)
            ? 0.0
            : (thisPosition - prevBeatPosition) / beatLengthFrames;
    beatPercentage -= m_dUserOffset.getValue();
    // Because findNext and findPrev have an epsilon built in, and because the user
    // might have tweaked the offset, sometimes the beat percentage is out of range.
    // Fix it.
    if (beatPercentage < 0) {
        ++beatPercentage;
    }
    if (beatPercentage > 1) {
        --beatPercentage;
    }

    if (kLogger.traceEnabled()) {
        kLogger.trace() << "getBeatDistance" << getGroup()
                        << "dBeatPercentage:"
                        << beatPercentage << "-  offset "
                        << m_dUserOffset.getValue() << " =  "
                        << (beatPercentage - m_dUserOffset.getValue());
    }

    return beatPercentage;
}

// static
bool BpmControl::getBeatContext(
        const mixxx::BeatsPointer& pBeats,
        mixxx::audio::FramePos position,
        mixxx::audio::FramePos* pPrevBeatPosition,
        mixxx::audio::FramePos* pNextBeatPosition,
        mixxx::audio::FrameDiff_t* pBeatLengthFrames,
        double* pBeatPercentage) {
    if (!pBeats) {
        return false;
    }

    mixxx::audio::FramePos prevBeatPosition;
    mixxx::audio::FramePos nextBeatPosition;
    if (!pBeats->findPrevNextBeats(position, &prevBeatPosition, &nextBeatPosition, false)) {
        return false;
    }

    if (pPrevBeatPosition != nullptr) {
        *pPrevBeatPosition = prevBeatPosition;
    }

    if (pNextBeatPosition != nullptr) {
        *pNextBeatPosition = nextBeatPosition;
    }

    return getBeatContextNoLookup(position,
            prevBeatPosition,
            nextBeatPosition,
            pBeatLengthFrames,
            pBeatPercentage);
}

// static
bool BpmControl::getBeatContextNoLookup(
        mixxx::audio::FramePos position,
        mixxx::audio::FramePos prevBeatPosition,
        mixxx::audio::FramePos nextBeatPosition,
        mixxx::audio::FrameDiff_t* pBeatLengthFrames,
        double* pBeatPercentage) {
    if (!prevBeatPosition.isValid() || !nextBeatPosition.isValid()) {
        return false;
    }

    const mixxx::audio::FrameDiff_t beatLengthFrames = nextBeatPosition - prevBeatPosition;
    if (pBeatLengthFrames != nullptr) {
        *pBeatLengthFrames = beatLengthFrames;
    }

    if (pBeatPercentage != nullptr) {
        *pBeatPercentage = (beatLengthFrames == 0.0)
                ? 0.0
                : (position - prevBeatPosition) / beatLengthFrames;
    }

    return true;
}

mixxx::audio::FramePos BpmControl::getNearestPositionInPhase(
        mixxx::audio::FramePos thisPosition, bool respectLoops, bool playing) {
    // Without a beatgrid, we don't know the phase offset.
    const mixxx::BeatsPointer pBeats = m_pBeats;
    if (!pBeats) {
        return thisPosition;
    }

    SyncMode syncMode = getSyncMode();

    // Get the current position of this deck.
    mixxx::audio::FramePos thisPrevBeatPosition =
            mixxx::audio::FramePos::fromEngineSamplePosMaybeInvalid(
                    m_prevBeat.get());
    mixxx::audio::FramePos thisNextBeatPosition =
            mixxx::audio::FramePos::fromEngineSamplePosMaybeInvalid(
                    m_nextBeat.get());
    mixxx::audio::FrameDiff_t thisBeatLengthFrames;
    if (!thisPrevBeatPosition.isValid() || !thisNextBeatPosition.isValid() ||
            thisPosition > thisNextBeatPosition ||
            thisPosition < thisPrevBeatPosition) {
        if (kLogger.traceEnabled()) {
            kLogger.trace() << "getNearestPositionInPhase out of date"
                            << thisPosition << thisNextBeatPosition << thisPrevBeatPosition;
        }
        // This happens if dThisPosition is the target position of a requested
        // seek command
        if (!getBeatContext(pBeats,
                    thisPosition,
                    &thisPrevBeatPosition,
                    &thisNextBeatPosition,
                    &thisBeatLengthFrames,
                    nullptr)) {
            return thisPosition;
        }
    } else {
        if (!getBeatContextNoLookup(thisPosition,
                    thisPrevBeatPosition,
                    thisNextBeatPosition,
                    &thisBeatLengthFrames,
                    nullptr)) {
            return thisPosition;
        }
    }

    double otherBeatFraction;
    if (isFollower(syncMode)) {
        // If we're a follower, it's easy to get the other beat fraction
        otherBeatFraction = m_dSyncTargetBeatDistance.getValue();
    } else {
        // If not, we have to figure it out
        EngineBuffer* pOtherEngineBuffer = pickSyncTarget();
        if (playing) {
            if (!pOtherEngineBuffer || pOtherEngineBuffer->getSpeed() == 0.0) {
                // "this" track is playing, or just starting
                // only match phase if the sync target is playing as well
                // else use the previous phase of "this" track before the seek
                pOtherEngineBuffer = getEngineBuffer();
            }
        }

        if (!pOtherEngineBuffer) {
            // no suitable sync buffer found
            return thisPosition;
        }

        TrackPointer otherTrack = pOtherEngineBuffer->getLoadedTrack();
        mixxx::BeatsPointer otherBeats =
                otherTrack ? otherTrack->getBeats() : mixxx::BeatsPointer();

        // If either track does not have beats, then we can't adjust the phase.
        if (!otherBeats) {
            return thisPosition;
        }

        const auto otherPosition = pOtherEngineBuffer->getExactPlayPos();
        if (!BpmControl::getBeatContext(otherBeats,
                    otherPosition,
                    nullptr,
                    nullptr,
                    nullptr,
                    &otherBeatFraction)) {
            return thisPosition;
        }
    }

    bool thisNearNextBeat = (thisNextBeatPosition - thisPosition) <=
            (thisPosition - thisPrevBeatPosition);
    bool otherNearNextBeat = otherBeatFraction >= 0.5;

    // We want our beat fraction to be identical to theirs.

    // If the two tracks have similar alignment, adjust phase is straight-
    // forward.  Use the same fraction for both beats, starting from the previous
    // beat.  But if This track is nearer to the next beat and the Other track
    // is nearer to the previous beat, use This Next beat as the starting point
    // for the phase. (ie, we pushed the sync button late).  If This track
    // is nearer to the previous beat, but the Other track is nearer to the
    // next beat, we pushed the sync button early so use the double-previous
    // beat as the basis for the adjustment.
    //
    // This makes way more sense when you're actually mixing.
    //
    // TODO(XXX) Revisit this logic once we move away from tempo-locked,
    // infinite beatgrids because the assumption that findNthBeat(-2) always
    // works will be wrong then.

    mixxx::audio::FramePos newPlayPosition;
    if (thisNearNextBeat == otherNearNextBeat) {
        newPlayPosition = thisPrevBeatPosition;
    } else if (thisNearNextBeat && !otherNearNextBeat) {
        newPlayPosition = thisNextBeatPosition;
    } else { //!thisNearNextBeat && otherNearNextBeat
        thisPrevBeatPosition = pBeats->findNthBeat(thisPosition, -2);
        newPlayPosition = thisPrevBeatPosition;
    }
    newPlayPosition += (otherBeatFraction + m_dUserOffset.getValue()) * thisBeatLengthFrames;

    if (!respectLoops) {
        return newPlayPosition;
    }

    // We might be seeking outside the loop.
    const bool loopEnabled = m_loopEnabled.toBool();
    const auto loopStartPosition =
            mixxx::audio::FramePos::fromEngineSamplePosMaybeInvalid(
                    m_loopStartPosition.get());
    const auto loopEndPosition =
            mixxx::audio::FramePos::fromEngineSamplePosMaybeInvalid(
                    m_loopEndPosition.get());

    // Cases for sanity:
    //
    // CASE 1
    // Two identical 1-beat loops, out of phase by X samples.
    // Other deck is at its loop start.
    // This deck is half way through. We want to jump forward X samples to the loop end point.
    //
    // Two identical 1-beat loop, out of phase by X samples.
    // Other deck is

    // If sync target is 50% through the beat,
    // If we are at the loop end point and hit sync, jump forward X samples.

    // TODO(rryan): Revise this with something that keeps a broader number of
    // cases in sync. This at least prevents breaking out of the loop.
    if (!loopEnabled || !loopStartPosition.isValid() ||
            !loopEndPosition.isValid() || thisPosition > loopEndPosition) {
        return newPlayPosition;
    }

    const mixxx::audio::FrameDiff_t loopLengthFrames = loopEndPosition - loopStartPosition;
    const mixxx::audio::FrameDiff_t endDeltaFrames = newPlayPosition - loopEndPosition;

    // Syncing to after the loop end.
    if (endDeltaFrames > 0 && loopLengthFrames > 0) {
        double i = endDeltaFrames / loopLengthFrames;
        newPlayPosition = loopStartPosition + endDeltaFrames - i * loopLengthFrames;

        // Move new position after loop jump into phase as well.
        // This is a recursive call, called only twice because of
        // respectLoops = false
        newPlayPosition = getNearestPositionInPhase(newPlayPosition, false, playing);
    }

    // Note: Syncing to before the loop beginning is allowed, because
    // loops are catching
    return newPlayPosition;
}

mixxx::audio::FramePos BpmControl::getBeatMatchPosition(
        mixxx::audio::FramePos thisPosition, bool respectLoops, bool playing) {
    // Without a beatgrid, we don't know the phase offset.
    if (!m_pBeats) {
        return thisPosition;
    }
    const double thisRateRatio = m_pRateRatio->get();
    if (thisRateRatio == 0.0) {
        // We can't continue without a rate.
        // This avoids also a division by zero in the following calculations
        return thisPosition;
    }

    EngineBuffer* pOtherEngineBuffer = pickSyncTarget();
    if (kLogger.traceEnabled()) {
        if (pOtherEngineBuffer) {
            kLogger.trace() << "getBeatMatchPosition sync target"
                            << pOtherEngineBuffer->getGroup();
        } else {
            kLogger.trace() << "getBeatMatchPosition no sync target found";
        }
    }
    if (playing) {
        if (!pOtherEngineBuffer || pOtherEngineBuffer->getSpeed() == 0.0) {
            // "this" track is playing, or just starting.
            // Only match phase if the sync target is playing as well,
            // otherwise use the previous phase of "this" track before the seek.
            // This occurs when the DJ does a quantized seek -- we preserve
            // the exact beat distance.
            pOtherEngineBuffer = getEngineBuffer();
        }
    } else if (!pOtherEngineBuffer) {
        return thisPosition;
    }

    // Get the current position of this deck.
    mixxx::audio::FramePos thisPrevBeatPosition =
            mixxx::audio::FramePos::fromEngineSamplePosMaybeInvalid(
                    m_prevBeat.get());
    mixxx::audio::FramePos thisNextBeatPosition =
            mixxx::audio::FramePos::fromEngineSamplePosMaybeInvalid(
                    m_nextBeat.get());
    mixxx::audio::FrameDiff_t thisBeatLengthFrames;

    // Look up the next beat and beat length for the new position
    if (!thisNextBeatPosition.isValid() || !thisPrevBeatPosition.isValid() ||
            thisPosition > thisNextBeatPosition ||
            thisPosition < thisPrevBeatPosition) {
        if (kLogger.traceEnabled()) {
            kLogger.trace() << "getBeatMatchPosition out of date"
                            << thisPrevBeatPosition << thisPosition << thisNextBeatPosition;
        }
        // This happens if thisPosition is the target position of a requested
        // seek command.  Get new prev and next beats for the calculation.
        getBeatContext(
                m_pBeats,
                thisPosition,
                &thisPrevBeatPosition,
                &thisNextBeatPosition,
                &thisBeatLengthFrames,
                nullptr);
        // now we either have a useful next beat or there is none
        if (!thisNextBeatPosition.isValid()) {
            // We can't match the next beat, give up.
            return thisPosition;
        }
    } else {
        if (kLogger.traceEnabled()) {
            kLogger.trace() << "getBeatMatchPosition up to date"
                            << thisPrevBeatPosition << thisPosition << thisNextBeatPosition;
        }
        // We are between the previous and next beats so we can try a standard
        // lookup of the beat length.
        getBeatContextNoLookup(
                thisPosition,
                thisPrevBeatPosition,
                thisNextBeatPosition,
                &thisBeatLengthFrames,
                nullptr);
    }

    TrackPointer otherTrack = pOtherEngineBuffer->getLoadedTrack();
    mixxx::BeatsPointer otherBeats = otherTrack ? otherTrack->getBeats() : mixxx::BeatsPointer();

    // If either track does not have beats, then we can't adjust the phase.
    if (!otherBeats) {
        return thisPosition;
    }

    const mixxx::audio::FramePos otherPosition = pOtherEngineBuffer->getExactPlayPos();
    const mixxx::audio::SampleRate thisSampleRate = m_pBeats->getSampleRate();

    // Seek our next beat to the other next beat near our beat.
    // This is the only thing we can do if the track has different BPM,
    // playing the next beat together.

    // calculate framesTransposeFactor first to avoid rounding issues, because it is often 1
    double framesTransposeFactor = otherBeats->getSampleRate() /
            thisSampleRate * pOtherEngineBuffer->getRateRatio() / thisRateRatio;
    // subtract first to avoid a rounding issue, because lower double values
    // have a smaller minimum step width
    const mixxx::audio::FrameDiff_t otherToThisOffset =
            otherPosition - thisPosition * framesTransposeFactor;
    const mixxx::audio::FramePos otherPositionOfThisNextBeat =
            thisNextBeatPosition * framesTransposeFactor + otherToThisOffset;

    mixxx::audio::FramePos otherPrevBeatPosition;
    mixxx::audio::FramePos otherNextBeatPosition;
    mixxx::audio::FrameDiff_t otherBeatLengthFrames = -1;
    double otherBeatFraction = -1;
    if (!BpmControl::getBeatContext(
                otherBeats,
                otherPositionOfThisNextBeat,
                &otherPrevBeatPosition,
                &otherNextBeatPosition,
                &otherBeatLengthFrames,
                &otherBeatFraction)) {
        return thisPosition;
    }

    if (otherBeatLengthFrames == -1 || otherBeatFraction == -1) {
        // the other Track has no usable beat info, do not seek.
        return thisPosition;
    }

    // Offset the other deck's user offset, if any.
    otherBeatFraction -= pOtherEngineBuffer->getUserOffset();

    // We can either match the past beat with dOtherBeatFraction 1.0
    // or the next beat with dOtherBeatFraction 0.0
    // We prefer the next because this is what will be played,
    // unless we are close to the previous.
    // This happens if the user presses play too late.
    if (otherBeatFraction > 1.0 - kPastBeatMatchThreshold) {
        // match the past beat
        otherBeatFraction -= 1.0;
    }

    double otherDivSec2 = otherBeatFraction * otherBeatLengthFrames /
            otherBeats->getSampleRate() / pOtherEngineBuffer->getRateRatio();
    // Transform for this track
    double seekMatch = otherDivSec2 * thisSampleRate * thisRateRatio;

    if (thisBeatLengthFrames > 0) {
        // restore phase adjustment
        seekMatch += (thisBeatLengthFrames * m_dUserOffset.getValue());
        if (thisBeatLengthFrames / 2 < seekMatch) {
            // seek to previous beat, because of shorter distance
            seekMatch -= thisBeatLengthFrames;
        } else if (thisBeatLengthFrames / 2 < -seekMatch) {
            // seek to beat after next, because of shorter distance
            seekMatch += thisBeatLengthFrames;
        }
    }
    mixxx::audio::FramePos newPlayPosition = thisPosition + seekMatch;

    if (!respectLoops) {
        return newPlayPosition;
    }

    // We might be seeking outside the loop.
    const bool loopEnabled = m_loopEnabled.toBool();
    const auto loopStartPosition =
            mixxx::audio::FramePos::fromEngineSamplePosMaybeInvalid(
                    m_loopStartPosition.get());
    const auto loopEndPosition =
            mixxx::audio::FramePos::fromEngineSamplePosMaybeInvalid(
                    m_loopEndPosition.get());

    // Cases for sanity:
    //
    // CASE 1
    // Two identical 1-beat loops, out of phase by X samples.
    // Other deck is at its loop start.
    // This deck is half way through. We want to jump forward X samples to the loop end point.
    //
    // Two identical 1-beat loop, out of phase by X samples.
    // Other deck is

    // If sync target is 50% through the beat,
    // If we are at the loop end point and hit sync, jump forward X samples.

    // TODO(rryan): Revise this with something that keeps a broader number of
    // cases in sync. This at least prevents breaking out of the loop.
    if (!loopEnabled || !loopStartPosition.isValid() ||
            !loopEndPosition.isValid() || thisPosition > loopEndPosition) {
        return newPlayPosition;
    }

    const mixxx::audio::FrameDiff_t loopLengthFrames = loopEndPosition - loopStartPosition;
    const mixxx::audio::FrameDiff_t endDeltaFrames = newPlayPosition - loopEndPosition;

    // Syncing to after the loop end.
    if (endDeltaFrames > 0 && loopLengthFrames > 0) {
        double i = endDeltaFrames / loopLengthFrames;
        newPlayPosition = loopStartPosition + endDeltaFrames - i * loopLengthFrames;

        // Move new position after loop jump into phase as well.
        // This is a recursive call, called only twice because of
        // respectLoops = false
        newPlayPosition = getNearestPositionInPhase(newPlayPosition, false, playing);
    }

    // Note: Syncing to before the loop beginning is allowed, because
    // loops are catching
    return newPlayPosition;
}

mixxx::audio::FrameDiff_t BpmControl::getPhaseOffset(mixxx::audio::FramePos thisPosition) {
    // This does not respect looping
    const mixxx::audio::FramePos position = getNearestPositionInPhase(thisPosition, false, false);
    return position - thisPosition;
}

void BpmControl::slotUpdateEngineBpm(double rateRatio) {
    // Adjust playback bpm in response to a rate_ratio update
    if (kLogger.traceEnabled()) {
        kLogger.trace() << "slotUpdateEngineBpm" << getGroup()
                        << " local BPM:"
                        << m_pLocalBpm->get()
                        << "rate ratio:"
                        << rateRatio;
        // This can be used to detect pitch shift issues with cloned decks
        // DEBUG_ASSERT(getGroup() != "[Channel1]" || m_pRateRatio->get(); == 1);
    }
    m_pEngineBpm->set(m_pLocalBpm->get() * rateRatio);
}

void BpmControl::slotUpdateRateSlider(double value) {
    if (kLogger.traceEnabled()) {
        kLogger.trace() << "slotUpdateRateSlider"
                        << getGroup() << value;
    }
    // Adjust rate slider position in response to a change in rate range or m_pEngineBpm

    double localBpm = m_pLocalBpm->get();
    if (localBpm == 0.0) {
        return;
    }

    double dRateRatio = m_pEngineBpm->get() / localBpm;
    m_pRateRatio->set(dRateRatio);
}

// called from an engine worker thread
void BpmControl::trackLoaded(TrackPointer pNewTrack) {
    mixxx::BeatsPointer pBeats;
    if (pNewTrack) {
        pBeats = pNewTrack->getBeats();
    }
    m_pBarOffset->set(0);
    trackBeatsUpdated(pBeats);

    // A bar line position set by the user for this track wins. Otherwise detect
    // it. If the waveform is not ready yet (new track being analyzed), try again later.
    QObject::disconnect(m_barOffsetWaveformConnection);
    if (!pNewTrack) {
        return;
    }
    const bool barOffsetSaved = restoreBarOffset(pNewTrack);
    const bool wantsAutoLoopCue =
            getConfig()->getValue(ConfigKey(QStringLiteral("[Controls]"),
                                          QStringLiteral("AutoLoopCueSlot")),
                    0) > 0;
    if (barOffsetSaved && !wantsAutoLoopCue) {
        return;
    }
    // Returns false while the waveform is not complete
    const auto prepare = [this, pNewTrack, barOffsetSaved]() {
        ConstWaveformPointer pWaveform = pNewTrack->getWaveform();
        if (!pWaveform || pWaveform->getDataSize() < 32 ||
                pWaveform->getCompletion() < pWaveform->getDataSize()) {
            return false;
        }
        if (!barOffsetSaved) {
            autoSetBarOffset(pNewTrack);
        }
        autoCreateLoopCue(pNewTrack);
        return true;
    };
    if (!prepare()) {
        m_barOffsetWaveformConnection = connect(pNewTrack.get(),
                &Track::waveformUpdated,
                this,
                [this, pNewTrack, prepare]() {
                    if (getEngineBuffer()->getLoadedTrack() != pNewTrack) {
                        return;
                    }
                    if (prepare()) {
                        QObject::disconnect(m_barOffsetWaveformConnection);
                    }
                });
    }
}

namespace {
ConfigKey barOffsetConfigKey(const TrackPointer& pTrack) {
    return ConfigKey(QStringLiteral("[BarOffset]"), pTrack->getId().toString());
}
} // namespace

// Prepares a full re-analysis of the loaded track: forgets the bar line saved for
// it and drops the current grid (it stays in the undo stack) so the analyzer
// really runs again. When the new grid arrives, the bar line and the cue loops
// are detected again as for a freshly loaded track. The analysis itself is
// queued by the caller (UI).
void BpmControl::slotReanalyzePrepare(double v) {
    if (v <= 0) {
        return;
    }
    const TrackPointer pTrack = getEngineBuffer()->getLoadedTrack();
    if (!pTrack || !pTrack->getId().isValid()) {
        return;
    }
    if (pTrack->isBpmLocked()) {
        kLogger.warning() << "reanalyze: the BPM of this track is locked";
        return;
    }
    getConfig()->remove(barOffsetConfigKey(pTrack));
    getConfig()->save();

    QObject::disconnect(m_reanalyzeConnection);
    m_reanalyzeConnection = connect(pTrack.get(),
            &Track::beatsUpdated,
            this,
            [this, pTrack]() {
                if (getEngineBuffer()->getLoadedTrack() != pTrack || !pTrack->getBeats()) {
                    return; // the grid was just dropped, wait for the new one
                }
                QObject::disconnect(m_reanalyzeConnection);
                kLogger.info() << "reanalyze: new grid received, detecting the bar line again";
                // The detection reads the whole waveform: keep it off the UI thread.
                QPointer<BpmControl> self(this);
                QThreadPool::globalInstance()->start([self, pTrack]() {
                    if (!self) {
                        return;
                    }
                    self->trackLoaded(pTrack);
                    // Make sure the BPM shown follows the new grid
                    self->updateLocalBpm();
                    self->slotUpdateEngineBpm(self->m_pRateRatio->get());
                    const mixxx::BeatsPointer pNewBeats = pTrack->getBeats();
                    kLogger.info() << "reanalyze: done, bpm"
                                   << (pNewBeats ? pNewBeats
                                                           ->getBpmInRange(mixxx::audio::kStartFramePos,
                                                                   mixxx::audio::FramePos{
                                                                           pTrack->getDuration() *
                                                                           pNewBeats->getSampleRate()})
                                                           .value()
                                                 : 0.0);
                });
            });
    pTrack->trySetBeats(mixxx::BeatsPointer());
}

// Remembers the bar line of the loaded track. The position of a bar start beat
// is stored (not just 0..3), together with the grid it belonged to, so the bar
// follows the beat even if the grid is moved later (for instance by a new analysis).
void BpmControl::saveBarOffset() {
    const TrackPointer pTrack = getEngineBuffer()->getLoadedTrack();
    if (!pTrack || !pTrack->getId().isValid()) {
        return;
    }
    const mixxx::BeatsPointer pBeats = pTrack->getBeats();
    if (!pBeats) {
        return;
    }
    const int offset = (static_cast<int>(std::lround(m_pBarOffset->get())) % 4 + 4) % 4;
    const auto firstMarker = pBeats->cfirstmarker();
    auto it = firstMarker;
    for (int guard = 0; guard < 100000; ++guard, ++it) {
        const double pos = (*it).value();
        if (pos >= 0 && (((it - firstMarker) % 4) + 4) % 4 == offset) {
            const double bpm = pBeats->getBpmAroundPosition(*it, 1).value();
            getConfig()->setValue(barOffsetConfigKey(pTrack),
                    QStringLiteral("%1|%2|%3")
                            .arg(pos, 0, 'f', 1)
                            .arg(firstMarker->value(), 0, 'f', 1)
                            .arg(bpm, 0, 'f', 3));
            // Write the file now: Mixxx only does it on exit, and a crash or a
            // forced close would lose the adjustment.
            getConfig()->save();
            kLogger.info() << "bar offset saved for track" << pTrack->getId().toString()
                           << "offset" << offset;
            return;
        }
    }
}

// Applies the bar line the user set for this track. Returns false if there is none.
bool BpmControl::restoreBarOffset(const TrackPointer& pTrack) {
    if (!pTrack->getId().isValid()) {
        return false;
    }
    const QString stored = getConfig()->getValue(barOffsetConfigKey(pTrack), QString());
    const mixxx::BeatsPointer pBeats = pTrack->getBeats();
    if (stored.isEmpty() || !pBeats) {
        return false;
    }
    const QStringList parts = stored.split(QLatin1Char('|'));
    bool ok = false;
    const double savedPos = parts.value(0).toDouble(&ok);
    if (!ok) {
        return false;
    }
    double target = savedPos;
    // If the grid has the same tempo but was moved, move the saved beat with it
    // (the same beat of the grid keeps being the start of the bar). Otherwise,
    // fall back to the beat closest to the saved position.
    if (parts.size() == 3) {
        const double savedFirst = parts.value(1).toDouble();
        const double savedBpm = parts.value(2).toDouble();
        const double bpm = pBeats->getBpmAroundPosition(mixxx::audio::FramePos(savedPos), 1).value();
        if (savedBpm > 0 && std::abs(bpm - savedBpm) < 0.01) {
            const double period = 60.0 * pTrack->getSampleRate() / bpm;
            double shift = std::fmod((*pBeats->cfirstmarker()).value() - savedFirst, period);
            if (shift > period / 2) {
                shift -= period;
            } else if (shift < -period / 2) {
                shift += period;
            }
            target = savedPos + shift;
        }
    }
    const auto position = mixxx::audio::FramePos(target);
    auto next = pBeats->iteratorFrom(position);
    auto prev = next - 1;
    const auto closest = (*next - position) < (position - *prev) ? next : prev;
    const int beatIndex = closest - pBeats->cfirstmarker();
    m_pBarOffset->set(((beatIndex % 4) + 4) % 4);
    kLogger.info() << "bar offset restored from the saved position: offset" << m_pBarOffset->get();
    return true;
}

namespace {
// Energy of every beat of the track from the waveform (low band and all bands)
struct BeatEnergies {
    bool ready = false;
    int firstIndex = -1;                      // index, relative to the first marker, of the first beat at 0 or later
    std::vector<std::vector<float>> energies; // [0] low band, [1] all bands
    std::vector<double> positions;            // start frame of every beat
    std::vector<std::vector<float>> features; // sound of every beat: low, mid and high band x 4 sixteenths
    std::vector<float> envelope;              // whole signal, one value per visual sample
    double framesPerSample = 0.0;             // frames of audio per envelope value
};

BeatEnergies computeBeatEnergies(const TrackPointer& pTrack) {
    BeatEnergies result;
    const mixxx::BeatsPointer pBeats = pTrack->getBeats();
    ConstWaveformPointer pWaveform = pTrack->getWaveform();
    if (!pBeats || !pWaveform || pWaveform->getDataSize() < 32 ||
            pWaveform->getCompletion() < pWaveform->getDataSize() ||
            pWaveform->getAudioVisualRatio() <= 0) {
        return result;
    }
    result.ready = true;
    result.energies.resize(2);
    const double ratio = pWaveform->getAudioVisualRatio(); // frames per visual sample
    const int totalVisual = pWaveform->getDataSize() / 2;  // interleaved stereo
    const double totalFrames = totalVisual * ratio;
    result.framesPerSample = ratio;
    result.envelope.resize(totalVisual);
    for (int i = 0; i < totalVisual; ++i) {
        result.envelope[i] = static_cast<float>(
                std::max(pWaveform->getAll(2 * i), pWaveform->getAll(2 * i + 1)));
    }

    const auto firstMarker = pBeats->cfirstmarker();
    auto it = firstMarker;
    constexpr int kMaxBeats = 20000;
    for (int guard = 0; guard < kMaxBeats; ++guard, ++it) {
        const double pos = (*it).value();
        if (pos >= totalFrames) {
            break;
        }
        if (pos < 0) {
            continue;
        }
        if (result.firstIndex < 0) {
            result.firstIndex = it - firstMarker;
        }
        // Mean energy of the first half of the beat
        const double length = ((*(it + 1)).value() - pos) * 0.5;
        const int from = static_cast<int>(pos / ratio);
        const int to = std::min(totalVisual, from + std::max(1, static_cast<int>(length / ratio)));
        double sumLow = 0;
        double sumAll = 0;
        for (int i = from; i < to; ++i) {
            sumLow += pWaveform->getLow(2 * i) + pWaveform->getLow(2 * i + 1);
            sumAll += pWaveform->getAll(2 * i) + pWaveform->getAll(2 * i + 1);
        }
        const double count = std::max(1, 2 * (to - from));
        result.energies[0].push_back(static_cast<float>(sumLow / count));
        result.energies[1].push_back(static_cast<float>(sumAll / count));
        result.positions.push_back(pos);

        // The sound of the beat: mean of the low, mid and high band of each
        // sixteenth (4 per beat), to compare how much two beats sound alike
        const double beatLength = (*(it + 1)).value() - pos;
        std::vector<float> feature;
        feature.reserve(12);
        for (int band = 0; band < 3; ++band) {
            for (int sixteenth = 0; sixteenth < 4; ++sixteenth) {
                const int a = static_cast<int>((pos + beatLength * sixteenth / 4.0) / ratio);
                const int e = std::min(totalVisual,
                        std::max(a + 1, static_cast<int>((pos + beatLength * (sixteenth + 1) / 4.0) / ratio)));
                double sum = 0;
                for (int i = a; i < e; ++i) {
                    const auto channel = [&](int idx) {
                        return band == 0 ? pWaveform->getLow(idx)
                                         : (band == 1 ? pWaveform->getMid(idx) : pWaveform->getHigh(idx));
                    };
                    sum += std::max(channel(2 * i), channel(2 * i + 1));
                }
                feature.push_back(static_cast<float>(sum / std::max(1, e - a)));
            }
        }
        result.features.push_back(std::move(feature));
    }
    // Every band counts the same: divide by its own 90th percentile
    for (int band = 0; band < 3 && !result.features.empty(); ++band) {
        std::vector<float> values;
        for (const auto& feature : result.features) {
            for (int s = 0; s < 4; ++s) {
                values.push_back(feature[band * 4 + s]);
            }
        }
        std::sort(values.begin(), values.end());
        const float p90 = std::max(values[static_cast<size_t>(0.9 * (values.size() - 1))], 1e-6f);
        for (auto& feature : result.features) {
            for (int s = 0; s < 4; ++s) {
                feature[band * 4 + s] /= p90;
            }
        }
    }
    return result;
}

// Values of steady_loop_cue_status
enum SteadyLoopStatus {
    kLoopIdle = 0,
    kLoopFound = 1,
    kLoopNotFound = 2,
    kLoopWaveformNotReady = 3,
    kLoopNoBeats = 4,
    kLoopSlotOccupied = 5,
};
} // namespace

// Detects which beat starts a bar from the changes in energy of the waveform
// (low band and all bands) and makes it the red bar line. Returns false if the
// waveform is not complete yet. The beatgrid is left untouched.
bool BpmControl::autoSetBarOffset(const TrackPointer& pTrack) {
    const BeatEnergies be = computeBeatEnergies(pTrack);
    if (!be.ready) {
        return false;
    }
    // The low band (kick, bass drop) is more reliable than the whole signal,
    // which also contains risers and snare rolls before a drop.
    const auto residue = BeatUtils::findBarPhase(be.energies, {2.0, 1.0});
    if (!residue || be.firstIndex < 0) {
        kLogger.info() << "bar offset: no clear bar phase, keeping the default";
        return true;
    }
    const int offset = (((be.firstIndex + *residue) % 4) + 4) % 4;
    m_pBarOffset->set(offset);
    kLogger.info() << "bar offset set from section changes: offset" << offset;
    return true;
}

// Puts a saved loop of `loopBeats` beats at the first (section 1) or second
// (section 2) good section of the track: one that starts on a bar, has a steady
// rhythm, repeats in the next 16 beats and does not end in a fill.
// Returns a FirstLoopStatus.
int BpmControl::createSteadyLoopCue(const TrackPointer& pTrack,
        int hotcueIndex,
        int loopBeats,
        bool overwrite,
        int section) {
    if (!pTrack->getBeats()) {
        return kLoopNoBeats;
    }
    const BeatEnergies be = computeBeatEnergies(pTrack);
    if (!be.ready) {
        return kLoopWaveformNotReady;
    }
    if (be.firstIndex < 0) {
        return kLoopNotFound;
    }
    // The loop starts on a bar start: the same beats the red bar line marks
    const int barOffset = static_cast<int>(std::lround(m_pBarOffset->get()));
    const int residue = (((barOffset - be.firstIndex) % 4) + 4) % 4;
    constexpr int kSteadyBeats = 16;
    // A good section starts on a bar, has a steady rhythm, repeats in the 16 beats
    // that follow (so the loop sounds the same every time) and does not end in a
    // fill. minLowLevel (0..255 of the waveform): a flat quiet track has no rhythm.
    // The start is always looked for with 16 beats, so that the 4 and 8 beat
    // loops start at the same place.
    // Note: BeatUtils::seamJump can rank sections by how much the high band jumps at the
    // loop point, but the waveform measures the highs too roughly (tested against the
    // real audio it picks worse as often as better), so it is not used for now.
    const auto start = BeatUtils::findRepeatingLoopStart(
            be.energies[0], be.energies[1], be.features, residue, section, 30.0f);
    if (!start || *start + loopBeats >= static_cast<int>(be.positions.size())) {
        return kLoopNotFound;
    }

    // The real hits can be a few milliseconds off the grid. A loop placed on the
    // grid would then leak the start of the next hit at its end. Measure where the
    // hits of these 16 beats really are and move both loop points that much.
    double shift = 0.0;
    const double period = be.positions[*start + 1] - be.positions[*start];
    const std::vector<double> loopBeatFrames(be.positions.begin() + *start,
            be.positions.begin() + *start + kSteadyBeats);
    const auto offset = BeatUtils::medianOnsetOffset(be.envelope,
            be.framesPerSample,
            loopBeatFrames,
            0.2 * period,
            0.006 * pTrack->getSampleRate());
    if (offset && std::abs(*offset) >= 0.004 * pTrack->getSampleRate()) {
        shift = *offset;
    }

    for (const CuePointer& pCue : pTrack->getCuePoints()) {
        if (pCue->getHotCue() == hotcueIndex) {
            if (!overwrite) {
                return kLoopSlotOccupied;
            }
            pTrack->removeCue(pCue);
            break;
        }
    }
    const CuePointer pLoop = pTrack->createAndAddCue(mixxx::CueType::Loop,
            hotcueIndex,
            mixxx::audio::FramePos(be.positions[*start] + shift),
            mixxx::audio::FramePos(be.positions[*start + loopBeats] + shift));
    if (!pLoop) {
        return kLoopNotFound;
    }
    pLoop->setLabel(section > 1 ? QStringLiteral("Loop %1 (2nd)").arg(loopBeats)
                                : QStringLiteral("Loop %1").arg(loopBeats));
    kLogger.info() << "cue loop of" << loopBeats << "beats set in hotcue" << (hotcueIndex + 1)
                   << "at" << be.positions[*start] / pTrack->getSampleRate() << "s"
                   << (section > 1 ? "(second section), moved by" : "(first section), moved by")
                   << shift * 1000.0 / pTrack->getSampleRate() << "ms to the real hits";
    return kLoopFound;
}

// Manual request (right click on a hotcue): replaces the cue of that slot
void BpmControl::slotSteadyLoopCue(int loopBeats, int section, double value) {
    if (value <= 0) {
        return;
    }
    const TrackPointer pTrack = getEngineBuffer()->getLoadedTrack();
    if (!pTrack) {
        m_pSteadyLoopStatus->set(kLoopNoBeats);
        return;
    }
    const int hotcueIndex = static_cast<int>(std::lround(m_pSteadyLoopSlot->get()));
    m_pSteadyLoopStatus->set(createSteadyLoopCue(pTrack, hotcueIndex, loopBeats, true, section));
}

// At track load: fills the hotcue chosen in the preferences, only if it is empty
void BpmControl::autoCreateLoopCue(const TrackPointer& pTrack) {
    const int slot = getConfig()->getValue(
            ConfigKey(QStringLiteral("[Controls]"), QStringLiteral("AutoLoopCueSlot")), 0);
    if (slot <= 0) {
        return;
    }
    // 4 beats by default: short loops have the least jump of high frequencies at the loop point
    int beats = getConfig()->getValue(
            ConfigKey(QStringLiteral("[Controls]"), QStringLiteral("AutoLoopCueBeats")), 4);
    if (beats != 4 && beats != 8 && beats != 16) {
        beats = 4;
    }
    const int section = getConfig()->getValue(
                                ConfigKey(QStringLiteral("[Controls]"), QStringLiteral("AutoLoopCueSection")),
                                1) >= 2
            ? 2
            : 1;
    const int status = createSteadyLoopCue(pTrack, slot - 1, beats, false, section);
    m_pSteadyLoopStatus->set(status);
    if (status == kLoopNotFound) {
        kLogger.info() << "no good section of 16 beats found for the auto cue loop";
    } else if (status == kLoopSlotOccupied) {
        kLogger.info() << "hotcue" << slot << "is not empty, auto cue loop not set";
    }
}

// Makes the beat closest to the current play position the start of a bar,
// like "set downbeat" in other DJ software. The beatgrid is left untouched.
void BpmControl::slotBarSetHere(double v) {
    if (v <= 0) {
        return;
    }
    mixxx::BeatsPointer pBeats = m_pBeats;
    const mixxx::audio::FramePos position = frameInfo().currentPosition;
    if (!pBeats || !position.isValid()) {
        return;
    }
    auto next = pBeats->iteratorFrom(position);
    auto prev = next - 1;
    const auto closest = (*next - position) < (position - *prev) ? next : prev;
    const int beatIndex = closest - pBeats->cfirstmarker();
    m_pBarOffset->set(((beatIndex % 4) + 4) % 4);
    saveBarOffset();
}

void BpmControl::slotBarShiftEarlier(double v) {
    if (v > 0) {
        m_pBarOffset->set(std::fmod(m_pBarOffset->get() + 3, 4));
        saveBarOffset();
    }
}

void BpmControl::slotBarShiftLater(double v) {
    if (v > 0) {
        m_pBarOffset->set(std::fmod(m_pBarOffset->get() + 1, 4));
        saveBarOffset();
    }
}

namespace {
// Seconds of audio on each side of the play position that are analysed
constexpr double kFitWindowSeconds = 8.0;

// Detects onsets around `position` using the track's (already computed)
// waveform, trying several frequency bands, and returns the best grid fit:
// the one with the longest run of regular beats (ties: smallest error).
// Different tracks carry the beat in different bands (kick = low, clap or
// hi-hat = high), so no single band works for all of them.
std::optional<BeatUtils::FittedGrid> fitBestBand(
        const TrackPointer& pTrack, mixxx::audio::FramePos position) {
    ConstWaveformPointer pWaveform = pTrack->getWaveform();
    if (!pWaveform || pWaveform->getCompletion() < pWaveform->getDataSize() ||
            pWaveform->getAudioVisualRatio() <= 0) {
        return std::nullopt;
    }
    const double ratio = pWaveform->getAudioVisualRatio(); // frames per visual sample
    const auto sampleRate = pTrack->getSampleRate();
    // Waveform data is interleaved stereo: [2 * i] and [2 * i + 1]
    const int totalVisual = pWaveform->getDataSize() / 2;
    const int centerIndex = static_cast<int>(position.value() / ratio);
    const int halfWindow = static_cast<int>(kFitWindowSeconds * sampleRate / ratio);
    const int first = std::max(0, centerIndex - halfWindow);
    const int last = std::min(totalVisual, centerIndex + halfWindow);
    if (last - first < 16) {
        return std::nullopt;
    }
    // 0: low+mid, 1: high, 2: all bands
    constexpr int kBandCount = 3;
    std::vector<float> envelopes[kBandCount];
    for (auto& e : envelopes) {
        e.resize(last - first);
    }
    for (int i = first; i < last; ++i) {
        const auto& l = pWaveform->get(2 * i).filtered;
        const auto& r = pWaveform->get(2 * i + 1).filtered;
        envelopes[0][i - first] = 0.5f * (static_cast<float>(l.low) + l.mid + r.low + r.mid);
        envelopes[1][i - first] = 0.5f * (static_cast<float>(l.high) + r.high);
        envelopes[2][i - first] = 0.5f * (static_cast<float>(l.all) + r.all);
    }
    std::optional<BeatUtils::FittedGrid> best;
    for (const auto& envelope : envelopes) {
        const auto onsets = BeatUtils::detectOnsets(
                envelope, ratio, mixxx::audio::FramePos(first * ratio), sampleRate);
        const auto fit = BeatUtils::fitConstGridToOnsets(onsets, sampleRate);
        if (fit && (!best || fit->beatCount > best->beatCount)) {
            best = fit;
        }
    }
    return best;
}
} // namespace

// Fits a constant BPM and phase to the longest run of regular onsets found
// around the play position (needs at least 5 consecutive beats).
void BpmControl::slotBeatsFitToDetected(double v) {
    if (v <= 0) {
        return;
    }
    TrackPointer pTrack = getEngineBuffer()->getLoadedTrack();
    const mixxx::audio::FramePos position = frameInfo().currentPosition;
    if (!pTrack || !position.isValid()) {
        return;
    }
    const auto sampleRate = pTrack->getSampleRate();
    const auto fit = fitBestBand(pTrack, position);
    if (!fit) {
        kLogger.info() << "beats_fit_to_detected: no stable run of at least 5 beats found";
        return;
    }
    kLogger.info() << "beats_fit_to_detected: fitted" << fit->beatCount
                   << "beats, BPM" << fit->bpm.value();
    pTrack->trySetBeats(mixxx::Beats::fromConstTempo(sampleRate, fit->firstBeat, fit->bpm));
}

// Keeps the current BPM and only shifts the grid so it lines up with the
// detected onsets around the play position.
void BpmControl::slotBeatsFitPhaseToDetected(double v) {
    if (v <= 0) {
        return;
    }
    TrackPointer pTrack = getEngineBuffer()->getLoadedTrack();
    const mixxx::audio::FramePos position = frameInfo().currentPosition;
    const mixxx::BeatsPointer pBeats = pTrack ? pTrack->getBeats() : nullptr;
    if (!pBeats || !position.isValid()) {
        return;
    }
    const auto fit = fitBestBand(pTrack, position);
    if (!fit) {
        kLogger.info() << "beats_fit_phase_to_detected: no stable run of at least 5 beats found";
        return;
    }
    // Compare the detected beat nearest to the play position with the grid's
    const double period = 60.0 * pTrack->getSampleRate() / fit->bpm.value();
    const double k = std::round((position.value() - fit->firstBeat.value()) / period);
    const mixxx::audio::FramePos detected(fit->firstBeat.value() + k * period);
    const mixxx::audio::FramePos gridBeat = pBeats->findClosestBeat(detected);
    if (!gridBeat.isValid()) {
        return;
    }
    const auto translated = pBeats->tryTranslate(detected - gridBeat);
    if (translated) {
        pTrack->trySetBeats(*translated);
    }
}

namespace {
// Moves the whole beatgrid by half a beat. The index of every beat is kept, so
// the red bar lines (every 4th beat) move together with the beats.
// Works only for constant BPM grids.
void translateHalfBeat(const TrackPointer& pTrack, double xBeats) {
    if (!pTrack) {
        return;
    }
    const mixxx::BeatsPointer pBeats = pTrack->getBeats();
    if (!pBeats) {
        return;
    }
    const auto translated = pBeats->tryTranslateBeats(xBeats);
    if (translated) {
        pTrack->trySetBeats(*translated);
    }
}
} // namespace

void BpmControl::slotTranslateHalfBeatEarlier(double v) {
    if (v > 0) {
        translateHalfBeat(getEngineBuffer()->getLoadedTrack(), -0.5);
    }
}

void BpmControl::slotTranslateHalfBeatLater(double v) {
    if (v > 0) {
        translateHalfBeat(getEngineBuffer()->getLoadedTrack(), 0.5);
    }
}

void BpmControl::trackBeatsUpdated(mixxx::BeatsPointer pBeats) {
    if (kLogger.traceEnabled()) {
        kLogger.trace() << "trackBeatsUpdated" << getGroup()
                        << (pBeats ? pBeats->getBpmInRange(
                                             mixxx::audio::kStartFramePos,
                                             frameInfo().trackEndPosition)
                                   : mixxx::Bpm());
    }
    m_pBeats = pBeats;
    updateLocalBpm();
    resetSyncAdjustment();
    TrackPointer pTrack = getEngineBuffer()->getLoadedTrack();
    m_pBeatsUndoPossible->forceSet(pTrack ? pTrack->canUndoBeatsChange() : 0);
}

void BpmControl::trackBpmLockChanged(bool locked) {
    // This is called by EngineBuffer after receiving Track::bpmLockChanged() signal
    m_pBpmLock->setAndConfirm(locked);
    if (locked) {
        m_pBeatsUndoPossible->forceSet(0);
    } else {
        TrackPointer pTrack = getEngineBuffer()->getLoadedTrack();
        m_pBeatsUndoPossible->forceSet(pTrack ? pTrack->canUndoBeatsChange() : 0);
    }
}

void BpmControl::notifySeek(mixxx::audio::FramePos position) {
    updateBeatDistance(position);
}

void BpmControl::slotBeatsTranslate(double v) {
    if (v <= 0) {
        return;
    }
    TrackPointer pTrack = getEngineBuffer()->getLoadedTrack();
    if (!pTrack) {
        return;
    }
    const mixxx::BeatsPointer pBeats = pTrack->getBeats();
    if (pBeats) {
        const auto currentPosition = frameInfo().currentPosition.toLowerFrameBoundary();
        const auto closestBeat = pBeats->findClosestBeat(currentPosition);
        const mixxx::audio::FrameDiff_t frameOffset = currentPosition - closestBeat;
        const auto translatedBeats = pBeats->tryTranslate(frameOffset);
        if (translatedBeats) {
            pTrack->trySetBeats(*translatedBeats);
        }
    }
}

void BpmControl::slotBeatsTranslateMatchAlignment(double v) {
    if (v <= 0) {
        return;
    }
    TrackPointer pTrack = getEngineBuffer()->getLoadedTrack();
    if (!pTrack) {
        return;
    }
    const mixxx::BeatsPointer pBeats = pTrack->getBeats();
    if (pBeats) {
        // Must reset the user offset *before* calling getPhaseOffset(),
        // otherwise it will always return 0 if sync lock is active.
        m_dUserOffset.setValue(0.0);

        const mixxx::audio::FrameDiff_t frameOffset = -getPhaseOffset(frameInfo().currentPosition);
        const auto translatedBeats = pBeats->tryTranslate(frameOffset);
        if (translatedBeats) {
            pTrack->trySetBeats(*translatedBeats);
        }
    }
}

void BpmControl::slotToggleBpmLock(double v) {
    Q_UNUSED(v);
    const TrackPointer pTrack = getEngineBuffer()->getLoadedTrack();
    if (!pTrack) {
        return;
    }
    bool locked = pTrack->isBpmLocked();
    pTrack->setBpmLocked(!locked);
    // Track emits bpmLockChanged() signal, and EngineBuffer updates the pushbutton
    // by calling trackBpmLockChanged()
}

mixxx::Bpm BpmControl::updateLocalBpm() {
    mixxx::Bpm prevLocalBpm = mixxx::Bpm(m_pLocalBpm->get());
    mixxx::Bpm localBpm;
    const mixxx::BeatsPointer pBeats = m_pBeats;
    const FrameInfo info = frameInfo();
    if (pBeats) {
        if (info.currentPosition.isValid() && info.currentPosition != kInitialPlayPosition) {
            localBpm = pBeats->getBpmAroundPosition(info.currentPosition, kLocalBpmSpan);
            if (!localBpm.isValid()) {
                localBpm = pBeats->getBpmInRange(
                        mixxx::audio::kStartFramePos, info.trackEndPosition);
            }
        }
    }
    if (localBpm != prevLocalBpm) {
        if (kLogger.traceEnabled()) {
            kLogger.trace() << "updateLocalBpm" << getGroup() << localBpm;
        }
        double localBpmValue = mixxx::Bpm::kValueUndefined;
        if (localBpm.isValid()) {
            localBpmValue = localBpm.value();
        }
        m_pLocalBpm->set(localBpmValue);
        slotUpdateEngineBpm(m_pRateRatio->get());
    }
    return localBpm;
}

double BpmControl::updateBeatDistance() {
    return updateBeatDistance(frameInfo().currentPosition);
}

double BpmControl::updateBeatDistance(mixxx::audio::FramePos playpos) {
    double beatDistance = getBeatDistance(playpos);
    m_pThisBeatDistance.set(beatDistance);
    if (!isSynchronized() && m_dUserOffset.getValue() != 0.0) {
        m_dUserOffset.setValue(0.0);
    }
    if (kLogger.traceEnabled()) {
        kLogger.trace() << "updateBeatDistance" << getGroup() << beatDistance;
    }
    return beatDistance;
}

void BpmControl::setTargetBeatDistance(double beatDistance) {
    if (kLogger.traceEnabled()) {
        qDebug() << "setTargetBeatDistance:" << getGroup() << beatDistance;
    }
    m_dSyncTargetBeatDistance.setValue(beatDistance);
}

void BpmControl::updateInstantaneousBpm(double instantaneousBpm) {
    m_dSyncInstantaneousBpm = instantaneousBpm;
}

void BpmControl::resetSyncAdjustment() {
    // Immediately edit the beat distance to reflect the new reality.
    double new_distance = m_pThisBeatDistance.get() + m_dUserOffset.getValue();
    if (kLogger.traceEnabled()) {
        kLogger.trace() << "resetSyncAdjustment:" << getGroup() << new_distance;
    }
    m_pThisBeatDistance.set(new_distance);
    m_dUserOffset.setValue(0.0);
    m_resetSyncAdjustment = true;
}

void BpmControl::collectFeatures(GroupFeatureState* pGroupFeatures, double speed) const {
    // Without a beatgrid we don't know any beat details.
    FrameInfo info = frameInfo();
    if (!info.sampleRate.isValid() || !m_pBeats) {
        return;
    }

    // Get the current position of this deck.
    mixxx::audio::FramePos prevBeatPosition =
            mixxx::audio::FramePos::fromEngineSamplePosMaybeInvalid(
                    m_prevBeat.get());
    mixxx::audio::FramePos nextBeatPosition =
            mixxx::audio::FramePos::fromEngineSamplePosMaybeInvalid(
                    m_nextBeat.get());
    mixxx::audio::FrameDiff_t beatLengthFrames;
    double beatFraction;
    if (getBeatContextNoLookup(info.currentPosition,
                prevBeatPosition,
                nextBeatPosition,
                &beatLengthFrames,
                &beatFraction)) {
        const double rateRatio = m_pRateRatio->get();
        if (rateRatio != 0.0) {
            pGroupFeatures->beat_length = {
                    beatLengthFrames / info.sampleRate.toDouble() / rateRatio,
                    speed / rateRatio};
        }
        pGroupFeatures->beat_fraction_buffer_end = beatFraction;
    }
}

double BpmControl::getRateRatio() const {
    return m_pRateRatio->get();
}
