// Tests on the computer whether the settings of each driver and component come from the machine
// config with their defaults and ranges. The test hands the config the text of a file on a fake
// card in memory and plays the storage task.
//
//   defaults  without a file, every setting takes its default
//   values    a file that holds every key inside its range gives each setting the file's value
//   clamp     a value outside its range gives the nearer end, and a fraction rounds to whole
//             units
//
// Run: pio test -e computer, which runs in CI as well.

#include "components/config-settings.h"
#include "components/config-keys.h"
#include "logging/logger.h"
#include <algorithm>
#include <map>
#include <string>
#include <unity.h>

constexpr char PATH[] = "/config.yml";
constexpr uint8_t COILS = SolenoidDriver::COILS;

// A card in memory that holds each file as a string.
struct FakeCard : CardFiles {
    std::map<std::string, std::string> files;
    std::string slotPath[SLOTS];

    bool mount() override { return true; }
    bool remount() override { return true; }
    uint32_t failedTransfers() const override { return 0; }
    uint32_t errorCode() const override { return 0; }
    bool open(uint8_t slot, const char* path, bool writes) override {
        if (files.count(path) == 0) {
            if (!writes) {
                return false;
            }
            files[path] = "";
        }
        slotPath[slot] = path;
        return true;
    }
    void close(uint8_t) override {}
    uint32_t size(uint8_t slot) override { return uint32_t(files[slotPath[slot]].size()); }
    bool read(uint8_t slot, uint32_t at, uint8_t* to, size_t n, size_t& got) override {
        const std::string& f = files[slotPath[slot]];
        got = at >= f.size() ? 0 : std::min(n, f.size() - at);
        f.copy(reinterpret_cast<char*>(to), got, at);
        return true;
    }
    bool write(uint8_t slot, uint32_t at, const uint8_t* data, size_t n) override {
        std::string& f = files[slotPath[slot]];
        if (f.size() < at + n) {
            f.resize(at + n);
        }
        f.replace(at, n, reinterpret_cast<const char*>(data), n);
        return true;
    }
    bool cut(uint8_t slot, uint32_t bytes) override {
        files[slotPath[slot]].resize(bytes);
        return true;
    }
    bool commit(uint8_t) override { return true; }
};

// The service with the storage task played by the test: a caller that waits serves the next
// request, as the storage task would meanwhile.
struct TestService : StorageService {
    explicit TestService(FakeCard& card) : StorageService(card) {}
    ~TestService() = default;
    void pause() override { serveNext(); }
};

// Keeps a log file in memory. Its writes end at once.
struct LogFile : AppendFile {
    std::string content;
    AppendStatus state = AppendStatus::IDLE;
    void write(uint32_t at, const uint8_t* data, size_t n) override {
        content.resize(at);
        content.append(reinterpret_cast<const char*>(data), n);
        state = AppendStatus::SUCCEEDED;
    }
    void rewrite(const uint8_t* data, size_t n) override {
        content.clear();
        write(0, data, n);
    }
    AppendStatus status() const override { return state; }
};

// The firmware's log, which the config writes its lines to.
static LogFile logA;
static LogFile logB;
static uint8_t logBuffer[16384];
static Logger logger(logA, logB, logBuffer, sizeof(logBuffer));

// The schema's keys with a range wide enough for every value of the test, which the schema would
// reject.
constexpr double WIDE = 1e6;
static const ConfigRule WIDE_RULES[] = {
    {ConfigKey::AUDIO_MUSIC_VOLUME, ConfigRuleKind::NUMBER, -WIDE, WIDE},
    {ConfigKey::AUDIO_EFFECTS_VOLUME, ConfigRuleKind::NUMBER, -WIDE, WIDE},
    {ConfigKey::SOLENOID_PULL_MS_0, ConfigRuleKind::NUMBER, -WIDE, WIDE},
    {ConfigKey::SOLENOID_PULL_MS_1, ConfigRuleKind::NUMBER, -WIDE, WIDE},
    {ConfigKey::SOLENOID_PULL_MS_2, ConfigRuleKind::NUMBER, -WIDE, WIDE},
    {ConfigKey::SOLENOID_PULL_MS_3, ConfigRuleKind::NUMBER, -WIDE, WIDE},
    {ConfigKey::TOUCH_LEFT_EDGE, ConfigRuleKind::NUMBER, -WIDE, WIDE},
    {ConfigKey::TOUCH_RIGHT_EDGE, ConfigRuleKind::NUMBER, -WIDE, WIDE},
    {ConfigKey::TOUCH_TOP_EDGE, ConfigRuleKind::NUMBER, -WIDE, WIDE},
    {ConfigKey::TOUCH_BOTTOM_EDGE, ConfigRuleKind::NUMBER, -WIDE, WIDE},
};

// Holds a card, its storage service and file system, and a config on them that has begun.
struct Rig {
    FakeCard card;
    TestService storage{card};
    FileSystem files{storage};
    Config config;

    explicit Rig(const char* text, bool schema = true)
        : config(files, PATH, schema ? CONFIG_SCHEMA_RULES : WIDE_RULES,
                 schema ? sizeof CONFIG_SCHEMA_RULES / sizeof CONFIG_SCHEMA_RULES[0]
                        : sizeof WIDE_RULES / sizeof WIDE_RULES[0]) {
        if (text != nullptr) {
            card.files[PATH] = text;
        }
        TEST_ASSERT_TRUE(storage.mount());
        config.begin();
    }
};

void setUp() {}
void tearDown() {}

static void testDefaults() {
    Rig rig(nullptr);
    const SolenoidDriver::Settings coils = solenoidSettings(rig.config);
    const uint32_t defaultMs[COILS] = {
        SolenoidDriver::PULL_BUMPER_MS, SolenoidDriver::PULL_BUMPER_MS,
        SolenoidDriver::PULL_BUMPER_MS, SolenoidDriver::PULL_SCOOP_MS};
    TEST_ASSERT_EQUAL_UINT32_ARRAY(defaultMs, coils.pullMs, COILS);
    const Sounds::Settings sounds = soundSettings(rig.config);
    TEST_ASSERT_EQUAL_FLOAT(Sounds::MUSIC_VOLUME, sounds.musicVolume);
    TEST_ASSERT_EQUAL_FLOAT(Sounds::EFFECTS_VOLUME, sounds.effectsVolume);
    const Touch::Settings touch = touchSettings(rig.config);
    TEST_ASSERT_EQUAL_UINT16(Touch::RAW_LEFT, touch.rawLeft);
    TEST_ASSERT_EQUAL_UINT16(Touch::RAW_RIGHT, touch.rawRight);
    TEST_ASSERT_EQUAL_UINT16(Touch::RAW_TOP, touch.rawTop);
    TEST_ASSERT_EQUAL_UINT16(Touch::RAW_BOTTOM, touch.rawBottom);
}

static void testValues() {
    Rig rig("audio:\n"
            "  music_volume: 0.25\n"
            "  effects_volume: 0.75\n"
            "solenoid:\n"
            "  pull_ms:\n"
            "    \"0\": 5\n"
            "    \"1\": 20\n"
            "    \"2\": 35\n"
            "    \"3\": 50\n"
            "touch:\n"
            "  left_edge: 4000\n"
            "  right_edge: 10\n"
            "  top_edge: 20\n"
            "  bottom_edge: 300\n");
    const SolenoidDriver::Settings coils = solenoidSettings(rig.config);
    const uint32_t wantMs[COILS] = {5, 20, 35, 50};
    TEST_ASSERT_EQUAL_UINT32_ARRAY(wantMs, coils.pullMs, COILS);
    const Sounds::Settings sounds = soundSettings(rig.config);
    TEST_ASSERT_EQUAL_FLOAT(0.25f, sounds.musicVolume);
    TEST_ASSERT_EQUAL_FLOAT(0.75f, sounds.effectsVolume);
    const Touch::Settings touch = touchSettings(rig.config);
    TEST_ASSERT_EQUAL_UINT16(4000, touch.rawLeft);
    TEST_ASSERT_EQUAL_UINT16(10, touch.rawRight);
    TEST_ASSERT_EQUAL_UINT16(20, touch.rawTop);
    TEST_ASSERT_EQUAL_UINT16(300, touch.rawBottom);
}

static void testClamp() {
    Rig rig("audio:\n"
            "  music_volume: 2\n"
            "  effects_volume: -1\n"
            "solenoid:\n"
            "  pull_ms:\n"
            "    \"0\": 0\n"
            "    \"1\": 1000\n"
            "    \"2\": 12.6\n"
            "    \"3\": 12.4\n"
            "touch:\n"
            "  left_edge: 5000\n"
            "  right_edge: -3\n"
            "  top_edge: 7.6\n"
            "  bottom_edge: 300\n",
            false);
    const SolenoidDriver::Settings coils = solenoidSettings(rig.config);
    const uint32_t wantMs[COILS] = {SolenoidDriver::PULL_MIN_MS, SolenoidDriver::PULL_MAX_MS, 13,
                                    12};
    TEST_ASSERT_EQUAL_UINT32_ARRAY(wantMs, coils.pullMs, COILS);
    const Sounds::Settings sounds = soundSettings(rig.config);
    TEST_ASSERT_EQUAL_FLOAT(Sounds::VOLUME_MAX, sounds.musicVolume);
    TEST_ASSERT_EQUAL_FLOAT(Sounds::VOLUME_MIN, sounds.effectsVolume);
    const Touch::Settings touch = touchSettings(rig.config);
    TEST_ASSERT_EQUAL_UINT16(Touch::RAW_MAX, touch.rawLeft);
    TEST_ASSERT_EQUAL_UINT16(0, touch.rawRight);
    TEST_ASSERT_EQUAL_UINT16(8, touch.rawTop);
    TEST_ASSERT_EQUAL_UINT16(300, touch.rawBottom);
}

int main() {
    logger.begin(LogFileStart{}, LogFileStart{});
    UNITY_BEGIN();
    RUN_TEST(testDefaults);
    RUN_TEST(testValues);
    RUN_TEST(testClamp);
    return UNITY_END();
}
