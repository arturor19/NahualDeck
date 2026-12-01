#pragma once

#include <QByteArray>
#include <QList>
#include <QString>
#include <QStringList>
#include <optional>

#include "library/prep/trackprep.h"

namespace mixxx {

/// The XML file rekordbox can import a collection and a playlist from
/// ([Preferences] > [Bridge] > Imported Library), as AlphaTheta describes it in
/// https://rekordbox.com/en/support/developer/ ("xml format list").
///
/// It carries the beat grid with the number of each beat in its bar, the main cue as a
/// memory cue, the hot cues and the loops. Intro, outro and colors are not written: the
/// description has nothing equivalent.
struct RekordboxTrack {
    TrackPrep prep;
    qint64 sizeBytes{0};
};

struct RekordboxXml {
    QByteArray data;
    /// Files whose bar line was never set by hand: the 1 may be on another beat than on
    /// the screen
    QStringList barNotSet;
    /// Files without a beat grid: rekordbox gets only their cues
    QStringList withoutGrid;
};

/// The address rekordbox expects for `file` in `folder`. `folder` is the full path as
/// seen by the computer that runs rekordbox: "E:\Music" on Windows, "/Volumes/USB/Music"
/// on a Mac. Empty if the folder is not a full path.
QString rekordboxLocation(const QString& folder, const QString& file);

/// Nothing if `folder` is not a full path or a grid cannot be read
std::optional<RekordboxXml> writeRekordboxXml(const QList<RekordboxTrack>& tracks,
        const QString& folder,
        const QString& playlistName,
        const QString& productVersion);

} // namespace mixxx
