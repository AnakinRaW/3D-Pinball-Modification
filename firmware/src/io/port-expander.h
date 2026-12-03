// Gives the drivers eight more input pins, E-1 to E-8, which an MCP23008 on an I²C bus reads. A
// driver attaches to the pins its hardware is wired to and is called back for every change of
// their levels, with the moment the change happened. The MCP23008 keeps a copy of its pins from
// the moment one changed, so even a contact that closes and opens again before the read reaches
// the driver. No caller ever waits for the bus.
//
// Design: docs/firmware/io/port-expander.md.
#pragma once
#include <Arduino.h>
#include "drivers/driver-base.h"
#include "io/i2c-bus.h"

namespace io {

/// The pins E-1 to E-8, which an MCP23008 reads on an I²C bus.
class PortExpander {
public:
    /// What a driver gets for every change on its pins, in the bus's interrupt.
    ///
    /// @p changed holds the driver's pins that changed, bit n for E-(n+1). @p levels holds every
    /// pin's level after the change, 1 for high. @p timeUs is nowUs() at the moment the change
    /// happened. The function has to be short and must never wait.
    using Change =
        teensy::inplace_function<void(uint8_t changed, uint8_t levels, uint32_t timeUs), 16>;

    static constexpr uint8_t PINS = 8;   // E-1 to E-8
    /// The period of the driver tick's read, which repeats a read that failed.
    static constexpr uint32_t POLL_US = 100000;   // port-expander model: t_poll

    /// Describes the MCP23008 on @p bus.
    ///
    /// @param bus     The I²C bus the MCP23008 sits on.
    /// @param ticker  The driver tick that the first attach() attaches the regular read to.
    PortExpander(I2cBus& bus, DriverTick& ticker);

    /// Calls @p fn for every change on the pins in @p mask, from the next read on.
    ///
    /// The first call sets the MCP23008 up. It switches on the pull-up and the interrupt on change
    /// at every pin and reads every pin's level once. Later changes are found against these
    /// levels. It then reads the pins whenever the MCP23008 signals a change, and every POLL_US.
    ///
    /// @param mask  The pins, bit n for E-(n+1).
    /// @param fn    Runs in the bus's interrupt for every change on those pins.
    /// @return      False when @p mask holds no pin or @p fn is empty, when an earlier attach()
    ///              holds a pin of @p mask, and when the set-up failed. The set-up fails when the
    ///              MCP23008 does not answer, when the driver tick refuses the regular read, or
    ///              when another PortExpander holds the interrupt pin. A failed set-up is not
    ///              tried again, so every later call returns false.
    /// @note        Before the main loop only. The set-up waits for three transfers on the bus.
    bool attach(uint8_t mask, Change fn);

    /// Gets every pin's level as the last working read found it, 1 for high.
    ///
    /// @return  0xFF before the set-up and after a failed set-up, every pin high as an open
    ///          contact leaves it.
    uint8_t levels() const { return pinLevels; }

    /// Gets nowUs() at the end of the last read that worked.
    ///
    /// @return  0 before the set-up and after a failed set-up.
    uint32_t lastReadUs() const { return readUs; }

    /// Gets the controller's error flags of the last read that failed.
    ///
    /// @return  0 while no read has failed.
    uint32_t errors() const { return lastErrors; }

private:
    struct Listener {
        uint8_t mask;   // the pins one driver holds
        Change fn;      // what it gets
    };

    /// Sets the MCP23008 up, reads every pin once, attaches the regular read to the driver tick
    /// and arms the interrupt on INT.
    ///
    /// @return  False when another PortExpander holds INT, the MCP23008 does not answer or the
    ///          driver tick refuses the read.
    bool setUp();

    /// Notes the moment INT fell and requests a read.
    ///
    /// @note  Runs in the pin interrupt.
    void fell();

    /// Hands the changes of one read to the drivers.
    ///
    /// @param errors  The controller's error flags, 0 when the read worked.
    /// @note          Runs in the bus's interrupt.
    void done(uint32_t errors);

    /// Takes the pins' levels at @p timeUs and calls every driver whose pins changed.
    ///
    /// @param levels  Every pin's level, 1 for high.
    /// @note          Runs in the bus's interrupt.
    void take(uint8_t levels, uint32_t timeUs);

    /// Hands the falling edge of INT to the PortExpander that holds the pin.
    ///
    /// @note  The pin interrupt calls it.
    static void onFall();

    /// DS20001919F, Table 1-2: INTF, followed by INTCAP and GPIO while IOCON keeps SEQOP at 0
    static constexpr uint8_t INTF = 0x07;
    static constexpr uint8_t READ_BYTES = 3;   // INTF, INTCAP and GPIO

    I2cBus& bus;
    DriverTick& ticker;
    uint8_t regs[READ_BYTES] = {};   // INTF, INTCAP and GPIO as the last read found them
    I2cTransfer writePullUps;        // GPPU set to every pin
    I2cTransfer writeInterrupts;     // GPINTEN set to every pin
    I2cTransfer read;                // INTF, INTCAP and GPIO
    Listener listeners[PINS] = {};   // one driver for each pin at most
    volatile uint8_t count = 0;      // the listeners attached
    uint8_t held = 0;                // the pins the listeners hold
    bool setUpTried = false;
    bool setUpOk = false;

    volatile uint32_t fellUs = 0;   // nowUs() when INT last fell
    volatile uint32_t falls = 0;    // the falls of INT the pin interrupt noted
    uint32_t fallsTaken = 0;        // the falls a working read has taken, moved by done()
    bool failing = false;           // the last read failed, moved by done()
    volatile uint8_t pinLevels = 0xFF;
    volatile uint32_t readUs = 0;
    volatile uint32_t lastErrors = 0;
};

}   // namespace io
