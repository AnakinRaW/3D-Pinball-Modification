// Tests on the computer whether the contact driver turns the port expander's changes into one
// CONTACT_CLOSED per closure and reports the contacts failed once the port expander stops
// answering. The real port expander runs with both chips on a fake I²C bus, and a test ends each
// chip's read with the three bytes INTF, INTCAP and GPIO it wants, after a fall of INT through the
// fake pin.
//
//   missing-chip   without an MCP23008 the machine has no contacts: begin() succeeds without a
//                  warning and nothing fails
//   no-first-chip  a missing first MCP23008 leaves the driver working, without a warning
//   no-second-chip a missing second MCP23008 leaves the driver working, without a warning
//   at-start       begin() takes the contacts' pins, a closed contact shows in closed() without
//                  an event, and a contact open at begin() counts as open long enough
//   switch-pins    the contacts take every pin the switches leave free, the foils' pins always,
//                  and begin() fixes them
//   sources        each contact gives its pin as the source, and the switches' pins give
//                  nothing
//   quiet-time     a contact open for less than 10 ms before it closes gives no event, a contact
//                  that closes and opens before the read gives one
//   wrap           the quiet time holds across the wrap of nowUs()
//   reads-fail     reads of either chip that fail for 1 s report part 0 failed with that chip's
//                  flags, and a working read recovers it
//   second-driver  a second driver finds the pins held, warns and answers with empty data
//   queue-full     a driver whose queue the event queue refuses warns and leaves the pins free
//
// One driver holds the pins for the whole program, with the toggle switch moved to E-12, and
// at-start begins it. missing-chip,
// no-first-chip and no-second-chip leave INT free and run before it.
//
// Run: pio test -e computer, which runs in CI as well.

#include "core/pins.h"
#include "drivers/contacts.h"
#include "logging/logger.h"
#include <string>
#include <unity.h>

constexpr uint8_t FIRST_EXPANDER = 0x20;    // port-expander design: the first chip
constexpr uint8_t SECOND_EXPANDER = 0x21;   // port-expander design: the second chip
// both chips' IOCON, GPPU and GPINTEN, then both reads
constexpr uint8_t SET_UP_TRANSFERS = 8;
constexpr uint8_t FIRST_READ = 6;    // the first chip's read among the set-up's transfers
constexpr uint8_t SECOND_READ = 7;   // the second chip's read
constexpr uint8_t CHIP_PINS = 8;
constexpr uint16_t EVERY_PIN = 0xFFFF;
constexpr uint8_t READ_BYTES = 3;   // INTF, INTCAP and GPIO
constexpr uint32_t NO_ANSWER = LPI2C_MSR_NDF;
constexpr uint32_t LOST = 1u << 11;   // RM LPI2C, MSR: arbitration lost, a flag apart from NDF
constexpr uint32_t T0_US = 5000000;   // begin(), some time after the start
constexpr uint32_t READ_US = 570;     // port-expander design: one read on the bus
constexpr uint32_t US_PER_MS = 1000;
constexpr uint32_t QUIET_US = ContactDriver::QUIET_US;
constexpr uint32_t FAIL_US = ContactDriver::FAIL_MS * US_PER_MS;
constexpr uint32_t LONG_US = 1000000;   // a contact open this long counts its next closure
constexpr uint16_t E1 = 0x0001;
constexpr uint16_t E2 = 0x0002;
constexpr uint16_t E11 = 0x0400;
constexpr SwitchPins MOVED = {12, 9, 10};   // the toggle switch on E-12, E-3 left to a contact
constexpr uint16_t MOVED_FREE = 0xF4FF;     // every pin but E-9, E-10 and E-12
constexpr uint32_t EVENTS = 8;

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

// Gets how often the log holds a line of the level with text, once the logger has written what it
// holds.
static uint32_t lines(const char* level, const char* who, const char* text) {
    logger.flush();
    logger.update();
    logger.update();
    const std::string line = std::string(" ") + level + " " + who + " " + text + "\n";
    uint32_t n = 0;
    for (size_t at = logFirst.content.find(line); at != std::string::npos;
         at = logFirst.content.find(line, at + 1)) {
        ++n;
    }
    return n;
}

// Gets how often the log holds a warning with text.
static uint32_t warnings(const char* who, const char* text) {
    return lines("W", who, text);
}

// Gets whether the log holds a warning with text.
static bool warned(const char* who, const char* text) {
    return warnings(who, text) != 0;
}

static io::I2cBus bus;
static DriverTick tick;
static io::PortExpander expander(bus, tick);
static EventQueue queue;
static ContactDriver contacts(expander, queue);
static DriverEvent out[EVENTS];
static io::I2cTransfer* firstRead = nullptr;
static io::I2cTransfer* secondRead = nullptr;

void setUp() {}

void tearDown() {}

// Ends chip's read with the chip's pins at the fall and at the read, or with errors.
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
// and at the read. A pin whose bit is set is open. firstErrors and secondErrors fail a chip's read.
static void change(uint32_t timeUs, uint16_t atFall, uint16_t atRead, uint32_t firstErrors = 0,
                   uint32_t secondErrors = 0) {
    GPT2_CNT = timeUs;
    TEST_ASSERT_NOT_NULL(fakePins[pins::EXPANDER_INT].isr);
    fakePins[pins::EXPANDER_INT].isr();
    GPT2_CNT = timeUs + READ_US;
    endRead(*firstRead, 0, atFall, atRead, firstErrors);
    endRead(*secondRead, 1, atFall, atRead, secondErrors);
}

// Sets every pin to levels at timeUs, at the fall and at the read alike.
static void set(uint32_t timeUs, uint16_t levels) {
    change(timeUs, levels, levels);
}

// Gets the events published since the last call.
static uint32_t taken() {
    return queue.read(out, EVENTS);
}

// Requires e to be the closure of source at timeUs, after the contact was open for openUs, 0 for
// any time the driver publishes a closure after.
static void assertClosed(const DriverEvent& e, uint8_t source, uint32_t timeUs,
                         uint32_t openUs = 0) {
    TEST_ASSERT_EQUAL_UINT16(uint16_t(DriverEventType::CONTACT_CLOSED), uint16_t(e.type));
    TEST_ASSERT_EQUAL_UINT8(source, e.source);
    TEST_ASSERT_EQUAL_UINT32(timeUs, e.time);
    const uint32_t openedFor = payload<DriverEventType::CONTACT_CLOSED>(e);
    TEST_ASSERT_GREATER_OR_EQUAL_UINT32(QUIET_US, openedFor);
    if (openUs != 0) {
        TEST_ASSERT_EQUAL_UINT32(openUs, openedFor);
    }
}

// E-2 is closed at the start, and E-1 closes right after begin().
static void testAtStart() {
    TEST_ASSERT_EQUAL_UINT16(0, contacts.closed());
    TEST_ASSERT_EQUAL_UINT16(0, contacts.failed().parts);
    GPT2_CNT = T0_US;
    // Both chips read the same bytes, so E-10 is closed as well, which no contact takes.
    const uint8_t atStart[READ_BYTES] = {0, uint8_t(~E2), uint8_t(~E2)};
    bus.waitIn = atStart;
    contacts.configure(MOVED);
    TEST_ASSERT_TRUE(contacts.begin());
    bus.waitIn = nullptr;
    // A second call answers as the first and sets nothing up again.
    TEST_ASSERT_TRUE(contacts.begin());
    TEST_ASSERT_EQUAL_UINT8(SET_UP_TRANSFERS, bus.waitedCount);
    TEST_ASSERT_EQUAL_HEX16(contacts.pins(), contacts.fitted());
    firstRead = bus.waited[FIRST_READ];
    secondRead = bus.waited[SECOND_READ];
    TEST_ASSERT_EQUAL_HEX16(E2, contacts.closed());
    TEST_ASSERT_EQUAL_UINT32(0, taken());

    set(T0_US + 1, EVERY_PIN & ~(E1 | E2));
    TEST_ASSERT_EQUAL_UINT32(1, taken());
    assertClosed(out[0], 0, T0_US + 1, ContactDriver::START_OPEN_US + 1);
    TEST_ASSERT_EQUAL_HEX16(E1 | E2, contacts.closed());
    // Opening gives no event.
    set(T0_US + LONG_US, EVERY_PIN);
    TEST_ASSERT_EQUAL_UINT32(0, taken());
    TEST_ASSERT_EQUAL_UINT16(0, contacts.closed());
}

static void testSwitchPins() {
    ContactDriver stock(expander, queue);
    TEST_ASSERT_EQUAL_HEX16(0xFCFB, stock.pins());
    TEST_ASSERT_EQUAL_HEX16(0xFCF8, stock.targetPins());
    stock.configure(MOVED);
    TEST_ASSERT_EQUAL_HEX16(MOVED_FREE, stock.pins());
    TEST_ASSERT_EQUAL_HEX16(MOVED_FREE & ~(E1 | E2), stock.targetPins());
    // A switch on a foil's pin leaves the foil a contact.
    stock.configure({1, 9, 10});
    TEST_ASSERT_EQUAL_HEX16(0xFCFF, stock.pins());
    // The driver begun keeps its pins.
    contacts.configure(SwitchPins{});
    TEST_ASSERT_EQUAL_HEX16(MOVED_FREE, contacts.pins());
}

static void testSources() {
    uint32_t t = T0_US + 2 * LONG_US;
    for (uint8_t i = 0; i < io::PortExpander::PINS; ++i) {
        const uint16_t bit = uint16_t(1u << i);
        if ((contacts.pins() & bit) == 0) {
            continue;
        }
        const uint32_t before = contacts.closures();
        set(t, uint16_t(EVERY_PIN & ~bit));
        TEST_ASSERT_EQUAL_HEX16(bit, contacts.closed());
        TEST_ASSERT_EQUAL_UINT32(1, taken());
        assertClosed(out[0], i, t);
        TEST_ASSERT_EQUAL_UINT32(before + 1, contacts.closures());
        TEST_ASSERT_EQUAL_UINT8(i, contacts.lastClosed());
        t += LONG_US;
        set(t, EVERY_PIN);
        t += LONG_US;
    }
    // The switches' pins belong to no contact.
    const uint32_t counted = contacts.closures();
    set(t, contacts.pins());
    TEST_ASSERT_EQUAL_UINT16(0, contacts.closed());
    TEST_ASSERT_EQUAL_UINT32(0, taken());
    set(t + LONG_US, EVERY_PIN);
    TEST_ASSERT_EQUAL_UINT32(0, taken());
    TEST_ASSERT_EQUAL_UINT32(counted, contacts.closures());
}

static void testQuietTime() {
    // E-1 closes, opens for just under the quiet time, closes, opens for the quiet time, closes.
    const uint32_t t = T0_US + 20 * LONG_US;
    const uint32_t counted = contacts.closures();
    set(t, uint16_t(EVERY_PIN & ~E1));
    set(t + LONG_US, EVERY_PIN);
    set(t + LONG_US + QUIET_US - 1, uint16_t(EVERY_PIN & ~E1));
    TEST_ASSERT_EQUAL_UINT32(1, taken());
    assertClosed(out[0], 0, t);
    const uint32_t opened = t + 2 * LONG_US;
    set(opened, EVERY_PIN);
    set(opened + QUIET_US, uint16_t(EVERY_PIN & ~E1));
    TEST_ASSERT_EQUAL_UINT32(1, taken());
    assertClosed(out[0], 0, opened + QUIET_US, QUIET_US);
    set(opened + LONG_US, EVERY_PIN);

    // E-2 closes and opens again before the read, which INTCAP still shows.
    const uint32_t graze = opened + 2 * LONG_US;
    change(graze, uint16_t(EVERY_PIN & ~E2), EVERY_PIN);
    TEST_ASSERT_EQUAL_UINT32(1, taken());
    assertClosed(out[0], 1, graze);
    TEST_ASSERT_EQUAL_UINT16(0, contacts.closed());
    TEST_ASSERT_EQUAL_UINT32(counted + 3, contacts.closures());
    TEST_ASSERT_EQUAL_UINT8(1, contacts.lastClosed());
}

static void testWrap() {
    // E-1 opens just before the wrap of nowUs() and closes after it.
    const uint32_t opened = UINT32_MAX - QUIET_US / 2;
    set(opened - LONG_US, uint16_t(EVERY_PIN & ~E1));
    taken();
    set(opened, EVERY_PIN);
    set(opened + QUIET_US - 1, uint16_t(EVERY_PIN & ~E1));
    TEST_ASSERT_EQUAL_UINT32(0, taken());
    set(opened + 2 * QUIET_US, EVERY_PIN);
    set(opened + 3 * QUIET_US, uint16_t(EVERY_PIN & ~E1));
    TEST_ASSERT_EQUAL_UINT32(1, taken());
    assertClosed(out[0], 0, opened + 3 * QUIET_US, QUIET_US);
    set(opened + LONG_US, EVERY_PIN);
}

static void testReadsFail() {
    const uint32_t goodUs = T0_US + 40 * LONG_US;
    set(goodUs, EVERY_PIN);
    const uint32_t lastGoodUs = goodUs + READ_US;
    // Every read of the first chip after it fails, and the second chip reads on.
    GPT2_CNT = lastGoodUs + FAIL_US / 2;
    fakePins[pins::EXPANDER_INT].isr();
    bus.end(*firstRead, nullptr, NO_ANSWER);
    endRead(*secondRead, 1, EVERY_PIN, EVERY_PIN);
    GPT2_CNT = lastGoodUs + FAIL_US - 1;
    TEST_ASSERT_EQUAL_UINT16(0, contacts.failed().parts);
    GPT2_CNT = lastGoodUs + FAIL_US;
    const Fault f = contacts.failed();
    TEST_ASSERT_EQUAL_UINT16(1, f.parts);
    TEST_ASSERT_EQUAL_HEX32(NO_ANSWER, f.code);
    // The change INT announced arrives with the next working read, at the moment INT fell.
    GPT2_CNT = lastGoodUs + FAIL_US + READ_US;
    const uint8_t bytes[READ_BYTES] = {uint8_t(E1), uint8_t(~E1), uint8_t(~E1)};
    bus.end(*firstRead, bytes, 0);
    TEST_ASSERT_EQUAL_UINT16(0, contacts.failed().parts);
    TEST_ASSERT_EQUAL_UINT32(1, taken());
    assertClosed(out[0], 0, lastGoodUs + FAIL_US / 2);
    set(lastGoodUs + 2 * FAIL_US, EVERY_PIN);

    // The second chip's reads fail while the first reads on, and E-11 closes meanwhile.
    const uint32_t secondGoodUs = lastGoodUs + 4 * FAIL_US;
    set(secondGoodUs, EVERY_PIN);
    const uint32_t secondLastUs = secondGoodUs + READ_US;
    change(secondLastUs + FAIL_US / 2, uint16_t(EVERY_PIN & ~E11), uint16_t(EVERY_PIN & ~E11), 0,
           LOST);
    TEST_ASSERT_EQUAL_UINT32(0, taken());
    GPT2_CNT = secondLastUs + FAIL_US - 1;
    TEST_ASSERT_EQUAL_UINT16(0, contacts.failed().parts);
    GPT2_CNT = secondLastUs + FAIL_US;
    const Fault second = contacts.failed();
    TEST_ASSERT_EQUAL_UINT16(1, second.parts);
    TEST_ASSERT_EQUAL_HEX32(LOST, second.code);
    // The next working read of the second chip brings E-11's closure and recovers the part.
    endRead(*secondRead, 1, uint16_t(EVERY_PIN & ~E11), uint16_t(EVERY_PIN & ~E11));
    TEST_ASSERT_EQUAL_UINT16(0, contacts.failed().parts);
    TEST_ASSERT_EQUAL_HEX16(E11, contacts.closed());
    TEST_ASSERT_EQUAL_UINT32(1, taken());
    assertClosed(out[0], 10, secondLastUs + FAIL_US / 2);
    set(secondLastUs + 2 * FAIL_US, EVERY_PIN);
}

// The second driver lives as long as the queue it attaches to.
static ContactDriver second(expander, queue);

static void testSecondDriver() {
    const uint32_t before = warnings("contacts", "the port expander refused the contacts' pins");
    TEST_ASSERT_FALSE(second.begin());
    TEST_ASSERT_FALSE(second.begin());
    TEST_ASSERT_EQUAL_UINT32(before + 1,
                             warnings("contacts", "the port expander refused the contacts' pins"));
    const uint32_t t = T0_US + 60 * LONG_US;
    set(t, uint16_t(EVERY_PIN & ~E1));
    TEST_ASSERT_EQUAL_UINT16(0, second.closed());
    TEST_ASSERT_EQUAL_HEX16(E1, contacts.closed());
    GPT2_CNT = t + 10 * FAIL_US;
    TEST_ASSERT_EQUAL_UINT16(0, second.failed().parts);
    // The first driver keeps its events.
    TEST_ASSERT_EQUAL_UINT32(1, taken());
    assertClosed(out[0], 0, t);
}

// No chip answers. The driver tick refuses the port expander's read as well, so INT stays free for
// the driver that at-start begins.
static void testMissingChip() {
    io::I2cBus otherBus;
    DriverTick fullTick;
    io::PortExpander other(otherBus, fullTick);
    EventQueue otherQueue;
    ContactDriver blind(other, otherQueue);
    otherBus.waitErrors = NO_ANSWER;
    fakeTimers.refuse = true;
    TEST_ASSERT_TRUE(blind.begin());
    fakeTimers.refuse = false;
    TEST_ASSERT_TRUE(blind.begin());
    TEST_ASSERT_EQUAL_UINT32(
        1, lines("I", "contacts", "no MCP23008 answers, so there are no contacts"));
    TEST_ASSERT_FALSE(warned("contacts", "the port expander refused the contacts' pins"));
    TEST_ASSERT_EQUAL_UINT16(0, blind.failed().parts);
    TEST_ASSERT_EQUAL_UINT16(0, blind.fitted());
    TEST_ASSERT_EQUAL_UINT16(0, blind.closed());
    TEST_ASSERT_NULL(fakePins[pins::EXPANDER_INT].isr);
}

// Only the second chip answers. The driver tick refuses the port expander's read, so INT stays
// free for the driver that at-start begins, and begin() fails for that reason alone.
static void testNoFirstChip() {
    io::I2cBus otherBus;
    DriverTick fullTick;
    io::PortExpander other(otherBus, fullTick);
    EventQueue otherQueue;
    ContactDriver oneChip(other, otherQueue);
    otherBus.missing = FIRST_EXPANDER;
    const uint32_t refusals = warnings("contacts", "the port expander refused the contacts' pins");
    fakeTimers.refuse = true;
    TEST_ASSERT_FALSE(oneChip.begin());
    fakeTimers.refuse = false;
    TEST_ASSERT_FALSE(other.fitted(0));
    TEST_ASSERT_TRUE(other.fitted(1));
    TEST_ASSERT_EQUAL_UINT16(0, oneChip.failed().parts);
    TEST_ASSERT_EQUAL_UINT32(
        1, lines("I", "contacts", "no MCP23008 reads E-1 to E-8, so no contact there is seen"));
    TEST_ASSERT_EQUAL_UINT32(refusals + 1,
                             warnings("contacts", "the port expander refused the contacts' pins"));
    TEST_ASSERT_NULL(fakePins[pins::EXPANDER_INT].isr);
}

// Only the first chip answers. The driver tick refuses the port expander's read, so INT stays free
// for the driver that at-start begins, and begin() fails for that reason alone.
static void testNoSecondChip() {
    io::I2cBus otherBus;
    DriverTick fullTick;
    io::PortExpander other(otherBus, fullTick);
    EventQueue otherQueue;
    ContactDriver oneChip(other, otherQueue);
    otherBus.missing = SECOND_EXPANDER;
    fakeTimers.refuse = true;
    TEST_ASSERT_FALSE(oneChip.begin());
    fakeTimers.refuse = false;
    TEST_ASSERT_TRUE(other.fitted(0));
    TEST_ASSERT_FALSE(other.fitted(1));
    TEST_ASSERT_EQUAL_UINT16(0, oneChip.failed().parts);
    TEST_ASSERT_EQUAL_UINT32(
        1, lines("I", "contacts", "no MCP23008 reads E-9 to E-16, so no contact there is seen"));
    TEST_ASSERT_TRUE(warned("contacts", "the port expander refused the contacts' pins"));
    TEST_ASSERT_NULL(fakePins[pins::EXPANDER_INT].isr);
}

// An event queue that takes no further queue.
static EventQueue fullQueue;
static DriverEvent fullStorage[EventQueue::PRODUCERS][1];
static ContactDriver refused(expander, fullQueue);

static void testQueueFull() {
    EventQueue::Producer* p = nullptr;
    for (auto& s : fullStorage) {
        TEST_ASSERT_TRUE(fullQueue.attach(s, 1, p));
    }
    const uint8_t waited = bus.waitedCount;
    TEST_ASSERT_FALSE(refused.begin());
    TEST_ASSERT_TRUE(warned("contacts", "the event queue takes no further queue"));
    // The driver never asks the port expander for the pins.
    TEST_ASSERT_EQUAL_UINT8(waited, bus.waitedCount);
    TEST_ASSERT_EQUAL_UINT16(0, refused.closed());
}

int main() {
    logger.begin(LogFileStart{}, LogFileStart{});
    UNITY_BEGIN();
    RUN_TEST(testMissingChip);
    RUN_TEST(testNoFirstChip);
    RUN_TEST(testNoSecondChip);
    RUN_TEST(testAtStart);
    RUN_TEST(testSwitchPins);
    RUN_TEST(testSources);
    RUN_TEST(testQuietTime);
    RUN_TEST(testWrap);
    RUN_TEST(testReadsFail);
    RUN_TEST(testSecondDriver);
    RUN_TEST(testQueueFull);
    return UNITY_END();
}
