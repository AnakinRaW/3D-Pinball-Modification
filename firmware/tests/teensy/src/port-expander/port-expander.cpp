// Tests on the Teensy whether the port expander sets the MCP23008 chips up and hands a listener
// every change of their pins, with the moment INT fell.
//
//   registers    the first attach() makes INT open-drain and switches every pull-up and
//                interrupt on at each chip that answers, arms INT with its pull-up on the
//                falling edge and reads the pins every 100 ms
//   changes      pulling each pin of every chip that answers low and letting it go gives one
//                change each (asks at the bench)
//   together     two pins pulled low at once both reach the listener (asks at the bench)
//   failed-read  a change whose read fails while SDA is held low arrives after SDA is free, with
//                the moment INT fell (asks at the bench)
//   restart      an INT left low across a restart of the Teensy is high once attach() has returned
//                (asks at the bench)
//   taken        a second listener on a held pin is refused, and the first keeps its changes
//
// Wiring: the port expander board on Wire and on INT, as pin-assignment.md gives it. A pin is
// pulled low with a wire to GND on the port expander board. A second MCP23008 is checked where it
// answers. A test without an answer at the first MCP23008's address skips. The listener holds
// every pin, so no driver of the firmware takes them.

#include <Arduino.h>
#include "core/clock.h"
#include "drivers/driver-base.h"
#include "io/i2c-bus.h"
#include "io/port-expander.h"
#include "test-drivers.h"
#include "test-harness.h"

constexpr uint8_t INT_PIN = 1;      // pin-assignment.md: Interrupt from the port expander
constexpr uint8_t ADDRESS = 0x20;   // port-expander design: A0 to A2 at GND
constexpr uint8_t SECOND = 0x21;    // port-expander design: the second chip's A0 at VDD
constexpr uint8_t IOCON = 0x05;     // DS20001919F, Table 1-2
constexpr uint8_t GPINTEN = 0x02;   // DS20001919F, Table 1-2
constexpr uint8_t GPPU = 0x06;      // DS20001919F, Table 1-2
constexpr uint8_t ODR = 0x04;       // DS20001919F, Register 1-6
constexpr uint8_t EVERY_PIN = 0xFF;
constexpr uint16_t EVERY_PIN_OF_BOTH = 0xFFFF;
constexpr uint8_t CHIP_PINS = 8;
/// RM GPIO, ICR1 and ICR2: two bits for each pin, 3 for an interrupt on the falling edge
constexpr uint32_t ICR_FALLING = 3;
constexpr uint32_t ICR_MASK = 3;
constexpr uint32_t ICR_PINS = 16;   // the pins ICR1 holds
constexpr uint32_t ICR_BITS = 2;
constexpr uint32_t POLLS = 3;                 // registers: the regular reads watched
constexpr uint32_t POLL_SLACK_US = 20000;     // registers: a read requested by the tick and its run
constexpr uint32_t STEP_TIMEOUT_MS = 60000;   // the time a person has for each step
constexpr uint32_t SETTLE_MS = 300;           // a wire that touches and bounces comes to rest
constexpr uint32_t FALL_SLACK_US = 2000;      // failed-read: the test's own look at INT is late
constexpr uint32_t DELAYED_US = 20000;        // failed-read: the change waited for SDA at least
constexpr uint32_t LIMIT_S = 5;
constexpr uint32_t BENCH_LIMIT_S = 300;
constexpr size_t TEXT = 96;
constexpr uint32_t KEPT = 32;   // the changes the listener notes

// one change the listener got
struct Seen {
    uint16_t changed;
    uint16_t levels;
    uint32_t timeUs;
};

using test::expander;
static io::I2cTransfer probe(ADDRESS, nullptr, 0, nullptr, 0, {});
// The reads of one chip's configuration registers, which share one byte.
struct ConfigReads {
    explicit ConfigReads(uint8_t address)
        : config(address, &IOCON, 1, &value, 1, {}), pullUps(address, &GPPU, 1, &value, 1, {}),
          interruptsOn(address, &GPINTEN, 1, &value, 1, {}) {}

    uint8_t value = 0;
    io::I2cTransfer config;
    io::I2cTransfer pullUps;
    io::I2cTransfer interruptsOn;
};
static ConfigReads firstChip(ADDRESS);
static ConfigReads secondChip(SECOND);
static Seen seen[KEPT];
static volatile uint32_t seenCount = 0;
static uint32_t takenCount = 0;   // the changes a test has looked at
static bool attached = false;

// Notes one change, in the bus's interrupt. The oldest of KEPT changes makes room.
static void note(uint16_t changed, uint16_t levels, uint32_t timeUs) {
    const uint32_t n = seenCount;
    seen[n % KEPT] = Seen{changed, levels, timeUs};
    seenCount = n + 1;
}

// Attaches the listener to every pin once, and skips or fails the test where that cannot work.
static bool ready() {
    if (attached) {
        return true;
    }
    if (io::wireBus.requestAndWait(probe) != 0) {
        test::skip("no MCP23008 answers at 0x20 on Wire");
        return false;
    }
    attached = expander.attach(EVERY_PIN_OF_BOTH, note);
    if (!attached) {
        test::fail("attach() false", "true");
    }
    return attached;
}

// Waits up to ms for the next change, and gets whether it came.
static bool next(Seen& s, uint32_t ms) {
    const uint32_t t0 = millis();
    while (seenCount == takenCount) {
        if (millis() - t0 >= ms) {
            return false;
        }
        delay(1);
    }
    s = seen[takenCount % KEPT];
    takenCount = takenCount + 1;
    return true;
}

// Forgets every change so far.
static void forget() {
    takenCount = seenCount;
}

// Asks for a step, then waits for the change it brings on the pins in mask, toward the level
// wanted. Fails the test and returns false when it does not come.
static bool await(const char* text, uint16_t mask, bool low, Seen& s) {
    forget();
    test::step(text);
    const uint32_t t0 = millis();
    while (millis() - t0 < STEP_TIMEOUT_MS) {
        if (next(s, STEP_TIMEOUT_MS) && (s.changed & mask) != 0 &&
            ((s.levels & mask) == 0) == low) {
            return true;
        }
    }
    char seenText[TEXT];
    snprintf(seenText, sizeof seenText, "no change on pins 0x%04x", mask);
    test::fail(seenText, low ? "the pins low" : "the pins high");
    return false;
}

// Reads one configuration register back, and gets whether it holds the value wanted.
static bool holds(ConfigReads& chip, io::I2cTransfer& read, uint8_t wanted, const char* name) {
    chip.value = uint8_t(~wanted);
    const uint32_t errors = io::wireBus.requestAndWait(read);
    if (errors != 0 || chip.value != wanted) {
        char text[TEXT];
        char want[TEXT];
        snprintf(text, sizeof text, "%s 0x%02x, error flags 0x%08lx", name, chip.value, errors);
        snprintf(want, sizeof want, "0x%02x without an error", wanted);
        test::fail(text, want);
        return false;
    }
    return true;
}

// Gets whether a chip's IOCON, GPPU and GPINTEN hold what the set-up wrote.
static bool configured(ConfigReads& chip) {
    return holds(chip, chip.config, ODR, "IOCON") && holds(chip, chip.pullUps, EVERY_PIN, "GPPU") &&
           holds(chip, chip.interruptsOn, EVERY_PIN, "GPINTEN");
}

static void testRegisters() {
    if (!ready()) {
        return;
    }
    if (!configured(firstChip) || (expander.fitted(1) && !configured(secondChip))) {
        return;
    }
    Serial.printf("second MCP23008 %s\n", expander.fitted(1) ? "fitted" : "not fitted");
    // Both chips drive INT open-drain, so the pin's pull-up holds it high.
    const uint32_t pad = *portControlRegister(INT_PIN);
    if ((pad & IOMUXC_PAD_PKE) == 0 || (pad & IOMUXC_PAD_PUE) == 0) {
        char text[TEXT];
        snprintf(text, sizeof text, "INT pad 0x%08lx", pad);
        test::fail(text, "PKE and PUE set, the pull-up");
        return;
    }
    if (digitalReadFast(INT_PIN) != HIGH) {
        test::fail("INT low", "high");
        return;
    }
    // The pin's GPIO: IMR enables the interrupt, EDGE_SEL is clear, and ICR picks the falling edge.
    const auto* gpio = reinterpret_cast<const volatile IMXRT_GPIO_t*>(portOutputRegister(INT_PIN));
    const uint32_t mask = digitalPinToBitMask(INT_PIN);
    const uint32_t bit = __builtin_ctz(mask);
    const uint32_t icr =
        (bit < ICR_PINS ? gpio->ICR1 : gpio->ICR2) >> ((bit % ICR_PINS) * ICR_BITS) & ICR_MASK;
    if ((gpio->IMR & mask) == 0 || (gpio->EDGE_SEL & mask) != 0 || icr != ICR_FALLING) {
        char text[TEXT];
        snprintf(text, sizeof text, "IMR 0x%08lx, EDGE_SEL 0x%08lx, ICR %lu", gpio->IMR,
                 gpio->EDGE_SEL, icr);
        test::fail(text, "the pin's bit in IMR, none in EDGE_SEL, ICR 3");
        return;
    }
    if (expander.levels() != EVERY_PIN_OF_BOTH) {
        char text[TEXT];
        snprintf(text, sizeof text, "levels 0x%04x", expander.levels());
        test::fail(text, "0xffff with no pin pulled low");
        return;
    }
    // The driver tick reads the pins every POLL_US, and no change comes of it.
    forget();
    for (uint32_t i = 0; i < POLLS; ++i) {
        delay(io::PortExpander::POLL_US / 1000);
        const uint32_t sinceUs = nowUs() - expander.lastReadUs();
        if (sinceUs > io::PortExpander::POLL_US + POLL_SLACK_US) {
            char text[TEXT];
            snprintf(text, sizeof text, "the last working read %lu us ago", sinceUs);
            test::fail(text, "a read every 100 ms");
            return;
        }
    }
    Seen s;
    if (next(s, 0) || expander.errors() != 0) {
        test::fail("a change or a failed read", "neither");
        return;
    }
    test::pass();
}

static void testChanges() {
    if (!ready()) {
        return;
    }
    char text[TEXT];
    const uint8_t pins = expander.fitted(1) ? io::PortExpander::PINS : CHIP_PINS;
    for (uint8_t i = 0; i < pins; ++i) {
        const uint16_t bit = uint16_t(1u << i);
        Seen s;
        snprintf(text, sizeof text, "pull E-%u low with the wire and hold it", i + 1);
        if (!await(text, bit, true, s)) {
            return;
        }
        delay(SETTLE_MS);
        if ((expander.levels() & bit) != 0) {
            snprintf(text, sizeof text, "levels 0x%04x with E-%u pulled low", expander.levels(),
                     i + 1);
            test::fail(text, "the pin's bit clear");
            return;
        }
        snprintf(text, sizeof text, "let E-%u go", i + 1);
        if (!await(text, bit, false, s)) {
            return;
        }
        Serial.printf("E-%u: low and high again\n", i + 1);
    }
    test::pass();
}

static void testTogether() {
    if (!ready()) {
        return;
    }
    // A change that names both pins, or two changes close behind each other, show both.
    const uint8_t both = 0x03;
    forget();
    test::step("pull E-1 and E-2 low at the same moment with one wire across both, then let go");
    uint8_t got = 0;
    const uint32_t t0 = millis();
    Seen s;
    while (got != both && millis() - t0 < STEP_TIMEOUT_MS) {
        if (next(s, STEP_TIMEOUT_MS) && (s.levels & both) == 0) {
            got = uint8_t(got | (s.changed & both));
        }
    }
    if (got != both) {
        char text[TEXT];
        snprintf(text, sizeof text, "changes on 0x%02x with both low", got);
        test::fail(text, "0x03");
        return;
    }
    test::pass();
}

// Waits up to ms for INT to fall, and gets nowUs() when it did, or 0 when it did not.
FASTRUN static uint32_t awaitFall(uint32_t ms) {
    const uint32_t t0 = millis();
    while (digitalReadFast(INT_PIN) == HIGH) {
        if (millis() - t0 >= ms) {
            return 0;
        }
    }
    return nowUs();
}

static void testFailedRead() {
    if (!ready()) {
        return;
    }
    forget();
    test::step("hold SDA at GND with a wire, pull E-1 low with another, then let SDA go");
    // The test watches INT itself, to know when it fell.
    const uint32_t fellUs = awaitFall(STEP_TIMEOUT_MS);
    if (fellUs == 0) {
        test::fail("INT never fell", "a fall as E-1 goes low");
        return;
    }
    Seen s;
    if (!next(s, STEP_TIMEOUT_MS) || (s.changed & 0x01) == 0 || (s.levels & 0x01) != 0) {
        test::fail("no change of E-1 to low", "one after SDA is free");
        return;
    }
    const uint32_t arrivedUs = nowUs();
    const int32_t offUs = int32_t(s.timeUs - fellUs);
    char text[TEXT];
    if (offUs > int32_t(FALL_SLACK_US) || -offUs > int32_t(FALL_SLACK_US)) {
        snprintf(text, sizeof text, "the change stamped %ld us from the fall", offUs);
        test::fail(text, "within 2000 us");
        return;
    }
    if (arrivedUs - fellUs < DELAYED_US || expander.errors() == 0) {
        snprintf(text, sizeof text, "arrived %lu us after the fall, error flags 0x%08lx",
                 arrivedUs - fellUs, expander.errors());
        test::fail(text, "a failed read first, then the change");
        return;
    }
    Serial.printf("the change arrived %lu us after INT fell\n", arrivedUs - fellUs);
    test::pass();
}

static void testRestart() {
    if (!ready()) {
        return;
    }
    Seen s;
    if (!await("pull E-1 low with the wire and hold it", 0x01, true, s)) {
        return;
    }
    delay(SETTLE_MS);
    // Without the bus's interrupt no read runs, so the next change leaves INT low.
    NVIC_DISABLE_IRQ(IRQ_LPI2C1);
    test::step("let E-1 go");
    const uint32_t t0 = millis();
    while (digitalReadFast(INT_PIN) == HIGH) {
        if (millis() - t0 >= STEP_TIMEOUT_MS) {
            NVIC_ENABLE_IRQ(IRQ_LPI2C1);
            test::fail("INT stayed high", "low once E-1 is free");
            return;
        }
    }
    test::restart();
}

static void resumeRestart() {
    pinMode(INT_PIN, INPUT);
    if (digitalReadFast(INT_PIN) != LOW) {
        test::fail("INT high after the restart", "low, as the restart left it");
        return;
    }
    if (!ready()) {
        return;
    }
    if (digitalReadFast(INT_PIN) != HIGH || (expander.levels() & 0x01) == 0) {
        char text[TEXT];
        snprintf(text, sizeof text, "INT %d, levels 0x%04x", digitalReadFast(INT_PIN),
                 expander.levels());
        test::fail(text, "INT high and E-1 high once attach() has returned");
        return;
    }
    Seen s;
    if (!await("pull E-1 low again, then let it go", 0x01, true, s)) {
        return;
    }
    test::pass();
}

static void testTaken() {
    if (!ready()) {
        return;
    }
    if (expander.attach(0x01, [](uint16_t, uint16_t, uint32_t) {})) {
        test::fail("a second attach() true", "false for a held pin");
        return;
    }
    if (!holds(firstChip, firstChip.pullUps, EVERY_PIN, "GPPU")) {
        return;
    }
    // The first listener still hears the regular reads, which find no change, and fails none.
    const uint32_t before = expander.lastReadUs();
    delay(2 * io::PortExpander::POLL_US / 1000);
    if (expander.lastReadUs() == before || expander.errors() != 0) {
        test::fail("no working read after the refusal", "a read every 100 ms");
        return;
    }
    test::pass();
}

static const Test TESTS[] = {
    {"port-expander.registers", RunsOn::TEENSY, LIMIT_S, LIMIT_S, testRegisters, nullptr},
    {"port-expander.changes", RunsOn::BENCH, BENCH_LIMIT_S, BENCH_LIMIT_S, testChanges, nullptr},
    {"port-expander.together", RunsOn::BENCH, BENCH_LIMIT_S, BENCH_LIMIT_S, testTogether, nullptr},
    {"port-expander.failed-read", RunsOn::BENCH, BENCH_LIMIT_S, BENCH_LIMIT_S, testFailedRead,
     nullptr},
    {"port-expander.restart", RunsOn::BENCH, BENCH_LIMIT_S, BENCH_LIMIT_S, testRestart,
     resumeRestart},
    {"port-expander.taken", RunsOn::TEENSY, LIMIT_S, LIMIT_S, testTaken, nullptr},
};

extern const Program PORT_EXPANDER = {TESTS, sizeof TESTS / sizeof TESTS[0]};
