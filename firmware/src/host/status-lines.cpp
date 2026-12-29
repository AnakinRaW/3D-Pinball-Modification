#include "host/status-lines.h"
#include "core/clock.h"
#include "host/device-tiles.h"
#include "logging/debug-log.h"
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

namespace {
constexpr char WATCH[] = "STATUS WATCH";
constexpr char STOP[] = "STATUS STOP";
constexpr char UNKNOWN[] = "STATUS FAIL unknown command\n";
constexpr uint32_t US_PER_MS = 1000;
constexpr int32_t PERCENT = 100;
constexpr int32_t DECIDEGREES = 3600;   // tenths of a degree to a turn
constexpr float HALF = 0.5F;            // rounds a percentage to the nearest
constexpr unsigned IR_CLEAR = 0;        // an IR channel's state in the line
constexpr unsigned IR_BALL = 1;
constexpr unsigned IR_FAILED = 2;

/// Divides and rounds toward minus infinity, so the turns count down past the sensor's zero.
int32_t floorDiv(int32_t a, int32_t b) {
    const int32_t q = a / b;
    return (a % b != 0 && (a < 0) != (b < 0)) ? q - 1 : q;
}

/// Appends a formatted value to a line.
///
/// @return  False where the line has no room for it.
bool add(char* out, size_t bytes, size_t& at, const char* format, ...) {
    va_list args;
    va_start(args, format);
    const int n = vsnprintf(out + at, bytes - at, format, args);
    va_end(args);
    if (n < 0 || size_t(n) >= bytes - at) {
        return false;
    }
    at = at + size_t(n);
    return true;
}
}   // namespace

size_t StatusLines::write(char* out, size_t bytes) const {
    size_t at = 0;
    bool fits = add(out, bytes, at, "STATUS");
    for (uint8_t t = 0; t < deviceTiles::COUNT; ++t) {
        fits = fits && add(out, bytes, at, "\ttile.%u=%u", unsigned(t),
                           unsigned(deviceTiles::light(host.failedDevices(), t)));
    }
    const int32_t steps = bench.rotary.position();
    const int32_t inTurn =
        steps - floorDiv(steps, MagneticRotaryDriver::STEPS) * MagneticRotaryDriver::STEPS;
    fits = fits && add(out, bytes, at, "\tangle=%ld\tturns=%ld",
                       long(inTurn * DECIDEGREES / MagneticRotaryDriver::STEPS),
                       long(floorDiv(steps, MagneticRotaryDriver::STEPS)));
    fits = fits && add(out, bytes, at, "\tbeam=%u", bench.beam.blocked() ? 1U : 0U);
    for (uint8_t c = 0; c < SolenoidDriver::SENSES; ++c) {
        fits = fits &&
               add(out, bytes, at, "\tball.%u=%u", unsigned(c), bench.coils.ballOn(c) ? 1U : 0U);
    }
    const IrSensing& ir = bench.ir.driver();
    uint8_t channels[IrSensing::CHANNELS] = {};
    const uint8_t read = ir.channels(channels);
    for (uint8_t place = 0; place < read; ++place) {
        const uint8_t c = channels[place];
        uint32_t heldMs = 0;
        const unsigned state = (ir.failed().parts & (1u << c)) != 0      ? IR_FAILED
                               : ir.getState(c, heldMs) == IrState::BALL ? IR_BALL
                                                                         : IR_CLEAR;
        fits = fits && add(out, bytes, at, "\tir.%u=%u", unsigned(c), state);
    }
    fits = fits && add(out, bytes, at, "\tarmed=%u", bench.coils.isArmed() ? 1U : 0U);
    for (uint8_t c = 0; c < SolenoidDriver::COILS; ++c) {
        fits = fits && add(out, bytes, at, "\tpulls.%u=%lu", unsigned(c),
                           static_cast<unsigned long>(bench.coils.pulls(c)));
    }
    const ServoDriver::Settings& servo = bench.servo.configured();
    fits = fits && add(out, bytes, at, "\tservo=%u\tservo_start=%u\tservo_end=%u\tservo_speed=%lu",
                       bench.servo.position() == ServoDriver::Position::END ? 1U : 0U,
                       unsigned(servo.startDeg), unsigned(servo.endDeg),
                       static_cast<unsigned long>(servo.speedDegS));
    // The shares run from 0 to 1, and a percentage keeps their digits without a float in the line.
    fits = fits && add(out, bytes, at, "\tplayfield=%ld\tambient=%ld",
                       long(bench.lamps.playfieldBrightness() * float(PERCENT) + HALF),
                       long(bench.lamps.ambientBrightness() * float(PERCENT) + HALF));
    fits = fits && add(out, bytes, at, "\ttoggle=%u", unsigned(bench.toggle.position()));
    fits = fits && add(out, bytes, at, "\tcontacts=%u",
                       unsigned(bench.contacts != nullptr ? bench.contacts->closed() : 0));
    fits =
        fits &&
        add(out, bytes, at, "\tclosures=%lu\tlast_closed=%u",
            static_cast<unsigned long>(bench.contacts != nullptr ? bench.contacts->closures() : 0),
            unsigned(bench.contacts != nullptr ? bench.contacts->lastClosed() : 0));
    fits =
        fits && add(out, bytes, at, "\tlost=%lu",
                    static_cast<unsigned long>(bench.logger != nullptr ? bench.logger->lost() : 0));
    fits = fits && add(out, bytes, at, "\ttesting=%u", host.testing() ? 1U : 0U);
    return fits ? at : 0;
}

void StatusLines::update() {
    if (!watching || !elapsedUs(sentUs, PERIOD_MS * US_PER_MS)) {
        return;
    }
    const size_t n = write(line, sizeof line - 1);
    if (n == 0) {
        DEBUG_LOG("status: the line does not fit %u bytes\n", unsigned(sizeof line));
        return;
    }
    line[n] = '\n';
    line[n + 1] = '\0';
    if (strcmp(line, sent) == 0) {
        return;
    }
    // A line without room in the port's buffer goes out in a later pass.
    if (bench.port.answer(reinterpret_cast<const uint8_t*>(line), n + 1, nullptr, 0)) {
        memcpy(sent, line, n + 2);
        sentUs = nowUs();
    }
}

void StatusLines::command(const char* text) {
    if (strcmp(text, WATCH) == 0) {
        watching = true;
        sent[0] = '\0';
        sentUs = nowUs() - PERIOD_MS * US_PER_MS;
        return;
    }
    if (strcmp(text, STOP) == 0) {
        watching = false;
        return;
    }
    DEBUG_LOG("status: unknown command %s\n", text);
    if (!bench.port.answer(reinterpret_cast<const uint8_t*>(UNKNOWN), sizeof UNKNOWN - 1, nullptr,
                           0)) {
        DEBUG_LOG("status: the port has no room for the refusal\n");
    }
}
