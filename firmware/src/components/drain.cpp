#include "drain.h"
#include "core/clock.h"
#include "logging/debug-log.h"

namespace {
constexpr uint32_t US_PER_MS = 1000;
}   // namespace

bool Drain::translate(const DriverEvent& in, PinballEvents& out) {
    out = {};
    if (in.type == DriverEventType::BALL_DRAINED) {
        events[0] = {in.time, EventType::BALL_DRAINED, 0, 0};
        out = {events, 1};
        return true;
    }
    if (in.type == DriverEventType::CONTACT_CLOSED) {
        // Every other contact belongs to a hit target.
        if (in.source != FRONT_SOURCE && in.source != BACK_SOURCE) {
            return false;
        }
        // Until the first update() has counted the store, a closure adds no ball.
        if (!counting) {
            return true;
        }
        const uint8_t now = stored();
        uint8_t made = 0;
        while (counted < now && made < MAX_EVENTS) {
            ++counted;
            events[made] = {in.time, EventType::BALL_STORED, 0, counted};
            ++made;
        }
        out = {events, made};
        return true;
    }
    if (in.type != DriverEventType::BALL_DETECTED && in.type != DriverEventType::BALL_RELEASED) {
        return false;
    }
    uint8_t channel = 0;
    // The beam's own readings reach the game as BALL_DRAINED from the break beam driver.
    if (ir.channelOf(IrSensor::DRAIN, channel) && in.source == channel) {
        return true;
    }
    if (!ir.channelOf(IrSensor::EXIT, channel) || in.source != channel) {
        return false;
    }
    // A ball on the exit's channel counts only while the separator lets one through.
    if (in.type != DriverEventType::BALL_DETECTED || phase != Phase::OPENING) {
        return true;
    }
    if (counted > 0) {
        --counted;
    }
    close(in.time);
    events[0] = {in.time, EventType::BALL_RELEASED, 0, stored()};
    out = {events, 1};
    return true;
}

bool Drain::update(uint32_t now, PinballEvents& out) {
    out = {};
    // The first pass of the main loop comes after the start, so the foils read the balls at rest.
    if (!counting) {
        counted = stored();
        counting = true;
    }
    const uint32_t travelUs = servo.travelMs() * US_PER_MS;
    if (phase == Phase::CLOSING && elapsedUs(sinceUs, travelUs)) {
        phase = Phase::IDLE;
    }
    if (phase == Phase::OPENING && elapsedUs(sinceUs, travelUs + ROLL_MS * US_PER_MS)) {
        close(now);
        events[0] = {now, EventType::RELEASE_FAILED, 0, 0};
        out = {events, 1};
        return true;
    }
    return false;
}

uint8_t Drain::stored() const {
    return uint8_t((ballAt(Place::FRONT) ? 1 : 0) + (ballAt(Place::BACK) ? 1 : 0));
}

bool Drain::ballAt(Place place) const {
    const uint8_t source = place == Place::FRONT ? FRONT_SOURCE : BACK_SOURCE;
    return ((uint32_t(contacts.closed()) >> source) & 1U) != 0;
}

bool Drain::release() {
    if (phase != Phase::IDLE || stored() == 0) {
        DEBUG_LOG("drain release refused: %s",
                  phase != Phase::IDLE ? "a release runs" : "the store is empty");
        return false;
    }
    servo.moveTo(ServoDriver::Position::END);
    phase = Phase::OPENING;
    sinceUs = nowUs();
    return true;
}

void Drain::close(uint32_t now) {
    servo.moveTo(ServoDriver::Position::START);
    phase = Phase::CLOSING;
    sinceUs = now;
}
