// Tests on the computer whether the solenoid driver keeps every pull inside its limits, keeps the
// coils off wherever it fails, and turns the contacts' edges into pulls and SOLENOID_HIT. The fake
// pins note every level the driver writes with its time. A test moves the time on, runs the
// driver tick every period on the way, and calls the function the driver attached to a sense pin,
// as the pin interrupt would.
//
//   begin-fails       with the driver tick full or no queue left, no coil ever switches on
//   tick-stuck        a start-up pull that the tick never ends is stopped at PULL_MAX_MS plus
//                     LATE_US
//   at-start          begin() pulls every coil once, one after another, and leaves the contacts
//                     disarmed
//   pull-limit        every pull ends one tick period short of its pull time, never later
//   rearm             a coil fires again only COOL_US after its pull ended
//   overdue           a coil the tick does not end shows in overdue() past PULL_MAX_MS plus
//                     LATE_US
//   contact-hit       an armed contact's closing fires its coil and publishes SOLENOID_HIT
//   contact-held      a contact fires again only after it was open for COOL_US
//   sense-pull        the Teensy's pull-up on a sense line reads as a ball on the contact, which
//                     fires the coil, and its pull-down as none. The line keeps its hysteresis
//                     and its interrupt, and a line past the last or a driver not begun refuses
//   contact-disarmed  a disarmed contact fires nothing, and fire() still pulls
//   contact-fault     a contact closed for FAIL_MS fails, and works again once open
//   wrap              the pull, the cool-down and the fault time hold across the wrap of nowUs()
//   bad-index         a coil or a sensed solenoid past the last is refused
//   settings          pullMs() gives each pull time as configure() held it, and isArmed() what
//                     arm() set last
//   pull-count        pulls() counts every pull a coil starts, from fire(), from its contact and at
//                     the start, and nothing for a refused fire()
//   second-driver     a second driver's begin() fails and touches no pin
//   warnings          every reason begin() fails for and every pull time out of its range
//                     stands in the log as a warning
//
// The driver that holds the pins keeps them for the whole program. begin-fails and tick-stuck run
// before at-start begins it.
//
// Run: pio test -e computer, which runs in CI as well.

#include "drivers/solenoid-driver.h"
#include "core/clock.h"
#include "logging/logger.h"
#include <string>
#include <unity.h>

constexpr uint8_t TRIGGER_PINS[] = {41, 40, 37, 30};   // pin-assignment.md: Solenoid trigger 1 to 4
constexpr uint8_t SENSE_PINS[] = {36, 35, 34};         // pin-assignment.md: Solenoid sense 1 to 3
constexpr uint8_t COILS = SolenoidDriver::COILS;
constexpr uint8_t SENSES = SolenoidDriver::SENSES;
constexpr uint32_t US_PER_MS = 1000;
constexpr uint32_t PERIOD_US = DriverTick::PERIOD_US;
constexpr uint32_t PULL_MAX_US = SolenoidDriver::PULL_MAX_MS * US_PER_MS;
constexpr uint32_t BUMPER_US = SolenoidDriver::PULL_BUMPER_MS * US_PER_MS;
// each coil's default pull: the three bumpers and the scoop
constexpr uint32_t DEFAULT_US[] = {BUMPER_US, BUMPER_US, BUMPER_US,
                                   SolenoidDriver::PULL_SCOOP_MS * US_PER_MS};
constexpr uint32_t PULL_MIN_US = SolenoidDriver::PULL_MIN_MS * US_PER_MS;
constexpr uint32_t COOL_US = SolenoidDriver::COOL_US;
constexpr uint32_t LATE_US = SolenoidDriver::LATE_US;
constexpr uint32_t FAIL_US = SolenoidDriver::FAIL_MS * US_PER_MS;
constexpr uint32_t T0_US = 5000000;     // the first begin(), some time after the start
constexpr uint32_t LONG_US = 1000000;   // long past every pull, cool-down and opening
constexpr uint32_t BALL_US = 3000;      // solenoid design: how long a contact lasts at most
constexpr uint32_t EVENTS = 8;
// wrap: how far before the wrap of nowUs() coil 1's pull ends at the latest
constexpr uint32_t WRAP_MARGIN_US = 2000;
// pull-limit: where in the tick's period a pull starts, from just after a tick to just before one
constexpr uint32_t PHASES_US[] = {0, 1, PERIOD_US / 2, PERIOD_US - 1};
// pull-limit: pull times past both ends of the range, and inside it
constexpr uint32_t TOO_SHORT_MS = 0;
constexpr uint32_t TOO_LONG_MS = 1000;
constexpr uint32_t INSIDE_MS = 12;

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

constexpr size_t LOG_BYTES = 4096;
static LogFile logA;
static LogFile logB;
static uint8_t logBuffer[LOG_BYTES];
static Logger logger(logA, logB, logBuffer, sizeof logBuffer);

static EventQueue queue;
static DriverTick tick;
static SolenoidDriver coils(queue, tick);
static DriverEvent out[EVENTS];

// The time of the next tick, and whether the tick runs while a test moves the time on.
static uint32_t nextTickUs = 0;
static bool ticking = true;

// Moves the time on to timeUs, which lies less than one wrap of nowUs() ahead. The tick that
// started last runs at every period on the way while ticking is set.
static void runUntil(uint32_t timeUs) {
    uint32_t leftUs = timeUs - GPT2_CNT;
    while (nextTickUs - GPT2_CNT <= leftUs) {
        leftUs -= nextTickUs - GPT2_CNT;
        GPT2_CNT = nextTickUs;
        if (ticking && fakeTimers.running != nullptr) {
            fakeTimers.running->fire();
        }
        nextTickUs += PERIOD_US;
    }
    GPT2_CNT = timeUs;
}

// The driver's busy wait: the time moves on, and the tick runs.
static void wait(uint32_t us) {
    runUntil(GPT2_CNT + us);
}

// Starts the tick's periods at timeUs, so the first tick comes one period later.
static void startTicks(uint32_t timeUs) {
    GPT2_CNT = timeUs;
    nextTickUs = timeUs + PERIOD_US;
}

// Sets a sense pin's level at timeUs and calls the interrupt the driver attached.
static void edge(uint32_t timeUs, uint8_t solenoid, uint8_t level) {
    runUntil(timeUs);
    fakePins[SENSE_PINS[solenoid]].level = level;
    TEST_ASSERT_NOT_NULL(fakePins[SENSE_PINS[solenoid]].isr);
    fakePins[SENSE_PINS[solenoid]].isr();
}

// Gets the events published since the last call.
static uint32_t taken() {
    return queue.read(out, EVENTS);
}

// Forgets every write so far.
static void clearWrites() {
    fakeWriteCount = 0;
}

// Gets the coil a trigger pin drives, COILS for another pin.
static uint8_t coilOf(uint8_t pin) {
    for (uint8_t c = 0; c < COILS; ++c) {
        if (TRIGGER_PINS[c] == pin) {
            return c;
        }
    }
    return COILS;
}

// A pull read from the writes: when the coil switched on and when off.
struct Pull {
    uint8_t coil;
    uint32_t onUs;
    uint32_t offUs;
};

// Gets the pulls the writes since clearWrites() hold, at most max, in the order they started.
// Fails the test where two coils were on at once or a coil is still on.
static uint32_t pulls(Pull* found, uint32_t max) {
    TEST_ASSERT_TRUE(fakeWriteCount <= FAKE_WRITES);
    bool on[COILS] = {};
    uint32_t onUs[COILS] = {};
    uint8_t onCount = 0;
    uint32_t n = 0;
    for (size_t i = 0; i < fakeWriteCount; ++i) {
        const FakeWrite& w = fakeWrites[i];
        const uint8_t c = coilOf(w.pin);
        if (c == COILS) {
            continue;
        }
        if (w.level != LOW && !on[c]) {
            on[c] = true;
            onUs[c] = w.timeUs;
            onCount = onCount + 1;
            TEST_ASSERT_TRUE_MESSAGE(onCount == 1, "two coils on at once");
        } else if (w.level == LOW && on[c]) {
            on[c] = false;
            onCount = onCount - 1;
            TEST_ASSERT_TRUE(n < max);
            found[n] = {c, onUs[c], w.timeUs};
            n = n + 1;
        }
    }
    TEST_ASSERT_EQUAL_UINT8_MESSAGE(0, onCount, "a coil is still on");
    return n;
}

// Finds the first pull of a coil in the writes since clearWrites(), whatever the other coils did.
// Gets whether the coil switched on and off again.
static bool findPull(uint8_t coil, Pull& found) {
    bool on = false;
    for (size_t i = 0; i < fakeWriteCount && i < FAKE_WRITES; ++i) {
        const FakeWrite& w = fakeWrites[i];
        if (w.pin != TRIGGER_PINS[coil]) {
            continue;
        }
        if (w.level != LOW && !on) {
            on = true;
            found.onUs = w.timeUs;
        } else if (w.level == LOW && on) {
            found.coil = coil;
            found.offUs = w.timeUs;
            return true;
        }
    }
    return false;
}

// Gets whether any write since clearWrites() switched a coil on.
static bool anyOn() {
    for (size_t i = 0; i < fakeWriteCount && i < FAKE_WRITES; ++i) {
        if (coilOf(fakeWrites[i].pin) != COILS && fakeWrites[i].level != LOW) {
            return true;
        }
    }
    return false;
}

// Checks that every trigger pin is an output driven low.
static void checkTriggersLow() {
    for (const uint8_t pin : TRIGGER_PINS) {
        TEST_ASSERT_EQUAL_INT(OUTPUT, fakePins[pin].mode);
        TEST_ASSERT_EQUAL_UINT32(0, fakeOutputs[pin]);
    }
}

// Checks that a driver refuses every pull and answers with empty data.
static void checkRefuses(SolenoidDriver& driver) {
    clearWrites();
    for (uint8_t c = 0; c < COILS; ++c) {
        TEST_ASSERT_FALSE(driver.fire(c));
    }
    TEST_ASSERT_FALSE(anyOn());
    TEST_ASSERT_EQUAL_UINT8(0, driver.overdue());
    for (uint8_t s = 0; s < SENSES; ++s) {
        TEST_ASSERT_FALSE(driver.ballOn(s));
    }
    TEST_ASSERT_EQUAL_UINT16(0, driver.failed().parts);
}

// Fires a coil at timeUs and gets the pull it makes, with the tick running.
static Pull pullAt(uint32_t timeUs, uint8_t coil) {
    runUntil(timeUs);
    clearWrites();
    TEST_ASSERT_TRUE(coils.fire(coil));
    runUntil(timeUs + LONG_US);
    Pull p[1];
    TEST_ASSERT_EQUAL_UINT32(1, pulls(p, 1));
    TEST_ASSERT_EQUAL_UINT8(coil, p[0].coil);
    TEST_ASSERT_EQUAL_UINT32(timeUs, p[0].onUs);
    return p[0];
}

static void testBeginFails() {
    // The driver tick is full.
    DriverTick fullTick;
    for (uint8_t i = 0; i < DriverTick::SLOTS; ++i) {
        TEST_ASSERT_TRUE(fullTick.attach([] {}, PERIOD_US));
    }
    EventQueue fullTickQueue;
    SolenoidDriver starved(fullTickQueue, fullTick);
    // Before begin() the driver answers with empty data.
    checkRefuses(starved);
    startTicks(T0_US);
    clearWrites();
    TEST_ASSERT_FALSE(starved.begin());
    TEST_ASSERT_FALSE(anyOn());
    checkTriggersLow();
    TEST_ASSERT_FALSE(starved.begin());
    checkRefuses(starved);

    // The event queue takes no further queue.
    EventQueue fullQueue;
    DriverEvent spare[1];
    EventQueue::Producer* p = nullptr;
    for (uint8_t i = 0; i < EventQueue::PRODUCERS; ++i) {
        TEST_ASSERT_TRUE(fullQueue.attach(spare, 1, p));
    }
    DriverTick queueTick;
    SolenoidDriver queueless(fullQueue, queueTick);
    clearWrites();
    TEST_ASSERT_FALSE(queueless.begin());
    TEST_ASSERT_FALSE(anyOn());
    checkTriggersLow();
    checkRefuses(queueless);
}

static void testTickStuck() {
    EventQueue stuckQueue;
    DriverTick stuckTick;
    SolenoidDriver stuck(stuckQueue, stuckTick);
    startTicks(T0_US + LONG_US);
    ticking = false;
    clearWrites();
    TEST_ASSERT_FALSE(stuck.begin());
    ticking = true;
    // Coil 0 alone switched on, and begin() switched it off after the longest pull plus LATE_US.
    Pull p[COILS];
    TEST_ASSERT_EQUAL_UINT32(1, pulls(p, COILS));
    TEST_ASSERT_EQUAL_UINT8(0, p[0].coil);
    TEST_ASSERT_EQUAL_UINT32(PULL_MAX_US + LATE_US, p[0].offUs - p[0].onUs);
    checkTriggersLow();
    // The driver fires nothing afterwards, even once its tick runs again.
    runUntil(GPT2_CNT + LONG_US);
    checkRefuses(stuck);
}

static void testAtStart() {
    // Contact 1 is closed at the start.
    fakePins[SENSE_PINS[1]].level = HIGH;
    const uint32_t t0 = T0_US + 2 * LONG_US;
    startTicks(t0);
    clearWrites();
    TEST_ASSERT_TRUE(coils.begin());
    const uint32_t begunUs = GPT2_CNT;
    // The pulls run one after another, each inside its limits and followed by its cool-down.
    Pull p[COILS + 1];
    TEST_ASSERT_EQUAL_UINT32(COILS, pulls(p, COILS + 1));
    for (uint8_t c = 0; c < COILS; ++c) {
        TEST_ASSERT_EQUAL_UINT8(c, p[c].coil);
        TEST_ASSERT_TRUE(p[c].offUs - p[c].onUs >= DEFAULT_US[c] - PERIOD_US);
        TEST_ASSERT_TRUE(p[c].offUs - p[c].onUs <= DEFAULT_US[c]);
        if (c > 0) {
            TEST_ASSERT_TRUE(p[c].onUs - p[c - 1].onUs >= PULL_MAX_US + COOL_US);
        }
    }
    TEST_ASSERT_EQUAL_UINT32(t0, p[0].onUs);
    TEST_ASSERT_EQUAL_UINT32(COILS * (PULL_MAX_US + COOL_US), begunUs - t0);
    // begin() wrote each trigger pin low before anything else.
    TEST_ASSERT_TRUE(fakeWriteCount >= COILS);
    for (uint8_t c = 0; c < COILS; ++c) {
        TEST_ASSERT_EQUAL_UINT8(TRIGGER_PINS[c], fakeWrites[2 * c].pin);
        TEST_ASSERT_EQUAL_UINT8(LOW, fakeWrites[2 * c].level);
    }
    checkTriggersLow();
    for (const uint8_t pin : SENSE_PINS) {
        TEST_ASSERT_EQUAL_INT(INPUT, fakePins[pin].mode);
        TEST_ASSERT_TRUE((fakePins[pin].pad & IOMUXC_PAD_HYS) != 0);
        TEST_ASSERT_EQUAL_INT(CHANGE, fakePins[pin].interruptMode);
    }
    TEST_ASSERT_TRUE(coils.ballOn(1));
    TEST_ASSERT_FALSE(coils.ballOn(0));
    // A second call answers as the first and pulls nothing.
    clearWrites();
    TEST_ASSERT_TRUE(coils.begin());
    TEST_ASSERT_FALSE(anyOn());
    // The contacts are disarmed: a closing fires nothing.
    edge(begunUs + COOL_US, 0, HIGH);
    TEST_ASSERT_FALSE(anyOn());
    TEST_ASSERT_EQUAL_UINT32(0, taken());
    edge(begunUs + COOL_US + BALL_US, 0, LOW);
    // The contact closed at the start counts toward a fault from begin().
    runUntil(begunUs + FAIL_US - 1);
    TEST_ASSERT_EQUAL_UINT16(0, coils.failed().parts);
    runUntil(begunUs + FAIL_US);
    TEST_ASSERT_EQUAL_UINT16(1u << 1, coils.failed().parts);
    edge(begunUs + FAIL_US, 1, LOW);
    TEST_ASSERT_EQUAL_UINT16(0, coils.failed().parts);
}

static void testPullLimit() {
    uint32_t t = GPT2_CNT + LONG_US;
    // The default: every coil, wherever in the tick's period its pull starts.
    for (uint8_t c = 0; c < COILS; ++c) {
        for (const uint32_t phase : PHASES_US) {
            // nextTickUs is the first tick after t, and the pull starts phase after it.
            runUntil(t);
            const uint32_t at = nextTickUs + phase;
            const Pull p = pullAt(at, c);
            TEST_ASSERT_TRUE(p.offUs - p.onUs >= DEFAULT_US[c] - PERIOD_US);
            TEST_ASSERT_TRUE(p.offUs - p.onUs <= DEFAULT_US[c]);
            t = at + LONG_US + LONG_US;
        }
    }
    // Pull times past both ends count as the ends, and one inside the range holds.
    SolenoidDriver::Settings s;
    s.pullMs[0] = TOO_SHORT_MS;
    s.pullMs[1] = TOO_LONG_MS;
    s.pullMs[2] = INSIDE_MS;
    s.pullMs[3] = SolenoidDriver::PULL_MIN_MS;
    coils.configure(s);
    const uint32_t wantUs[COILS] = {PULL_MIN_US, PULL_MAX_US, INSIDE_MS * US_PER_MS, PULL_MIN_US};
    for (uint8_t c = 0; c < COILS; ++c) {
        for (const uint32_t phase : PHASES_US) {
            runUntil(t);
            const uint32_t at = nextTickUs + phase;
            const Pull p = pullAt(at, c);
            TEST_ASSERT_TRUE(p.offUs - p.onUs + PERIOD_US >= wantUs[c]);
            TEST_ASSERT_TRUE(p.offUs - p.onUs <= wantUs[c]);
            t = at + LONG_US + LONG_US;
        }
    }
    coils.configure(SolenoidDriver::Settings{});
    runUntil(t);
}

static void testRearm() {
    const uint32_t t = GPT2_CNT + LONG_US;
    runUntil(t);
    clearWrites();
    TEST_ASSERT_TRUE(coils.fire(3));
    // During the pull.
    runUntil(t + PERIOD_US);
    TEST_ASSERT_FALSE(coils.fire(3));
    runUntil(t + DEFAULT_US[3]);
    Pull p[1];
    TEST_ASSERT_EQUAL_UINT32(1, pulls(p, 1));
    // During the cool-down, up to its last microsecond.
    clearWrites();
    TEST_ASSERT_FALSE(coils.fire(3));
    runUntil(p[0].offUs + COOL_US - 1);
    TEST_ASSERT_FALSE(coils.fire(3));
    TEST_ASSERT_FALSE(anyOn());
    // Right after it.
    runUntil(p[0].offUs + COOL_US);
    TEST_ASSERT_TRUE(coils.fire(3));
    runUntil(p[0].offUs + COOL_US + LONG_US);
}

static void testOverdue() {
    const uint32_t t = GPT2_CNT + LONG_US;
    runUntil(t);
    TEST_ASSERT_EQUAL_UINT8(0, coils.overdue());
    ticking = false;
    TEST_ASSERT_TRUE(coils.fire(2));
    runUntil(t + PULL_MAX_US + LATE_US - 1);
    TEST_ASSERT_EQUAL_UINT8(0, coils.overdue());
    runUntil(t + PULL_MAX_US + LATE_US);
    TEST_ASSERT_EQUAL_UINT8(1u << 2, coils.overdue());
    // The tick runs again and ends the pull.
    ticking = true;
    runUntil(GPT2_CNT + PERIOD_US);
    TEST_ASSERT_EQUAL_UINT8(0, coils.overdue());
    TEST_ASSERT_EQUAL_UINT32(0, fakeOutputs[TRIGGER_PINS[2]]);
    runUntil(GPT2_CNT + LONG_US);
}

static void testContactHit() {
    coils.arm(true);
    uint32_t t = GPT2_CNT + LONG_US;
    for (uint8_t s = 0; s < SENSES; ++s) {
        clearWrites();
        edge(t, s, HIGH);
        TEST_ASSERT_TRUE(coils.ballOn(s));
        TEST_ASSERT_EQUAL_UINT32(1, fakeOutputs[TRIGGER_PINS[s]]);
        TEST_ASSERT_EQUAL_UINT32(1, taken());
        TEST_ASSERT_EQUAL_UINT16(uint16_t(DriverEventType::SOLENOID_HIT), uint16_t(out[0].type));
        TEST_ASSERT_EQUAL_UINT8(s, out[0].source);
        TEST_ASSERT_EQUAL_UINT32(t, out[0].time);
        TEST_ASSERT_EQUAL_HEX32(0, out[0].payload);
        // The ball leaves the shell, which publishes nothing, and the tick ends the pull.
        edge(t + BALL_US, s, LOW);
        TEST_ASSERT_FALSE(coils.ballOn(s));
        runUntil(t + LONG_US);
        Pull p[1];
        TEST_ASSERT_EQUAL_UINT32(1, pulls(p, 1));
        TEST_ASSERT_EQUAL_UINT8(s, p[0].coil);
        TEST_ASSERT_EQUAL_UINT32(0, taken());
        t = t + 2 * LONG_US;
    }
    coils.arm(false);
}

static void testSensePull() {
    SolenoidDriver idle(queue, tick);
    TEST_ASSERT_FALSE(idle.pullSense(0, InputPull::UP));
    TEST_ASSERT_FALSE(coils.pullSense(SENSES, InputPull::UP));
    coils.arm(true);
    uint32_t t = GPT2_CNT + LONG_US;
    for (uint8_t s = 0; s < SENSES; ++s) {
        const uint8_t pin = SENSE_PINS[s];
        runUntil(t);
        clearWrites();
        TEST_ASSERT_TRUE(coils.pullSense(s, InputPull::UP));
        TEST_ASSERT_EQUAL_INT(INPUT_PULLUP, fakePins[pin].mode);
        TEST_ASSERT_TRUE((fakePins[pin].pad & IOMUXC_PAD_HYS) != 0);
        fakePins[pin].isr();
        TEST_ASSERT_TRUE(coils.ballOn(s));
        TEST_ASSERT_EQUAL_UINT32(1, fakeOutputs[TRIGGER_PINS[s]]);
        TEST_ASSERT_EQUAL_UINT32(1, taken());
        TEST_ASSERT_EQUAL_UINT16(uint16_t(DriverEventType::SOLENOID_HIT), uint16_t(out[0].type));
        TEST_ASSERT_EQUAL_UINT8(s, out[0].source);
        runUntil(t + BALL_US);
        TEST_ASSERT_TRUE(coils.pullSense(s, InputPull::DOWN));
        TEST_ASSERT_EQUAL_INT(INPUT_PULLDOWN, fakePins[pin].mode);
        fakePins[pin].isr();
        TEST_ASSERT_FALSE(coils.ballOn(s));
        TEST_ASSERT_TRUE(coils.pullSense(s, InputPull::NONE));
        TEST_ASSERT_EQUAL_INT(INPUT, fakePins[pin].mode);
        TEST_ASSERT_TRUE((fakePins[pin].pad & IOMUXC_PAD_HYS) != 0);
        TEST_ASSERT_NOT_NULL(fakePins[pin].isr);
        runUntil(t + LONG_US);
        TEST_ASSERT_EQUAL_UINT32(0, taken());
        t = t + 2 * LONG_US;
    }
    coils.arm(false);
}

static void testContactHeld() {
    coils.arm(true);
    const uint32_t t = GPT2_CNT + LONG_US;
    clearWrites();
    edge(t, 0, HIGH);
    TEST_ASSERT_EQUAL_UINT32(1, taken());
    // The contact bounces open and closed while the ball rests on the shell. A closing read twice
    // counts once.
    edge(t + BALL_US, 0, LOW);
    edge(t + BALL_US + COOL_US - 1, 0, HIGH);
    edge(t + BALL_US + COOL_US, 0, HIGH);
    // The ball stays, long past the pull and its cool-down.
    runUntil(t + LONG_US);
    TEST_ASSERT_EQUAL_UINT32(0, taken());
    Pull p[2];
    TEST_ASSERT_EQUAL_UINT32(1, pulls(p, 2));
    // Open for exactly COOL_US, and the next closing fires again.
    const uint32_t openUs = t + LONG_US;
    edge(openUs, 0, LOW);
    edge(openUs + COOL_US, 0, HIGH);
    TEST_ASSERT_EQUAL_UINT32(1, taken());
    TEST_ASSERT_EQUAL_UINT32(openUs + COOL_US, out[0].time);
    edge(openUs + COOL_US + BALL_US, 0, LOW);
    runUntil(openUs + LONG_US);
    TEST_ASSERT_EQUAL_UINT32(2, pulls(p, 2));
    // A closing inside the coil's cool-down fires nothing and publishes nothing, though the
    // contact was open long enough.
    clearWrites();
    const uint32_t fired = openUs + LONG_US;
    runUntil(fired);
    TEST_ASSERT_TRUE(coils.fire(1));
    runUntil(fired + BUMPER_US);
    edge(fired + BUMPER_US, 1, HIGH);
    TEST_ASSERT_EQUAL_UINT32(0, taken());
    edge(fired + BUMPER_US + BALL_US, 1, LOW);
    runUntil(fired + LONG_US);
    TEST_ASSERT_EQUAL_UINT32(1, pulls(p, 2));
    coils.arm(false);
}

static void testContactDisarmed() {
    coils.arm(false);
    const uint32_t t = GPT2_CNT + LONG_US;
    clearWrites();
    for (uint8_t s = 0; s < SENSES; ++s) {
        edge(t + s * LONG_US, s, HIGH);
        edge(t + s * LONG_US + BALL_US, s, LOW);
    }
    runUntil(t + SENSES * LONG_US);
    TEST_ASSERT_FALSE(anyOn());
    TEST_ASSERT_EQUAL_UINT32(0, taken());
    for (uint8_t c = 0; c < COILS; ++c) {
        pullAt(GPT2_CNT + LONG_US, c);
    }
    TEST_ASSERT_EQUAL_UINT32(0, taken());
}

static void testContactFault() {
    const uint32_t t = GPT2_CNT + LONG_US;
    edge(t, 2, HIGH);
    runUntil(t + FAIL_US - 1);
    TEST_ASSERT_EQUAL_UINT16(0, coils.failed().parts);
    // A bounce while the ball rests counts from the new closing.
    edge(t + FAIL_US - 1, 2, LOW);
    edge(t + FAIL_US, 2, HIGH);
    runUntil(t + 2 * FAIL_US - 1);
    TEST_ASSERT_EQUAL_UINT16(0, coils.failed().parts);
    runUntil(t + 2 * FAIL_US);
    const Fault f = coils.failed();
    TEST_ASSERT_EQUAL_UINT16(1u << 2, f.parts);
    TEST_ASSERT_EQUAL_UINT32(0, f.code);
    // The contact opens, and the part works again.
    edge(t + 2 * FAIL_US + 1, 2, LOW);
    TEST_ASSERT_EQUAL_UINT16(0, coils.failed().parts);
    TEST_ASSERT_EQUAL_UINT32(0, taken());
}

static void testWrap() {
    // A contact closes a second before the wrap of nowUs() and stays closed past it.
    const uint32_t closedUs = UINT32_MAX - FAIL_US / 2;
    runUntil(closedUs - LONG_US);
    edge(closedUs, 0, HIGH);
    // Coil 1's pull ends before the wrap, and its cool-down after it.
    const uint32_t firedUs = UINT32_MAX - BUMPER_US - WRAP_MARGIN_US;
    runUntil(firedUs);
    clearWrites();
    TEST_ASSERT_TRUE(coils.fire(1));
    runUntil(firedUs + BUMPER_US);
    Pull cooled{};
    TEST_ASSERT_TRUE(findPull(1, cooled));
    // Coil 0's pull starts before the wrap and ends after it.
    const uint32_t startUs = UINT32_MAX - WRAP_MARGIN_US / 2;
    runUntil(startUs);
    TEST_ASSERT_TRUE(coils.fire(0));
    runUntil(cooled.offUs + COOL_US - 1);
    TEST_ASSERT_FALSE(coils.fire(1));
    runUntil(cooled.offUs + COOL_US);
    TEST_ASSERT_TRUE(coils.fire(1));
    runUntil(startUs + LONG_US);
    Pull across{};
    TEST_ASSERT_TRUE(findPull(0, across));
    TEST_ASSERT_TRUE(across.offUs < startUs);
    TEST_ASSERT_TRUE(across.offUs - across.onUs >= BUMPER_US - PERIOD_US);
    TEST_ASSERT_TRUE(across.offUs - across.onUs <= BUMPER_US);
    // The fault time runs across the wrap.
    runUntil(closedUs + FAIL_US - 1);
    TEST_ASSERT_EQUAL_UINT16(0, coils.failed().parts);
    runUntil(closedUs + FAIL_US);
    TEST_ASSERT_EQUAL_UINT16(1, coils.failed().parts);
    edge(closedUs + FAIL_US, 0, LOW);
}

static void testBadIndex() {
    clearWrites();
    TEST_ASSERT_FALSE(coils.fire(COILS));
    TEST_ASSERT_FALSE(coils.fire(UINT8_MAX));
    TEST_ASSERT_FALSE(anyOn());
    TEST_ASSERT_FALSE(coils.ballOn(SENSES));
    TEST_ASSERT_FALSE(coils.ballOn(UINT8_MAX));
}

static void testSettings() {
    SolenoidDriver::Settings s;
    s.pullMs[0] = SolenoidDriver::PULL_MIN_MS - 1;
    s.pullMs[1] = SolenoidDriver::PULL_MAX_MS + 1;
    s.pullMs[2] = SolenoidDriver::PULL_BUMPER_MS + 1;
    s.pullMs[3] = SolenoidDriver::PULL_SCOOP_MS;
    coils.configure(s);
    TEST_ASSERT_EQUAL_UINT32(SolenoidDriver::PULL_MIN_MS, coils.pullMs(0));
    TEST_ASSERT_EQUAL_UINT32(SolenoidDriver::PULL_MAX_MS, coils.pullMs(1));
    TEST_ASSERT_EQUAL_UINT32(SolenoidDriver::PULL_BUMPER_MS + 1, coils.pullMs(2));
    TEST_ASSERT_EQUAL_UINT32(SolenoidDriver::PULL_SCOOP_MS, coils.pullMs(3));
    TEST_ASSERT_EQUAL_UINT32(0, coils.pullMs(COILS));
    coils.arm(true);
    TEST_ASSERT_TRUE(coils.isArmed());
    coils.arm(false);
    TEST_ASSERT_FALSE(coils.isArmed());
    coils.configure(SolenoidDriver::Settings{});
}

static void testPullCount() {
    uint32_t before[COILS] = {};
    for (uint8_t c = 0; c < COILS; ++c) {
        before[c] = coils.pulls(c);
        // The start-up pull counts as well.
        TEST_ASSERT_GREATER_OR_EQUAL_UINT32(1, before[c]);
    }
    uint32_t t = GPT2_CNT + LONG_US;
    runUntil(t);
    TEST_ASSERT_TRUE(coils.fire(3));
    // A refused fire() during the pull counts nothing.
    TEST_ASSERT_FALSE(coils.fire(3));
    runUntil(t + LONG_US);
    TEST_ASSERT_EQUAL_UINT32(before[3] + 1, coils.pulls(3));
    // An armed contact's closing counts for its coil.
    coils.arm(true);
    t = t + 2 * LONG_US;
    edge(t, 1, HIGH);
    edge(t + BALL_US, 1, LOW);
    runUntil(t + LONG_US);
    coils.arm(false);
    TEST_ASSERT_EQUAL_UINT32(before[1] + 1, coils.pulls(1));
    TEST_ASSERT_EQUAL_UINT32(before[0], coils.pulls(0));
    TEST_ASSERT_EQUAL_UINT32(before[2], coils.pulls(2));
    TEST_ASSERT_EQUAL_UINT32(0, coils.pulls(COILS));
    // The contact's hit stays out of the tests after this one.
    TEST_ASSERT_EQUAL_UINT32(1, taken());
}

static void testSecondDriver() {
    EventQueue otherQueue;
    DriverTick otherTick;
    SolenoidDriver second(otherQueue, otherTick);
    fakePins[SENSE_PINS[0]].level = HIGH;
    clearWrites();
    TEST_ASSERT_FALSE(second.begin());
    TEST_ASSERT_EQUAL_UINT32(0, uint32_t(fakeWriteCount));
    TEST_ASSERT_FALSE(second.begin());
    checkRefuses(second);
    fakePins[SENSE_PINS[0]].level = LOW;
    // The first driver keeps the pins.
    pullAt(GPT2_CNT + LONG_US, 3);
}

// Gets whether the log holds the line, after the level's letter.
static bool logged(const char* line) {
    logger.flush();
    logger.update();
    logger.update();
    return logA.content.find(line) != std::string::npos;
}

// The lines the program's earlier tests made the driver write.
static void testWarnings() {
    TEST_ASSERT_TRUE(
        logged(" W solenoid the driver tick refused the end of the pulls, so no coil fires\n"));
    TEST_ASSERT_TRUE(
        logged(" W solenoid the event queue takes no further queue, so no coil fires\n"));
    TEST_ASSERT_TRUE(logged(" W solenoid coil 0 was still on after 201000 us, so no coil fires\n"));
    TEST_ASSERT_TRUE(logged(" W solenoid pull_ms.0 0 lies outside 5 to 200, 2 in all\n"));
    TEST_ASSERT_TRUE(
        logged(" W solenoid another solenoid driver holds the pins, so this one fires no coil\n"));
}

void setUp() {}
void tearDown() {}

int main() {
    UNITY_BEGIN();
    fakeWait = wait;
    logger.begin(LogFileStart{}, LogFileStart{});
    RUN_TEST(testBeginFails);
    RUN_TEST(testTickStuck);
    RUN_TEST(testAtStart);
    RUN_TEST(testPullLimit);
    RUN_TEST(testRearm);
    RUN_TEST(testOverdue);
    RUN_TEST(testContactHit);
    RUN_TEST(testSensePull);
    RUN_TEST(testContactHeld);
    RUN_TEST(testContactDisarmed);
    RUN_TEST(testContactFault);
    RUN_TEST(testWrap);
    RUN_TEST(testBadIndex);
    RUN_TEST(testSettings);
    RUN_TEST(testPullCount);
    RUN_TEST(testSecondDriver);
    RUN_TEST(testWarnings);
    return UNITY_END();
}
