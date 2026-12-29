// Tests on the computer whether the settings of each driver and component come from the machine
// config with their defaults and ranges. The test hands the config the text of a file on a fake
// card in memory and plays the storage task.
//
//   defaults  without a file, every setting takes its default
//   values    a file that holds every key inside its range gives each setting the file's value
//   clamp     a value outside its range gives the nearer end, and a fraction rounds to whole
//             units
//   lamps     the lamps' groups, their playfield lamps with names, LEDs and shares and the named
//             groups come in the file's order, and the lighting takes each chain's LEDs from the
//             groups
//   lamp-mistakes  a name too long, a hidden stretch or a height that is no pair and a share of
//             no lamp are left out, each kind with one warning
//   ir-entries  the IR channels' entries fill what they lack, and a list longer than the
//             channels gives its first entries with one warning
//   hit-targets  the hit targets' entries give their pin and their event in the file's order, and
//             entries with a pin no target takes or with another event are left out, each kind
//             with one warning
//   switch-pins  the switches take the pins of the file, three that clash give the defaults with
//             one warning, and the hit targets take the pins the switches leave
//
// Run: pio test -e computer, which runs in CI as well.

#include "components/config-settings-lamps.h"
#include "components/config-settings.h"
#include "components/config-settings-targets.h"
#include "components/config-keys.h"
#include "logging/logger.h"
#include "logging/warning-list.h"
#include <algorithm>
#include <initializer_list>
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
    {ConfigKey::BACKLIGHT_BRIGHTNESS, ConfigRuleKind::NUMBER, -WIDE, WIDE},
    {ConfigKey::SOLENOID_PULL_MS_0, ConfigRuleKind::NUMBER, -WIDE, WIDE},
    {ConfigKey::SOLENOID_PULL_MS_1, ConfigRuleKind::NUMBER, -WIDE, WIDE},
    {ConfigKey::SOLENOID_PULL_MS_2, ConfigRuleKind::NUMBER, -WIDE, WIDE},
    {ConfigKey::SOLENOID_PULL_MS_3, ConfigRuleKind::NUMBER, -WIDE, WIDE},
    {ConfigKey::TOUCH_LEFT_EDGE, ConfigRuleKind::NUMBER, -WIDE, WIDE},
    {ConfigKey::TOUCH_RIGHT_EDGE, ConfigRuleKind::NUMBER, -WIDE, WIDE},
    {ConfigKey::TOUCH_TOP_EDGE, ConfigRuleKind::NUMBER, -WIDE, WIDE},
    {ConfigKey::TOUCH_BOTTOM_EDGE, ConfigRuleKind::NUMBER, -WIDE, WIDE},
    {ConfigKey::SERVO_START_DEG, ConfigRuleKind::NUMBER, -WIDE, WIDE},
    {ConfigKey::SERVO_END_DEG, ConfigRuleKind::NUMBER, -WIDE, WIDE},
    {ConfigKey::SERVO_SPEED_DEG_S, ConfigRuleKind::NUMBER, -WIDE, WIDE},
    {ConfigKey::DRAIN_WAIT_MS, ConfigRuleKind::NUMBER, -WIDE, WIDE},
    {ConfigKey::DRAIN_JIGGLE_ROUNDS, ConfigRuleKind::NUMBER, -WIDE, WIDE},
    {ConfigKey::DRAIN_JIGGLE_TURNS, ConfigRuleKind::NUMBER, -WIDE, WIDE},
    {ConfigKey::DRAIN_JIGGLE_DELAY_MS, ConfigRuleKind::NUMBER, -WIDE, WIDE},
    {ConfigKey::DRAIN_JIGGLE_SPEED_DEG_S, ConfigRuleKind::NUMBER, -WIDE, WIDE},
    {"ir.channels.#.channel", ConfigRuleKind::NUMBER, -WIDE, WIDE},
    {"ir.channels.#.clear_build", ConfigRuleKind::NUMBER, -WIDE, WIDE},
    {"ir.channels.#.ball_build", ConfigRuleKind::NUMBER, -WIDE, WIDE},
    {"ir.channels.#.order", ConfigRuleKind::NUMBER, -WIDE, WIDE},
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

// The room the lamps' settings take, too large for the stack.
static LampConfig lampConfig;

static void testDefaults() {
    Rig rig(nullptr);
    const SolenoidDriver::Settings coils = solenoidSettings(rig.config);
    const uint32_t defaultMs[COILS] = {
        SolenoidDriver::PULL_BUMPER_MS, SolenoidDriver::PULL_BUMPER_MS,
        SolenoidDriver::PULL_BUMPER_MS, SolenoidDriver::PULL_SCOOP_MS};
    TEST_ASSERT_EQUAL_UINT32_ARRAY(defaultMs, coils.pullMs, COILS);
    lampSettings(rig.config, lampConfig);
    for (const Lamps::GroupSettings& g : lampConfig.settings.groups) {
        TEST_ASSERT_EQUAL_UINT8(Lamps::GroupSettings{}.chain, g.chain);
        TEST_ASSERT_EQUAL_UINT16(0, g.leds);
    }
    TEST_ASSERT_EQUAL_UINT16(0, lampConfig.settings.lampCount);
    TEST_ASSERT_EQUAL_UINT16(0, lampConfig.settings.lampGroupCount);
    TEST_ASSERT_EQUAL_UINT8(Lighting::ADAPTER_MIN_A,
                            lightingSettings(rig.config, lampConfig.settings).adapterA);
    const Sounds::Settings sounds = soundSettings(rig.config);
    TEST_ASSERT_EQUAL_FLOAT(Sounds::MUSIC_VOLUME, sounds.musicVolume);
    TEST_ASSERT_EQUAL_FLOAT(Sounds::EFFECTS_VOLUME, sounds.effectsVolume);
    TEST_ASSERT_EQUAL_FLOAT(Backlight::LEVEL_DEFAULT, screenLevel(rig.config));
    const Touch::Settings touch = touchSettings(rig.config);
    TEST_ASSERT_EQUAL_UINT16(Touch::RAW_LEFT, touch.rawLeft);
    TEST_ASSERT_EQUAL_UINT16(Touch::RAW_RIGHT, touch.rawRight);
    TEST_ASSERT_EQUAL_UINT16(Touch::RAW_TOP, touch.rawTop);
    TEST_ASSERT_EQUAL_UINT16(Touch::RAW_BOTTOM, touch.rawBottom);
    const ServoDriver::Settings servo = servoSettings(rig.config);
    TEST_ASSERT_EQUAL_UINT8(ServoDriver::START_DEG, servo.startDeg);
    TEST_ASSERT_EQUAL_UINT8(ServoDriver::Settings{}.endDeg, servo.endDeg);
    TEST_ASSERT_EQUAL_UINT32(ServoDriver::SPEED_DEG_S, servo.speedDegS);
    const Drain::Settings drain = drainSettings(rig.config);
    TEST_ASSERT_EQUAL_UINT32(Drain::Settings{}.waitMs, drain.waitMs);
    TEST_ASSERT_EQUAL_UINT8(Drain::Settings{}.rounds, drain.rounds);
    TEST_ASSERT_EQUAL_UINT8(Drain::Settings{}.turns, drain.turns);
    TEST_ASSERT_EQUAL_UINT32(Drain::Settings{}.turnDelayMs, drain.turnDelayMs);
    TEST_ASSERT_EQUAL_UINT32(Drain::Settings{}.turnSpeedDegS, drain.turnSpeedDegS);
    IrChannelEntry ir[IrSensing::CHANNELS];
    TEST_ASSERT_EQUAL_UINT8(0, irChannels(rig.config, ir));
    const SwitchPins switches = switchPins(rig.config);
    TEST_ASSERT_EQUAL_UINT8(SwitchPins{}.toggle, switches.toggle);
    TEST_ASSERT_EQUAL_UINT8(SwitchPins{}.flipperLeft, switches.flipperLeft);
    TEST_ASSERT_EQUAL_UINT8(SwitchPins{}.flipperRight, switches.flipperRight);
    const HitTargets::Settings targets = hitTargetSettings(rig.config, switches);
    TEST_ASSERT_EQUAL_UINT8(HitTargets::Settings{}.count, targets.count);
    for (uint8_t i = 0; i < targets.count; ++i) {
        TEST_ASSERT_EQUAL_UINT8(HitTargets::Settings{}.targets[i].source,
                                targets.targets[i].source);
        TEST_ASSERT_TRUE(HitTargets::Settings{}.targets[i].type == targets.targets[i].type);
        TEST_ASSERT_EQUAL_UINT8(HitTargets::Settings{}.targets[i].number,
                                targets.targets[i].number);
    }
}

// Checks a list of numbers that the settings point to.
static void expectNumbers(std::initializer_list<uint16_t> wanted, const uint16_t* seen,
                          uint16_t count) {
    TEST_ASSERT_EQUAL_UINT16(wanted.size(), count);
    uint16_t i = 0;
    for (uint16_t w : wanted) {
        TEST_ASSERT_EQUAL_UINT16(w, seen[i++]);
    }
}

static void testLamps() {
    Rig rig("lighting:\n"
            "  adapter_a: 6\n"
            "lamps:\n"
            "  perimeter_left: { chain: A, leds: 10, gaps: [[2, 3]], heights: [[0, 1], [9, 60]] }\n"
            "  ceiling: { chain: C, leds: 4 }\n"
            "  playfield_lower:\n"
            "    chain: D\n"
            "    leds: 5\n"
            "    lamps:\n"
            "      drain: 4\n"
            "      target: [1, 2]\n"
            "  playfield_upper:\n"
            "    chain: F\n"
            "    leds: 2\n"
            "    lamps:\n"
            "      insert: 0\n"
            "  led_shares:\n"
            "    target: 1\n"
            "    insert: 0.25\n"
            "  leds_3a:\n"
            "    target: [2]\n"
            "  groups:\n"
            "    all: [insert, drain, target]\n"
            "    none: []\n");
    lampSettings(rig.config, lampConfig);
    Lamps::Settings& s = lampConfig.settings;
    const uint8_t none = Lamps::GroupSettings{}.chain;
    const uint8_t chains[] = {0, none, 2, 3, none, 5};
    const uint16_t leds[] = {10, 0, 4, 5, 0, 2};
    for (uint8_t g = 0; g < Lamps::GROUPS; ++g) {
        TEST_ASSERT_EQUAL_UINT8(chains[g], s.groups[g].chain);
        TEST_ASSERT_EQUAL_UINT16(leds[g], s.groups[g].leds);
    }
    const Lamps::GroupSettings& left = s.of(Lamps::Group::PERIMETER_LEFT);
    expectNumbers({2, 3}, left.gaps, uint16_t(2 * left.gapCount));
    expectNumbers({0, 1, 9, 60}, left.heights, uint16_t(2 * left.heightCount));
    TEST_ASSERT_EQUAL_UINT16(0, s.of(Lamps::Group::CEILING).gapCount);

    TEST_ASSERT_EQUAL_UINT16(3, s.lampCount);
    const char* const names[] = {"drain", "target", "insert"};
    const Lamps::Group sections[] = {Lamps::Group::PLAYFIELD_LOWER, Lamps::Group::PLAYFIELD_LOWER,
                                     Lamps::Group::PLAYFIELD_UPPER};
    for (uint16_t i = 0; i < 3; ++i) {
        TEST_ASSERT_EQUAL_STRING(names[i], s.lamps[i].name);
        TEST_ASSERT_TRUE(sections[i] == s.lamps[i].section);
    }
    expectNumbers({4}, s.lamps[0].leds, s.lamps[0].ledCount);
    expectNumbers({1, 2}, s.lamps[1].leds, s.lamps[1].ledCount);
    expectNumbers({0}, s.lamps[2].leds, s.lamps[2].ledCount);
    TEST_ASSERT_EQUAL_FLOAT(Lamps::LampSettings::EVEN_SHARE, s.lamps[0].share);
    TEST_ASSERT_EQUAL_FLOAT(1, s.lamps[1].share);
    TEST_ASSERT_EQUAL_FLOAT(0.25f, s.lamps[2].share);
    TEST_ASSERT_EQUAL_UINT16(0, s.lamps[0].led3aCount);
    expectNumbers({2}, s.lamps[1].leds3a, s.lamps[1].led3aCount);
    TEST_ASSERT_EQUAL_UINT16(0, s.lamps[2].led3aCount);

    TEST_ASSERT_EQUAL_UINT16(2, s.lampGroupCount);
    TEST_ASSERT_EQUAL_STRING("all", s.lampGroups[0].name);
    TEST_ASSERT_EQUAL_UINT16(3, s.lampGroups[0].lampCount);
    TEST_ASSERT_EQUAL_STRING("insert", s.lampGroups[0].lamps[0]);
    TEST_ASSERT_EQUAL_STRING("drain", s.lampGroups[0].lamps[1]);
    TEST_ASSERT_EQUAL_STRING("target", s.lampGroups[0].lamps[2]);
    TEST_ASSERT_EQUAL_STRING("none", s.lampGroups[1].name);
    TEST_ASSERT_EQUAL_UINT16(0, s.lampGroups[1].lampCount);

    const Lighting::Settings lighting = lightingSettings(rig.config, s);
    TEST_ASSERT_EQUAL_UINT8(6, lighting.adapterA);
    for (uint8_t c = 0; c < Lighting::CHAINS; ++c) {
        TEST_ASSERT_EQUAL_UINT16(c == 1 || c == 4 ? 0 : leds[c], lighting.leds[c]);
    }
}

static void testLampMistakes() {
    Rig rig("lamps:\n"
            "  perimeter_left: { chain: A, leds: 10, gaps: [[2], [3, 1]], heights: [[0, 1, 2]] }\n"
            "  playfield_lower:\n"
            "    chain: D\n"
            "    leds: 5\n"
            "    lamps:\n"
            "      a_name_that_takes_far_more_than_the_forty_eight_bytes_a_name_holds: 1\n"
            "      kept: 0\n"
            "      pair: [1, 2]\n"
            "  led_shares:\n"
            "    kept: 0.5\n"
            "    nothing: 1\n"
            "    elsewhere: 1\n"
            "  leds_3a:\n"
            "    nobody: [1]\n"
            "    pair: [0, 2]\n"
            "    kept: []\n");
    const uint8_t before = warningList.count();
    lampSettings(rig.config, lampConfig);
    const Lamps::Settings& s = lampConfig.settings;
    const Lamps::GroupSettings& left = s.groups[uint8_t(Lamps::Group::PERIMETER_LEFT)];
    expectNumbers({3, 1}, left.gaps, uint16_t(2 * left.gapCount));
    TEST_ASSERT_EQUAL_UINT16(0, left.heightCount);
    TEST_ASSERT_EQUAL_UINT16(2, s.lampCount);
    TEST_ASSERT_EQUAL_STRING("kept", s.lamps[0].name);
    TEST_ASSERT_EQUAL_FLOAT(0.5f, s.lamps[0].share);
    TEST_ASSERT_EQUAL_UINT16(0, s.lamps[0].led3aCount);
    expectNumbers({2}, s.lamps[1].leds3a, s.lamps[1].led3aCount);
    TEST_ASSERT_EQUAL_UINT8(before + 4, warningList.count());
    const char* const expected[] = {
        "1 lamp names empty or too long, the first under lamps.playfield_lower.lamps",
        "2 gaps or heights are no pair, the first is lamps.perimeter_left.gaps.0",
        "2 LED shares name no lamp, the first under lamps.led_shares.nothing",
        "3 entries of leds_3a fit no lamp's LEDs, the first is lamps.leds_3a.nobody",
    };
    for (uint8_t i = 0; i < 4; ++i) {
        WarningEntry e;
        TEST_ASSERT_TRUE(warningList.read(uint8_t(before + i), e));
        TEST_ASSERT_EQUAL_STRING("config", e.who);
        TEST_ASSERT_EQUAL_STRING(expected[i], e.text);
    }
}

static void testValues() {
    Rig rig("audio:\n"
            "  music_volume: 0.25\n"
            "  effects_volume: 0.75\n"
            "backlight:\n"
            "  brightness: 0.4\n"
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
            "  bottom_edge: 300\n"
            "servo:\n"
            "  start_deg: 5\n"
            "  end_deg: 45\n"
            "  speed_deg_s: 80\n"
            "drain:\n"
            "  wait_ms: 1500\n"
            "  jiggle_rounds: 4\n"
            "  jiggle_turns: 5\n"
            "  jiggle_delay_ms: 250\n"
            "  jiggle_speed_deg_s: 300\n"
            "ir:\n"
            "  channels:\n"
            "    - { channel: 3, clear_build: 180, ball_build: 720, order: 1, sensor: scoop }\n"
            "    - { channel: 11, clear_build: 1023, ball_build: 0, order: 0, sensor: drain,\n"
            "        inverted: true }\n"
            "    - { channel: 5, clear_build: 20, ball_build: 90, order: 2 }\n");
    const SolenoidDriver::Settings coils = solenoidSettings(rig.config);
    const uint32_t wantMs[COILS] = {5, 20, 35, 50};
    TEST_ASSERT_EQUAL_UINT32_ARRAY(wantMs, coils.pullMs, COILS);
    const Sounds::Settings sounds = soundSettings(rig.config);
    TEST_ASSERT_EQUAL_FLOAT(0.25f, sounds.musicVolume);
    TEST_ASSERT_EQUAL_FLOAT(0.75f, sounds.effectsVolume);
    TEST_ASSERT_EQUAL_FLOAT(0.4f, screenLevel(rig.config));
    const Touch::Settings touch = touchSettings(rig.config);
    TEST_ASSERT_EQUAL_UINT16(4000, touch.rawLeft);
    TEST_ASSERT_EQUAL_UINT16(10, touch.rawRight);
    TEST_ASSERT_EQUAL_UINT16(20, touch.rawTop);
    TEST_ASSERT_EQUAL_UINT16(300, touch.rawBottom);
    const ServoDriver::Settings servo = servoSettings(rig.config);
    TEST_ASSERT_EQUAL_UINT8(5, servo.startDeg);
    TEST_ASSERT_EQUAL_UINT8(45, servo.endDeg);
    TEST_ASSERT_EQUAL_UINT32(80, servo.speedDegS);
    const Drain::Settings drain = drainSettings(rig.config);
    TEST_ASSERT_EQUAL_UINT32(1500, drain.waitMs);
    TEST_ASSERT_EQUAL_UINT8(4, drain.rounds);
    TEST_ASSERT_EQUAL_UINT8(5, drain.turns);
    TEST_ASSERT_EQUAL_UINT32(250, drain.turnDelayMs);
    TEST_ASSERT_EQUAL_UINT32(300, drain.turnSpeedDegS);
    IrChannelEntry ir[IrSensing::CHANNELS];
    TEST_ASSERT_EQUAL_UINT8(3, irChannels(rig.config, ir));
    TEST_ASSERT_EQUAL_UINT8(3, ir[0].channel);
    TEST_ASSERT_EQUAL_UINT16(180, ir[0].clearBuild);
    TEST_ASSERT_EQUAL_UINT16(720, ir[0].ballBuild);
    TEST_ASSERT_EQUAL_UINT8(1, ir[0].order);
    TEST_ASSERT_TRUE(ir[0].sensor == IrSensor::SCOOP);
    TEST_ASSERT_FALSE(ir[0].inverted);
    TEST_ASSERT_EQUAL_UINT8(11, ir[1].channel);
    TEST_ASSERT_EQUAL_UINT16(1023, ir[1].clearBuild);
    TEST_ASSERT_EQUAL_UINT16(0, ir[1].ballBuild);
    TEST_ASSERT_EQUAL_UINT8(0, ir[1].order);
    TEST_ASSERT_TRUE(ir[1].sensor == IrSensor::DRAIN);
    TEST_ASSERT_TRUE(ir[1].inverted);
    // An entry without a sensor serves none and is not inverted.
    TEST_ASSERT_TRUE(ir[2].sensor == IrSensor::NONE);
    TEST_ASSERT_FALSE(ir[2].inverted);
}

static void testClamp() {
    Rig rig("audio:\n"
            "  music_volume: 2\n"
            "  effects_volume: -1\n"
            "backlight:\n"
            "  brightness: 1.5\n"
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
            "  bottom_edge: 300\n"
            "servo:\n"
            "  start_deg: -4\n"
            "  end_deg: 90\n"
            "  speed_deg_s: 79.6\n"
            "drain:\n"
            "  wait_ms: 20\n"
            "  jiggle_rounds: -1\n"
            "  jiggle_turns: 90\n"
            "  jiggle_delay_ms: 9000\n"
            "  jiggle_speed_deg_s: 900\n"
            "ir:\n"
            "  channels:\n"
            "    - { channel: 300, clear_build: -4, ball_build: 2000, order: 2.6 }\n",
            false);
    const SolenoidDriver::Settings coils = solenoidSettings(rig.config);
    const uint32_t wantMs[COILS] = {SolenoidDriver::PULL_MIN_MS, SolenoidDriver::PULL_MAX_MS, 13,
                                    12};
    TEST_ASSERT_EQUAL_UINT32_ARRAY(wantMs, coils.pullMs, COILS);
    const Sounds::Settings sounds = soundSettings(rig.config);
    TEST_ASSERT_EQUAL_FLOAT(Sounds::VOLUME_MAX, sounds.musicVolume);
    TEST_ASSERT_EQUAL_FLOAT(Sounds::VOLUME_MIN, sounds.effectsVolume);
    TEST_ASSERT_EQUAL_FLOAT(Backlight::LEVEL_MAX, screenLevel(rig.config));
    const Touch::Settings touch = touchSettings(rig.config);
    TEST_ASSERT_EQUAL_UINT16(Touch::RAW_MAX, touch.rawLeft);
    TEST_ASSERT_EQUAL_UINT16(0, touch.rawRight);
    TEST_ASSERT_EQUAL_UINT16(8, touch.rawTop);
    TEST_ASSERT_EQUAL_UINT16(300, touch.rawBottom);
    const ServoDriver::Settings servo = servoSettings(rig.config);
    TEST_ASSERT_EQUAL_UINT8(0, servo.startDeg);
    TEST_ASSERT_EQUAL_UINT8(ServoDriver::ANGLE_LIMIT_DEG, servo.endDeg);
    TEST_ASSERT_EQUAL_UINT32(80, servo.speedDegS);
    const Drain::Settings drain = drainSettings(rig.config);
    TEST_ASSERT_EQUAL_UINT32(Drain::WAIT_MIN_MS, drain.waitMs);
    TEST_ASSERT_EQUAL_UINT8(0, drain.rounds);
    TEST_ASSERT_EQUAL_UINT8(Drain::TURNS_MAX, drain.turns);
    TEST_ASSERT_EQUAL_UINT32(Drain::DELAY_MAX_MS, drain.turnDelayMs);
    TEST_ASSERT_EQUAL_UINT32(ServoDriver::SPEED_MAX_DEG_S, drain.turnSpeedDegS);
    IrChannelEntry ir[IrSensing::CHANNELS];
    TEST_ASSERT_EQUAL_UINT8(1, irChannels(rig.config, ir));
    // A channel past the range stays past the channels, so the driver leaves it out.
    TEST_ASSERT_EQUAL_UINT8(UINT8_MAX, ir[0].channel);
    TEST_ASSERT_EQUAL_UINT16(0, ir[0].clearBuild);
    TEST_ASSERT_EQUAL_UINT16(IrPhases::FULL_SCALE, ir[0].ballBuild);
    TEST_ASSERT_EQUAL_UINT8(3, ir[0].order);
}

static void testIrEntries() {
    std::string text = "ir:\n  channels:\n    - { order: 5 }\n    - { channel: 4 }\n";
    for (uint8_t i = 2; i < IrSensing::CHANNELS + 2; ++i) {
        text += "    - { channel: " + std::to_string(i % IrSensing::CHANNELS) + " }\n";
    }
    Rig rig(text.c_str());
    const uint8_t before = warningList.count();
    IrChannelEntry ir[IrSensing::CHANNELS];
    TEST_ASSERT_EQUAL_UINT8(IrSensing::CHANNELS, irChannels(rig.config, ir));
    // An entry without a channel gets one past the last, without figures 0 and without an order
    // its place.
    TEST_ASSERT_EQUAL_UINT8(IrSensing::CHANNELS, ir[0].channel);
    TEST_ASSERT_EQUAL_UINT8(5, ir[0].order);
    TEST_ASSERT_EQUAL_UINT8(4, ir[1].channel);
    TEST_ASSERT_EQUAL_UINT16(0, ir[1].clearBuild);
    TEST_ASSERT_EQUAL_UINT16(0, ir[1].ballBuild);
    TEST_ASSERT_EQUAL_UINT8(1, ir[1].order);
    TEST_ASSERT_EQUAL_UINT8(IrSensing::CHANNELS - 1, ir[IrSensing::CHANNELS - 1].channel);
    TEST_ASSERT_EQUAL_UINT8(before + 1, warningList.count());
    WarningEntry e;
    TEST_ASSERT_TRUE(warningList.read(before, e));
    TEST_ASSERT_EQUAL_STRING("config", e.who);
    TEST_ASSERT_EQUAL_STRING("ir.channels holds 18 entries, the first 16 are taken", e.text);
}

static void testHitTargets() {
    Rig rig("hit_targets:\n"
            "  - {pin: 11, event: \"target_hit:3\"}\n"
            "  - {pin: 6, event: \"bell_hit:1\"}\n"
            "  - {pin: 3, event: \"target_hit:4\"}\n"
            "  - {pin: 1, event: \"target_hit:4\"}\n"
            "  - {pin: 11, event: \"target_hit:5\"}\n"
            "  - {pin: 7, event: \"ramp_passed:1\"}\n"
            "  - {pin: 8, event: \"bell_hit:0\"}\n"
            "  - {pin: 12, event: \"target_hit\"}\n"
            "  - {pin: 13}\n");
    const uint8_t before = warningList.count();
    const HitTargets::Settings s = hitTargetSettings(rig.config, SwitchPins{});
    TEST_ASSERT_EQUAL_UINT8(2, s.count);
    TEST_ASSERT_EQUAL_UINT8(10, s.targets[0].source);
    TEST_ASSERT_TRUE(s.targets[0].type == EventType::TARGET_HIT);
    TEST_ASSERT_EQUAL_UINT8(3, s.targets[0].number);
    TEST_ASSERT_EQUAL_UINT8(5, s.targets[1].source);
    TEST_ASSERT_TRUE(s.targets[1].type == EventType::BELL_HIT);
    TEST_ASSERT_EQUAL_UINT8(1, s.targets[1].number);
    TEST_ASSERT_EQUAL_UINT8(before + 2, warningList.count());
    const char* const expected[] = {
        "3 entries of hit_targets, the first 2, name no free contact pin",
        "4 entries of hit_targets, the first 5, raise no bell_hit or target_hit",
    };
    for (uint8_t i = 0; i < 2; ++i) {
        WarningEntry e;
        TEST_ASSERT_TRUE(warningList.read(uint8_t(before + i), e));
        TEST_ASSERT_EQUAL_STRING("config", e.who);
        TEST_ASSERT_EQUAL_STRING(expected[i], e.text);
    }
}

// Checks that the warning at place i of the list comes from the config with the text given.
static void assertWarning(uint8_t i, const char* text) {
    WarningEntry e;
    TEST_ASSERT_TRUE(warningList.read(i, e));
    TEST_ASSERT_EQUAL_STRING("config", e.who);
    TEST_ASSERT_EQUAL_STRING(text, e.text);
}

static void testSwitchPins() {
    const uint8_t before = warningList.count();
    {
        Rig rig("toggle_switch: {pin: 12}\n"
                "flipper_buttons: {left_pin: 13}\n"
                "hit_targets:\n"
                "  - {pin: 3, event: \"target_hit:1\"}\n"
                "  - {pin: 9, event: \"target_hit:2\"}\n");
        const SwitchPins p = switchPins(rig.config);
        TEST_ASSERT_EQUAL_UINT8(12, p.toggle);
        TEST_ASSERT_EQUAL_UINT8(13, p.flipperLeft);
        TEST_ASSERT_EQUAL_UINT8(10, p.flipperRight);
        // The hit targets take E-3 and E-9, which the switches left.
        const HitTargets::Settings s = hitTargetSettings(rig.config, p);
        TEST_ASSERT_EQUAL_UINT8(2, s.count);
        TEST_ASSERT_EQUAL_UINT8(2, s.targets[0].source);
        TEST_ASSERT_EQUAL_UINT8(8, s.targets[1].source);
        TEST_ASSERT_EQUAL_UINT8(before, warningList.count());
    }
    // Two switches the machine lacks clash with nothing, and leave their pins to the targets.
    {
        Rig rig("toggle_switch: {pin: 0}\n"
                "flipper_buttons: {left_pin: 0, right_pin: 0}\n"
                "hit_targets: [{pin: 10, event: \"bell_hit:1\"}]\n");
        const SwitchPins p = switchPins(rig.config);
        TEST_ASSERT_EQUAL_UINT8(0, p.toggle);
        TEST_ASSERT_EQUAL_HEX16(0, p.mask());
        TEST_ASSERT_EQUAL_UINT8(1, hitTargetSettings(rig.config, p).count);
        TEST_ASSERT_EQUAL_UINT8(before, warningList.count());
    }
    // The toggle switch sits on the right button's default pin.
    {
        Rig rig("toggle_switch: {pin: 10}\n");
        TEST_ASSERT_EQUAL_UINT8(SwitchPins{}.toggle, switchPins(rig.config).toggle);
        assertWarning(before,
                      "toggle_switch and flipper_buttons clash, the default pins are taken");
    }
    // A switch on a stock target's pin takes the target's place.
    {
        Rig rig("toggle_switch: {pin: 4}\n");
        const HitTargets::Settings s = hitTargetSettings(rig.config, switchPins(rig.config));
        TEST_ASSERT_EQUAL_UINT8(3, s.count);
        TEST_ASSERT_EQUAL_UINT8(4, s.targets[0].source);
        assertWarning(before + 1, "1 stock hit targets sit on a switch's pin and are left out");
    }
    TEST_ASSERT_EQUAL_UINT8(before + 2, warningList.count());
}

int main() {
    logger.begin(LogFileStart{}, LogFileStart{});
    UNITY_BEGIN();
    RUN_TEST(testDefaults);
    RUN_TEST(testValues);
    RUN_TEST(testLamps);
    RUN_TEST(testLampMistakes);
    RUN_TEST(testIrEntries);
    RUN_TEST(testHitTargets);
    RUN_TEST(testSwitchPins);
    // The clamped values fill the warning list, which keeps the first 16 warnings, so the tests
    // that read their warnings from the list run before.
    RUN_TEST(testClamp);
    return UNITY_END();
}
