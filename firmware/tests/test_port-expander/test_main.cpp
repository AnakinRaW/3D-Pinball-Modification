// Tests on the computer whether the port expander sets both MCP23008 up, reads them when INT falls
// and every 100 ms, and hands each driver the changes on its pins with the moment INT fell. A fake
// I²C bus stands in for the bus on Wire2, and a test ends each chip's read with the three bytes
// INTF, INTCAP and GPIO it wants. The fake pin keeps what the port expander set up on INT, and a
// test calls the function it attached, as the pin interrupt would. A fake IntervalTimer stands in
// for the driver tick's, and the tests step it one tick at a time.
//
//   absent           no MCP23008 answering fails the set-up for good, with an info line
//   no-tick          a driver tick without a timer fails the set-up, with a warning
//   no-second-chip   a second MCP23008 that does not answer counts as not fitted, with an info
//                    line, and is not read
//   no-first-chip    a first MCP23008 that does not answer counts as not fitted the same way, and
//                    the second carries the set-up
//   first-read-fails a first read that fails warns, and the chip stays fitted
//   set-up           the first attach() makes INT open-drain and switches every pull-up and
//                    interrupt on at both chips, reads the pins and arms INT with its pull-up
//   snapshot         a fall of INT reads both chips, whose changes reach the driver holding the
//                    pins with the moment INT fell, a short pulse included
//   second-chip      a change on the second chip reaches the driver holding E-9 to E-16
//   poll             the driver tick reads both chips every 100 ms, and a change carries the read's
//                    moment
//   read-fails       a failed read of one chip reports its flags, and the next working read brings
//                    the change with the moment INT fell
//   unnoted-edge     a change no fall of INT announced carries the moment of the read
//   int-held         INT still low once every read has ended reads both chips again, at most twice
//   listeners        attach() refuses a held pin, no pin and no function with a warning, and each
//                    driver gets its pins only
//   pin-masks        maskOf() gives each pin's bit, and none outside E-1 to E-16
//   second-expander  a second port expander finds INT held, warns and starts no transfer
//
// One port expander holds INT for the whole program and set-up attaches it, so the tests run in the
// order above.
//
// Run: pio test -e computer, which runs in CI as well.

#include "core/pins.h"
#include "io/port-expander.h"
#include "logging/logger.h"
#include <string>
#include <unity.h>

constexpr uint8_t FIRST = 0x20;     // port-expander design: A0 to A2 at GND
constexpr uint8_t SECOND = 0x21;    // port-expander design: the second chip's A0 at VDD
constexpr uint8_t IOCON = 0x05;     // DS20001919F, Table 1-2
constexpr uint8_t ODR = 0x04;       // DS20001919F, Register 1-6
constexpr uint8_t GPPU = 0x06;      // DS20001919F, Table 1-2
constexpr uint8_t GPINTEN = 0x02;   // DS20001919F, Table 1-2
constexpr uint8_t INTF = 0x07;      // DS20001919F, Table 1-2
constexpr uint8_t EVERY_PIN = 0xFF;
constexpr uint16_t EVERY_PIN_OF_BOTH = 0xFFFF;
constexpr uint8_t READ_BYTES = 3;        // INTF, INTCAP and GPIO
constexpr uint8_t WRITES_PER_CHIP = 3;   // IOCON, GPPU and GPINTEN
constexpr uint8_t TWO_CHIP_SET_UP = 8;   // both chips' writes, then both reads
constexpr uint8_t ONE_CHIP_SET_UP = 5;   // one chip's writes, the other's IOCON, one read
constexpr uint32_t NO_ANSWER = LPI2C_MSR_NDF;
constexpr uint32_t T0_US = 5000000;   // the set-up, some time after the start
constexpr uint32_t READ_US = 570;     // port-expander design: one read on the bus
constexpr uint32_t TICKS_PER_POLL = io::PortExpander::POLL_US / DriverTick::PERIOD_US;
constexpr uint16_t LOW_PINS = 0x000F;       // E-1 to E-4, which the first listener holds
constexpr uint16_t HIGH_PINS = 0x0030;      // E-5 and E-6, which listeners attaches
constexpr uint16_t FLIPPER_PINS = 0x0300;   // E-9 and E-10, which second-chip attaches
constexpr uint8_t E1 = 0x01;                // also E-9 on the second chip
constexpr uint8_t E2 = 0x02;                // also E-10 on the second chip
constexpr uint8_t E3 = 0x04;
constexpr uint8_t E5 = 0x10;
constexpr uint8_t E7 = 0x40;
constexpr uint8_t CHIP_PINS = 8;
constexpr uint32_t KEPT = 16;   // the calls a listener notes

// one call of a listener
struct Call {
    uint16_t changed;
    uint16_t levels;
    uint32_t timeUs;
};

// what a listener got
struct Listener {
    Call calls[KEPT] = {};
    uint32_t count = 0;

    io::PortExpander::Change fn() {
        return [this](uint16_t changed, uint16_t levels, uint32_t timeUs) {
            if (count < KEPT) {
                calls[count] = Call{changed, levels, timeUs};
            }
            count = count + 1;
        };
    }
};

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

static LogFile logFirst;
static LogFile logSecond;
static uint8_t logBuffer[4096];
static Logger logger(logFirst, logSecond, logBuffer, sizeof logBuffer);

// Gets whether the log holds a line of the level given with text, once the logger has written what
// it holds.
static bool logged(const char* level, const char* who, const char* text) {
    logger.flush();
    logger.update();
    logger.update();
    const std::string line = std::string(" ") + level + " " + who + " " + text + "\n";
    return logFirst.content.find(line) != std::string::npos;
}

static bool warned(const char* who, const char* text) {
    return logged("W", who, text);
}

static io::I2cBus bus;
static DriverTick tick;
static io::PortExpander expander(bus, tick);
static Listener low;
static Listener high;
static Listener flippers;
static io::I2cTransfer* reads[io::PortExpander::CHIPS] = {};   // each chip's read, from set-up

void setUp() {}

void tearDown() {}

// Gets the levels of both chips as one value, the first chip in the low byte.
static uint16_t both(uint8_t first, uint8_t second) {
    return uint16_t(uint32_t(second) << CHIP_PINS | first);
}

// Gets the levels of one chip as levels() gives them.
static uint8_t levelsOf(uint8_t chip) {
    return uint8_t(uint32_t(expander.levels()) >> (chip * CHIP_PINS));
}

// Lets INT fall at timeUs, as the pin interrupt would see it.
static void fall(uint32_t timeUs) {
    GPT2_CNT = timeUs;
    TEST_ASSERT_NOT_NULL(fakePins[pins::EXPANDER_INT].isr);
    fakePins[pins::EXPANDER_INT].isr();
}

// Ends chip's requested read at timeUs with INTF, INTCAP and GPIO.
static void endRead(uint8_t chip, uint32_t timeUs, uint8_t intf, uint8_t intcap, uint8_t gpio) {
    GPT2_CNT = timeUs;
    const uint8_t bytes[READ_BYTES] = {intf, intcap, gpio};
    bus.end(*reads[chip], bytes, 0);
}

// Ends chip's requested read at timeUs with no change.
static void quiet(uint8_t chip, uint32_t timeUs) {
    const uint8_t now = levelsOf(chip);
    endRead(chip, timeUs, 0, now, now);
}

// Ends chip's requested read at timeUs with error flags.
static void failRead(uint8_t chip, uint32_t timeUs, uint32_t errors) {
    GPT2_CNT = timeUs;
    bus.end(*reads[chip], nullptr, errors);
}

static void assertCall(const Call& c, uint16_t changed, uint16_t levels, uint32_t timeUs) {
    TEST_ASSERT_EQUAL_HEX16(changed, c.changed);
    TEST_ASSERT_EQUAL_HEX16(levels, c.levels);
    TEST_ASSERT_EQUAL_UINT32(timeUs, c.timeUs);
}

// Checks that a chip's three writes stand in waited from index at on, IOCON first.
static void assertWrites(const io::I2cBus& b, uint8_t at, uint8_t address) {
    const uint8_t regs[WRITES_PER_CHIP] = {IOCON, GPPU, GPINTEN};
    const uint8_t values[WRITES_PER_CHIP] = {ODR, EVERY_PIN, EVERY_PIN};
    for (uint8_t i = 0; i < WRITES_PER_CHIP; ++i) {
        const io::I2cTransfer& w = *b.waited[at + i];
        TEST_ASSERT_EQUAL_HEX8(address, w.address);
        TEST_ASSERT_EQUAL_UINT8(2, w.outCount);
        TEST_ASSERT_EQUAL_HEX8(regs[i], w.out[0]);
        TEST_ASSERT_EQUAL_HEX8(values[i], w.out[1]);
        TEST_ASSERT_EQUAL_UINT8(0, w.inCount);
    }
}

// Checks that waited[at] is a read of INTF, INTCAP and GPIO at address.
static void assertRead(const io::I2cBus& b, uint8_t at, uint8_t address) {
    const io::I2cTransfer& r = *b.waited[at];
    TEST_ASSERT_EQUAL_HEX8(address, r.address);
    TEST_ASSERT_EQUAL_UINT8(1, r.outCount);
    TEST_ASSERT_EQUAL_HEX8(INTF, r.out[0]);
    TEST_ASSERT_EQUAL_UINT8(READ_BYTES, r.inCount);
}

static void testAbsent() {
    logger.begin(LogFileStart{}, LogFileStart{});
    io::I2cBus deadBus;
    DriverTick deadTick;
    io::PortExpander dead(deadBus, deadTick);
    deadBus.waitErrors = NO_ANSWER;
    Listener l;
    TEST_ASSERT_FALSE(dead.attach(LOW_PINS, l.fn()));
    // Each chip's set-up stops at its first write that goes unanswered, and is not tried again.
    TEST_ASSERT_EQUAL_UINT8(io::PortExpander::CHIPS, deadBus.waitedCount);
    TEST_ASSERT_EQUAL_HEX8(FIRST, deadBus.waited[0]->address);
    TEST_ASSERT_EQUAL_HEX8(SECOND, deadBus.waited[1]->address);
    TEST_ASSERT_FALSE(dead.attach(HIGH_PINS, l.fn()));
    TEST_ASSERT_EQUAL_UINT8(io::PortExpander::CHIPS, deadBus.waitedCount);
    TEST_ASSERT_EQUAL_HEX16(EVERY_PIN_OF_BOTH, dead.levels());
    TEST_ASSERT_EQUAL_UINT32(0, dead.lastReadUs());
    TEST_ASSERT_FALSE(dead.fitted(0));
    TEST_ASSERT_FALSE(dead.fitted(1));
    TEST_ASSERT_FALSE(dead.fittedFor(LOW_PINS));
    TEST_ASSERT_EQUAL_HEX32(NO_ANSWER, dead.errors(0));
    TEST_ASSERT_EQUAL_HEX32(NO_ANSWER, dead.errors(1));
    TEST_ASSERT_NULL(fakePins[pins::EXPANDER_INT].isr);
    TEST_ASSERT_NULL(fakeTimers.running);
    TEST_ASSERT_TRUE(logged("I", "expander", "no MCP23008 answers, error 1024"));
    TEST_ASSERT_FALSE(warned("expander", "no MCP23008 answers, error 1024"));
    TEST_ASSERT_FALSE(warned("expander", "the set-up failed, so pins 0x0030 stay unattached"));
}

// Both chips answer, but the driver tick has no IntervalTimer for the regular read.
static void testNoTick() {
    io::I2cBus lateBus;
    DriverTick fullTick;
    io::PortExpander late(lateBus, fullTick);
    const uint8_t pins[READ_BYTES] = {0, uint8_t(EVERY_PIN & ~E1), uint8_t(EVERY_PIN & ~E1)};
    lateBus.waitIn = pins;
    fakeTimers.refuse = true;
    Listener l;
    TEST_ASSERT_FALSE(late.attach(LOW_PINS, l.fn()));
    fakeTimers.refuse = false;
    TEST_ASSERT_EQUAL_UINT8(TWO_CHIP_SET_UP, lateBus.waitedCount);
    // The levels of the first reads are dropped, since no read would ever renew them.
    TEST_ASSERT_EQUAL_HEX16(EVERY_PIN_OF_BOTH, late.levels());
    TEST_ASSERT_EQUAL_UINT32(0, late.lastReadUs(0));
    TEST_ASSERT_EQUAL_UINT32(0, late.lastReadUs(1));
    TEST_ASSERT_NULL(fakePins[pins::EXPANDER_INT].isr);
    TEST_ASSERT_EQUAL_UINT32(0, l.count);
    TEST_ASSERT_TRUE(warned("expander", "the driver tick refused the port expander's reads"));
    TEST_ASSERT_TRUE(warned("expander", "the set-up failed, so pins 0x000f stay unattached"));
}

// Only the first chip answers. The driver tick refuses its read as well, so the set-up leaves INT
// free for the tests after it.
static void testNoSecondChip() {
    io::I2cBus oneBus;
    DriverTick fullTick;
    io::PortExpander one(oneBus, fullTick);
    oneBus.missing = SECOND;
    fakeTimers.refuse = true;
    Listener l;
    TEST_ASSERT_FALSE(one.attach(LOW_PINS, l.fn()));
    fakeTimers.refuse = false;
    // The first chip's writes, the second chip's IOCON that goes unanswered, and one read.
    TEST_ASSERT_EQUAL_UINT8(ONE_CHIP_SET_UP, oneBus.waitedCount);
    assertWrites(oneBus, 0, FIRST);
    TEST_ASSERT_EQUAL_HEX8(SECOND, oneBus.waited[WRITES_PER_CHIP]->address);
    TEST_ASSERT_EQUAL_HEX8(IOCON, oneBus.waited[WRITES_PER_CHIP]->out[0]);
    assertRead(oneBus, WRITES_PER_CHIP + 1, FIRST);
    TEST_ASSERT_TRUE(one.fitted(0));
    TEST_ASSERT_FALSE(one.fitted(1));
    TEST_ASSERT_FALSE(one.fitted(io::PortExpander::CHIPS));
    TEST_ASSERT_EQUAL_UINT32(0, one.lastReadUs(1));
    TEST_ASSERT_EQUAL_HEX32(NO_ANSWER, one.errors(1));
    TEST_ASSERT_TRUE(one.fittedFor(LOW_PINS));
    TEST_ASSERT_FALSE(one.fittedFor(FLIPPER_PINS));
    TEST_ASSERT_FALSE(one.fittedFor(0));
    TEST_ASSERT_TRUE(
        logged("I", "expander", "no MCP23008 answers at 0x21, so E-9 to E-16 stay high"));
    TEST_ASSERT_FALSE(warned("expander", "no MCP23008 answers at 0x21, so E-9 to E-16 stay high"));
}

// Only the second chip answers. The driver tick refuses its read as well, so the set-up leaves INT
// free for the tests after it.
static void testNoFirstChip() {
    io::I2cBus oneBus;
    DriverTick fullTick;
    io::PortExpander one(oneBus, fullTick);
    oneBus.missing = FIRST;
    fakeTimers.refuse = true;
    Listener l;
    TEST_ASSERT_FALSE(one.attach(FLIPPER_PINS, l.fn()));
    fakeTimers.refuse = false;
    // The first chip's IOCON that goes unanswered, the second chip's writes, and one read.
    TEST_ASSERT_EQUAL_UINT8(ONE_CHIP_SET_UP, oneBus.waitedCount);
    TEST_ASSERT_EQUAL_HEX8(FIRST, oneBus.waited[0]->address);
    TEST_ASSERT_EQUAL_HEX8(IOCON, oneBus.waited[0]->out[0]);
    assertWrites(oneBus, 1, SECOND);
    assertRead(oneBus, WRITES_PER_CHIP + 1, SECOND);
    TEST_ASSERT_FALSE(one.fitted(0));
    TEST_ASSERT_TRUE(one.fitted(1));
    TEST_ASSERT_TRUE(one.fittedFor(FLIPPER_PINS));
    TEST_ASSERT_FALSE(one.fittedFor(LOW_PINS));
    TEST_ASSERT_FALSE(one.fittedFor(EVERY_PIN_OF_BOTH));
    TEST_ASSERT_EQUAL_UINT32(0, one.lastReadUs(0));
    TEST_ASSERT_EQUAL_HEX32(NO_ANSWER, one.errors(0));
    TEST_ASSERT_EQUAL_UINT32(0, one.errors(1));
    TEST_ASSERT_TRUE(
        logged("I", "expander", "no MCP23008 answers at 0x20, so E-1 to E-8 stay high"));
    TEST_ASSERT_FALSE(warned("expander", "no MCP23008 answers at 0x20, so E-1 to E-8 stay high"));
}

// Both chips answer, and the first chip's first read fails. The driver tick refuses its read as
// well, so the set-up leaves INT free for the tests after it.
static void testFirstReadFails() {
    io::I2cBus flakyBus;
    DriverTick fullTick;
    io::PortExpander flaky(flakyBus, fullTick);
    flakyBus.readsFailAt = FIRST;
    fakeTimers.refuse = true;
    Listener l;
    TEST_ASSERT_FALSE(flaky.attach(LOW_PINS, l.fn()));
    fakeTimers.refuse = false;
    // The set-up reads the second chip as well, and keeps the first fitted.
    TEST_ASSERT_EQUAL_UINT8(TWO_CHIP_SET_UP, flakyBus.waitedCount);
    assertRead(flakyBus, 2 * WRITES_PER_CHIP + 1, SECOND);
    TEST_ASSERT_TRUE(flaky.fitted(0));
    TEST_ASSERT_TRUE(flaky.fitted(1));
    TEST_ASSERT_EQUAL_HEX32(NO_ANSWER, flaky.errors(0));
    TEST_ASSERT_TRUE(
        warned("expander", "the first read of the MCP23008 at 0x20 failed, error 1024"));
    TEST_ASSERT_TRUE(warned("expander", "the driver tick refused the port expander's reads"));
}

// A restart of the Teensy left INT low after E-1 and E-9 fell, and both are still low.
static void testSetUp() {
    GPT2_CNT = T0_US;
    const uint8_t atStart[READ_BYTES] = {E1, uint8_t(EVERY_PIN & ~E1), uint8_t(EVERY_PIN & ~E1)};
    bus.waitIn = atStart;
    TEST_ASSERT_TRUE(expander.attach(LOW_PINS, low.fn()));
    bus.waitIn = nullptr;

    // IOCON comes first at each chip, so neither drives INT against the other.
    TEST_ASSERT_EQUAL_UINT8(TWO_CHIP_SET_UP, bus.waitedCount);
    assertWrites(bus, 0, FIRST);
    assertWrites(bus, WRITES_PER_CHIP, SECOND);
    assertRead(bus, 2 * WRITES_PER_CHIP, FIRST);
    assertRead(bus, 2 * WRITES_PER_CHIP + 1, SECOND);
    reads[0] = bus.waited[2 * WRITES_PER_CHIP];
    reads[1] = bus.waited[2 * WRITES_PER_CHIP + 1];

    // The first reads set the levels, and no driver hears of them.
    TEST_ASSERT_TRUE(expander.fitted(0));
    TEST_ASSERT_TRUE(expander.fitted(1));
    TEST_ASSERT_TRUE(expander.fittedFor(EVERY_PIN_OF_BOTH));
    TEST_ASSERT_EQUAL_HEX16(both(EVERY_PIN & ~E1, EVERY_PIN & ~E1), expander.levels());
    TEST_ASSERT_EQUAL_UINT32(T0_US, expander.lastReadUs(0));
    TEST_ASSERT_EQUAL_UINT32(T0_US, expander.lastReadUs(1));
    TEST_ASSERT_EQUAL_UINT32(0, expander.errors());
    TEST_ASSERT_EQUAL_UINT32(0, low.count);
    // INT is open-drain at both chips, so the pin's pull-up holds it high.
    TEST_ASSERT_EQUAL_INT(INPUT_PULLUP, fakePins[pins::EXPANDER_INT].mode);
    TEST_ASSERT_EQUAL_INT(FALLING, fakePins[pins::EXPANDER_INT].interruptMode);
    TEST_ASSERT_NOT_NULL(fakePins[pins::EXPANDER_INT].isr);
    TEST_ASSERT_NOT_NULL(fakeTimers.running);
    TEST_ASSERT_EQUAL_UINT32(DriverTick::PERIOD_US, fakeTimers.periodUs);
}

static void testSnapshot() {
    uint32_t t = T0_US + READ_US;
    // E-2 falls as well, and a fall reads both chips.
    const uint32_t firstRequests = reads[0]->requests;
    const uint32_t secondRequests = reads[1]->requests;
    fall(t);
    TEST_ASSERT_EQUAL_UINT32(firstRequests + 1, reads[0]->requests);
    TEST_ASSERT_EQUAL_UINT32(secondRequests + 1, reads[1]->requests);
    endRead(0, t + READ_US, E2, EVERY_PIN & ~(E1 | E2), EVERY_PIN & ~(E1 | E2));
    quiet(1, t + 2 * READ_US);
    TEST_ASSERT_EQUAL_UINT32(1, low.count);
    assertCall(low.calls[0], E2, both(EVERY_PIN & ~(E1 | E2), EVERY_PIN & ~E1), t);
    TEST_ASSERT_EQUAL_HEX16(both(EVERY_PIN & ~(E1 | E2), EVERY_PIN & ~E1), expander.levels());
    TEST_ASSERT_EQUAL_UINT32(t + READ_US, expander.lastReadUs(0));
    TEST_ASSERT_EQUAL_UINT32(t + 2 * READ_US, expander.lastReadUs(1));

    // E-3 falls and rises again before the read: INTCAP holds it low, GPIO high again.
    t += io::PortExpander::POLL_US / 2;
    fall(t);
    endRead(0, t + READ_US, E3, EVERY_PIN & ~(E1 | E2 | E3), EVERY_PIN & ~(E1 | E2));
    quiet(1, t + 2 * READ_US);
    TEST_ASSERT_EQUAL_UINT32(3, low.count);
    assertCall(low.calls[1], E3, both(EVERY_PIN & ~(E1 | E2 | E3), EVERY_PIN & ~E1), t);
    assertCall(low.calls[2], E3, both(EVERY_PIN & ~(E1 | E2), EVERY_PIN & ~E1), t);

    // E-7 belongs to no driver: its change only moves the levels.
    t += io::PortExpander::POLL_US / 2;
    fall(t);
    endRead(0, t + READ_US, E7, EVERY_PIN & ~(E1 | E2 | E7), EVERY_PIN & ~(E1 | E2 | E7));
    quiet(1, t + 2 * READ_US);
    TEST_ASSERT_EQUAL_UINT32(3, low.count);
    TEST_ASSERT_EQUAL_HEX16(both(EVERY_PIN & ~(E1 | E2 | E7), EVERY_PIN & ~E1), expander.levels());

    // Every pin of the first chip is released again, and a read that finds nothing new calls
    // nobody.
    t += io::PortExpander::POLL_US / 2;
    fall(t);
    endRead(0, t + READ_US, E1 | E2 | E7, EVERY_PIN, EVERY_PIN);
    quiet(1, t + 2 * READ_US);
    TEST_ASSERT_EQUAL_UINT32(4, low.count);
    assertCall(low.calls[3], E1 | E2, both(EVERY_PIN, EVERY_PIN & ~E1), t);
    quiet(0, t + 3 * READ_US);
    TEST_ASSERT_EQUAL_UINT32(4, low.count);
    low.count = 0;
}

// E-9 is let go and E-10 pulled low between two reads.
static void testSecondChip() {
    TEST_ASSERT_TRUE(expander.attach(FLIPPER_PINS, flippers.fn()));
    const uint32_t t = T0_US + 3 * io::PortExpander::POLL_US;
    fall(t);
    quiet(0, t + READ_US);
    endRead(1, t + 2 * READ_US, E2, EVERY_PIN & ~E2, EVERY_PIN & ~E2);
    TEST_ASSERT_EQUAL_UINT32(0, low.count);
    TEST_ASSERT_EQUAL_UINT32(1, flippers.count);
    assertCall(flippers.calls[0], FLIPPER_PINS, both(EVERY_PIN, EVERY_PIN & ~E2), t);
    TEST_ASSERT_EQUAL_HEX16(both(EVERY_PIN, EVERY_PIN & ~E2), expander.levels());
    // E-10 is let go again.
    fall(t + READ_US * 4);
    quiet(0, t + READ_US * 5);
    endRead(1, t + READ_US * 6, E2, EVERY_PIN, EVERY_PIN);
    TEST_ASSERT_EQUAL_UINT32(2, flippers.count);
    assertCall(flippers.calls[1], uint16_t(uint32_t(E2) << CHIP_PINS), EVERY_PIN_OF_BOTH,
               t + READ_US * 4);
    flippers.count = 0;
}

static void testPoll() {
    const uint32_t firstRequests = reads[0]->requests;
    const uint32_t secondRequests = reads[1]->requests;
    for (uint32_t i = 0; i < TICKS_PER_POLL - 1; ++i) {
        fakeTimers.running->fire();
    }
    TEST_ASSERT_EQUAL_UINT32(firstRequests, reads[0]->requests);
    fakeTimers.running->fire();
    TEST_ASSERT_EQUAL_UINT32(firstRequests + 1, reads[0]->requests);
    TEST_ASSERT_EQUAL_UINT32(secondRequests + 1, reads[1]->requests);
    // INT did not fall, yet GPIO shows E-1 low: the change carries the read's moment.
    const uint32_t t = T0_US + 4 * io::PortExpander::POLL_US;
    endRead(0, t, 0, EVERY_PIN, EVERY_PIN & ~E1);
    quiet(1, t + READ_US);
    TEST_ASSERT_EQUAL_UINT32(1, low.count);
    assertCall(low.calls[0], E1, both(EVERY_PIN & ~E1, EVERY_PIN), t);
    endRead(0, t + io::PortExpander::POLL_US, 0, EVERY_PIN, EVERY_PIN);
    TEST_ASSERT_EQUAL_UINT32(2, low.count);
    assertCall(low.calls[1], E1, EVERY_PIN_OF_BOTH, t + io::PortExpander::POLL_US);
    low.count = 0;
}

static void testReadFails() {
    const uint32_t t = T0_US + 6 * io::PortExpander::POLL_US;
    const uint32_t goodUs = expander.lastReadUs(0);
    fall(t);
    failRead(0, t + READ_US, NO_ANSWER);
    quiet(1, t + 2 * READ_US);
    TEST_ASSERT_EQUAL_UINT32(0, low.count);
    TEST_ASSERT_EQUAL_HEX32(NO_ANSWER, expander.errors(0));
    TEST_ASSERT_EQUAL_HEX32(0, expander.errors(1));
    TEST_ASSERT_EQUAL_UINT32(goodUs, expander.lastReadUs(0));
    TEST_ASSERT_EQUAL_UINT32(t + 2 * READ_US, expander.lastReadUs(1));
    TEST_ASSERT_EQUAL_HEX16(EVERY_PIN_OF_BOTH, expander.levels());
    // INT stays low, and the driver tick's read finds the change.
    const uint32_t pollUs = t + io::PortExpander::POLL_US;
    endRead(0, pollUs, E2, EVERY_PIN & ~E2, EVERY_PIN & ~E2);
    TEST_ASSERT_EQUAL_UINT32(1, low.count);
    assertCall(low.calls[0], E2, both(EVERY_PIN & ~E2, EVERY_PIN), t);
    TEST_ASSERT_EQUAL_UINT32(pollUs, expander.lastReadUs(0));
    // The flags stay until the next failure.
    TEST_ASSERT_EQUAL_HEX32(NO_ANSWER, expander.errors(0));
    endRead(0, pollUs + io::PortExpander::POLL_US, 0, EVERY_PIN, EVERY_PIN);
    low.count = 0;
}

static void testUnnotedEdge() {
    // INTF shows a change whose fall the pin interrupt never saw.
    const uint32_t t = T0_US + 10 * io::PortExpander::POLL_US;
    endRead(0, t, E3, EVERY_PIN & ~E3, EVERY_PIN & ~E3);
    TEST_ASSERT_EQUAL_UINT32(1, low.count);
    assertCall(low.calls[0], E3, both(EVERY_PIN & ~E3, EVERY_PIN), t);
    endRead(0, t + io::PortExpander::POLL_US, 0, EVERY_PIN, EVERY_PIN);
    low.count = 0;
}

// A chip that changed while the other still held INT low leaves INT low after both reads.
static void testIntHeld() {
    const uint32_t t = T0_US + 12 * io::PortExpander::POLL_US;
    fall(t);
    quiet(0, t + READ_US);
    fakePins[pins::EXPANDER_INT].level = LOW;
    uint32_t firstRequests = reads[0]->requests;
    uint32_t secondRequests = reads[1]->requests;
    // The round ends with INT low, so both chips are read again, at most twice.
    quiet(1, t + 2 * READ_US);
    TEST_ASSERT_EQUAL_UINT32(firstRequests + 1, reads[0]->requests);
    TEST_ASSERT_EQUAL_UINT32(secondRequests + 1, reads[1]->requests);
    quiet(0, t + 3 * READ_US);
    TEST_ASSERT_EQUAL_UINT32(firstRequests + 1, reads[0]->requests);
    quiet(1, t + 4 * READ_US);
    TEST_ASSERT_EQUAL_UINT32(firstRequests + 2, reads[0]->requests);
    TEST_ASSERT_EQUAL_UINT32(secondRequests + 2, reads[1]->requests);
    quiet(0, t + 5 * READ_US);
    quiet(1, t + 6 * READ_US);
    TEST_ASSERT_EQUAL_UINT32(firstRequests + 2, reads[0]->requests);
    TEST_ASSERT_EQUAL_UINT32(secondRequests + 2, reads[1]->requests);
    // The next fall allows two rounds again.
    fakePins[pins::EXPANDER_INT].level = HIGH;
    fall(t + 7 * READ_US);
    quiet(0, t + 8 * READ_US);
    fakePins[pins::EXPANDER_INT].level = LOW;
    firstRequests = reads[0]->requests;
    quiet(1, t + 9 * READ_US);
    TEST_ASSERT_EQUAL_UINT32(firstRequests + 1, reads[0]->requests);
    fakePins[pins::EXPANDER_INT].level = HIGH;
    quiet(0, t + 10 * READ_US);
    quiet(1, t + 11 * READ_US);
    TEST_ASSERT_EQUAL_UINT32(0, low.count);
}

static void testListeners() {
    TEST_ASSERT_FALSE(expander.attach(uint16_t(E3 | E5), high.fn()));
    TEST_ASSERT_FALSE(expander.attach(0, high.fn()));
    TEST_ASSERT_FALSE(expander.attach(HIGH_PINS, io::PortExpander::Change{}));
    TEST_ASSERT_TRUE(warned("expander", "pins 0x0004 are held by another driver"));
    TEST_ASSERT_TRUE(warned("expander", "attach() got no pin or no function"));
    TEST_ASSERT_TRUE(expander.attach(HIGH_PINS, high.fn()));
    // The set-up ran once.
    TEST_ASSERT_EQUAL_UINT8(TWO_CHIP_SET_UP, bus.waitedCount);

    const uint32_t t = T0_US + 14 * io::PortExpander::POLL_US;
    fall(t);
    endRead(0, t + READ_US, E1 | E5, EVERY_PIN & ~(E1 | E5), EVERY_PIN & ~(E1 | E5));
    quiet(1, t + 2 * READ_US);
    TEST_ASSERT_EQUAL_UINT32(1, low.count);
    assertCall(low.calls[0], E1, both(EVERY_PIN & ~(E1 | E5), EVERY_PIN), t);
    TEST_ASSERT_EQUAL_UINT32(1, high.count);
    assertCall(high.calls[0], E5, both(EVERY_PIN & ~(E1 | E5), EVERY_PIN), t);
    TEST_ASSERT_EQUAL_UINT32(0, flippers.count);
    endRead(0, t + io::PortExpander::POLL_US, 0, EVERY_PIN, EVERY_PIN);
    low.count = 0;
    high.count = 0;
}

static void testSecondExpander() {
    io::I2cBus otherBus;
    DriverTick otherTick;
    io::PortExpander other(otherBus, otherTick);
    Listener l;
    TEST_ASSERT_FALSE(other.attach(LOW_PINS, l.fn()));
    TEST_ASSERT_EQUAL_UINT8(0, otherBus.waitedCount);
    TEST_ASSERT_TRUE(warned("expander", "another port expander holds INT"));
    TEST_ASSERT_EQUAL_HEX16(EVERY_PIN_OF_BOTH, other.levels());
    TEST_ASSERT_EQUAL_UINT32(0, other.lastReadUs());
    // The first port expander keeps INT.
    const uint32_t t = T0_US + 16 * io::PortExpander::POLL_US;
    fall(t);
    endRead(0, t + READ_US, E1, EVERY_PIN & ~E1, EVERY_PIN & ~E1);
    TEST_ASSERT_EQUAL_UINT32(1, low.count);
    TEST_ASSERT_EQUAL_UINT32(0, l.count);
}

static void testPinMasks() {
    TEST_ASSERT_EQUAL_HEX16(0x0001, io::PortExpander::maskOf(1));
    TEST_ASSERT_EQUAL_HEX16(0x0400, io::PortExpander::maskOf(11));
    TEST_ASSERT_EQUAL_HEX16(0x8000, io::PortExpander::maskOf(16));
    TEST_ASSERT_EQUAL_HEX16(0, io::PortExpander::maskOf(0));
    TEST_ASSERT_EQUAL_HEX16(0, io::PortExpander::maskOf(17));
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(testAbsent);
    RUN_TEST(testNoTick);
    RUN_TEST(testNoSecondChip);
    RUN_TEST(testNoFirstChip);
    RUN_TEST(testFirstReadFails);
    RUN_TEST(testSetUp);
    RUN_TEST(testSnapshot);
    RUN_TEST(testSecondChip);
    RUN_TEST(testPoll);
    RUN_TEST(testReadFails);
    RUN_TEST(testUnnotedEdge);
    RUN_TEST(testIntHeld);
    RUN_TEST(testListeners);
    RUN_TEST(testPinMasks);
    RUN_TEST(testSecondExpander);
    return UNITY_END();
}
