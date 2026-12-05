// Tests on the Teensy whether the solenoid driver sets its pins up, ends every pull inside its
// limits and turns a person's closings of the contacts into pulls and SOLENOID_HIT.
//
//   pins         begin() leaves the trigger pins low outputs and the sense pins inputs with
//                hysteresis, without pull-up or keeper, and with an interrupt on both edges
//   pull-length  every pull of every coil lasts from one tick period short of its default pull
//                up to that pull plus LATE_US, read back from the trigger pin
//   cool-down    fire() is refused during the pull and the cool-down, and taken right after it
//   hit          each contact closed once kicks its coil, as the person confirms, and gives one
//                SOLENOID_HIT with its number (asks at the bench)
//   held         a held contact fires once, and every later hit follows an opening of COOL_US
//                (asks at the bench)
//   disarmed     disarmed contacts fire nothing, and fire() still kicks the scoop, as the person
//                confirms (asks at the bench)
//   failed       a contact held closed is reported failed after FAIL_MS, and recovered once open
//                (asks at the bench)
//
// Wiring: pins, pull-length and cool-down need the trigger and sense pins to the coil board and the
// sense board, with the coils disconnected, so a pull shows on its trigger pin alone. The bench
// tests need the coils and their 5 V supply connected as well, so a person sees each kick, and the
// foil wire and the three shell wires of J-M, whose ends a person touches together. begin() pulls
// every trigger pin once.
//
// Before begin(), each test checks that both boards are connected and skips where one is missing.
// With the pad's 100 kΩ pull-up on, a trigger pin reads low through the coil board's gate resistor
// and gate pull-down, which needs the coil board's ground joined to the Teensy's. A sense pin reads
// low through the sense board's series resistor and pull-down. A missing board leaves the pin
// high. A contact closed at the start reads high as well. The driver publishes into the
// firmware's events, and the firmware's device monitor watches it.

#include <Arduino.h>
#include "core/clock.h"
#include "core/device-monitor.h"
#include "core/event-queue.h"
#include "drivers/solenoid-driver.h"
#include "test-drivers.h"
#include "test-harness.h"

constexpr uint8_t TRIGGER_PINS[] = {40, 41, 30, 37};   // pin-assignment.md: Solenoid trigger 1 to 4
constexpr uint8_t SENSE_PINS[] = {36, 35, 34};         // pin-assignment.md: Solenoid sense 1 to 3
constexpr uint8_t COILS = SolenoidDriver::COILS;
constexpr uint8_t SENSES = SolenoidDriver::SENSES;
constexpr uint32_t US_PER_MS = 1000;
constexpr uint32_t BUMPER_US = SolenoidDriver::PULL_BUMPER_MS * US_PER_MS;
// each coil's default pull: the three bumpers and the scoop
constexpr uint32_t DEFAULT_US[] = {BUMPER_US, BUMPER_US, BUMPER_US,
                                   SolenoidDriver::PULL_SCOOP_MS * US_PER_MS};
constexpr uint32_t COOL_US = SolenoidDriver::COOL_US;
// cool-down: how far before and after its end the cool-down is tried, far more than polling the
// pin takes
constexpr uint32_t EDGE_US = 100;
constexpr uint32_t MS_PER_S = 1000;
constexpr uint32_t PULLS_QUICK = 4;        // pull-length: pulls of each coil in a quick run
constexpr uint32_t PULLS_SOAK = 250;       // pull-length: pulls of each coil in a soak run
constexpr uint32_t OFF_WAIT_US = 250000;   // longer than every pull, past which a coil counts stuck
constexpr uint32_t AFTER_MS = 2000;        // hit, disarmed: the wait for an extra event at the end
constexpr uint32_t WATCH_MS = 20000;   // held: how long the taps are watched after the first hit
constexpr uint32_t HOLD_S = 3;         // held, failed: longer than SolenoidDriver::FAIL_MS
constexpr uint32_t TAPS = 10;          // held: the taps after the hold
constexpr uint32_t STEP_TIMEOUT_MS = 120000;
// failed: the monitor's 100 ms check and a contact that bounces as it closes
constexpr uint32_t FAULT_SLACK_MS = 1000;
constexpr uint32_t TEENSY_LIMIT_S = 10;
constexpr uint32_t SOAK_LIMIT_S = 120;
constexpr uint32_t BENCH_LIMIT_S = 300;
constexpr size_t TEXT = 96;
// the presence check: the 100 kΩ pull-up, which sources 48 µA at most into a pin at 0 V
// (IMXRT1060CEC, RPU_100K). Through the coil board's 11.2 kΩ to ground that gives 0.54 V at most,
// through the sense board's 20 kΩ 0.96 V, both under VIL, 0.3 × 3.3 V = 0.99 V (IMXRT1060CEC, VIL).
// The sense margin is thin at the sheet's largest current, and a false miss only skips.
constexpr uint32_t PULL_UP_100K = 2;   // PJRC imxrt.h: PUS(2) selects the 100 kΩ pull-up
// past the gate node's 20 µs and early in the sense filter's 1 ms, which keeps a sense pin lower
constexpr uint32_t PRESENCE_SETTLE_MS = 1;
// hit, disarmed: the coils by number, as the playfield drawing names their parts
constexpr const char* COIL_NAMES[] = {"bumper-1", "bumper-2", "bumper-3", "the scoop"};

using test::solenoids;
static bool begun = false;
static bool watched = false;

// Gets whether a pin reads low with the pad's 100 kΩ pull-up on, as a board's resistors to ground
// hold it. The pin is a plain input afterwards.
static bool pulledLow(uint8_t pin) {
    pinMode(pin, INPUT);
    *portControlRegister(pin) =
        IOMUXC_PAD_PKE | IOMUXC_PAD_PUE | IOMUXC_PAD_PUS(PULL_UP_100K) | IOMUXC_PAD_HYS;
    delay(PRESENCE_SETTLE_MS);
    const bool low = digitalReadFast(pin) == LOW;
    pinMode(pin, INPUT);
    return low;
}

// Gets whether the coil board and the sense board are connected, and skips the test where one is
// missing.
static bool boardsPresent() {
    for (const uint8_t pin : TRIGGER_PINS) {
        if (!pulledLow(pin)) {
            test::skip(
                "no coil board on the trigger pins, or its ground not joined to the Teensy's");
            return false;
        }
    }
    for (const uint8_t pin : SENSE_PINS) {
        if (!pulledLow(pin)) {
            test::skip("no sense board on the sense pins, or a contact closed");
            return false;
        }
    }
    return true;
}

// Begins the driver once after the start where both boards are connected, and fails the test where
// begin() fails.
static bool ready() {
    if (!begun) {
        if (!boardsPresent()) {
            return false;
        }
        begun = solenoids.begin();
        if (!begun) {
            test::fail("begin() false", "true");
        }
    }
    return begun;
}

// Empties the events.
static void drain() {
    DriverEvent e;
    while (events.read(&e, 1) == 1) {
    }
}

// Asks the person whether a coil kicked, and gets whether the answer was yes. Fails the test on no
// and skips it without an answer.
static bool kicked(uint8_t coil) {
    char question[TEXT];
    snprintf(question, sizeof question, "Did %s kick?", COIL_NAMES[coil]);
    switch (test::ask(question, STEP_TIMEOUT_MS)) {
    case test::Answer::YES:
        return true;
    case test::Answer::NO:
        test::fail("n", "y");
        return false;
    case test::Answer::NONE:
        test::skip("no answer");
        return false;
    }
    return false;
}

// Waits up to ms for the next SOLENOID_HIT, and gets whether it came.
static bool nextHit(DriverEvent& e, uint32_t ms) {
    const uint32_t t0 = millis();
    while (millis() - t0 < ms) {
        if (events.read(&e, 1) == 1 && e.type == DriverEventType::SOLENOID_HIT) {
            return true;
        }
        delay(1);
    }
    return false;
}

// Waits up to ms for the monitor's next event about the solenoids, and gets whether it came.
static bool nextFault(DriverEvent& e, uint32_t ms) {
    const uint32_t t0 = millis();
    while (millis() - t0 < ms) {
        if (events.read(&e, 1) == 1 && faultDevice(e.source) == Device::SOLENOIDS) {
            return true;
        }
        delay(1);
    }
    return false;
}

// Gets how long a coil's trigger pin stays high from startUs on, 0 where it is still high after
// OFF_WAIT_US.
FASTRUN static uint32_t pinHighUs(uint8_t coil, uint32_t startUs) {
    while (digitalReadFast(TRIGGER_PINS[coil]) == HIGH) {
        if (elapsedUs(startUs, OFF_WAIT_US)) {
            return 0;
        }
    }
    return nowUs() - startUs;
}

static void testPins() {
    if (!ready()) {
        return;
    }
    char seen[TEXT];
    for (const uint8_t pin : TRIGGER_PINS) {
        // The pin's GPIO: GDIR makes it an output, and DR holds the level it drives.
        const auto* gpio = reinterpret_cast<const volatile IMXRT_GPIO_t*>(portOutputRegister(pin));
        const uint32_t mask = digitalPinToBitMask(pin);
        if ((gpio->GDIR & mask) == 0 || (gpio->DR & mask) != 0 || digitalReadFast(pin) != LOW) {
            snprintf(seen, sizeof seen, "pin %u: GDIR 0x%08lx, DR 0x%08lx", pin, gpio->GDIR,
                     gpio->DR);
            test::fail(seen, "an output driven low");
            return;
        }
    }
    for (const uint8_t pin : SENSE_PINS) {
        const uint32_t pad = *portControlRegister(pin);
        if ((pad & IOMUXC_PAD_HYS) == 0 || (pad & (IOMUXC_PAD_PKE | IOMUXC_PAD_PUE)) != 0) {
            snprintf(seen, sizeof seen, "pin %u: pad 0x%08lx", pin, pad);
            test::fail(seen, "HYS set, PKE and PUE clear");
            return;
        }
        // IMR enables the pin's interrupt, and EDGE_SEL makes it fire on both edges.
        const auto* gpio = reinterpret_cast<const volatile IMXRT_GPIO_t*>(portOutputRegister(pin));
        const uint32_t mask = digitalPinToBitMask(pin);
        if ((gpio->IMR & mask) == 0 || (gpio->EDGE_SEL & mask) == 0) {
            snprintf(seen, sizeof seen, "pin %u: IMR 0x%08lx, EDGE_SEL 0x%08lx", pin, gpio->IMR,
                     gpio->EDGE_SEL);
            test::fail(seen, "the pin's bit set in both");
            return;
        }
    }
    for (uint8_t s = 0; s < SENSES; ++s) {
        if (solenoids.ballOn(s) != (digitalReadFast(SENSE_PINS[s]) == HIGH)) {
            test::fail("ballOn() differs from the pin", "ballOn() true where the pin reads HIGH");
            return;
        }
    }
    test::pass();
}

static void testPullLength() {
    if (!ready()) {
        return;
    }
    const uint32_t pulls = test::soak() ? PULLS_SOAK : PULLS_QUICK;
    char seen[TEXT];
    char wanted[TEXT];
    for (uint32_t i = 0; i < pulls; ++i) {
        for (uint8_t c = 0; c < COILS; ++c) {
            // Each pull starts at another point of the tick's period.
            delayMicroseconds(COOL_US + (i * DriverTick::PERIOD_US / pulls));
            const uint32_t startUs = nowUs();
            if (!solenoids.fire(c)) {
                snprintf(seen, sizeof seen, "fire(%u) false after the cool-down", c);
                test::fail(seen, "true");
                return;
            }
            const uint32_t highUs = pinHighUs(c, startUs);
            if (highUs == 0) {
                snprintf(seen, sizeof seen, "coil %u still on after %lu us", c, OFF_WAIT_US);
                test::fail(seen, "off");
                return;
            }
            if (highUs + DriverTick::PERIOD_US < DEFAULT_US[c] ||
                highUs > DEFAULT_US[c] + SolenoidDriver::LATE_US) {
                snprintf(seen, sizeof seen, "coil %u pulled %lu us", c, highUs);
                snprintf(wanted, sizeof wanted, "%lu to %lu us",
                         DEFAULT_US[c] - DriverTick::PERIOD_US,
                         DEFAULT_US[c] + SolenoidDriver::LATE_US);
                test::fail(seen, wanted);
                return;
            }
            if (solenoids.overdue() != 0) {
                test::fail("overdue() not 0 after the pull", "0");
                return;
            }
        }
    }
    test::pass();
}

static void testCoolDown() {
    if (!ready()) {
        return;
    }
    char seen[TEXT];
    for (uint8_t c = 0; c < COILS; ++c) {
        delayMicroseconds(COOL_US);
        const uint32_t startUs = nowUs();
        if (!solenoids.fire(c)) {
            test::fail("fire() false after the cool-down", "true");
            return;
        }
        if (solenoids.fire(c)) {
            snprintf(seen, sizeof seen, "fire(%u) true during the pull", c);
            test::fail(seen, "false");
            return;
        }
        if (pinHighUs(c, startUs) == 0) {
            test::fail("the coil still on", "off");
            return;
        }
        // The pin went low a moment ago, and the cool-down counts from then.
        const uint32_t offUs = nowUs();
        delayMicroseconds(COOL_US - EDGE_US);
        if (solenoids.fire(c)) {
            snprintf(seen, sizeof seen, "fire(%u) true %lu us after the pull", c, nowUs() - offUs);
            test::fail(seen, "false during the cool-down");
            return;
        }
        delayMicroseconds(2 * EDGE_US);
        if (!solenoids.fire(c)) {
            snprintf(seen, sizeof seen, "fire(%u) false right after the cool-down", c);
            test::fail(seen, "true");
            return;
        }
        if (pinHighUs(c, nowUs()) == 0) {
            test::fail("the coil still on", "off");
            return;
        }
    }
    test::pass();
}

static void testHit() {
    if (!ready()) {
        return;
    }
    solenoids.arm(true);
    drain();
    char text[TEXT];
    char wanted[TEXT];
    for (uint8_t s = 0; s < SENSES; ++s) {
        snprintf(text, sizeof text, "touch the foil wire to shell wire %u once", s + 1);
        test::step(text);
        DriverEvent e;
        if (!nextHit(e, STEP_TIMEOUT_MS) || e.source != s) {
            snprintf(text, sizeof text, "no SOLENOID_HIT from solenoid %u", s);
            snprintf(wanted, sizeof wanted, "one from solenoid %u", s);
            test::fail(text, wanted);
            solenoids.arm(false);
            return;
        }
        // The person may still hold the wires together: one closing gives one hit.
        while (solenoids.ballOn(s)) {
            delay(1);
        }
        if (nextHit(e, AFTER_MS)) {
            snprintf(text, sizeof text, "a second SOLENOID_HIT from solenoid %u", e.source);
            test::fail(text, "none");
            solenoids.arm(false);
            return;
        }
        if (!kicked(s)) {
            solenoids.arm(false);
            return;
        }
    }
    solenoids.arm(false);
    test::pass();
}

static void testHeld() {
    if (!ready()) {
        return;
    }
    solenoids.arm(true);
    drain();
    char text[TEXT];
    snprintf(text, sizeof text,
             "hold the foil wire on shell wire 1 for %lu s, then tap it %lu times quickly", HOLD_S,
             TAPS);
    test::step(text);
    // The contact's openings come from polling, which can miss a short closing. An opening it
    // reports is then longer than the real one, so the check never fails a good driver.
    bool on = solenoids.ballOn(0);
    uint32_t openedUs = nowUs() - COOL_US;
    uint32_t hits = 0;
    uint32_t heldHits = 0;
    uint32_t firstMs = 0;
    const uint32_t t0 = millis();
    while (hits == 0 ? millis() - t0 < STEP_TIMEOUT_MS : millis() - firstMs < WATCH_MS) {
        const bool now = solenoids.ballOn(0);
        if (on && !now) {
            openedUs = nowUs();
        }
        on = now;
        DriverEvent e;
        if (events.read(&e, 1) != 1 || e.type != DriverEventType::SOLENOID_HIT) {
            continue;
        }
        if (e.source != 0) {
            snprintf(text, sizeof text, "a SOLENOID_HIT from solenoid %u", e.source);
            test::fail(text, "solenoid 0 alone");
            solenoids.arm(false);
            return;
        }
        const uint32_t openUs = e.time - openedUs;
        if (hits > 0 && openUs < COOL_US) {
            snprintf(text, sizeof text, "a hit after an opening of %lu us", openUs);
            test::fail(text, "openings of COOL_US or more");
            solenoids.arm(false);
            return;
        }
        hits = hits + 1;
        if (hits == 1) {
            // The hold: the contact stays closed for HOLD_S, and no further hit may come.
            firstMs = millis();
            while (solenoids.ballOn(0) && millis() - firstMs < HOLD_S * MS_PER_S) {
                if (events.read(&e, 1) == 1 && e.type == DriverEventType::SOLENOID_HIT) {
                    heldHits = heldHits + 1;
                }
            }
            on = true;
        }
    }
    solenoids.arm(false);
    if (hits < 2 || heldHits != 0) {
        snprintf(text, sizeof text, "%lu hits, %lu during the hold", hits, heldHits);
        test::fail(text, "one for the hold, none during it, and the taps after");
        return;
    }
    test::pass();
}

static void testDisarmed() {
    if (!ready()) {
        return;
    }
    solenoids.arm(false);
    drain();
    test::step("touch the foil wire to each of the three shell wires once");
    bool closed[SENSES] = {};
    uint8_t closings = 0;
    const uint32_t t0 = millis();
    while (closings < SENSES && millis() - t0 < STEP_TIMEOUT_MS) {
        for (uint8_t s = 0; s < SENSES; ++s) {
            if (!closed[s] && solenoids.ballOn(s)) {
                closed[s] = true;
                closings = closings + 1;
            }
        }
        for (const uint8_t pin : TRIGGER_PINS) {
            if (digitalReadFast(pin) == HIGH) {
                test::fail("a trigger pin high", "every trigger pin low");
                return;
            }
        }
    }
    DriverEvent e;
    if (closings < SENSES || nextHit(e, AFTER_MS)) {
        test::fail("a contact not closed, or a SOLENOID_HIT", "three closings and no hit");
        return;
    }
    // fire() still pulls.
    const uint32_t startUs = nowUs();
    if (!solenoids.fire(COILS - 1)) {
        test::fail("fire() false while disarmed", "true");
        return;
    }
    if (pinHighUs(COILS - 1, startUs) + DriverTick::PERIOD_US < DEFAULT_US[COILS - 1]) {
        test::fail("no pull on the trigger pin", "a pull");
        return;
    }
    if (!kicked(COILS - 1)) {
        return;
    }
    test::pass();
}

static void testFailed() {
    if (!ready()) {
        return;
    }
    if (!watched) {
        watched = deviceMonitor.watch(Device::SOLENOIDS, solenoids);
        if (!watched) {
            test::fail("the monitor refused the driver", "taken");
            return;
        }
    }
    char text[TEXT];
    snprintf(text, sizeof text, "hold the foil wire on shell wire 1 for %lu s, then let go",
             HOLD_S);
    test::step(text);
    const uint32_t t0 = millis();
    while (!solenoids.ballOn(0) && millis() - t0 < STEP_TIMEOUT_MS) {
    }
    const uint32_t closedUs = nowUs();
    DriverEvent e;
    if (!nextFault(e, SolenoidDriver::FAIL_MS + FAULT_SLACK_MS) ||
        e.type != DriverEventType::DEVICE_FAILED || faultPart(e.source) != 0) {
        test::fail("no DEVICE_FAILED of part 0", "DEVICE_FAILED of part 0");
        return;
    }
    const uint32_t afterMs = (e.time - closedUs) / US_PER_MS;
    if (afterMs + FAULT_SLACK_MS < SolenoidDriver::FAIL_MS ||
        afterMs > SolenoidDriver::FAIL_MS + FAULT_SLACK_MS) {
        snprintf(text, sizeof text, "DEVICE_FAILED %lu ms after the closing", afterMs);
        char wanted[TEXT];
        snprintf(wanted, sizeof wanted, "%lu ms, give or take %lu ms", SolenoidDriver::FAIL_MS,
                 FAULT_SLACK_MS);
        test::fail(text, wanted);
        return;
    }
    if (!nextFault(e, STEP_TIMEOUT_MS) || e.type != DriverEventType::DEVICE_RECOVERED) {
        test::fail("no DEVICE_RECOVERED", "DEVICE_RECOVERED once the contact is open");
        return;
    }
    if (solenoids.ballOn(0)) {
        test::fail("ballOn() true after DEVICE_RECOVERED", "false");
        return;
    }
    test::pass();
}

static const Test TESTS[] = {
    {"solenoid.pins", RunsOn::TEENSY, TEENSY_LIMIT_S, TEENSY_LIMIT_S, testPins, nullptr},
    {"solenoid.pull-length", RunsOn::TEENSY, TEENSY_LIMIT_S, SOAK_LIMIT_S, testPullLength, nullptr},
    {"solenoid.cool-down", RunsOn::TEENSY, TEENSY_LIMIT_S, TEENSY_LIMIT_S, testCoolDown, nullptr},
    {"solenoid.hit", RunsOn::BENCH, BENCH_LIMIT_S, BENCH_LIMIT_S, testHit, nullptr},
    {"solenoid.held", RunsOn::BENCH, BENCH_LIMIT_S, BENCH_LIMIT_S, testHeld, nullptr},
    {"solenoid.disarmed", RunsOn::BENCH, BENCH_LIMIT_S, BENCH_LIMIT_S, testDisarmed, nullptr},
    {"solenoid.failed", RunsOn::BENCH, BENCH_LIMIT_S, BENCH_LIMIT_S, testFailed, nullptr},
};

extern const Program SOLENOID = {TESTS, sizeof TESTS / sizeof TESTS[0]};
