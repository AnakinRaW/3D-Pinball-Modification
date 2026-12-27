#include "fault-causes.h"
#include "drivers/ir-sensing.h"
#include "drivers/lighting.h"
#include "io/i2c-bus.h"
#include <stdio.h>

namespace {

// The error flags of an I²C transfer. RM LPI2C, MSR.
constexpr uint32_t NO_ANSWER = 1u << 10;   // NDF: the chip acknowledged no byte
constexpr uint32_t LOST_BUS = 1u << 11;    // ALF: another signal took the bus
constexpr uint32_t BROKE_OFF = 1u << 12;   // FEF: a transfer ran out of data
constexpr uint32_t HELD_LOW = 1u << 13;    // PLTF: a line stayed low

/// Writes the cause of a device on the I²C bus from its error flags.
///
/// @return  The length the whole cause takes, as snprintf() gives it.
int busCause(const char* chip, uint32_t code, char (&out)[FAULT_CAUSE_BYTES]) {
    if ((code & HELD_LOW) != 0) {
        return snprintf(out, sizeof out, "A bus line stays low");
    }
    if ((code & NO_ANSWER) != 0) {
        return snprintf(out, sizeof out, "No answer from the %s", chip);
    }
    if ((code & LOST_BUS) != 0) {
        return snprintf(out, sizeof out, "The bus is disturbed");
    }
    if ((code & BROKE_OFF) != 0) {
        return snprintf(out, sizeof out, "A read broke off");
    }
    if ((code & io::I2cBus::TIMED_OUT) != 0) {
        return snprintf(out, sizeof out, "A read never ended");
    }
    return snprintf(out, sizeof out, "No data from the %s", chip);
}

/// Gets the cause of the ball sensors from their error flags.
const char* irCause(uint32_t code) {
    if ((code & IrSensing::NO_BUILD_VALUES) != 0) {
        return "A sensor lacks build values";
    }
    if ((code & IrSensing::FAR_FROM_BUILD) != 0) {
        return "Sensor far from build values";
    }
    if ((code & IrSensing::NO_ROOM) != 0) {
        return "Clear and ball lie too close";
    }
    if ((code & IrSensing::DARK) != 0) {
        return "An emitter gives no light";
    }
    return "A sensor stopped working";
}

}   // namespace

bool faultCause(Device d, uint32_t code, char (&out)[FAULT_CAUSE_BYTES]) {
    const char* text = "It stopped working";
    switch (d) {
    case Device::ROTARY_SENSOR:
        return size_t(busCause("angle sensor", code, out)) < sizeof out;
    case Device::TOUCH:
        return size_t(busCause("touch chip", code, out)) < sizeof out;
    case Device::TOGGLE_SWITCH:
    case Device::CONTACTS:
        return size_t(busCause("expander", code, out)) < sizeof out;
    case Device::BREAK_BEAM:
        text = "The beam stays broken";
        break;
    case Device::SOLENOIDS:
        text = "A coil contact stays closed";
        break;
    case Device::HIT_TARGETS:
        text = "A target stays closed";
        break;
    case Device::IR_SENSING:
        text = irCause(code);
        break;
    case Device::SD_CARD:
        text = "The card cannot be read";
        break;
    case Device::SERVO:
        text = "Its pulse timer did not start";
        break;
    case Device::DISPLAY_MODULE:
        text = "No answer from the screen";
        break;
    case Device::AMPLIFIER:
        text = "No answer from the amplifier";
        break;
    case Device::LED_CHAINS:
        text = (code & Lighting::NO_ROOM) != 0 ? "Too little memory"
                                               : "The light output did not start";
        break;
    case Device::COUNT:
        break;
    }
    return size_t(snprintf(out, sizeof out, "%s", text)) < sizeof out;
}
