// Tests on the computer whether the controls driver turns the toggle switch's changes on E-3 of the
// port expander into one TOGGLE_SWITCHED per flip and always ends on the position the switch rests
// in. The real port expander runs on a fake I²C bus, and an edge is a fall of INT through the fake
// pin followed by the read the fall requests, which a test ends with INTF, INTCAP and GPIO. A fake
// IntervalTimer stands in for the driver tick's, and the tests step it one tick at a time, with
// millis() and nowUs() at the tick's moment.
//
//   queue-full     begin() fails while the event queue takes no further queue, with a warning
//   tick-full      begin() fails while the driver tick has no free slot, with a warning
//   no-switch      without a pin or without an MCP23008 the machine has no switch: begin()
//                  succeeds without a warning and nothing fails
//   at-start       begin() takes E-3 and reports the resting position without an event
//   flip           a flip gives one TOGGLE_SWITCHED on the next tick, with that tick's time
//   bounce         edges within 50 ms of a report publish nothing, and a bounce that ends in the
//                  reported position stays silent after the window
//   flip-back      a switch flipped back inside the window gets its resting position on the tick
//                  that ends the window
//   second-driver  a second driver finds E-3 held, warns and answers with position 0
//   other-pin      a driver configured to another pin reports the switch there and leaves E-3
//                  alone, and a pin past E-16 fails its begin()
//
// Bounce2 keeps its times in unsigned long, which holds 64 bits on the computer and 32 on the
// Teensy, so the wrap of millis() takes the Teensy's arithmetic and no test here.
//
// One port expander holds INT for the whole program and at-start sets it up, so no-switch, which
// needs INT free, runs before it.
//
// Run: pio test -e computer, which runs in CI as well.

#include "drivers/toggle-switch.h"
#include "logging/logger.h"
#include <string>
#include <unity.h>

constexpr uint8_t SECOND_EXPANDER = 0x21;   // port-expander design: a second chip, left out
// the first chip's IOCON, GPPU and GPINTEN, the second chip's IOCON and one read
constexpr uint8_t SET_UP_TRANSFERS = 5;
constexpr uint8_t INT_PIN = 1;   // pin-assignment.md: Interrupt from the port expander
constexpr uint8_t EVERY_PIN = 0xFF;
constexpr uint8_t E3 = 0x04;                  // controls design: the switch's pin
constexpr uint8_t E8 = 0x80;                  // the first chip's free pin
constexpr uint8_t CLOSED = EVERY_PIN & ~E3;   // the switch pulls E-3 to ground
constexpr uint8_t OPEN = EVERY_PIN;           // the pull-up holds the open pin high
constexpr uint8_t POSITION_CLOSED = 1;        // controls design: the contact closes in position 1
constexpr uint8_t POSITION_OPEN = 0;
constexpr uint8_t READ_BYTES = 3;   // INTF, INTCAP and GPIO
constexpr uint32_t NO_ANSWER = LPI2C_MSR_NDF;
constexpr uint32_t US_PER_MS = 1000;
constexpr uint32_t T0_MS = 5000;   // begin(), some time after the start
constexpr uint32_t QUIET_MS = ToggleSwitch::QUIET_MS;
constexpr uint32_t TICK_MS = DriverTick::PERIOD_US / US_PER_MS;
constexpr uint32_t BOUNCE_MS = 1;    // the step between two edges of a contact's bounce
constexpr uint32_t LONG_MS = 1000;   // a switch resting this long has closed every window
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

// The firmware's log, begun before the first test. It lives as long as the program, since
// logWarning() keeps writing to the logger that began last.
static LogFile logA;
static LogFile logB;
static uint8_t logBuffer[1024];
static Logger logger(logA, logB, logBuffer, sizeof(logBuffer));

static io::I2cBus bus;
static DriverTick ticker;
static io::PortExpander expander(bus, ticker);
static EventQueue queue;
static ToggleSwitch toggle(expander, queue, ticker);
static DriverEvent out[EVENTS];
static IntervalTimer* timer = nullptr;   // the timer ticker started at begin()

// Sets millis() to ms and nowUs() to the same moment.
static void at(uint32_t ms) {
    fakeMillis = ms;
    GPT2_CNT = ms * US_PER_MS;
}

// Lets INT fall at ms with the pins at levels, and ends the read the fall requests.
static void edge(uint32_t ms, uint8_t levels) {
    at(ms);
    TEST_ASSERT_NOT_NULL(fakePins[INT_PIN].isr);
    fakePins[INT_PIN].isr();
    const uint8_t bytes[READ_BYTES] = {uint8_t(levels ^ expander.levels()), levels, levels};
    bus.end(*bus.reading, bytes, 0);
}

// Runs the driver tick once at ms.
static void tickAt(uint32_t ms) {
    at(ms);
    TEST_ASSERT_NOT_NULL(timer);
    timer->fire();
}

// Runs the driver tick on every tick from fromMs up to and including toMs.
static void ticksUntil(uint32_t fromMs, uint32_t toMs) {
    for (uint32_t t = fromMs; t - fromMs <= toMs - fromMs; t += TICK_MS) {
        tickAt(t);
    }
}

// Gets how often the log holds a warning of the controls driver with the text given.
static uint32_t warnings(const char* text) {
    logger.flush();
    logger.update();
    logger.update();
    const std::string line = std::string(" W controls ") + text + "\n";
    uint32_t count = 0;
    for (size_t at = logA.content.find(line); at != std::string::npos;
         at = logA.content.find(line, at + 1)) {
        ++count;
    }
    return count;
}

// Gets the events published since the last call.
static uint32_t taken() {
    return queue.read(out, EVENTS);
}

// Checks that event i is a TOGGLE_SWITCHED from the switch with the time of the tick at ms and the
// position given.
static void assertSwitched(uint32_t i, uint32_t ms, uint8_t position) {
    TEST_ASSERT_EQUAL_UINT16(uint16_t(DriverEventType::TOGGLE_SWITCHED), uint16_t(out[i].type));
    TEST_ASSERT_EQUAL_UINT8(ToggleSwitch::SWITCH, out[i].source);
    TEST_ASSERT_EQUAL_UINT32(ms * US_PER_MS, out[i].time);
    TEST_ASSERT_EQUAL_UINT8(position, payload<DriverEventType::TOGGLE_SWITCHED>(out[i]));
}

// Lets the switch rest at ms long enough that every window has closed, and drops its events.
// Returns the time it rests until.
static uint32_t rest(uint32_t ms) {
    tickAt(ms + QUIET_MS);
    taken();
    return ms + LONG_MS;
}

static void testQueueFull() {
    EventQueue full;
    static DriverEvent filled[EventQueue::PRODUCERS];
    EventQueue::Producer* producer = nullptr;
    for (uint8_t i = 0; i < EventQueue::PRODUCERS; ++i) {
        TEST_ASSERT_TRUE(full.attach(&filled[i], 1, producer));
    }
    DriverTick otherTicker;
    ToggleSwitch refused(expander, full, otherTicker);
    TEST_ASSERT_FALSE(refused.begin());
    TEST_ASSERT_FALSE(refused.begin());
    TEST_ASSERT_EQUAL_UINT8(0, refused.position());
    // The port expander is never asked for E-3.
    TEST_ASSERT_EQUAL_UINT8(0, bus.waitedCount);
    // The second call answers without a second warning.
    TEST_ASSERT_EQUAL_UINT32(1, warnings("the event queue takes no further queue"));
}

static void testTickFull() {
    EventQueue otherQueue;
    DriverTick full;
    for (uint8_t i = 0; i < DriverTick::SLOTS; ++i) {
        TEST_ASSERT_TRUE(full.attach([] {}, DriverTick::PERIOD_US));
    }
    ToggleSwitch refused(expander, otherQueue, full);
    TEST_ASSERT_FALSE(refused.begin());
    TEST_ASSERT_FALSE(refused.begin());
    TEST_ASSERT_EQUAL_UINT8(0, refused.position());
    TEST_ASSERT_EQUAL_UINT8(0, bus.waitedCount);
    TEST_ASSERT_EQUAL_UINT32(1, warnings("the driver tick has no free slot"));
}

static void testNoSwitch() {
    // Without a pin the driver asks the port expander for nothing.
    EventQueue unusedQueue;
    DriverTick unusedTicker;
    ToggleSwitch none(expander, unusedQueue, unusedTicker);
    none.configure(0);
    TEST_ASSERT_TRUE(none.begin());
    TEST_ASSERT_TRUE(none.begin());
    TEST_ASSERT_FALSE(none.fitted());
    TEST_ASSERT_EQUAL_UINT8(0, none.position());
    TEST_ASSERT_EQUAL_UINT8(0, bus.waitedCount);

    io::I2cBus deadBus;
    DriverTick deadTicker;
    io::PortExpander dead(deadBus, deadTicker);
    EventQueue otherQueue;
    ToggleSwitch absent(dead, otherQueue, deadTicker);
    deadBus.waitErrors = NO_ANSWER;
    TEST_ASSERT_TRUE(absent.begin());
    TEST_ASSERT_TRUE(absent.begin());
    TEST_ASSERT_FALSE(absent.fitted());
    TEST_ASSERT_EQUAL_UINT8(0, absent.position());
    TEST_ASSERT_NULL(fakePins[INT_PIN].isr);
    TEST_ASSERT_EQUAL_UINT32(0, warnings("the port expander refused E-3"));
    TEST_ASSERT_TRUE(logA.content.find(" I controls no MCP23008 reads E-3, so there is no toggle "
                                       "switch\n") != std::string::npos);
    TEST_ASSERT_EQUAL_UINT16(0, absent.failed().parts);
}

static void testAtStart() {
    at(T0_MS);
    const uint8_t atStart[READ_BYTES] = {0, CLOSED, CLOSED};
    bus.waitIn = atStart;
    TEST_ASSERT_EQUAL_UINT8(0, toggle.position());
    TEST_ASSERT_FALSE(toggle.fitted());
    TEST_ASSERT_TRUE(toggle.begin());
    TEST_ASSERT_TRUE(toggle.fitted());
    bus.waitIn = nullptr;
    timer = fakeTimers.running;
    // A second call answers as the first and sets nothing up again.
    TEST_ASSERT_TRUE(toggle.begin());
    TEST_ASSERT_EQUAL_UINT8(SET_UP_TRANSFERS, bus.waitedCount);
    TEST_ASSERT_EQUAL_UINT8(POSITION_CLOSED, toggle.position());
    ticksUntil(T0_MS, T0_MS + 2 * QUIET_MS);
    TEST_ASSERT_EQUAL_UINT32(0, taken());
}

static void testFlip() {
    const uint32_t t = rest(T0_MS + 2 * QUIET_MS);
    edge(t, OPEN);
    // The position follows the debouncer, which the next tick updates.
    TEST_ASSERT_EQUAL_UINT8(POSITION_CLOSED, toggle.position());
    tickAt(t + TICK_MS);
    TEST_ASSERT_EQUAL_UINT8(POSITION_OPEN, toggle.position());
    TEST_ASSERT_EQUAL_UINT32(1, taken());
    assertSwitched(0, t + TICK_MS, POSITION_OPEN);
    ticksUntil(t + 2 * TICK_MS, t + 2 * QUIET_MS);
    TEST_ASSERT_EQUAL_UINT32(0, taken());
    // A change of another pin reaches no driver of E-3.
    edge(t + 2 * QUIET_MS, OPEN & ~0x01);
    tickAt(t + 2 * QUIET_MS + TICK_MS);
    edge(t + 2 * QUIET_MS + TICK_MS, OPEN);
    tickAt(t + 2 * QUIET_MS + 2 * TICK_MS);
    TEST_ASSERT_EQUAL_UINT32(0, taken());
    // The flip back to 1 gives the second event.
    const uint32_t back = t + 3 * QUIET_MS;
    edge(back, CLOSED);
    tickAt(back + TICK_MS);
    TEST_ASSERT_EQUAL_UINT32(1, taken());
    assertSwitched(0, back + TICK_MS, POSITION_CLOSED);
    TEST_ASSERT_EQUAL_UINT8(POSITION_CLOSED, toggle.position());
}

static void testBounce() {
    const uint32_t t = rest(T0_MS + 100 * QUIET_MS);
    edge(t, OPEN);
    tickAt(t);
    TEST_ASSERT_EQUAL_UINT32(1, taken());
    // The contact bounces across several ticks and comes to rest in the reported position.
    edge(t + BOUNCE_MS, CLOSED);
    tickAt(t + TICK_MS);
    edge(t + TICK_MS + BOUNCE_MS, OPEN);
    edge(t + QUIET_MS - 2 * TICK_MS, CLOSED);
    ticksUntil(t + 2 * TICK_MS, t + QUIET_MS - TICK_MS);
    edge(t + QUIET_MS - BOUNCE_MS, OPEN);
    TEST_ASSERT_EQUAL_UINT32(0, taken());
    // The window ends at QUIET_MS, and the switch rests where it was reported.
    ticksUntil(t + QUIET_MS, t + 2 * QUIET_MS);
    TEST_ASSERT_EQUAL_UINT32(0, taken());
    // With the window over, a flip counts again.
    const uint32_t next = t + 2 * QUIET_MS + BOUNCE_MS;
    edge(next, CLOSED);
    tickAt(next + TICK_MS);
    TEST_ASSERT_EQUAL_UINT32(1, taken());
    assertSwitched(0, next + TICK_MS, POSITION_CLOSED);
}

static void testFlipBack() {
    const uint32_t t = rest(T0_MS + 200 * QUIET_MS);
    edge(t, OPEN);
    tickAt(t);
    TEST_ASSERT_EQUAL_UINT32(1, taken());
    // The switch is flipped back inside the window, and no further edge comes.
    const uint32_t back = t + QUIET_MS / 2;
    edge(back, CLOSED);
    edge(back + BOUNCE_MS, OPEN);
    edge(back + 2 * BOUNCE_MS, CLOSED);
    ticksUntil(t + TICK_MS, t + QUIET_MS - 1);
    TEST_ASSERT_EQUAL_UINT32(0, taken());
    TEST_ASSERT_EQUAL_UINT8(POSITION_OPEN, toggle.position());
    // The tick that ends the window publishes the resting position.
    tickAt(t + QUIET_MS);
    TEST_ASSERT_EQUAL_UINT32(1, taken());
    assertSwitched(0, t + QUIET_MS, POSITION_CLOSED);
    // That report opens a window, and edges in it are bounce.
    edge(t + QUIET_MS + BOUNCE_MS, OPEN);
    edge(t + QUIET_MS + 2 * BOUNCE_MS, CLOSED);
    ticksUntil(t + QUIET_MS + TICK_MS, t + 3 * QUIET_MS);
    TEST_ASSERT_EQUAL_UINT32(0, taken());
    TEST_ASSERT_EQUAL_UINT8(POSITION_CLOSED, toggle.position());
}

static void testSecondDriver() {
    EventQueue otherQueue;
    DriverTick otherTicker;
    ToggleSwitch second(expander, otherQueue, otherTicker);
    TEST_ASSERT_EQUAL_UINT8(0, second.position());
    TEST_ASSERT_FALSE(second.begin());
    TEST_ASSERT_FALSE(second.begin());
    TEST_ASSERT_EQUAL_UINT8(0, second.position());
    TEST_ASSERT_EQUAL_UINT32(1, warnings("the port expander refused E-3"));
    TEST_ASSERT_EQUAL_UINT16(0, second.failed().parts);
    // The first driver keeps E-3 and its events.
    const uint32_t t = rest(UINT32_MAX / 2);
    edge(t, OPEN);
    tickAt(t);
    TEST_ASSERT_EQUAL_UINT32(1, taken());
    DriverEvent none[1];
    TEST_ASSERT_EQUAL_UINT32(0, otherQueue.read(none, 1));
    TEST_ASSERT_EQUAL_UINT8(POSITION_OPEN, toggle.position());
}

// The moved driver lives as long as the port expander it attaches to.
static EventQueue movedQueue;
static DriverTick movedTicker;
static ToggleSwitch moved(expander, movedQueue, movedTicker);

static void testOtherPin() {
    EventQueue otherQueue;
    DriverTick otherTicker;
    ToggleSwitch nowhere(expander, otherQueue, otherTicker);
    nowhere.configure(io::PortExpander::PINS + 1);
    TEST_ASSERT_FALSE(nowhere.begin());

    const uint32_t t = rest(UINT32_MAX / 2 + 10 * LONG_MS);
    edge(t, OPEN);
    moved.configure(8);
    TEST_ASSERT_TRUE(moved.begin());
    IntervalTimer* movedTimer = fakeTimers.running;
    // The pin stays where begin() found it.
    moved.configure(3);
    TEST_ASSERT_EQUAL_UINT8(POSITION_OPEN, moved.position());
    edge(t + LONG_MS, OPEN & ~E8);
    movedTimer->fire();
    TEST_ASSERT_EQUAL_UINT8(POSITION_CLOSED, moved.position());
    TEST_ASSERT_EQUAL_UINT32(1, movedQueue.read(out, EVENTS));
    assertSwitched(0, t + LONG_MS, POSITION_CLOSED);
    // E-3 belongs to the first driver alone.
    edge(t + 2 * LONG_MS, CLOSED & ~E8);
    movedTimer->fire();
    TEST_ASSERT_EQUAL_UINT32(0, movedQueue.read(out, EVENTS));
}

void setUp() {}
void tearDown() {}

int main() {
    bus.missing = SECOND_EXPANDER;
    logger.begin(LogFileStart{}, LogFileStart{});
    UNITY_BEGIN();
    RUN_TEST(testQueueFull);
    RUN_TEST(testTickFull);
    RUN_TEST(testNoSwitch);
    RUN_TEST(testAtStart);
    RUN_TEST(testFlip);
    RUN_TEST(testBounce);
    RUN_TEST(testFlipBack);
    RUN_TEST(testSecondDriver);
    RUN_TEST(testOtherPin);
    return UNITY_END();
}
