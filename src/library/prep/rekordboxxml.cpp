#include "library/prep/rekordboxxml.h"

#include <QRegularExpression>
#include <QUrl>
#include <QXmlStreamWriter>
#include <cmath>
#include <vector>

#include "track/barline.h"
#include "track/beats.h"

namespace mixxx {

namespace {

// POSITION_MARK types of the description
constexpr int kTypeCue = 0;
constexpr int kTypeLoop = 4;
constexpr int kMemoryCue = -1;
constexpr int kRekordboxHotCues = 8;
// a new TEMPO entry starts when the beats stray this far from the previous one
constexpr double kTempoToleranceSeconds = 0.001;

// QString::number always uses a dot, whatever the language of the system
QString seconds(double value) {
    return QString::number(value, 'f', 6);
}

struct Tempo {
    double start; // seconds
    double bpm;
    int beatInBar;
};

/// One entry for a grid of constant tempo, one per change of tempo otherwise
std::vector<Tempo> tempoEntries(
        const Beats& beats, double sampleRate, double duration, int barOffset) {
    std::vector<double> positions;
    std::vector<int> numbers;
    const auto firstMarker = beats.cfirstmarker();
    for (auto it = beats.iteratorFrom(audio::kStartFramePos);
            it != beats.cend() && it->value() < duration * sampleRate;
            ++it) {
        positions.push_back(it->value() / sampleRate);
        numbers.push_back(beatNumberInBar(it - firstMarker, barOffset));
    }
    std::vector<Tempo> entries;
    std::size_t start = 0;
    while (start + 1 < positions.size()) {
        const double period = positions[start + 1] - positions[start];
        std::size_t end = start + 1;
        while (end + 1 < positions.size() &&
                std::abs(positions[start] + (end + 1 - start) * period - positions[end + 1]) <
                        kTempoToleranceSeconds) {
            ++end;
        }
        // the average over the whole stretch, so that the error does not add up
        const double average = (positions[end] - positions[start]) / (end - start);
        entries.push_back({positions[start], 60.0 / average, numbers[start]});
        start = end;
    }
    return entries;
}

void writeMark(QXmlStreamWriter* pXml,
        const QString& name,
        int type,
        double start,
        std::optional<double> end,
        int number) {
    pXml->writeEmptyElement(QStringLiteral("POSITION_MARK"));
    pXml->writeAttribute(QStringLiteral("Name"), name);
    pXml->writeAttribute(QStringLiteral("Type"), QString::number(type));
    pXml->writeAttribute(QStringLiteral("Start"), seconds(start));
    if (end) {
        pXml->writeAttribute(QStringLiteral("End"), seconds(*end));
    }
    pXml->writeAttribute(QStringLiteral("Num"), QString::number(number));
}

} // namespace

QString rekordboxLocation(const QString& folder, const QString& file) {
    QString path = folder;
    path.replace(QLatin1Char('\\'), QLatin1Char('/'));
    while (path.endsWith(QLatin1Char('/'))) {
        path.chop(1);
    }
    static const QRegularExpression kDrive(QStringLiteral("^[A-Za-z]:(/|$)"));
    const bool windows = kDrive.match(path).hasMatch();
    // "//server/share" is not covered
    if (file.isEmpty() || (!windows && !folder.startsWith(QLatin1Char('/'))) ||
            path.startsWith(QStringLiteral("//"))) {
        return QString();
    }
    path += QLatin1Char('/') + file;
    if (windows) {
        path.prepend(QLatin1Char('/'));
    }
    // the slashes and the colon of the drive stay as they are
    return QStringLiteral("file://localhost") +
            QString::fromLatin1(QUrl::toPercentEncoding(path, "/:"));
}

std::optional<RekordboxXml> writeRekordboxXml(const QList<RekordboxTrack>& tracks,
        const QString& folder,
        const QString& playlistName,
        const QString& productVersion) {
    RekordboxXml result;
    QXmlStreamWriter xml(&result.data);
    xml.setAutoFormatting(true);
    xml.writeStartDocument(QStringLiteral("1.0"));
    xml.writeStartElement(QStringLiteral("DJ_PLAYLISTS"));
    xml.writeAttribute(QStringLiteral("Version"), QStringLiteral("1.0.0"));
    xml.writeEmptyElement(QStringLiteral("PRODUCT"));
    xml.writeAttribute(QStringLiteral("Name"), QStringLiteral("NahualDeck"));
    xml.writeAttribute(QStringLiteral("Version"), productVersion);
    xml.writeAttribute(QStringLiteral("Company"), QStringLiteral("NahualDeck"));

    xml.writeStartElement(QStringLiteral("COLLECTION"));
    xml.writeAttribute(QStringLiteral("Entries"), QString::number(tracks.size()));
    int trackId = 0;
    for (const RekordboxTrack& track : tracks) {
        const TrackPrep& prep = track.prep;
        const QString location = rekordboxLocation(folder, prep.file);
        if (location.isEmpty() || prep.sampleRate <= 0) {
            return std::nullopt;
        }
        BeatsPointer pBeats;
        if (!prep.beats.isEmpty()) {
            pBeats = Beats::fromByteArray(audio::SampleRate(prep.sampleRate),
                    prep.beatsVersion,
                    prep.beatsSubVersion,
                    prep.beats);
            if (!pBeats) {
                return std::nullopt;
            }
        }
        std::vector<Tempo> tempos;
        if (pBeats) {
            const auto saved = barOffsetFromSavedLine(
                    *pBeats, audio::SampleRate(prep.sampleRate), prep.barLine);
            if (!saved) {
                result.barNotSet.append(prep.file);
            }
            tempos = tempoEntries(
                    *pBeats, prep.sampleRate, prep.durationSeconds, saved.value_or(0));
        }
        if (tempos.empty()) {
            result.withoutGrid.append(prep.file);
        }

        xml.writeStartElement(QStringLiteral("TRACK"));
        xml.writeAttribute(QStringLiteral("TrackID"), QString::number(++trackId));
        xml.writeAttribute(QStringLiteral("Name"), prep.title);
        xml.writeAttribute(QStringLiteral("Artist"), prep.artist);
        if (track.sizeBytes > 0) {
            xml.writeAttribute(QStringLiteral("Size"), QString::number(track.sizeBytes));
        }
        xml.writeAttribute(QStringLiteral("TotalTime"),
                QString::number(static_cast<int>(std::lround(prep.durationSeconds))));
        xml.writeAttribute(QStringLiteral("SampleRate"), QString::number(prep.sampleRate));
        if (!tempos.empty()) {
            xml.writeAttribute(
                    QStringLiteral("AverageBpm"), QString::number(tempos.front().bpm, 'f', 2));
        }
        xml.writeAttribute(QStringLiteral("Location"), location);

        for (const Tempo& tempo : tempos) {
            xml.writeEmptyElement(QStringLiteral("TEMPO"));
            xml.writeAttribute(QStringLiteral("Inizio"), seconds(tempo.start));
            xml.writeAttribute(QStringLiteral("Bpm"), QString::number(tempo.bpm, 'f', 4));
            xml.writeAttribute(QStringLiteral("Metro"), QStringLiteral("4/4"));
            xml.writeAttribute(QStringLiteral("Battito"), QString::number(tempo.beatInBar));
        }

        const auto inSeconds = [&prep](audio::FramePos position) {
            return position.value() / prep.sampleRate;
        };
        if (prep.mainCue.isValid() && prep.mainCue.value() >= 0) {
            writeMark(&xml, QString(), kTypeCue, inSeconds(prep.mainCue), {}, kMemoryCue);
        }
        for (const TrackPrep::CuePoint& cue : prep.cues) {
            const bool isHot = cue.hotCue >= 0 && cue.hotCue < kRekordboxHotCues;
            // further hot cues are kept as memory cues
            const int number = isHot ? cue.hotCue : kMemoryCue;
            if (!cue.start.isValid() || cue.start.value() < 0) {
                continue;
            }
            if (cue.type == CueType::HotCue) {
                writeMark(&xml, cue.label, kTypeCue, inSeconds(cue.start), {}, number);
            } else if (cue.type == CueType::Loop && cue.end.isValid()) {
                writeMark(&xml,
                        cue.label,
                        kTypeLoop,
                        inSeconds(cue.start),
                        inSeconds(cue.end),
                        number);
            }
        }
        xml.writeEndElement(); // TRACK
    }
    xml.writeEndElement(); // COLLECTION

    xml.writeStartElement(QStringLiteral("PLAYLISTS"));
    xml.writeStartElement(QStringLiteral("NODE"));
    xml.writeAttribute(QStringLiteral("Type"), QStringLiteral("0"));
    xml.writeAttribute(QStringLiteral("Name"), QStringLiteral("ROOT"));
    xml.writeAttribute(QStringLiteral("Count"), QStringLiteral("1"));
    xml.writeStartElement(QStringLiteral("NODE"));
    xml.writeAttribute(QStringLiteral("Name"), playlistName);
    xml.writeAttribute(QStringLiteral("Type"), QStringLiteral("1"));
    xml.writeAttribute(QStringLiteral("KeyType"), QStringLiteral("0")); // by TrackID
    xml.writeAttribute(QStringLiteral("Entries"), QString::number(tracks.size()));
    for (int id = 1; id <= tracks.size(); ++id) {
        xml.writeEmptyElement(QStringLiteral("TRACK"));
        xml.writeAttribute(QStringLiteral("Key"), QString::number(id));
    }
    xml.writeEndDocument();
    return result;
}

} // namespace mixxx
