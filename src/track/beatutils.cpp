#include "track/beatutils.h"

#include <QtDebug>
#include <algorithm>
#include <cmath>

#include "util/math.h"

namespace {

// When ironing the grid for long sequences of const tempo we use
// a 25 ms tolerance because this small of a difference is inaudible
// This is > 2 * 12 ms, the step width of the QM beat detector
constexpr double kMaxSecsPhaseError = 0.025;
// This is set to avoid to use a constant region during an offset shift.
// That happens for instance when the beat instrument changes.
constexpr double kMaxSecsPhaseErrorSum = 0.1;
constexpr int kMaxOutliersCount = 1;
constexpr int kMinRegionBeatCount = 16;

} // namespace

mixxx::Bpm BeatUtils::calculateAverageBpm(int numberOfBeats,
        mixxx::audio::SampleRate sampleRate,
        mixxx::audio::FramePos lowerFrame,
        mixxx::audio::FramePos upperFrame) {
    mixxx::audio::FrameDiff_t frames = upperFrame - lowerFrame;
    DEBUG_ASSERT(frames > 0);
    if (numberOfBeats < 1) {
        return {};
    }
    return mixxx::Bpm(60.0 * numberOfBeats * sampleRate / frames);
}

mixxx::Bpm BeatUtils::calculateBpm(
        const QVector<mixxx::audio::FramePos>& beats,
        mixxx::audio::SampleRate sampleRate) {
    if (beats.size() < 2) {
        return {};
    }

    // If we don't have enough beats for our regular approach, just divide the #
    // of beats by the duration in minutes.
    if (beats.size() < kMinRegionBeatCount) {
        return calculateAverageBpm(beats.size() - 1, sampleRate, beats.first(), beats.last());
    }

    QVector<BeatUtils::ConstRegion> constantRegions =
            retrieveConstRegions(beats, sampleRate);
    return makeConstBpm(constantRegions, sampleRate, nullptr);
}

QVector<BeatUtils::ConstRegion> BeatUtils::retrieveConstRegions(
        const QVector<mixxx::audio::FramePos>& coarseBeats,
        mixxx::audio::SampleRate sampleRate) {
    DEBUG_ASSERT(sampleRate.isValid());
    if (coarseBeats.size() < 2) {
        // Cannot infer a tempo for less than 2 beats
        return {};
    }

    // The QM Beat detector has a step size of 512 frames @ 44100 Hz. This means that
    // Single beats have has a jitter of +- 12 ms around the actual position.
    // Expressed in BPM it means we have for instance steps of these BPM value around 120 BPM
    // 117.454 - 120.185 - 123.046 - 126.048
    // A pure electronic 120.000 BPM track will have many 120,185 BPM beats and a few
    // 117,454 BPM beats to adjust the collected offset.
    // This function irons these adjustment beats by adjusting every beat to the average of
    // a likely constant region.

    // Therefore we loop through the coarse beats and calculate the average beat
    // length from the first beat.
    // A inner loop checks for outliers using the momentary average as beat length.
    // once we have found an average with only single outliers, we store the beats using the
    // current average to adjust them by up to +-12 ms.
    // Than we start with the region from the found beat to the end.

    const mixxx::audio::FrameDiff_t maxPhaseError = kMaxSecsPhaseError * sampleRate;
    const mixxx::audio::FrameDiff_t maxPhaseErrorSum = kMaxSecsPhaseErrorSum * sampleRate;
    int leftIndex = 0;
    int rightIndex = coarseBeats.size() - 1;

    QVector<ConstRegion> constantRegions;
    while (leftIndex < coarseBeats.size() - 1) {
        DEBUG_ASSERT(rightIndex > leftIndex);
        mixxx::audio::FrameDiff_t meanBeatLength =
                (coarseBeats[rightIndex] - coarseBeats[leftIndex]) /
                (rightIndex - leftIndex);
        int outliersCount = 0;
        mixxx::audio::FramePos ironedBeat = coarseBeats[leftIndex];
        mixxx::audio::FrameDiff_t phaseErrorSum = 0;
        int i = leftIndex + 1;
        for (; i <= rightIndex; ++i) {
            ironedBeat += meanBeatLength;
            const mixxx::audio::FrameDiff_t phaseError = ironedBeat - coarseBeats[i];
            phaseErrorSum += phaseError;
            if (fabs(phaseError) > maxPhaseError) {
                outliersCount++;
                if (outliersCount > kMaxOutliersCount ||
                        i == leftIndex + 1) { // the first beat must not be an outlier.
                    // region is not const.
                    break;
                }
            }
            if (fabs(phaseErrorSum) > maxPhaseErrorSum) {
                // we drift away in one direction, the meanBeatLength is not optimal.
                break;
            }
        }
        if (i > rightIndex) {
            // Verify that the first an the last beat are not correction beats in the same direction
            // This would bend meanBeatLength unfavorably away from the optimum.
            mixxx::audio::FrameDiff_t regionBorderError = 0;
            if (rightIndex > leftIndex + 2) {
                const mixxx::audio::FrameDiff_t firstBeatLength =
                        coarseBeats[leftIndex + 1] - coarseBeats[leftIndex];
                const mixxx::audio::FrameDiff_t lastBeatLength =
                        coarseBeats[rightIndex] - coarseBeats[rightIndex - 1];
                regionBorderError = fabs(firstBeatLength + lastBeatLength - (2 * meanBeatLength));
            }
            if (regionBorderError < maxPhaseError / 2) {
                // We have found a constant enough region.
                const mixxx::audio::FramePos firstBeat = coarseBeats[leftIndex];
                // store the regions for the later stages
                constantRegions.append({firstBeat, meanBeatLength});
                // continue with the next region.
                leftIndex = rightIndex;
                rightIndex = coarseBeats.size() - 1;
                continue;
            }
        }
        // Try a by one beat smaller region
        rightIndex--;
    }

    // Add a final region with zero length to mark the end.
    constantRegions.append({coarseBeats.last(), 0});
    return constantRegions;
}

// static
mixxx::Bpm BeatUtils::makeConstBpm(
        const QVector<BeatUtils::ConstRegion>& constantRegions,
        mixxx::audio::SampleRate sampleRate,
        mixxx::audio::FramePos* pFirstBeat) {
    DEBUG_ASSERT(!constantRegions.isEmpty());
    DEBUG_ASSERT(sampleRate.isValid());
    DEBUG_ASSERT(!pFirstBeat || pFirstBeat->isValid());
    // We assume here the track was recorded with an unhear-able static metronome.
    // This metronome is likely at a full BPM.
    // The track may has intros, outros and bridges without detectable beats.
    // In these regions the detected beat might is floating around and is just wrong.
    // The track may also has regions with different rhythm giving instruments. They
    // have a different shape of onsets and introduce a static beat offset.
    // The track may also have break beats or other issues that makes the detector
    // hook onto a beat that is by an integer fraction off the original metronome.

    // This code aims to find the static metronome and a phase offset.

    // Find the longest region somewhere in the middle of the track to start with.
    // At least this region will be have finally correct annotated beats.

    // Note: This function is channel count independent. All sample based values in
    // this functions are based on frames.

    int midRegionIndex = 0;
    mixxx::audio::FrameDiff_t longestRegionLength = 0;
    mixxx::audio::FrameDiff_t longestRegionBeatLength = 0;
    for (int i = 0; i < constantRegions.size() - 1; ++i) {
        mixxx::audio::FrameDiff_t length =
                constantRegions[i + 1].firstBeat - constantRegions[i].firstBeat;
        if (length > longestRegionLength) {
            longestRegionLength = length;
            longestRegionBeatLength = constantRegions[i].beatLength;
            midRegionIndex = i;
        }
        //qDebug() << i << length << constantRegions[i].beatLength;
    }

    if (longestRegionLength == 0) {
        // Could not infer a tempo
        return {};
    }

    int longestRegionNumberOfBeats = static_cast<int>(
            (longestRegionLength / longestRegionBeatLength) + 0.5);
    mixxx::audio::FrameDiff_t longestRegionBeatLengthMin = longestRegionBeatLength -
            ((kMaxSecsPhaseError * sampleRate) / longestRegionNumberOfBeats);
    mixxx::audio::FrameDiff_t longestRegionBeatLengthMax = longestRegionBeatLength +
            ((kMaxSecsPhaseError * sampleRate) / longestRegionNumberOfBeats);

    int startRegionIndex = midRegionIndex;

    // Find a region at the beginning of the track with a similar tempo and phase
    for (int i = 0; i < midRegionIndex; ++i) {
        const mixxx::audio::FrameDiff_t length =
                constantRegions[i + 1].firstBeat - constantRegions[i].firstBeat;
        const int numberOfBeats = static_cast<int>((length / constantRegions[i].beatLength) + 0.5);
        if (numberOfBeats < kMinRegionBeatCount) {
            // Request short regions, too unstable.
            continue;
        }
        const mixxx::audio::FrameDiff_t thisRegionBeatLengthMin = constantRegions[i].beatLength -
                ((kMaxSecsPhaseError * sampleRate) / numberOfBeats);
        const mixxx::audio::FrameDiff_t thisRegionBeatLengthMax = constantRegions[i].beatLength +
                ((kMaxSecsPhaseError * sampleRate) / numberOfBeats);
        // check if the tempo of the longest region is part of the rounding range of this region
        if (longestRegionBeatLength > thisRegionBeatLengthMin &&
                longestRegionBeatLength < thisRegionBeatLengthMax) {
            // Now check if both regions are at the same phase.
            const mixxx::audio::FrameDiff_t newLongestRegionLength =
                    constantRegions[midRegionIndex + 1].firstBeat -
                    constantRegions[i].firstBeat;

            mixxx::audio::FrameDiff_t beatLengthMin = math_max(
                    longestRegionBeatLengthMin, thisRegionBeatLengthMin);
            mixxx::audio::FrameDiff_t beatLengthMax = math_min(
                    longestRegionBeatLengthMax, thisRegionBeatLengthMax);

            const int maxNumberOfBeats =
                    static_cast<int>(round(newLongestRegionLength / beatLengthMin));
            const int minNumberOfBeats =
                    static_cast<int>(round(newLongestRegionLength / beatLengthMax));

            if (minNumberOfBeats != maxNumberOfBeats) {
                // Ambiguous number of beats, find a closer region.
                continue;
            }
            const int numberOfBeats = minNumberOfBeats;
            const mixxx::audio::FrameDiff_t newBeatLength = newLongestRegionLength / numberOfBeats;
            if (newBeatLength > longestRegionBeatLengthMin &&
                    newBeatLength < longestRegionBeatLengthMax) {
                longestRegionLength = newLongestRegionLength;
                longestRegionBeatLength = newBeatLength;
                longestRegionNumberOfBeats = numberOfBeats;
                longestRegionBeatLengthMin = longestRegionBeatLength -
                        ((kMaxSecsPhaseError * sampleRate) / longestRegionNumberOfBeats);
                longestRegionBeatLengthMax = longestRegionBeatLength +
                        ((kMaxSecsPhaseError * sampleRate) / longestRegionNumberOfBeats);
                startRegionIndex = i;
                break;
            }
        }
    }

    // Find a region at the end of the track with similar tempo and phase
    for (int i = constantRegions.size() - 2; i > midRegionIndex; --i) {
        const mixxx::audio::FrameDiff_t length =
                constantRegions[i + 1].firstBeat - constantRegions[i].firstBeat;
        const int numberOfBeats = static_cast<int>((length / constantRegions[i].beatLength) + 0.5);
        if (numberOfBeats < kMinRegionBeatCount) {
            continue;
        }
        const mixxx::audio::FrameDiff_t thisRegionBeatLengthMin = constantRegions[i].beatLength -
                ((kMaxSecsPhaseError * sampleRate) / numberOfBeats);
        const mixxx::audio::FrameDiff_t thisRegionBeatLengthMax = constantRegions[i].beatLength +
                ((kMaxSecsPhaseError * sampleRate) / numberOfBeats);
        if (longestRegionBeatLength > thisRegionBeatLengthMin &&
                longestRegionBeatLength < thisRegionBeatLengthMax) {
            // Now check if both regions are at the same phase.
            const mixxx::audio::FrameDiff_t newLongestRegionLength =
                    constantRegions[i + 1].firstBeat -
                    constantRegions[startRegionIndex].firstBeat;

            mixxx::audio::FrameDiff_t minBeatLength = math_max(
                    longestRegionBeatLengthMin, thisRegionBeatLengthMin);
            mixxx::audio::FrameDiff_t maxBeatLength = math_min(
                    longestRegionBeatLengthMax, thisRegionBeatLengthMax);

            const int maxNumberOfBeats =
                    static_cast<int>(round(newLongestRegionLength / minBeatLength));
            const int minNumberOfBeats =
                    static_cast<int>(round(newLongestRegionLength / maxBeatLength));

            if (minNumberOfBeats != maxNumberOfBeats) {
                // Ambiguous number of beats, find a closer region.
                continue;
            }
            const int numberOfBeats = minNumberOfBeats;
            const mixxx::audio::FrameDiff_t newBeatLength = newLongestRegionLength / numberOfBeats;
            if (newBeatLength > longestRegionBeatLengthMin &&
                    newBeatLength < longestRegionBeatLengthMax) {
                longestRegionLength = newLongestRegionLength;
                longestRegionBeatLength = newBeatLength;
                longestRegionNumberOfBeats = numberOfBeats;
                break;
            }
        }
    }

    longestRegionBeatLengthMin = longestRegionBeatLength -
            ((kMaxSecsPhaseError * sampleRate) / longestRegionNumberOfBeats);
    longestRegionBeatLengthMax = longestRegionBeatLength +
            ((kMaxSecsPhaseError * sampleRate) / longestRegionNumberOfBeats);

    // qDebug() << startRegion << midRegion << constantRegions.size()
    //         << longestRegionLength << "<<<<<<<<<<<<<<<<<<<<<<<<<";

    //qDebug() << "First beat" << constantRegions[startRegion].firstBeat;
    //qDebug() << longestRegionLength << longestRegionNumberOfBeats;

    // Create a const region region form the first beat of the first region to the last beat of the last region.

    const mixxx::Bpm minRoundBpm = mixxx::Bpm(60.0 * sampleRate / longestRegionBeatLengthMax);
    const mixxx::Bpm maxRoundBpm = mixxx::Bpm(60.0 * sampleRate / longestRegionBeatLengthMin);
    const mixxx::Bpm centerBpm = mixxx::Bpm(60.0 * sampleRate / longestRegionBeatLength);

    //qDebug() << "minRoundBpm" << minRoundBpm;
    //qDebug() << "maxRoundBpm" << maxRoundBpm;
    const mixxx::Bpm roundBpm = roundBpmWithinRange(minRoundBpm, centerBpm, maxRoundBpm);
    if (!roundBpm.isValid()) {
        return {};
    }

    if (pFirstBeat) {
        // Move the first beat as close to the start of the track as we can. This is
        // a constant beatgrid so "first beat" only affects the anchor point where
        // bpm adjustments are made.
        // This is a temporary fix, ideally the anchor point for the BPM grid should
        // be the first proper downbeat, or perhaps the CUE point.
        const double roundedBeatLength = 60.0 * sampleRate / roundBpm.value();
        *pFirstBeat = mixxx::audio::FramePos(
                fmod(constantRegions[startRegionIndex].firstBeat.value(),
                        roundedBeatLength));
    }
    return roundBpm;
}

// static
std::optional<mixxx::Bpm> BeatUtils::trySnap(mixxx::Bpm minBpm,
        mixxx::Bpm centerBpm,
        mixxx::Bpm maxBpm,
        double fraction) {
    mixxx::Bpm snapBpm = mixxx::Bpm(round(centerBpm.value() * fraction) / fraction);
    if (snapBpm > minBpm && snapBpm < maxBpm) {
        return snapBpm;
    }
    return std::nullopt;
};

// static
mixxx::Bpm BeatUtils::roundBpmWithinRange(
        mixxx::Bpm minBpm, mixxx::Bpm centerBpm, mixxx::Bpm maxBpm) {
    // If any BPM is invalid, return the centerBpm as-is to avoid
    // unexpected results in the following calculations
    if (!minBpm.isValid() || !centerBpm.isValid() || !maxBpm.isValid()) {
        return centerBpm;
    }

    // First try to snap to a full integer BPM
    std::optional<mixxx::Bpm> snapBpm = trySnap(minBpm, centerBpm, maxBpm, 1.0);
    if (snapBpm) {
        return *snapBpm;
    }

    // 0.5 BPM are only reasonable if the double value is not insane
    // else other factors below are more typical
    if (centerBpm < mixxx::Bpm(85.0)) {
        // this can be actually up to 175 BPM
        // allow halve BPM values
        snapBpm = trySnap(minBpm, centerBpm, maxBpm, 2.0);
        if (snapBpm) {
            return *snapBpm;
        }
    }

    if (centerBpm > mixxx::Bpm(127.0)) {
        // optimize for 2/3 going down to 85
        // else other factors below are more typical
        snapBpm = trySnap(minBpm, centerBpm, maxBpm, 2.0 / 3.0);
        if (snapBpm) {
            return *snapBpm;
        }
    }

    // try to snap to a 1/3 Bpm
    // This covers all sorts of 3/2 and 3/4 multipliers
    snapBpm = trySnap(minBpm, centerBpm, maxBpm, 3.0);
    if (snapBpm) {
        return *snapBpm;
    }

    // try to snap to a 1/12 Bpm
    // This covers all other sorts of typical multipliers
    snapBpm = trySnap(minBpm, centerBpm, maxBpm, 12.0);
    if (snapBpm) {
        return *snapBpm;
    }

    // else give up and use the original BPM value.
    return centerBpm;
}

// static
QVector<mixxx::audio::FramePos> BeatUtils::getBeats(
        const QVector<BeatUtils::ConstRegion>& constantRegions) {
    QVector<mixxx::audio::FramePos> beats;
    for (int i = 0; i < constantRegions.size() - 1; ++i) {
        mixxx::audio::FramePos beat = constantRegions[i].firstBeat;
        constexpr double epsilon = 100; // Protection against tiny beats due rounding
        while (beat < constantRegions[i + 1].firstBeat - epsilon) {
            beats.append(beat);
            beat += constantRegions[i].beatLength;
        }
    }
    if (constantRegions.size() > 0) {
        beats.append(constantRegions.last().firstBeat);
    }
    return beats;
}

// static
mixxx::audio::FramePos BeatUtils::adjustPhase(
        mixxx::audio::FramePos firstBeat,
        mixxx::Bpm bpm,
        mixxx::audio::SampleRate sampleRate,
        const QVector<mixxx::audio::FramePos>& beats) {
    if (!bpm.isValid()) {
        return firstBeat;
    }

    const double beatLength = 60 * sampleRate / bpm.value();
    const mixxx::audio::FramePos startOffset =
            mixxx::audio::FramePos(fmod(firstBeat.value(), beatLength));
    mixxx::audio::FrameDiff_t offsetAdjust = 0;
    double offsetAdjustCount = 0;
    for (const auto& beat : beats) {
        mixxx::audio::FrameDiff_t offset = fmod(beat - startOffset, beatLength);
        if (offset > beatLength / 2) {
            offset -= beatLength;
        }
        if (abs(offset) < (kMaxSecsPhaseError * sampleRate)) {
            offsetAdjust += offset;
            offsetAdjustCount++;
        }
    }
    offsetAdjust /= offsetAdjustCount;
    qDebug() << "adjusting phase by" << offsetAdjust;
    DEBUG_ASSERT(abs(offsetAdjust) < (kMaxSecsPhaseError * sampleRate));

    return firstBeat + offsetAdjust;
}

QVector<mixxx::audio::FramePos> BeatUtils::detectOnsets(
        const std::vector<float>& envelope,
        double framesPerSample,
        mixxx::audio::FramePos origin,
        mixxx::audio::SampleRate sampleRate,
        double minDistanceSecs,
        float localMaxFraction) {
    QVector<mixxx::audio::FramePos> onsets;
    const int n = static_cast<int>(envelope.size());
    if (n < 8 || framesPerSample <= 0 || !sampleRate.isValid()) {
        return onsets;
    }
    // Positive flux of the envelope
    std::vector<float> flux(n, 0.0f);
    for (int i = 1; i < n; ++i) {
        flux[i] = std::max(0.0f, envelope[i] - envelope[i - 1]);
    }
    // Minimum distance between onsets
    const int minDist = std::max(1, static_cast<int>(minDistanceSecs * sampleRate / framesPerSample));
    // Adaptive threshold over a window of ~1 s
    const int half = std::max(2, static_cast<int>(0.5 * sampleRate / framesPerSample));
    int lastPeak = -minDist;
    for (int i = 1; i < n - 1; ++i) {
        if (flux[i] <= 0.0f || flux[i] < flux[i - 1] || flux[i] < flux[i + 1]) {
            continue;
        }
        const int lo = std::max(0, i - half);
        const int hi = std::min(n, i + half + 1);
        double mean = 0.0;
        float localMax = 0.0f;
        for (int j = lo; j < hi; ++j) {
            mean += flux[j];
            localMax = std::max(localMax, flux[j]);
        }
        mean /= (hi - lo);
        // Must stand out from the local average and be a sizeable part of the local maximum
        if (flux[i] < 2.0 * mean || flux[i] < localMaxFraction * localMax) {
            continue;
        }
        if (i - lastPeak < minDist) {
            // keep the stronger one
            if (!onsets.isEmpty() && flux[i] > flux[lastPeak]) {
                onsets.last() = origin + i * framesPerSample;
                lastPeak = i;
            }
            continue;
        }
        onsets.append(origin + i * framesPerSample);
        lastPeak = i;
    }
    return onsets;
}

namespace {

// Greedy chain: starting at onsets[start], follow start + k * period and pick
// the closest onset within tolerance for every k. Returns the chain.
QVector<mixxx::audio::FramePos> buildChain(
        const QVector<mixxx::audio::FramePos>& onsets,
        int start,
        double period,
        double tolerance) {
    QVector<mixxx::audio::FramePos> chain;
    chain.append(onsets[start]);
    double expected = onsets[start].value();
    for (int j = start + 1; j < onsets.size(); ++j) {
        const double next = expected + period;
        if (onsets[j].value() < next - tolerance) {
            continue; // an extra onset between beats, ignore it
        }
        if (onsets[j].value() > next + tolerance) {
            break; // missing beat: the run ends here
        }
        // closest candidate to the expected position
        int best = j;
        for (int k = j + 1; k < onsets.size() &&
                onsets[k].value() <= next + tolerance;
                ++k) {
            if (std::abs(onsets[k].value() - next) < std::abs(onsets[best].value() - next)) {
                best = k;
            }
        }
        chain.append(onsets[best]);
        expected = onsets[best].value();
        j = best;
    }
    return chain;
}

// Least squares: position = first + index * period
void linearFit(const QVector<mixxx::audio::FramePos>& chain, double* pFirst, double* pPeriod) {
    const int n = chain.size();
    double sx = 0, sy = 0, sxx = 0, sxy = 0;
    for (int i = 0; i < n; ++i) {
        const double y = chain[i].value();
        sx += i;
        sy += y;
        sxx += static_cast<double>(i) * i;
        sxy += i * y;
    }
    const double denom = n * sxx - sx * sx;
    *pPeriod = (n * sxy - sx * sy) / denom;
    *pFirst = (sy - *pPeriod * sx) / n;
}

} // namespace

std::optional<BeatUtils::FittedGrid> BeatUtils::fitConstGridToOnsets(
        const QVector<mixxx::audio::FramePos>& onsets,
        mixxx::audio::SampleRate sampleRate,
        int minBeats,
        double minBpm,
        double maxBpm) {
    if (!sampleRate.isValid() || onsets.size() < minBeats) {
        return std::nullopt;
    }
    const double minPeriod = 60.0 * sampleRate / maxBpm;
    const double maxPeriod = 60.0 * sampleRate / minBpm;
    QVector<mixxx::audio::FramePos> bestChain;
    double bestError = 0;
    for (int i = 0; i < onsets.size(); ++i) {
        for (int j = i + 1; j < onsets.size(); ++j) {
            const double period = onsets[j].value() - onsets[i].value();
            if (period < minPeriod) {
                continue;
            }
            if (period > maxPeriod) {
                break;
            }
            // +-3 % of the period, but at least 10 ms
            const double tolerance = std::max(0.03 * period, 0.010 * sampleRate);
            // The first pass uses a looser tolerance because `period` comes from
            // a single pair of onsets and is itself noisy.
            QVector<mixxx::audio::FramePos> chain = buildChain(onsets, i, period, 2 * tolerance);
            if (chain.size() < minBeats) {
                continue;
            }
            // Refit and rebuild with the refined period to cut accumulated drift
            double first, fitPeriod;
            linearFit(chain, &first, &fitPeriod);
            chain = buildChain(onsets, i, fitPeriod, tolerance);
            if (chain.size() < minBeats) {
                continue;
            }
            linearFit(chain, &first, &fitPeriod);
            double error = 0;
            for (int k = 0; k < chain.size(); ++k) {
                const double d = chain[k].value() - (first + k * fitPeriod);
                error += d * d;
            }
            error = std::sqrt(error / chain.size());
            if (chain.size() > bestChain.size() ||
                    (chain.size() == bestChain.size() && error < bestError)) {
                bestChain = chain;
                bestError = error;
            }
        }
    }
    if (bestChain.size() < minBeats) {
        return std::nullopt;
    }
    double first, period;
    linearFit(bestChain, &first, &period);
    double bpmValue = 60.0 * sampleRate / period;
    // Snap to an integer BPM if we are really close to it
    const double rounded = std::round(bpmValue);
    if (std::abs(bpmValue - rounded) < 0.05) {
        bpmValue = rounded;
        // Re-anchor the phase for the snapped period
        const double snappedPeriod = 60.0 * sampleRate / bpmValue;
        double sum = 0;
        for (int k = 0; k < bestChain.size(); ++k) {
            sum += bestChain[k].value() - k * snappedPeriod;
        }
        first = sum / bestChain.size();
    }
    return FittedGrid{mixxx::audio::FramePos(first), mixxx::Bpm(bpmValue), static_cast<int>(bestChain.size())};
}

std::optional<int> BeatUtils::findBarPhase(
        const std::vector<std::vector<float>>& bandEnergies,
        const std::vector<double>& bandWeights,
        int topSteps,
        int windowBeats,
        int minGapBeats) {
    double total[4] = {0, 0, 0, 0};
    double usedWeight = 0;
    for (size_t band = 0; band < bandEnergies.size(); ++band) {
        const auto& energies = bandEnergies[band];
        const double weight = band < bandWeights.size() ? bandWeights[band] : 1.0;
        const int n = static_cast<int>(energies.size());
        if (n < 4 * windowBeats) {
            continue;
        }
        std::vector<float> sorted(energies);
        std::sort(sorted.begin(), sorted.end());
        const float p90 = sorted[static_cast<size_t>(0.9 * (n - 1))];
        if (p90 <= 0.0f) {
            continue;
        }
        // Floor, so that silence does not create huge fake steps
        const double floorValue = 0.01 * p90;
        std::vector<double> e(n);
        for (int i = 0; i < n; ++i) {
            e[i] = std::max<double>(energies[i], floorValue);
        }
        // Prefix sums for the window means
        std::vector<double> prefix(n + 1, 0.0);
        for (int i = 0; i < n; ++i) {
            prefix[i + 1] = prefix[i] + e[i];
        }
        std::vector<double> step(n, 0.0);
        for (int k = windowBeats; k + windowBeats <= n; ++k) {
            const double before = (prefix[k] - prefix[k - windowBeats]) / windowBeats;
            const double after = (prefix[k + windowBeats] - prefix[k]) / windowBeats;
            step[k] = std::abs(std::log(after / before));
        }
        std::vector<int> order(n);
        for (int i = 0; i < n; ++i) {
            order[i] = i;
        }
        std::sort(order.begin(), order.end(), [&](int a, int b) { return step[a] > step[b]; });
        std::vector<int> chosen;
        for (int k : order) {
            if (step[k] <= 0.0) {
                break;
            }
            if (std::all_of(chosen.begin(), chosen.end(), [&](int c) {
                    return std::abs(k - c) >= minGapBeats;
                })) {
                chosen.push_back(k);
            }
            if (static_cast<int>(chosen.size()) >= topSteps) {
                break;
            }
        }
        double votes[4] = {0, 0, 0, 0};
        double sum = 0;
        for (int k : chosen) {
            // The step is measured with a window of several beats, so it can be
            // a beat or two off. For a rise, place it on the first beat that
            // reaches the sustained level of the new section: a small hit or a
            // riser just before a drop must not move the bar line early.
            int at = k;
            bool placed = false;
            const double before = (prefix[k] - prefix[k - windowBeats]) / windowBeats;
            const double after = (prefix[k + windowBeats] - prefix[k]) / windowBeats;
            if (after > before) {
                const int last = std::min(n, k + 8);
                std::vector<double> next(e.begin() + k, e.begin() + last);
                std::nth_element(next.begin(), next.begin() + next.size() / 2, next.end());
                const double level = next[next.size() / 2];
                for (int j = k; j <= std::min(n - 1, k + 3); ++j) {
                    if (e[j] >= 0.9 * level) {
                        at = j;
                        placed = true;
                        break;
                    }
                }
            }
            if (!placed) {
                // Otherwise use the beat with the biggest single-beat jump nearby
                double bestJump = -1.0;
                for (int j = std::max(1, k - 1); j <= std::min(n - 1, k + 1); ++j) {
                    const double jump = std::abs(std::log(e[j] / e[j - 1]));
                    if (jump > bestJump) {
                        bestJump = jump;
                        at = j;
                    }
                }
            }
            votes[at % 4] += step[k];
            sum += step[k];
        }
        if (sum <= 0) {
            continue;
        }
        for (int r = 0; r < 4; ++r) {
            total[r] += weight * votes[r] / sum;
        }
        usedWeight += weight;
    }
    if (usedWeight <= 0) {
        return std::nullopt;
    }
    int best = 0;
    for (int r = 1; r < 4; ++r) {
        if (total[r] > total[best]) {
            best = r;
        }
    }
    double second = 0;
    for (int r = 0; r < 4; ++r) {
        if (r != best) {
            second = std::max(second, total[r]);
        }
    }
    // Clear winner: at least 45 % of the maximum possible vote and 1.5 times the runner up
    if (total[best] < 0.45 * usedWeight || total[best] < 1.5 * second) {
        return std::nullopt;
    }
    return best;
}

std::optional<int> BeatUtils::findFirstSteadyLoopStart(
        const std::vector<float>& lowEnergies,
        const std::vector<float>& allEnergies,
        int startResidue,
        int sustainBeats,
        double lowFraction,
        double allFraction,
        double maxVariation,
        float minLowLevel,
        int fromIndex) {
    const int n = static_cast<int>(std::min(lowEnergies.size(), allEnergies.size()));
    if (n <= sustainBeats || sustainBeats < 1) {
        return std::nullopt;
    }
    const auto percentile90 = [n](const std::vector<float>& values) {
        std::vector<float> sorted(values.begin(), values.begin() + n);
        std::sort(sorted.begin(), sorted.end());
        return sorted[static_cast<size_t>(0.9 * (n - 1))];
    };
    const float lowLimit = std::max(minLowLevel, static_cast<float>(lowFraction) * percentile90(lowEnergies));
    const float allLimit = static_cast<float>(allFraction) * percentile90(allEnergies);
    if (lowLimit <= 0.0f) {
        return std::nullopt;
    }
    const int residue = ((startResidue % 4) + 4) % 4;
    // The loop must end inside the energies, so that its end beat exists
    for (int j = std::max(0, fromIndex); j + sustainBeats < n; ++j) {
        if (j % 4 != residue) {
            continue;
        }
        double sum = 0;
        double sumSquares = 0;
        bool steady = true;
        for (int k = j; k < j + sustainBeats; ++k) {
            if (lowEnergies[k] < lowLimit || allEnergies[k] < allLimit) {
                steady = false;
                break;
            }
            sum += lowEnergies[k];
            sumSquares += static_cast<double>(lowEnergies[k]) * lowEnergies[k];
        }
        if (!steady) {
            continue;
        }
        const double mean = sum / sustainBeats;
        const double variance = std::max(0.0, sumSquares / sustainBeats - mean * mean);
        if (std::sqrt(variance) / mean <= maxVariation) {
            return j;
        }
    }
    return std::nullopt;
}

std::optional<double> BeatUtils::medianOnsetOffset(
        const std::vector<float>& envelope,
        double framesPerSample,
        const std::vector<double>& beatFrames,
        double searchFrames,
        double maxMadFrames) {
    const int n = static_cast<int>(envelope.size());
    if (n < 8 || framesPerSample <= 0 || beatFrames.empty()) {
        return std::nullopt;
    }
    std::vector<float> sorted(envelope);
    std::sort(sorted.begin(), sorted.end());
    const float p90 = sorted[static_cast<size_t>(0.9 * (n - 1))];
    // A beat counts only if there is a clear rise: a fraction of the loud level
    const float minRise = 0.08f * p90;
    const int window = std::max(1, static_cast<int>(searchFrames / framesPerSample));

    std::vector<double> offsets;
    for (const double beat : beatFrames) {
        const double centre = beat / framesPerSample;
        const int lo = std::max(1, static_cast<int>(centre) - window);
        const int hi = std::min(n - 1, static_cast<int>(centre) + window);
        if (hi <= lo) {
            continue;
        }
        float bestRise = 0.0f;
        int bestIndex = -1;
        for (int i = lo; i <= hi; ++i) {
            const float rise = envelope[i] - envelope[i - 1];
            if (rise > bestRise) {
                bestRise = rise;
                bestIndex = i;
            }
        }
        if (bestIndex < 0 || bestRise < minRise) {
            continue;
        }
        const double offset = (bestIndex + 0.5 - centre) * framesPerSample;
        // A peak at the edge of the search window is not a real offset
        if (std::abs(offset) >= 0.9 * searchFrames) {
            continue;
        }
        offsets.push_back(offset);
    }
    // Most of the beats must have a clear onset
    if (offsets.size() < std::max<size_t>(4, beatFrames.size() / 2)) {
        return std::nullopt;
    }
    const auto median = [](std::vector<double> values) {
        std::sort(values.begin(), values.end());
        return values[values.size() / 2];
    };
    const double med = median(offsets);
    std::vector<double> deviations;
    deviations.reserve(offsets.size());
    for (const double o : offsets) {
        deviations.push_back(std::abs(o - med));
    }
    if (median(deviations) > maxMadFrames) {
        return std::nullopt;
    }
    return med;
}

namespace {
double vectorNorm(const std::vector<float>& v) {
    double sum = 0;
    for (const float x : v) {
        sum += static_cast<double>(x) * x;
    }
    return std::sqrt(sum);
}

// Mean relative difference between the `n` beats from `start` and the `n` beats after them
double repeatDistance(const std::vector<std::vector<float>>& features, int start, int n) {
    double total = 0;
    for (int k = 0; k < n; ++k) {
        const auto& a = features[start + k];
        const auto& b = features[start + n + k];
        double diff = 0;
        for (size_t i = 0; i < a.size(); ++i) {
            const double d = static_cast<double>(a[i]) - b[i];
            diff += d * d;
        }
        total += std::sqrt(diff) / (0.5 * (vectorNorm(a) + vectorNorm(b)) + 1e-9);
    }
    return total / n;
}

// How much busier the last 2 beats are than the rest of the loop (above 1: a fill or a riser)
double endFill(const std::vector<std::vector<float>>& features, int start, int n) {
    double last = 0;
    double rest = 0;
    for (int k = 0; k < n; ++k) {
        (k >= n - 2 ? last : rest) += vectorNorm(features[start + k]);
    }
    return (last / 2.0) / std::max(rest / (n - 2), 1e-9);
}
} // namespace

std::optional<int> BeatUtils::findRepeatingLoopStart(
        const std::vector<float>& lowEnergies,
        const std::vector<float>& allEnergies,
        const std::vector<std::vector<float>>& beatFeatures,
        int startResidue,
        int sectionNumber,
        float minLowLevel,
        const std::function<double(int)>& seamJump,
        double maxSeamJump) {
    constexpr int kBeats = 16;
    const int n = static_cast<int>(
            std::min({lowEnergies.size(), allEnergies.size(), beatFeatures.size()}));
    if (sectionNumber < 1 || n < 2 * kBeats + 1) {
        return std::nullopt;
    }
    // A section repeats cleanly if the next 16 beats differ by at most 20 % and
    // it does not end in a fill (the last two beats at most 25 % busier)
    constexpr double kMaxDistance = 0.20;
    constexpr double kMaxFill = 1.25;
    std::vector<int> clean; // good sections whose loop point is smooth in the high band
    std::vector<int> all;   // every good section
    int from = 0;
    while (static_cast<int>(clean.size()) < sectionNumber) {
        const auto start = findFirstSteadyLoopStart(lowEnergies,
                allEnergies,
                startResidue,
                kBeats,
                0.45,
                0.4,
                0.45,
                minLowLevel,
                from);
        // the following 16 beats are needed to check that the loop repeats
        if (!start || *start + 2 * kBeats > n) {
            break;
        }
        if (repeatDistance(beatFeatures, *start, kBeats) <= kMaxDistance &&
                endFill(beatFeatures, *start, kBeats) <= kMaxFill) {
            all.push_back(*start);
            if (!seamJump || seamJump(*start) <= maxSeamJump) {
                clean.push_back(*start);
            }
            from = *start + kBeats; // the next section starts after this one
        } else {
            from = *start + 4;
        }
    }
    if (static_cast<int>(clean.size()) >= sectionNumber) {
        return clean[sectionNumber - 1];
    }
    // Not enough sections with a smooth loop point: use the good ones anyway
    if (static_cast<int>(all.size()) >= sectionNumber) {
        return all[sectionNumber - 1];
    }
    return std::nullopt;
}

double BeatUtils::seamJump(const std::vector<float>& envelope,
        double framesPerSample,
        double startFrame,
        double endFrame,
        double windowFrames) {
    const int n = static_cast<int>(envelope.size());
    const int window = std::max(1, static_cast<int>(windowFrames / framesPerSample));
    const int end = static_cast<int>(endFrame / framesPerSample);
    const int start = static_cast<int>(startFrame / framesPerSample);
    if (framesPerSample <= 0 || end - window < 0 || end > n || start < 0 || start + window > n) {
        return 0.0;
    }
    double before = 0;
    double after = 0;
    for (int i = 0; i < window; ++i) {
        before += envelope[end - window + i];
        after += envelope[start + i];
    }
    before /= window;
    after /= window;
    // A small constant so that two near-silent sides do not look like a jump
    return std::abs(before - after) / (before + after + 4.0);
}
