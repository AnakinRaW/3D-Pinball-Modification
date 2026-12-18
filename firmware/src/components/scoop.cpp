#include "scoop.h"

bool Scoop::translate(const DriverEvent& in, PinballEvents& out) {
    out = {};
    uint8_t channel = 0;
    if (!ir.channelOf(IrSensor::SCOOP, channel) || in.source != channel) {
        return false;
    }
    if (in.type == DriverEventType::BALL_DETECTED) {
        event = {in.time, EventType::BALL_IN_SCOOP, 0, 0};
    } else if (in.type == DriverEventType::BALL_RELEASED) {
        // The IR driver's payload is the milliseconds the ball stayed on the channel.
        event = {in.time, EventType::BALL_LEFT_SCOOP, 0, in.payload};
    } else {
        return false;
    }
    out = {&event, 1};
    return true;
}

bool Scoop::holding() const {
    uint8_t channel = 0;
    uint32_t ms = 0;
    return ir.channelOf(IrSensor::SCOOP, channel) && ir.getState(channel, ms) == IrState::BALL;
}

uint32_t Scoop::heldMs() const {
    uint8_t channel = 0;
    uint32_t ms = 0;
    if (!ir.channelOf(IrSensor::SCOOP, channel) || ir.getState(channel, ms) != IrState::BALL) {
        return 0;
    }
    return ms;
}
