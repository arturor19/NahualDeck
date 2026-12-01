#include "library/prep/rekordboxxml.h"

#include <gtest/gtest.h>

#include <QVector>
#include <QXmlStreamReader>
#include <cmath>
#include <map>

#include "track/barline.h"
#include "track/beats.h"

using mixxx::CueType;
using mixxx::RekordboxTrack;
using mixxx::TrackPrep;
using mixxx::audio::FramePos;

namespace {

constexpr int kRate = 44100;

struct Element {
    QString name;
    std::map<QString, QString> attributes;

    QString at(const char* key) const {
        const auto found = attributes.find(QString::fromLatin1(key));
        return found == attributes.end() ? QStringLiteral("<missing>") : found->second;
    }
};

// every element in order; fails the test if the XML is not well formed
std::vector<Element> read(const QByteArray& data) {
    std::vector<Element> elements;
    QXmlStreamReader xml(data);
    while (!xml.atEnd()) {
        if (xml.readNext() == QXmlStreamReader::StartElement) {
            Element element{xml.name().toString(), {}};
            for (const auto& attribute : xml.attributes()) {
                element.attributes[attribute.name().toString()] = attribute.value().toString();
            }
            elements.push_back(element);
        }
    }
    EXPECT_FALSE(xml.hasError()) << xml.errorString().toStdString();
    return elements;
}

std::vector<Element> named(const std::vector<Element>& elements, const char* name) {
    std::vector<Element> result;
    for (const auto& element : elements) {
        if (element.name == QLatin1String(name)) {
            result.push_back(element);
        }
    }
    return result;
}

RekordboxTrack makeTrack(const mixxx::BeatsPointer& pBeats) {
    RekordboxTrack track;
    track.sizeBytes = 1234567;
    track.prep.file = QStringLiteral("Artist & Co - Canción #1.mp3");
    track.prep.title = QStringLiteral("Canción <\"1\">");
    track.prep.artist = QStringLiteral("Artist & Co");
    track.prep.durationSeconds = 60;
    track.prep.sampleRate = kRate;
    if (pBeats) {
        track.prep.beats = pBeats->toByteArray();
        track.prep.beatsVersion = pBeats->getVersion();
        track.prep.beatsSubVersion = pBeats->getSubVersion();
    }
    return track;
}

mixxx::BeatsPointer constantGrid() {
    return mixxx::Beats::fromConstTempo(
            mixxx::audio::SampleRate(kRate), FramePos(12345), mixxx::Bpm(128));
}

} // namespace

TEST(RekordboxXmlTest, theAddressIsAFullPathOfTheComputerWithRekordbox) {
    EXPECT_EQ(QStringLiteral("file://localhost/E:/Mi%20m%C3%BAsica/A%20%26%20B%20%231.mp3"),
            mixxx::rekordboxLocation(
                    QStringLiteral("E:\\Mi música\\"), QStringLiteral("A & B #1.mp3")));
    EXPECT_EQ(QStringLiteral("file://localhost/Volumes/USB/Set%20100%25/a.flac"),
            mixxx::rekordboxLocation(
                    QStringLiteral("/Volumes/USB/Set 100%"), QStringLiteral("a.flac")));
    EXPECT_EQ(QStringLiteral("file://localhost/D:/a.mp3"),
            mixxx::rekordboxLocation(QStringLiteral("D:\\"), QStringLiteral("a.mp3")));
    for (const char* folder : {"", "music", "../music", "E:music", "\\\\server\\music"}) {
        EXPECT_EQ(QString(),
                mixxx::rekordboxLocation(
                        QString::fromLatin1(folder), QStringLiteral("a.mp3")))
                << folder;
    }
}

TEST(RekordboxXmlTest, aTrackWithItsGridBarCuesAndPlaylist) {
    RekordboxTrack track = makeTrack(constantGrid());
    // the 1 is on the third beat of the grid
    const double period = 60.0 * kRate / 128;
    track.prep.barLine =
            QStringLiteral("%1|12345.0|128.000").arg(12345 + 2 * period, 0, 'f', 1);
    track.prep.mainCue = FramePos(12345);
    track.prep.cues = {
            {CueType::HotCue, 1, FramePos(88200), {}, QStringLiteral("Drop"), 0xFF0000},
            {CueType::HotCue, 12, FramePos(132300), {}, QString(), 0},
            {CueType::Loop, -1, FramePos(441000), FramePos(529200), QString(), 0},
            {CueType::Intro, -1, FramePos(), FramePos(705600), QString(), 0},
    };

    const auto result = mixxx::writeRekordboxXml(
            {track}, QStringLiteral("E:/set"), QStringLiteral("Mi set"), "1.0");
    ASSERT_TRUE(result);
    EXPECT_TRUE(result->barNotSet.isEmpty());
    EXPECT_TRUE(result->data.startsWith("<?xml version=\"1.0\" encoding=\"UTF-8\"?>"));
    const auto elements = read(result->data);
    ASSERT_FALSE(elements.empty());
    EXPECT_EQ(QStringLiteral("DJ_PLAYLISTS"), elements[0].name);
    EXPECT_EQ(QStringLiteral("1.0.0"), elements[0].at("Version"));
    EXPECT_EQ(QStringLiteral("1"), named(elements, "COLLECTION")[0].at("Entries"));

    const auto tracks = named(elements, "TRACK");
    ASSERT_EQ(2u, tracks.size()); // in the collection and in the playlist
    EXPECT_EQ(track.prep.title, tracks[0].at("Name"));
    EXPECT_EQ(track.prep.artist, tracks[0].at("Artist"));
    EXPECT_EQ(QStringLiteral("60"), tracks[0].at("TotalTime"));
    EXPECT_EQ(QStringLiteral("1234567"), tracks[0].at("Size"));
    EXPECT_EQ(QStringLiteral("128.00"), tracks[0].at("AverageBpm"));
    EXPECT_EQ(tracks[0].at("TrackID"), tracks[1].at("Key"));

    const auto tempos = named(elements, "TEMPO");
    ASSERT_EQ(1u, tempos.size());
    EXPECT_NEAR(12345.0 / kRate, tempos[0].at("Inizio").toDouble(), 1e-6);
    EXPECT_NEAR(128, tempos[0].at("Bpm").toDouble(), 0.001);
    EXPECT_EQ(QStringLiteral("4/4"), tempos[0].at("Metro"));
    // two beats before the 1: the third of its bar
    EXPECT_EQ(QStringLiteral("3"), tempos[0].at("Battito"));

    const auto marks = named(elements, "POSITION_MARK");
    ASSERT_EQ(4u, marks.size()); // the intro is not written
    EXPECT_EQ(QStringLiteral("-1"), marks[0].at("Num")); // main cue
    EXPECT_EQ(QStringLiteral("0"), marks[0].at("Type"));
    EXPECT_EQ(QStringLiteral("1"), marks[1].at("Num"));
    EXPECT_EQ(QStringLiteral("Drop"), marks[1].at("Name"));
    EXPECT_NEAR(2.0, marks[1].at("Start").toDouble(), 1e-6);
    EXPECT_EQ(QStringLiteral("-1"), marks[2].at("Num")); // beyond the eight of rekordbox
    EXPECT_EQ(QStringLiteral("4"), marks[3].at("Type"));
    EXPECT_NEAR(10.0, marks[3].at("Start").toDouble(), 1e-6);
    EXPECT_NEAR(12.0, marks[3].at("End").toDouble(), 1e-6);

    const auto nodes = named(elements, "NODE");
    ASSERT_EQ(2u, nodes.size());
    EXPECT_EQ(QStringLiteral("ROOT"), nodes[0].at("Name"));
    EXPECT_EQ(QStringLiteral("Mi set"), nodes[1].at("Name"));
    EXPECT_EQ(QStringLiteral("1"), nodes[1].at("Entries"));
}

TEST(RekordboxXmlTest, aChangingTempoKeepsEveryBeatWhereItIs) {
    // 20 beats at 120 BPM, then 20 at 125, then 20 at 118
    QVector<FramePos> positions;
    double position = 4410;
    for (const double bpm : {120.0, 125.0, 118.0}) {
        for (int i = 0; i < 20; ++i) {
            positions.append(FramePos(std::round(position)));
            position += 60.0 * kRate / bpm;
        }
    }
    const auto pBeats = mixxx::Beats::fromBeatPositions(
            mixxx::audio::SampleRate(kRate), positions);
    ASSERT_TRUE(pBeats);
    RekordboxTrack track = makeTrack(pBeats);
    track.prep.durationSeconds = positions.last().value() / kRate + 0.001;

    const auto result = mixxx::writeRekordboxXml(
            {track}, QStringLiteral("/Volumes/USB"), QStringLiteral("set"), "1.0");
    ASSERT_TRUE(result);
    EXPECT_EQ(QStringList{track.prep.file}, result->barNotSet);
    const auto tempos = named(read(result->data), "TEMPO");
    EXPECT_GE(tempos.size(), 3u);
    EXPECT_LE(tempos.size(), 5u);

    // rebuild the beats the way the entries describe them
    for (int i = 0; i < positions.size(); ++i) {
        const double actual = positions[i].value() / kRate;
        std::size_t entry = 0;
        while (entry + 1 < tempos.size() &&
                tempos[entry + 1].at("Inizio").toDouble() <= actual + 0.002) {
            ++entry;
        }
        const double start = tempos[entry].at("Inizio").toDouble();
        const double beatLength = 60.0 / tempos[entry].at("Bpm").toDouble();
        const double beats = std::round((actual - start) / beatLength);
        EXPECT_NEAR(actual, start + beats * beatLength, 0.002) << "beat " << i;
        // and the number in the bar goes on across the entries
        const int number = (tempos[entry].at("Battito").toInt() - 1 +
                                   static_cast<int>(beats)) %
                        4 +
                1;
        EXPECT_EQ(i % 4 + 1, number) << "beat " << i;
    }
}

TEST(RekordboxXmlTest, whatCannotBeWrittenIsReported) {
    const RekordboxTrack bare = makeTrack(nullptr);
    const auto result = mixxx::writeRekordboxXml(
            {bare}, QStringLiteral("E:/set"), QStringLiteral("set"), "1.0");
    ASSERT_TRUE(result);
    EXPECT_EQ(QStringList{bare.prep.file}, result->withoutGrid);
    EXPECT_TRUE(named(read(result->data), "TEMPO").empty());

    EXPECT_FALSE(mixxx::writeRekordboxXml(
            {bare}, QStringLiteral("music"), QStringLiteral("set"), "1.0"));
    RekordboxTrack damaged = makeTrack(constantGrid());
    damaged.prep.beatsVersion = QStringLiteral("not a grid");
    EXPECT_FALSE(mixxx::writeRekordboxXml(
            {damaged}, QStringLiteral("E:/set"), QStringLiteral("set"), "1.0"));
}
