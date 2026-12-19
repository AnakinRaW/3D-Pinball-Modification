// Tests on the computer whether the scoop component turns the scoop channel's ball into the scoop's
// pinball events, reports the ball resting there, fires the scoop's coil and lights the scoop lamp.
// The IR driver runs on a fake IrPhases, which a test hands readings, and the solenoid driver on
// the fake pins and timer of the Teensy core.
//
//   ball          the channel's ball gives BALL_IN_SCOOP, holding() and heldMs() follow it, and
//                 its release gives BALL_LEFT_SCOOP with the milliseconds it rested
//   other-events  the events of other channels and of other drivers go on
//   no-channel    without an entry that names the scoop every event goes on and no ball rests
//   fire          fire() pulls the scoop's coil once and refuses while the coil is on
//   lamp          the scoop lamp lights its LED
//
// Run: pio test -e computer, which runs in CI as well.

#include "components/scoop.h"
#include <unity.h>

constexpr uint32_t T0_US = 5000000;   // begin(), some time after the start
constexpr uint32_t US_PER_MS = 1000;
constexpr uint32_t PERIOD_US = DriverTick::PERIOD_US;
constexpr uint32_t LONG_US = 1000000;   // long past every pull and cool-down
constexpr uint8_t SCOOP = 4;            // the scoop's IR channel
constexpr uint8_t OTHER = 9;            // another sensor's IR channel
constexpr uint16_t DARK = 50;           // the room's light on a channel, in steps
constexpr uint16_t CLEAR = 20;          // a channel's value over a clear track
constexpr uint16_t BALL = 100;          // its value with a ball on it
constexpr uint32_t RESTING = 500;       // ball: the cycles the ball rests after its detection
constexpr uint32_t EVENTS = 8;
constexpr uint16_t LEDS = 2;   // the scoop lamp and another on chain A

// An IR driver on a fake IrPhases, whose channels read the values a test sets.
struct IrBench {
    EventQueue& queue;
    IrPhases phases;
    IrSensing ir{phases, queue};
    uint16_t value[IrSensing::CHANNELS];
    size_t starts = 0;

    IrBench(EventQueue& queue, const IrChannelEntry* entries, uint8_t count) : queue(queue) {
        for (uint16_t& v : value) {
            v = CLEAR;
        }
        phases.onIdle = [this] { cycle(); };
        ir.configure(entries, count);
    }

    // Feeds one phase in the driver's read order.
    void phase(bool lit) {
        uint16_t readings[IrSensing::CHANNELS] = {};
        const uint8_t count = uint8_t(phases.inputs.size());
        for (uint8_t at = 0; at < count; ++at) {
            readings[at] = lit ? uint16_t(DARK + value[phases.inputs[at]]) : DARK;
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

    // Gives a channel a value for n cycles.
    void hold(uint8_t channel, uint16_t steps, uint32_t n) {
        value[channel] = steps;
        for (uint32_t i = 0; i < n; ++i) {
            cycle();
        }
    }
};

const IrChannelEntry ENTRIES[] = {{OTHER, CLEAR, BALL, 0, IrSensor::ORBIT, false},
                                  {SCOOP, CLEAR, BALL, 1, IrSensor::SCOOP, false}};
const IrChannelEntry WITHOUT[] = {{SCOOP, CLEAR, BALL, 0, IrSensor::NONE, false}};

static EventQueue queue;
static IrBench bench(queue, ENTRIES, 2);
static IrBench unnamed(queue, WITHOUT, 1);
static DriverTick tick;
static SolenoidDriver coils(queue, tick);
static Lighting lighting;
static Lamps lamps(lighting);
static Scoop scoop(coils, bench.ir, lamps);
static DriverEvent out[EVENTS];

const uint16_t LED_SCOOP[] = {0};
const uint16_t LED_OTHER[] = {1};
const Lamps::LampSettings LAMPS[] = {
    {Scoop::LAMP, Lamps::Group::PLAYFIELD_LOWER, LED_SCOOP, 1},
    {"other", Lamps::Group::PLAYFIELD_LOWER, LED_OTHER, 1},
};

// The time of the next tick of the solenoid driver.
static uint32_t nextTickUs = 0;

// Moves the time on to timeUs. The tick runs at every period on the way.
static void runUntil(uint32_t timeUs) {
    uint32_t leftUs = timeUs - GPT2_CNT;
    while (nextTickUs - GPT2_CNT <= leftUs) {
        leftUs -= nextTickUs - GPT2_CNT;
        GPT2_CNT = nextTickUs;
        if (fakeTimers.running != nullptr) {
            fakeTimers.running->fire();
        }
        nextTickUs += PERIOD_US;
    }
    GPT2_CNT = timeUs;
}

// The solenoid driver's busy wait: the time moves on, and the tick runs.
static void wait(uint32_t us) {
    runUntil(GPT2_CNT + us);
}

// Gets the events published since the last call.
static uint32_t taken() {
    return queue.read(out, EVENTS);
}

void setUp() {}

void tearDown() {}

static void testBall() {
    GPT2_CNT = T0_US;
    TEST_ASSERT_TRUE(bench.ir.begin());
    taken();
    TEST_ASSERT_FALSE(scoop.holding());
    TEST_ASSERT_EQUAL_UINT32(0, scoop.heldMs());

    // Two readings with the ball detect it.
    bench.hold(SCOOP, BALL, 2);
    TEST_ASSERT_EQUAL_UINT32(1, taken());
    PinballEvents made;
    TEST_ASSERT_TRUE(scoop.translate(out[0], made));
    TEST_ASSERT_EQUAL_UINT8(1, made.count);
    TEST_ASSERT_TRUE(made.events[0].type == EventType::BALL_IN_SCOOP);
    TEST_ASSERT_EQUAL_UINT32(out[0].time, made.events[0].time);
    TEST_ASSERT_EQUAL_UINT8(0, made.events[0].source);
    TEST_ASSERT_EQUAL_UINT32(0, made.events[0].payload);
    TEST_ASSERT_TRUE(scoop.holding());

    // The ball rests, and heldMs() counts the time since its detection.
    bench.hold(SCOOP, BALL, RESTING);
    uint32_t driverMs = 0;
    TEST_ASSERT_TRUE(bench.ir.getState(SCOOP, driverMs) == IrState::BALL);
    TEST_ASSERT_GREATER_THAN_UINT32(0, driverMs);
    TEST_ASSERT_EQUAL_UINT32(driverMs, scoop.heldMs());

    // Two readings without the ball release it, with the milliseconds it rested.
    bench.hold(SCOOP, CLEAR, 2);
    TEST_ASSERT_EQUAL_UINT32(1, taken());
    TEST_ASSERT_TRUE(scoop.translate(out[0], made));
    TEST_ASSERT_EQUAL_UINT8(1, made.count);
    TEST_ASSERT_TRUE(made.events[0].type == EventType::BALL_LEFT_SCOOP);
    TEST_ASSERT_EQUAL_UINT32(out[0].payload, made.events[0].payload);
    TEST_ASSERT_GREATER_OR_EQUAL_UINT32(driverMs, made.events[0].payload);
    TEST_ASSERT_FALSE(scoop.holding());
    TEST_ASSERT_EQUAL_UINT32(0, scoop.heldMs());
}

static void testOtherEvents() {
    // The other channel's ball goes on without a pinball event.
    bench.hold(OTHER, BALL, 2);
    TEST_ASSERT_EQUAL_UINT32(1, taken());
    PinballEvents made;
    TEST_ASSERT_FALSE(scoop.translate(out[0], made));
    TEST_ASSERT_EQUAL_UINT8(0, made.count);
    bench.hold(OTHER, CLEAR, 2);
    taken();
    // A coil's hit with the scoop channel's number as its source goes on as well.
    const DriverEvent hit{GPT2_CNT, DriverEventType::SOLENOID_HIT, SCOOP, 0};
    TEST_ASSERT_FALSE(scoop.translate(hit, made));
    TEST_ASSERT_EQUAL_UINT8(0, made.count);
}

static void testNoChannel() {
    Scoop none(coils, unnamed.ir, lamps);
    GPT2_CNT = GPT2_CNT + LONG_US;
    TEST_ASSERT_TRUE(unnamed.ir.begin());
    taken();
    unnamed.hold(SCOOP, BALL, 2);
    TEST_ASSERT_EQUAL_UINT32(1, taken());
    PinballEvents made;
    TEST_ASSERT_FALSE(none.translate(out[0], made));
    TEST_ASSERT_EQUAL_UINT8(0, made.count);
    TEST_ASSERT_FALSE(none.holding());
    TEST_ASSERT_EQUAL_UINT32(0, none.heldMs());
}

static void testFire() {
    // A driver that has not begun pulls nothing.
    TEST_ASSERT_FALSE(scoop.fire());
    TEST_ASSERT_EQUAL_UINT32(0, coils.pulls(Scoop::COIL));
    GPT2_CNT = GPT2_CNT + LONG_US;
    nextTickUs = GPT2_CNT + PERIOD_US;
    TEST_ASSERT_TRUE(coils.begin());
    // begin() pulls every coil once.
    const uint32_t atBegin = coils.pulls(Scoop::COIL);
    wait(LONG_US);
    taken();
    TEST_ASSERT_TRUE(scoop.fire());
    TEST_ASSERT_EQUAL_UINT32(atBegin + 1, coils.pulls(Scoop::COIL));
    for (uint8_t c = 0; c < Scoop::COIL; ++c) {
        TEST_ASSERT_EQUAL_UINT32(1, coils.pulls(c));
    }
    TEST_ASSERT_FALSE(scoop.fire());
    TEST_ASSERT_EQUAL_UINT32(atBegin + 1, coils.pulls(Scoop::COIL));
    wait(LONG_US);
    TEST_ASSERT_TRUE(scoop.fire());
    TEST_ASSERT_EQUAL_UINT32(atBegin + 2, coils.pulls(Scoop::COIL));
    wait(LONG_US);
}

static void testLamp() {
    Lamps::Settings groups;
    groups.of(Lamps::Group::PLAYFIELD_LOWER).chain = 0;
    groups.of(Lamps::Group::PLAYFIELD_LOWER).leds = LEDS;
    groups.lamps = LAMPS;
    groups.lampCount = sizeof LAMPS / sizeof LAMPS[0];
    Lighting::Settings chains;
    TEST_ASSERT_TRUE(Lamps::chainLeds(groups, chains.leds));
    lighting.configure(chains);
    lamps.configure(groups);
    TEST_ASSERT_TRUE(lighting.begin());
    TEST_ASSERT_TRUE(lamps.begin());
    scoop.lamp(Layer{1, 10}).set(Color::RED);
    TEST_ASSERT_TRUE(lamps.update(Lamps::FRAME_US));
    const CRGB& on = lighting.chain(0)[0];
    const CRGB& off = lighting.chain(0)[1];
    TEST_ASSERT_TRUE(on.r != 0 || on.g != 0 || on.b != 0);
    TEST_ASSERT_TRUE(off.r == 0 && off.g == 0 && off.b == 0);
}

int main() {
    UNITY_BEGIN();
    fakeWait = wait;
    RUN_TEST(testBall);
    RUN_TEST(testOtherEvents);
    RUN_TEST(testNoChannel);
    RUN_TEST(testFire);
    RUN_TEST(testLamp);
    return UNITY_END();
}
