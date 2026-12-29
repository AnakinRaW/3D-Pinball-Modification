// Tests on the Teensy whether the IR ball sensing keeps its timing, and whether it reports the
// balls a person moves over one sensor.
//
//   clock             every phase length gives one read block a phase, dark and lit in turn,
//                     inside its phase, and the emitters stay dark once the phases stand
//   refusals          the phases refuse a start before begin(), a second start and values outside
//                     their range
//   read-window       under the game's load no channel is read before the sensors have settled or
//                     after its phase, and no reading is left out
//   overhead          the firmware's share of a conversion stays inside what the phase allows
//   small-clock       the Teensy's ADC reads one block a phase inside it, dark and lit in turn,
//                     and refuses every input but 0
//   small-signal      the small bench's sensor returns a value clear of its noise (needs the small
//                     bench, asks nothing)
//   build             a clear track and a ball give the sensor's two build values (asks at the
//                     bench)
//   pass              each pass of a ball gives one BALL_DETECTED and one BALL_RELEASED (asks at
//                     the bench)
//   dwell             BALL_RELEASED carries the time the ball stayed (asks at the bench)
//   room-light        changing room light reports no ball (asks at the bench)
//   ball-at-start     a ball on the sensor at the start does not fail the channel (asks at the
//                     bench)
//   unplugged           an emitter whose wire is pulled fails the channel, and plugging it back
//                       recovers it (asks at the bench)
//   unplugged-at-start  an emitter unplugged at the start fails the channel until the next start
//                       (asks at the bench)
//
// Wiring: clock, refusals, read-window, overhead and small-clock need none. They pulse the CLOCK
// pin and clock the converters' bus, whatever is connected there. read-window and overhead play
// loop.rgb from the card on the display and send dark light frames on chain F, which has no LEDs
// at the bench, so no LED lights. The bench tests run on either of two benches, which build asks
// for. The converter bench has one converter on the bus with CS-A, a sensor on its input CH0 and
// the LED switch on CLOCK, as docs/pin-assignment.md gives the pins, all supplied from the
// Teensy's 3V3 pin. The small bench has the sensor's output on pin 15 with 4.7 kOhm to
// GND, and its emitter through 220 Ohm, or 100 Ohm for a stock sensor board, on the LED switch.
// Its sensor takes its supply from the Teensy's 3V3 pin alone, since a sensor on another rail
// drives the pin while the Teensy is off. The sensor's emitter pulses in infrared while a test
// runs.
//
// build keeps its two values and the bench in the EEPROM, so the tests after it find them across
// restarts, until build runs again.

#include <Arduino.h>
#include <EEPROM.h>
#include <stdio.h>
#include <new>
// FastLED's fl/gfx/colorutils.h turns warnings off twice and back on once, so without
// the push and pop -Wunused-parameter and -Wreturn-type stay off for all code after it.
#pragma GCC diagnostic push
#include <FastLED.h>
#pragma GCC diagnostic pop
#include "core/pins.h"
#include "components/file-system.h"
#include "components/screen.h"
#include "components/video-player.h"
#include "core/clock.h"
#include "core/device-monitor.h"
#include "core/event-queue.h"
#include "drivers/display.h"
#include "drivers/ir-phase-plan.h"
#include "drivers/ir-phases.h"
#include "drivers/ir-sensing.h"
#include "drivers/lighting.h"
#include "drivers/storage.h"
#include "host/file-system-access.h"
#include "test-drivers.h"
#include "test-harness.h"
#include "test-media.h"

constexpr uint8_t CHANNEL =
    0;   // the bench's one sensor, on input CH0 of the converter CS-A selects
constexpr uint32_t US_PER_MS = 1000;
constexpr uint32_t NS_PER_US = 1000;
constexpr size_t TEXT = 160;
constexpr uint32_t LIMIT_S = 10;
constexpr uint32_t EVENTS = 16;

// clock: how long the phases run at each length, and how far the count of blocks may lie off,
// since delay() ends on a millisecond
constexpr uint32_t CLOCK_RUN_MS = 300;
constexpr uint32_t BLOCKS_SLACK = 3;
// refusals: a phase longer than the 16-bit counter holds at the peripheral clock divided by 4
constexpr uint32_t TOO_LONG_US = 2000;

// read-window and overhead: the load's duration, with room for writing loop.rgb in the first run
constexpr uint32_t LOAD_QUICK_MS = 10000;
constexpr uint32_t LOAD_SOAK_MS = 600000;
constexpr uint32_t LOAD_LIMIT_S = 120;
constexpr uint32_t LOAD_SOAK_LIMIT_S = 720;
constexpr uint32_t LAMPS_FRAME_MS = 11;                 // the lamps' frame period
constexpr uint8_t BENCH_CHAIN = Lighting::CHAINS - 1;   // chain F, without LEDs at the bench
constexpr Layer SLIDE = {1, 10};
constexpr uint16_t FULL_CLEAR = 20;   // the build values of the sixteen channels read under load
constexpr uint16_t FULL_BALL = 100;

// the bench tests
constexpr uint32_t BENCH_LIMIT_S = 300;
constexpr uint32_t STEP_TIMEOUT_MS = 120000;
constexpr uint32_t ASK_MS = 120000;
constexpr uint32_t BUILT_MAGIC = 0x49524231;   // marks the build values in the EEPROM as written
constexpr int BUILT_AT = 64;                   // their address in the EEPROM, clear of ir-view's
constexpr float CLEAR_OVER_NOISE = 1.5f;       // ir-sensing.md, Build step: clear against noise
constexpr float BALL_RISE = 2.0f;              // build: a ball lies on the sensor from this rise on
constexpr float STABLE_SHARE = 0.05f;          // build: two surveys this close count as settled
constexpr uint32_t PASSES = 5;
constexpr uint32_t AFTER_MS = 2000;      // pass: the wait for a stray event after the last pass
constexpr uint32_t HOLD_MIN_MS = 1000;   // dwell: the least a person holds the ball
constexpr uint32_t DWELL_SLACK_MS = 2;   // dwell: the payload against the two events' times
constexpr uint32_t QUIET_MS = 30000;     // room-light: how long no ball may be reported
constexpr uint32_t SETTLED_MS = 500;     // the ball or the pulled wire lies still before a restart
constexpr uint32_t AT_START_MS = 1000;   // ball-at-start: the resting ball is reported by then

using test::display;
using test::files;
using test::irPhases;
using test::irSensing;
using test::lighting;
using test::screen;
using test::videoPlayer;

/// The build values of the bench's sensor, which the EEPROM keeps over a restart.
struct BuiltValues {
    uint32_t magic;
    uint16_t clearSteps;
    uint16_t ballSteps;
    bool small;   // the small bench: the sensor straight on the Teensy, without a converter
};
static BuiltValues built;

// TODO(IR board): delete with IrReader::TEENSY_ADC.
// The small bench reads through the Teensy's ADC. A driver keeps the phases it was made with, so
// that bench needs phases and drivers of its own kind here.
static IrPhases smallPhases(IrReader::TEENSY_ADC);

// The driver that holds the phases. A driver begins once, so one that lost the phases to another
// cannot take them back before the next start.
static IrSensing* owner = nullptr;
static char seen[TEXT];
static char wanted[TEXT];

// Hands the phases to a driver, or to a test that drives them itself with nullptr.
static void take(IrSensing* driver) {
    if (owner != driver) {
        irPhases.end();
        smallPhases.end();
        owner = driver;
    }
}

// Gets a figure in hundredths, since the test image's lines format no fraction.
static long hundredths(float value) {
    return lroundf(value * 100.0f);
}

// ---- clock and refusals

static volatile uint32_t handled = 0;
static volatile uint32_t litSeen = 0;
static volatile uint32_t shortBlocks = 0;
static volatile uint8_t blockInputs = IrPhases::INPUTS;   // the inputs a whole block reads

// Counts the phases the reader's interrupt hands over.
FASTRUN static void countPhase(void*, bool lit, const uint16_t*, uint8_t read) {
    handled = handled + 1;
    litSeen = litSeen + (lit ? 1 : 0);
    shortBlocks = shortBlocks + (read < blockInputs ? 1 : 0);
}

// Runs begun phases at every phase length over the first n inputs and fails the test unless each
// phase gives one whole block inside it, dark and lit in turn, and CLOCK stands low, which leaves
// the emitters dark, once they stop. A block may start up to earlierUs before the plan's first
// read.
static bool runPhases(IrPhases& phases, uint8_t n, uint32_t earlierUs = 0) {
    uint8_t inputs[IrPhases::INPUTS];
    for (uint8_t i = 0; i < n; ++i) {
        inputs[i] = i;
    }
    blockInputs = n;
    for (uint8_t c = 0; c < uint8_t(IrPhaseChoice::COUNT); ++c) {
        IrPhasePlan plan = {};
        if (!planIrPhase(n, IrPhaseChoice(c), plan)) {
            test::fail("no plan for the channels", "a plan");
            return false;
        }
        handled = 0;
        litSeen = 0;
        shortBlocks = 0;
        const uint32_t missedBefore = phases.missed();
        if (!phases.start(plan.phaseUs, plan.firstReadUs, inputs, n)) {
            test::fail("start() false", "true");
            return false;
        }
        delay(CLOCK_RUN_MS);
        phases.stop();
        const IrPhases::Timing t = phases.timing();
        const uint32_t blocks = CLOCK_RUN_MS * US_PER_MS / plan.phaseUs;
        const uint32_t missed = phases.missed() - missedBefore;
        Serial.printf("phase %lu us: %lu blocks, %lu lit, read from %lu to %lu us, the longest "
                      "block %lu ns, %lu past their phase, %lu in the same phase as the one "
                      "before, %lu short, %lu readings missed\n",
                      plan.phaseUs, t.blocks, litSeen, t.earliestStartUs, t.latestEndUs,
                      t.longestBlockNs, t.pastPhase, t.samePhase, shortBlocks, missed);
        snprintf(wanted, sizeof wanted,
                 "%lu blocks within %lu, half of them lit, read from %lu us at the earliest to "
                 "%lu us at the latest, none short, missed, past its phase or twice in a phase",
                 blocks, BLOCKS_SLACK, plan.firstReadUs - earlierUs - 1, plan.phaseUs);
        const uint32_t off = t.blocks > blocks ? t.blocks - blocks : blocks - t.blocks;
        const uint32_t litOff =
            2 * litSeen > t.blocks ? 2 * litSeen - t.blocks : t.blocks - 2 * litSeen;
        if (off > BLOCKS_SLACK || handled != t.blocks || litOff > 1 || t.samePhase != 0 ||
            t.pastPhase != 0 || shortBlocks != 0 || missed != 0 ||
            t.earliestStartUs + earlierUs + 1 < plan.firstReadUs || t.latestEndUs > plan.phaseUs) {
            snprintf(seen, sizeof seen,
                     "phase %lu us: %lu blocks, %lu handled, %lu lit, read from %lu to %lu us, "
                     "%lu short, %lu missed, %lu past, %lu twice",
                     plan.phaseUs, t.blocks, handled, litSeen, t.earliestStartUs, t.latestEndUs,
                     shortBlocks, missed, t.pastPhase, t.samePhase);
            test::fail(seen, wanted);
            return false;
        }
        if (digitalReadFast(pins::IR_CLOCK) != LOW) {
            test::fail("the CLOCK pin lights the emitters with the phases stopped", "low");
            return false;
        }
    }
    return true;
}

static void testClock() {
    take(nullptr);
    if (!irPhases.begin(countPhase, nullptr)) {
        test::fail("begin() false", "true");
        return;
    }
    const bool good = runPhases(irPhases, IrPhases::INPUTS);
    irPhases.end();
    if (good) {
        test::pass();
    }
}

static void testSmallClock() {
    take(nullptr);
    if (!smallPhases.begin(countPhase, nullptr)) {
        test::fail("begin() false", "true");
        return;
    }
    if (digitalReadFast(pins::IR_CLOCK) != LOW) {
        smallPhases.end();
        test::fail("the CLOCK pin high after begin()", "low");
        return;
    }
    // The Teensy's ADC reads inputs 0 and 1, each once.
    IrPhasePlan plan = {};
    planIrPhase(IrPhases::ADC_INPUTS, IrPhaseChoice::TWO_READINGS, plan);
    const uint8_t twice[] = {0, 0};
    const uint8_t other[] = {2};
    const bool refused = !smallPhases.start(plan.phaseUs, plan.firstReadUs, twice, sizeof twice) &&
                         !smallPhases.start(plan.phaseUs, plan.firstReadUs, other, sizeof other);
    // The driver reads the first input earlier by one input's read block for each further input.
    const uint32_t earlierUs =
        ((IrPhases::ADC_INPUTS - 1) * IrPhases::ADC_READ_NS + ir::NS_PER_US - 1) / ir::NS_PER_US;
    const bool good = refused && runPhases(smallPhases, IrPhases::ADC_INPUTS, earlierUs);
    smallPhases.end();
    blockInputs = IrPhases::INPUTS;
    if (!refused) {
        test::fail("a start with input 2 or input 0 twice taken", "both refused");
        return;
    }
    if (!good) {
        return;
    }
    if (digitalReadFast(pins::IR_CLOCK) != LOW) {
        test::fail("the CLOCK pin high after end()", "low");
        return;
    }
    test::pass();
}

static void testRefusals() {
    take(nullptr);
    const uint8_t inputs[] = {0, 1};
    const uint8_t past[] = {0, IrPhases::INPUTS};
    const uint8_t many[IrPhases::INPUTS + 1] = {};
    IrPhasePlan plan = {};
    planIrPhase(sizeof inputs, IrPhaseChoice::TWO_READINGS, plan);
    const uint32_t phaseUs = plan.phaseUs;
    const uint32_t firstUs = plan.firstReadUs;
    if (irPhases.start(phaseUs, firstUs, inputs, sizeof inputs)) {
        test::fail("start() true before begin()", "false");
        irPhases.end();
        return;
    }
    const bool begun = irPhases.begin(countPhase, nullptr);
    // Each start that has to be refused, with the phases standing.
    const bool refused = begun && !irPhases.begin(countPhase, &plan) &&
                         !irPhases.start(phaseUs, firstUs, nullptr, sizeof inputs) &&
                         !irPhases.start(phaseUs, firstUs, inputs, 0) &&
                         !irPhases.start(phaseUs, firstUs, many, sizeof many) &&
                         !irPhases.start(phaseUs, firstUs, past, sizeof past) &&
                         !irPhases.start(phaseUs, 0, inputs, sizeof inputs) &&
                         !irPhases.start(phaseUs, phaseUs, inputs, sizeof inputs) &&
                         !irPhases.start(TOO_LONG_US, firstUs, inputs, sizeof inputs);
    const bool started = refused && irPhases.start(phaseUs, firstUs, inputs, sizeof inputs);
    const bool second = started && irPhases.start(phaseUs, firstUs, inputs, sizeof inputs);
    irPhases.end();
    if (!begun || !refused || !started || second) {
        snprintf(seen, sizeof seen,
                 "begun %d, every bad start refused %d, started %d, started "
                 "twice %d",
                 begun, refused, started, second);
        test::fail(seen, "begun, refused, started and not started twice");
        return;
    }
    if (digitalReadFast(pins::IR_CLOCK) != LOW) {
        test::fail("the CLOCK pin high after end()", "low");
        return;
    }
    test::pass();
}

// ---- read-window and overhead

// The drivers of the bench tests and of the timing tests are built in the PSRAM at their first
// use, since RAM1 lacks the room for four further drivers. The start leaves EXTMEM uncleared and
// builds nothing there, so each driver is built at run time.
static IrSensing& late(uint8_t* room, IrSensing*& made, IrPhases& phases) {
    if (made == nullptr) {
        made = new (room) IrSensing(phases, events);
    }
    return *made;
}

// sixteen channels, as the full board has them
alignas(IrSensing) EXTMEM static uint8_t fullRoom[sizeof(IrSensing)];
static IrSensing* fullMade = nullptr;
static IrSensing& full() {
    return late(fullRoom, fullMade, irPhases);
}
static bool fullBegun = false;

static lv_obj_t* viewport(lv_obj_t* parent, int32_t x, int32_t y, int32_t w, int32_t h) {
    lv_obj_t* o = lv_obj_create(parent);
    lv_obj_remove_style_all(o);
    lv_obj_set_pos(o, x, y);
    lv_obj_set_size(o, w, h);
    return o;
}

// Begins the display, the screen, the video player and the lighting once and writes loop.rgb.
// Skips the test without a card.
static bool loadReady() {
    static bool begun = false;
    if (!storage.begin()) {
        test::skip("no card in the socket");
        return false;
    }
    if (!begun) {
        if (!display.begin()) {
            test::fail("the display's begin() false", "true");
            return false;
        }
        screen.begin();
        videoPlayer.begin();
        Lighting::Settings settings;
        settings.leds[BENCH_CHAIN] = Lighting::MAX_CHAIN_LEDS;
        lighting.configure(settings);
        if (!lighting.begin()) {
            test::fail("the lighting's begin() false", "true");
            return false;
        }
        fill_solid(lighting.chain(BENCH_CHAIN), lighting.leds(BENCH_CHAIN), CRGB::Black);
        begun = true;
    }
    if (!media::writeLoop()) {
        test::fail("writing the test files failed", "they reach the card");
        return false;
    }
    FileSystemAccess::use(files, media::GAME);
    return true;
}

// Begins the driver of sixteen channels once. Its readings are whatever the bus returns, so its
// channels fail their calibration, and their values still run through the evaluation.
static bool fullReady() {
    if (fullBegun && owner != &full()) {
        test::skip("another test took the converters since, so this one needs a restart");
        return false;
    }
    take(&full());
    if (!fullBegun) {
        IrChannelEntry entries[IrSensing::CHANNELS];
        for (uint8_t c = 0; c < IrSensing::CHANNELS; ++c) {
            entries[c] = {c, FULL_CLEAR, FULL_BALL, c, IrSensor::NONE, false};
        }
        full().configure(entries, IrSensing::CHANNELS);
        if (!full().begin()) {
            test::fail("begin() of sixteen channels false", "true");
            return false;
        }
        fullBegun = true;
    }
    return true;
}

// Runs the sixteen channels under the game's load, a video on the display and dark light frames,
// and gets the timing of their read blocks and the readings left out.
static bool measureLoaded(IrPhases::Timing& t, uint32_t& missed) {
    if (!loadReady() || !fullReady()) {
        return false;
    }
    lv_obj_t* v = viewport(screen.slide(SLIDE), 0, 0, media::W, media::H);
    if (!videoPlayer.play(v, "loop", true, false)) {
        test::fail("play() false", "the video plays");
        return false;
    }
    const uint32_t missedBefore = full().missed();
    irPhases.clearTiming();
    const uint32_t durationMs = test::durationMs(LOAD_QUICK_MS, LOAD_SOAK_MS);
    const uint32_t t0 = millis();
    uint32_t nextLight = t0;
    uint32_t lightFrames = 0;
    while (millis() - t0 < durationMs) {
        if (int32_t(millis() - nextLight) >= 0) {
            nextLight += LAMPS_FRAME_MS;
            lightFrames += lighting.show() ? 1 : 0;
        }
        // The channels' events are of no interest here.
        DriverEvent e[EVENTS];
        events.read(e, EVENTS);
        PinballEvents out;
        videoPlayer.update(nowUs(), out);
        screen.render();
    }
    t = irPhases.timing();
    missed = full().missed() - missedBefore;
    videoPlayer.stop(v);
    lv_obj_delete(v);
    const uint32_t blocks = durationMs * US_PER_MS / full().phase().phaseUs;
    Serial.printf("%lu of about %lu blocks in %lu ms, read from %lu to %lu us of %lu us, the "
                  "longest block %lu ns, %lu past their phase, %lu readings missed, %lu light "
                  "frames\n",
                  t.blocks, blocks, durationMs, t.earliestStartUs, t.latestEndUs,
                  full().phase().phaseUs, t.longestBlockNs, t.pastPhase, missed, lightFrames);
    return true;
}

static void testReadWindow() {
    IrPhases::Timing t = {};
    uint32_t missed = 0;
    if (!measureLoaded(t, missed)) {
        return;
    }
    const IrPhasePlan plan = full().phase();
    const uint32_t settleUs = (ir::SETTLE_NS + NS_PER_US - 1) / NS_PER_US;
    if (t.blocks == 0 || t.earliestStartUs < settleUs || t.latestEndUs > plan.phaseUs ||
        t.pastPhase != 0 || t.samePhase != 0 || missed != 0) {
        snprintf(seen, sizeof seen,
                 "%lu blocks read from %lu to %lu us, %lu past their phase, %lu twice in a "
                 "phase, %lu readings missed",
                 t.blocks, t.earliestStartUs, t.latestEndUs, t.pastPhase, t.samePhase, missed);
        snprintf(wanted, sizeof wanted, "every block between %lu and %lu us, no reading missed",
                 settleUs, plan.phaseUs);
        test::fail(seen, wanted);
        return;
    }
    test::pass();
}

static void testOverhead() {
    IrPhases::Timing t = {};
    uint32_t missed = 0;
    if (!measureLoaded(t, missed)) {
        return;
    }
    // ir-sensing.md, Reading sensor values: t_ovh is the block over its channels less a
    // conversion's clocks, and has to stay within (T - jit - t_inv) / N - t_conv.
    const IrPhasePlan plan = full().phase();
    const uint32_t conversionNs = ir::SLOT_NS - ir::OVERHEAD_US * NS_PER_US;
    const uint32_t perChannelNs = t.longestBlockNs / IrSensing::CHANNELS;
    const uint32_t limitNs =
        (plan.phaseUs * NS_PER_US - ir::JITTER_US * NS_PER_US - ir::SETTLE_NS) /
            IrSensing::CHANNELS -
        conversionNs;
    const int32_t overheadNs = int32_t(perChannelNs) - int32_t(conversionNs);
    Serial.printf("t_ovh %ld ns of %lu ns allowed, %lu ns reserved\n", long(overheadNs), limitNs,
                  ir::OVERHEAD_US * NS_PER_US);
    if (t.blocks == 0 || overheadNs > int32_t(limitNs)) {
        snprintf(seen, sizeof seen, "t_ovh %ld ns over %lu blocks", long(overheadNs), t.blocks);
        snprintf(wanted, sizeof wanted, "%lu ns at most", limitNs);
        test::fail(seen, wanted);
        return;
    }
    test::pass();
}

// ---- the bench tests

// build and small-signal: the channel without build values, on either bench
alignas(IrSensing) EXTMEM static uint8_t surveyorRoom[sizeof(IrSensing)];
static IrSensing* surveyorMade = nullptr;
static IrSensing& surveyor() {
    return late(surveyorRoom, surveyorMade, irPhases);
}
alignas(IrSensing) EXTMEM static uint8_t smallSurveyorRoom[sizeof(IrSensing)];
static IrSensing* smallSurveyorMade = nullptr;
static IrSensing& smallSurveyor() {
    return late(smallSurveyorRoom, smallSurveyorMade, smallPhases);
}
static bool surveyorBegun = false;
static bool smallSurveyorBegun = false;
alignas(IrSensing) EXTMEM static uint8_t smallSensingRoom[sizeof(IrSensing)];
static IrSensing* smallSensingMade = nullptr;
static IrSensing& smallSensing() {
    return late(smallSensingRoom, smallSensingMade, smallPhases);
}
static bool sharedBegun = false;
static IrSensing* sensing = nullptr;   // the driver of the bench the build step found

// Begins a driver once with the bench's channel and no build values, which registers the channel
// to be read and surveyed. Skips the test where another test took the phases since.
static bool blankReady(IrSensing& driver, bool& begun) {
    if (begun && owner != &driver) {
        test::skip("another test took the converters since, so this one needs a restart");
        return false;
    }
    take(&driver);
    if (!begun) {
        const IrChannelEntry blank = {CHANNEL, 0, 0, 0, IrSensor::NONE, false};
        driver.configure(&blank, 1);
        if (!driver.begin()) {
            test::fail("begin() false", "true");
            return false;
        }
        begun = true;
    }
    return true;
}

static bool isBall(const DriverEvent& e) {
    return e.type == DriverEventType::BALL_DETECTED || e.type == DriverEventType::BALL_RELEASED;
}

static bool isIrFault(const DriverEvent& e) {
    const bool fault =
        e.type == DriverEventType::DEVICE_FAILED || e.type == DriverEventType::DEVICE_RECOVERED;
    return fault && faultDevice(e.source) == Device::IR_SENSING;
}

static const char* nameOf(DriverEventType type) {
    switch (type) {
    case DriverEventType::BALL_DETECTED:
        return "BALL_DETECTED";
    case DriverEventType::BALL_RELEASED:
        return "BALL_RELEASED";
    case DriverEventType::DEVICE_FAILED:
        return "DEVICE_FAILED";
    case DriverEventType::DEVICE_RECOVERED:
        return "DEVICE_RECOVERED";
    default:
        return "another event";
    }
}

// Drops the events that wait.
static void drain() {
    DriverEvent e;
    while (events.read(&e, 1) == 1) {
    }
}

// Waits up to ms for the IR driver's next event of a kind, and gets whether it came.
static bool nextOf(bool (*kind)(const DriverEvent&), DriverEvent& e, uint32_t ms) {
    const uint32_t t0 = millis();
    while (millis() - t0 < ms) {
        if (events.read(&e, 1) == 1 && kind(e)) {
            return true;
        }
        delay(1);
    }
    return false;
}

// Waits up to ms for the next ball event and fails the test unless it is of the type wanted and
// comes from the bench's channel.
static bool expectBall(DriverEventType type, DriverEvent& e, uint32_t ms) {
    if (!nextOf(isBall, e, ms)) {
        snprintf(seen, sizeof seen, "no ball event within %lu ms", ms);
        test::fail(seen, nameOf(type));
        return false;
    }
    if (e.type != type || e.source != CHANNEL) {
        snprintf(seen, sizeof seen, "%s from channel %u", nameOf(e.type), e.source);
        snprintf(wanted, sizeof wanted, "%s from channel %u", nameOf(type), CHANNEL);
        test::fail(seen, wanted);
        return false;
    }
    return true;
}

// Waits up to ms for the device monitor's next event about the bench's channel and fails the test
// unless it is of the type wanted.
static bool expectFault(DriverEventType type, DriverEvent& e, uint32_t ms) {
    if (!nextOf(isIrFault, e, ms)) {
        snprintf(seen, sizeof seen, "no fault event within %lu ms", ms);
        test::fail(seen, nameOf(type));
        return false;
    }
    if (e.type != type || faultPart(e.source) != CHANNEL) {
        snprintf(seen, sizeof seen, "%s of part %u", nameOf(e.type), faultPart(e.source));
        snprintf(wanted, sizeof wanted, "%s of part %u", nameOf(type), CHANNEL);
        test::fail(seen, wanted);
        return false;
    }
    return true;
}

static IrState stateNow(IrSensing& driver) {
    uint32_t heldMs = 0;
    return driver.getState(CHANNEL, heldMs);
}

// Surveys the bench's channel and fails the test where no readings arrive.
static bool surveyChannel(IrSensing& driver, IrSurvey& result) {
    IrSurvey surveys[IrSensing::CHANNELS];
    if (!driver.survey(surveys)) {
        test::fail("survey() false", "the readings arrive");
        return false;
    }
    result = surveys[CHANNEL];
    return true;
}

// Surveys the bench's channel until its mean has passed a level and two surveys in a row agree,
// and fails the test where that does not happen in time.
static bool surveyUntil(IrSensing& driver, float level, bool above, IrSurvey& result) {
    const uint32_t t0 = millis();
    float before = -1.0f;
    while (millis() - t0 < STEP_TIMEOUT_MS) {
        if (!surveyChannel(driver, result)) {
            return false;
        }
        const bool past = above ? result.mean >= level : result.mean <= level;
        const float change = fabsf(result.mean - before);
        if (past && before >= 0.0f && change <= STABLE_SHARE * result.mean + 1.0f) {
            return true;
        }
        before = past ? result.mean : -1.0f;
    }
    snprintf(seen, sizeof seen, "the value stays at %ld hundredths of a step",
             hundredths(result.mean));
    snprintf(wanted, sizeof wanted, "%s %ld hundredths", above ? "at least" : "at most",
             hundredths(level));
    test::fail(seen, wanted);
    return false;
}

// Begins the shared driver once with the build values of the bench's channel, and has the device
// monitor watch it. Skips the test without build values.
static bool sharedReady() {
    EEPROM.get(BUILT_AT, built);
    if (built.magic != BUILT_MAGIC) {
        test::skip("no build values in the EEPROM, so ir-sensing.build has to run first");
        return false;
    }
    sensing = built.small ? &smallSensing() : &irSensing;
    if (sharedBegun && owner != sensing) {
        test::skip("another test took the converters since, so this one needs a restart");
        return false;
    }
    take(sensing);
    if (!sharedBegun) {
        const IrChannelEntry entry = {CHANNEL,         built.clearSteps,
                                      built.ballSteps, 0,
                                      IrSensor::NONE,  built.ballSteps < built.clearSteps};
        sensing->configure(&entry, 1);
        if (!sensing->begin()) {
            test::fail("begin() false", "true");
            return false;
        }
        sharedBegun = true;
        if (!deviceMonitor.watch(Device::IR_SENSING, *sensing)) {
            test::fail("the monitor refused the driver", "taken");
            return false;
        }
        IrCalibration c = {};
        sensing->calibration(CHANNEL, c);
        Serial.printf("built clear %u and ball %u steps; today scale %ld, threshold %ld, release "
                      "%ld, noise %ld, all in hundredths; phase %lu us\n",
                      built.clearSteps, built.ballSteps, hundredths(c.scale),
                      hundredths(c.threshold), hundredths(c.release), hundredths(sensing->noise()),
                      sensing->phase().phaseUs);
    }
    return true;
}

static void testSmallSignal() {
    if (!blankReady(smallSurveyor(), smallSurveyorBegun)) {
        return;
    }
    IrSurvey s = {};
    if (!surveyChannel(smallSurveyor(), s)) {
        return;
    }
    IrPhases::Timing t = smallPhases.timing();
    Serial.printf("small bench: value %ld, noise %ld hundredths of a step, phase %lu us, the "
                  "longest block %lu ns, %lu past their phase\n",
                  hundredths(s.mean), hundredths(s.noise), smallSurveyor().phase().phaseUs,
                  t.longestBlockNs, t.pastPhase);
    const float noise = s.noise > IrSensing::ROUNDING_NOISE ? s.noise : IrSensing::ROUNDING_NOISE;
    if (s.mean < CLEAR_OVER_NOISE * noise || t.pastPhase != 0) {
        snprintf(seen, sizeof seen, "value %ld, noise %ld hundredths of a step, %lu blocks past",
                 hundredths(s.mean), hundredths(noise), t.pastPhase);
        test::fail(seen, "a value of at least 1.5 times the noise, no block past its phase");
        return;
    }
    test::pass();
}

static void testBuild() {
    static bool asked = false;
    static bool small = false;
    if (!asked) {
        const test::Answer a = test::ask("does the sensor hang straight on the Teensy, the small "
                                         "bench without a converter",
                                         ASK_MS);
        if (a == test::Answer::NONE) {
            test::skip("no answer about the bench");
            return;
        }
        asked = true;
        small = a == test::Answer::YES;
    }
    IrSensing& driver = small ? smallSurveyor() : surveyor();
    if (!blankReady(driver, small ? smallSurveyorBegun : surveyorBegun)) {
        return;
    }
    if (test::ask("is the track over the sensor clear", ASK_MS) != test::Answer::YES) {
        test::skip("the track is not clear");
        return;
    }
    IrSurvey clear = {};
    if (!surveyChannel(driver, clear)) {
        return;
    }
    Serial.printf("clear %ld, noise %ld hundredths of a step\n", hundredths(clear.mean),
                  hundredths(clear.noise));
    const float noise =
        clear.noise > IrSensing::ROUNDING_NOISE ? clear.noise : IrSensing::ROUNDING_NOISE;
    if (clear.mean < CLEAR_OVER_NOISE * noise) {
        snprintf(seen, sizeof seen, "clear %ld, noise %ld hundredths of a step",
                 hundredths(clear.mean), hundredths(noise));
        test::fail(seen, "a clear value of at least 1.5 times the noise");
        return;
    }
    test::step("lay the ball on the track over the sensor");
    IrSurvey ball = {};
    if (!surveyUntil(driver, BALL_RISE * clear.mean, true, ball)) {
        return;
    }
    Serial.printf("ball %ld, noise %ld hundredths of a step\n", hundredths(ball.mean),
                  hundredths(ball.noise));
    // The start-up calibration asks the same of the two values, at the phase the driver runs.
    const float room = (ball.mean - clear.mean) / 2.0f;
    const float needed =
        (float(irReleaseMargin(driver.phase().phaseUs)) + IrSensing::CLEAR_MARGIN) * noise;
    const long clearSteps = lroundf(clear.mean);
    const long ballSteps = lroundf(ball.mean);
    if (room < needed || clearSteps < 1 || ballSteps > IrPhases::FULL_SCALE) {
        snprintf(seen, sizeof seen, "clear %ld, ball %ld, noise %ld hundredths of a step",
                 hundredths(clear.mean), hundredths(ball.mean), hundredths(noise));
        snprintf(wanted, sizeof wanted,
                 "half the gap of at least %ld hundredths, and both values inside the range",
                 hundredths(needed));
        test::fail(seen, wanted);
        return;
    }
    built = {BUILT_MAGIC, uint16_t(clearSteps), uint16_t(ballSteps), small};
    EEPROM.put(BUILT_AT, built);
    BuiltValues written = {};
    EEPROM.get(BUILT_AT, written);
    if (written.magic != BUILT_MAGIC || written.clearSteps != built.clearSteps ||
        written.ballSteps != built.ballSteps || written.small != built.small) {
        snprintf(seen, sizeof seen, "clear_build %u, ball_build %u read back", written.clearSteps,
                 written.ballSteps);
        snprintf(wanted, sizeof wanted, "clear_build %u, ball_build %u", built.clearSteps,
                 built.ballSteps);
        test::fail(seen, wanted);
        return;
    }
    test::step("take the ball off the track");
    IrSurvey after = {};
    if (!surveyUntil(driver, (clear.mean + ball.mean) / 2.0f, false, after)) {
        return;
    }
    Serial.printf("build values: clear_build %u, ball_build %u\n", built.clearSteps,
                  built.ballSteps);
    test::restart();
}

// Fails the test unless build values come back from the EEPROM after the restart, marked as
// written and inside the range build accepts.
static void resumeBuild() {
    EEPROM.get(BUILT_AT, built);
    if (built.magic != BUILT_MAGIC || built.clearSteps < 1 ||
        built.ballSteps > IrPhases::FULL_SCALE || built.ballSteps <= built.clearSteps) {
        snprintf(seen, sizeof seen, "magic %08lx, clear_build %u, ball_build %u",
                 static_cast<unsigned long>(built.magic), built.clearSteps, built.ballSteps);
        snprintf(wanted, sizeof wanted, "magic %08lx and the values build wrote",
                 static_cast<unsigned long>(BUILT_MAGIC));
        test::fail(seen, wanted);
        return;
    }
    Serial.printf("build values after the restart: clear_build %u, ball_build %u\n",
                  built.clearSteps, built.ballSteps);
    test::pass();
}

static void testPass() {
    if (!sharedReady()) {
        return;
    }
    drain();
    if (stateNow(*sensing) != IrState::CLEAR) {
        test::skip("a ball lies on the sensor");
        return;
    }
    snprintf(wanted, sizeof wanted, "pass the ball over the sensor %lu times", PASSES);
    test::step(wanted);
    DriverEvent e;
    for (uint32_t i = 0; i < PASSES; ++i) {
        if (!expectBall(DriverEventType::BALL_DETECTED, e, STEP_TIMEOUT_MS)) {
            return;
        }
        const uint32_t detectedUs = e.time;
        if (!expectBall(DriverEventType::BALL_RELEASED, e, STEP_TIMEOUT_MS)) {
            return;
        }
        Serial.printf("pass %lu: the ball stayed %lu ms, by the events' times %lu ms\n", i + 1,
                      payload<DriverEventType::BALL_RELEASED>(e),
                      (e.time - detectedUs) / US_PER_MS);
    }
    if (nextOf(isBall, e, AFTER_MS)) {
        snprintf(seen, sizeof seen, "%s after the %lu passes", nameOf(e.type), PASSES);
        test::fail(seen, "none");
        return;
    }
    if (stateNow(*sensing) != IrState::CLEAR || sensing->failed().parts != 0) {
        snprintf(seen, sizeof seen, "state %u, failed parts 0x%04x after the passes",
                 unsigned(stateNow(*sensing)), sensing->failed().parts);
        test::fail(seen, "clear and no part failed");
        return;
    }
    test::pass();
}

static void testDwell() {
    if (!sharedReady()) {
        return;
    }
    drain();
    if (stateNow(*sensing) != IrState::CLEAR) {
        test::skip("a ball lies on the sensor");
        return;
    }
    test::step("hold the ball over the sensor for a few seconds, then lift it");
    DriverEvent e;
    if (!expectBall(DriverEventType::BALL_DETECTED, e, STEP_TIMEOUT_MS)) {
        return;
    }
    const uint32_t detectedUs = e.time;
    if (stateNow(*sensing) != IrState::BALL) {
        test::fail("getState() clear after BALL_DETECTED", "a ball");
        return;
    }
    if (!expectBall(DriverEventType::BALL_RELEASED, e, STEP_TIMEOUT_MS)) {
        return;
    }
    const uint32_t dwellMs = payload<DriverEventType::BALL_RELEASED>(e);
    const uint32_t betweenMs = (e.time - detectedUs) / US_PER_MS;
    const uint32_t off = dwellMs > betweenMs ? dwellMs - betweenMs : betweenMs - dwellMs;
    Serial.printf("the ball stayed %lu ms, by the events' times %lu ms\n", dwellMs, betweenMs);
    if (off > DWELL_SLACK_MS || dwellMs < HOLD_MIN_MS || stateNow(*sensing) != IrState::CLEAR) {
        snprintf(seen, sizeof seen, "payload %lu ms, %lu ms between the events, state %u", dwellMs,
                 betweenMs, unsigned(stateNow(*sensing)));
        snprintf(wanted, sizeof wanted,
                 "the two within %lu ms of each other, %lu ms at least, and clear", DWELL_SLACK_MS,
                 HOLD_MIN_MS);
        test::fail(seen, wanted);
        return;
    }
    test::pass();
}

static void testRoomLight() {
    if (!sharedReady()) {
        return;
    }
    drain();
    if (stateNow(*sensing) != IrState::CLEAR) {
        test::skip("a ball lies on the sensor");
        return;
    }
    snprintf(wanted, sizeof wanted,
             "within %lu s switch the room light off and on, then hold a flickering LED lamp "
             "and a phone's torch near the sensor",
             QUIET_MS / 1000);
    test::step(wanted);
    DriverEvent e;
    const uint32_t t0 = millis();
    while (millis() - t0 < QUIET_MS) {
        if (events.read(&e, 1) == 1 && (isBall(e) || isIrFault(e))) {
            snprintf(seen, sizeof seen, "%s after %lu ms", nameOf(e.type), millis() - t0);
            test::fail(seen, "no event");
            return;
        }
        delay(1);
    }
    if (test::ask("did the room light change and both lamps shine at the sensor", ASK_MS) !=
        test::Answer::YES) {
        test::skip("the light was not changed");
        return;
    }
    test::pass();
}

static void testBallAtStart() {
    if (!sharedReady()) {
        return;
    }
    drain();
    if (stateNow(*sensing) != IrState::BALL) {
        test::step("lay the ball on the track over the sensor");
        DriverEvent e;
        if (!expectBall(DriverEventType::BALL_DETECTED, e, STEP_TIMEOUT_MS)) {
            return;
        }
    }
    delay(SETTLED_MS);
    test::restart();
}

static void resumeBallAtStart() {
    if (!sharedReady()) {
        return;
    }
    IrCalibration c = {};
    sensing->calibration(CHANNEL, c);
    if (c.failed || sensing->failed().parts != 0) {
        snprintf(seen, sizeof seen, "failed parts 0x%04x, scale %ld hundredths",
                 sensing->failed().parts, hundredths(c.scale));
        test::fail(seen, "no part failed with the ball on the sensor at the start");
        return;
    }
    // The ball that lies there is reported once the driver runs.
    DriverEvent e;
    if (!expectBall(DriverEventType::BALL_DETECTED, e, AT_START_MS)) {
        return;
    }
    test::step("lift the ball, then pass it over the sensor once");
    if (!expectBall(DriverEventType::BALL_RELEASED, e, STEP_TIMEOUT_MS) ||
        !expectBall(DriverEventType::BALL_DETECTED, e, STEP_TIMEOUT_MS) ||
        !expectBall(DriverEventType::BALL_RELEASED, e, STEP_TIMEOUT_MS)) {
        return;
    }
    if (sensing->failed().parts != 0) {
        test::fail("a part failed after the pass", "none");
        return;
    }
    test::pass();
}

static void testUnplugged() {
    if (!sharedReady()) {
        return;
    }
    drain();
    if (sensing->failed().parts != 0) {
        test::skip("the channel has failed already");
        return;
    }
    snprintf(wanted, sizeof wanted,
             "pull the wire off pin 3 of the sensor's connector, its LED cathode, for %lu s, "
             "then plug it back",
             IrSensing::FAULT_MS / 1000 + 2);
    test::step(wanted);
    DriverEvent e;
    if (!expectFault(DriverEventType::DEVICE_FAILED, e, STEP_TIMEOUT_MS) ||
        !expectFault(DriverEventType::DEVICE_RECOVERED, e, STEP_TIMEOUT_MS)) {
        return;
    }
    if (sensing->failed().parts != 0) {
        test::fail("a part still failed after DEVICE_RECOVERED", "none");
        return;
    }
    test::pass();
}

static void testUnpluggedAtStart() {
    if (!sharedReady()) {
        return;
    }
    drain();
    if (sensing->failed().parts == 0) {
        test::step("pull the wire off pin 3 of the sensor's connector, its LED cathode, and "
                   "leave it off");
        DriverEvent e;
        if (!expectFault(DriverEventType::DEVICE_FAILED, e, STEP_TIMEOUT_MS)) {
            return;
        }
    }
    delay(SETTLED_MS);
    test::restart();
}

static void resumeUnpluggedAtStart() {
    if (!sharedReady()) {
        return;
    }
    const PartMask bit = PartMask(1u << CHANNEL);
    if ((sensing->failed().parts & bit) == 0) {
        test::fail("the channel works with its emitter unplugged at the start", "failed");
        return;
    }
    test::step("plug the wire back onto pin 3");
    IrSurvey s = {};
    if (!surveyUntil(*sensing, IrSensing::FAULT_SHARE * built.clearSteps, true, s)) {
        return;
    }
    if ((sensing->failed().parts & bit) == 0) {
        test::fail("the channel works again once plugged back", "failed until the next start");
        return;
    }
    test::pass();
}

static const Test TESTS[] = {
    {"ir-sensing.clock", RunsOn::TEENSY, LIMIT_S, LIMIT_S, testClock, nullptr},
    {"ir-sensing.refusals", RunsOn::TEENSY, LIMIT_S, LIMIT_S, testRefusals, nullptr},
    {"ir-sensing.read-window", RunsOn::TEENSY, LOAD_LIMIT_S, LOAD_SOAK_LIMIT_S, testReadWindow,
     nullptr},
    {"ir-sensing.overhead", RunsOn::TEENSY, LOAD_LIMIT_S, LOAD_SOAK_LIMIT_S, testOverhead, nullptr},
    {"ir-sensing.small-clock", RunsOn::TEENSY, LIMIT_S, LIMIT_S, testSmallClock, nullptr},
    {"ir-sensing.small-signal", RunsOn::BENCH, LIMIT_S, LIMIT_S, testSmallSignal, nullptr},
    {"ir-sensing.build", RunsOn::BENCH, BENCH_LIMIT_S, BENCH_LIMIT_S, testBuild, resumeBuild},
    {"ir-sensing.pass", RunsOn::BENCH, BENCH_LIMIT_S, BENCH_LIMIT_S, testPass, nullptr},
    {"ir-sensing.dwell", RunsOn::BENCH, BENCH_LIMIT_S, BENCH_LIMIT_S, testDwell, nullptr},
    {"ir-sensing.room-light", RunsOn::BENCH, BENCH_LIMIT_S, BENCH_LIMIT_S, testRoomLight, nullptr},
    {"ir-sensing.ball-at-start", RunsOn::BENCH, BENCH_LIMIT_S, BENCH_LIMIT_S, testBallAtStart,
     resumeBallAtStart},
    {"ir-sensing.unplugged", RunsOn::BENCH, BENCH_LIMIT_S, BENCH_LIMIT_S, testUnplugged, nullptr},
    {"ir-sensing.unplugged-at-start", RunsOn::BENCH, BENCH_LIMIT_S, BENCH_LIMIT_S,
     testUnpluggedAtStart, resumeUnpluggedAtStart},
};

extern const Program IR_SENSING = {TESTS, sizeof TESTS / sizeof TESTS[0]};
