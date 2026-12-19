// Tests on the computer whether the IR recorder measures the ball sensors, saves their pairs into
// the config and sets the read order. It runs on the IR driver over the fake phases, and on a
// config read from a fake card in memory.
//
//   sensors   the sensors come in the read order with their names, and each is recorded, not
//             recorded or to be recorded again
//   measure   a clear measurement and a ball measurement arrive without waiting and show their
//             progress, and a ball comes only after a clear track
//   save      a sensor's pair goes into its entry of ir.channels, and a ball that changes nothing
//             or a sensor the machine lacks is refused
//   order     the read order puts the weakest sensor last, the sensors that move lose their pairs,
//             and nothing is measured or saved until a restart
//   no-readings  readings that stop fail the measurement
//
// Run: pio test -e computer, which runs in CI as well.

#include "components/config-keys.h"
#include "components/config-settings.h"
#include "components/config.h"
#include "components/file-system.h"
#include "drivers/ir-sensing.h"
#include "host/ir-recorder.h"
#include "logging/logger.h"
#include <algorithm>
#include <cmath>
#include <map>
#include <string>
#include <unity.h>

constexpr char PATH[] = "/config.yml";
constexpr uint32_t T0_US = 5000000;   // the driver's begin(), some time after the start
constexpr uint32_t US_PER_MS = 1000;
constexpr uint32_t US_PER_S = 1000000;
constexpr uint16_t DARK = 50;    // the room's light on a sensor, in steps
constexpr uint16_t CLEAR = 20;   // a sensor's value over a clear track
constexpr int32_t PERCENT = 100;

// Three sensors: two recorded, of which channel 5's values fit no longer, and one without values.
constexpr char CONFIG[] = R"(ir:
  channels:
    - {channel: 2, clear_build: 20, ball_build: 100, order: 0, sensor: top_lane_1}
    - {channel: 5, clear_build: 200, ball_build: 400, order: 1}
    - {channel: 7, order: 2, sensor: scoop}
)";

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

// The service with the storage task played by the test.
struct TestService : StorageService {
    explicit TestService(FakeCard& card) : StorageService(card) {}
    ~TestService() = default;
    void pause() override { serveNext(); }
    void serveAll() {
        while (serveNext()) {
        }
    }
};

// A log file whose writes end at once.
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

static LogFile logA;
static LogFile logB;
static uint8_t logBuffer[16384];
static Logger logger(logA, logB, logBuffer, sizeof(logBuffer));

// The recorder over a driver on fake phases and a config on a card in memory. Each sensor reads
// the value a test sets, lit over the room's light.
struct Rig {
    FakeCard card;
    TestService storage{card};
    FileSystem files{storage};
    Config config{files, PATH};
    EventQueue queue;
    IrPhases phases;
    IrSensing driver{phases, queue};
    IrRecorder recorder{driver, config};
    uint16_t value[IrSensing::CHANNELS];
    size_t starts = 0;

    Rig() {
        std::fill(std::begin(value), std::end(value), CLEAR);
        card.files[PATH] = CONFIG;
        TEST_ASSERT_TRUE(storage.mount());
        config.begin();
        IrChannelEntry entries[IrSensing::CHANNELS];
        driver.configure(entries, irChannels(config, entries));
        phases.onIdle = [this] { cycle(); };
        GPT2_CNT = T0_US;
        TEST_ASSERT_TRUE(driver.begin());
        recorder.begin();
    }

    // Feeds one phase in the read order the driver started the phases with.
    void phase(bool lit) {
        uint16_t readings[IrSensing::CHANNELS] = {};
        const uint8_t count = uint8_t(phases.inputs.size());
        for (uint8_t at = 0; at < count; ++at) {
            const uint8_t c = phases.inputs[at];
            readings[at] = lit ? uint16_t(DARK + value[c]) : DARK;
        }
        GPT2_CNT = GPT2_CNT + phases.phasesUs.back();
        fakeMillis = GPT2_CNT / US_PER_MS;
        phases.feed(lit, readings, count);
    }

    // Feeds a lit phase and the dark phase that closes its cycle.
    void cycle() {
        if (!phases.running) {
            return;
        }
        if (starts != phases.phasesUs.size()) {
            starts = phases.phasesUs.size();
            phase(false);
        }
        phase(true);
        phase(false);
    }

    // Feeds the cycles a measurement takes and hands its readings over.
    void measure() {
        for (uint32_t i = 0; i < IrSensing::CAL_READINGS; ++i) {
            cycle();
        }
        recorder.update();
    }

    // Lets the storage task write what the config saves.
    void store() {
        recorder.update();
        storage.serveAll();
        recorder.update();
        storage.serveAll();
    }

    // Gets a number of an entry of ir.channels, -1 where it has none.
    double field(unsigned entry, const char* name) {
        char key[64];
        snprintf(key, sizeof key, "ir.channels.%u.%s", entry, name);
        return config.get(key, 0, IrPhases::FULL_SCALE).value_or(-1);
    }
};

void setUp() {}
void tearDown() {}

static void testSensors() {
    Rig rig;
    SensorRecording::Sensor sensors[SensorRecording::SENSORS];
    TEST_ASSERT_EQUAL_UINT8(3, rig.recorder.sensors(sensors));
    TEST_ASSERT_EQUAL_UINT8(2, sensors[0].channel);
    TEST_ASSERT_EQUAL_STRING("Top lane 1", sensors[0].name);
    TEST_ASSERT_TRUE(sensors[0].recorded == SensorRecording::Recorded::YES);
    // Channel 5 serves no sensor, and its values lie far from what it reads.
    TEST_ASSERT_EQUAL_UINT8(5, sensors[1].channel);
    TEST_ASSERT_EQUAL_STRING("Sensor 5", sensors[1].name);
    TEST_ASSERT_TRUE(sensors[1].recorded == SensorRecording::Recorded::AGAIN);
    TEST_ASSERT_EQUAL_UINT8(7, sensors[2].channel);
    TEST_ASSERT_EQUAL_STRING("Scoop", sensors[2].name);
    TEST_ASSERT_TRUE(sensors[2].recorded == SensorRecording::Recorded::NO);
}

static void testMeasure() {
    Rig rig;
    int32_t percent = -1;
    TEST_ASSERT_TRUE(rig.recorder.step(percent) == SensorRecording::Step::REST);
    // A ball needs a clear track first, and a channel the machine lacks gets none.
    TEST_ASSERT_FALSE(rig.recorder.measureBall(7));
    TEST_ASSERT_TRUE(rig.recorder.measureClear());
    TEST_ASSERT_FALSE(rig.recorder.measureClear());
    TEST_ASSERT_EQUAL_UINT8(SensorRecording::SENSORS, rig.recorder.measuring());
    TEST_ASSERT_TRUE(rig.recorder.step(percent) == SensorRecording::Step::MEASURING);
    TEST_ASSERT_EQUAL_INT32(0, percent);
    // Half the readings show about half the progress, and nothing waited for them.
    const uint32_t idles = rig.phases.idles;
    for (uint32_t i = 0; i < IrSensing::CAL_READINGS / 2; ++i) {
        rig.cycle();
    }
    rig.recorder.update();
    TEST_ASSERT_TRUE(rig.recorder.step(percent) == SensorRecording::Step::MEASURING);
    TEST_ASSERT_INT32_WITHIN(5, PERCENT / 2, percent);
    rig.measure();
    TEST_ASSERT_EQUAL_UINT32(idles, rig.phases.idles);
    TEST_ASSERT_TRUE(rig.recorder.step(percent) == SensorRecording::Step::MEASURED);
    TEST_ASSERT_EQUAL_INT32(PERCENT, percent);
    TEST_ASSERT_TRUE(rig.recorder.clearMeasured());
    TEST_ASSERT_FALSE(rig.recorder.measureBall(3));
    rig.value[7] = 80;
    TEST_ASSERT_TRUE(rig.recorder.measureBall(7));
    TEST_ASSERT_EQUAL_UINT8(7, rig.recorder.measuring());
    rig.measure();
    TEST_ASSERT_TRUE(rig.recorder.step(percent) == SensorRecording::Step::MEASURED);
    IrSurvey clear = {};
    IrSurvey ball = {};
    TEST_ASSERT_TRUE(rig.recorder.measured(7, clear, ball));
    TEST_ASSERT_FLOAT_WITHIN(0.01f, float(CLEAR), clear.mean);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 80.0f, ball.mean);
    TEST_ASSERT_TRUE(rig.recorder.pair(7) == IrRecorder::Pair::MEASURED);
    TEST_ASSERT_TRUE(rig.recorder.pair(2) == IrRecorder::Pair::NONE);
    TEST_ASSERT_FALSE(rig.recorder.measured(3, clear, ball));
}

static void testSave() {
    Rig rig;
    TEST_ASSERT_EQUAL_STRING("Measure clear and ball first.", rig.recorder.save(7));
    TEST_ASSERT_TRUE(rig.recorder.measureClear());
    rig.measure();
    rig.value[7] = 80;
    TEST_ASSERT_TRUE(rig.recorder.measureBall(7));
    rig.measure();
    TEST_ASSERT_NULL(rig.recorder.save(7));
    rig.store();
    TEST_ASSERT_EQUAL_DOUBLE(20, rig.field(2, "clear_build"));
    TEST_ASSERT_EQUAL_DOUBLE(80, rig.field(2, "ball_build"));
    TEST_ASSERT_TRUE(rig.recorder.pair(7) == IrRecorder::Pair::SAVED);
    TEST_ASSERT_NOT_EQUAL(std::string::npos, rig.card.files[PATH].find("ball_build: 80"));
    SensorRecording::Sensor sensors[SensorRecording::SENSORS];
    rig.recorder.sensors(sensors);
    TEST_ASSERT_TRUE(sensors[2].recorded == SensorRecording::Recorded::YES);
    // A ball that leaves the value where the clear track had it is refused, and the config keeps
    // the old pair.
    TEST_ASSERT_TRUE(rig.recorder.measureBall(2));
    rig.measure();
    TEST_ASSERT_EQUAL_STRING("The ball changes nothing.", rig.recorder.save(2));
    TEST_ASSERT_EQUAL_DOUBLE(100, rig.field(0, "ball_build"));
    // A ball that lowers the value, as in a beam it breaks, is saved.
    rig.value[2] = 5;
    TEST_ASSERT_TRUE(rig.recorder.measureBall(2));
    rig.measure();
    TEST_ASSERT_NULL(rig.recorder.save(2));
    rig.store();
    TEST_ASSERT_EQUAL_DOUBLE(5, rig.field(0, "ball_build"));
    TEST_ASSERT_EQUAL_STRING("No such sensor.", rig.recorder.save(3));
}

static void testOrder() {
    Rig rig;
    uint8_t moved = 0xFF;
    TEST_ASSERT_TRUE(rig.recorder.measureClear());
    rig.measure();
    // Swings of 80, 20 and 50: the weakest, channel 5, goes last.
    const uint16_t balls[][2] = {{2, 100}, {5, 40}};
    for (const auto& b : balls) {
        rig.value[b[0]] = b[1];
        TEST_ASSERT_TRUE(rig.recorder.measureBall(uint8_t(b[0])));
        rig.measure();
        rig.value[b[0]] = CLEAR;
    }
    TEST_ASSERT_EQUAL_STRING("Record every sensor first.", rig.recorder.order(moved));
    TEST_ASSERT_EQUAL_UINT8(0, moved);
    rig.value[7] = 70;
    TEST_ASSERT_TRUE(rig.recorder.measureBall(7));
    rig.measure();
    TEST_ASSERT_FALSE(rig.recorder.reordered());
    TEST_ASSERT_NULL(rig.recorder.order(moved));
    rig.store();
    TEST_ASSERT_EQUAL_UINT8(2, moved);
    TEST_ASSERT_TRUE(rig.recorder.reordered());
    TEST_ASSERT_EQUAL_DOUBLE(0, rig.field(0, "order"));
    TEST_ASSERT_EQUAL_DOUBLE(2, rig.field(1, "order"));
    TEST_ASSERT_EQUAL_DOUBLE(1, rig.field(2, "order"));
    // Channel 2 keeps its place and its new pair, and the two that moved lose theirs.
    TEST_ASSERT_EQUAL_DOUBLE(100, rig.field(0, "ball_build"));
    TEST_ASSERT_EQUAL_DOUBLE(-1, rig.field(1, "clear_build"));
    TEST_ASSERT_EQUAL_DOUBLE(-1, rig.field(2, "ball_build"));
    SensorRecording::Sensor sensors[SensorRecording::SENSORS];
    rig.recorder.sensors(sensors);
    TEST_ASSERT_TRUE(sensors[0].recorded == SensorRecording::Recorded::YES);
    TEST_ASSERT_TRUE(sensors[1].recorded == SensorRecording::Recorded::AGAIN);
    TEST_ASSERT_TRUE(sensors[2].recorded == SensorRecording::Recorded::AGAIN);
    // The driver still reads in the old order, so nothing is measured or saved until a restart.
    TEST_ASSERT_FALSE(rig.recorder.measureClear());
    TEST_ASSERT_FALSE(rig.recorder.measureBall(5));
    TEST_ASSERT_EQUAL_STRING("Restart the machine first.", rig.recorder.save(2));
    TEST_ASSERT_EQUAL_STRING("Restart the machine first.", rig.recorder.order(moved));
}

static void testNoReadings() {
    Rig rig;
    TEST_ASSERT_TRUE(rig.recorder.measureClear());
    const uint32_t neededUs = IrSensing::CAL_READINGS * 2 * rig.phases.phasesUs.back();
    GPT2_CNT = GPT2_CNT + 2 * neededUs + US_PER_S;
    rig.recorder.update();
    int32_t percent = -1;
    TEST_ASSERT_TRUE(rig.recorder.step(percent) == SensorRecording::Step::FAILED);
    TEST_ASSERT_EQUAL_INT32(0, percent);
    TEST_ASSERT_FALSE(rig.recorder.clearMeasured());
    // A new measurement starts after the failed one.
    TEST_ASSERT_TRUE(rig.recorder.measureClear());
}

int main() {
    logger.begin(LogFileStart{}, LogFileStart{});
    UNITY_BEGIN();
    RUN_TEST(testSensors);
    RUN_TEST(testMeasure);
    RUN_TEST(testSave);
    RUN_TEST(testOrder);
    RUN_TEST(testNoReadings);
    return UNITY_END();
}
