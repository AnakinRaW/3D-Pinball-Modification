#include "host/live-lights.h"
#include "core/clock.h"
#include "logging/debug-log.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace {
constexpr char LIVE[] = "LIGHTS LIVE";
constexpr char STOP[] = "LIGHTS STOP";
constexpr char FRAME[] = "LIGHTS FRAME ";
constexpr size_t LED_BYTES = 3;   // red, green and blue
constexpr int DECIMAL = 10;
}   // namespace

LiveLights::LiveLights(Lighting& lighting, io::CommandPort& port, const char* (*taken)())
    : lighting(lighting), port(port), taken(taken) {}

size_t LiveLights::frameBytes() const {
    size_t leds = 0;
    for (uint8_t c = 0; c < Lighting::CHAINS; ++c) {
        leds += lighting.leds(c);
    }
    return leds * LED_BYTES;
}

void LiveLights::say(const char* word, const char* text) {
    const int n = snprintf(answer, sizeof answer, "%s%s %s\n", PREFIX, word, text);
    if (n < 0 || size_t(n) >= sizeof answer) {
        DEBUG_LOG("live lights: the answer %s does not fit\n", word);
        return;
    }
    answerBytes = size_t(n);
    send();
}

void LiveLights::send() {
    if (answerBytes != 0 &&
        port.answer(reinterpret_cast<const uint8_t*>(answer), answerBytes, nullptr, 0)) {
        answerBytes = 0;
    }
}

void LiveLights::expect(const char* size) {
    char* end = nullptr;
    const unsigned long bytes = strtoul(size, &end, DECIMAL);
    if (end == size || *end != '\0' || bytes == 0 || bytes > FRAME_BYTES) {
        DEBUG_LOG("live lights: no frame of %s bytes\n", size);
        say("FAIL", "no such frame");
        return;
    }
    // A frame of the wrong size arrives all the same, and its bytes would read as lines.
    fits = bytes == frameBytes();
    wanted = bytes;
    arrived = 0;
    if (!fits && on) {
        DEBUG_LOG("live lights: a frame of %lu bytes, the chains take %u\n", bytes,
                  unsigned(frameBytes()));
        say("FAIL", "the frame does not fit the chains");
    }
}

void LiveLights::command(const char* line) {
    if (strncmp(line, FRAME, sizeof FRAME - 1) == 0) {
        expect(line + sizeof FRAME - 1);
        return;
    }
    if (strcmp(line, STOP) == 0) {
        leave();
        return;
    }
    if (strcmp(line, LIVE) != 0) {
        DEBUG_LOG("live lights: unknown command %s\n", line);
        say("FAIL", "unknown command");
        return;
    }
    const char* why = taken();
    if (why == nullptr && frameBytes() == 0) {
        why = "the machine has no LEDs";
    }
    if (why != nullptr) {
        DEBUG_LOG("live lights: refused, %s\n", why);
        say("FAIL", why);
        return;
    }
    on = true;
    frameUs = nowUs();
    char leds[ANSWER_BYTES];
    size_t at = size_t(
        snprintf(leds, sizeof leds, "%lu", static_cast<unsigned long>(lighting.profile().capMa)));
    for (uint8_t c = 0; c < Lighting::CHAINS && at < sizeof leds; ++c) {
        at += size_t(snprintf(leds + at, sizeof leds - at, " %u", unsigned(lighting.leds(c))));
    }
    say("READY", leds);
}

void LiveLights::takeBytes(const uint8_t* bytes, size_t n) {
    memcpy(frame + arrived, bytes, n);
    arrived += n;
    wanted -= n;
    if (wanted == 0 && fits && on) {
        place();
    }
}

void LiveLights::place() {
    const uint8_t* from = frame;
    for (uint8_t c = 0; c < Lighting::CHAINS; ++c) {
        CRGB* chain = lighting.chain(c);
        for (uint16_t led = 0; led < lighting.leds(c); ++led) {
            chain[led] = CRGB(from[0], from[1], from[2]);
            from += LED_BYTES;
        }
    }
    frameUs = nowUs();
}

void LiveLights::leave() {
    if (!on) {
        return;
    }
    on = false;
    // The lamps write only the LEDs they light, so any other LED would keep the last frame.
    for (uint8_t c = 0; c < Lighting::CHAINS; ++c) {
        CRGB* chain = lighting.chain(c);
        for (uint16_t led = 0; led < lighting.leds(c); ++led) {
            chain[led] = CRGB(0, 0, 0);
        }
    }
}

bool LiveLights::update(uint32_t now) {
    send();
    if (!on) {
        return false;
    }
    const char* why = taken();
    if (why == nullptr && elapsedUs(frameUs, SILENCE_US)) {
        why = "no frame came";
    }
    if (why != nullptr) {
        leave();
        say("END", why);
        return false;
    }
    // The driver raises the LEDs' current over a few frames, so a frame goes out again until the
    // next one comes.
    if (now - shownUs >= FRAME_US) {
        shownUs = now;
        lighting.show();
    }
    return true;
}
