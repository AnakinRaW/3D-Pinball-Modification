// Tests on the computer whether the drain component counts the balls in the store, releases one at
// a time and lights the drain lamp. The real contact driver and port expander run on a fake I²C
// bus, as in the hit targets' tests. The IR driver runs on a fake IrPhases and is configured but
// never begun, since the component only asks it for the channels of the drain and the exit. The
// servo is the computer tests' fake, which notes its target.
//
//   at-start        the balls in the store at the first update() raise no BALL_STORED
//   stored          each ball that closes a foil gives BALL_STORED with the balls stored, two
//                   balls at once give two, and ballAt() reads the foils
//   foil-flicker    a foil that opens and closes under a resting ball changes neither stored() nor
//                   the course of a release
//   drain-stored    a drained ball the foils never show counts as stored after a while, and one the
//                   foils show counts once
//   roll-in         two balls that roll in one after the other and then a release count right, with
//                   each ball's foil closed, open or flickering in every combination
//   count-holds     a release that failed without any closed foil keeps its ball counted, and a
//                   separator moved by something else starts the count anew
//   known           known() counts the balls in the store, on the playfield and on their way back,
//                   and never more than the machine holds
//   confirm         the player's word fills the count up, takes the balls outside the store into it
//                   and raises no event
//   reset           the end of a game ends a release and closes the store, and a ball that only the
//                   player's word gave or whose release failed leaves the count, unless the foils
//                   show it
//   release         release() moves the separator out and refuses while it runs or the store is
//                   empty, and the exit's ball gives BALL_RELEASED and moves it back
//   release-jiggle  a release whose ball does not reach the exit turns the separator back and forth
//                   and waits again, round after round, and the exit's ball ends it in a turn
//   release-failed  a release whose ball never reaches the exit gives RELEASE_FAILED and leaves the
//                   separator out until the ball leaves or a further release tries again
//   release-config  the settings set the wait, the rounds, the turns, their pause and speed, and a
//                   slow servo gets the time to arrive
//   exit-faults     a second exit ball during the separator's return and one outside a release
//                   give no event and a warning each
//   other-events    BALL_DRAINED goes through, the beam's and an idle exit's readings give nothing,
//                   and the events of other parts go on. None of them ends a release
//   lamp            the drain lamp lights its LED
//
// One contact driver holds the pins for the whole program, and at-start begins it, so at-start
// runs first. Each test takes a new component, whose first update() counts the store.
//
// Run: pio test -e computer, which runs in CI as well.

#include "core/pins.h"
#include "components/drain.h"
#include "host/drain-access.h"
#include "logging/warning-list.h"
#include <string.h>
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
constexpr const char* SECOND_BALL = "a second ball passed the exit in one release";
constexpr const char* OUTSIDE = "a ball passed the exit outside a release";
constexpr const char* NOT_SHOWN = "the foils never showed a drained ball, which counts as stored";
constexpr ServoDriver::Position START = ServoDriver::Position::START;
constexpr ServoDriver::Position END = ServoDriver::Position::END;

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

// Gets how often the drain wrote a warning with a text.
static uint16_t warnings(const char* text) {
    for (uint8_t i = 0; i < warningList.count(); ++i) {
        WarningEntry e;
        if (warningList.read(i, e) && strcmp(e.who, "drain") == 0 && strcmp(e.text, text) == 0) {
            return e.count;
        }
    }
    return 0;
}

// Gets the separator's travel at a speed in microseconds.
static uint32_t travelUs(uint32_t speedDegS) {
    return servo.travelMs(speedDegS) * US_PER_MS;
}

// Runs a pass just before timeUs that starts no move, then the pass at timeUs, which has to start
// the separator's move to a target at a speed.
static void expectMove(Drain& drain, uint32_t timeUs, ServoDriver::Position to,
                       uint32_t speedDegS) {
    const uint32_t movesBefore = servo.moves;
    TEST_ASSERT_EQUAL_UINT8(0, pass(drain, timeUs - 1).count);
    TEST_ASSERT_EQUAL_UINT32(movesBefore, servo.moves);
    TEST_ASSERT_EQUAL_UINT8(0, pass(drain, timeUs).count);
    TEST_ASSERT_EQUAL_UINT32(movesBefore + 1, servo.moves);
    TEST_ASSERT_TRUE(servo.position() == to);
    TEST_ASSERT_EQUAL_UINT32(speedDegS, servo.lastSpeedDegS);
}

// Runs a round of turns whose first move begins at timeUs and gets the time its wait ends.
static uint32_t jiggleRound(Drain& drain, uint32_t timeUs, const Drain::Settings& s) {
    const uint32_t moveUs = travelUs(s.turnSpeedDegS);
    for (uint8_t i = 0; i < s.turns; ++i) {
        if (i > 0) {
            timeUs += moveUs + s.turnDelayMs * US_PER_MS;
        }
        expectMove(drain, timeUs, START, s.turnSpeedDegS);
        timeUs += moveUs;
        expectMove(drain, timeUs, END, s.turnSpeedDegS);
    }
    return timeUs + s.waitMs * US_PER_MS;
}

// Runs a release that began at timeUs through every round, and gets the time it fails.
static uint32_t runOut(Drain& drain, uint32_t timeUs, const Drain::Settings& s) {
    timeUs += s.waitMs * US_PER_MS;
    for (uint8_t round = 0; round < s.rounds; ++round) {
        timeUs = jiggleRound(drain, timeUs, s);
    }
    TEST_ASSERT_EQUAL_UINT8(0, pass(drain, timeUs - 1).count);
    return timeUs;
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
    const uint32_t speed = servo.configured().speedDegS;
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
    TEST_ASSERT_TRUE(servo.position() == END);
    TEST_ASSERT_EQUAL_UINT32(speed, servo.lastSpeedDegS);
    TEST_ASSERT_FALSE(drain.release());
    TEST_ASSERT_EQUAL_UINT32(movesBefore + 1, servo.moves);

    // The front ball leaves its foil, the back ball stays behind the rear finger, and the exit
    // sees the released ball.
    t += travelUs(speed) / 2;
    set(t, EVERY_PIN & ~BACK);
    TEST_ASSERT_EQUAL_UINT8(0, pass(drain, t + PASS_US).count);
    TEST_ASSERT_TRUE(servo.position() == END);
    TEST_ASSERT_EQUAL_UINT32(movesBefore + 1, servo.moves);
    t += travelUs(speed);
    Made made;
    TEST_ASSERT_TRUE(hand(drain, {t, DriverEventType::BALL_DETECTED, EXIT, 0}, made));
    TEST_ASSERT_EQUAL_UINT8(1, made.count);
    TEST_ASSERT_TRUE(made.events[0].type == EventType::BALL_RELEASED);
    TEST_ASSERT_EQUAL_UINT32(t, made.events[0].time);
    TEST_ASSERT_EQUAL_UINT32(1, made.events[0].payload);
    TEST_ASSERT_TRUE(servo.position() == START);
    TEST_ASSERT_EQUAL_UINT32(speed, servo.lastSpeedDegS);
    // The exit's release of the ball gives nothing.
    const uint16_t secondBefore = warnings(SECOND_BALL);
    TEST_ASSERT_TRUE(hand(drain, {t + PASS_US, DriverEventType::BALL_RELEASED, EXIT, 40}, made));
    TEST_ASSERT_EQUAL_UINT8(0, made.count);
    TEST_ASSERT_EQUAL_UINT16(secondBefore, warnings(SECOND_BALL));
    // The separator's return still counts as the release.
    TEST_ASSERT_TRUE(drain.releasing());
    TEST_ASSERT_FALSE(drain.release());
    const uint32_t backUs = t + travelUs(speed);
    TEST_ASSERT_EQUAL_UINT8(0, pass(drain, backUs - 1).count);
    TEST_ASSERT_TRUE(drain.releasing());
    TEST_ASSERT_EQUAL_UINT8(0, pass(drain, backUs).count);
    TEST_ASSERT_FALSE(drain.releasing());
    // The back ball rolls up to the front foil and gives no BALL_STORED.
    t = backUs + STEP_US / 2;
    set(t, EVERY_PIN & ~FRONT);
    TEST_ASSERT_EQUAL_UINT8(0, pass(drain, t + PASS_US).count);

    // The ball released next brings the count to 0, and a new ball counts as the first.
    t += 2 * PASS_US;
    GPT2_CNT = t;
    TEST_ASSERT_TRUE(drain.release());
    t += travelUs(speed);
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

static void testReleaseJiggle() {
    const Drain::Settings settings;
    uint32_t t = T0_US + 20 * STEP_US;
    Drain drain = counted(t, EVERY_PIN & ~(FRONT | BACK));
    t += 2 * PASS_US;
    GPT2_CNT = t;
    TEST_ASSERT_TRUE(drain.release());
    // The first round starts once the wait has passed, and the second once the next has.
    t = jiggleRound(drain, t + settings.waitMs * US_PER_MS, settings);
    expectMove(drain, t, START, settings.turnSpeedDegS);
    // The ball leaves its foil and reaches the exit during a turn.
    Made made;
    set(t + PASS_US, EVERY_PIN & ~BACK);
    t += 2 * PASS_US;
    TEST_ASSERT_TRUE(hand(drain, {t, DriverEventType::BALL_DETECTED, EXIT, 0}, made));
    TEST_ASSERT_EQUAL_UINT8(1, made.count);
    TEST_ASSERT_TRUE(made.events[0].type == EventType::BALL_RELEASED);
    TEST_ASSERT_EQUAL_UINT32(1, made.events[0].payload);
    TEST_ASSERT_TRUE(servo.position() == START);
    const uint32_t movesBefore = servo.moves;
    TEST_ASSERT_EQUAL_UINT8(0, pass(drain, t + travelUs(servo.configured().speedDegS)).count);
    TEST_ASSERT_EQUAL_UINT32(movesBefore, servo.moves);
    TEST_ASSERT_FALSE(drain.releasing());
}

static void testFoilFlicker() {
    uint32_t t = T0_US + 140 * STEP_US;
    Drain drain = counted(t, EVERY_PIN & ~(FRONT | BACK));
    // Both foils open under their resting balls and close again.
    t += STEP_US;
    set(t, EVERY_PIN);
    TEST_ASSERT_EQUAL_UINT8(0, pass(drain, t + PASS_US).count);
    TEST_ASSERT_EQUAL_UINT8(2, drain.stored());
    t += STEP_US;
    set(t, EVERY_PIN & ~(FRONT | BACK));
    TEST_ASSERT_EQUAL_UINT8(0, pass(drain, t + PASS_US).count);
    t += 2 * PASS_US;
    GPT2_CNT = t;
    TEST_ASSERT_TRUE(drain.release());
    // The front foil opens, closes and opens for good, and the wait and the turns run on.
    const Drain::Settings settings;
    const uint32_t jiggleUs = t + settings.waitMs * US_PER_MS;
    set(t + PASS_US, EVERY_PIN & ~BACK);
    TEST_ASSERT_EQUAL_UINT8(0, pass(drain, t + 2 * PASS_US).count);
    set(t + STEP_US / 2, EVERY_PIN & ~(FRONT | BACK));
    TEST_ASSERT_EQUAL_UINT8(0, pass(drain, t + STEP_US / 2 + PASS_US).count);
    set(t + STEP_US, EVERY_PIN & ~BACK);
    TEST_ASSERT_EQUAL_UINT8(0, pass(drain, t + STEP_US + PASS_US).count);
    t = jiggleRound(drain, jiggleUs, settings) - STEP_US;
    // The back foil is open at the moment the exit sees the ball, and the ball on it still counts.
    set(t, EVERY_PIN);
    TEST_ASSERT_EQUAL_UINT8(0, pass(drain, t + PASS_US).count);
    Made made;
    TEST_ASSERT_TRUE(hand(drain, {t + 2 * PASS_US, DriverEventType::BALL_DETECTED, EXIT, 0}, made));
    TEST_ASSERT_EQUAL_UINT8(1, made.count);
    TEST_ASSERT_TRUE(made.events[0].type == EventType::BALL_RELEASED);
    TEST_ASSERT_EQUAL_UINT32(1, made.events[0].payload);
    TEST_ASSERT_EQUAL_UINT8(1, drain.stored());
}

static void testDrainStored() {
    uint32_t t = T0_US + 170 * STEP_US;
    Drain drain = counted(t, EVERY_PIN & ~FRONT);
    // A ball drains, and only the back foil shows it while the front foil is open.
    t += STEP_US;
    set(t, EVERY_PIN);
    Made made;
    TEST_ASSERT_TRUE(hand(drain, {t + STEP_US, DriverEventType::BALL_DRAINED, 0, 0}, made));
    t += STEP_US;
    set(t + PASS_US, EVERY_PIN & ~BACK);
    const uint32_t storedUs = t + Drain::STORE_MS * US_PER_MS;
    TEST_ASSERT_EQUAL_UINT8(0, pass(drain, storedUs - 1).count);
    TEST_ASSERT_EQUAL_UINT8(1, drain.stored());
    const uint16_t before = warnings(NOT_SHOWN);
    made = pass(drain, storedUs);
    TEST_ASSERT_EQUAL_UINT8(1, made.count);
    TEST_ASSERT_TRUE(made.events[0].type == EventType::BALL_STORED);
    TEST_ASSERT_EQUAL_UINT32(2, made.events[0].payload);
    TEST_ASSERT_EQUAL_UINT16(before + 1, warnings(NOT_SHOWN));
    // The front foil closing late counts no third ball.
    set(storedUs + PASS_US, EVERY_PIN & ~(FRONT | BACK));
    TEST_ASSERT_EQUAL_UINT8(0, pass(drain, storedUs + STEP_US).count);

    // A drained ball that the foils show counts at once and never again.
    t = storedUs + 2 * STEP_US;
    Drain shown = counted(t, EVERY_PIN);
    t += STEP_US;
    TEST_ASSERT_TRUE(hand(shown, {t, DriverEventType::BALL_DRAINED, 0, 0}, made));
    set(t + PASS_US, EVERY_PIN & ~BACK);
    TEST_ASSERT_EQUAL_UINT8(1, pass(shown, t + 2 * PASS_US).count);
    TEST_ASSERT_EQUAL_UINT8(0, pass(shown, t + 2 * Drain::STORE_MS * US_PER_MS).count);
    TEST_ASSERT_EQUAL_UINT8(1, shown.stored());
}

// How the foil under a resting ball behaves.
enum class Foil : uint8_t { CLOSED, OPEN, FLICKERS };

// Gets whether a foil under a ball is closed at this moment.
static bool touches(Foil foil, uint32_t& seed) {
    // The linear congruential generator of Numerical Recipes, whose high bits vary best.
    seed = seed * 1664525 + 1013904223;
    return foil == Foil::CLOSED || (foil == Foil::FLICKERS && (seed >> 31) != 0);
}

// Runs passes from t to untilUs with a ball on neither, one or both foils, and gets their events.
static Made rest(Drain& drain, uint32_t& t, uint32_t untilUs, const Foil* front, const Foil* back,
                 uint32_t& seed) {
    constexpr uint32_t CHANGE_US = 15000;   // longer than the contact driver's bounce window
    Made made;
    for (; t < untilUs; t += CHANGE_US) {
        uint8_t levels = EVERY_PIN;
        levels = front != nullptr && touches(*front, seed) ? uint8_t(levels & ~FRONT) : levels;
        levels = back != nullptr && touches(*back, seed) ? uint8_t(levels & ~BACK) : levels;
        if (levels != uint8_t(expander.levels())) {
            set(t, levels);
        }
        const Made some = pass(drain, t + PASS_US);
        made.add({some.events, some.count});
    }
    return made;
}

static void testRollIn() {
    constexpr Foil FOILS[] = {Foil::CLOSED, Foil::OPEN, Foil::FLICKERS};
    constexpr uint32_t REST_US = 2 * Drain::STORE_MS * US_PER_MS;
    const uint32_t speed = servo.configured().speedDegS;
    uint32_t t = T0_US + 220 * STEP_US;
    uint32_t seed = 1;
    for (const Foil first : FOILS) {
        for (const Foil second : FOILS) {
            for (const Foil passing : FOILS) {
                Drain drain = counted(t, EVERY_PIN);
                t += STEP_US;
                // The first ball rolls over the back foil and rests on the front foil.
                Made made;
                TEST_ASSERT_TRUE(hand(drain, {t, DriverEventType::BALL_DRAINED, 0, 0}, made));
                Made stored = rest(drain, t, t + STEP_US / 4, nullptr, &passing, seed);
                Made more = rest(drain, t, t + STEP_US / 4, nullptr, nullptr, seed);
                stored.add({more.events, more.count});
                more = rest(drain, t, t + REST_US, &first, nullptr, seed);
                stored.add({more.events, more.count});
                TEST_ASSERT_EQUAL_UINT8(1, stored.count);
                TEST_ASSERT_TRUE(stored.events[0].type == EventType::BALL_STORED);
                TEST_ASSERT_EQUAL_UINT32(1, stored.events[0].payload);
                // The second ball comes to rest on the back foil.
                TEST_ASSERT_TRUE(hand(drain, {t, DriverEventType::BALL_DRAINED, 0, 0}, made));
                stored = rest(drain, t, t + REST_US, &first, &second, seed);
                TEST_ASSERT_EQUAL_UINT8(1, stored.count);
                TEST_ASSERT_TRUE(stored.events[0].type == EventType::BALL_STORED);
                TEST_ASSERT_EQUAL_UINT32(2, stored.events[0].payload);
                // The first ball leaves with the separator's move and reaches the exit.
                GPT2_CNT = t;
                TEST_ASSERT_TRUE(drain.release());
                made = rest(drain, t, t + travelUs(speed), &first, &second, seed);
                TEST_ASSERT_EQUAL_UINT8(0, made.count);
                made = rest(drain, t, t + STEP_US / 2, nullptr, &second, seed);
                TEST_ASSERT_EQUAL_UINT8(0, made.count);
                TEST_ASSERT_TRUE(hand(drain, {t, DriverEventType::BALL_DETECTED, EXIT, 0}, made));
                TEST_ASSERT_EQUAL_UINT8(1, made.count);
                TEST_ASSERT_TRUE(made.events[0].type == EventType::BALL_RELEASED);
                TEST_ASSERT_EQUAL_UINT32(1, made.events[0].payload);
                // The second ball rolls up to the front foil and still counts once.
                made = rest(drain, t, t + travelUs(speed) + STEP_US, nullptr, &second, seed);
                TEST_ASSERT_EQUAL_UINT8(0, made.count);
                made = rest(drain, t, t + REST_US, &first, nullptr, seed);
                TEST_ASSERT_EQUAL_UINT8(0, made.count);
                TEST_ASSERT_EQUAL_UINT8(1, drain.stored());
                TEST_ASSERT_FALSE(drain.releasing());
                t += STEP_US;
            }
        }
    }
}

static void testCountHolds() {
    uint32_t t = T0_US + 190 * STEP_US;
    Drain drain = counted(t, EVERY_PIN & ~FRONT);
    // The front foil stays open under its ball through a whole release.
    t += STEP_US;
    set(t, EVERY_PIN);
    TEST_ASSERT_EQUAL_UINT8(0, pass(drain, t + PASS_US).count);
    TEST_ASSERT_EQUAL_UINT8(1, drain.stored());
    t += 2 * PASS_US;
    GPT2_CNT = t;
    TEST_ASSERT_TRUE(drain.release());
    t = runOut(drain, t, Drain::Settings{});
    Made made = pass(drain, t);
    TEST_ASSERT_EQUAL_UINT8(1, made.count);
    TEST_ASSERT_TRUE(made.events[0].type == EventType::RELEASE_FAILED);
    TEST_ASSERT_EQUAL_UINT8(1, drain.stored());
    TEST_ASSERT_TRUE(drain.release());
    // The next release lets the ball out, which only the exit shows.
    TEST_ASSERT_TRUE(hand(drain, {t + PASS_US, DriverEventType::BALL_DETECTED, EXIT, 0}, made));
    TEST_ASSERT_EQUAL_UINT8(1, made.count);
    TEST_ASSERT_TRUE(made.events[0].type == EventType::BALL_RELEASED);
    TEST_ASSERT_EQUAL_UINT8(0, drain.stored());
    t += PASS_US;

    // The operator test moves the separator out, and the front ball leaves.
    t += STEP_US;
    Drain moved = counted(t, EVERY_PIN & ~(FRONT | BACK));
    servo.moveTo(END);
    set(t + STEP_US, EVERY_PIN & ~BACK);
    TEST_ASSERT_EQUAL_UINT8(0, pass(moved, t + STEP_US + PASS_US).count);
    servo.moveTo(START);
    TEST_ASSERT_EQUAL_UINT8(0, pass(moved, t + 2 * STEP_US).count);
    TEST_ASSERT_EQUAL_UINT8(1, moved.stored());

    // It moves the separator of a failed release back after the ball has left.
    t += 3 * STEP_US;
    GPT2_CNT = t;
    TEST_ASSERT_TRUE(moved.release());
    t = runOut(moved, t, Drain::Settings{});
    TEST_ASSERT_EQUAL_UINT8(1, pass(moved, t).count);
    set(t + PASS_US, EVERY_PIN);
    servo.moveTo(START);
    TEST_ASSERT_EQUAL_UINT8(0, pass(moved, t + 2 * PASS_US).count);
    TEST_ASSERT_EQUAL_UINT8(0, moved.stored());
    TEST_ASSERT_FALSE(moved.release());
}

static void testReleaseFailed() {
    const Drain::Settings settings;
    uint32_t t = T0_US + 35 * STEP_US;
    // A shake frees the ball after the failure at first, and the next release frees it then.
    for (const bool again : {false, true}) {
        Drain drain = counted(t, EVERY_PIN & ~(FRONT | BACK));
        t += 2 * PASS_US;
        GPT2_CNT = t;
        TEST_ASSERT_TRUE(drain.release());
        TEST_ASSERT_FALSE(drain.release());
        t = runOut(drain, t, settings);
        Made made = pass(drain, t);
        TEST_ASSERT_EQUAL_UINT8(1, made.count);
        TEST_ASSERT_TRUE(made.events[0].type == EventType::RELEASE_FAILED);
        TEST_ASSERT_EQUAL_UINT32(t, made.events[0].time);
        TEST_ASSERT_EQUAL_UINT32(0, made.events[0].payload);
        // The separator stays out and still, however long the shake takes.
        const uint32_t movesBefore = servo.moves;
        t += 10 * settings.waitMs * US_PER_MS;
        TEST_ASSERT_EQUAL_UINT8(0, pass(drain, t).count);
        TEST_ASSERT_EQUAL_UINT32(movesBefore, servo.moves);
        TEST_ASSERT_TRUE(servo.position() == END);
        TEST_ASSERT_FALSE(drain.releasing());
        TEST_ASSERT_EQUAL_UINT8(2, drain.stored());
        if (again) {
            t += PASS_US;
            GPT2_CNT = t;
            TEST_ASSERT_TRUE(drain.release());
            TEST_ASSERT_TRUE(drain.releasing());
            t = jiggleRound(drain, t + settings.waitMs * US_PER_MS, settings) - STEP_US;
        }
        set(t, EVERY_PIN & ~BACK);
        t += PASS_US;
        TEST_ASSERT_TRUE(hand(drain, {t, DriverEventType::BALL_DETECTED, EXIT, 0}, made));
        TEST_ASSERT_EQUAL_UINT8(1, made.count);
        TEST_ASSERT_TRUE(made.events[0].type == EventType::BALL_RELEASED);
        TEST_ASSERT_EQUAL_UINT32(1, made.events[0].payload);
        TEST_ASSERT_TRUE(servo.position() == START);
        t += travelUs(servo.configured().speedDegS);
        TEST_ASSERT_EQUAL_UINT8(0, pass(drain, t).count);
        TEST_ASSERT_FALSE(drain.releasing());
        TEST_ASSERT_EQUAL_UINT8(1, drain.stored());
        t += STEP_US;
    }
}

static void testReleaseConfig() {
    uint32_t t = T0_US + 60 * STEP_US;
    Drain::Settings one;
    one.waitMs = Drain::WAIT_MIN_MS;
    one.rounds = 1;
    one.turns = 2;
    one.turnDelayMs = 150;
    one.turnSpeedDegS = 200;
    Drain::Settings none = one;
    none.rounds = 0;
    const ServoDriver::Settings before = servo.configured();
    ServoDriver::Settings slow = before;
    slow.speedDegS = ServoDriver::SPEED_MIN_DEG_S;
    for (const Drain::Settings& settings : {one, none}) {
        // The servo arrives within the wait only at the first of both speeds.
        for (const ServoDriver::Settings& moves : {before, slow}) {
            servo.configure(moves);
            Drain drain = counted(t, EVERY_PIN & ~FRONT);
            drain.configure(settings);
            t += 2 * PASS_US;
            GPT2_CNT = t;
            TEST_ASSERT_TRUE(drain.release());
            const uint32_t waitUs = settings.waitMs * US_PER_MS;
            const uint32_t outUs = travelUs(moves.speedDegS);
            t = runOut(drain, t + (outUs > waitUs ? outUs - waitUs : 0), settings);
            const Made made = pass(drain, t);
            TEST_ASSERT_EQUAL_UINT8(1, made.count);
            TEST_ASSERT_TRUE(made.events[0].type == EventType::RELEASE_FAILED);
            t += STEP_US;
        }
    }
    servo.configure(before);
}

static void testExitFaults() {
    const uint32_t speed = servo.configured().speedDegS;
    uint32_t t = T0_US + 72 * STEP_US;
    Drain drain = counted(t, EVERY_PIN & ~(FRONT | BACK));
    t += 2 * PASS_US;
    GPT2_CNT = t;
    TEST_ASSERT_TRUE(drain.release());
    t += travelUs(speed);
    set(t, EVERY_PIN & ~BACK);
    TEST_ASSERT_EQUAL_UINT8(0, pass(drain, t + PASS_US).count);
    Made made;
    t += 2 * PASS_US;
    TEST_ASSERT_TRUE(hand(drain, {t, DriverEventType::BALL_DETECTED, EXIT, 0}, made));
    TEST_ASSERT_EQUAL_UINT8(1, made.count);
    // A second ball passes the exit while the separator returns.
    const uint16_t secondBefore = warnings(SECOND_BALL);
    const uint16_t outsideBefore = warnings(OUTSIDE);
    TEST_ASSERT_TRUE(hand(drain, {t + PASS_US, DriverEventType::BALL_DETECTED, EXIT, 0}, made));
    TEST_ASSERT_EQUAL_UINT8(0, made.count);
    TEST_ASSERT_EQUAL_UINT16(secondBefore + 1, warnings(SECOND_BALL));
    TEST_ASSERT_TRUE(servo.position() == START);
    // A ball passes the exit once the release has ended.
    t += travelUs(speed);
    TEST_ASSERT_EQUAL_UINT8(0, pass(drain, t).count);
    TEST_ASSERT_FALSE(drain.releasing());
    TEST_ASSERT_TRUE(hand(drain, {t + PASS_US, DriverEventType::BALL_DETECTED, EXIT, 0}, made));
    TEST_ASSERT_EQUAL_UINT8(0, made.count);
    TEST_ASSERT_EQUAL_UINT16(outsideBefore + 1, warnings(OUTSIDE));
    TEST_ASSERT_EQUAL_UINT16(secondBefore + 1, warnings(SECOND_BALL));
    TEST_ASSERT_FALSE(drain.releasing());
    // The back foil still shows its ball, so the count keeps it. A ball that left its foil and
    // passes the exit leaves the count.
    TEST_ASSERT_EQUAL_UINT8(1, drain.stored());
    t += STEP_US;
    set(t, EVERY_PIN);
    TEST_ASSERT_EQUAL_UINT8(0, pass(drain, t + PASS_US).count);
    TEST_ASSERT_TRUE(hand(drain, {t + 2 * PASS_US, DriverEventType::BALL_DETECTED, EXIT, 0}, made));
    TEST_ASSERT_EQUAL_UINT8(0, drain.stored());
}

static void testKnown() {
    uint32_t t = T0_US + 230 * STEP_US;
    Drain drain = counted(t, EVERY_PIN & ~(FRONT | BACK));
    TEST_ASSERT_EQUAL_UINT8(2, drain.known());
    t += 2 * PASS_US;
    GPT2_CNT = t;
    TEST_ASSERT_TRUE(drain.release());
    set(t + PASS_US, EVERY_PIN & ~BACK);
    pass(drain, t + 2 * PASS_US);
    // The released ball is known on the playfield, on its way into the store and in it.
    Made made;
    t += STEP_US;
    TEST_ASSERT_TRUE(hand(drain, {t, DriverEventType::BALL_DETECTED, EXIT, 0}, made));
    TEST_ASSERT_EQUAL_UINT8(1, drain.stored());
    TEST_ASSERT_EQUAL_UINT8(2, drain.known());
    t += STEP_US;
    pass(drain, t);
    TEST_ASSERT_TRUE(hand(drain, {t, DriverEventType::BALL_DRAINED, 0, 0}, made));
    TEST_ASSERT_EQUAL_UINT8(1, drain.stored());
    TEST_ASSERT_EQUAL_UINT8(2, drain.known());
    t += Drain::STORE_MS * US_PER_MS;
    pass(drain, t);
    TEST_ASSERT_EQUAL_UINT8(2, drain.stored());
    TEST_ASSERT_EQUAL_UINT8(2, drain.known());
    // A drain with both balls stored adds none.
    TEST_ASSERT_TRUE(hand(drain, {t + PASS_US, DriverEventType::BALL_DRAINED, 0, 0}, made));
    TEST_ASSERT_EQUAL_UINT8(2, drain.known());
    // A ball that was out at the start is unknown.
    t += STEP_US;
    const Drain one = counted(t, EVERY_PIN & ~FRONT);
    TEST_ASSERT_EQUAL_UINT8(1, one.known());
}

static void testConfirm() {
    // The foils show neither ball, and one more has just drained.
    uint32_t t = T0_US + 250 * STEP_US;
    Drain drain = counted(t, EVERY_PIN);
    Made made;
    t += STEP_US;
    TEST_ASSERT_TRUE(hand(drain, {t, DriverEventType::BALL_DRAINED, 0, 0}, made));
    DrainAccess::confirm(drain, 1);
    TEST_ASSERT_EQUAL_UINT8(1, drain.stored());
    TEST_ASSERT_EQUAL_UINT8(1, drain.known());
    // The drained ball is the confirmed one, so neither its time nor its foil adds a ball.
    t += Drain::STORE_MS * US_PER_MS;
    TEST_ASSERT_EQUAL_UINT8(0, pass(drain, t).count);
    set(t + PASS_US, EVERY_PIN & ~FRONT);
    TEST_ASSERT_EQUAL_UINT8(0, pass(drain, t + 2 * PASS_US).count);
    TEST_ASSERT_EQUAL_UINT8(1, drain.stored());
    // A ball the drain let out counts as back, and a confirmed ball can be released.
    for (uint8_t i = 0; i < 2; ++i) {
        t += STEP_US;
        GPT2_CNT = t;
        TEST_ASSERT_TRUE(drain.release());
        t += STEP_US;
        TEST_ASSERT_TRUE(hand(drain, {t, DriverEventType::BALL_DETECTED, EXIT, 0}, made));
        TEST_ASSERT_TRUE(made.events[0].type == EventType::BALL_RELEASED);
        TEST_ASSERT_EQUAL_UINT8(0, drain.stored());
        t += STEP_US;
        pass(drain, t);
        DrainAccess::confirm(drain, 1);
        TEST_ASSERT_EQUAL_UINT8(1, drain.stored());
        TEST_ASSERT_EQUAL_UINT8(1, drain.known());
    }
    // The count passes the machine's balls never, and a smaller number takes none away.
    DrainAccess::confirm(drain, Drain::BALLS + 1);
    TEST_ASSERT_EQUAL_UINT8(Drain::BALLS, drain.stored());
    DrainAccess::confirm(drain, 1);
    TEST_ASSERT_EQUAL_UINT8(Drain::BALLS, drain.stored());
}

static void testReset() {
    const Drain::Settings settings;
    uint32_t t = T0_US + 280 * STEP_US;
    // The foils show one ball, and the player's word adds the second.
    {
        Drain drain = counted(t, EVERY_PIN & ~FRONT);
        DrainAccess::confirm(drain, 2);
        TEST_ASSERT_EQUAL_UINT8(2, drain.stored());
        const uint32_t movesBefore = servo.moves;
        DrainAccess::reset(drain);
        TEST_ASSERT_EQUAL_UINT8(1, drain.stored());
        TEST_ASSERT_EQUAL_UINT8(1, drain.known());
        TEST_ASSERT_EQUAL_UINT32(movesBefore, servo.moves);
        // A foil that shows the confirmed ball once proves it for good.
        DrainAccess::confirm(drain, 2);
        set(t + STEP_US, EVERY_PIN & ~(FRONT | BACK));
        TEST_ASSERT_EQUAL_UINT8(0, pass(drain, t + STEP_US + PASS_US).count);
        set(t + 2 * STEP_US, EVERY_PIN);
        pass(drain, t + 2 * STEP_US + PASS_US);
        DrainAccess::reset(drain);
        TEST_ASSERT_EQUAL_UINT8(2, drain.stored());
    }
    // A confirmed ball that never comes leaves the count, with the release running and failed, and
    // so does a counted one after a failure. The separator goes back.
    for (const bool confirmed : {true, false}) {
        for (const bool failed : {false, true}) {
            t += 60 * STEP_US;
            Drain drain = counted(t, confirmed ? EVERY_PIN : EVERY_PIN & ~FRONT);
            if (confirmed) {
                DrainAccess::confirm(drain, 1);
            }
            t += STEP_US;
            set(t, EVERY_PIN);
            pass(drain, t + PASS_US);
            t += STEP_US;
            GPT2_CNT = t;
            TEST_ASSERT_TRUE(drain.release());
            if (failed) {
                t = runOut(drain, t, settings);
                TEST_ASSERT_EQUAL_UINT8(1, pass(drain, t).count);
            }
            t += PASS_US;
            GPT2_CNT = t;
            DrainAccess::reset(drain);
            TEST_ASSERT_EQUAL_UINT8(confirmed || failed ? 0 : 1, drain.stored());
            TEST_ASSERT_TRUE(servo.position() == START);
            TEST_ASSERT_TRUE(drain.releasing());
            t += travelUs(servo.configured().speedDegS);
            TEST_ASSERT_EQUAL_UINT8(0, pass(drain, t).count);
            TEST_ASSERT_FALSE(drain.releasing());
            // No failure follows into the next game.
            t += 20 * STEP_US;
            TEST_ASSERT_EQUAL_UINT8(0, pass(drain, t).count);
        }
    }
    // A ball that rolls out while the separator goes back counts as released.
    t += 60 * STEP_US;
    Drain drain = counted(t, EVERY_PIN & ~FRONT);
    t += STEP_US;
    GPT2_CNT = t;
    TEST_ASSERT_TRUE(drain.release());
    DrainAccess::reset(drain);
    Made made;
    TEST_ASSERT_TRUE(hand(drain, {t + PASS_US, DriverEventType::BALL_DETECTED, EXIT, 0}, made));
    TEST_ASSERT_EQUAL_UINT8(1, made.count);
    TEST_ASSERT_TRUE(made.events[0].type == EventType::BALL_RELEASED);
    TEST_ASSERT_EQUAL_UINT8(0, drain.stored());
    TEST_ASSERT_EQUAL_UINT8(1, drain.known());
    t += STEP_US;
    pass(drain, t);
}

static void testOtherEvents() {
    constexpr uint32_t T_US = T0_US + 120 * STEP_US;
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
    // Only the exit ends a release, also once the front ball has left its foil.
    uint32_t t = T_US + STEP_US;
    Drain full = counted(t, EVERY_PIN & ~FRONT);
    t += 2 * PASS_US;
    GPT2_CNT = t;
    TEST_ASSERT_TRUE(full.release());
    set(t + PASS_US, EVERY_PIN);
    t += STEP_US;
    TEST_ASSERT_EQUAL_UINT8(0, pass(full, t).count);
    TEST_ASSERT_FALSE(hand(full, {t, DriverEventType::BALL_DETECTED, TOP_LANE, 0}, made));
    TEST_ASSERT_FALSE(hand(full, {t, DriverEventType::CONTACT_CLOSED, E4_SOURCE, 0}, made));
    TEST_ASSERT_FALSE(hand(full, {t, DriverEventType::SOLENOID_HIT, 0, 0}, made));
    TEST_ASSERT_TRUE(hand(full, {t, DriverEventType::BALL_DRAINED, 0, 0}, made));
    TEST_ASSERT_EQUAL_UINT8(1, made.count);
    TEST_ASSERT_TRUE(made.events[0].type == EventType::BALL_DRAINED);
    TEST_ASSERT_EQUAL_UINT8(0, pass(full, t + PASS_US).count);
    TEST_ASSERT_TRUE(servo.position() == END);
    TEST_ASSERT_TRUE(hand(full, {t + 2 * PASS_US, DriverEventType::BALL_DETECTED, EXIT, 0}, made));
    TEST_ASSERT_EQUAL_UINT8(1, made.count);
    TEST_ASSERT_TRUE(made.events[0].type == EventType::BALL_RELEASED);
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
    RUN_TEST(testReleaseJiggle);
    RUN_TEST(testFoilFlicker);
    RUN_TEST(testDrainStored);
    RUN_TEST(testRollIn);
    RUN_TEST(testCountHolds);
    RUN_TEST(testKnown);
    RUN_TEST(testConfirm);
    RUN_TEST(testReset);
    RUN_TEST(testReleaseFailed);
    RUN_TEST(testReleaseConfig);
    RUN_TEST(testExitFaults);
    RUN_TEST(testOtherEvents);
    RUN_TEST(testLamp);
    return UNITY_END();
}
