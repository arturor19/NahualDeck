#pragma once

#include <QVector>
#include <functional>
#include <optional>
#include <vector>

#include "audio/frame.h"
#include "track/bpm.h"

class BeatUtils {
  public:
    struct ConstRegion {
        mixxx::audio::FramePos firstBeat;
        mixxx::audio::FrameDiff_t beatLength;
    };

    static mixxx::Bpm calculateBpm(const QVector<mixxx::audio::FramePos>& beats,
            mixxx::audio::SampleRate sampleRate);

    static QVector<ConstRegion> retrieveConstRegions(
            const QVector<mixxx::audio::FramePos>& coarseBeats,
            mixxx::audio::SampleRate sampleRate);

    static mixxx::Bpm calculateAverageBpm(int numberOfBeats,
            mixxx::audio::SampleRate sampleRate,
            mixxx::audio::FramePos lowerFrame,
            mixxx::audio::FramePos upperFrame);

    static mixxx::Bpm makeConstBpm(
            const QVector<ConstRegion>& constantRegions,
            mixxx::audio::SampleRate sampleRate,
            mixxx::audio::FramePos* pFirstBeat);

    static mixxx::audio::FramePos adjustPhase(
            mixxx::audio::FramePos firstBeat,
            mixxx::Bpm bpm,
            mixxx::audio::SampleRate sampleRate,
            const QVector<mixxx::audio::FramePos>& beats);

    static QVector<mixxx::audio::FramePos> getBeats(const QVector<ConstRegion>& constantRegions);

    static std::optional<mixxx::Bpm> trySnap(mixxx::Bpm minBpm,
            mixxx::Bpm centerBpm,
            mixxx::Bpm maxBpm,
            double fraction);

    /// Result of fitting a constant tempo grid to a run of detected onsets.
    struct FittedGrid {
        mixxx::audio::FramePos firstBeat; // position of the first onset of the run
        mixxx::Bpm bpm;
        int beatCount; // number of consecutive onsets used for the fit
    };

    /// Detects onset positions (in frames) from an amplitude envelope.
    /// `envelope` is sampled every `framesPerSample` audio frames and starts
    /// at `origin`. Uses the positive flux with an adaptive local threshold.
    static QVector<mixxx::audio::FramePos> detectOnsets(
            const std::vector<float>& envelope,
            double framesPerSample,
            mixxx::audio::FramePos origin,
            mixxx::audio::SampleRate sampleRate,
            double minDistanceSecs = 0.25,
            float localMaxFraction = 0.35f);

    /// Finds the longest run of at least `minBeats` consecutive onsets with a
    /// stable interval (BPM between minBpm and maxBpm) and fits a constant
    /// grid to it with least squares. Returns nullopt if there is no such run.
    static std::optional<FittedGrid> fitConstGridToOnsets(
            const QVector<mixxx::audio::FramePos>& onsets,
            mixxx::audio::SampleRate sampleRate,
            int minBeats = 5,
            double minBpm = 70.0,
            double maxBpm = 180.0);

    /// Finds which beat of a 4 beat bar is the first one ("downbeat").
    /// Section changes (breakdowns, drops, new instruments) happen at the start
    /// of a bar, so the strongest changes in energy vote for a position modulo 4.
    /// `bandEnergies` holds, for each band (e.g. low and all), the energy of
    /// consecutive beats. Returns the residue r (0..3) so that the index of a
    /// bar start is r modulo 4, or nullopt if the vote is not clear.
    static std::optional<int> findBarPhase(
            const std::vector<std::vector<float>>& bandEnergies,
            const std::vector<double>& bandWeights = {},
            int topSteps = 12,
            int windowBeats = 4,
            int minGapBeats = 8);


    /// Finds the first beat from which `sustainBeats` consecutive beats have a
    /// steady rhythm: the low band and the whole signal are present in every beat
    /// (at least `lowFraction` / `allFraction` of the 90th percentile energy of the
    /// track) and the low band does not vary much. Only beats whose index modulo 4
    /// is `startResidue` are considered, so that the loop starts on a bar.
    /// `minLowLevel` is an absolute minimum of the low band, so that a quiet or
    /// flat track is not taken for a steady rhythm.
    /// Returns the index into the energies, or nullopt if there is no such tramo.
    static std::optional<int> findFirstSteadyLoopStart(
            const std::vector<float>& lowEnergies,
            const std::vector<float>& allEnergies,
            int startResidue,
            int sustainBeats = 16,
            double lowFraction = 0.45,
            double allFraction = 0.4,
            double maxVariation = 0.45,
            float minLowLevel = 0.0f,
            int fromIndex = 0);

    /// Finds the start of the n-th section (1 = first, 2 = second) that makes a
    /// good loop of 16 beats: it starts on a bar, has a steady rhythm (see
    /// findFirstSteadyLoopStart), repeats in the 16 beats that follow (so the loop
    /// sounds the same every time) and does not end in a fill or a riser.
    /// `beatFeatures` holds, for every beat, the same number of values describing
    /// its sound (for instance the low, mid and high band energy of every sixteenth).
    /// If `seamJump(start)` is given (the jump of the high band at the loop point
    /// for a section starting at that beat), sections whose jump is above
    /// `maxSeamJump` are skipped; if there are not enough of them, the sections that
    /// jump are used anyway. Returns the index of the first beat of the section, or nullopt.
    static std::optional<int> findRepeatingLoopStart(
            const std::vector<float>& lowEnergies,
            const std::vector<float>& allEnergies,
            const std::vector<std::vector<float>>& beatFeatures,
            int startResidue,
            int sectionNumber,
            float minLowLevel = 0.0f,
            const std::function<double(int)>& seamJump = nullptr,
            double maxSeamJump = 0.35);

    /// How much the level of an envelope jumps at the point where a loop goes
    /// from its end back to its start: the mean of the `windowFrames` before
    /// `endFrame` against the mean of the `windowFrames` after `startFrame`.
    /// 0 means the same level (the cut goes unnoticed), values close to 1 mean
    /// that one side is much louder. Use it on the high band: a cymbal, an open
    /// hi-hat or a reverb tail that is cut at the loop point is easy to hear.
    static double seamJump(const std::vector<float>& envelope,
            double framesPerSample,
            double startFrame,
            double endFrame,
            double windowFrames);

    /// How far the real onsets are from the beat positions, measured on an
    /// amplitude envelope (one value every `framesPerSample` frames). For every
    /// beat the strongest rise within `searchFrames` is taken; the median of those
    /// offsets is returned (negative: the sound comes before the beat), or nullopt
    /// if the onsets are not clear or not consistent (MAD above `maxMadFrames`).
    static std::optional<double> medianOnsetOffset(
            const std::vector<float>& envelope,
            double framesPerSample,
            const std::vector<double>& beatFrames,
            double searchFrames,
            double maxMadFrames);

    static mixxx::Bpm roundBpmWithinRange(
            mixxx::Bpm minBpm, mixxx::Bpm centerBpm, mixxx::Bpm maxBpm);
};

Q_DECLARE_TYPEINFO(BeatUtils::ConstRegion, Q_PRIMITIVE_TYPE);
