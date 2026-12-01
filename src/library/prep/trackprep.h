#pragma once

#include <QByteArray>
#include <QJsonObject>
#include <QList>
#include <QString>
#include <optional>

#include "audio/frame.h"
#include "audio/types.h"
#include "track/cueinfo.h"
#include "track/track_decl.h"
#include "util/color/rgbcolor.h"

namespace mixxx {

/// The preparation of one track, to take it to another NahualDeck (phone or computer):
/// beat grid, where the bar starts, BPM lock, main cue, hot cues, loops, intro and outro.
/// It is also what the exports to other DJ programs are made from.
///
/// Positions are in audio frames, as the engine keeps them, so nothing is rounded. They
/// only mean the same on the other side if it decodes the file in the same way.
struct TrackPrep {
    struct CuePoint {
        CueType type{CueType::Invalid};
        int hotCue{-1}; // -1: not a hot cue
        audio::FramePos start;
        audio::FramePos end; // invalid for a point
        QString label;
        RgbColor::code_t color{0};

        bool operator==(const CuePoint& other) const;
    };

    // which file it belongs to
    QString file; // plain file name, without folders
    QString title;
    QString artist;
    double durationSeconds{0};
    int sampleRate{0};

    // empty if the track has no beat grid
    QByteArray beats;
    QString beatsVersion;
    QString beatsSubVersion;
    /// The bar line as the user left it, as kept in the settings under [BarOffset].
    /// Empty if it was never set by hand: it is then detected again.
    QString barLine;
    bool bpmLocked{false};

    audio::FramePos mainCue;
    QList<CuePoint> cues;

    /// `barLine` is the [BarOffset] setting of the track, empty if there is none
    static std::optional<TrackPrep> fromTrack(const TrackPointer& pTrack, const QString& barLine);

    /// Whether the two would prepare the track in the same way (names are not compared)
    bool samePreparation(const TrackPrep& other) const;

    /// Puts this preparation on `pTrack`, replacing its grid and cues. Either all of it
    /// or nothing: returns why it could not be done, or an empty string. The caller
    /// stores `barLine` in the settings of the track.
    QString applyTo(const TrackPointer& pTrack) const;

    QJsonObject toJson() const;
    /// Nothing if a field is missing or makes no sense. A file name that points outside
    /// the folder of the export is refused.
    static std::optional<TrackPrep> fromJson(const QJsonObject& json);
};

/// The text of the file that goes with an export
QByteArray serializePreparations(const QList<TrackPrep>& tracks);
/// Nothing if it is not such a file, comes from a newer version or any track in it is wrong
std::optional<QList<TrackPrep>> parsePreparations(const QByteArray& data);

} // namespace mixxx
