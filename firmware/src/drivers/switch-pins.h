// Names the port expander's pins that the machine's switches close: the toggle switch and the two
// flipper buttons. The machine config may move each of them to another pin, and every pin they
// leave free takes a contact that a ball closes.
#pragma once
#include <Arduino.h>
#include "io/port-expander.h"

/// The pins of the toggle switch and of the flipper buttons, each n for E-n, and 0 for a switch the
/// machine lacks.
struct SwitchPins {
    uint8_t toggle = 3;          // controls design: E-3
    uint8_t flipperLeft = 9;     // port-expander design: E-9
    uint8_t flipperRight = 10;   // port-expander design: E-10

    /// Gets the three pins as the port expander takes them, bit n for E-(n+1).
    constexpr uint16_t mask() const {
        return uint16_t(uint32_t(io::PortExpander::maskOf(toggle)) |
                        io::PortExpander::maskOf(flipperLeft) |
                        io::PortExpander::maskOf(flipperRight));
    }
};
