#include "mixer/mixeroptions.h"

#include "control/controlobject.h"
#include "test/mixxxtest.h"

class MixerOptionsTest : public MixxxTest {
  protected:
    static double get(const char* item) {
        return ControlObject::get(ConfigKey("[NdMixer]", item));
    }
};

TEST_F(MixerOptionsTest, theyAreOffAtFirstAndWrittenAtOnce) {
    {
        MixerOptions options(config());
        EXPECT_EQ(0, get("big_eq"));
        EXPECT_EQ(0, get("wide"));
        ControlObject::set(ConfigKey("[NdMixer]", "wide"), 1);
        // already on disk, before anything is closed
        const UserSettings onDisk(getTestDataDir().filePath(QStringLiteral("test.cfg")));
        EXPECT_EQ(1, onDisk.getValue(ConfigKey("[NdMixer]", "wide"), 0));
    }
    MixerOptions again(config());
    EXPECT_EQ(1, get("wide"));
    EXPECT_EQ(0, get("big_eq"));
}
