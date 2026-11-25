#include <gtest/gtest.h>

#include <vector>

#include "controllers/midi/midistreamparser.h"

namespace {
struct Short {
    uint8_t status, d1, d2;
    bool operator==(const Short& o) const {
        return status == o.status && d1 == o.d1 && d2 == o.d2;
    }
};

class MidiStreamParserTest : public testing::Test {
  protected:
    MidiStreamParserTest()
            : parser(
                      [this](uint8_t s, uint8_t a, uint8_t b) { shorts.push_back({s, a, b}); },
                      [this](const std::vector<uint8_t>& m) { sysex.push_back(m); }) {
    }
    void feed(std::vector<uint8_t> bytes) {
        parser.process(bytes.data(), bytes.size());
    }
    std::vector<Short> shorts;
    std::vector<std::vector<uint8_t>> sysex;
    MidiStreamParser parser;
};
} // namespace

TEST_F(MidiStreamParserTest, ParsesNoteOnAndControlChange) {
    feed({0x90, 0x40, 0x7F, 0xB6, 0x40, 0x01});
    ASSERT_EQ(2u, shorts.size());
    EXPECT_EQ((Short{0x90, 0x40, 0x7F}), shorts[0]);
    EXPECT_EQ((Short{0xB6, 0x40, 0x01}), shorts[1]);
}

TEST_F(MidiStreamParserTest, RunningStatusRepeatsTheLastStatus) {
    // a jog wheel sends many control changes with one status byte
    feed({0xB0, 0x22, 0x41, 0x22, 0x42, 0x22, 0x3F});
    ASSERT_EQ(3u, shorts.size());
    EXPECT_EQ((Short{0xB0, 0x22, 0x41}), shorts[0]);
    EXPECT_EQ((Short{0xB0, 0x22, 0x42}), shorts[1]);
    EXPECT_EQ((Short{0xB0, 0x22, 0x3F}), shorts[2]);
}

TEST_F(MidiStreamParserTest, MessagesSplitAcrossReads) {
    feed({0x90});
    feed({0x3C});
    EXPECT_TRUE(shorts.empty());
    feed({0x64, 0x80, 0x3C});
    feed({0x00});
    ASSERT_EQ(2u, shorts.size());
    EXPECT_EQ((Short{0x90, 0x3C, 0x64}), shorts[0]);
    EXPECT_EQ((Short{0x80, 0x3C, 0x00}), shorts[1]);
}

TEST_F(MidiStreamParserTest, RealtimeBytesInTheMiddleAreIgnored) {
    feed({0x90, 0xF8, 0x40, 0xFE, 0x7F});
    ASSERT_EQ(1u, shorts.size());
    EXPECT_EQ((Short{0x90, 0x40, 0x7F}), shorts[0]);
}

TEST_F(MidiStreamParserTest, RealtimeCanBeDelivered) {
    parser.setIgnoreRealtime(false);
    feed({0xF8, 0x90, 0x40, 0x7F});
    ASSERT_EQ(2u, shorts.size());
    EXPECT_EQ((Short{0xF8, 0, 0}), shorts[0]);
}

TEST_F(MidiStreamParserTest, ProgramChangeHasOneDataByte) {
    feed({0xC2, 0x05, 0xD1, 0x30});
    ASSERT_EQ(2u, shorts.size());
    EXPECT_EQ((Short{0xC2, 0x05, 0}), shorts[0]);
    EXPECT_EQ((Short{0xD1, 0x30, 0}), shorts[1]);
}

TEST_F(MidiStreamParserTest, SysexIsDeliveredWholeEvenIfSplit) {
    // the init message the DDJ-FLX4 script sends has this shape
    feed({0xF0, 0x00, 0x40, 0x05});
    EXPECT_TRUE(sysex.empty());
    feed({0x00, 0x00, 0x04, 0x05, 0x00, 0x50, 0x02, 0xF7});
    ASSERT_EQ(1u, sysex.size());
    const std::vector<uint8_t> expected = {
            0xF0, 0x00, 0x40, 0x05, 0x00, 0x00, 0x04, 0x05, 0x00, 0x50, 0x02, 0xF7};
    EXPECT_EQ(expected, sysex[0]);
    EXPECT_TRUE(shorts.empty());
}

TEST_F(MidiStreamParserTest, SysexCancelsRunningStatus) {
    feed({0x90, 0x40, 0x7F, 0xF0, 0x01, 0xF7, 0x41, 0x7F});
    // the stray data bytes after the SysEx have no status and are dropped
    ASSERT_EQ(1u, shorts.size());
    ASSERT_EQ(1u, sysex.size());
}

TEST_F(MidiStreamParserTest, UnfinishedSysexIsDroppedByANewStatus) {
    feed({0xF0, 0x01, 0x02, 0x90, 0x40, 0x7F});
    EXPECT_TRUE(sysex.empty());
    ASSERT_EQ(1u, shorts.size());
    EXPECT_EQ((Short{0x90, 0x40, 0x7F}), shorts[0]);
}

TEST_F(MidiStreamParserTest, GarbageDataWithoutStatusIsDropped) {
    feed({0x10, 0x20, 0x90, 0x40, 0x7F});
    ASSERT_EQ(1u, shorts.size());
}

TEST_F(MidiStreamParserTest, ResetForgetsPartialMessages) {
    feed({0x90, 0x40});
    parser.reset();
    feed({0x7F});
    EXPECT_TRUE(shorts.empty());
}

TEST_F(MidiStreamParserTest, SongPositionHasTwoDataBytesAndNoRunningStatus) {
    feed({0xF2, 0x01, 0x02, 0x03});
    ASSERT_EQ(1u, shorts.size());
    EXPECT_EQ((Short{0xF2, 0x01, 0x02}), shorts[0]);
}
