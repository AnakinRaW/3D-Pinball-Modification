// Tests on the computer whether the break beam driver turns the IR driver's changes of the drain's
// channel into one BALL_DRAINED per crossing and reports a beam that stays broken. An IR driver on
// a fake IrPhases reads a reflective sensor and the beam, and a test feeds it the beam's values
// phase by phase, as the converters' interrupt would.
//
//   no-drain       a driver whose IR driver gives the drain no channel fails to begin and warns
//   no-queue       a driver whose event queue takes no further queue fails to begin and warns
//   at-start       begin() takes the drain's channel, and a beam broken at the start fails 5 s
//                  later
//   crossing       a break after a clear beam gives one BALL_DRAINED from gate 0 in the reading
//                  that broke it, and the clear gives none
//   flicker        a beam clear for less than 10 ms between two breaks gives one event, a longer
//                  clear two
//   stays-broken   a beam broken for 5 s fails, and works again once clear
//   wrap           the flicker window and the fault time hold across the wrap of nowUs()
//   pull           the pull fakes the channel's ball and clear values, and a driver not begun
//                  refuses
//   second-driver  a second driver's begin() fails with a warning, and it answers with empty data
//
// One driver holds the IR driver's listener for the whole program, and at-start begins it.
// no-drain and no-queue need the listener free, so they run first.
//
// Run: pio test -e computer, which runs in CI as well.

#include "drivers/break-beam.h"
#include "drivers/ir-phases.h"
#include "drivers/ir-sensing.h"
#include "logging/logger.h"
#include <string>
#include <unity.h>

constexpr uint32_t T0_US = 5000000;   // the IR driver's begin(), some time after the start
constexpr uint32_t US_PER_MS = 1000;
constexpr uint32_t FAIL_US = BreakBeamDriver::FAIL_MS * US_PER_MS;
constexpr uint32_t DEAD_US = BreakBeamDriver::DEAD_US;
constexpr uint32_t EVENTS = 8;
constexpr uint32_t FILL_DEPTH = 2;   // no-queue: each queue that fills the event queue
constexpr size_t LOG_BYTES = 1024;

// The drain's beam on an IR channel, values in converter steps.
constexpr uint8_t SENSOR = 0;      // a reflective sensor on the track
constexpr uint8_t IR_BEAM = 15;    // the drain's channel, the IR board's channel 16
constexpr uint16_t IR_DARK = 50;   // the room's light at the receiver
constexpr uint16_t IR_LIT = 100;   // the beam reaches the receiver
constexpr uint16_t IR_CUT = 20;    // a ball breaks it
constexpr uint16_t SENSOR_CLEAR = 20;
constexpr uint16_t SENSOR_BALL = 100;
constexpr uint32_t IR_CYCLE_US = 1200;   // a lit and a dark phase of 600 us
// Cycles of a clear beam that stay under DEAD_US, and cycles that pass it. A clear beam takes two
// readings before the IR driver releases it, and its break one.
constexpr uint32_t SHORT_CLEAR = DEAD_US / IR_CYCLE_US - 2;
constexpr uint32_t LONG_CLEAR = DEAD_US / IR_CYCLE_US + 2;
constexpr uint32_t SETTLE = 1000;   // cycles of a clear beam that no flicker window reaches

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

// The firmware's log, which no-drain begins. It lives as long as the program, since logWarning()
// keeps writing to the logger that began last.
static LogFile logA;
static LogFile logB;
static uint8_t logBuffer[LOG_BYTES];
static Logger logger(logA, logB, logBuffer, sizeof(logBuffer));

// Gets whether the log holds a line, once its waiting lines have reached the file.
static bool logged(const char* line) {
    logger.flush();
    logger.update();
    logger.update();
    return logA.content.find(line) != std::string::npos;
}

// An IR driver on a fake IrPhases: a reflective sensor on SENSOR and the beam on IR_BEAM, which
// serves the drain where drain is set.
struct IrBench {
    EventQueue events;
    IrPhases phases;
    IrSensing ir{phases, events};
    uint16_t value[IrSensing::CHANNELS];
    size_t starts = 0;

    explicit IrBench(bool drain) {
        for (uint16_t& v : value) {
            v = SENSOR_CLEAR;
        }
        value[IR_BEAM] = IR_LIT;
        phases.onIdle = [this] { cycle(); };
        const IrChannelEntry entries[] = {
            {SENSOR, SENSOR_CLEAR, SENSOR_BALL, 0, IrSensor::SCOOP, false},
            {IR_BEAM, IR_LIT, IR_CUT, 1, drain ? IrSensor::DRAIN : IrSensor::NONE, true}};
        ir.configure(entries, 2);
    }

    // Feeds one phase in the driver's read order.
    void phase(bool lit) {
        uint16_t readings[IrSensing::CHANNELS] = {};
        const uint8_t count = uint8_t(phases.inputs.size());
        for (uint8_t at = 0; at < count; ++at) {
            readings[at] = lit ? uint16_t(IR_DARK + value[phases.inputs[at]]) : IR_DARK;
        }
        GPT2_CNT = GPT2_CNT + phases.phasesUs.back();
        phases.feed(lit, readings, count);
    }

    // Feeds a lit and a dark phase, which gives every channel one value.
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

    // Gives the beam a value for n cycles.
    void hold(uint16_t steps, uint32_t n) {
        value[IR_BEAM] = steps;
        for (uint32_t i = 0; i < n; ++i) {
            cycle();
        }
    }
};

static IrBench bench(true);
static IrBench plain(false);
static EventQueue queue;
static BreakBeamDriver beam(queue, bench.ir);
static DriverEvent out[EVENTS];

// Gets the events published since the last call.
static uint32_t taken() {
    return queue.read(out, EVENTS);
}

// Clears the beam long enough that the next break is a crossing.
static void settle() {
    bench.hold(IR_LIT, SETTLE);
    taken();
}

static void testNoDrain() {
    logger.begin(LogFileStart{}, LogFileStart{});
    BreakBeamDriver none(queue, plain.ir);
    GPT2_CNT = T0_US;
    TEST_ASSERT_FALSE(none.begin());
    TEST_ASSERT_TRUE(logged(" W break-beam no entry of ir.channels names the drain\n"));
    uint8_t channel = 0;
    TEST_ASSERT_FALSE(none.irChannel(channel));
    TEST_ASSERT_FALSE(none.blocked());
    TEST_ASSERT_EQUAL_UINT16(0, none.failed().parts);
}

static void testNoQueue() {
    EventQueue full;
    DriverEvent storage[EventQueue::PRODUCERS][FILL_DEPTH];
    EventQueue::Producer* attached = nullptr;
    for (auto& s : storage) {
        TEST_ASSERT_TRUE(full.attach(s, FILL_DEPTH, attached));
    }
    BreakBeamDriver starved(full, bench.ir);
    GPT2_CNT = T0_US;
    TEST_ASSERT_FALSE(starved.begin());
    TEST_ASSERT_TRUE(logged(" W break-beam the event queue takes no further queue\n"));
    TEST_ASSERT_FALSE(starved.blocked());
    GPT2_CNT = T0_US + FAIL_US;
    TEST_ASSERT_EQUAL_UINT16(0, starved.failed().parts);
}

static void testAtStart() {
    GPT2_CNT = T0_US;
    TEST_ASSERT_TRUE(bench.ir.begin());
    // A ball sits in the beam as the break beam driver begins.
    bench.hold(IR_CUT, 1);
    const uint32_t begun = GPT2_CNT;
    TEST_ASSERT_TRUE(beam.begin());
    TEST_ASSERT_TRUE(logged(" I break-beam the beam sits on IR channel 15\n"));
    uint8_t channel = 0;
    TEST_ASSERT_TRUE(beam.irChannel(channel));
    TEST_ASSERT_EQUAL_UINT8(IR_BEAM, channel);
    // A second call answers as the first.
    TEST_ASSERT_TRUE(beam.begin());
    TEST_ASSERT_TRUE(beam.blocked());
    TEST_ASSERT_EQUAL_UINT32(0, taken());
    // The fault counts from begin(), not from the break.
    GPT2_CNT = begun + FAIL_US - 1;
    TEST_ASSERT_EQUAL_UINT16(0, beam.failed().parts);
    GPT2_CNT = begun + FAIL_US;
    TEST_ASSERT_EQUAL_UINT16(1, beam.failed().parts);
    TEST_ASSERT_EQUAL_UINT32(0, taken());
}

static void testCrossing() {
    settle();
    TEST_ASSERT_FALSE(beam.blocked());
    const uint32_t before = GPT2_CNT;
    // One reading of a broken beam drains the ball.
    bench.hold(IR_CUT, 1);
    TEST_ASSERT_TRUE(beam.blocked());
    TEST_ASSERT_EQUAL_UINT32(1, taken());
    TEST_ASSERT_EQUAL_UINT16(uint16_t(DriverEventType::BALL_DRAINED), uint16_t(out[0].type));
    TEST_ASSERT_EQUAL_UINT8(BreakBeamDriver::GATE, out[0].source);
    TEST_ASSERT_TRUE(out[0].time > before && out[0].time <= GPT2_CNT);
    TEST_ASSERT_EQUAL_HEX32(0, out[0].payload);
    // The ball leaves the beam, which publishes nothing.
    bench.hold(IR_LIT, 2);
    TEST_ASSERT_FALSE(beam.blocked());
    TEST_ASSERT_EQUAL_UINT32(0, taken());
}

static void testFlicker() {
    settle();
    bench.hold(IR_CUT, 1);
    TEST_ASSERT_EQUAL_UINT32(1, taken());
    // The beam's edge flickers as the ball leaves: clear for less than DEAD_US, then broken.
    bench.hold(IR_LIT, SHORT_CLEAR);
    TEST_ASSERT_FALSE(beam.blocked());
    bench.hold(IR_CUT, 1);
    TEST_ASSERT_EQUAL_UINT32(0, taken());
    // Clear for longer than DEAD_US, and the next break is a further crossing.
    bench.hold(IR_LIT, LONG_CLEAR);
    bench.hold(IR_CUT, 1);
    TEST_ASSERT_EQUAL_UINT32(1, taken());
    bench.hold(IR_LIT, 2);
}

static void testStaysBroken() {
    settle();
    TEST_ASSERT_EQUAL_UINT16(0, beam.failed().parts);
    bench.hold(IR_CUT, 1);
    taken();
    const uint32_t broke = GPT2_CNT;
    // A flicker while the ball sits in the beam starts the count afresh.
    bench.hold(IR_LIT, 2);
    bench.hold(IR_CUT, 1);
    TEST_ASSERT_EQUAL_UINT32(0, taken());
    const uint32_t again = GPT2_CNT;
    GPT2_CNT = broke + FAIL_US;
    TEST_ASSERT_EQUAL_UINT16(0, beam.failed().parts);
    GPT2_CNT = again + FAIL_US;
    const Fault f = beam.failed();
    TEST_ASSERT_EQUAL_UINT16(1, f.parts);
    TEST_ASSERT_EQUAL_UINT32(0, f.code);
    // The ball is taken out, and the beam works again.
    bench.hold(IR_LIT, 2);
    TEST_ASSERT_EQUAL_UINT16(0, beam.failed().parts);
    TEST_ASSERT_EQUAL_UINT32(0, taken());
}

static void testWrap() {
    // A clear that begins before the wrap of nowUs() and lasts past the flicker window drains the
    // break after the wrap.
    GPT2_CNT = UINT32_MAX - LONG_CLEAR / 2 * IR_CYCLE_US;
    bench.hold(IR_CUT, 1);
    taken();
    bench.hold(IR_LIT, LONG_CLEAR);
    TEST_ASSERT_TRUE(GPT2_CNT < UINT32_MAX / 2);
    bench.hold(IR_CUT, 1);
    TEST_ASSERT_EQUAL_UINT32(1, taken());
    // A clear across the wrap shorter than the window does not.
    GPT2_CNT = UINT32_MAX - SHORT_CLEAR / 2 * IR_CYCLE_US;
    bench.hold(IR_LIT, SHORT_CLEAR);
    TEST_ASSERT_TRUE(GPT2_CNT < UINT32_MAX / 2);
    bench.hold(IR_CUT, 1);
    TEST_ASSERT_EQUAL_UINT32(0, taken());
    // The beam stays broken across the wrap.
    GPT2_CNT = UINT32_MAX - FAIL_US / 2;
    bench.hold(IR_LIT, LONG_CLEAR);
    bench.hold(IR_CUT, 1);
    TEST_ASSERT_EQUAL_UINT32(1, taken());
    // The reading that broke the beam lies inside the last cycle.
    const uint32_t broke = GPT2_CNT;
    GPT2_CNT = broke - IR_CYCLE_US + FAIL_US - 1;
    TEST_ASSERT_EQUAL_UINT16(0, beam.failed().parts);
    GPT2_CNT = broke + FAIL_US;
    TEST_ASSERT_EQUAL_UINT16(1, beam.failed().parts);
    bench.hold(IR_LIT, 2);
}

static void testPull() {
    BreakBeamDriver idle(queue, bench.ir);
    TEST_ASSERT_FALSE(idle.pull(InputPull::UP));
    settle();
    TEST_ASSERT_TRUE(beam.pull(InputPull::UP));
    bench.hold(IR_LIT, 1);
    TEST_ASSERT_TRUE(beam.blocked());
    TEST_ASSERT_EQUAL_UINT32(1, taken());
    TEST_ASSERT_EQUAL_UINT16(uint16_t(DriverEventType::BALL_DRAINED), uint16_t(out[0].type));
    TEST_ASSERT_TRUE(beam.pull(InputPull::DOWN));
    bench.hold(IR_CUT, 2);
    TEST_ASSERT_FALSE(beam.blocked());
    // NONE hands the channel its sensor's values again, here a broken beam.
    TEST_ASSERT_TRUE(beam.pull(InputPull::NONE));
    bench.hold(IR_CUT, LONG_CLEAR);
    TEST_ASSERT_TRUE(beam.blocked());
    TEST_ASSERT_EQUAL_UINT32(0, taken());
    bench.hold(IR_LIT, 2);
}

static void testSecondDriver() {
    EventQueue otherQueue;
    BreakBeamDriver second(otherQueue, bench.ir);
    // Before begin() and after the failed begin(), the driver answers with empty data.
    TEST_ASSERT_FALSE(second.blocked());
    TEST_ASSERT_EQUAL_UINT16(0, second.failed().parts);
    TEST_ASSERT_FALSE(second.begin());
    TEST_ASSERT_TRUE(logged(" W break-beam another break beam driver holds the drain's channel\n"));
    TEST_ASSERT_FALSE(second.begin());
    // The first driver keeps the listener and its events.
    settle();
    bench.hold(IR_CUT, 1);
    TEST_ASSERT_FALSE(second.blocked());
    TEST_ASSERT_EQUAL_UINT16(0, second.failed().parts);
    TEST_ASSERT_EQUAL_UINT32(1, taken());
    DriverEvent none[1];
    TEST_ASSERT_EQUAL_UINT32(0, otherQueue.read(none, 1));
    TEST_ASSERT_TRUE(beam.blocked());
    bench.hold(IR_LIT, 2);
}

void setUp() {}
void tearDown() {}

int main() {
    UNITY_BEGIN();
    RUN_TEST(testNoDrain);
    RUN_TEST(testNoQueue);
    RUN_TEST(testAtStart);
    RUN_TEST(testCrossing);
    RUN_TEST(testFlicker);
    RUN_TEST(testStaysBroken);
    RUN_TEST(testWrap);
    RUN_TEST(testPull);
    RUN_TEST(testSecondDriver);
    return UNITY_END();
}
