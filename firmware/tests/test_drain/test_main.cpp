// Tests on the computer whether the drain component counts the balls in the store, releases one at
// a time and lights the drain lamp. The real contact driver and port expander run on a fake I²C
// bus, as in the hit targets' tests. The IR driver runs on a fake IrPhases and is configured but
// never begun, since the component only asks it for the channels of the drain and the exit. The
// servo is the computer tests' fake, which notes its target.
//
//   at-start        the balls in the store at the first update() raise no BALL_STORED
//   stored          each ball that closes a foil gives BALL_STORED with the balls stored, two
//                   balls at once give two, and stored() and ballAt() read the foils
//   release         release() moves the separator out and refuses while it runs or the store is
//                   empty, and the exit's ball gives BALL_RELEASED and moves it back
//   release-failed  without the exit's ball the release ends after the travel and the roll with
//                   RELEASE_FAILED, and the separator moves back
//   other-events    BALL_DRAINED goes through, the beam's and an idle exit's readings give nothing,
//                   and the events of other parts go on
//   lamp            the drain lamp lights its LED
//
// One contact driver holds the pins for the whole program, and at-start begins it, so at-start
// runs first. Each test takes a new component, whose first update() counts the store.
//
// Run: pio test -e computer, which runs in CI as well.

#include "core/pins.h"
#include "components/drain.h"
#include <unity.h>

constexpr uint8_t SECOND_EXPANDER = 0x21;   // port-expander design: a second chip, left out
constexpr uint8_t EVERY_PIN = 0xFF;
constexpr uint8_t READ_BYTES = 3;     // INTF, INTCAP and GPIO
constexpr uint32_t T0_US = 5000000;   // begin(), some time after the start
constexpr uint32_t READ_US = 570;     // port-expander design: one read on the bus
constexpr uint32_t US_PER_MS = 1000;
constexpr uint32_t PASS_US = 1000;      // the time a pass of the main loop takes, an estimate
constexpr uint32_t STEP_US = 1000000;   // between two tests, longer than every span they take
constexpr uint8_t BACK = 0x01;          // the back foil's pin, E-1
constexpr uint8_t FRONT = 0x02;         // the front foil's pin, E-2
constexpr uint8_t E4_SOURCE = 3;        // a hit target's contact
constexpr uint8_t BEAM = 15;            // the drain's IR channel
constexpr uint8_t EXIT = 6;             // the exit's IR channel
constexpr uint8_t TOP_LANE = 2;         // another sensor's IR channel
constexpr uint8_t MAX_OUT = 4;          // the pinball events a pass collects at most
constexpr uint16_t LEDS = 2;            // the drain lamp and another on chain A

static io::I2cBus bus;
static DriverTick tick;
static io::PortExpander expander(bus, tick);
static EventQueue queue;
static ContactDriver contacts(expander, queue);
static IrPhases phases;
static IrSensing irSensing(phases, queue);
static ServoDriver servo;
static Lighting lighting;
static Lamps lamps(lighting);

const uint16_t LED_DRAIN[] = {0};
const uint16_t LED_OTHER[] = {1};
const Lamps::LampSettings LAMPS[] = {
    {Drain::LAMP, Lamps::Group::PLAYFIELD_LOWER, LED_DRAIN, 1},
    {"other", Lamps::Group::PLAYFIELD_LOWER, LED_OTHER, 1},
};

// The pinball events of a pass of the main loop.
struct Made {
    PinballEvent events[MAX_OUT] = {};
    uint8_t count = 0;

    void add(const PinballEvents& out) {
        for (uint8_t i = 0; i < out.count; ++i) {
            TEST_ASSERT_LESS_THAN_UINT8(MAX_OUT, count);
            events[count] = out.events[i];
            ++count;
        }
    }
};

void setUp() {
    static bool begun = false;
    if (!begun) {
        begun = true;
        const IrChannelEntry entries[] = {{TOP_LANE, 20, 100, 0, IrSensor::TOP_LANE_1, false},
                                          {EXIT, 20, 100, 1, IrSensor::EXIT, false},
                                          {BEAM, 800, 10, 2, IrSensor::DRAIN, true}};
        irSensing.configure(entries, sizeof entries / sizeof entries[0]);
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
    }
}

void tearDown() {}

// Lets INT fall at timeUs and ends the read it requests READ_US later with the pins at levels. A
// pin whose bit is set is open.
static void set(uint32_t timeUs, uint8_t levels) {
    GPT2_CNT = timeUs;
    TEST_ASSERT_NOT_NULL(fakePins[pins::EXPANDER_INT].isr);
    fakePins[pins::EXPANDER_INT].isr();
    GPT2_CNT = timeUs + READ_US;
    const uint8_t bytes[READ_BYTES] = {uint8_t(levels ^ expander.levels()), levels, levels};
    bus.end(*bus.reading, bytes, 0);
}

// Runs one pass of the main loop at timeUs: hands the component every event in the queue, then
// calls its update(), and collects the pinball events.
static Made pass(Drain& drain, uint32_t timeUs) {
    GPT2_CNT = timeUs;
    Made made;
    DriverEvent e;
    while (queue.read(&e, 1) == 1) {
        PinballEvents out;
        TEST_ASSERT_TRUE(drain.translate(e, out));
        made.add(out);
    }
    PinballEvents out;
    TEST_ASSERT_EQUAL(out.count > 0, drain.update(timeUs, out));
    made.add(out);
    return made;
}

// Hands the component one event and gets what it made.
static bool hand(Drain& drain, const DriverEvent& e, Made& made) {
    GPT2_CNT = e.time;
    PinballEvents out;
    const bool taken = drain.translate(e, out);
    made = {};
    made.add(out);
    return taken;
}

// Sets the foils at timeUs, lets their events pass and gets a new component that counts them in
// its first update().
static Drain counted(uint32_t timeUs, uint8_t levels) {
    set(timeUs, levels);
    Drain drain(servo, contacts, irSensing, lamps);
    TEST_ASSERT_EQUAL_UINT8(0, pass(drain, timeUs + PASS_US).count);
    return drain;
}

// A ball lies on the front foil at the start. Its closure before the first update() and the first
// update() itself make no event.
static void testAtStart() {
    GPT2_CNT = T0_US;
    const uint8_t atStart[READ_BYTES] = {0, EVERY_PIN & ~FRONT, EVERY_PIN & ~FRONT};
    bus.waitIn = atStart;
    TEST_ASSERT_TRUE(contacts.begin());
    bus.waitIn = nullptr;
    Drain drain(servo, contacts, irSensing, lamps);
    Made made;
    TEST_ASSERT_TRUE(
        hand(drain, {T0_US, DriverEventType::CONTACT_CLOSED, Drain::FRONT_SOURCE, 0}, made));
    TEST_ASSERT_EQUAL_UINT8(0, made.count);
    TEST_ASSERT_EQUAL_UINT8(0, pass(drain, T0_US + PASS_US).count);
    TEST_ASSERT_EQUAL_UINT8(1, drain.stored());
    TEST_ASSERT_FALSE(drain.releasing());
}

static void testStored() {
    uint32_t t = T0_US + STEP_US;
    Drain drain = counted(t, EVERY_PIN);
    TEST_ASSERT_EQUAL_UINT8(0, drain.stored());
    // A ball reaches the front foil, then one the back foil.
    t += STEP_US;
    set(t, EVERY_PIN & ~FRONT);
    Made made = pass(drain, t + PASS_US);
    TEST_ASSERT_EQUAL_UINT8(1, made.count);
    TEST_ASSERT_TRUE(made.events[0].type == EventType::BALL_STORED);
    TEST_ASSERT_EQUAL_UINT32(1, made.events[0].payload);
    TEST_ASSERT_EQUAL_UINT32(t, made.events[0].time);
    TEST_ASSERT_TRUE(drain.ballAt(Drain::Place::FRONT));
    TEST_ASSERT_FALSE(drain.ballAt(Drain::Place::BACK));
    t += STEP_US;
    set(t, EVERY_PIN & ~(FRONT | BACK));
    made = pass(drain, t + PASS_US);
    TEST_ASSERT_EQUAL_UINT8(1, made.count);
    TEST_ASSERT_TRUE(made.events[0].type == EventType::BALL_STORED);
    TEST_ASSERT_EQUAL_UINT32(2, made.events[0].payload);
    TEST_ASSERT_EQUAL_UINT8(2, drain.stored());
    TEST_ASSERT_TRUE(drain.ballAt(Drain::Place::BACK));
    // A ball that rocks off the back foil and back gives no further event.
    t += STEP_US;
    set(t, EVERY_PIN & ~FRONT);
    set(t + STEP_US / 2, EVERY_PIN & ~(FRONT | BACK));
    TEST_ASSERT_EQUAL_UINT8(0, pass(drain, t + STEP_US).count);

    // Two balls that close both foils in one read give two events.
    t += 2 * STEP_US;
    Drain empty = counted(t, EVERY_PIN);
    t += STEP_US;
    set(t, EVERY_PIN & ~(FRONT | BACK));
    made = pass(empty, t + PASS_US);
    TEST_ASSERT_EQUAL_UINT8(2, made.count);
    TEST_ASSERT_TRUE(made.events[1].type == EventType::BALL_STORED);
    TEST_ASSERT_EQUAL_UINT32(1, made.events[0].payload);
    TEST_ASSERT_EQUAL_UINT32(2, made.events[1].payload);
}

static void testRelease() {
    uint32_t t = T0_US + 10 * STEP_US;
    Drain empty = counted(t, EVERY_PIN);
    TEST_ASSERT_FALSE(empty.release());
    TEST_ASSERT_FALSE(empty.releasing());

    t += STEP_US;
    Drain drain = counted(t, EVERY_PIN & ~(FRONT | BACK));
    t += 2 * PASS_US;
    GPT2_CNT = t;
    const uint32_t movesBefore = servo.moves;
    TEST_ASSERT_TRUE(drain.release());
    TEST_ASSERT_TRUE(drain.releasing());
    TEST_ASSERT_TRUE(servo.position() == ServoDriver::Position::END);
    TEST_ASSERT_FALSE(drain.release());
    TEST_ASSERT_EQUAL_UINT32(movesBefore + 1, servo.moves);

    // The back ball rolls onto the front foil, and the exit sees the released ball.
    t += servo.travelMs() * US_PER_MS;
    set(t, EVERY_PIN & ~FRONT);
    TEST_ASSERT_EQUAL_UINT8(0, pass(drain, t + PASS_US).count);
    t += 2 * PASS_US;
    Made made;
    TEST_ASSERT_TRUE(hand(drain, {t, DriverEventType::BALL_DETECTED, EXIT, 0}, made));
    TEST_ASSERT_EQUAL_UINT8(1, made.count);
    TEST_ASSERT_TRUE(made.events[0].type == EventType::BALL_RELEASED);
    TEST_ASSERT_EQUAL_UINT32(t, made.events[0].time);
    TEST_ASSERT_EQUAL_UINT32(1, made.events[0].payload);
    TEST_ASSERT_TRUE(servo.position() == ServoDriver::Position::START);
    // The exit's release of the ball gives nothing.
    TEST_ASSERT_TRUE(hand(drain, {t + PASS_US, DriverEventType::BALL_RELEASED, EXIT, 40}, made));
    TEST_ASSERT_EQUAL_UINT8(0, made.count);
    // The separator's return still counts as the release.
    TEST_ASSERT_TRUE(drain.releasing());
    TEST_ASSERT_FALSE(drain.release());
    const uint32_t backUs = t + servo.travelMs() * US_PER_MS;
    TEST_ASSERT_EQUAL_UINT8(0, pass(drain, backUs - 1).count);
    TEST_ASSERT_TRUE(drain.releasing());
    TEST_ASSERT_EQUAL_UINT8(0, pass(drain, backUs).count);
    TEST_ASSERT_FALSE(drain.releasing());

    // The ball released next brings the count to 0, and a new ball counts as the first.
    GPT2_CNT = backUs;
    TEST_ASSERT_TRUE(drain.release());
    t = backUs + servo.travelMs() * US_PER_MS;
    set(t, EVERY_PIN);
    pass(drain, t + PASS_US);
    TEST_ASSERT_TRUE(hand(drain, {t + 2 * PASS_US, DriverEventType::BALL_DETECTED, EXIT, 0}, made));
    TEST_ASSERT_EQUAL_UINT32(0, made.events[0].payload);
    t += STEP_US;
    set(t, EVERY_PIN & ~FRONT);
    made = pass(drain, t + PASS_US);
    TEST_ASSERT_EQUAL_UINT8(1, made.count);
    TEST_ASSERT_EQUAL_UINT32(1, made.events[0].payload);
}

static void testReleaseFailed() {
    uint32_t t = T0_US + 20 * STEP_US;
    Drain drain = counted(t, EVERY_PIN & ~FRONT);
    t += 2 * PASS_US;
    GPT2_CNT = t;
    TEST_ASSERT_TRUE(drain.release());
    const uint32_t outUs = t + (servo.travelMs() + Drain::ROLL_MS) * US_PER_MS;
    TEST_ASSERT_EQUAL_UINT8(0, pass(drain, outUs - 1).count);
    TEST_ASSERT_TRUE(servo.position() == ServoDriver::Position::END);
    const Made made = pass(drain, outUs);
    TEST_ASSERT_EQUAL_UINT8(1, made.count);
    TEST_ASSERT_TRUE(made.events[0].type == EventType::RELEASE_FAILED);
    TEST_ASSERT_EQUAL_UINT32(outUs, made.events[0].time);
    TEST_ASSERT_EQUAL_UINT32(0, made.events[0].payload);
    TEST_ASSERT_TRUE(servo.position() == ServoDriver::Position::START);
    TEST_ASSERT_TRUE(drain.releasing());
    // The exit's ball after the failure gives nothing.
    Made late;
    TEST_ASSERT_TRUE(hand(drain, {outUs + PASS_US, DriverEventType::BALL_DETECTED, EXIT, 0}, late));
    TEST_ASSERT_EQUAL_UINT8(0, late.count);
    TEST_ASSERT_EQUAL_UINT8(0, pass(drain, outUs + servo.travelMs() * US_PER_MS).count);
    TEST_ASSERT_FALSE(drain.releasing());
}

static void testOtherEvents() {
    constexpr uint32_t T_US = T0_US + 30 * STEP_US;
    Drain drain = counted(T_US, EVERY_PIN);
    Made made;
    TEST_ASSERT_TRUE(hand(drain, {T_US, DriverEventType::BALL_DRAINED, 0, 0}, made));
    TEST_ASSERT_EQUAL_UINT8(1, made.count);
    TEST_ASSERT_TRUE(made.events[0].type == EventType::BALL_DRAINED);
    TEST_ASSERT_EQUAL_UINT32(T_US, made.events[0].time);
    TEST_ASSERT_EQUAL_UINT8(0, made.events[0].source);
    TEST_ASSERT_EQUAL_UINT32(0, made.events[0].payload);
    // The beam's readings and the exit's readings without a release give nothing.
    TEST_ASSERT_TRUE(hand(drain, {T_US, DriverEventType::BALL_DETECTED, BEAM, 0}, made));
    TEST_ASSERT_EQUAL_UINT8(0, made.count);
    TEST_ASSERT_TRUE(hand(drain, {T_US, DriverEventType::BALL_RELEASED, BEAM, 5}, made));
    TEST_ASSERT_EQUAL_UINT8(0, made.count);
    TEST_ASSERT_TRUE(hand(drain, {T_US, DriverEventType::BALL_DETECTED, EXIT, 0}, made));
    TEST_ASSERT_EQUAL_UINT8(0, made.count);
    TEST_ASSERT_FALSE(drain.releasing());
    // Another sensor's channel, a hit target's contact and a coil's hit go on.
    TEST_ASSERT_FALSE(hand(drain, {T_US, DriverEventType::BALL_DETECTED, TOP_LANE, 0}, made));
    TEST_ASSERT_FALSE(hand(drain, {T_US, DriverEventType::CONTACT_CLOSED, E4_SOURCE, 0}, made));
    TEST_ASSERT_FALSE(hand(drain, {T_US, DriverEventType::SOLENOID_HIT, 0, 0}, made));
    TEST_ASSERT_EQUAL_UINT8(0, made.count);
}

static void testLamp() {
    Drain drain(servo, contacts, irSensing, lamps);
    lamps.clear();
    drain.lamp(Layer{1, 10}).set(Color::RED);
    TEST_ASSERT_TRUE(lamps.update(Lamps::FRAME_US));
    const CRGB& on = lighting.chain(0)[0];
    const CRGB& off = lighting.chain(0)[1];
    TEST_ASSERT_TRUE(on.r != 0 || on.g != 0 || on.b != 0);
    TEST_ASSERT_TRUE(off.r == 0 && off.g == 0 && off.b == 0);
}

int main() {
    bus.missing = SECOND_EXPANDER;
    UNITY_BEGIN();
    RUN_TEST(testAtStart);
    RUN_TEST(testStored);
    RUN_TEST(testRelease);
    RUN_TEST(testReleaseFailed);
    RUN_TEST(testOtherEvents);
    RUN_TEST(testLamp);
    return UNITY_END();
}
