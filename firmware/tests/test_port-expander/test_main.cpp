// Tests on the computer whether the port expander sets the MCP23008 up, reads it when INT falls and
// every 100 ms, and hands each driver the changes on its pins with the moment INT fell. A fake I²C
// bus stands in for the bus on Wire, and a test ends each read with the three bytes INTF, INTCAP
// and GPIO it wants. The fake pin keeps what the port expander set up on INT, and a test calls the
// function it attached, as the pin interrupt would. A fake IntervalTimer stands in for the driver
// tick's, and the tests step it one tick at a time.
//
//   absent           an MCP23008 that does not answer fails the set-up for good, with a warning
//   no-tick          a driver tick without a timer fails the set-up, with a warning
//   set-up           the first attach() switches every pull-up and interrupt on, reads the pins and
//                    arms INT
//   snapshot         a fall of INT gives a read, whose changes reach the driver holding the pins
//                    with the moment INT fell, a short pulse included
//   poll             the driver tick requests a read every 100 ms, whose changes carry its moment
//   read-fails       a failed read reports its flags, and the next working read brings the change
//                    with the moment INT fell
//   unnoted-edge     a change no fall of INT announced carries the moment of the read
//   listeners        attach() refuses a held pin, no pin and no function with a warning, and each
//                    driver gets its pins only
//   second-expander  a second port expander finds INT held, warns and starts no transfer
//
// One port expander holds INT for the whole program and set-up attaches it, so the tests run in the
// order above.
//
// Run: pio test -e computer, which runs in CI as well.

#include "io/port-expander.h"
#include "logging/logger.h"
#include <string>
#include <unity.h>

constexpr uint8_t INT_PIN = 1;      // pin-assignment.md: Interrupt from the port expander
constexpr uint8_t ADDRESS = 0x20;   // port-expander design: A0 to A2 at GND
constexpr uint8_t GPPU = 0x06;      // DS20001919F, Table 1-2
constexpr uint8_t GPINTEN = 0x02;   // DS20001919F, Table 1-2
constexpr uint8_t INTF = 0x07;      // DS20001919F, Table 1-2
constexpr uint8_t EVERY_PIN = 0xFF;
constexpr uint8_t READ_BYTES = 3;   // INTF, INTCAP and GPIO
constexpr uint32_t NO_ANSWER = LPI2C_MSR_NDF;
constexpr uint32_t T0_US = 5000000;   // the set-up, some time after the start
constexpr uint32_t READ_US = 570;     // port-expander design: one read on the bus
constexpr uint32_t TICKS_PER_POLL = io::PortExpander::POLL_US / DriverTick::PERIOD_US;
constexpr uint8_t LOW_PINS = 0x0F;    // E-1 to E-4, which the first listener holds
constexpr uint8_t HIGH_PINS = 0x30;   // E-5 and E-6, which taken attaches
constexpr uint8_t E1 = 0x01;
constexpr uint8_t E2 = 0x02;
constexpr uint8_t E3 = 0x04;
constexpr uint8_t E5 = 0x10;
constexpr uint8_t E7 = 0x40;
constexpr uint32_t KEPT = 16;   // the calls a listener notes

// one call of a listener
struct Call {
    uint8_t changed;
    uint8_t levels;
    uint32_t timeUs;
};

// what a listener got
struct Listener {
    Call calls[KEPT] = {};
    uint32_t count = 0;

    io::PortExpander::Change fn() {
        return [this](uint8_t changed, uint8_t levels, uint32_t timeUs) {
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

// Gets whether the log holds a warning with text, once the logger has written what it holds.
static bool warned(const char* who, const char* text) {
    logger.flush();
    logger.update();
    logger.update();
    return logFirst.content.find(std::string(" W ") + who + " " + text + "\n") != std::string::npos;
}

static io::I2cBus bus;
static DriverTick tick;
static io::PortExpander expander(bus, tick);
static Listener low;
static Listener high;

void setUp() {}

void tearDown() {}

// Lets INT fall at timeUs, as the pin interrupt would see it.
static void fall(uint32_t timeUs) {
    GPT2_CNT = timeUs;
    TEST_ASSERT_NOT_NULL(fakePins[INT_PIN].isr);
    fakePins[INT_PIN].isr();
}

// Ends the requested read at timeUs with INTF, INTCAP and GPIO.
static void endRead(uint32_t timeUs, uint8_t intf, uint8_t intcap, uint8_t gpio) {
    GPT2_CNT = timeUs;
    const uint8_t bytes[READ_BYTES] = {intf, intcap, gpio};
    bus.end(*bus.reading, bytes, 0);
}

// Ends the requested read at timeUs with error flags.
static void failRead(uint32_t timeUs, uint32_t errors) {
    GPT2_CNT = timeUs;
    bus.end(*bus.reading, nullptr, errors);
}

static void assertCall(const Call& c, uint8_t changed, uint8_t levels, uint32_t timeUs) {
    TEST_ASSERT_EQUAL_HEX8(changed, c.changed);
    TEST_ASSERT_EQUAL_HEX8(levels, c.levels);
    TEST_ASSERT_EQUAL_UINT32(timeUs, c.timeUs);
}

static void testAbsent() {
    logger.begin(LogFileStart{}, LogFileStart{});
    io::I2cBus deadBus;
    DriverTick deadTick;
    io::PortExpander dead(deadBus, deadTick);
    deadBus.waitErrors = NO_ANSWER;
    Listener l;
    TEST_ASSERT_FALSE(dead.attach(LOW_PINS, l.fn()));
    // The set-up stops at the first write that goes unanswered, and is not tried again.
    TEST_ASSERT_EQUAL_UINT8(1, deadBus.waitedCount);
    TEST_ASSERT_FALSE(dead.attach(HIGH_PINS, l.fn()));
    TEST_ASSERT_EQUAL_UINT8(1, deadBus.waitedCount);
    TEST_ASSERT_EQUAL_HEX8(EVERY_PIN, dead.levels());
    TEST_ASSERT_EQUAL_UINT32(0, dead.lastReadUs());
    TEST_ASSERT_NULL(fakePins[INT_PIN].isr);
    TEST_ASSERT_NULL(fakeTimers.running);
    TEST_ASSERT_TRUE(warned("expander", "the MCP23008 does not answer, error flags 0x400"));
    TEST_ASSERT_TRUE(warned("expander", "the set-up failed, so pins 0x30 stay unattached"));
}

// The MCP23008 answers, but the driver tick has no IntervalTimer for the regular read.
static void testNoTick() {
    io::I2cBus lateBus;
    DriverTick fullTick;
    io::PortExpander late(lateBus, fullTick);
    const uint8_t pins[READ_BYTES] = {0, EVERY_PIN & ~E1, EVERY_PIN & ~E1};
    lateBus.waitIn = pins;
    fakeTimers.refuse = true;
    Listener l;
    TEST_ASSERT_FALSE(late.attach(LOW_PINS, l.fn()));
    fakeTimers.refuse = false;
    TEST_ASSERT_EQUAL_UINT8(READ_BYTES, lateBus.waitedCount);
    // The levels of the first read are dropped, since no read would ever renew them.
    TEST_ASSERT_EQUAL_HEX8(EVERY_PIN, late.levels());
    TEST_ASSERT_EQUAL_UINT32(0, late.lastReadUs());
    TEST_ASSERT_NULL(fakePins[INT_PIN].isr);
    TEST_ASSERT_EQUAL_UINT32(0, l.count);
    TEST_ASSERT_TRUE(warned("expander", "the driver tick refused the port expander's reads"));
}

// A restart of the Teensy left INT low after E-1 fell, and E-1 is still low.
static void testSetUp() {
    GPT2_CNT = T0_US;
    const uint8_t atStart[READ_BYTES] = {E1, EVERY_PIN & ~E1, EVERY_PIN & ~E1};
    bus.waitIn = atStart;
    TEST_ASSERT_TRUE(expander.attach(LOW_PINS, low.fn()));
    bus.waitIn = nullptr;

    TEST_ASSERT_EQUAL_UINT8(READ_BYTES, bus.waitedCount);
    const io::I2cTransfer& pullUps = *bus.waited[0];
    TEST_ASSERT_EQUAL_HEX8(ADDRESS, pullUps.address);
    TEST_ASSERT_EQUAL_UINT8(2, pullUps.outCount);
    TEST_ASSERT_EQUAL_HEX8(GPPU, pullUps.out[0]);
    TEST_ASSERT_EQUAL_HEX8(EVERY_PIN, pullUps.out[1]);
    const io::I2cTransfer& interruptsOn = *bus.waited[1];
    TEST_ASSERT_EQUAL_HEX8(ADDRESS, interruptsOn.address);
    TEST_ASSERT_EQUAL_UINT8(2, interruptsOn.outCount);
    TEST_ASSERT_EQUAL_HEX8(GPINTEN, interruptsOn.out[0]);
    TEST_ASSERT_EQUAL_HEX8(EVERY_PIN, interruptsOn.out[1]);
    const io::I2cTransfer& read = *bus.waited[2];
    TEST_ASSERT_EQUAL_PTR(bus.reading, &read);
    TEST_ASSERT_EQUAL_HEX8(ADDRESS, read.address);
    TEST_ASSERT_EQUAL_UINT8(1, read.outCount);
    TEST_ASSERT_EQUAL_HEX8(INTF, read.out[0]);
    TEST_ASSERT_EQUAL_UINT8(READ_BYTES, read.inCount);

    // The first read sets the levels, and no driver hears of them.
    TEST_ASSERT_EQUAL_HEX8(EVERY_PIN & ~E1, expander.levels());
    TEST_ASSERT_EQUAL_UINT32(T0_US, expander.lastReadUs());
    TEST_ASSERT_EQUAL_UINT32(0, expander.errors());
    TEST_ASSERT_EQUAL_UINT32(0, low.count);
    TEST_ASSERT_EQUAL_INT(INPUT, fakePins[INT_PIN].mode);
    TEST_ASSERT_EQUAL_INT(FALLING, fakePins[INT_PIN].interruptMode);
    TEST_ASSERT_NOT_NULL(fakePins[INT_PIN].isr);
    TEST_ASSERT_NOT_NULL(fakeTimers.running);
    TEST_ASSERT_EQUAL_UINT32(DriverTick::PERIOD_US, fakeTimers.periodUs);
}

static void testSnapshot() {
    uint32_t t = T0_US + READ_US;
    // E-2 falls as well.
    const uint32_t requests = bus.reading->requests;
    fall(t);
    TEST_ASSERT_EQUAL_UINT32(requests + 1, bus.reading->requests);
    endRead(t + READ_US, E2, EVERY_PIN & ~(E1 | E2), EVERY_PIN & ~(E1 | E2));
    TEST_ASSERT_EQUAL_UINT32(1, low.count);
    assertCall(low.calls[0], E2, EVERY_PIN & ~(E1 | E2), t);
    TEST_ASSERT_EQUAL_HEX8(EVERY_PIN & ~(E1 | E2), expander.levels());
    TEST_ASSERT_EQUAL_UINT32(t + READ_US, expander.lastReadUs());

    // E-3 falls and rises again before the read: INTCAP holds it low, GPIO high again.
    t += io::PortExpander::POLL_US / 2;
    fall(t);
    endRead(t + READ_US, E3, EVERY_PIN & ~(E1 | E2 | E3), EVERY_PIN & ~(E1 | E2));
    TEST_ASSERT_EQUAL_UINT32(3, low.count);
    assertCall(low.calls[1], E3, EVERY_PIN & ~(E1 | E2 | E3), t);
    assertCall(low.calls[2], E3, EVERY_PIN & ~(E1 | E2), t);

    // E-7 belongs to no driver: its change only moves the levels.
    t += io::PortExpander::POLL_US / 2;
    fall(t);
    endRead(t + READ_US, E7, EVERY_PIN & ~(E1 | E2 | E7), EVERY_PIN & ~(E1 | E2 | E7));
    TEST_ASSERT_EQUAL_UINT32(3, low.count);
    TEST_ASSERT_EQUAL_HEX8(EVERY_PIN & ~(E1 | E2 | E7), expander.levels());

    // Every pin is released again, and a read that finds nothing new calls nobody.
    t += io::PortExpander::POLL_US / 2;
    fall(t);
    endRead(t + READ_US, E1 | E2 | E7, EVERY_PIN, EVERY_PIN);
    TEST_ASSERT_EQUAL_UINT32(4, low.count);
    assertCall(low.calls[3], E1 | E2, EVERY_PIN, t);
    endRead(t + 2 * READ_US, 0, EVERY_PIN, EVERY_PIN);
    TEST_ASSERT_EQUAL_UINT32(4, low.count);
    low.count = 0;
}

static void testPoll() {
    const uint32_t requests = bus.reading->requests;
    for (uint32_t i = 0; i < TICKS_PER_POLL - 1; ++i) {
        fakeTimers.running->fire();
    }
    TEST_ASSERT_EQUAL_UINT32(requests, bus.reading->requests);
    fakeTimers.running->fire();
    TEST_ASSERT_EQUAL_UINT32(requests + 1, bus.reading->requests);
    // INT did not fall, yet GPIO shows E-1 low: the change carries the read's moment.
    const uint32_t t = T0_US + 2 * io::PortExpander::POLL_US;
    endRead(t, 0, EVERY_PIN, EVERY_PIN & ~E1);
    TEST_ASSERT_EQUAL_UINT32(1, low.count);
    assertCall(low.calls[0], E1, EVERY_PIN & ~E1, t);
    endRead(t + io::PortExpander::POLL_US, 0, EVERY_PIN, EVERY_PIN);
    TEST_ASSERT_EQUAL_UINT32(2, low.count);
    assertCall(low.calls[1], E1, EVERY_PIN, t + io::PortExpander::POLL_US);
    low.count = 0;
}

static void testReadFails() {
    const uint32_t t = T0_US + 4 * io::PortExpander::POLL_US;
    const uint32_t goodUs = expander.lastReadUs();
    fall(t);
    failRead(t + READ_US, NO_ANSWER);
    TEST_ASSERT_EQUAL_UINT32(0, low.count);
    TEST_ASSERT_EQUAL_HEX32(NO_ANSWER, expander.errors());
    TEST_ASSERT_EQUAL_UINT32(goodUs, expander.lastReadUs());
    TEST_ASSERT_EQUAL_HEX8(EVERY_PIN, expander.levels());
    // INT stays low, and the driver tick's read finds the change.
    const uint32_t pollUs = t + io::PortExpander::POLL_US;
    endRead(pollUs, E2, EVERY_PIN & ~E2, EVERY_PIN & ~E2);
    TEST_ASSERT_EQUAL_UINT32(1, low.count);
    assertCall(low.calls[0], E2, EVERY_PIN & ~E2, t);
    TEST_ASSERT_EQUAL_UINT32(pollUs, expander.lastReadUs());
    // The flags stay until the next failure.
    TEST_ASSERT_EQUAL_HEX32(NO_ANSWER, expander.errors());
    endRead(pollUs + io::PortExpander::POLL_US, 0, EVERY_PIN, EVERY_PIN);
    low.count = 0;
}

static void testUnnotedEdge() {
    // INTF shows a change whose fall the pin interrupt never saw.
    const uint32_t t = T0_US + 8 * io::PortExpander::POLL_US;
    endRead(t, E3, EVERY_PIN & ~E3, EVERY_PIN & ~E3);
    TEST_ASSERT_EQUAL_UINT32(1, low.count);
    assertCall(low.calls[0], E3, EVERY_PIN & ~E3, t);
    endRead(t + io::PortExpander::POLL_US, 0, EVERY_PIN, EVERY_PIN);
    low.count = 0;
}

static void testListeners() {
    TEST_ASSERT_FALSE(expander.attach(E3 | E5, high.fn()));
    TEST_ASSERT_FALSE(expander.attach(0, high.fn()));
    TEST_ASSERT_FALSE(expander.attach(HIGH_PINS, io::PortExpander::Change{}));
    TEST_ASSERT_TRUE(warned("expander", "pins 0x04 are held by another driver"));
    TEST_ASSERT_TRUE(warned("expander", "attach() got no pin or no function"));
    TEST_ASSERT_TRUE(expander.attach(HIGH_PINS, high.fn()));
    // The set-up ran once.
    TEST_ASSERT_EQUAL_UINT8(READ_BYTES, bus.waitedCount);

    const uint32_t t = T0_US + 10 * io::PortExpander::POLL_US;
    fall(t);
    endRead(t + READ_US, E1 | E5, EVERY_PIN & ~(E1 | E5), EVERY_PIN & ~(E1 | E5));
    TEST_ASSERT_EQUAL_UINT32(1, low.count);
    assertCall(low.calls[0], E1, EVERY_PIN & ~(E1 | E5), t);
    TEST_ASSERT_EQUAL_UINT32(1, high.count);
    assertCall(high.calls[0], E5, EVERY_PIN & ~(E1 | E5), t);
    endRead(t + io::PortExpander::POLL_US, 0, EVERY_PIN, EVERY_PIN);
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
    TEST_ASSERT_EQUAL_HEX8(EVERY_PIN, other.levels());
    TEST_ASSERT_EQUAL_UINT32(0, other.lastReadUs());
    // The first port expander keeps INT.
    const uint32_t t = T0_US + 12 * io::PortExpander::POLL_US;
    fall(t);
    endRead(t + READ_US, E1, EVERY_PIN & ~E1, EVERY_PIN & ~E1);
    TEST_ASSERT_EQUAL_UINT32(1, low.count);
    TEST_ASSERT_EQUAL_UINT32(0, l.count);
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(testAbsent);
    RUN_TEST(testNoTick);
    RUN_TEST(testSetUp);
    RUN_TEST(testSnapshot);
    RUN_TEST(testPoll);
    RUN_TEST(testReadFails);
    RUN_TEST(testUnnotedEdge);
    RUN_TEST(testListeners);
    RUN_TEST(testSecondExpander);
    return UNITY_END();
}
