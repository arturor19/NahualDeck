#include "mixer/verifiedgrids.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSaveFile>
#include <QtDebug>

#include "track/beats.h"
#include "track/track.h"

namespace {

const QString kTracks = QStringLiteral("tracks");
const QString kLocation = QStringLiteral("location");
const QString kReference = QStringLiteral("reference");
const QString kVerified = QStringLiteral("verified");
const QString kBeats = QStringLiteral("beats");
const QString kBarOffset = QStringLiteral("bar_offset");

/// The grid as it is now, or an empty object if the track has none
QJsonObject snapshot(const TrackPointer& pTrack, int barOffset) {
    const mixxx::BeatsPointer pBeats = pTrack ? pTrack->getBeats() : nullptr;
    const double sampleRate = pTrack ? pTrack->getSampleRate().toDouble() : 0.0;
    if (!pBeats || sampleRate <= 0) {
        return {};
    }
    const mixxx::Bpm bpm = pBeats->getBpmInRange(mixxx::audio::kStartFramePos,
            mixxx::audio::FramePos(pTrack->getDuration() * sampleRate));
    return {{kBeats, QString::fromLatin1(pBeats->toByteArray().toBase64())},
            {QStringLiteral("version"), pBeats->getVersion()},
            {QStringLiteral("sub_version"), pBeats->getSubVersion()},
            {QStringLiteral("bpm"), bpm.isValid() ? bpm.value() : 0.0},
            {QStringLiteral("first_marker_ms"),
                    pBeats->cfirstmarker()->value() / sampleRate * 1000.0},
            {kBarOffset, barOffset},
            {QStringLiteral("bpm_locked"), pTrack->isBpmLocked()},
            {QStringLiteral("at"), QDateTime::currentDateTimeUtc().toString(Qt::ISODate)}};
}

bool sameGrid(const QJsonObject& first, const QJsonObject& second) {
    return first.value(kBeats) == second.value(kBeats) &&
            first.value(kBarOffset).toInt() == second.value(kBarOffset).toInt();
}

int indexOf(const QJsonArray& tracks, const QString& location) {
    for (int i = 0; i < tracks.size(); ++i) {
        if (tracks[i].toObject().value(kLocation).toString() == location) {
            return i;
        }
    }
    return -1;
}

QJsonObject newEntry(const TrackPointer& pTrack, const QJsonObject& reference) {
    return {{kLocation, pTrack->getLocation()},
            {QStringLiteral("file"), QFileInfo(pTrack->getLocation()).fileName()},
            {QStringLiteral("title"), pTrack->getTitle()},
            {QStringLiteral("artist"), pTrack->getArtist()},
            {QStringLiteral("duration_s"), pTrack->getDuration()},
            {QStringLiteral("sample_rate"), pTrack->getSampleRate().toDouble()},
            {kReference, reference},
            {kVerified, QJsonValue::Null}};
}

} // namespace

VerifiedGrids::VerifiedGrids(const QString& path)
        : m_path(path) {
}

bool VerifiedGrids::read(QJsonObject* pRoot) const {
    *pRoot = QJsonObject{{QStringLiteral("format"), 1}, {kTracks, QJsonArray()}};
    QFile file(m_path);
    if (!file.exists()) {
        return true;
    }
    if (!file.open(QIODevice::ReadOnly)) {
        qWarning() << "VerifiedGrids: cannot read" << m_path;
        return false;
    }
    const QJsonDocument document = QJsonDocument::fromJson(file.readAll());
    if (!document.isObject() || !document.object().value(kTracks).isArray()) {
        qWarning() << "VerifiedGrids: not understood, left as it is:" << m_path;
        return false;
    }
    *pRoot = document.object();
    return true;
}

bool VerifiedGrids::write(const QJsonObject& root) const {
    QDir().mkpath(QFileInfo(m_path).absolutePath());
    // the old file stays until the new one is complete
    QSaveFile file(m_path);
    const QByteArray data = QJsonDocument(root).toJson();
    if (!file.open(QIODevice::WriteOnly) || file.write(data) != data.size() || !file.commit()) {
        qWarning() << "VerifiedGrids: cannot write" << m_path << file.errorString();
        return false;
    }
    return true;
}

bool VerifiedGrids::keepReference(const TrackPointer& pTrack, int barOffset) {
    const QJsonObject now = snapshot(pTrack, barOffset);
    QJsonObject root;
    if (now.isEmpty() || !read(&root)) {
        return false;
    }
    QJsonArray tracks = root.value(kTracks).toArray();
    if (indexOf(tracks, pTrack->getLocation()) >= 0) {
        return true;
    }
    tracks.append(newEntry(pTrack, now));
    root.insert(kTracks, tracks);
    return write(root);
}

bool VerifiedGrids::verify(const TrackPointer& pTrack, int barOffset) {
    const QJsonObject now = snapshot(pTrack, barOffset);
    QJsonObject root;
    if (now.isEmpty() || !read(&root)) {
        return false;
    }
    QJsonArray tracks = root.value(kTracks).toArray();
    int index = indexOf(tracks, pTrack->getLocation());
    if (index < 0) {
        index = tracks.size();
        tracks.append(newEntry(pTrack, now));
    }
    QJsonObject entry = tracks[index].toObject();
    entry.insert(kVerified, now);
    entry.insert(QStringLiteral("changed"), !sameGrid(entry.value(kReference).toObject(), now));
    tracks[index] = entry;
    root.insert(kTracks, tracks);
    return write(root);
}

bool VerifiedGrids::remove(const TrackPointer& pTrack) {
    QJsonObject root;
    if (!pTrack || !read(&root)) {
        return false;
    }
    QJsonArray tracks = root.value(kTracks).toArray();
    const int index = indexOf(tracks, pTrack->getLocation());
    if (index < 0) {
        return true;
    }
    // the reference stays
    QJsonObject entry = tracks[index].toObject();
    entry.insert(kVerified, QJsonValue::Null);
    entry.remove(QStringLiteral("changed"));
    tracks[index] = entry;
    root.insert(kTracks, tracks);
    return write(root);
}

VerifiedGrids::Status VerifiedGrids::status(const TrackPointer& pTrack, int barOffset) const {
    QJsonObject root;
    if (!read(&root)) {
        return Status::Error;
    }
    if (!pTrack) {
        return Status::NotVerified;
    }
    const QJsonArray tracks = root.value(kTracks).toArray();
    const int index = indexOf(tracks, pTrack->getLocation());
    if (index < 0 || !tracks[index].toObject().value(kVerified).isObject()) {
        return Status::NotVerified;
    }
    return sameGrid(tracks[index].toObject().value(kVerified).toObject(),
                   snapshot(pTrack, barOffset))
            ? Status::Verified
            : Status::Changed;
}

int VerifiedGrids::count() const {
    QJsonObject root;
    if (!read(&root)) {
        return 0;
    }
    int verified = 0;
    const QJsonArray tracks = root.value(kTracks).toArray();
    for (const auto& track : tracks) {
        verified += track.toObject().value(kVerified).isObject() ? 1 : 0;
    }
    return verified;
}
