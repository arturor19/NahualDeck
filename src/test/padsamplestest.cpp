#include "mixer/padsamples.h"

#include <QFile>
#include <QTemporaryDir>

#include "control/controlobject.h"
#include "test/signalpathtest.h"

class PadSamplesTest : public BaseSignalPathTest {
  protected:
    static QString write(const QString& path, const QByteArray& content) {
        QDir().mkpath(QFileInfo(path).path());
        QFile file(path);
        EXPECT_TRUE(file.open(QIODevice::WriteOnly));
        file.write(content);
        return path;
    }

    static QByteArray read(const QString& path) {
        QFile file(path);
        EXPECT_TRUE(file.open(QIODevice::ReadOnly));
        return file.readAll();
    }

    QTemporaryDir m_directory;
};

TEST_F(PadSamplesTest, importKeepsACopyWithoutMixingUpFiles) {
    const QString settings = m_directory.filePath("settings");
    const QString first = write(m_directory.filePath("usb/siren ñ.wav"), "first audio");
    const QString copy = PadSamples::importFile(settings, first);
    ASSERT_FALSE(copy.isEmpty());
    EXPECT_TRUE(copy.contains(PadSamples::kFolderName));
    EXPECT_EQ(read(copy), QByteArray("first audio"));
    // the same audio again, from the stick or from the copy itself: no second file
    EXPECT_EQ(PadSamples::importFile(settings, first), copy);
    EXPECT_EQ(PadSamples::importFile(settings, copy), copy);
    // another audio with the same name must not replace the first one
    const QString other = write(m_directory.filePath("other/siren ñ.wav"), "other audio");
    const QString second = PadSamples::importFile(settings, other);
    ASSERT_FALSE(second.isEmpty());
    EXPECT_NE(second, copy);
    EXPECT_EQ(read(copy), QByteArray("first audio"));
    EXPECT_EQ(read(second), QByteArray("other audio"));
    // the stick can be unplugged
    QFile::remove(first);
    EXPECT_EQ(read(copy), QByteArray("first audio"));
    EXPECT_TRUE(PadSamples::importFile(settings, first).isEmpty());
}

TEST_F(PadSamplesTest, volumeAndSavingFollowTheBank) {
    std::vector<std::unique_ptr<ControlObject>> volumes;
    for (int pad = 1; pad <= PadSamples::kNumPads; ++pad) {
        volumes.push_back(std::make_unique<ControlObject>(
                ConfigKey(QStringLiteral("[Sampler%1]").arg(pad), "volume")));
    }
    int saved = 0;
    PadSamples samples([&saved]() { ++saved; });
    ControlObject::set(ConfigKey("[NdSamples]", "volume"), 0.25);
    for (const auto& pVolume : volumes) {
        EXPECT_DOUBLE_EQ(0.25, pVolume->get());
    }
    emit PlayerInfo::instance().trackChanged("[Channel1]", TrackPointer(), TrackPointer());
    QTest::qWait(700);
    EXPECT_EQ(0, saved) << "a deck is not the sample bank";
    // several changes in a row are written once, shortly after
    emit PlayerInfo::instance().trackChanged("[Sampler1]", TrackPointer(), TrackPointer());
    emit PlayerInfo::instance().trackChanged("[Sampler8]", TrackPointer(), TrackPointer());
    EXPECT_EQ(0, saved);
    QTest::qWait(700);
    EXPECT_EQ(1, saved);
}
