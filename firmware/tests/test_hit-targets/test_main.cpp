// Tests on the computer whether the hit targets component reports a target whose contact stays
// closed, and only such a target. The real contact driver and port expander run on a fake I²C bus,
// and a test ends each read with the three bytes INTF, INTCAP and GPIO it wants, after a fall of
// INT through the fake pin. A pass of the main loop hands the component every event the contact
// driver published, then calls its update().
//
//   at-start         a contact closed at the start counts from the first pass that sees it
//   hold             each target fails once its contact has stayed closed for 3 s and works again
//                    once it opens, the foils on E-1 and E-2 never fail, and every event goes on
//   unnoted          a closure the main loop has not noted yet leaves its target working
//   contacts-failed  no target fails while the contacts have failed
//   wrap             a target held closed for longer than the range of nowUs() stays failed
//
// One driver holds the pins for the whole program, and at-start begins it, so at-start runs first.
//
// Run: pio test -e computer, which runs in CI as well.

#include "components/hit-targets.h"
#include "drivers/contacts.h"
#include <unity.h>

constexpr uint8_t SECOND_EXPANDER = 0x21;   // port-expander design: a second chip, left out
constexpr uint8_t INT_PIN = 1;              // pin-assignment.md: Interrupt from the port expander
constexpr uint8_t EVERY_PIN = 0xFF;
constexpr uint8_t READ_BYTES = 3;   // INTF, INTCAP and GPIO
constexpr uint32_t NO_ANSWER = LPI2C_MSR_NDF;
constexpr uint32_t T0_US = 5000000;   // begin(), some time after the start
constexpr uint32_t READ_US = 570;     // port-expander design: one read on the bus
constexpr uint32_t US_PER_MS = 1000;
constexpr uint32_t HOLD_US = HitTargets::HOLD_MS * US_PER_MS;
constexpr uint32_t FAIL_US = ContactDriver::FAIL_MS * US_PER_MS;
constexpr uint32_t PASS_US = 1000;           // the time a pass of the main loop takes, an estimate
constexpr uint32_t LONG_US = 1000000;        // a contact open this long counts its next closure
constexpr uint32_t WRAP_STEP_US = 1000000;   // wrap: the time between two passes
constexpr uint8_t E1 = 0x01;
constexpr uint8_t E2 = 0x02;
constexpr uint8_t E4 = 0x08;
constexpr uint8_t E5 = 0x10;
constexpr uint8_t E6 = 0x20;
constexpr uint8_t E7 = 0x40;
constexpr uint8_t TARGET_PINS[HitTargets::TARGETS] = {E4, E5, E6, E7};

static io::I2cBus bus;
static DriverTick tick;
static io::PortExpander expander(bus, tick);
static EventQueue queue;
static ContactDriver contacts(expander, queue);
static HitTargets targets(contacts);

void setUp() {}

void tearDown() {}

// Lets INT fall at timeUs, and ends the read it requests READ_US later with the pins at the fall
// and at the read. A pin whose bit is set is open.
static void change(uint32_t timeUs, uint8_t atFall, uint8_t atRead) {
    GPT2_CNT = timeUs;
    TEST_ASSERT_NOT_NULL(fakePins[INT_PIN].isr);
    fakePins[INT_PIN].isr();
    GPT2_CNT = timeUs + READ_US;
    const uint8_t bytes[READ_BYTES] = {uint8_t(atFall ^ expander.levels()), atFall, atRead};
    bus.end(*bus.reading, bytes, 0);
}

// Sets every pin to levels at timeUs, at the fall and at the read alike.
static void set(uint32_t timeUs, uint8_t levels) {
    change(timeUs, levels, levels);
}

// Ends a read of the port expander at timeUs that finds no pin changed, as its regular read does,
// so the contacts keep working. A read that ended less than half the fault time before stands.
static void poll(uint32_t timeUs) {
    if (timeUs - expander.lastReadUs() < FAIL_US / 2) {
        return;
    }
    const uint8_t levels = expander.levels();
    change(timeUs - READ_US, levels, levels);
}

// Runs one pass of the main loop at timeUs: hands the component every event the contact driver
// published, then calls its update(). The component takes no event and makes no pinball event.
// With read, a read of the port expander ends at timeUs first.
static void pass(uint32_t timeUs, bool read = true) {
    if (read) {
        poll(timeUs);
    }
    GPT2_CNT = timeUs;
    DriverEvent e;
    while (queue.read(&e, 1) == 1) {
        PinballEvents out{nullptr, 1};
        TEST_ASSERT_FALSE(targets.translate(e, out));
        TEST_ASSERT_EQUAL_UINT8(0, out.count);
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

// E-6 is closed at the start, which gives no event.
static void testAtStart() {
    GPT2_CNT = T0_US;
    TEST_ASSERT_EQUAL_UINT16(0, targets.failed().parts);
    PinballEvents none;
    TEST_ASSERT_FALSE(targets.update(T0_US, none));
    TEST_ASSERT_EQUAL_UINT16(0, targets.failed().parts);
    const uint8_t atStart[READ_BYTES] = {0, EVERY_PIN & ~E6, EVERY_PIN & ~E6};
    bus.waitIn = atStart;
    TEST_ASSERT_TRUE(contacts.begin());
    bus.waitIn = nullptr;
    TEST_ASSERT_EQUAL_HEX8(E6, contacts.closed());
    // Before a pass has seen the closed contact, the target works however long it stays closed.
    TEST_ASSERT_EQUAL_UINT16(0, failedAt(T0_US + 2 * HOLD_US));
    const uint32_t seenUs = T0_US + 2 * HOLD_US;
    pass(seenUs);
    TEST_ASSERT_EQUAL_UINT16(0, failedAt(seenUs + HOLD_US - 1));
    TEST_ASSERT_EQUAL_HEX16(1u << 2, failedAt(seenUs + HOLD_US));
    const uint32_t openUs = seenUs + 2 * HOLD_US;
    set(openUs, EVERY_PIN);
    pass(openUs + PASS_US);
    TEST_ASSERT_EQUAL_UINT16(0, failedAt(openUs + PASS_US));
}

// Each target fails from HOLD_MS after its closure and works again once it opens. The foils fail
// never.
static void testHold() {
    uint32_t t = T0_US + 10 * HOLD_US;
    for (uint8_t part = 0; part < HitTargets::TARGETS; ++part) {
        const uint8_t pin = TARGET_PINS[part];
        set(t, EVERY_PIN & ~pin);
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
    set(t, EVERY_PIN & ~(E1 | E2));
    pass(t + PASS_US);
    pass(t + 10 * HOLD_US);
    TEST_ASSERT_EQUAL_UINT16(0, failedAt(t + 10 * HOLD_US));
    set(t + 11 * HOLD_US, EVERY_PIN);
    pass(t + 11 * HOLD_US + PASS_US);
}

// A bell rung long ago closes again. Until a pass notes the new closure, the bell works.
static void testUnnoted() {
    const uint32_t t = T0_US + 100 * HOLD_US;
    set(t, EVERY_PIN & ~E7);
    pass(t + PASS_US);
    set(t + LONG_US, EVERY_PIN);
    pass(t + LONG_US + PASS_US);
    const uint32_t againUs = t + 10 * HOLD_US;
    set(againUs, EVERY_PIN & ~E7);
    TEST_ASSERT_EQUAL_UINT16(0, failedAt(againUs + 2 * READ_US));
    TEST_ASSERT_EQUAL_UINT16(0, failedAt(againUs + 2 * HOLD_US));
    // The pass notes the closure at the moment INT fell.
    pass(againUs + 2 * HOLD_US);
    TEST_ASSERT_EQUAL_HEX16(1u << 3, failedAt(againUs + 2 * HOLD_US));
    set(againUs + 3 * HOLD_US, EVERY_PIN);
    pass(againUs + 3 * HOLD_US + PASS_US);
    TEST_ASSERT_EQUAL_UINT16(0, failedAt(againUs + 3 * HOLD_US + PASS_US));
}

// A stand-up target held closed while every read of the port expander fails.
static void testContactsFailed() {
    const uint32_t goodUs = T0_US + 200 * HOLD_US;
    set(goodUs, EVERY_PIN & ~E4);
    pass(goodUs + PASS_US);
    const uint32_t lastGoodUs = goodUs + READ_US;
    GPT2_CNT = lastGoodUs + FAIL_US / 2;
    fakePins[INT_PIN].isr();
    bus.end(*bus.reading, nullptr, NO_ANSWER);
    const uint32_t lateUs = goodUs + 2 * HOLD_US;
    pass(lateUs, false);
    GPT2_CNT = lateUs;
    TEST_ASSERT_EQUAL_UINT16(1, contacts.failed().parts);
    TEST_ASSERT_EQUAL_UINT16(0, failedAt(lateUs, false));
    // The next working read finds E-4 still closed, and the target fails.
    const uint8_t bytes[READ_BYTES] = {0, EVERY_PIN & ~E4, EVERY_PIN & ~E4};
    bus.end(*bus.reading, bytes, 0);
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
    set(closedUs - 2 * LONG_US, EVERY_PIN & ~E5);
    pass(closedUs - 2 * LONG_US + PASS_US);
    set(closedUs - LONG_US, EVERY_PIN);
    pass(closedUs - LONG_US + PASS_US);
    set(closedUs, EVERY_PIN & ~E5);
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

int main() {
    bus.missing = SECOND_EXPANDER;
    UNITY_BEGIN();
    RUN_TEST(testAtStart);
    RUN_TEST(testHold);
    RUN_TEST(testUnnoted);
    RUN_TEST(testContactsFailed);
    RUN_TEST(testWrap);
    return UNITY_END();
}
