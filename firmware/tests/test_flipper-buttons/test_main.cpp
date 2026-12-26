// Tests on the computer whether the flipper button driver turns the changes of E-9 and E-10 on the
// port expander's second MCP23008 into one FLIPPER_BUTTON per press and per release, and always
// ends on the state a button rests in. The real port expander runs with both chips on a fake I²C
// bus. An edge is a fall of INT through the fake pin followed by the reads the fall requests, which
// a test ends with INTF, INTCAP and GPIO. A fake IntervalTimer stands in for the driver tick's, and
// the tests step it one tick at a time, with millis() and nowUs() at the tick's moment.
//
//   queue-full     begin() fails while the event queue takes no further queue, with a warning
//   tick-full      begin() fails while the driver tick has no free slot, with a warning
//   no-buttons     without a pin for each button or without an MCP23008 the machine has no
//                  buttons: begin() succeeds without a warning and nothing fails
//   no-second-chip while only the first MCP23008 answers, the machine has no buttons
//   at-start       begin() takes E-9 and E-10 and reports a button held at the start without an
//                  event
//   press          a press and a release each give one FLIPPER_BUTTON on the next tick, with that
//                  tick's time, and the two buttons run apart
//   bounce         edges within 50 ms of a report publish nothing, and a bounce that ends in the
//                  reported state stays silent after the window
//   quick-release  a button let go inside the window gets its release on the tick that ends the
//                  window
//   second-driver  a second driver finds the pins held, warns and answers with both released
//   other-pins     a driver configured to a pin of each MCP23008 reports each button there, and
//                  one configured to the same pin twice fails its begin()
//
// One port expander holds INT for the whole program and at-start sets it up, so no-buttons and
// no-second-chip, which need INT free, run before it.
//
// Run: pio test -e computer, which runs in CI as well.

#include "drivers/flipper-buttons.h"
#include "logging/logger.h"
#include <string>
#include <unity.h>

constexpr uint8_t INT_PIN = 1;   // pin-assignment.md: Interrupt from the port expander
constexpr uint8_t EVERY_PIN = 0xFF;
constexpr uint8_t LEFT_PIN = 0x01;    // E-9, GP0 of the second chip
constexpr uint8_t RIGHT_PIN = 0x02;   // E-10, GP1 of the second chip
constexpr uint8_t E4 = 0x08;          // a free pin of the first chip
constexpr uint8_t E12 = 0x08;         // a free pin of the second chip
constexpr uint8_t PRESSED = 1;
constexpr uint8_t RELEASED = 0;
constexpr uint8_t READ_BYTES = 3;   // INTF, INTCAP and GPIO
// both chips' IOCON, GPPU and GPINTEN, then both reads
constexpr uint8_t SET_UP_TRANSFERS = 8;
constexpr uint8_t SECOND_CHIP = 0x21;   // port-expander design: the second chip's A0 at VDD
constexpr uint8_t FIRST_READ = 6;       // the first chip's read among the set-up's transfers
constexpr uint8_t SECOND_READ = 7;      // the second chip's read
constexpr uint8_t CHIP_PINS = 8;
constexpr uint32_t NO_ANSWER = LPI2C_MSR_NDF;
constexpr uint32_t US_PER_MS = 1000;
constexpr uint32_t T0_MS = 5000;   // begin(), some time after the start
constexpr uint32_t QUIET_MS = FlipperButtons::QUIET_MS;
constexpr uint32_t TICK_MS = DriverTick::PERIOD_US / US_PER_MS;
constexpr uint32_t BOUNCE_MS = 1;    // the step between two edges of a switch's bounce
constexpr uint32_t LONG_MS = 1000;   // a button resting this long has closed every window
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
static FlipperButtons flippers(expander, queue, ticker);
static DriverEvent out[EVENTS];
static IntervalTimer* timer = nullptr;   // the timer ticker started at begin()
static io::I2cTransfer* firstRead = nullptr;
static io::I2cTransfer* secondRead = nullptr;

// Sets millis() to ms and nowUs() to the same moment.
static void at(uint32_t ms) {
    fakeMillis = ms;
    GPT2_CNT = ms * US_PER_MS;
}

// Gets the second chip's pins as levels() gives them.
static uint8_t secondLevels() {
    return uint8_t(uint32_t(expander.levels()) >> CHIP_PINS);
}

// Lets INT fall at ms with the second chip's pins at levels, and ends both reads the fall
// requests. The first chip's pins go to first.
static void edge(uint32_t ms, uint8_t levels, uint8_t first = EVERY_PIN) {
    at(ms);
    TEST_ASSERT_NOT_NULL(fakePins[INT_PIN].isr);
    fakePins[INT_PIN].isr();
    const uint8_t firstWas = uint8_t(expander.levels());
    const uint8_t firstBytes[READ_BYTES] = {uint8_t(first ^ firstWas), first, first};
    bus.end(*firstRead, firstBytes, 0);
    const uint8_t secondBytes[READ_BYTES] = {uint8_t(levels ^ secondLevels()), levels, levels};
    bus.end(*secondRead, secondBytes, 0);
}

// Gets the second chip's pins with the buttons given held.
static uint8_t held(uint8_t pins) {
    return uint8_t(EVERY_PIN & ~pins);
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

// Gets how often the log holds a warning of the flipper button driver with the text given.
static uint32_t warnings(const char* text) {
    logger.flush();
    logger.update();
    logger.update();
    const std::string line = std::string(" W flippers ") + text + "\n";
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

// Checks that event i is a FLIPPER_BUTTON from button with the time of the tick at ms and the
// state given.
static void assertButton(uint32_t i, uint8_t button, uint32_t ms, uint8_t state) {
    TEST_ASSERT_EQUAL_UINT16(uint16_t(DriverEventType::FLIPPER_BUTTON), uint16_t(out[i].type));
    TEST_ASSERT_EQUAL_UINT8(button, out[i].source);
    TEST_ASSERT_EQUAL_UINT32(ms * US_PER_MS, out[i].time);
    TEST_ASSERT_EQUAL_UINT8(state, payload<DriverEventType::FLIPPER_BUTTON>(out[i]));
}

// Lets the buttons rest at ms long enough that every window has closed, and drops their events.
// Returns the time they rest until.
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
    FlipperButtons refused(expander, full, otherTicker);
    TEST_ASSERT_FALSE(refused.begin());
    TEST_ASSERT_FALSE(refused.begin());
    TEST_ASSERT_FALSE(refused.pressed(FlipperButtons::LEFT));
    // The port expander is never asked for the pins.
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
    FlipperButtons refused(expander, otherQueue, full);
    TEST_ASSERT_FALSE(refused.begin());
    TEST_ASSERT_FALSE(refused.begin());
    TEST_ASSERT_FALSE(refused.pressed(FlipperButtons::RIGHT));
    TEST_ASSERT_EQUAL_UINT8(0, bus.waitedCount);
    TEST_ASSERT_EQUAL_UINT32(1, warnings("the driver tick has no free slot"));
}

// Gets whether the log holds the line of a machine without the buttons' chip.
static bool noted() {
    logger.flush();
    logger.update();
    logger.update();
    return logA.content.find(" I flippers no MCP23008 reads E-9 and E-10, so there are no flipper "
                             "buttons\n") != std::string::npos;
}

static void testNoButtons() {
    // Without a pin for each button the driver asks the port expander for nothing.
    EventQueue unusedQueue;
    DriverTick unusedTicker;
    FlipperButtons none(expander, unusedQueue, unusedTicker);
    none.configure(9, 0);
    TEST_ASSERT_TRUE(none.begin());
    TEST_ASSERT_FALSE(none.fitted());
    TEST_ASSERT_FALSE(none.pressed(FlipperButtons::LEFT));
    TEST_ASSERT_EQUAL_UINT8(0, bus.waitedCount);

    io::I2cBus deadBus;
    DriverTick deadTicker;
    io::PortExpander dead(deadBus, deadTicker);
    EventQueue otherQueue;
    FlipperButtons absent(dead, otherQueue, deadTicker);
    deadBus.waitErrors = NO_ANSWER;
    TEST_ASSERT_FALSE(noted());
    TEST_ASSERT_TRUE(absent.begin());
    TEST_ASSERT_TRUE(absent.begin());
    TEST_ASSERT_FALSE(absent.fitted());
    TEST_ASSERT_FALSE(absent.pressed(FlipperButtons::LEFT));
    TEST_ASSERT_NULL(fakePins[INT_PIN].isr);
    TEST_ASSERT_TRUE(noted());
    TEST_ASSERT_EQUAL_UINT32(0, warnings("the port expander refused E-9 and E-10"));
    TEST_ASSERT_EQUAL_UINT16(0, absent.failed().parts);
}

// Only the first chip answers. The driver tick refuses the port expander's read as well, so INT
// stays free for the driver that at-start begins.
static void testNoSecondChip() {
    io::I2cBus oneBus;
    DriverTick fullTick;
    io::PortExpander one(oneBus, fullTick);
    DriverTick otherTicker;
    EventQueue otherQueue;
    FlipperButtons blind(one, otherQueue, otherTicker);
    oneBus.missing = SECOND_CHIP;
    // The driver's tick runs before the refusal, so only the port expander's tick finds no timer.
    TEST_ASSERT_TRUE(otherTicker.attach([] {}, DriverTick::PERIOD_US));
    fakeTimers.refuse = true;
    const bool begun = blind.begin();
    fakeTimers.refuse = false;
    TEST_ASSERT_TRUE(begun);
    TEST_ASSERT_TRUE(blind.begin());
    TEST_ASSERT_FALSE(blind.fitted());
    TEST_ASSERT_FALSE(blind.pressed(FlipperButtons::LEFT));
    TEST_ASSERT_EQUAL_UINT16(0, blind.failed().parts);
    TEST_ASSERT_NULL(fakePins[INT_PIN].isr);
}

// The left button is held at the start.
static void testAtStart() {
    at(T0_MS);
    const uint8_t atStart[READ_BYTES] = {0, held(LEFT_PIN), held(LEFT_PIN)};
    bus.waitIn = atStart;
    TEST_ASSERT_FALSE(flippers.pressed(FlipperButtons::LEFT));
    TEST_ASSERT_FALSE(flippers.fitted());
    TEST_ASSERT_TRUE(flippers.begin());
    TEST_ASSERT_TRUE(flippers.fitted());
    bus.waitIn = nullptr;
    timer = fakeTimers.running;
    TEST_ASSERT_EQUAL_UINT8(SET_UP_TRANSFERS, bus.waitedCount);
    firstRead = bus.waited[FIRST_READ];
    secondRead = bus.waited[SECOND_READ];
    // A second call answers as the first and sets nothing up again.
    TEST_ASSERT_TRUE(flippers.begin());
    TEST_ASSERT_EQUAL_UINT8(SET_UP_TRANSFERS, bus.waitedCount);
    TEST_ASSERT_TRUE(flippers.pressed(FlipperButtons::LEFT));
    TEST_ASSERT_FALSE(flippers.pressed(FlipperButtons::RIGHT));
    TEST_ASSERT_FALSE(flippers.pressed(FlipperButtons::BUTTONS));
    ticksUntil(T0_MS, T0_MS + 2 * QUIET_MS);
    TEST_ASSERT_EQUAL_UINT32(0, taken());
    // The left button is let go for the tests after this one.
    edge(T0_MS + 3 * QUIET_MS, EVERY_PIN);
    tickAt(T0_MS + 3 * QUIET_MS);
    TEST_ASSERT_EQUAL_UINT32(1, taken());
    assertButton(0, FlipperButtons::LEFT, T0_MS + 3 * QUIET_MS, RELEASED);
}

static void testPress() {
    const uint32_t t = rest(T0_MS + 10 * QUIET_MS);
    edge(t, held(RIGHT_PIN));
    // The state follows the debouncer, which the next tick updates.
    TEST_ASSERT_FALSE(flippers.pressed(FlipperButtons::RIGHT));
    tickAt(t + TICK_MS);
    TEST_ASSERT_TRUE(flippers.pressed(FlipperButtons::RIGHT));
    TEST_ASSERT_EQUAL_UINT32(1, taken());
    assertButton(0, FlipperButtons::RIGHT, t + TICK_MS, PRESSED);
    // The left button is pressed inside the right button's window and counts at once.
    edge(t + 2 * TICK_MS, held(RIGHT_PIN | LEFT_PIN));
    tickAt(t + 3 * TICK_MS);
    TEST_ASSERT_EQUAL_UINT32(1, taken());
    assertButton(0, FlipperButtons::LEFT, t + 3 * TICK_MS, PRESSED);
    // Both are let go once their windows have closed.
    const uint32_t up = t + 2 * QUIET_MS;
    edge(up, EVERY_PIN);
    tickAt(up + TICK_MS);
    TEST_ASSERT_EQUAL_UINT32(2, taken());
    assertButton(0, FlipperButtons::LEFT, up + TICK_MS, RELEASED);
    assertButton(1, FlipperButtons::RIGHT, up + TICK_MS, RELEASED);
    TEST_ASSERT_FALSE(flippers.pressed(FlipperButtons::LEFT));
    TEST_ASSERT_FALSE(flippers.pressed(FlipperButtons::RIGHT));
}

static void testBounce() {
    const uint32_t t = rest(T0_MS + 100 * QUIET_MS);
    edge(t, held(LEFT_PIN));
    tickAt(t);
    TEST_ASSERT_EQUAL_UINT32(1, taken());
    // The switch bounces across several ticks and comes to rest pressed.
    edge(t + BOUNCE_MS, EVERY_PIN);
    tickAt(t + TICK_MS);
    edge(t + TICK_MS + BOUNCE_MS, held(LEFT_PIN));
    edge(t + QUIET_MS - 2 * TICK_MS, EVERY_PIN);
    ticksUntil(t + 2 * TICK_MS, t + QUIET_MS - TICK_MS);
    edge(t + QUIET_MS - BOUNCE_MS, held(LEFT_PIN));
    TEST_ASSERT_EQUAL_UINT32(0, taken());
    // The window ends at QUIET_MS, and the button rests where it was reported.
    ticksUntil(t + QUIET_MS, t + 2 * QUIET_MS);
    TEST_ASSERT_EQUAL_UINT32(0, taken());
    // With the window over, a release counts again.
    const uint32_t up = t + 2 * QUIET_MS + BOUNCE_MS;
    edge(up, EVERY_PIN);
    tickAt(up + TICK_MS);
    TEST_ASSERT_EQUAL_UINT32(1, taken());
    assertButton(0, FlipperButtons::LEFT, up + TICK_MS, RELEASED);
}

static void testQuickRelease() {
    const uint32_t t = rest(T0_MS + 200 * QUIET_MS);
    edge(t, held(RIGHT_PIN));
    tickAt(t);
    TEST_ASSERT_EQUAL_UINT32(1, taken());
    // The button is let go inside the window, and no further edge comes.
    const uint32_t up = t + QUIET_MS / 2;
    edge(up, EVERY_PIN);
    edge(up + BOUNCE_MS, held(RIGHT_PIN));
    edge(up + 2 * BOUNCE_MS, EVERY_PIN);
    ticksUntil(t + TICK_MS, t + QUIET_MS - 1);
    TEST_ASSERT_EQUAL_UINT32(0, taken());
    TEST_ASSERT_TRUE(flippers.pressed(FlipperButtons::RIGHT));
    // The tick that ends the window publishes the release.
    tickAt(t + QUIET_MS);
    TEST_ASSERT_EQUAL_UINT32(1, taken());
    assertButton(0, FlipperButtons::RIGHT, t + QUIET_MS, RELEASED);
    TEST_ASSERT_FALSE(flippers.pressed(FlipperButtons::RIGHT));
}

static void testSecondDriver() {
    EventQueue otherQueue;
    DriverTick otherTicker;
    FlipperButtons second(expander, otherQueue, otherTicker);
    TEST_ASSERT_FALSE(second.begin());
    TEST_ASSERT_FALSE(second.begin());
    TEST_ASSERT_EQUAL_UINT32(1, warnings("the port expander refused E-9 and E-10"));
    // The first driver keeps the pins and its events.
    const uint32_t t = rest(UINT32_MAX / 2);
    edge(t, held(LEFT_PIN));
    tickAt(t);
    TEST_ASSERT_EQUAL_UINT32(1, taken());
    assertButton(0, FlipperButtons::LEFT, t, PRESSED);
    DriverEvent none[1];
    TEST_ASSERT_EQUAL_UINT32(0, otherQueue.read(none, 1));
    TEST_ASSERT_FALSE(second.pressed(FlipperButtons::LEFT));
}

// The moved driver lives as long as the port expander it attaches to.
static EventQueue movedQueue;
static DriverTick movedTicker;
static FlipperButtons moved(expander, movedQueue, movedTicker);

static void testOtherPins() {
    EventQueue otherQueue;
    DriverTick otherTicker;
    FlipperButtons twice(expander, otherQueue, otherTicker);
    twice.configure(4, 4);
    TEST_ASSERT_FALSE(twice.begin());
    TEST_ASSERT_EQUAL_UINT32(1, warnings("the port expander refused E-4 and E-4"));

    const uint32_t t = rest(UINT32_MAX / 2 + 10 * LONG_MS);
    edge(t, EVERY_PIN);
    moved.configure(4, 12);
    TEST_ASSERT_TRUE(moved.begin());
    IntervalTimer* movedTimer = fakeTimers.running;
    // The pins stay where begin() found them.
    moved.configure(9, 10);
    TEST_ASSERT_FALSE(moved.pressed(FlipperButtons::LEFT));
    TEST_ASSERT_FALSE(moved.pressed(FlipperButtons::RIGHT));
    edge(t + LONG_MS, EVERY_PIN, uint8_t(EVERY_PIN & ~E4));
    movedTimer->fire();
    TEST_ASSERT_EQUAL_UINT32(1, movedQueue.read(out, EVENTS));
    assertButton(0, FlipperButtons::LEFT, t + LONG_MS, PRESSED);
    edge(t + 2 * LONG_MS, held(E12), uint8_t(EVERY_PIN & ~E4));
    movedTimer->fire();
    TEST_ASSERT_EQUAL_UINT32(1, movedQueue.read(out, EVENTS));
    assertButton(0, FlipperButtons::RIGHT, t + 2 * LONG_MS, PRESSED);
    // E-9 belongs to the first driver alone.
    edge(t + 3 * LONG_MS, held(E12 | LEFT_PIN), uint8_t(EVERY_PIN & ~E4));
    movedTimer->fire();
    TEST_ASSERT_EQUAL_UINT32(0, movedQueue.read(out, EVENTS));
}

void setUp() {}
void tearDown() {}

int main() {
    logger.begin(LogFileStart{}, LogFileStart{});
    UNITY_BEGIN();
    RUN_TEST(testQueueFull);
    RUN_TEST(testTickFull);
    RUN_TEST(testNoButtons);
    RUN_TEST(testNoSecondChip);
    RUN_TEST(testAtStart);
    RUN_TEST(testPress);
    RUN_TEST(testBounce);
    RUN_TEST(testQuickRelease);
    RUN_TEST(testSecondDriver);
    RUN_TEST(testOtherPins);
    return UNITY_END();
}
