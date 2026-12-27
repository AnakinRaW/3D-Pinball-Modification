// Tests on the Teensy whether the port expander sets the MCP23008 chips up and hands a listener
// every change of their pins, with the moment INT fell.
//
//   registers    the first attach() makes INT open-drain and switches every pull-up and
//                interrupt on at each chip that answers, arms INT with its pull-up on the
//                falling edge and reads the pins every 100 ms
//   changes      pulling each pin of every chip that answers low and letting it go reaches the
//                listener, and levels() keeps the pin's level (asks at the bench)
//   together     two pins pulled low at once both reach the listener (asks at the bench)
//   restart      an INT left low across a restart of the Teensy is high once attach() has returned
//                (asks at the bench)
//   taken        a second listener on a held pin is refused, and the first keeps its changes
//
// Wiring: the port expander board on Wire2 and on INT, as pin-assignment.md gives it. A pin is
// pulled low with a jumper wire to GND on the port expander board, and a step waits until the
// wire's contact has come to rest. Each MCP23008 is checked where it answers, and a test that needs
// the first chip skips without it. A test without an answer at either address skips. The listener
// holds every pin, so no driver of the firmware takes them.

#include <Arduino.h>
#include "core/pins.h"
#include "core/clock.h"
#include "drivers/driver-base.h"
#include "io/i2c-bus.h"
#include "io/port-expander.h"
#include "test-drivers.h"
#include "test-harness.h"

constexpr uint8_t ADDRESS = 0x20;   // port-expander design: A0 to A2 at GND
constexpr uint8_t SECOND = 0x21;    // port-expander design: the second chip's A0 at VDD
constexpr uint8_t IOCON = 0x05;     // DS20001919F, Table 1-2
constexpr uint8_t GPINTEN = 0x02;   // DS20001919F, Table 1-2
constexpr uint8_t GPPU = 0x06;      // DS20001919F, Table 1-2
constexpr uint8_t ODR = 0x04;       // DS20001919F, Register 1-6
constexpr uint8_t EVERY_PIN = 0xFF;
constexpr uint16_t EVERY_PIN_OF_BOTH = 0xFFFF;
/// RM GPIO, ICR1 and ICR2: two bits for each pin, 3 for an interrupt on the falling edge
constexpr uint32_t ICR_FALLING = 3;
constexpr uint32_t ICR_MASK = 3;
constexpr uint32_t ICR_PINS = 16;   // the pins ICR1 holds
constexpr uint32_t ICR_BITS = 2;
constexpr uint32_t POLLS = 3;                 // registers: the regular reads watched
constexpr uint32_t POLL_SLACK_US = 20000;     // registers: a read requested by the tick and its run
constexpr uint32_t STEP_TIMEOUT_MS = 60000;   // the time a person has for each step
constexpr uint32_t STEADY_MS = 250;           // a level kept across two regular reads and more
constexpr uint32_t STEADY_WAIT_MS = 2000;     // a jumper wire's bounce comes to rest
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
static io::I2cTransfer probeFirst(ADDRESS, nullptr, 0, nullptr, 0, {});
static io::I2cTransfer probeSecond(SECOND, nullptr, 0, nullptr, 0, {});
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
    if (io::wire2Bus.requestAndWait(probeFirst) != 0 &&
        io::wire2Bus.requestAndWait(probeSecond) != 0) {
        test::skip("no MCP23008 answers at 0x20 or 0x21 on Wire2");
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

// Gets whether levels() shows every pin in mask at the level wanted.
static bool at(uint16_t mask, bool low) {
    const uint16_t levels = uint16_t(expander.levels() & mask);
    return low ? levels == 0 : levels == mask;
}

// Waits up to STEADY_WAIT_MS until levels() keeps every pin in mask at the level wanted for
// STEADY_MS, and gets whether it did.
static bool steady(uint16_t mask, bool low) {
    const uint32_t t0 = millis();
    uint32_t sinceMs = t0;
    while (millis() - t0 < STEADY_WAIT_MS) {
        const uint32_t nowMs = millis();
        if (!at(mask, low)) {
            sinceMs = nowMs;
        } else if (nowMs - sinceMs >= STEADY_MS) {
            return true;
        }
        delay(1);
    }
    return false;
}

// Asks for a step, then waits for a change on the pins in mask toward the level wanted, and for
// levels() to keep that level. A contact that bounces or drops out only makes the step wait.
// Fails the test and returns false when the step's time runs out.
static bool await(const char* text, uint16_t mask, bool low, Seen& s) {
    forget();
    test::step(text);
    bool changed = false;
    const uint32_t t0 = millis();
    while (millis() - t0 < STEP_TIMEOUT_MS) {
        Seen n;
        if (next(n, 1) && (n.changed & mask) != 0 && ((n.levels & mask) == 0) == low) {
            s = n;
            changed = true;
        }
        if (changed && steady(mask, low)) {
            return true;
        }
    }
    char seenText[TEXT];
    snprintf(seenText, sizeof seenText,
             changed ? "pins 0x%04x changed but never kept the level" : "no change on pins 0x%04x",
             mask);
    test::fail(seenText, low ? "the pins low" : "the pins high");
    return false;
}

// Gets the first chip that answered at the set-up.
static uint8_t answering() {
    return expander.fitted(0) ? 0 : 1;
}

// Skips the test where the first chip, which carries E-1 and E-2, does not answer, and gets whether
// it answers.
static bool firstFitted() {
    if (!expander.fitted(0)) {
        test::skip("no MCP23008 answers at 0x20 on Wire2");
        return false;
    }
    return true;
}

// Reads one configuration register back, and gets whether it holds the value wanted.
static bool holds(ConfigReads& chip, io::I2cTransfer& read, uint8_t wanted, const char* name) {
    chip.value = uint8_t(~wanted);
    const uint32_t errors = io::wire2Bus.requestAndWait(read);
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
    if ((expander.fitted(0) && !configured(firstChip)) ||
        (expander.fitted(1) && !configured(secondChip))) {
        return;
    }
    Serial.printf("first MCP23008 %s, second %s\n", expander.fitted(0) ? "fitted" : "not fitted",
                  expander.fitted(1) ? "fitted" : "not fitted");
    // Both chips drive INT open-drain, so the pin's pull-up holds it high.
    const uint32_t pad = *portControlRegister(pins::EXPANDER_INT);
    if ((pad & IOMUXC_PAD_PKE) == 0 || (pad & IOMUXC_PAD_PUE) == 0) {
        char text[TEXT];
        snprintf(text, sizeof text, "INT pad 0x%08lx", pad);
        test::fail(text, "PKE and PUE set, the pull-up");
        return;
    }
    if (digitalReadFast(pins::EXPANDER_INT) != HIGH) {
        test::fail("INT low", "high");
        return;
    }
    // The pin's GPIO: IMR enables the interrupt, EDGE_SEL is clear, and ICR picks the falling edge.
    const auto* gpio =
        reinterpret_cast<const volatile IMXRT_GPIO_t*>(portOutputRegister(pins::EXPANDER_INT));
    const uint32_t mask = digitalPinToBitMask(pins::EXPANDER_INT);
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
        const uint32_t sinceUs = nowUs() - expander.lastReadUs(answering());
        if (sinceUs > io::PortExpander::POLL_US + POLL_SLACK_US) {
            char text[TEXT];
            snprintf(text, sizeof text, "the last working read %lu us ago", sinceUs);
            test::fail(text, "a read every 100 ms");
            return;
        }
    }
    Seen s;
    if (next(s, 0) || expander.errors(answering()) != 0) {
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
    for (uint8_t i = 0; i < io::PortExpander::PINS; ++i) {
        const uint16_t bit = uint16_t(1u << i);
        if (!expander.fittedFor(bit)) {
            continue;
        }
        Seen s;
        // A pin left low, such as by a closed switch, has to rise before it can be pulled low.
        if (at(bit, true)) {
            snprintf(text, sizeof text, "E-%u reads low: take its jumper wire off or open it",
                     i + 1);
            if (!await(text, bit, false, s)) {
                return;
            }
        }
        snprintf(text, sizeof text, "connect E-%u to GND with a jumper wire and leave it", i + 1);
        if (!await(text, bit, true, s)) {
            return;
        }
        snprintf(text, sizeof text, "take the jumper wire off E-%u", i + 1);
        if (!await(text, bit, false, s)) {
            return;
        }
        Serial.printf("E-%u: low and high again\n", i + 1);
    }
    test::pass();
}

static void testTogether() {
    if (!ready() || !firstFitted()) {
        return;
    }
    // A change that names both pins, or two changes close behind each other, show both.
    const uint8_t both = 0x03;
    forget();
    test::step("connect E-1 and E-2 to GND at the same moment, such as with a screwdriver blade "
               "across GND, E-1 and E-2, then take it off");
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

static void testRestart() {
    if (!ready() || !firstFitted()) {
        return;
    }
    Seen s;
    if (at(0x01, true) && !await("E-1 reads low: take its jumper wire off", 0x01, false, s)) {
        return;
    }
    if (!await("connect E-1 to GND with a jumper wire and leave it", 0x01, true, s)) {
        return;
    }
    // Without the bus's interrupt no read runs, so the next change leaves INT low.
    NVIC_DISABLE_IRQ(IRQ_LPI2C4);
    test::step("take the jumper wire off E-1");
    const uint32_t t0 = millis();
    while (digitalReadFast(pins::EXPANDER_INT) == HIGH) {
        if (millis() - t0 >= STEP_TIMEOUT_MS) {
            NVIC_ENABLE_IRQ(IRQ_LPI2C4);
            test::fail("INT stayed high", "low once E-1 is free");
            return;
        }
    }
    test::restart();
}

static void resumeRestart() {
    pinMode(pins::EXPANDER_INT, INPUT);
    if (digitalReadFast(pins::EXPANDER_INT) != LOW) {
        test::fail("INT high after the restart", "low, as the restart left it");
        return;
    }
    if (!ready()) {
        return;
    }
    const int intLevel = digitalReadFast(pins::EXPANDER_INT);
    // A wire that still bounced at the restart has come to rest at the regular read after it.
    if (intLevel != HIGH || !steady(0x01, false)) {
        char text[TEXT];
        snprintf(text, sizeof text, "INT %d, levels 0x%04x", intLevel, expander.levels());
        test::fail(text, "INT high and E-1 high once attach() has returned");
        return;
    }
    Seen s;
    if (!await("connect E-1 to GND again and leave it", 0x01, true, s)) {
        return;
    }
    if (!await("take the jumper wire off E-1", 0x01, false, s)) {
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
    ConfigReads& chip = answering() == 0 ? firstChip : secondChip;
    if (!holds(chip, chip.pullUps, EVERY_PIN, "GPPU")) {
        return;
    }
    // The first listener still hears the regular reads, which find no change, and fails none.
    const uint32_t before = expander.lastReadUs(answering());
    delay(2 * io::PortExpander::POLL_US / 1000);
    if (expander.lastReadUs(answering()) == before || expander.errors(answering()) != 0) {
        test::fail("no working read after the refusal", "a read every 100 ms");
        return;
    }
    test::pass();
}

static const Test TESTS[] = {
    {"port-expander.registers", RunsOn::TEENSY, LIMIT_S, LIMIT_S, testRegisters, nullptr},
    {"port-expander.changes", RunsOn::BENCH, BENCH_LIMIT_S, BENCH_LIMIT_S, testChanges, nullptr},
    {"port-expander.together", RunsOn::BENCH, BENCH_LIMIT_S, BENCH_LIMIT_S, testTogether, nullptr},
    {"port-expander.restart", RunsOn::BENCH, BENCH_LIMIT_S, BENCH_LIMIT_S, testRestart,
     resumeRestart},
    {"port-expander.taken", RunsOn::TEENSY, LIMIT_S, LIMIT_S, testTaken, nullptr},
};

extern const Program PORT_EXPANDER = {TESTS, sizeof TESTS / sizeof TESTS[0]};
