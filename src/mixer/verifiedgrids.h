#pragma once

#include <QJsonObject>
#include <QString>

#include "track/track_decl.h"

/// The beat grids the user has checked, kept in a JSON file to be compared with what the
/// analyzer does (the data of a study, the app itself never reads them back into the
/// library). One entry per file:
///
///  - `reference`: the grid the track had the first time the beat grid editor was opened
///    for it, never replaced. It is the automatic one only if it had not been adjusted
///    before;
///  - `verified`: the grid the user said is right, or null;
///  - `changed`: whether the two differ (a grid confirmed as it was also counts).
///
/// A grid is stored as the library stores it (`beats` in base64, with its two version
/// strings), plus readable numbers. A file that cannot be read is never overwritten.
class VerifiedGrids {
  public:
    enum class Status {
        Error = -1,
        NotVerified = 0,
        Verified = 1,
        /// verified once, but the grid is not that one any more
        Changed = 2,
    };

    explicit VerifiedGrids(const QString& path);

    /// Remembers the grid as the track's reference, if it has none yet
    bool keepReference(const TrackPointer& pTrack, int barOffset);
    bool verify(const TrackPointer& pTrack, int barOffset);
    bool remove(const TrackPointer& pTrack);
    Status status(const TrackPointer& pTrack, int barOffset) const;
    /// How many tracks have a verified grid
    int count() const;

  private:
    /// false if the file exists but cannot be understood
    bool read(QJsonObject* pRoot) const;
    bool write(const QJsonObject& root) const;

    const QString m_path;
};
