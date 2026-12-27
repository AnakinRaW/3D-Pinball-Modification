// Tests on the Teensy whether the display driver sends its rectangles and restarts the panel.
//
//   start          the screen is white until the panel is set up and then turns black, after a
//                  restart while the panel shows a picture and after power-up (asks at the bench)
//   restart        the picture returns once the module's 5 V comes back after half a second
//                  without it, and the Teensy keeps running (asks at the bench)
//   picture        color bars, ramps and the words TOP LEFT look right (asks at the bench)
//   edges          each rectangle shows its top row at the top and its bottom row at the bottom,
//                  and takes no pixel from the rectangle before (asks at the bench)
//   rectangles     rectangles go out in their bus time and the function handed in runs once; a
//                  rectangle off the steps, beyond the screen or during another is refused
//   refills        full screens keep the bus at its speed and cost the processor no more than the
//                  estimate
//   restart-steps  a restart holds a rectangle back until the panel is back, and lets the one on
//                  its way finish
//   repeated-restarts
//                  the screen turns green after each of twenty restarts (asks at the bench)
//   setup          FlexIO3 holds the driver's setup after each rectangle and after each restart
//   wr-timing      each write changes the data first, then lets WR fall and rise, each edge in a
//                  sample apart from the others
//   with-lighting  the lighting's frames on FlexIO2, which shares FlexIO3's clock, go out every
//                  lamps' frame period while full screens go out, and the screens keep their speed
//
// Wiring: the Adafruit 2090 on its 8-bit bus and its touch controller on Wire, as
// pin-assignment.md gives them. The panel cannot be read back, so a test judges what the Teensy
// sees: the times and the calls of the function each rectangle hands in, and FlexIO3's registers
// in setup. A test skips where the touch controller does not answer, since then the module is
// missing. The screen shows the test's colors
// meanwhile. with-lighting sends dark
// frames on chain F, which has no LEDs at the bench, so no LED lights.

#include <Arduino.h>
#include <string.h>
// FastLED's fl/gfx/colorutils.h turns warnings off twice and back on once, so without
// the push and pop -Wunused-parameter and -Wreturn-type stay off for all code after it.
#pragma GCC diagnostic push
#include <FastLED.h>
#pragma GCC diagnostic pop
#include "core/clock.h"
#include "core/device-monitor.h"
#include "core/event-queue.h"
#include "drivers/display.h"
#include "drivers/lighting.h"
#include "drivers/touch.h"
#include "test-drivers.h"
#include "test-harness.h"

constexpr uint32_t W = Display::WIDTH;
constexpr uint32_t H = Display::HEIGHT;
constexpr uint32_t BYTES_PER_PIXEL = 2;
constexpr uint32_t FRAME_BYTES = W * H * BYTES_PER_PIXEL;
constexpr uint32_t NS_PER_US = 1000;
constexpr uint32_t US_PER_MS = 1000;
constexpr uint32_t US_PER_S = 1000000;
// RGB565 colors, high byte first on the bus
constexpr uint16_t BLACK = 0x0000;
constexpr uint16_t WHITE = 0xFFFF;
constexpr uint16_t RED = 0xF800;
constexpr uint16_t GREEN = 0x07E0;
constexpr uint16_t BLUE = 0x001F;
constexpr uint16_t YELLOW = 0xFFE0;
constexpr uint16_t CYAN = 0x07FF;
constexpr uint16_t MAGENTA = 0xF81F;
constexpr uint16_t RED_MAX = 31;   // RGB565: five bits of red and of blue, six of green
constexpr uint16_t GREEN_MAX = 63;
constexpr uint16_t BLUE_MAX = 31;
constexpr uint8_t RED_SHIFT = 11;
constexpr uint8_t GREEN_SHIFT = 5;

// rectangles: a rectangle's bus time is its bytes at 83.3 ns, the whole screen's FRAME_BUS_US
// spread over its bytes. The function runs no earlier than that and no later than the start of a
// rectangle, a few microseconds, the 3 µs wait after the last burst and the interrupts' delay. The
// audio tests leave the Audio library's update running, and one update can fall into a rectangle.
// The cost bench measures the update at 3.8 % of a 2.9 ms block.
constexpr uint32_t START_AND_WAIT_US = 200;
constexpr uint32_t AUDIO_UPDATE_US = 110;
constexpr uint32_t LATE_US = START_AND_WAIT_US + AUDIO_UPDATE_US;
constexpr uint32_t DONE_TIMEOUT_MS = 100;   // far longer than the whole screen's bus time
struct Rect {
    uint16_t x, y, width, height;
};
constexpr Rect RECTS[] = {{0, 0, 64, 240},  {0, 0, 16, 1},        {304, 239, 16, 1},
                          {16, 32, 64, 48}, {160, 120, 128, 120}, {48, 200, 32, 40}};
// refills: how long each half runs, and how much slower than the bus a frame may arrive
constexpr uint32_t REFILLS_QUICK_MS = 3000;
constexpr uint32_t REFILLS_SOAK_MS = 30000;
constexpr uint32_t FRAME_SLACK_PERMILLE = 50;
constexpr uint32_t TURNS = 10;          // the idle and sending halves of refills, in turn
constexpr uint32_t TIMED_MS = 1000;     // the run that counts the handler's clocks
constexpr uint32_t PASS_WORK = 600;     // the nops of one pass of the counting loop
constexpr uint32_t BAND_COLUMNS = 64;   // five bands make the screen
constexpr uint32_t BANDS = W / BAND_COLUMNS;
constexpr uint32_t PERMILLE = 1000;
// restart-steps: the panel's 120 ms after the reset and 120 ms after Sleep Out, plus up to two
// display ticks of 40 ms each before a step is taken, and a reserve
constexpr uint32_t RESTART_MIN_MS = 240;
constexpr uint32_t RESTART_MAX_MS = 400;
constexpr uint32_t RESTART_TIMEOUT_MS = 2000;
// repeated-restarts: the green screen stays this long after each restart, so a panel that a
// restart left asleep shows as a screen that stays white far longer than between two restarts
constexpr uint32_t RESTARTS = 20;
constexpr uint32_t GREEN_MS = 1500;
// setup: what FlexIO3's registers hold once the driver has set it up for bursts or for single
// writes, RM FlexIO. Every shifter puts a byte on eight pins at once and takes its next bytes from
// the shifter after it. Shifter 0 drives D0 to D7 from FlexIO3's signal 4 on, timer 0 clocks the
// shifters, and timer 1 follows timer 0's output and drives WR on signal 13, as pin-assignment.md
// gives them. A write lasts ten FlexIO3 clocks, a burst has 32 writes, and WR falls two clocks
// after the data change.
constexpr uint8_t SHIFTERS = 8;
constexpr uint32_t SETUP_SHIFTCFG = FLEXIO_SHIFTCFG_INSRC | FLEXIO_SHIFTCFG_PWIDTH(7);
constexpr uint32_t SETUP_SHIFTCTL = FLEXIO_SHIFTCTL_TIMSEL(0) | FLEXIO_SHIFTCTL_SMOD(2);
constexpr uint32_t SETUP_SHIFTCTL_FIRST =
    SETUP_SHIFTCTL | FLEXIO_SHIFTCTL_PINCFG(3) | FLEXIO_SHIFTCTL_PINSEL(4);
constexpr uint32_t SETUP_HALF_WRITE = 10 / 2 - 1;
constexpr uint32_t SETUP_TIMCMP_BURST = (32 * 2 - 1) << 8 | SETUP_HALF_WRITE;
constexpr uint32_t SETUP_TIMCMP_SINGLE = (1 * 2 - 1) << 8 | SETUP_HALF_WRITE;
constexpr uint32_t SETUP_TIMCFG = FLEXIO_TIMCFG_TIMDIS(2) | FLEXIO_TIMCFG_TIMENA(2);
constexpr uint32_t SETUP_TIMCTL =
    FLEXIO_TIMCTL_TRGPOL | FLEXIO_TIMCTL_TRGSRC | FLEXIO_TIMCTL_TIMOD(1);
constexpr uint32_t SETUP_WR_TIMCMP = (2 - 1) << 8 | 0xFF;
constexpr uint32_t SETUP_WR_TIMCFG =
    FLEXIO_TIMCFG_TIMOUT(1) | FLEXIO_TIMCFG_TIMDIS(6) | FLEXIO_TIMCFG_TIMENA(6);
constexpr uint32_t SETUP_WR_TIMCTL = FLEXIO_TIMCTL_TRGSEL(0 << 2 | 3) | FLEXIO_TIMCTL_TRGSRC |
                                     FLEXIO_TIMCTL_PINCFG(3) | FLEXIO_TIMCTL_PINSEL(13) |
                                     FLEXIO_TIMCTL_PINPOL | FLEXIO_TIMCTL_TIMOD(2);
constexpr uint32_t SETUP_RECTS = 2000;
constexpr uint32_t SETUP_RESTARTS = 10;
// wr-timing: WR and D0 as FlexIO3's pin register reads them, at signals 13 and 4. The pixels send
// the bytes 00 and FF in turns, so every data line switches on every write. The samples cover the
// rest of the first burst once the interrupt has loaded it.
constexpr uint32_t WR_BIT = 1u << 13;
constexpr uint32_t D0_BIT = 1u << 4;
constexpr uint16_t SWITCHING = 0x00FF;
constexpr uint32_t TIMING_SAMPLES = 1500;
constexpr uint32_t TIMING_WRITES_MIN = 8;   // the writes the samples have to show at least
constexpr uint32_t TIMING_START_US = 100;   // far longer than the interrupt takes to start a burst
// with-lighting: chain F, which has no LEDs at the bench, at its longest, one frame every lamps'
// frame period
constexpr uint8_t BENCH_CHAIN = Lighting::CHAINS - 1;
constexpr uint32_t LAMPS_FRAME_MS = 11;
constexpr uint32_t LIGHTING_QUICK_MS = 3000;
constexpr uint32_t LIGHTING_SOAK_MS = 30000;
// picture
constexpr uint32_t ASK_TIMEOUT_MS = 120000;
// start: the blue screen shows this long before the Teensy restarts, so a person sees it
constexpr uint32_t BLUE_MS = 5000;
// restart: the time for each step at the bench, and how long the picture may take to return after
// the module's 5 V is back, from testing.md
constexpr uint32_t LOST_TIMEOUT_MS = 80000;
constexpr uint32_t BACK_MAX_MS = 2000;
constexpr uint8_t GLYPH_W = 5;   // the letters of TOP LEFT, five columns of seven rows each
constexpr uint8_t GLYPH_H = 7;
constexpr uint8_t GLYPH_SCALE = 4;
constexpr uint8_t TEXT_MARGIN = 8;
constexpr uint32_t BAR_ROWS = 120;
// edges: a rectangle as high as the screen and a short one, then the two strips' left edges
constexpr uint16_t GRAY = 0x4208;
constexpr Rect EDGE_RECTS[] = {{0, 0, 64, 240}, {96, 100, 64, 40}};
constexpr uint16_t RED_STRIP_X = 192;
constexpr uint16_t GREEN_STRIP_X = 256;
// the longest each test takes, with room to spare
constexpr uint32_t QUICK_LIMIT_S = 20;
constexpr uint32_t REFILLS_SOAK_LIMIT_S = 90;
constexpr uint32_t ASK_LIMIT_S = 150;
constexpr uint32_t RESTARTS_LIMIT_S = 200;
constexpr uint32_t POWER_LIMIT_S = 300;

using test::display;
using test::touch;
static bool begun = false;
// the programs' shared PSRAM
static_assert(2 * FRAME_BYTES <= test::SCRATCH_BYTES, "both screens fit");
static uint8_t* const frame = test::scratch();
// A band of the screen from its top to its bottom in RAM2, where the screen component keeps LVGL's
// buffers. The driver takes the pixels down the columns, which pixels in the PSRAM hold back, and
// a band as high as the screen costs it what a whole screen costs.
DMAMEM static uint8_t band[BAND_COLUMNS * H * BYTES_PER_PIXEL] __attribute__((aligned(32)));
static_assert(sizeof band >= 128 * 120 * BYTES_PER_PIXEL, "the largest of RECTS fits");
static uint8_t* const second = test::scratch() + FRAME_BYTES;

static volatile uint32_t doneCount = 0;
static volatile uint32_t doneCycles = 0;
static volatile uint32_t secondDone = 0;
static volatile uint32_t secondCycles = 0;

static uint32_t cyclesToUs(uint32_t cycles) {
    return uint32_t(uint64_t(cycles) * 1000000u / F_CPU_ACTUAL);
}

// Gets the bus time of n bytes in nanoseconds.
static uint32_t busNs(uint32_t bytes) {
    return uint32_t(uint64_t(Display::FRAME_BUS_US) * NS_PER_US * bytes / FRAME_BYTES);
}

// Begins the display once after the start. Reports a failure and returns false where it fails, and
// skips the test where no module answers.
static bool ready() {
    if (!begun) {
        begun = display.begin();
        if (!begun) {
            test::fail("begin() false", "true");
            return false;
        }
    }
    // The panel cannot be read back. The touch controller sits on the same module, so a controller
    // that answers shows that the module is there.
    if (!touch.begin() || !touch.present()) {
        test::skip("no display module answers: its touch controller is silent");
        return false;
    }
    return true;
}

static void put(uint8_t* buffer, uint32_t x, uint32_t y, uint16_t color) {
    uint8_t* p = buffer + (y * W + x) * BYTES_PER_PIXEL;
    p[0] = uint8_t(color >> 8);
    p[1] = uint8_t(color);
}

static void fill(uint8_t* buffer, uint32_t bytes, uint16_t color) {
    for (uint32_t i = 0; i < bytes; i += BYTES_PER_PIXEL) {
        buffer[i] = uint8_t(color >> 8);
        buffer[i + 1] = uint8_t(color);
    }
}

static void onDone() {
    doneCycles = ARM_DWT_CYCCNT;
    doneCount = doneCount + 1;
}

static void onSecondDone() {
    secondCycles = ARM_DWT_CYCCNT;
    secondDone = secondDone + 1;
}

// Waits until the function of the rectangle sent last has run count times.
static bool waitDone(uint32_t count) {
    const uint32_t t0 = millis();
    while (doneCount < count) {
        if (millis() - t0 > DONE_TIMEOUT_MS) {
            return false;
        }
    }
    return true;
}

// Sends a whole screen of one color and waits until it is out.
static bool showColor(uint16_t color) {
    fill(frame, FRAME_BYTES, color);
    const uint32_t before = doneCount;
    return display.send(0, 0, W, H, frame, onDone) && waitDone(before + 1);
}

// ---- start

// Asks whether the panel came up as it should after a start, and reports PASS or FAIL.
static void askStart(const char* question) {
    if (!ready()) {
        return;
    }
    const test::Answer a = test::ask(question, ASK_TIMEOUT_MS);
    if (a != test::Answer::YES) {
        test::fail(a == test::Answer::NO ? "answered no" : "no answer", "yes");
        return;
    }
    test::pass();
}

static void testStart() {
    test::step("watch the screen: it turns blue for five seconds, then the Teensy restarts");
    if (!ready() || !showColor(BLUE)) {
        if (begun) {
            test::fail("the blue screen did not go out", "sent");
        }
        return;
    }
    delay(BLUE_MS);
    // The reset status keeps every reset since it was last cleared, so after clearing it the
    // restart alone shows.
    SRC_SRSR = SRC_SRSR;
    test::restart();
}

// The restart that testStart() asked for shows as a software reset. A power-up clears the status,
// so a start without it is the power-up.
static void resumeStart() {
    if ((SRC_SRSR & SRC_SRSR_LOCKUP_SYSRESETREQ) == 0) {
        askStart("Was the screen white from power-up until it turned black, with no garbage?");
        return;
    }
    if (!ready()) {
        return;
    }
    const test::Answer a = test::ask(
        "Did the screen go from blue to black without garbage? A white screen between is right.",
        ASK_TIMEOUT_MS);
    if (a != test::Answer::YES) {
        test::fail(a == test::Answer::NO ? "answered no after the restart" : "no answer", "yes");
        return;
    }
    test::step(
        "pull the Teensy's USB cable, plug it back in after two seconds and watch the screen");
    test::restartComing();
    for (;;) {
        delay(1);
    }
}

// ---- restart

// Gets whether an event is the device monitor's report about the touch controller.
static bool isTouchFault(const DriverEvent& e) {
    const bool fault =
        e.type == DriverEventType::DEVICE_FAILED || e.type == DriverEventType::DEVICE_RECOVERED;
    return fault && faultDevice(e.source) == Device::TOUCH;
}

// Waits for the device monitor's next event about the touch controller.
static bool nextTouchFault(DriverEvent& e) {
    const uint32_t t0 = millis();
    while (millis() - t0 < LOST_TIMEOUT_MS) {
        if (events.read(&e, 1) == 1 && isTouchFault(e)) {
            return true;
        }
    }
    return false;
}

static void testRestart() {
    char seen[96];
    char wanted[64];
    if (!ready()) {
        return;
    }
    // The module's supervisor resets the panel and the touch controller together, so the
    // controller's return tells that the panel needs its setup again, as the host restarts it.
    if (!deviceMonitor.watches(Device::TOUCH) && !deviceMonitor.watch(Device::TOUCH, touch)) {
        test::fail("the monitor refused the touch driver", "it watches it");
        return;
    }
    if (!showColor(MAGENTA)) {
        test::fail("the magenta screen did not go out", "sent");
        return;
    }
    test::step("pull the 5 V lead from the display module's Vin for half a second, then plug it "
               "back in");
    DriverEvent e;
    if (!nextTouchFault(e) || e.type != DriverEventType::DEVICE_FAILED) {
        test::fail("no DEVICE_FAILED for the touch controller", "DEVICE_FAILED");
        return;
    }
    if (!nextTouchFault(e) || e.type != DriverEventType::DEVICE_RECOVERED) {
        test::fail("no DEVICE_RECOVERED after the 5 V came back", "DEVICE_RECOVERED");
        return;
    }
    const uint32_t t0 = millis();
    display.restart();
    while (display.restarting() && millis() - t0 < RESTART_TIMEOUT_MS) {
    }
    if (display.restarting() || !showColor(MAGENTA)) {
        test::fail("the panel did not come back or the magenta screen did not go out",
                   "the panel back and the screen sent");
        return;
    }
    const uint32_t backMs = millis() - t0;
    Serial.printf("the picture went out again %lu ms after the controller answered\n", backMs);
    if (backMs > BACK_MAX_MS) {
        snprintf(seen, sizeof seen, "%lu ms", backMs);
        snprintf(wanted, sizeof wanted, "%lu ms at most", BACK_MAX_MS);
        test::fail(seen, wanted);
        return;
    }
    const test::Answer a =
        test::ask("Did the magenta screen come back within two seconds of plugging the lead in?",
                  ASK_TIMEOUT_MS);
    if (a != test::Answer::YES) {
        test::fail(a == test::Answer::NO ? "answered no" : "no answer", "yes");
        return;
    }
    test::pass();
}

// ---- picture

// the letters T, O, P, L, E and F, one byte a row, the leftmost column in bit 4
struct Glyph {
    char letter;
    uint8_t rows[GLYPH_H];
};
constexpr Glyph GLYPHS[] = {
    {'T', {0x1F, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04}},
    {'O', {0x0E, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E}},
    {'P', {0x1E, 0x11, 0x11, 0x1E, 0x10, 0x10, 0x10}},
    {'L', {0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x1F}},
    {'E', {0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x1F}},
    {'F', {0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x10}},
};

static void drawText(const char* text, uint32_t x0, uint32_t y0) {
    uint32_t x = x0;
    for (const char* c = text; *c != '\0'; ++c) {
        for (const Glyph& g : GLYPHS) {
            if (g.letter != *c) {
                continue;
            }
            for (uint32_t row = 0; row < GLYPH_H * GLYPH_SCALE; ++row) {
                for (uint32_t col = 0; col < GLYPH_W * GLYPH_SCALE; ++col) {
                    const bool on =
                        (g.rows[row / GLYPH_SCALE] >> (GLYPH_W - 1 - col / GLYPH_SCALE)) & 1;
                    if (on) {
                        put(frame, x + col, y0 + row, WHITE);
                    }
                }
            }
        }
        x += (GLYPH_W + 1) * GLYPH_SCALE;
    }
}

// Color bars over the upper half, ramps of red, green and blue below, and TOP LEFT at the top left.
static void testPicture() {
    if (!ready()) {
        return;
    }
    constexpr uint16_t BARS[] = {WHITE, YELLOW, CYAN, GREEN, MAGENTA, RED, BLUE, BLACK};
    constexpr uint32_t BAR_COUNT = sizeof BARS / sizeof BARS[0];
    const uint32_t rampRows = (H - BAR_ROWS) / 3;
    for (uint32_t y = 0; y < H; ++y) {
        for (uint32_t x = 0; x < W; ++x) {
            uint16_t c = BLACK;
            if (y < BAR_ROWS) {
                c = BARS[x * BAR_COUNT / W];
            } else if (y < BAR_ROWS + rampRows) {
                c = uint16_t(x * (RED_MAX + 1) / W << RED_SHIFT);
            } else if (y < BAR_ROWS + 2 * rampRows) {
                c = uint16_t(x * (GREEN_MAX + 1) / W << GREEN_SHIFT);
            } else {
                c = uint16_t(x * (BLUE_MAX + 1) / W);
            }
            put(frame, x, y, c);
        }
    }
    // The words stand on a black field, so they read on the white bar as well.
    for (uint32_t y = 0; y < GLYPH_H * GLYPH_SCALE + 2 * TEXT_MARGIN; ++y) {
        for (uint32_t x = 0; x < 9 * (GLYPH_W + 1) * GLYPH_SCALE; ++x) {
            put(frame, x, y, BLACK);
        }
    }
    drawText("TOP LEFT", TEXT_MARGIN, TEXT_MARGIN);
    const uint32_t before = doneCount;
    if (!display.send(0, 0, W, H, frame, onDone) || !waitDone(before + 1)) {
        test::fail("the picture did not go out", "sent");
        return;
    }
    const test::Answer a = test::ask(
        "Does the screen show eight bars white yellow cyan green magenta red blue black from the "
        "left, below them smooth ramps of red, green and blue from dark at the left, and TOP LEFT "
        "upright at the top left?",
        ASK_TIMEOUT_MS);
    if (a == test::Answer::YES) {
        test::pass();
    } else {
        test::fail(a == test::Answer::NO ? "answered no" : "no answer", "yes");
    }
}

// ---- edges

// Fills a rectangle of the band with gray, its top row green and its bottom row red.
static void drawEdges(uint32_t width, uint32_t height) {
    for (uint32_t y = 0; y < height; ++y) {
        const uint16_t color = y == 0 ? GREEN : y == height - 1 ? RED : GRAY;
        fill(band + y * width * BYTES_PER_PIXEL, width * BYTES_PER_PIXEL, color);
    }
}

// A tall and a short rectangle with a green top row and a red bottom row, then a red and a green
// strip drawn row by row in turns, so each row follows a row of the other color.
static void testEdges() {
    static uint8_t redRow[Display::STEP_PX * BYTES_PER_PIXEL];
    static uint8_t greenRow[Display::STEP_PX * BYTES_PER_PIXEL];
    if (!ready()) {
        return;
    }
    bool sent = showColor(BLACK);
    for (const Rect& r : EDGE_RECTS) {
        drawEdges(r.width, r.height);
        const uint32_t before = doneCount;
        sent =
            sent && display.send(r.x, r.y, r.width, r.height, band, onDone) && waitDone(before + 1);
    }
    fill(redRow, sizeof redRow, RED);
    fill(greenRow, sizeof greenRow, GREEN);
    for (uint32_t y = 0; y < H && sent; ++y) {
        uint32_t before = doneCount;
        sent = display.send(RED_STRIP_X, uint16_t(y), Display::STEP_PX, 1, redRow, onDone) &&
               waitDone(before + 1);
        before = doneCount;
        sent = sent &&
               display.send(GREEN_STRIP_X, uint16_t(y), Display::STEP_PX, 1, greenRow, onDone) &&
               waitDone(before + 1);
    }
    if (!sent) {
        test::fail("a rectangle did not go out", "sent");
        return;
    }
    const test::Answer a = test::ask(
        "Does the screen show two gray rectangles, each with a green line as its top row and a red "
        "line as its bottom row, and right of them a red and a green strip with no line of the "
        "other color along its left edge?",
        ASK_TIMEOUT_MS);
    if (a == test::Answer::YES) {
        test::pass();
    } else {
        test::fail(a == test::Answer::NO ? "answered no" : "no answer", "yes");
    }
}

// ---- rectangles

static void testRectangles() {
    char seen[96];
    char wanted[64];
    if (!ready()) {
        return;
    }
    fill(frame, FRAME_BYTES, BLUE);
    fill(band, sizeof band, BLUE);
    for (const Rect& r : RECTS) {
        const uint32_t before = doneCount;
        const uint32_t t0 = ARM_DWT_CYCCNT;
        if (!display.send(r.x, r.y, r.width, r.height, band, onDone)) {
            snprintf(seen, sizeof seen, "%u, %u, %u by %u refused", r.x, r.y, r.width, r.height);
            test::fail(seen, "sent");
            return;
        }
        if (!waitDone(before + 1)) {
            snprintf(seen, sizeof seen, "%u by %u: no call", r.width, r.height);
            test::fail(seen, "one call");
            return;
        }
        // A second call would arrive meanwhile.
        delay(1);
        const uint32_t tookUs = cyclesToUs(doneCycles - t0);
        const uint32_t wantUs = busNs(uint32_t(r.width) * r.height * BYTES_PER_PIXEL) / NS_PER_US;
        Serial.printf("%u, %u, %u by %u: %lu us, its bus time %lu us\n", r.x, r.y, r.width,
                      r.height, tookUs, wantUs);
        if (doneCount != before + 1) {
            snprintf(seen, sizeof seen, "%lu calls", doneCount - before);
            test::fail(seen, "one call");
            return;
        }
        if (tookUs < wantUs || tookUs > wantUs + LATE_US) {
            snprintf(seen, sizeof seen, "%u by %u: the call after %lu us", r.width, r.height,
                     tookUs);
            snprintf(wanted, sizeof wanted, "%lu to %lu us", wantUs, wantUs + LATE_US);
            test::fail(seen, wanted);
            return;
        }
    }
    const bool offSteps = display.send(8, 0, 16, 16, frame, onDone);
    const bool beyond =
        display.send(W - Display::STEP_PX, 0, 2 * Display::STEP_PX, 1, frame, onDone) ||
        display.send(0, H - 1, Display::STEP_PX, 2, frame, onDone);
    const uint32_t before = doneCount;
    const bool first = display.send(0, 0, W, H, frame, onDone);
    const bool during = display.send(0, 0, Display::STEP_PX, 1, frame, onDone);
    waitDone(before + 1);
    if (offSteps || beyond || !first || during) {
        snprintf(seen, sizeof seen, "off the steps %d, beyond %d, the screen %d, during it %d",
                 offSteps, beyond, first, during);
        test::fail(seen, "0, 0, 1, 0");
        return;
    }
    test::pass();
}

// ---- refills

// The driver's FlexIO3 handler, wrapped by one that counts the processor clocks of each run.
static void (*driverHandler)() = nullptr;
static volatile uint32_t handlerRuns = 0;
static volatile uint64_t handlerClocks = 0;
static volatile uint32_t handlerMaxClocks = 0;

FASTRUN static void timedHandler() {
    const uint32_t t0 = ARM_DWT_CYCCNT;
    driverHandler();
    const uint32_t clocks = ARM_DWT_CYCCNT - t0;
    handlerClocks = handlerClocks + clocks;
    if (clocks > handlerMaxClocks) {
        handlerMaxClocks = clocks;
    }
    handlerRuns = handlerRuns + 1;
}

// Counts the passes of a loop that sends the next band of the screen whenever the last one is out,
// or only asks whether it is out.
FASTRUN static uint32_t countPasses(bool sending, uint32_t ms, uint32_t& frames) {
    uint32_t passes = 0;
    uint32_t sentBands = 0;
    const uint32_t start = doneCount;
    const uint32_t t0 = millis();
    while (millis() - t0 < ms) {
        ++passes;
        // A fixed piece of work, about a microsecond, outweighs the check below, which costs more
        // while sending than while idle.
        for (uint32_t i = 0; i < PASS_WORK; ++i) {
            asm volatile("nop");
        }
        if (sending && doneCount - start == sentBands &&
            display.send(uint16_t(sentBands % BANDS * BAND_COLUMNS), 0, BAND_COLUMNS, H, band,
                         onDone)) {
            ++sentBands;
        }
    }
    waitDone(start + sentBands);
    frames = (doneCount - start) / BANDS;
    return passes;
}

static void testRefills() {
    char seen[96];
    char wanted[64];
    if (!ready()) {
        return;
    }
    fill(band, sizeof band, GREEN);
    const uint32_t ms = test::durationMs(REFILLS_QUICK_MS, REFILLS_SOAK_MS);
    // Idle and sending halves take turns, so a disturbance that comes and goes, such as USB,
    // falls on both alike.
    uint32_t frames = 0;
    uint32_t idle = 0;
    uint32_t busy = 0;
    for (uint32_t i = 0; i < TURNS; ++i) {
        uint32_t turnFrames = 0;
        idle += countPasses(false, ms / TURNS, turnFrames);
        busy += countPasses(true, ms / TURNS, turnFrames);
        frames += turnFrames;
    }
    // The wrapper's own clocks would count against the share, so it runs only afterwards.
    uint32_t timedFrames = 0;
    driverHandler = _VectorsRam[IRQ_FLEXIO3 + 16];
    attachInterruptVector(IRQ_FLEXIO3, timedHandler);
    countPasses(true, TIMED_MS, timedFrames);
    attachInterruptVector(IRQ_FLEXIO3, driverHandler);
    const uint32_t sharePermille =
        idle > busy ? uint32_t(uint64_t(idle - busy) * PERMILLE / idle) : 0;
    Serial.printf("the handler ran %lu times, %lu clocks on average, %lu at most\n", handlerRuns,
                  handlerRuns > 0 ? uint32_t(handlerClocks / handlerRuns) : 0, handlerMaxClocks);
    // The bound rounds up, so a share that equals the figure passes.
    const uint32_t estimatePermille =
        (Display::REFILL_CLOCKS * PERMILLE + Display::BURST_CLOCKS - 1) / Display::BURST_CLOCKS;
    const uint32_t frameUs = frames > 0 ? ms * US_PER_MS / frames : 0;
    const uint32_t frameMaxUs =
        Display::FRAME_BUS_US * (PERMILLE + FRAME_SLACK_PERMILLE) / PERMILLE;
    Serial.printf("passes idle %lu, sending %lu: %lu per mille of the processor; %lu frames, "
                  "%lu us each\n",
                  idle, busy, sharePermille, frames, frameUs);
    if (sharePermille > estimatePermille) {
        snprintf(seen, sizeof seen, "%lu per mille", sharePermille);
        snprintf(wanted, sizeof wanted, "%lu per mille at most", estimatePermille);
        test::fail(seen, wanted);
        return;
    }
    if (frames == 0 || frameUs > frameMaxUs) {
        snprintf(seen, sizeof seen, "%lu us a frame", frameUs);
        snprintf(wanted, sizeof wanted, "%lu us at most", frameMaxUs);
        test::fail(seen, wanted);
        return;
    }
    test::pass();
}

// ---- restart-steps

static void testRestartSteps() {
    char seen[96];
    char wanted[64];
    if (!ready() || !showColor(BLUE)) {
        if (begun) {
            test::fail("the blue screen did not go out", "sent");
        }
        return;
    }
    fill(frame, FRAME_BYTES, RED);
    fill(second, FRAME_BYTES, GREEN);
    const uint32_t before = doneCount;
    const uint32_t t0 = ARM_DWT_CYCCNT;
    if (!display.send(0, 0, W, H, frame, onDone)) {
        test::fail("the red screen refused", "sent");
        return;
    }
    display.restart();
    const bool heldAtOnce = display.restarting();
    if (!waitDone(before + 1)) {
        test::fail("the red screen on its way did not finish", "it finishes");
        return;
    }
    const uint32_t redUs = cyclesToUs(doneCycles - t0);
    const uint32_t secondBefore = secondDone;
    const bool accepted = display.send(0, 0, W, H, second, onSecondDone);
    const uint32_t restartStart = millis();
    while (display.restarting() && millis() - restartStart < RESTART_TIMEOUT_MS) {
        if (secondDone != secondBefore) {
            break;
        }
    }
    const uint32_t restartMs = millis() - restartStart;
    const bool doneDuring = secondDone != secondBefore && display.restarting();
    const uint32_t backCycles = ARM_DWT_CYCCNT;
    const uint32_t t1 = millis();
    while (secondDone == secondBefore && millis() - t1 < DONE_TIMEOUT_MS) {
    }
    const int32_t afterBackUs = int32_t(cyclesToUs(secondCycles - backCycles));
    Serial.printf("restarting at once %d, red out after %lu us, the restart %lu ms, green out "
                  "%ld us after it\n",
                  heldAtOnce, redUs, restartMs, afterBackUs);
    if (!heldAtOnce || !accepted || doneDuring) {
        snprintf(seen, sizeof seen, "restarting %d, green accepted %d, green out during it %d",
                 heldAtOnce, accepted, doneDuring);
        test::fail(seen, "1, 1, 0");
        return;
    }
    if (restartMs < RESTART_MIN_MS || restartMs > RESTART_MAX_MS) {
        snprintf(seen, sizeof seen, "a restart of %lu ms", restartMs);
        snprintf(wanted, sizeof wanted, "%lu to %lu ms", RESTART_MIN_MS, RESTART_MAX_MS);
        test::fail(seen, wanted);
        return;
    }
    if (secondDone != secondBefore + 1) {
        test::fail("green did not go out after the restart", "one call");
        return;
    }
    test::pass();
}

// ---- repeated-restarts

static void testRepeatedRestarts() {
    char text[96];
    if (!ready()) {
        return;
    }
    snprintf(text, sizeof text, "watch the screen: it restarts %lu times and turns green each time",
             RESTARTS);
    test::step(text);
    for (uint32_t i = 0; i < RESTARTS; ++i) {
        display.restart();
        const uint32_t t0 = millis();
        while (display.restarting() && millis() - t0 < RESTART_TIMEOUT_MS) {
        }
        if (display.restarting() || !showColor(GREEN)) {
            snprintf(text, sizeof text, "restart %lu did not end or its screen did not go out",
                     i + 1);
            test::fail(text, "the panel back and the green screen sent");
            return;
        }
        delay(GREEN_MS);
    }
    const test::Answer a = test::ask(
        "Did the screen turn green after every restart, and never stay white for a second?",
        ASK_TIMEOUT_MS);
    if (a == test::Answer::YES) {
        test::pass();
    } else {
        test::fail(a == test::Answer::NO ? "answered no" : "no answer", "yes");
    }
}

// ---- setup

// Gets the first register of FlexIO3 that differs from the driver's setup for bursts or for single
// writes, counted from 0 in the order the driver writes them, and -1 when every register holds it.
static int32_t wrongRegister(bool burst) {
    const IMXRT_FLEXIO_t& f = IMXRT_FLEXIO3_S;
    const uint8_t shifters = burst ? SHIFTERS : 1;
    int32_t at = 0;
    for (uint8_t i = 0; i < shifters; ++i) {
        if (f.SHIFTCFG[i] != SETUP_SHIFTCFG) {
            return at;
        }
        ++at;
        if (f.SHIFTCTL[i] != (i == 0 ? SETUP_SHIFTCTL_FIRST : SETUP_SHIFTCTL)) {
            return at;
        }
        ++at;
    }
    // RM FlexIO, TIMCTL: TRGSEL 4 * N + 1 picks shifter N's status flag, the last shifter's for a
    // burst and shifter 0's for a single write.
    const uint32_t trigger = burst ? SHIFTERS - 1 : 0;
    const uint32_t values[] = {f.TIMCMP[0], f.TIMCFG[0], f.TIMCTL[0], f.TIMCMP[1],
                               f.TIMCFG[1], f.TIMCTL[1], f.CTRL};
    const uint32_t wanted[] = {burst ? SETUP_TIMCMP_BURST : SETUP_TIMCMP_SINGLE,
                               SETUP_TIMCFG,
                               SETUP_TIMCTL | FLEXIO_TIMCTL_TRGSEL(trigger << 2 | 1),
                               SETUP_WR_TIMCMP,
                               SETUP_WR_TIMCFG,
                               SETUP_WR_TIMCTL,
                               FLEXIO_CTRL_FLEXEN};
    for (size_t i = 0; i < sizeof values / sizeof values[0]; ++i) {
        if (values[i] != wanted[i]) {
            return at;
        }
        ++at;
    }
    return -1;
}

// A rectangle leaves FlexIO3 set up for bursts, and a restart leaves it set up for single writes,
// from its last command. Each is read back many times, since a setup fails only now and then.
static void testSetup() {
    char seen[96];
    if (!ready()) {
        return;
    }
    fill(frame, Display::STEP_PX * BYTES_PER_PIXEL, BLACK);
    for (uint32_t i = 0; i < SETUP_RECTS; ++i) {
        const uint32_t before = doneCount;
        if (!display.send(0, 0, Display::STEP_PX, 1, frame, onDone) || !waitDone(before + 1)) {
            snprintf(seen, sizeof seen, "rectangle %lu did not go out", i + 1);
            test::fail(seen, "sent");
            return;
        }
        const int32_t wrong = wrongRegister(true);
        if (wrong >= 0) {
            snprintf(seen, sizeof seen, "after rectangle %lu, register %ld of the burst setup",
                     i + 1, wrong);
            test::fail(seen, "every register as the driver writes it");
            return;
        }
    }
    for (uint32_t i = 0; i < SETUP_RESTARTS; ++i) {
        display.restart();
        const uint32_t t0 = millis();
        while (display.restarting() && millis() - t0 < RESTART_TIMEOUT_MS) {
        }
        if (display.restarting()) {
            snprintf(seen, sizeof seen, "restart %lu did not end", i + 1);
            test::fail(seen, "the panel back");
            return;
        }
        const int32_t wrong = wrongRegister(false);
        if (wrong >= 0) {
            snprintf(seen, sizeof seen, "after restart %lu, register %ld of the single setup",
                     i + 1, wrong);
            test::fail(seen, "every register as the driver writes it");
            return;
        }
    }
    Serial.printf("%lu rectangles and %lu restarts, every setup read back whole\n", SETUP_RECTS,
                  SETUP_RESTARTS);
    test::pass();
}

// ---- wr-timing

static uint32_t timingSamples[TIMING_SAMPLES];

// Samples FlexIO3's pins while the first burst of a rectangle goes out. send() only raises
// FlexIO3's interrupt, which starts the rectangle and arms the shifters' interrupt for the next
// burst, so the samples wait for that. The interrupts stay off while the samples are taken, so no
// refill leaves a gap between two samples.
static uint32_t sampleFirstBurst() {
    const uint32_t before = doneCount;
    if (!display.send(0, 0, Display::STEP_PX, Display::STEP_PX, frame, onDone)) {
        return 0;
    }
    const uint32_t startedUs = nowUs();
    while (IMXRT_FLEXIO3_S.SHIFTSIEN == 0) {
        if (nowUs() - startedUs > TIMING_START_US) {
            waitDone(before + 1);
            return 0;
        }
    }
    noInterrupts();
    const uint32_t c0 = ARM_DWT_CYCCNT;
    for (uint32_t& s : timingSamples) {
        s = IMXRT_FLEXIO3_S.PIN;
    }
    const uint32_t cycles = ARM_DWT_CYCCNT - c0;
    interrupts();
    waitDone(before + 1);
    return cycles;
}

// Each write changes the data and then moves WR down and up, in that order and in samples apart.
// A sample in which WR and D0 change together counts as a write out of order.
static void testWrTiming() {
    char seen[96];
    char wanted[32];
    if (!ready()) {
        return;
    }
    fill(frame, Display::STEP_PX * Display::STEP_PX * BYTES_PER_PIXEL, SWITCHING);
    const uint32_t cycles = sampleFirstBurst();
    if (cycles == 0) {
        test::fail("the rectangle refused or never started", "sent");
        return;
    }
    // the events of one write in their order: the data change, WR falling, WR rising
    enum class Next { DATA, FALL, RISE };
    Next next = Next::DATA;
    bool started = false;
    uint32_t writes = 0;
    uint32_t outOfOrder = 0;
    uint32_t fallMin = UINT32_MAX;
    uint32_t riseToDataMin = UINT32_MAX;
    uint32_t dataAt = 0;
    uint32_t riseAt = 0;
    for (uint32_t i = 1; i < TIMING_SAMPLES; ++i) {
        const uint32_t changed = timingSamples[i] ^ timingSamples[i - 1];
        const bool data = (changed & D0_BIT) != 0;
        const bool wr = (changed & WR_BIT) != 0;
        if (!data && !wr) {
            continue;
        }
        const bool falls = wr && (timingSamples[i] & WR_BIT) == 0;
        if (!started) {
            started = data;
            if (!started) {
                continue;
            }
        }
        if (data && wr) {
            ++outOfOrder;
            next = Next::DATA;
            continue;
        }
        if (data && next == Next::DATA) {
            if (writes > 0) {
                riseToDataMin = min(riseToDataMin, i - riseAt);
            }
            dataAt = i;
            next = Next::FALL;
        } else if (falls && next == Next::FALL) {
            fallMin = min(fallMin, i - dataAt);
            next = Next::RISE;
        } else if (wr && !falls && next == Next::RISE) {
            riseAt = i;
            ++writes;
            next = Next::DATA;
        } else {
            // a write out of order starts the count again at its next data change
            ++outOfOrder;
            next = data ? Next::FALL : Next::DATA;
            dataAt = i;
        }
    }
    const uint32_t sampleNs = cycles * NS_PER_US / (F_CPU_ACTUAL / US_PER_S) / TIMING_SAMPLES;
    Serial.printf("%lu writes, %lu out of order, %lu ns a sample; WR fell at least %lu samples "
                  "after the data, the data changed at least %lu samples after WR rose\n",
                  writes, outOfOrder, sampleNs, fallMin, riseToDataMin);
    if (outOfOrder != 0) {
        snprintf(seen, sizeof seen, "%lu writes out of order", outOfOrder);
        test::fail(seen, "data, then WR falling, then WR rising, in samples apart");
        return;
    }
    if (writes < TIMING_WRITES_MIN) {
        snprintf(seen, sizeof seen, "%lu writes in the samples", writes);
        snprintf(wanted, sizeof wanted, "at least %lu", TIMING_WRITES_MIN);
        test::fail(seen, wanted);
        return;
    }
    test::pass();
}

// ---- with-lighting

using test::lighting;

// Sends a lighting frame every lamps' frame period for ms while the display sends the screen in
// bands without a pause, and counts the frames the lighting refused because the last was not out.
static uint32_t countRefusals(uint32_t ms, uint32_t& shows, uint32_t& frames) {
    uint32_t refused = 0;
    uint32_t sentBands = 0;
    const uint32_t start = doneCount;
    const uint32_t t0 = millis();
    uint32_t nextShow = t0;
    shows = 0;
    while (millis() - t0 < ms) {
        if (int32_t(millis() - nextShow) >= 0) {
            nextShow += LAMPS_FRAME_MS;
            ++shows;
            if (!lighting.show()) {
                ++refused;
            }
        }
        if (doneCount - start == sentBands &&
            display.send(uint16_t(sentBands % BANDS * BAND_COLUMNS), 0, BAND_COLUMNS, H, band,
                         onDone)) {
            ++sentBands;
        }
    }
    waitDone(start + sentBands);
    frames = (doneCount - start) / BANDS;
    return refused;
}

static void testWithLighting() {
    char seen[96];
    char wanted[64];
    if (!ready()) {
        return;
    }
    Lighting::Settings settings;
    settings.leds[BENCH_CHAIN] = Lighting::MAX_CHAIN_LEDS;
    lighting.configure(settings);
    if (!lighting.begin()) {
        test::fail("the lighting's begin() false beside the display", "true");
        return;
    }
    fill_solid(lighting.chain(BENCH_CHAIN), lighting.leds(BENCH_CHAIN), CRGB::Black);
    fill(band, sizeof band, CYAN);
    uint32_t shows = 0;
    uint32_t frames = 0;
    const uint32_t ms = test::durationMs(LIGHTING_QUICK_MS, LIGHTING_SOAK_MS);
    const uint32_t refused = countRefusals(ms, shows, frames);
    const uint32_t frameUs = frames > 0 ? ms * US_PER_MS / frames : 0;
    const uint32_t frameMaxUs =
        Display::FRAME_BUS_US * (PERMILLE + FRAME_SLACK_PERMILLE) / PERMILLE;
    Serial.printf("%lu lighting frames, %lu refused; %lu screens, %lu us each\n", shows, refused,
                  frames, frameUs);
    if (refused != 0) {
        snprintf(seen, sizeof seen, "%lu of %lu lighting frames refused", refused, shows);
        test::fail(seen, "none");
        return;
    }
    if (frames == 0 || frameUs > frameMaxUs) {
        snprintf(seen, sizeof seen, "%lu us a screen beside the lighting", frameUs);
        snprintf(wanted, sizeof wanted, "%lu us at most", frameMaxUs);
        test::fail(seen, wanted);
        return;
    }
    test::pass();
}

static const Test TESTS[] = {
    {"display.start", RunsOn::BENCH, ASK_LIMIT_S, ASK_LIMIT_S, testStart, resumeStart},
    {"display.restart", RunsOn::BENCH, POWER_LIMIT_S, POWER_LIMIT_S, testRestart, nullptr},
    {"display.picture", RunsOn::BENCH, ASK_LIMIT_S, ASK_LIMIT_S, testPicture, nullptr},
    {"display.edges", RunsOn::BENCH, ASK_LIMIT_S, ASK_LIMIT_S, testEdges, nullptr},
    {"display.rectangles", RunsOn::TEENSY, QUICK_LIMIT_S, QUICK_LIMIT_S, testRectangles, nullptr},
    {"display.refills", RunsOn::TEENSY, QUICK_LIMIT_S, REFILLS_SOAK_LIMIT_S, testRefills, nullptr},
    {"display.restart-steps", RunsOn::TEENSY, QUICK_LIMIT_S, QUICK_LIMIT_S, testRestartSteps,
     nullptr},
    {"display.repeated-restarts", RunsOn::BENCH, RESTARTS_LIMIT_S, RESTARTS_LIMIT_S,
     testRepeatedRestarts, nullptr},
    {"display.setup", RunsOn::TEENSY, QUICK_LIMIT_S, QUICK_LIMIT_S, testSetup, nullptr},
    {"display.wr-timing", RunsOn::TEENSY, QUICK_LIMIT_S, QUICK_LIMIT_S, testWrTiming, nullptr},
    {"display.with-lighting", RunsOn::TEENSY, QUICK_LIMIT_S, REFILLS_SOAK_LIMIT_S, testWithLighting,
     nullptr},
};

extern const Program DISPLAY_PROGRAM = {TESTS, sizeof TESTS / sizeof TESTS[0]};
