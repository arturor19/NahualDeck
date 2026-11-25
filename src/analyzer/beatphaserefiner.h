#pragma once

#include <QString>
#include <memory>
#include <optional>
#include <vector>

#include "audio/frame.h"
#include "audio/types.h"
#include "track/beats.h"
#include "util/types.h"

class FFTReal;

namespace mixxx {

struct BeatPhaseRefinerParams {
    int windowBeats = 32;     // beats evaluated together
    int stepBeats = 16;       // hop between windows
    double maxShiftFraction = 0.2; // search range, in beat lengths
    double ambiguousFraction = 0.19; // shifts beyond this are ignored
    double evidenceThreshold = 2.5;  // z-score under which a window does not vote
    double switchPenalty = 12.0;     // cost of changing the phase
    double deadZoneSecs = 0.006;     // corrections below this are ignored
    int rampBeats = 4;               // beats used to blend two sections
    // Half beat error: the grid is on the off-beat (typically the hi-hats) while
    // kick and mids agree that the beat is half a beat away.
    double halfBeatMinFraction = 0.4; // |phase| in beats from which a band is "off by half a beat"
    double halfBeatMinZ = 3.0;        // minimum evidence of the phase peak
    int halfBeatMinBeats = 96;        // shortest track the check is done for
};

/// Refines the phase of a constant tempo beatgrid produced by the beat
/// detector, using the onsets of the low frequency band (kick drum).
///
/// While the track is analyzed, `processStereo()` builds an onset strength
/// signal ("flux"). When the analysis is done, `refine()` checks for every
/// section of the track how much the grid is off against the kick onsets and
/// moves it. Different sections may need different corrections, so a
/// Viterbi segmentation with a switching penalty is used: the phase only
/// changes when the evidence is clear. Short or weak evidence is ignored.
class BeatPhaseRefiner {
  public:
    static constexpr int kWindowFrames = 1024;
    static constexpr int kHopFrames = 64;

    using Params = BeatPhaseRefinerParams;

    struct Section {
        int startBeat; // inclusive
        int endBeat;   // exclusive
        double shiftFrames;
    };

    BeatPhaseRefiner();
    ~BeatPhaseRefiner();

    void initialize(audio::SampleRate sampleRate);
    /// Interleaved stereo samples
    void processStereo(const CSAMPLE* pIn, SINT numFrames);

    const std::vector<float>& flux() const {
        return m_flux;
    }
    const std::vector<float>& fluxMid() const {
        return m_fluxMid;
    }

    /// Detects a grid that is half a beat off: kick (low band) and mids both
    /// peak half a beat away from the grid in most of the track. Returns the
    /// shift in frames to apply to the first beat, or nullopt if the grid is fine.
    static std::optional<double> findHalfBeatShift(const std::vector<float>& fluxLow,
            const std::vector<float>& fluxMid,
            audio::SampleRate sampleRate,
            double bpm,
            double firstBeatFrame,
            int beatCount,
            const Params& params = Params());

    /// Pure function, easy to test: finds the sections of a constant grid
    /// and their phase corrections. Sections with no correction have a shift of 0.
    static std::vector<Section> findSections(const std::vector<float>& flux,
            audio::SampleRate sampleRate,
            double bpm,
            double firstBeatFrame,
            int beatCount,
            const Params& params = Params());

    /// Applies the sections to a constant grid. Returns the original pointer if
    /// nothing has to change.
    static BeatsPointer applySections(const BeatsPointer& pBeats,
            const std::vector<Section>& sections,
            audio::SampleRate sampleRate,
            double bpm,
            double firstBeatFrame,
            int beatCount,
            int rampBeats,
            const QString& subVersion,
            bool forceApply = false);

    /// Convenience: findSections + applySections for a track analyzed up to `frameCount`.
    BeatsPointer refine(const BeatsPointer& pBeats,
            SINT frameCount,
            const QString& subVersion) const;

  private:
    void processWindow(const double* pWindow);

    audio::SampleRate m_sampleRate;
    std::unique_ptr<FFTReal> m_pFft;
    std::vector<double> m_hann;
    std::vector<double> m_pending;
    std::vector<double> m_mag;
    std::vector<double> m_prevLogMag;
    std::vector<double> m_input;
    int m_binLow;
    int m_binHigh;
    int m_binMidLow;
    int m_binMidHigh;
    std::vector<double> m_prevLogMagMid;
    bool m_hasPrev;
    std::vector<float> m_flux;
    std::vector<float> m_fluxMid;
};

} // namespace mixxx
