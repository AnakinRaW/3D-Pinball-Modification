// Tests on the computer whether the hit targets component turns each hit on a target into its
// event and reports a target whose contact stays closed, and only such a target. The real contact
// driver and port expander run with both chips on a fake I²C bus, and a test ends each chip's read
// with the three bytes INTF, INTCAP and GPIO it wants, after a fall of INT through the fake pin. A
// pass of the main loop hands the component every event the contact driver published, then calls
// its update().
//
//   at-start         a contact closed at the start counts from the first pass that sees it
//   events           a closure of each stock target gives its event with the closure's time, and
//                    a foil's closure goes on to the next component
//   repeated         a bell's closure gives its event only after 100 ms open, a stand-up target's
//                    always, and a closure without an open time gives the event
//   hold             each target fails once its contact has stayed closed for 3 s and works again
//                    once it opens, and the foils on E-1 and E-2 never fail
//   unnoted          a closure the main loop has not noted yet leaves its target working
//   contacts-failed  no target fails while the contacts have failed
//   wrap             a target held closed for longer than the range of nowUs() stays failed
//   configure        configured targets replace the stock ones in their order, a target on E-11
//                    gives its event and fails as its part, and targets on a foil, on a pin
//                    without a contact, on an earlier target's pin, of another type or with the
//                    number 0 are left out
//   fitted           a hit's event counts as fitted while a target with a readable contact raises
//                    it, and never before the contact driver begins
//   moved-switch     a target sits on the pin a switch left, and none on the switch's new pin
//
// One driver holds the pins for the whole program, and at-start begins it, so at-start runs first.
// configure changes the targets and runs last.
//
// Run: pio test -e computer, which runs in CI as well.

#include "components/hit-targets.h"
#include "drivers/contacts.h"
#include <unity.h>

constexpr uint8_t INT_PIN = 1;   // pin-assignment.md: Interrupt from the port expander
constexpr uint16_t EVERY_PIN = 0xFFFF;
constexpr uint8_t READ_BYTES = 3;    // INTF, INTCAP and GPIO
constexpr uint8_t FIRST_READ = 6;    // the first chip's read among the set-up's transfers
constexpr uint8_t SECOND_READ = 7;   // the second chip's read
constexpr uint8_t CHIP_PINS = 8;
constexpr uint32_t NO_ANSWER = LPI2C_MSR_NDF;
constexpr uint32_t T0_US = 5000000;   // begin(), some time after the start
constexpr uint32_t READ_US = 570;     // port-expander design: one read on the bus
constexpr uint32_t US_PER_MS = 1000;
constexpr uint32_t HOLD_US = HitTargets::HOLD_MS * US_PER_MS;
constexpr uint32_t BELL_OPEN_US = HitTargets::BELL_OPEN_US;
constexpr uint32_t FAIL_US = ContactDriver::FAIL_MS * US_PER_MS;
constexpr uint32_t PASS_US = 1000;           // the time a pass of the main loop takes, an estimate
constexpr uint32_t LONG_US = 1000000;        // a contact open this long counts its next closure
constexpr uint32_t WRAP_STEP_US = 1000000;   // wrap: the time between two passes
constexpr uint16_t E1 = 0x0001;
constexpr uint16_t E2 = 0x0002;
constexpr uint16_t E4 = 0x0008;
constexpr uint16_t E5 = 0x0010;
constexpr uint16_t E6 = 0x0020;
constexpr uint16_t E7 = 0x0040;
constexpr uint16_t E11 = 0x0400;
constexpr uint16_t E14 = 0x2000;
constexpr uint8_t STOCK = 4;   // the stock machine's targets
constexpr uint16_t STOCK_PINS[STOCK] = {E4, E5, E6, E7};
constexpr EventType STOCK_TYPES[STOCK] = {EventType::TARGET_HIT, EventType::TARGET_HIT,
                                          EventType::BELL_HIT, EventType::BELL_HIT};
constexpr uint8_t STOCK_NUMBERS[STOCK] = {1, 2, 1, 2};
constexpr uint8_t EVENTS = 8;

static io::I2cBus bus;
static DriverTick tick;
static io::PortExpander expander(bus, tick);
static EventQueue queue;
static ContactDriver contacts(expander, queue);
static HitTargets targets(contacts);
static io::I2cTransfer* firstRead = nullptr;
static io::I2cTransfer* secondRead = nullptr;
static PinballEvent made[EVENTS];   // the events the last pass made
static uint8_t madeCount = 0;

void setUp() {}

void tearDown() {}

// Ends a chip's read with its pins at the fall and at the read, or with errors.
static void endRead(io::I2cTransfer& read, uint8_t chip, uint16_t atFall, uint16_t atRead,
                    uint32_t errors = 0) {
    if (errors != 0) {
        bus.end(read, nullptr, errors);
        return;
    }
    const uint32_t shift = uint32_t(chip) * CHIP_PINS;
    const uint8_t fall = uint8_t(uint32_t(atFall) >> shift);
    const uint8_t was = uint8_t(uint32_t(expander.levels()) >> shift);
    const uint8_t bytes[READ_BYTES] = {uint8_t(fall ^ was), fall,
                                       uint8_t(uint32_t(atRead) >> shift)};
    bus.end(read, bytes, 0);
}

// Lets INT fall at timeUs, and ends both reads it requests READ_US later with the pins at the fall
// and at the read. A pin whose bit is set is open.
static void change(uint32_t timeUs, uint16_t atFall, uint16_t atRead) {
    GPT2_CNT = timeUs;
    TEST_ASSERT_NOT_NULL(fakePins[INT_PIN].isr);
    fakePins[INT_PIN].isr();
    GPT2_CNT = timeUs + READ_US;
    endRead(*firstRead, 0, atFall, atRead);
    endRead(*secondRead, 1, atFall, atRead);
}

// Sets every pin to levels at timeUs, at the fall and at the read alike.
static void set(uint32_t timeUs, uint16_t levels) {
    change(timeUs, levels, levels);
}

// Sets every pin open but those of closed.
static void close(uint32_t timeUs, uint16_t closed) {
    set(timeUs, uint16_t(EVERY_PIN & ~closed));
}

// Ends a read of the port expander at timeUs that finds no pin changed, as its regular read does,
// so the contacts keep working. A read that ended less than half the fault time before stands.
static void poll(uint32_t timeUs) {
    if (timeUs - expander.lastReadUs() < FAIL_US / 2) {
        return;
    }
    const uint16_t levels = expander.levels();
    change(timeUs - READ_US, levels, levels);
}

// Runs one pass of the main loop at timeUs: hands the component every event the contact driver
// published, keeps the pinball events it made, then calls its update(), which makes none. An event
// the component leaves goes on, as to the next component. With read, a read of the port expander
// ends at timeUs first.
static void pass(uint32_t timeUs, bool read = true) {
    if (read) {
        poll(timeUs);
    }
    GPT2_CNT = timeUs;
    madeCount = 0;
    DriverEvent e;
    while (queue.read(&e, 1) == 1) {
        PinballEvents out{nullptr, 1};
        const bool taken = targets.translate(e, out);
        TEST_ASSERT_TRUE(taken || out.count == 0);
        if (out.count == 1 && madeCount < EVENTS) {
            made[madeCount++] = out.events[0];
        }
    }
    PinballEvents out{nullptr, 1};
    TEST_ASSERT_FALSE(targets.update(timeUs, out));
    TEST_ASSERT_EQUAL_UINT8(0, out.count);
}

// Gets the failed targets the device monitor finds at timeUs. With read, a read of the port
// expander ends at timeUs first.
static PartMask failedAt(uint32_t timeUs, bool read = true) {
    if (read) {
        poll(timeUs);
    }
    GPT2_CNT = timeUs;
    const Fault f = targets.failed();
    TEST_ASSERT_EQUAL_HEX32(0, f.code);
    return f.parts;
}

static void assertHit(const PinballEvent& e, EventType type, uint8_t number, uint32_t timeUs) {
    TEST_ASSERT_EQUAL_UINT16(uint16_t(type), uint16_t(e.type));
    TEST_ASSERT_EQUAL_UINT8(number, e.source);
    TEST_ASSERT_EQUAL_UINT32(timeUs, e.time);
    TEST_ASSERT_EQUAL_UINT32(0, e.payload);
}

// E-6 is closed at the start, which gives no event.
static void testAtStart() {
    GPT2_CNT = T0_US;
    TEST_ASSERT_EQUAL_UINT8(STOCK, targets.count());
    TEST_ASSERT_EQUAL_UINT16(0, targets.failed().parts);
    PinballEvents none;
    TEST_ASSERT_FALSE(targets.update(T0_US, none));
    TEST_ASSERT_EQUAL_UINT16(0, targets.failed().parts);
    // Both chips read the same bytes, so E-14 is closed as well, which no target takes.
    const uint8_t atStart[READ_BYTES] = {0, uint8_t(~E6), uint8_t(~E6)};
    bus.waitIn = atStart;
    TEST_ASSERT_TRUE(contacts.begin());
    bus.waitIn = nullptr;
    firstRead = bus.waited[FIRST_READ];
    secondRead = bus.waited[SECOND_READ];
    TEST_ASSERT_EQUAL_HEX16(E6 | E14, contacts.closed());
    // Before a pass has seen the closed contact, the target works however long it stays closed.
    TEST_ASSERT_EQUAL_UINT16(0, failedAt(T0_US + 2 * HOLD_US));
    const uint32_t seenUs = T0_US + 2 * HOLD_US;
    pass(seenUs);
    TEST_ASSERT_EQUAL_UINT8(0, madeCount);
    TEST_ASSERT_EQUAL_UINT16(0, failedAt(seenUs + HOLD_US - 1));
    TEST_ASSERT_EQUAL_HEX16(1u << 2, failedAt(seenUs + HOLD_US));
    const uint32_t openUs = seenUs + 2 * HOLD_US;
    set(openUs, EVERY_PIN);
    pass(openUs + PASS_US);
    TEST_ASSERT_EQUAL_UINT16(0, failedAt(openUs + PASS_US));
}

// A hit on each stock target gives its event, and a stored ball's foil goes on.
static void testEvents() {
    uint32_t t = T0_US + 8 * HOLD_US;
    for (uint8_t part = 0; part < STOCK; ++part) {
        close(t, STOCK_PINS[part]);
        set(t + PASS_US / 2, EVERY_PIN);
        pass(t + PASS_US);
        TEST_ASSERT_EQUAL_UINT8(1, madeCount);
        assertHit(made[0], STOCK_TYPES[part], STOCK_NUMBERS[part], t);
        t += LONG_US;
    }
    close(t, E1);
    pass(t + PASS_US);
    TEST_ASSERT_EQUAL_UINT8(0, madeCount);
    set(t + LONG_US, EVERY_PIN);
    pass(t + LONG_US + PASS_US);
}

// Closes pin, opens it for openUs, closes it again, and gets how many events the second closure
// made. The first closure has to give its event.
static uint8_t hitsAgain(uint32_t timeUs, uint16_t pin, uint32_t openUs) {
    close(timeUs, pin);
    pass(timeUs + PASS_US);
    TEST_ASSERT_EQUAL_UINT8(1, madeCount);
    const uint32_t openedUs = timeUs + LONG_US;
    set(openedUs, EVERY_PIN);
    pass(openedUs + PASS_US);
    TEST_ASSERT_EQUAL_UINT8(0, madeCount);
    close(openedUs + openUs, pin);
    pass(openedUs + openUs + PASS_US);
    const uint8_t hits = madeCount;
    set(openedUs + LONG_US, EVERY_PIN);
    pass(openedUs + LONG_US + PASS_US);
    return hits;
}

// A ball that trembles at a bell scores once, and one that comes back scores again.
static void testRepeated() {
    uint32_t t = T0_US + 10 * HOLD_US;
    TEST_ASSERT_EQUAL_UINT8(0, hitsAgain(t, E6, BELL_OPEN_US - 1));
    t += 3 * LONG_US;
    TEST_ASSERT_EQUAL_UINT8(1, hitsAgain(t, E6, BELL_OPEN_US));
    t += 3 * LONG_US;
    TEST_ASSERT_EQUAL_UINT8(1, hitsAgain(t, E4, BELL_OPEN_US - 1));
    t += 3 * LONG_US;
    TEST_ASSERT_EQUAL_UINT8(1, hitsAgain(t, E4, BELL_OPEN_US));
    t += 3 * LONG_US;
    PinballEvents out;
    TEST_ASSERT_TRUE(targets.translate({t, DriverEventType::CONTACT_CLOSED, 5, 0}, out));
    TEST_ASSERT_EQUAL_UINT8(1, out.count);
    assertHit(out.events[0], EventType::BELL_HIT, 1, t);
    pass(t + PASS_US);
}

// Each target fails from HOLD_MS after its closure and works again once it opens. The foils fail
// never.
static void testHold() {
    uint32_t t = T0_US + 20 * HOLD_US;
    for (uint8_t part = 0; part < STOCK; ++part) {
        close(t, STOCK_PINS[part]);
        pass(t + PASS_US);
        pass(t + HOLD_US / 2);
        TEST_ASSERT_EQUAL_UINT16(0, failedAt(t + HOLD_US - 1));
        TEST_ASSERT_EQUAL_HEX16(1u << part, failedAt(t + HOLD_US));
        pass(t + HOLD_US + PASS_US);
        TEST_ASSERT_EQUAL_HEX16(1u << part, failedAt(t + 2 * HOLD_US));
        const uint32_t openUs = t + 3 * HOLD_US;
        set(openUs, EVERY_PIN);
        TEST_ASSERT_EQUAL_UINT16(0, failedAt(openUs + 2 * READ_US));
        pass(openUs + PASS_US);
        TEST_ASSERT_EQUAL_UINT16(0, failedAt(openUs + PASS_US));
        t = openUs + LONG_US;
    }
    // A stored ball holds both foils closed far longer than the hold time.
    close(t, E1 | E2);
    pass(t + PASS_US);
    pass(t + 10 * HOLD_US);
    TEST_ASSERT_EQUAL_UINT16(0, failedAt(t + 10 * HOLD_US));
    set(t + 11 * HOLD_US, EVERY_PIN);
    pass(t + 11 * HOLD_US + PASS_US);
}

// A bell rung long ago closes again. Until a pass notes the new closure, the bell works.
static void testUnnoted() {
    const uint32_t t = T0_US + 100 * HOLD_US;
    close(t, E7);
    pass(t + PASS_US);
    set(t + LONG_US, EVERY_PIN);
    pass(t + LONG_US + PASS_US);
    const uint32_t againUs = t + 10 * HOLD_US;
    close(againUs, E7);
    TEST_ASSERT_EQUAL_UINT16(0, failedAt(againUs + 2 * READ_US));
    TEST_ASSERT_EQUAL_UINT16(0, failedAt(againUs + 2 * HOLD_US));
    // The pass notes the closure at the moment INT fell.
    pass(againUs + 2 * HOLD_US);
    TEST_ASSERT_EQUAL_HEX16(1u << 3, failedAt(againUs + 2 * HOLD_US));
    set(againUs + 3 * HOLD_US, EVERY_PIN);
    pass(againUs + 3 * HOLD_US + PASS_US);
    TEST_ASSERT_EQUAL_UINT16(0, failedAt(againUs + 3 * HOLD_US + PASS_US));
}

// A stand-up target held closed while every read of the first chip fails and the second chip
// answers no fall.
static void testContactsFailed() {
    const uint32_t goodUs = T0_US + 200 * HOLD_US;
    close(goodUs, E4);
    pass(goodUs + PASS_US);
    const uint32_t lastGoodUs = goodUs + READ_US;
    GPT2_CNT = lastGoodUs + FAIL_US / 2;
    fakePins[INT_PIN].isr();
    bus.end(*firstRead, nullptr, NO_ANSWER);
    endRead(*secondRead, 1, EVERY_PIN, EVERY_PIN);
    const uint32_t lateUs = goodUs + 2 * HOLD_US;
    pass(lateUs, false);
    GPT2_CNT = lateUs;
    TEST_ASSERT_EQUAL_UINT16(1, contacts.failed().parts);
    TEST_ASSERT_EQUAL_UINT16(0, failedAt(lateUs, false));
    // The next working reads find E-4 still closed, and the target fails.
    endRead(*firstRead, 0, uint16_t(EVERY_PIN & ~E4), uint16_t(EVERY_PIN & ~E4));
    endRead(*secondRead, 1, EVERY_PIN, EVERY_PIN);
    TEST_ASSERT_EQUAL_UINT16(0, contacts.failed().parts);
    TEST_ASSERT_EQUAL_HEX16(1u << 0, failedAt(lateUs, false));
    set(lateUs + LONG_US, EVERY_PIN);
    pass(lateUs + LONG_US + PASS_US);
    TEST_ASSERT_EQUAL_UINT16(0, failedAt(lateUs + LONG_US + PASS_US));
}

// A stand-up target held closed from just before the wrap of nowUs() for longer than the range of
// nowUs(), with a pass every WRAP_STEP_US.
static void testWrap() {
    const uint32_t closedUs = UINT32_MAX - HOLD_US / 2;
    // E-5 opens a moment before, so the contact driver publishes the closure.
    close(closedUs - 2 * LONG_US, E5);
    pass(closedUs - 2 * LONG_US + PASS_US);
    set(closedUs - LONG_US, EVERY_PIN);
    pass(closedUs - LONG_US + PASS_US);
    close(closedUs, E5);
    pass(closedUs + PASS_US);
    uint32_t t = closedUs + PASS_US;
    const uint64_t passes = (uint64_t(UINT32_MAX) + 2 * HOLD_US) / WRAP_STEP_US;
    for (uint64_t i = 1; i <= passes; ++i) {
        t += WRAP_STEP_US;
        pass(t);
        const bool held = i * WRAP_STEP_US + 2 * PASS_US >= HOLD_US;
        TEST_ASSERT_EQUAL_HEX16(held ? 1u << 1 : 0, failedAt(t + PASS_US));
    }
    set(t + LONG_US, EVERY_PIN);
    pass(t + LONG_US + PASS_US);
    TEST_ASSERT_EQUAL_UINT16(0, failedAt(t + LONG_US + PASS_US));
}

// The targets of a machine with a test target on E-11 and a few mistakes.
static void testConfigure() {
    HitTargets::Settings s;
    s.count = 0;
    const HitTargets::Target listed[] = {
        {10, EventType::TARGET_HIT, 3},   // E-11
        {5, EventType::BELL_HIT, 1},      // E-6
        {0, EventType::TARGET_HIT, 4},    // E-1, a foil
        {2, EventType::TARGET_HIT, 4},    // E-3, the toggle switch
        {8, EventType::TARGET_HIT, 4},    // E-9, a flipper button
        {16, EventType::TARGET_HIT, 4},   // past E-16
        {10, EventType::TARGET_HIT, 5},   // E-11 again
        {6, EventType::BUMPER_HIT, 1},    // E-7 with another type
        {7, EventType::TARGET_HIT, 0},    // E-8 with the number 0
    };
    for (const HitTargets::Target& t : listed) {
        s.targets[s.count++] = t;
    }
    TEST_ASSERT_EQUAL_UINT8(2, targets.configure(s));
    TEST_ASSERT_EQUAL_UINT8(2, targets.count());
    TEST_ASSERT_EQUAL_UINT8(10, targets.target(0).source);
    TEST_ASSERT_EQUAL_UINT8(5, targets.target(1).source);
    TEST_ASSERT_EQUAL_UINT8(10, targets.target(2).source);

    uint32_t t = T0_US + 300 * HOLD_US;
    close(t, E11);
    pass(t + PASS_US);
    TEST_ASSERT_EQUAL_UINT8(1, madeCount);
    assertHit(made[0], EventType::TARGET_HIT, 3, t);
    TEST_ASSERT_EQUAL_UINT16(0, failedAt(t + HOLD_US - 1));
    TEST_ASSERT_EQUAL_HEX16(1u << 0, failedAt(t + HOLD_US));
    set(t + 2 * HOLD_US, EVERY_PIN);
    pass(t + 2 * HOLD_US + PASS_US);
    TEST_ASSERT_EQUAL_UINT16(0, failedAt(t + 2 * HOLD_US + PASS_US));
    // E-6 is part 1 now, and E-4 belongs to no target.
    t += 3 * HOLD_US;
    close(t, E6);
    pass(t + PASS_US);
    TEST_ASSERT_EQUAL_UINT8(1, madeCount);
    assertHit(made[0], EventType::BELL_HIT, 1, t);
    TEST_ASSERT_EQUAL_HEX16(1u << 1, failedAt(t + HOLD_US));
    set(t + 2 * HOLD_US, EVERY_PIN);
    pass(t + 2 * HOLD_US + PASS_US);
    t += 3 * HOLD_US;
    close(t, E4);
    pass(t + PASS_US);
    TEST_ASSERT_EQUAL_UINT8(0, madeCount);
    TEST_ASSERT_EQUAL_UINT16(0, failedAt(t + 2 * HOLD_US));
    set(t + 3 * HOLD_US, EVERY_PIN);
}

// configure left a target 3 on E-11 and the bell 1 on E-6.
static void testFitted() {
    TEST_ASSERT_TRUE(targets.fitted(EventType::TARGET_HIT, 3));
    TEST_ASSERT_TRUE(targets.fitted(EventType::BELL_HIT, 1));
    TEST_ASSERT_FALSE(targets.fitted(EventType::BELL_HIT, 2));
    TEST_ASSERT_FALSE(targets.fitted(EventType::TARGET_HIT, 1));
    ContactDriver idle(expander, queue);
    HitTargets stock(idle);
    TEST_ASSERT_FALSE(stock.fitted(EventType::BELL_HIT, 1));
}

static void testMovedSwitch() {
    ContactDriver moved(expander, queue);
    moved.configure({12, 9, 10});
    HitTargets free(moved);
    HitTargets::Settings s;
    s.targets[0] = {2, EventType::TARGET_HIT, 1};    // E-3
    s.targets[1] = {11, EventType::TARGET_HIT, 2};   // E-12, the toggle switch's
    s.count = 2;
    TEST_ASSERT_EQUAL_UINT8(1, free.configure(s));
    TEST_ASSERT_EQUAL_UINT8(2, free.target(0).source);
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(testAtStart);
    RUN_TEST(testEvents);
    RUN_TEST(testRepeated);
    RUN_TEST(testHold);
    RUN_TEST(testUnnoted);
    RUN_TEST(testContactsFailed);
    RUN_TEST(testWrap);
    RUN_TEST(testConfigure);
    RUN_TEST(testFitted);
    RUN_TEST(testMovedSwitch);
    return UNITY_END();
}
