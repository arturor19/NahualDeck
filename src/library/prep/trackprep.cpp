#include "library/prep/trackprep.h"

#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <algorithm>
#include <cmath>
#include <tuple>

#include "track/beats.h"
#include "track/cue.h"
#include "track/track.h"

namespace mixxx {

namespace {

const QString kFormat = QStringLiteral("nahualdeck-prep");
constexpr int kVersion = 1;
constexpr int kMaxHotCues = 64;
// the same file decoded twice may differ by a little at the end
constexpr double kDurationToleranceSeconds = 0.5;

/// The cues the user works with. The main cue goes apart, and the range of audible
/// sound belongs to the analysis.
bool isUserCue(CueType type) {
    return type == CueType::HotCue || type == CueType::Loop || type == CueType::Jump ||
            type == CueType::Intro || type == CueType::Outro;
}

QJsonValue toJsonPosition(audio::FramePos position) {
    return position.isValid() ? QJsonValue(position.value()) : QJsonValue(QJsonValue::Null);
}

std::optional<audio::FramePos> positionFromJson(const QJsonValue& value) {
    if (value.isNull()) {
        return audio::kInvalidFramePos;
    }
    if (!value.isDouble() || !std::isfinite(value.toDouble())) {
        return std::nullopt;
    }
    return audio::FramePos(value.toDouble());
}

bool isPlainFileName(const QString& name) {
    return !name.isEmpty() && name != QStringLiteral(".") && name != QStringLiteral("..") &&
            !name.contains(QLatin1Char('/')) && !name.contains(QLatin1Char('\\')) &&
            !name.contains(QChar(0));
}

auto sortKey(const TrackPrep::CuePoint& cue) {
    return std::make_tuple(static_cast<int>(cue.type),
            cue.hotCue,
            cue.start.isValid() ? cue.start.value() : -1.0,
            cue.end.isValid() ? cue.end.value() : -1.0,
            cue.label,
            cue.color);
}

QList<TrackPrep::CuePoint> sorted(QList<TrackPrep::CuePoint> cues) {
    std::sort(cues.begin(), cues.end(), [](const auto& first, const auto& second) {
        return sortKey(first) < sortKey(second);
    });
    return cues;
}

} // namespace

bool TrackPrep::CuePoint::operator==(const CuePoint& other) const {
    return sortKey(*this) == sortKey(other);
}

std::optional<TrackPrep> TrackPrep::fromTrack(
        const TrackPointer& pTrack, const QString& barLine) {
    if (!pTrack || !pTrack->getSampleRate().isValid()) {
        return std::nullopt;
    }
    TrackPrep prep;
    prep.file = QFileInfo(pTrack->getLocation()).fileName();
    prep.title = pTrack->getTitle();
    prep.artist = pTrack->getArtist();
    prep.durationSeconds = pTrack->getDuration();
    prep.sampleRate = pTrack->getSampleRate().value();
    if (const BeatsPointer pBeats = pTrack->getBeats()) {
        prep.beats = pBeats->toByteArray();
        prep.beatsVersion = pBeats->getVersion();
        prep.beatsSubVersion = pBeats->getSubVersion();
        prep.barLine = barLine;
    }
    prep.bpmLocked = pTrack->isBpmLocked();
    prep.mainCue = pTrack->getMainCuePosition();
    for (const CuePointer& pCue : pTrack->getCuePoints()) {
        if (!isUserCue(pCue->getType())) {
            continue;
        }
        const auto positions = pCue->getStartAndEndPosition();
        prep.cues.append({pCue->getType(),
                pCue->getHotCue(),
                positions.startPosition,
                positions.endPosition,
                pCue->getLabel(),
                static_cast<RgbColor::code_t>(pCue->getColor())});
    }
    prep.cues = sorted(prep.cues);
    return prep;
}

bool TrackPrep::samePreparation(const TrackPrep& other) const {
    return beats == other.beats && beatsVersion == other.beatsVersion &&
            barLine == other.barLine && bpmLocked == other.bpmLocked &&
            mainCue == other.mainCue && sorted(cues) == sorted(other.cues);
}

QString TrackPrep::applyTo(const TrackPointer& pTrack) const {
    if (!pTrack) {
        return QStringLiteral("there is no track");
    }
    // everything is checked before anything is changed
    if (static_cast<int>(pTrack->getSampleRate().value()) != sampleRate) {
        return QStringLiteral("the sample rate is not the same: it is another file");
    }
    if (std::abs(pTrack->getDuration() - durationSeconds) > kDurationToleranceSeconds) {
        return QStringLiteral("the length is not the same: it is another file");
    }
    BeatsPointer pBeats;
    if (!beats.isEmpty()) {
        pBeats = Beats::fromByteArray(
                pTrack->getSampleRate(), beatsVersion, beatsSubVersion, beats);
        if (!pBeats) {
            return QStringLiteral("the beat grid cannot be read");
        }
    }

    if (pBeats) {
        // a locked track refuses any change of its grid
        pTrack->setBpmLocked(false);
        pTrack->trySetBeats(pBeats);
    }
    pTrack->setBpmLocked(bpmLocked);
    for (const CuePointer& pCue : pTrack->getCuePoints()) {
        if (isUserCue(pCue->getType())) {
            pTrack->removeCue(pCue);
        }
    }
    for (const CuePoint& cue : cues) {
        const CuePointer pCue = pTrack->createAndAddCue(
                cue.type, cue.hotCue, cue.start, cue.end, RgbColor(cue.color));
        if (pCue) {
            pCue->setLabel(cue.label);
        }
    }
    pTrack->setMainCuePosition(mainCue);
    return QString();
}

QJsonObject TrackPrep::toJson() const {
    QJsonArray cueList;
    for (const CuePoint& cue : cues) {
        cueList.append(QJsonObject{{"type", static_cast<int>(cue.type)},
                {"hot_cue", cue.hotCue},
                {"start", toJsonPosition(cue.start)},
                {"end", toJsonPosition(cue.end)},
                {"label", cue.label},
                {"color", static_cast<double>(cue.color)}});
    }
    return {{"file", file},
            {"title", title},
            {"artist", artist},
            {"duration_s", durationSeconds},
            {"sample_rate", sampleRate},
            {"beats", QString::fromLatin1(beats.toBase64())},
            {"beats_version", beatsVersion},
            {"beats_sub_version", beatsSubVersion},
            {"bar_line", barLine},
            {"bpm_locked", bpmLocked},
            {"main_cue", toJsonPosition(mainCue)},
            {"cues", cueList}};
}

std::optional<TrackPrep> TrackPrep::fromJson(const QJsonObject& json) {
    TrackPrep prep;
    prep.file = json.value("file").toString();
    prep.durationSeconds = json.value("duration_s").toDouble(-1);
    prep.sampleRate = json.value("sample_rate").toInt(0);
    const auto mainCue = positionFromJson(json.value("main_cue"));
    if (!isPlainFileName(prep.file) || prep.durationSeconds < 0 || prep.sampleRate <= 0 ||
            !mainCue || !json.value("beats").isString() || !json.value("cues").isArray()) {
        return std::nullopt;
    }
    prep.mainCue = *mainCue;
    prep.title = json.value("title").toString();
    prep.artist = json.value("artist").toString();
    const auto decoded = QByteArray::fromBase64Encoding(
            json.value("beats").toString().toLatin1(),
            QByteArray::AbortOnBase64DecodingErrors);
    if (!decoded) {
        return std::nullopt;
    }
    prep.beats = *decoded;
    prep.beatsVersion = json.value("beats_version").toString();
    prep.beatsSubVersion = json.value("beats_sub_version").toString();
    prep.barLine = json.value("bar_line").toString();
    prep.bpmLocked = json.value("bpm_locked").toBool();

    const QJsonArray cueList = json.value("cues").toArray();
    for (const auto& value : cueList) {
        const QJsonObject object = value.toObject();
        const auto type = static_cast<CueType>(object.value("type").toInt(0));
        const int hotCue = object.value("hot_cue").toInt(-2);
        const auto start = positionFromJson(object.value("start"));
        const auto end = positionFromJson(object.value("end"));
        const double color = object.value("color").toDouble(-1);
        if (!isUserCue(type) || hotCue < -1 || hotCue >= kMaxHotCues || !start || !end ||
                (!start->isValid() && !end->isValid()) || color < 0 || color > 0xFFFFFF) {
            return std::nullopt;
        }
        prep.cues.append({type,
                hotCue,
                *start,
                *end,
                object.value("label").toString(),
                static_cast<RgbColor::code_t>(color)});
    }
    prep.cues = sorted(prep.cues);
    return prep;
}

QByteArray serializePreparations(const QList<TrackPrep>& tracks) {
    QJsonArray list;
    for (const TrackPrep& track : tracks) {
        list.append(track.toJson());
    }
    return QJsonDocument(
            QJsonObject{{"format", kFormat}, {"version", kVersion}, {"tracks", list}})
            .toJson();
}

std::optional<QList<TrackPrep>> parsePreparations(const QByteArray& data) {
    const QJsonObject root = QJsonDocument::fromJson(data).object();
    if (root.value("format").toString() != kFormat ||
            root.value("version").toInt(0) != kVersion || !root.value("tracks").isArray()) {
        return std::nullopt;
    }
    QList<TrackPrep> tracks;
    const QJsonArray list = root.value("tracks").toArray();
    for (const auto& value : list) {
        const auto track = TrackPrep::fromJson(value.toObject());
        if (!track) {
            return std::nullopt;
        }
        tracks.append(*track);
    }
    return tracks;
}

} // namespace mixxx
