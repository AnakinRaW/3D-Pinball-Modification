#include "break-beam.h"
#include "core/clock.h"
#include "drivers/ir-sensing.h"
#include "logging/debug-log.h"
#include "logging/debug-trace.h"
#include "logging/logger.h"
#include <Arduino.h>

/// The driver that has begun and holds the IR driver's listener, nullptr before.
static BreakBeamDriver* holder = nullptr;

FLASHMEM bool BreakBeamDriver::begin() {
    if (begun) {
        return begunOk;
    }
    begun = true;
    if (holder != nullptr) {
        logWarning("break-beam", "another break beam driver holds the drain's channel");
        return false;
    }
    uint8_t channel = 0;
    if (!ir.channelOf(IrSensor::DRAIN, channel)) {
        logWarning("break-beam", "no entry of ir.channels names the drain");
        return false;
    }
    if (!queue.attach(storage, QUEUE_DEPTH, out)) {
        logWarning("break-beam", "the event queue takes no further queue");
        return false;
    }
    // A beam clear at the start counts as clear long enough, and a beam broken at the start
    // counts toward a fault from now on.
    uint32_t heldMs = 0;
    const uint32_t now = nowUs();
    clearedUs = now - DEAD_US;
    brokenUs = now;
    broken = ir.getState(channel, heldMs) == IrState::BALL;
    beamChannel = channel;
    // The listener may run as soon as listen() returns, so the driver counts as begun before.
    begunOk = true;
    if (!ir.listen(channel, onIr, this)) {
        logWarning("break-beam", "the IR driver does not report channel %u", channel);
        begunOk = false;
        return false;
    }
    holder = this;
    logInfo("break-beam", "the beam sits on IR channel %u", channel);
    return true;
}

bool BreakBeamDriver::blocked() const {
    uint32_t heldMs = 0;
    return begunOk && ir.getState(beamChannel, heldMs) == IrState::BALL;
}

bool BreakBeamDriver::irChannel(uint8_t& channel) const {
    if (!begunOk) {
        return false;
    }
    channel = beamChannel;
    return true;
}

bool BreakBeamDriver::pull(InputPull pull) {
    if (!begunOk) {
        DEBUG_LOG("break-beam: no pull on a driver that has not begun\n");
        return false;
    }
    return ir.fake(beamChannel, pull == InputPull::UP     ? IrFake::BALL
                                : pull == InputPull::DOWN ? IrFake::CLEAR
                                                          : IrFake::OFF);
}

Fault BreakBeamDriver::failed() const {
    if (!blocked() || !elapsedMs(brokenUs, FAIL_MS)) {
        return {};
    }
    return {1, 0};
}

void BreakBeamDriver::onIr(void* self, bool ball, uint32_t nowUs) {
    static_cast<BreakBeamDriver*>(self)->take(ball, nowUs);
}

void BreakBeamDriver::take(bool isBroken, uint32_t now) {
    if (!isBroken) {
        clearedUs = now;
        broken = false;
        return;
    }
    // A break given twice belongs to the same crossing.
    if (broken) {
        return;
    }
    broken = true;
    brokenUs = now;
    if (!elapsedUs(clearedUs, DEAD_US)) {
        // The time the beam stayed clear shows on the bench how close a flicker comes to DEAD_US.
        DEBUG_TRACE("beam flicker", int32_t(now - clearedUs), 0);
        return;
    }
    DEBUG_TRACE("beam drained", 0, 0);
    out->publish<DriverEventType::BALL_DRAINED>(now, GATE, NoPayload{});
}
