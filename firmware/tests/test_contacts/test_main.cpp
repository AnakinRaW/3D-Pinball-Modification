// Tests on the computer whether the contact driver turns the port expander's changes into one
// CONTACT_CLOSED per closure and reports the contacts failed once the port expander stops
// answering. The real port expander runs on a fake I²C bus, and a test ends each read with the
// three bytes INTF, INTCAP and GPIO it wants, after a fall of INT through the fake pin.
//
//   missing-chip   begin() fails while no MCP23008 reads E-1 to E-8, with a warning, and part 0
//                  stays failed
//   at-start       begin() takes the contacts' pins, a closed contact shows in closed() without
//                  an event, and a contact open at begin() counts as open long enough
//   sources        each contact gives its pin as the source, and E-3 and E-8 give nothing
//   quiet-time     a contact open for less than 10 ms before it closes gives no event, a contact
//                  that closes and opens before the read gives one
//   wrap           the quiet time holds across the wrap of nowUs()
//   reads-fail     reads that fail for 1 s report part 0 failed with their flags, and a working
//                  read recovers it
//   second-driver  a second driver finds the pins held, warns and answers with empty data
//   queue-full     a driver whose queue the event queue refuses warns and leaves the pins free
//
// One driver holds the pins for the whole program, and at-start begins it. missing-chip leaves INT
// free and runs before it.
//
// Run: pio test -e computer, which runs in CI as well.

#include "drivers/contacts.h"
#include "logging/logger.h"
#include <string>
#include <unity.h>

constexpr uint8_t FIRST_EXPANDER = 0x20;    // port-expander design: the first chip
constexpr uint8_t SECOND_EXPANDER = 0x21;   // port-expander design: a second chip, left out
// the first chip's IOCON, GPPU and GPINTEN, the second chip's IOCON and one read
constexpr uint8_t SET_UP_TRANSFERS = 5;
constexpr uint8_t INT_PIN = 1;   // pin-assignment.md: Interrupt from the port expander
constexpr uint8_t EVERY_PIN = 0xFF;
constexpr uint8_t READ_BYTES = 3;   // INTF, INTCAP and GPIO
constexpr uint32_t NO_ANSWER = LPI2C_MSR_NDF;
constexpr uint32_t T0_US = 5000000;   // begin(), some time after the start
constexpr uint32_t READ_US = 570;     // port-expander design: one read on the bus
constexpr uint32_t US_PER_MS = 1000;
constexpr uint32_t QUIET_US = ContactDriver::QUIET_US;
constexpr uint32_t FAIL_US = ContactDriver::FAIL_MS * US_PER_MS;
constexpr uint32_t LONG_US = 1000000;   // a contact open this long counts its next closure
constexpr uint8_t E1 = 0x01;
constexpr uint8_t E2 = 0x02;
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
static EventQueue queue;
static ContactDriver contacts(expander, queue);
static DriverEvent out[EVENTS];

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

// Gets the events published since the last call.
static uint32_t taken() {
    return queue.read(out, EVENTS);
}

static void assertClosed(const DriverEvent& e, uint8_t source, uint32_t timeUs) {
    TEST_ASSERT_EQUAL_UINT16(uint16_t(DriverEventType::CONTACT_CLOSED), uint16_t(e.type));
    TEST_ASSERT_EQUAL_UINT8(source, e.source);
    TEST_ASSERT_EQUAL_UINT32(timeUs, e.time);
    TEST_ASSERT_EQUAL_HEX32(0, e.payload);
    (void)payload<DriverEventType::CONTACT_CLOSED>(e);
}

// E-2 is closed at the start, and E-1 closes right after begin().
static void testAtStart() {
    TEST_ASSERT_EQUAL_UINT8(0, contacts.closed());
    TEST_ASSERT_EQUAL_UINT16(0, contacts.failed().parts);
    GPT2_CNT = T0_US;
    const uint8_t atStart[READ_BYTES] = {0, EVERY_PIN & ~E2, EVERY_PIN & ~E2};
    bus.waitIn = atStart;
    TEST_ASSERT_TRUE(contacts.begin());
    bus.waitIn = nullptr;
    // A second call answers as the first and sets nothing up again.
    TEST_ASSERT_TRUE(contacts.begin());
    TEST_ASSERT_EQUAL_UINT8(SET_UP_TRANSFERS, bus.waitedCount);
    TEST_ASSERT_EQUAL_HEX8(E2, contacts.closed());
    TEST_ASSERT_EQUAL_UINT32(0, taken());

    set(T0_US + 1, EVERY_PIN & ~(E1 | E2));
    TEST_ASSERT_EQUAL_UINT32(1, taken());
    assertClosed(out[0], 0, T0_US + 1);
    TEST_ASSERT_EQUAL_HEX8(E1 | E2, contacts.closed());
    // Opening gives no event.
    set(T0_US + LONG_US, EVERY_PIN);
    TEST_ASSERT_EQUAL_UINT32(0, taken());
    TEST_ASSERT_EQUAL_UINT8(0, contacts.closed());
}

static void testSources() {
    uint32_t t = T0_US + 2 * LONG_US;
    for (uint8_t i = 0; i < io::PortExpander::PINS; ++i) {
        const uint8_t bit = uint8_t(1u << i);
        if ((ContactDriver::PINS & bit) == 0) {
            continue;
        }
        set(t, EVERY_PIN & ~bit);
        TEST_ASSERT_EQUAL_HEX8(bit, contacts.closed());
        TEST_ASSERT_EQUAL_UINT32(1, taken());
        assertClosed(out[0], i, t);
        t += LONG_US;
        set(t, EVERY_PIN);
        t += LONG_US;
    }
    // E-3 and E-8 belong to no contact.
    set(t, ContactDriver::PINS);
    TEST_ASSERT_EQUAL_UINT8(0, contacts.closed());
    TEST_ASSERT_EQUAL_UINT32(0, taken());
    set(t + LONG_US, EVERY_PIN);
    TEST_ASSERT_EQUAL_UINT32(0, taken());
}

static void testQuietTime() {
    // E-1 closes, opens for just under the quiet time, closes, opens for the quiet time, closes.
    const uint32_t t = T0_US + 20 * LONG_US;
    set(t, EVERY_PIN & ~E1);
    set(t + LONG_US, EVERY_PIN);
    set(t + LONG_US + QUIET_US - 1, EVERY_PIN & ~E1);
    TEST_ASSERT_EQUAL_UINT32(1, taken());
    assertClosed(out[0], 0, t);
    const uint32_t opened = t + 2 * LONG_US;
    set(opened, EVERY_PIN);
    set(opened + QUIET_US, EVERY_PIN & ~E1);
    TEST_ASSERT_EQUAL_UINT32(1, taken());
    assertClosed(out[0], 0, opened + QUIET_US);
    set(opened + LONG_US, EVERY_PIN);

    // E-2 closes and opens again before the read, which INTCAP still shows.
    const uint32_t graze = opened + 2 * LONG_US;
    change(graze, EVERY_PIN & ~E2, EVERY_PIN);
    TEST_ASSERT_EQUAL_UINT32(1, taken());
    assertClosed(out[0], 1, graze);
    TEST_ASSERT_EQUAL_UINT8(0, contacts.closed());
}

static void testWrap() {
    // E-1 opens just before the wrap of nowUs() and closes after it.
    const uint32_t opened = UINT32_MAX - QUIET_US / 2;
    set(opened - LONG_US, EVERY_PIN & ~E1);
    taken();
    set(opened, EVERY_PIN);
    set(opened + QUIET_US - 1, EVERY_PIN & ~E1);
    TEST_ASSERT_EQUAL_UINT32(0, taken());
    set(opened + 2 * QUIET_US, EVERY_PIN);
    set(opened + 3 * QUIET_US, EVERY_PIN & ~E1);
    TEST_ASSERT_EQUAL_UINT32(1, taken());
    assertClosed(out[0], 0, opened + 3 * QUIET_US);
    set(opened + LONG_US, EVERY_PIN);
}

static void testReadsFail() {
    const uint32_t goodUs = T0_US + 40 * LONG_US;
    set(goodUs, EVERY_PIN);
    const uint32_t lastGoodUs = goodUs + READ_US;
    // Every read after it fails.
    GPT2_CNT = lastGoodUs + FAIL_US / 2;
    fakePins[INT_PIN].isr();
    bus.end(*bus.reading, nullptr, NO_ANSWER);
    GPT2_CNT = lastGoodUs + FAIL_US - 1;
    TEST_ASSERT_EQUAL_UINT16(0, contacts.failed().parts);
    GPT2_CNT = lastGoodUs + FAIL_US;
    const Fault f = contacts.failed();
    TEST_ASSERT_EQUAL_UINT16(1, f.parts);
    TEST_ASSERT_EQUAL_HEX32(NO_ANSWER, f.code);
    // The change INT announced arrives with the next working read, at the moment INT fell.
    GPT2_CNT = lastGoodUs + FAIL_US + READ_US;
    const uint8_t bytes[READ_BYTES] = {E1, EVERY_PIN & ~E1, EVERY_PIN & ~E1};
    bus.end(*bus.reading, bytes, 0);
    TEST_ASSERT_EQUAL_UINT16(0, contacts.failed().parts);
    TEST_ASSERT_EQUAL_UINT32(1, taken());
    assertClosed(out[0], 0, lastGoodUs + FAIL_US / 2);
    set(lastGoodUs + 2 * FAIL_US, EVERY_PIN);
}

// The second driver lives as long as the queue it attaches to.
static ContactDriver second(expander, queue);

static void testSecondDriver() {
    TEST_ASSERT_FALSE(second.begin());
    TEST_ASSERT_FALSE(second.begin());
    TEST_ASSERT_TRUE(warned("contacts", "the port expander refused the contacts' pins"));
    const uint32_t t = T0_US + 60 * LONG_US;
    set(t, EVERY_PIN & ~E1);
    TEST_ASSERT_EQUAL_UINT8(0, second.closed());
    TEST_ASSERT_EQUAL_HEX8(E1, contacts.closed());
    GPT2_CNT = t + 10 * FAIL_US;
    TEST_ASSERT_EQUAL_UINT16(0, second.failed().parts);
    // The first driver keeps its events.
    TEST_ASSERT_EQUAL_UINT32(1, taken());
    assertClosed(out[0], 0, t);
}

// Only the second chip answers. The driver tick refuses the port expander's read as well, so INT
// stays free for the driver that at-start begins.
static void testMissingChip() {
    io::I2cBus otherBus;
    DriverTick fullTick;
    io::PortExpander other(otherBus, fullTick);
    EventQueue otherQueue;
    ContactDriver blind(other, otherQueue);
    otherBus.missing = FIRST_EXPANDER;
    fakeTimers.refuse = true;
    TEST_ASSERT_FALSE(blind.begin());
    fakeTimers.refuse = false;
    TEST_ASSERT_FALSE(blind.begin());
    TEST_ASSERT_TRUE(warned("contacts", "no MCP23008 reads E-1 to E-8, so no contact is seen"));
    TEST_ASSERT_FALSE(warned("contacts", "the port expander refused the contacts' pins"));
    const Fault f = blind.failed();
    TEST_ASSERT_EQUAL_UINT16(1, f.parts);
    TEST_ASSERT_EQUAL_HEX32(NO_ANSWER, f.code);
    TEST_ASSERT_EQUAL_UINT8(0, blind.closed());
    TEST_ASSERT_NULL(fakePins[INT_PIN].isr);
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
    TEST_ASSERT_EQUAL_UINT8(0, refused.closed());
}

int main() {
    bus.missing = SECOND_EXPANDER;
    logger.begin(LogFileStart{}, LogFileStart{});
    UNITY_BEGIN();
    RUN_TEST(testMissingChip);
    RUN_TEST(testAtStart);
    RUN_TEST(testSources);
    RUN_TEST(testQuietTime);
    RUN_TEST(testWrap);
    RUN_TEST(testReadsFail);
    RUN_TEST(testSecondDriver);
    RUN_TEST(testQueueFull);
    return UNITY_END();
}
