#include "mixer/themeoptions.h"

#include "control/controlobject.h"
#include "test/mixxxtest.h"
#include "util/fpclassify.h"

class ThemeOptionsTest : public MixxxTest {
  protected:
    static double get(const char* item) {
        return ControlObject::get(ConfigKey("[NdTheme]", item));
    }
};

TEST_F(ThemeOptionsTest, startWithTheNahualColours) {
    ThemeOptions options(config());
    EXPECT_EQ(ThemeOptions::kDefaultAccent1, get("accent1"));
    EXPECT_EQ(ThemeOptions::kDefaultAccent2, get("accent2"));
    EXPECT_EQ(ThemeOptions::kDefaultBrand, get("brand"));
}

TEST_F(ThemeOptionsTest, aColourIsWrittenAtOnceAndRemembered) {
    {
        ThemeOptions options(config());
        ControlObject::set(ConfigKey("[NdTheme]", "accent2"), 0xff3366);
        // already on disk, before anything is closed
        const UserSettings onDisk(getTestDataDir().filePath(QStringLiteral("test.cfg")));
        EXPECT_EQ(0xff3366, onDisk.getValue(ConfigKey("[NdTheme]", "accent2"), 0));
    }
    ThemeOptions again(config());
    EXPECT_EQ(0xff3366, get("accent2"));
    EXPECT_EQ(ThemeOptions::kDefaultAccent1, get("accent1"));
}

TEST_F(ThemeOptionsTest, nonsenseFallsBackToTheDefault) {
    EXPECT_EQ(0x123456, ThemeOptions::sanitize(0x123456, 1));
    EXPECT_EQ(7, ThemeOptions::sanitize(-5, 7));
    EXPECT_EQ(7, ThemeOptions::sanitize(1e12, 7));
    EXPECT_EQ(7, ThemeOptions::sanitize(util_double_nan(), 7));
}
