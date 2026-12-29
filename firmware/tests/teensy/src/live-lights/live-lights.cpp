// Tests on the Teensy the live lights, through which a computer plays its colors on the LEDs, over
// the real USB port. The test runner plays the computer.
//
//   usb  every frame the runner sends as fast as it can reaches the chains whole and in order, at
//        least one a frame period, and every LED is dark once the runner has fallen silent
//
// Wiring: none, the Teensy on USB with the runner reading. The colors go to chains E and F, where
// no LED is wired, so nothing lights.

#include <Arduino.h>
#include "core/clock.h"
#include "drivers/lighting.h"
#include "host/live-lights.h"
#include "io/command-input.h"
#include "io/usb-command-port.h"
#include "logging/debug-log.h"
#include "test-drivers.h"
#include "test-harness.h"

constexpr uint8_t FIRST_CHAIN = 4;   // chain E, the first of the two chains without a LED
constexpr uint32_t FRAMES = 3000;
constexpr uint32_t START_US = 10000000;    // the runner's first frame after the FRAMES line
constexpr uint32_t GAP_US = 1000000;       // no further frame for so long fails the test
constexpr uint32_t END_SLACK_US = 10000;   // the end of the silence, timed from outside
constexpr uint32_t DRAIN_MS = 500;         // no byte for so long ends a stream that failed
constexpr uint32_t LIMIT_S = 60;   // FRAMES at one a frame period, the start and the silence
constexpr size_t TEXT = 64;

// test-harness.h: the colors of frame n behind its first LED. The modulus is a prime, so a lost USB
// packet of 512 bytes shifts the colors behind it to other values.
constexpr uint32_t FRAME_STEP = 31;
constexpr uint32_t BYTE_STEP = 7;
constexpr uint32_t MODULUS = 251;

using test::lighting;

static const char* nothingTakes() {
    return nullptr;
}

static io::UsbCommandPort port;
static io::CommandInput commands(port);
DMAMEM static LiveLights liveLights(lighting, port, nothingTakes);
static char seen[TEXT];

// Runs the parts of the firmware's main loop that the frames pass through.
static bool pass() {
    commands.update();
    const bool live = liveLights.update(nowUs());
    sendDebugLog();
    yield();
    return live;
}

// Gets the number of the frame the chains hold, which its first LED carries, 0 for black.
static uint32_t frameNumber() {
    const CRGB& first = lighting.chain(FIRST_CHAIN)[0];
    return uint32_t(first.r) << 16 | uint32_t(first.g) << 8 | first.b;
}

// Gets whether every LED behind the first holds the colors of a frame.
static bool holds(uint32_t frame) {
    uint32_t at = 0;
    for (uint8_t c = FIRST_CHAIN; c < Lighting::CHAINS; ++c) {
        const CRGB* chain = lighting.chain(c);
        for (uint16_t led = 0; led < lighting.leds(c); ++led) {
            for (uint8_t channel = 0; channel < 3; ++channel) {
                const uint32_t wanted = (frame * FRAME_STEP + at * BYTE_STEP) % MODULUS;
                if (at >= 3 && chain[led].raw[channel] != wanted) {
                    return false;
                }
                ++at;
            }
        }
    }
    return true;
}

static bool dark() {
    for (uint8_t c = FIRST_CHAIN; c < Lighting::CHAINS; ++c) {
        for (uint16_t led = 0; led < lighting.leds(c); ++led) {
            if (lighting.chain(c)[led] != CRGB(0, 0, 0)) {
                return false;
            }
        }
    }
    return true;
}

// Fails the test once the runner has sent the rest of its frames, whose bytes the image would
// otherwise read as commands.
static void failStream(const char* wanted) {
    uint32_t lastMs = millis();
    while (millis() - lastMs < DRAIN_MS) {
        if (Serial.read() >= 0) {
            lastMs = millis();
        }
    }
    test::fail(seen, wanted);
}

static void testUsb() {
    Lighting::Settings settings;
    for (uint8_t c = FIRST_CHAIN; c < Lighting::CHAINS; ++c) {
        settings.leds[c] = Lighting::MAX_CHAIN_LEDS;
    }
    lighting.configure(settings);
    if (!lighting.begin() || !commands.add(LiveLights::PREFIX, liveLights)) {
        test::fail("the lighting or the command input does not start", "both started");
        return;
    }
    test::frames(FRAMES);

    uint32_t firstUs = 0;
    uint32_t lastUs = nowUs();
    uint32_t frame = 0;
    while (frame < FRAMES) {
        pass();
        const uint32_t number = frameNumber();
        if (number == frame) {
            if (elapsedUs(lastUs, frame == 0 ? START_US : GAP_US)) {
                snprintf(seen, sizeof seen, "no frame after frame %lu", frame);
                failStream("every frame");
                return;
            }
            continue;
        }
        if (number != frame + 1 || !holds(number)) {
            snprintf(seen, sizeof seen, "frame %lu after frame %lu, its colors %s", number, frame,
                     holds(number) ? "whole" : "damaged");
            failStream("every frame whole and in order");
            return;
        }
        frame = number;
        lastUs = nowUs();
        firstUs = frame == 1 ? lastUs : firstUs;
    }
    const uint32_t spanUs = lastUs - firstUs;
    Serial.printf("%lu frames in %lu ms\n", FRAMES, spanUs / 1000);
    if (spanUs > (FRAMES - 1) * LiveLights::FRAME_US) {
        snprintf(seen, sizeof seen, "%lu us a frame", spanUs / (FRAMES - 1));
        test::fail(seen, "at most a frame period");
        return;
    }

    while (pass() && !elapsedUs(lastUs, LiveLights::SILENCE_US + END_SLACK_US)) {
    }
    const uint32_t silentUs = nowUs() - lastUs;
    if (liveLights.live() || silentUs + END_SLACK_US < LiveLights::SILENCE_US) {
        snprintf(seen, sizeof seen, "%s after %lu ms of silence",
                 liveLights.live() ? "still live" : "over", silentUs / 1000);
        test::fail(seen, "the end after SILENCE_US");
        return;
    }
    if (!dark()) {
        test::fail("a lit LED after the end", "every LED dark");
        return;
    }
    test::pass();
}

static const Test TESTS[] = {
    {"live-lights.usb", RunsOn::TEENSY, LIMIT_S, LIMIT_S, testUsb, nullptr},
};

extern const Program LIVE_LIGHTS = {TESTS, sizeof TESTS / sizeof TESTS[0]};
