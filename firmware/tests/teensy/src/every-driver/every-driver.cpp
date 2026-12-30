// Tests on the Teensy the rules every driver follows, on every driver of firmware/src/drivers. Each
// driver stands in the register below with a function for each row, and a row runs every driver's
// function in turn. A driver that has no case for a row is named in the run's output.
//
//   before-begin  every call before begin() answers at once with false or empty data
//   out-of-range  a setting past its range behaves as the nearer end of the range
//   at-once       a call that starts a long transfer or a move returns while it still runs
//   begin-fails   a driver whose begin() failed answers every later call at once, with no data
//
// begin-fails takes every slot of the driver tick and keeps them, so it runs last and relies on the
// restart before the program.
//
// Wiring: none. The lighting runs on chain F, which has no LEDs at the bench, and sends dark
// frames. Chain A and its LEDs stay untouched. The solenoid driver pulls the trigger pins, which
// drive no coil at the bench. A servo on the servo pin stays at its start position. The display,
// where one is connected, shows black and then a dark gray column at its left edge. The audio
// driver plays a file that holds no sound, so a speaker stays silent.

#include <Arduino.h>
#include <stdarg.h>
#include <string.h>
// FastLED's fl/gfx/colorutils.h turns warnings off twice and back on once, so without
// the push and pop -Wunused-parameter and -Wreturn-type stay off for all code after it.
#pragma GCC diagnostic push
#include <FastLED.h>
#pragma GCC diagnostic pop
#include "core/pins.h"
#include "core/event-queue.h"
#include "drivers/audio.h"
#include "drivers/backlight.h"
#include "drivers/break-beam.h"
#include "drivers/contacts.h"
#include "drivers/display.h"
#include "drivers/ir-phases.h"
#include "drivers/ir-sensing.h"
#include "drivers/lighting.h"
#include "drivers/magnetic-rotary.h"
#include "drivers/servo-driver.h"
#include "drivers/solenoid-driver.h"
#include "drivers/storage.h"
#include "drivers/toggle-switch.h"
#include "drivers/flipper-buttons.h"
#include "drivers/touch.h"
#include "drivers/ws2812-color-encoder.h"
#include "io/port-expander.h"
#include "test-drivers.h"
#include "test-harness.h"

// the frame: a WS2812B takes 24 bits, and the lighting driver sends a bit as one symbol
constexpr uint32_t BITS_PER_LED = ws2812::BITS_PER_LED;
constexpr uint32_t BIT_NS = ws2812::SYMBOL_BITS * ws2812::SYMBOL_NS;
constexpr uint32_t NS_PER_US = 1000;
constexpr uint32_t SETTLE_MS = 10;    // longer than a frame, so no transfer is pending
constexpr uint32_t AT_ONCE_US = 50;   // what a call that only sets a value may take
constexpr uint32_t LIMIT_S = 10;      // the longest each test takes, with room to spare
constexpr size_t TEXT = 96;           // the room for what a test saw or wanted

// the chain the lighting runs on, F, which has no LEDs at the bench
constexpr uint8_t BENCH_CHAIN = Lighting::CHAINS - 1;
constexpr uint16_t TOO_MANY_LEDS = 1000;   // more LEDs than a chain takes
// adapter ratings below and above the two ratings
constexpr uint8_t ADAPTER_BELOW_A = Lighting::ADAPTER_MIN_A - 1;
constexpr uint8_t ADAPTER_ABOVE_A = Lighting::ADAPTER_MAX_A + 3;
// an angle past ServoDriver::ANGLE_LIMIT_DEG, and speeds below and above its range
constexpr uint8_t TOO_FAR_DEG = 255;
constexpr uint32_t TOO_SLOW_DEG_S = 0;
constexpr uint32_t TOO_FAST_DEG_S = 5000;
// the scoop's coil, whose trigger pin the solenoid cases pull, and pull times past both ends
constexpr uint8_t SOLENOID_COIL = SolenoidDriver::COILS - 1;
constexpr uint32_t TOO_SHORT_PULL_MS = 0;
constexpr uint32_t TOO_LONG_PULL_MS = 1000;
constexpr uint32_t US_PER_MS = 1000;
constexpr uint32_t PULL_WAIT_US = 250000;   // longer than every pull

// What a driver's case saw and what it wanted, where it failed.
struct Verdict {
    char seen[TEXT] = "";
    char wanted[TEXT] = "";

    // Notes what the case wanted.
    __attribute__((format(printf, 2, 3))) Verdict& want(const char* format, ...) {
        va_list args;
        va_start(args, format);
        vsnprintf(wanted, sizeof wanted, format, args);
        va_end(args);
        return *this;
    }

    // Notes what the case saw. Returns false, which the case returns as its failure.
    __attribute__((format(printf, 2, 3))) bool saw(const char* format, ...) {
        va_list args;
        va_start(args, format);
        vsnprintf(seen, sizeof seen, format, args);
        va_end(args);
        return false;
    }
};

// One driver of the register: its name and a function for each row, nullptr where the row has no
// case for it. A function returns true where the driver keeps the rule.
struct DriverCase {
    const char* name;
    bool (*beforeBegin)(Verdict&);
    bool (*outOfRange)(Verdict&);
    bool (*atOnce)(Verdict&);
    bool (*beginFails)(Verdict&);
};

// Gets how long fn takes, in microseconds.
template <typename F> static uint32_t timedUs(F fn) {
    const uint32_t t0Us = micros();
    fn();
    return micros() - t0Us;
}

// Gets whether a call that took us microseconds answered at once.
static bool atOnce(uint32_t us, const char* call, Verdict& v) {
    return us <= AT_ONCE_US || v.want("%lu us at most", AT_ONCE_US).saw("%s took %lu us", call, us);
}

// ---- the lighting driver

static Lighting lightingFresh;   // before-begin: never begun
// out-of-range and at-once: the shared lighting driver, the bench chain past its bound
using test::lighting;
static bool lightingBegun = false;

// an adapter rating past the range and the cap of the profile it counts as
struct AdapterCase {
    uint8_t adapterA;
    uint32_t capMa;
};
static const AdapterCase ADAPTERS[] = {
    {ADAPTER_BELOW_A, Lighting::PROFILE_3A.capMa},
    {ADAPTER_ABOVE_A, Lighting::PROFILE_6A.capMa},
};

// Configures the lighting with an adapter rating and too many LEDs on the bench chain, and begins
// it. A later begin() keeps the chains of the first.
static bool beginLighting(uint8_t adapterA) {
    Lighting::Settings settings;
    settings.adapterA = adapterA;
    settings.leds[BENCH_CHAIN] = TOO_MANY_LEDS;
    lighting.configure(settings);
    lightingBegun = lighting.begin();
    return lightingBegun;
}

static bool lightingBeforeBegin(Verdict& v) {
    bool shown = true;
    const uint32_t us = timedUs([&] { shown = lightingFresh.show(); });
    if (shown || lightingFresh.chain(0) != nullptr || lightingFresh.leds(0) != 0) {
        return v.want("show() false and no chain").saw("show() true or a chain with LEDs");
    }
    return atOnce(us, "show()", v);
}

static bool lightingOutOfRange(Verdict& v) {
    for (const AdapterCase& a : ADAPTERS) {
        if (!beginLighting(a.adapterA)) {
            return v.want("begin() true").saw("%u A: begin() false", a.adapterA);
        }
        if (lighting.profile().capMa != a.capMa ||
            lighting.leds(BENCH_CHAIN) != Lighting::MAX_CHAIN_LEDS) {
            return v.want("cap %lu mA, %u LEDs", a.capMa, Lighting::MAX_CHAIN_LEDS)
                .saw("%u A: cap %lu mA, %u LEDs", a.adapterA, lighting.profile().capMa,
                     lighting.leds(BENCH_CHAIN));
        }
    }
    return true;
}

// show() returns while the frame of the longest chain still goes out. A second show() right after
// it returns false at once, and one after the frame and its latch returns true.
static bool lightingAtOnce(Verdict& v) {
    if (!lightingBegun && !beginLighting(Lighting::ADAPTER_MIN_A)) {
        return v.want("begin() true").saw("begin() false");
    }
    const uint16_t longest = lighting.leds(BENCH_CHAIN);
    fill_solid(lighting.chain(BENCH_CHAIN), longest, CRGB::Black);
    const uint32_t frameUs = longest * BITS_PER_LED * BIT_NS / NS_PER_US;
    delay(SETTLE_MS);
    bool first = false;
    bool second = true;
    const uint32_t firstUs = timedUs([&] { first = lighting.show(); });
    const uint32_t secondUs = timedUs([&] { second = lighting.show(); });
    Serial.printf("show(): %lu us, the next one %lu us, a frame of %u LEDs %lu us\n", firstUs,
                  secondUs, longest, frameUs);
    if (!first || second) {
        return v.want("true, then false").saw("show() %d, the next one %d", first, second);
    }
    if (firstUs >= frameUs) {
        return v.want("less than the frame's %lu us", frameUs).saw("show() took %lu us", firstUs);
    }
    if (!atOnce(secondUs, "the second show()", v)) {
        return false;
    }
    delay(SETTLE_MS);
    return lighting.show() || v.want("true").saw("show() false after the frame");
}

// ---- the servo driver

static ServoDriver servoFresh;     // before-begin: never begun
static ServoDriver servoStarved;   // begin-fails: begins with the driver tick full
static ServoDriver servoMoving;    // at-once

// out-of-range: settings past a range, each beside a twin at the nearer end
struct ServoPair {
    ServoDriver::Settings past;
    ServoDriver::Settings nearer;
};
static const ServoPair SERVO_PAIRS[] = {
    {{ServoDriver::START_DEG, TOO_FAR_DEG, TOO_FAST_DEG_S},
     {ServoDriver::START_DEG, ServoDriver::ANGLE_LIMIT_DEG, ServoDriver::SPEED_MAX_DEG_S}},
    {{ServoDriver::START_DEG, ServoDriver::ANGLE_LIMIT_DEG, TOO_SLOW_DEG_S},
     {ServoDriver::START_DEG, ServoDriver::ANGLE_LIMIT_DEG, ServoDriver::SPEED_MIN_DEG_S}},
};
constexpr size_t SERVO_PAIR_COUNT = sizeof SERVO_PAIRS / sizeof SERVO_PAIRS[0];
static ServoDriver servoPast[SERVO_PAIR_COUNT];
static ServoDriver servoNearer[SERVO_PAIR_COUNT];

// Gets whether a servo driver answers every call at once with empty data: no move, the start
// position, no travel and no failed part.
static bool servoEmpty(ServoDriver& servo, Verdict& v) {
    const uint32_t us = timedUs([&] {
        servo.moveTo(ServoDriver::Position::END);
        servo.moveTo(ServoDriver::Position::END, ServoDriver::SPEED_MAX_DEG_S);
    });
    if (servo.position() != ServoDriver::Position::START || servo.travelMs() != 0 ||
        servo.travelMs(ServoDriver::SPEED_MAX_DEG_S) != 0 || servo.failed().parts != 0) {
        return v.want("empty data").saw("a position, a travel or a failed part");
    }
    return atOnce(us, "moveTo()", v);
}

static bool servoBeforeBegin(Verdict& v) {
    return servoEmpty(servoFresh, v);
}

static bool servoOutOfRange(Verdict& v) {
    for (size_t i = 0; i < SERVO_PAIR_COUNT; ++i) {
        const ServoPair& p = SERVO_PAIRS[i];
        servoPast[i].configure(p.past);
        servoNearer[i].configure(p.nearer);
        if (!servoPast[i].begin() || !servoNearer[i].begin()) {
            return v.want("begin() true").saw("begin() false");
        }
        if (servoPast[i].travelMs() != servoNearer[i].travelMs()) {
            return v.want("%lu ms, as at the nearer end", servoNearer[i].travelMs())
                .saw("%u to %u deg at %lu deg/s: %lu ms", p.past.startDeg, p.past.endDeg,
                     p.past.speedDegS, servoPast[i].travelMs());
        }
        // A speed handed to a move counts as the nearer end in the same way.
        if (servoNearer[i].travelMs(p.past.speedDegS) != servoNearer[i].travelMs()) {
            return v.want("%lu ms, as at the nearer end", servoNearer[i].travelMs())
                .saw("a move at %lu deg/s: %lu ms", p.past.speedDegS,
                     servoNearer[i].travelMs(p.past.speedDegS));
        }
    }
    return true;
}

// moveTo() returns at once and leaves the move to the driver tick. Both ends lie at the start
// position, so a servo on the pin does not move.
static bool servoAtOnce(Verdict& v) {
    servoMoving.configure(
        {ServoDriver::START_DEG, ServoDriver::START_DEG, ServoDriver::SPEED_DEG_S});
    if (!servoMoving.begin()) {
        return v.want("begin() true").saw("begin() false");
    }
    return atOnce(timedUs([] { servoMoving.moveTo(ServoDriver::Position::END); }), "moveTo()", v);
}

// With every slot of the driver tick taken, begin() returns false and every later call answers at
// once with nothing.
static bool servoBeginFails(Verdict& v) {
    if (servoStarved.begin()) {
        return v.want("false").saw("begin() true with the driver tick full");
    }
    return servoEmpty(servoStarved, v);
}

// ---- the storage driver

constexpr size_t STORAGE_BYTES = 65536;   // a read long enough to run past its start
constexpr char STORAGE_FILE[] = "/tests/every-driver.bin";
// in the PSRAM the programs share
static_assert(STORAGE_BYTES <= test::SCRATCH_BYTES, "the buffer fits the scratch");
static uint8_t* const storageBuffer = test::scratch();

// Before begin() a request fails at once. No part is reported failed. No stack is in use.
static bool storageBeforeBegin(Verdict& v) {
    FileRequest r;
    uint8_t into[16];
    const uint32_t us = timedUs([&] { storage.open(STORAGE_FILE).read(0, into, sizeof into, r); });
    if (r.status() != FileStatus::FAILED || storage.failed().parts != 0 ||
        storage.stackLeftBytes() != 0) {
        return v.want("FAILED at once, no failed part, no stack")
            .saw("status %u, parts %u, stack %lu", unsigned(r.status()),
                 unsigned(storage.failed().parts), storage.stackLeftBytes());
    }
    return atOnce(us, "read()", v);
}

// A long read returns while the card still moves its bytes.
static bool storageAtOnce(Verdict& v) {
    if (!storage.begin()) {
        return v.want("a card in the socket").saw("begin() false");
    }
    FileRequest r;
    storage.openWriter(STORAGE_FILE).rewrite(storageBuffer, STORAGE_BYTES, r);
    if (!r.wait()) {
        return v.want("the file written").saw("the write failed");
    }
    const uint32_t us =
        timedUs([&] { storage.open(STORAGE_FILE).read(0, storageBuffer, STORAGE_BYTES, r); });
    const bool pending = r.status() == FileStatus::PENDING;
    r.wait();
    return (pending || v.want("PENDING right after read()").saw("a read that had ended")) &&
           atOnce(us, "read()", v);
}

// ---- the display driver

// a column one step wide down the whole screen, two bytes of RGB565 a pixel
constexpr uint32_t DISPLAY_BAND_BYTES = uint32_t(Display::STEP_PX) * Display::HEIGHT * 2;
constexpr uint8_t DARK_GRAY = 0x10;         // both bytes of a dark RGB565 gray
constexpr uint32_t DISPLAY_DONE_MS = 100;   // far longer than a whole screen's bus time
static Display displayFresh;                // before-begin: never begun
static Display displayStarved;              // begin-fails: begins with the driver tick full
using test::display;                        // at-once: the shared display driver
DMAMEM static uint8_t displayBand[DISPLAY_BAND_BYTES];   // display.md: pixels in RAM1 or RAM2
static volatile bool displayOut = false;

// Gets whether a display driver answers every call at once with false or nothing.
static bool displayEmpty(Display& driver, Verdict& v) {
    bool sent = true;
    const uint32_t us =
        timedUs([&] { sent = driver.send(0, 0, Display::STEP_PX, 1, displayBand, [] {}); });
    driver.restart();
    if (sent || driver.restarting()) {
        return v.want("send() false, not restarting")
            .saw("send() %d, restarting %d", sent, driver.restarting());
    }
    return atOnce(us, "send()", v);
}

static bool displayBeforeBegin(Verdict& v) {
    return displayEmpty(displayFresh, v);
}

// A column down the whole screen returns while its bytes still go out, and a second rectangle
// right after it returns false at once.
static bool displayAtOnce(Verdict& v) {
    if (!display.begin()) {
        return v.want("begin() true").saw("begin() false");
    }
    memset(displayBand, DARK_GRAY, sizeof displayBand);
    displayOut = false;
    bool first = false;
    bool second = true;
    const uint32_t firstUs = timedUs([&] {
        first = display.send(0, 0, Display::STEP_PX, Display::HEIGHT, displayBand,
                             [] { displayOut = true; });
    });
    const bool outAtReturn = displayOut;
    const uint32_t secondUs =
        timedUs([&] { second = display.send(0, 0, Display::STEP_PX, 1, displayBand, [] {}); });
    const uint32_t t0 = millis();
    while (!displayOut && millis() - t0 < DISPLAY_DONE_MS) {
    }
    if (!first || second || outAtReturn || !displayOut) {
        return v.want("true while it goes out, then false, then its end")
            .saw("send() %d, the next %d, out at return %d, out later %d", first, second,
                 outAtReturn, displayOut);
    }
    return atOnce(firstUs, "send()", v) && atOnce(secondUs, "the second send()", v);
}

static bool displayBeginFails(Verdict& v) {
    if (displayStarved.begin()) {
        return v.want("false").saw("begin() true with the driver tick full");
    }
    return displayEmpty(displayStarved, v);
}

// ---- the touch driver

static EventQueue touchQueue;
static Touch touchFresh(io::wireBus, touchQueue, driverTick);     // before-begin: never begun
static Touch touchStarved(io::wireBus, touchQueue, driverTick);   // begin-fails

// Gets whether a touch driver answers every call at once with empty data.
static bool touchEmpty(Touch& touch, Verdict& v) {
    Finger f{};
    const uint32_t us = timedUs([&] { f = touch.finger(); });
    if (touch.present() || f.down || f.x != 0 || f.y != 0 || touch.failed().parts != 0) {
        return v.want("no module, no finger, no failed part")
            .saw("present %d, finger %d at %u, %u, failed parts %u", touch.present(), f.down, f.x,
                 f.y, unsigned(touch.failed().parts));
    }
    return atOnce(us, "finger()", v);
}

static bool touchBeforeBegin(Verdict& v) {
    return touchEmpty(touchFresh, v);
}

// out-of-range: readings above the range, beside a twin configured at the top of the range
static Touch touchPast(io::wireBus, touchQueue, driverTick);
static Touch touchNearer(io::wireBus, touchQueue, driverTick);

static bool touchOutOfRange(Verdict& v) {
    constexpr uint16_t ABOVE = Touch::RAW_MAX + 1;
    touchPast.configure({ABOVE, Touch::RAW_RIGHT, Touch::RAW_TOP, ABOVE});
    touchNearer.configure({Touch::RAW_MAX, Touch::RAW_RIGHT, Touch::RAW_TOP, Touch::RAW_MAX});
    const Touch::Settings past = touchPast.settings();
    const Touch::Settings nearer = touchNearer.settings();
    if (past.rawLeft != nearer.rawLeft || past.rawRight != nearer.rawRight ||
        past.rawTop != nearer.rawTop || past.rawBottom != nearer.rawBottom) {
        return v
            .want("%u, %u, %u, %u, as at the top of the range", nearer.rawLeft, nearer.rawRight,
                  nearer.rawTop, nearer.rawBottom)
            .saw("%u, %u, %u, %u", past.rawLeft, past.rawRight, past.rawTop, past.rawBottom);
    }
    return true;
}

static bool touchBeginFails(Verdict& v) {
    if (touchStarved.begin()) {
        return v.want("false").saw("begin() true with the driver tick full");
    }
    return touchEmpty(touchStarved, v);
}

// ---- the port expander and the contact driver

// A port expander whose set-up failed refuses every later attach(), so begin-fails runs the
// contact driver on the port expander that the port expander's case left with the driver tick full.
static io::PortExpander expanderFresh(io::wire2Bus, driverTick);     // before-begin: never attached
static io::PortExpander expanderStarved(io::wire2Bus, driverTick);   // begin-fails
static ContactDriver contactsFresh(expanderFresh, events);           // before-begin: never begun
static ContactDriver contactsStarved(expanderStarved, events);       // begin-fails

// Gets whether a port expander answers every call at once with empty data: every pin high, no
// working read and no failed one. A set-up that ran leaves the error flags of its unanswered write
// at each MCP23008 that is missing.
static bool expanderEmpty(io::PortExpander& expander, bool setUpRan, Verdict& v) {
    uint16_t levels = 0;
    const uint32_t us = timedUs([&] { levels = expander.levels(); });
    for (uint8_t chip = 0; chip < io::PortExpander::CHIPS; ++chip) {
        const bool missing = setUpRan && !expander.fitted(chip);
        if (levels != 0xFFFF || expander.lastReadUs(chip) != 0 ||
            (expander.errors(chip) != 0) != missing) {
            return v.want("levels 0xffff, no read, %s", missing ? "error flags" : "no error flags")
                .saw("chip %u: levels 0x%04x, last read %lu us, error flags 0x%08lx",
                     unsigned(chip), levels, expander.lastReadUs(chip), expander.errors(chip));
        }
    }
    return atOnce(us, "levels()", v);
}

static bool expanderBeforeBegin(Verdict& v) {
    return expanderEmpty(expanderFresh, false, v);
}

// The set-up needs a slot of the driver tick for its regular read, or the MCP23008 is missing.
// Either way attach() fails.
static bool expanderBeginFails(Verdict& v) {
    if (expanderStarved.attach(0xFFFF, [](uint16_t, uint16_t, uint32_t) {})) {
        return v.want("false").saw("attach() true with the driver tick full");
    }
    return expanderEmpty(expanderStarved, true, v);
}

// Gets whether a contact driver answers every call at once with empty data.
static bool contactsEmpty(ContactDriver& contacts, Verdict& v) {
    uint16_t closed = 1;
    const uint32_t us = timedUs([&] { closed = contacts.closed(); });
    if (closed != 0 || contacts.failed().parts != 0) {
        return v.want("nothing closed, no failed part")
            .saw("closed 0x%04x, failed parts %u", unsigned(closed),
                 unsigned(contacts.failed().parts));
    }
    return atOnce(us, "closed()", v);
}

static bool contactsBeforeBegin(Verdict& v) {
    return contactsEmpty(contactsFresh, v);
}

// Without an MCP23008 the machine has no contacts, which is no failure.
static bool contactsBeginFails(Verdict& v) {
    const bool absent = !expanderStarved.fitted(0) && !expanderStarved.fitted(1);
    if (contactsStarved.begin() != absent) {
        return v.want("%s", absent ? "true without an MCP23008" : "false with the tick full")
            .saw("begin() %s", absent ? "false" : "true");
    }
    return contactsEmpty(contactsStarved, v);
}

// ---- the audio driver

static EventQueue audioQueue;
static AudioDriver audioFresh(audioQueue);   // before-begin: never begun
// at-once: the shared audio driver, which holds the I²S2 port
using test::audio;
static AudioDriver audioSecond(audioQueue);   // begin-fails: begins after the shared driver

// Gets whether an audio driver answers every call at once with empty data: no number, no sound
// and an empty position.
static bool audioEmpty(AudioDriver& driver, Verdict& v) {
    uint32_t number = 1;
    const uint32_t us = timedUs([&] { number = driver.play(0, storage.open(STORAGE_FILE)); });
    driver.stop(0);
    if (number != 0 || driver.playing(0) || !driver.position(0).empty()) {
        return v.want("number 0, not playing, an empty position")
            .saw("number %lu, playing %d, empty %d", number, driver.playing(0),
                 driver.position(0).empty());
    }
    return atOnce(us, "play()", v);
}

static bool audioBeforeBegin(Verdict& v) {
    return audioEmpty(audioFresh, v);
}

// play() returns while the card still reads the file, with the sound requested. The file holds
// no sound, so the speaker stays silent.
static bool audioAtOnce(Verdict& v) {
    if (!storage.begin()) {
        return v.want("a card in the socket").saw("storage begin() false");
    }
    if (!audio.begin()) {
        return v.want("begin() true").saw("begin() false");
    }
    uint32_t number = 0;
    const uint32_t us = timedUs([&] { number = audio.play(0, storage.open(STORAGE_FILE)); });
    const bool requested = audio.playing(0);
    audio.stop(0);
    if (number == 0 || !requested) {
        return v.want("a number and the sound requested")
            .saw("number %lu, playing %d", number, requested);
    }
    return atOnce(us, "play()", v);
}

// A second audio driver finds the I²S2 port held, and answers every call at once with nothing.
static bool audioBeginFails(Verdict& v) {
    if (!audio.begin()) {
        return v.want("the first driver's begin() true").saw("begin() false");
    }
    if (audioSecond.begin()) {
        return v.want("false").saw("begin() true with the I2S2 port held");
    }
    return audioEmpty(audioSecond, v);
}

// ---- the IR driver

static IrPhases irIdlePhases;   // the phases of the two drivers below, never run
// before-begin: never begun
static IrSensing irFresh(irIdlePhases, events);
// begin-fails: no channel registered
static IrSensing irEmpty(irIdlePhases, events);

// Gets whether an IR driver answers every call at once with empty data, for a channel inside the
// range and for one past it.
static bool irAnswersEmpty(IrSensing& ir, Verdict& v) {
    for (const uint8_t channel : {uint8_t(0), IrSensing::CHANNELS}) {
        uint32_t heldMs = 1;
        IrState state = IrState::BALL;
        const uint32_t us = timedUs([&] { state = ir.getState(channel, heldMs); });
        IrCalibration c = {};
        if (state != IrState::CLEAR || heldMs != 0 || ir.failed().parts != 0 ||
            ir.calibration(channel, c) || ir.survey(nullptr)) {
            return v.want("clear for 0 ms, no failed part, no calibration, no survey")
                .saw("channel %u: state %u for %lu ms, failed parts %u", channel, unsigned(state),
                     heldMs, unsigned(ir.failed().parts));
        }
        if (!atOnce(us, "getState()", v)) {
            return false;
        }
    }
    return true;
}

static bool irBeforeBegin(Verdict& v) {
    return irAnswersEmpty(irFresh, v);
}

static bool irBeginFails(Verdict& v) {
    if (irEmpty.begin()) {
        return v.want("false").saw("begin() true without a channel");
    }
    return irAnswersEmpty(irEmpty, v);
}

// ---- the break beam driver

static BreakBeamDriver beamFresh(events, irFresh);     // before-begin: never begun
static BreakBeamDriver beamNoDrain(events, irEmpty);   // begin-fails: no channel for the drain

// Gets whether a break beam driver answers every call at once with empty data.
static bool beamEmpty(BreakBeamDriver& beam, Verdict& v) {
    bool blocked = true;
    const uint32_t us = timedUs([&] { blocked = beam.blocked(); });
    if (blocked || beam.failed().parts != 0) {
        return v.want("not blocked, no failed part")
            .saw("blocked %d, failed parts %u", blocked, unsigned(beam.failed().parts));
    }
    return atOnce(us, "blocked()", v);
}

static bool beamBeforeBegin(Verdict& v) {
    return beamEmpty(beamFresh, v);
}

static bool beamBeginFails(Verdict& v) {
    if (beamNoDrain.begin()) {
        return v.want("false").saw("begin() true without a channel for the drain");
    }
    return beamEmpty(beamNoDrain, v);
}

// ---- the controls driver

static ToggleSwitch toggleFresh(expanderFresh, events, driverTick);   // before-begin: never begun
static ToggleSwitch toggleStarved(expanderStarved, events,
                                  driverTick);   // begin-fails: the driver tick full

// Gets whether a toggle switch driver answers at once with position 0.
static bool toggleEmpty(ToggleSwitch& toggle, Verdict& v) {
    uint8_t position = 1;
    const uint32_t us = timedUs([&] { position = toggle.position(); });
    if (position != 0) {
        return v.want("position 0").saw("position %u", position);
    }
    return atOnce(us, "position()", v);
}

static bool toggleBeforeBegin(Verdict& v) {
    return toggleEmpty(toggleFresh, v);
}

static bool toggleBeginFails(Verdict& v) {
    if (toggleStarved.begin()) {
        return v.want("false").saw("begin() true with the driver tick full");
    }
    return toggleEmpty(toggleStarved, v);
}

// ---- the flipper button driver

static FlipperButtons flippersFresh(expanderFresh, events, driverTick);   // before-begin
static FlipperButtons flippersStarved(expanderStarved, events,
                                      driverTick);   // begin-fails: the driver tick full

// Gets whether a flipper button driver answers at once with both buttons released.
static bool flippersEmpty(FlipperButtons& flippers, Verdict& v) {
    bool left = true;
    bool right = true;
    const uint32_t us = timedUs([&] {
        left = flippers.pressed(FlipperButtons::LEFT);
        right = flippers.pressed(FlipperButtons::RIGHT);
    });
    if (left || right) {
        return v.want("both released").saw("left %d, right %d", left, right);
    }
    return atOnce(us, "pressed()", v);
}

static bool flippersBeforeBegin(Verdict& v) {
    return flippersEmpty(flippersFresh, v);
}

static bool flippersBeginFails(Verdict& v) {
    if (flippersStarved.begin()) {
        return v.want("false").saw("begin() true with the driver tick full");
    }
    return flippersEmpty(flippersStarved, v);
}

// ---- the backlight driver

static Backlight backlightFresh;   // before-begin: never begun

// set() before begin() leaves the pin as it is, and brightness() gives 0. begin() needs no slot of
// the driver tick and cannot fail, so the driver has no begin-fails case.
static bool backlightBeforeBegin(Verdict& v) {
    const uint32_t mux = *portConfigRegister(pins::BACKLIGHT);
    uint8_t percent = 1;
    const uint32_t us = timedUs([&] {
        backlightFresh.set(Backlight::FULL_PERCENT / 2);
        percent = backlightFresh.brightness();
    });
    if (percent != 0 || *portConfigRegister(pins::BACKLIGHT) != mux) {
        return v.want("brightness 0, the pin's mux 0x%08lx", mux)
            .saw("brightness %u, the pin's mux 0x%08lx", percent,
                 *portConfigRegister(pins::BACKLIGHT));
    }
    return atOnce(us, "set() and brightness()", v);
}

// ---- the solenoid driver

static SolenoidDriver solenoidFresh(events, driverTick);    // before-begin: never begun
using test::solenoids;                                      // out-of-range and at-once
static SolenoidDriver solenoidSecond(events, driverTick);   // begin-fails

// a pull time past each end of the range and the end it counts as
struct PullCase {
    uint32_t pastMs;
    uint32_t nearerMs;
};
static const PullCase PULLS[] = {
    {TOO_SHORT_PULL_MS, SolenoidDriver::PULL_MIN_MS},
    {TOO_LONG_PULL_MS, SolenoidDriver::PULL_MAX_MS},
};

// Gets whether a solenoid driver answers every call at once with empty data: no pull, no overdue
// coil, no ball and no failed part.
static bool solenoidEmpty(SolenoidDriver& coils, Verdict& v) {
    bool fired = true;
    const uint32_t us = timedUs([&] { fired = coils.fire(SOLENOID_COIL); });
    if (fired || coils.overdue() != 0 || coils.ballOn(0) || coils.failed().parts != 0) {
        return v.want("no pull, nothing overdue, no ball, no failed part")
            .saw("fire() %d, overdue 0x%x, ballOn() %d, failed parts %u", fired, coils.overdue(),
                 coils.ballOn(0), unsigned(coils.failed().parts));
    }
    return atOnce(us, "fire()", v);
}

// Begins the driver that pulls the bench's trigger pins, once.
static bool beginSolenoids(Verdict& v) {
    return solenoids.begin() || v.want("begin() true").saw("begin() false");
}

// Fires the coil with a pull time and gets how long its trigger pin stays high, in microseconds.
FASTRUN static uint32_t pullUs(uint32_t pullMs) {
    SolenoidDriver::Settings settings;
    settings.pullMs[SOLENOID_COIL] = pullMs;
    solenoids.configure(settings);
    delayMicroseconds(SolenoidDriver::COOL_US);
    const uint32_t t0Us = micros();
    if (!solenoids.fire(SOLENOID_COIL)) {
        return 0;
    }
    while (digitalReadFast(pins::SOLENOID_TRIGGERS[3]) == HIGH && micros() - t0Us < PULL_WAIT_US) {
    }
    return micros() - t0Us;
}

static bool solenoidBeforeBegin(Verdict& v) {
    return solenoidEmpty(solenoidFresh, v);
}

// A pull time past an end gives a pull no longer than the end's, and at most one tick period
// shorter.
static bool solenoidOutOfRange(Verdict& v) {
    if (!beginSolenoids(v)) {
        return false;
    }
    for (const PullCase& p : PULLS) {
        const uint32_t pastUs = pullUs(p.pastMs);
        const uint32_t nearerUs = pullUs(p.nearerMs);
        const uint32_t endUs = p.nearerMs * US_PER_MS;
        for (const uint32_t us : {pastUs, nearerUs}) {
            if (us == 0 || us > endUs + SolenoidDriver::LATE_US ||
                us + DriverTick::PERIOD_US < endUs) {
                return v.want("pulls of up to %lu us, as at the nearer end", endUs)
                    .saw("%lu ms pulled %lu us, %lu ms %lu us", p.pastMs, pastUs, p.nearerMs,
                         nearerUs);
            }
        }
    }
    solenoids.configure(SolenoidDriver::Settings{});
    return true;
}

// fire() returns while the pull it starts still runs.
static bool solenoidAtOnce(Verdict& v) {
    if (!beginSolenoids(v)) {
        return false;
    }
    delayMicroseconds(SolenoidDriver::COOL_US);
    bool fired = false;
    const uint32_t us = timedUs([&] { fired = solenoids.fire(SOLENOID_COIL); });
    if (!fired || digitalReadFast(pins::SOLENOID_TRIGGERS[3]) != HIGH) {
        return v.want("a pull that still runs").saw("fire() %d, the pin low", fired);
    }
    delayMicroseconds(PULL_WAIT_US);
    return atOnce(us, "fire()", v);
}

// A second solenoid driver finds the pins held and answers every call at once with nothing. The
// driver tick is full by now as well, which the computer tests of the solenoid driver cover.
static bool solenoidBeginFails(Verdict& v) {
    if (!beginSolenoids(v)) {
        return false;
    }
    if (solenoidSecond.begin()) {
        return v.want("false").saw("begin() true with the pins held");
    }
    return solenoidEmpty(solenoidSecond, v);
}

// ---- the magnetic rotary sensor driver

// before-begin: never begun
static MagneticRotaryDriver rotaryFresh(io::wire2Bus, events, driverTick);
// begin-fails: begins with the driver tick full
static MagneticRotaryDriver rotaryStarved(io::wire2Bus, events, driverTick);

// Gets whether a rotary driver answers every call at once with empty data.
static bool rotaryEmpty(MagneticRotaryDriver& rotary, Verdict& v) {
    int32_t position = 1;
    const uint32_t us = timedUs([&] { position = rotary.position(); });
    const MagnetState m = rotary.magnet();
    if (position != 0 || m.detected || m.tooWeak || m.tooStrong || m.agc != 0 ||
        rotary.failed().parts != 0) {
        return v.want("position 0, no magnet, no failed part")
            .saw("position %ld, magnet %d, gain %u, failed parts %u", long(position), m.detected,
                 unsigned(m.agc), unsigned(rotary.failed().parts));
    }
    return atOnce(us, "position()", v);
}

static bool rotaryBeforeBegin(Verdict& v) {
    return rotaryEmpty(rotaryFresh, v);
}

static bool rotaryBeginFails(Verdict& v) {
    if (rotaryStarved.begin()) {
        return v.want("false").saw("begin() true with the driver tick full");
    }
    return rotaryEmpty(rotaryStarved, v);
}

// ---- the register and the rows

static const DriverCase DRIVERS[] = {
    // begin() fails only when the heap has no room for the colors, which no setting reaches
    {"lighting", lightingBeforeBegin, lightingOutOfRange, lightingAtOnce, nullptr},
    {"servo", servoBeforeBegin, servoOutOfRange, servoAtOnce, servoBeginFails},
    // the storage driver takes no settings and no slot of the driver tick
    {"storage", storageBeforeBegin, nullptr, storageAtOnce, nullptr},
    // the display takes no settings
    {"display", displayBeforeBegin, nullptr, displayAtOnce, displayBeginFails},
    // the touch driver starts no long transfer
    {"touch", touchBeforeBegin, touchOutOfRange, nullptr, touchBeginFails},
    // the port expander and the contact driver take no settings and start no long transfer. The
    // port expander's set-up needs a slot of the driver tick
    {"port-expander", expanderBeforeBegin, nullptr, nullptr, expanderBeginFails},
    {"contacts", contactsBeforeBegin, nullptr, nullptr, contactsBeginFails},
    // the backlight's computer tests check its range. set() starts no long transfer, and begin()
    // needs no slot of the driver tick
    {"backlight", backlightBeforeBegin, nullptr, nullptr, nullptr},
    // the audio program checks the volume's range through its tap. begin() needs no slot of the
    // driver tick and fails when another audio driver holds the I²S2 port
    {"audio", audioBeforeBegin, nullptr, audioAtOnce, audioBeginFails},
    // the break beam driver takes no settings and starts no transfer. begin() needs no slot of the
    // driver tick and fails when the IR driver gives the drain no channel
    {"break-beam", beamBeforeBegin, nullptr, nullptr, beamBeginFails},
    // the controls driver takes no settings and starts no transfer
    {"controls", toggleBeforeBegin, nullptr, nullptr, toggleBeginFails},
    {"flipper-buttons", flippersBeforeBegin, nullptr, nullptr, flippersBeginFails},
    // begin() pulls every trigger pin once. It fails when another solenoid driver holds the pins
    // or the driver tick is full
    {"solenoid", solenoidBeforeBegin, solenoidOutOfRange, solenoidAtOnce, solenoidBeginFails},
    // the rotary sensor driver takes no settings and starts no long transfer
    {"magnetic-rotary", rotaryBeforeBegin, nullptr, nullptr, rotaryBeginFails},
    // the IR driver holds a channel past its range for not registered, which before-begin and
    // begin-fails ask for, and starts no transfer a caller waits for. begin() fails without a
    // channel
    {"ir-sensing", irBeforeBegin, nullptr, nullptr, irBeginFails},
};

// Runs a row's case of every driver and reports the first failure, or PASS.
template <bool (*DriverCase::*CASE)(Verdict&)> static void row() {
    for (const DriverCase& d : DRIVERS) {
        if (d.*CASE == nullptr) {
            Serial.printf("%s: no case for this row\n", d.name);
            continue;
        }
        Verdict v;
        if (!(d.*CASE)(v)) {
            char seen[TEXT + 16];
            snprintf(seen, sizeof seen, "%s: %s", d.name, v.seen);
            test::fail(seen, v.wanted);
            return;
        }
    }
    test::pass();
}

static void testBeginFails() {
    uint8_t taken = 0;
    while (driverTick.attach([] {}, DriverTick::PERIOD_US)) {
        ++taken;
    }
    Serial.printf("the driver tick had %u free slots\n", taken);
    row<&DriverCase::beginFails>();
}

static const Test TESTS[] = {
    {"every-driver.before-begin", RunsOn::TEENSY, LIMIT_S, LIMIT_S, row<&DriverCase::beforeBegin>,
     nullptr},
    {"every-driver.out-of-range", RunsOn::TEENSY, LIMIT_S, LIMIT_S, row<&DriverCase::outOfRange>,
     nullptr},
    {"every-driver.at-once", RunsOn::TEENSY, LIMIT_S, LIMIT_S, row<&DriverCase::atOnce>, nullptr},
    {"every-driver.begin-fails", RunsOn::TEENSY, LIMIT_S, LIMIT_S, testBeginFails, nullptr},
};

extern const Program EVERY_DRIVER = {TESTS, sizeof TESTS / sizeof TESTS[0]};
