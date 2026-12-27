// Gives the drivers up to sixteen more input pins, which two MCP23008 chips on an I²C bus read: E-1
// to E-8 on the first chip and E-9 to E-16 on the second. A build may leave out either chip, and
// the pins of a missing chip stay high. A driver attaches to the pins its hardware is wired to and
// is called back for every change of their levels, with the moment the change happened. Each chip
// keeps a copy of its pins from the moment one changed, so even a contact that closes and opens
// again before the read reaches the driver.
// No caller ever waits for the bus.
//
// Design: docs/firmware/io/port-expander.md.
#pragma once
#include <Arduino.h>
#include "drivers/driver-base.h"
#include "io/i2c-bus.h"

namespace io {

/// The pins E-1 to E-16, which up to two MCP23008 read on an I²C bus.
class PortExpander {
public:
    /// What a driver gets for every change on its pins, in the bus's interrupt.
    ///
    /// @p changed holds the driver's pins that changed, bit n for E-(n+1). @p levels holds every
    /// pin's level after the change, 1 for high. @p timeUs is nowUs() at the moment the change
    /// happened. The function has to be short and must never wait.
    using Change =
        teensy::inplace_function<void(uint16_t changed, uint16_t levels, uint32_t timeUs), 16>;

    /// The chips: 0 reads E-1 to E-8 and 1 reads E-9 to E-16. One of them has to be fitted.
    static constexpr uint8_t CHIPS = 2;
    static constexpr uint8_t PINS = 16;   // E-1 to E-16
    /// The period of the driver tick's read, which repeats a read that failed.
    static constexpr uint32_t POLL_US = 100000;   // port-expander model: t_poll

    /// Gets the mask of pin E-@p number as attach() takes it, such as 0x0400 for 11.
    ///
    /// @return  0 for a number outside 1 to PINS.
    static constexpr uint16_t maskOf(uint8_t number) {
        return number >= 1 && number <= PINS ? uint16_t(1u << (number - 1u)) : uint16_t(0);
    }

    /// Describes the MCP23008 chips on @p bus.
    ///
    /// @param bus     The I²C bus the chips sit on.
    /// @param ticker  The driver tick that the first attach() attaches the regular read to.
    PortExpander(I2cBus& bus, DriverTick& ticker);

    /// Calls @p fn for every change on the pins in @p mask, from the next read on.
    ///
    /// The first call sets the chips up. It switches on the pull-up and the interrupt on change at
    /// every pin, lets both chips share INT and reads every pin's level once. Later changes are
    /// found against these levels. It then reads the pins whenever a chip signals a change, and
    /// every POLL_US. A chip that does not answer counts as not fitted. Its pins then stay high as
    /// open contacts leave them, and no transfer addresses it again.
    ///
    /// @param mask  The pins, bit n for E-(n+1). Pins of a chip that is not fitted are taken too.
    /// @param fn    Runs in the bus's interrupt for every change on those pins.
    /// @return      False when @p mask holds no pin or @p fn is empty, when an earlier attach()
    ///              holds a pin of @p mask, and when the set-up failed. The set-up fails when no
    ///              chip answers, when the driver tick refuses the regular read, or when another
    ///              PortExpander holds the interrupt pin. A failed set-up is not tried again, so
    ///              every later call returns false.
    /// @note        Before the main loop only. The set-up waits for up to eight transfers on the
    ///              bus.
    bool attach(uint16_t mask, Change fn);

    /// Gets every pin's level as the last working read of its chip found it, 1 for high.
    ///
    /// @return  0xFFFF before the set-up and after a failed set-up, every pin high as an open
    ///          contact leaves it. The pins of a chip that is not fitted stay high.
    uint16_t levels() const { return pinLevels; }

    /// Gets whether chip @p chip answered at the set-up.
    ///
    /// @return  False before the set-up, and for a chip past the last.
    bool fitted(uint8_t chip) const { return chip < CHIPS && chips[chip].fitted; }

    /// Gets whether every pin in @p mask lies on a chip that answered at the set-up.
    ///
    /// @param mask  The pins, bit n for E-(n+1).
    /// @return      False before the set-up and for an empty @p mask. A set-up that failed keeps
    ///              the chips it found, so a driver can tell a missing chip from another failure.
    bool fittedFor(uint16_t mask) const;

    /// Gets nowUs() at the end of the last read of chip @p chip that worked.
    ///
    /// @return  0 before the set-up, after a failed set-up and for a chip that is not fitted.
    uint32_t lastReadUs(uint8_t chip = 0) const { return chip < CHIPS ? chips[chip].readUs : 0; }

    /// Gets the controller's error flags of the last read of chip @p chip that failed.
    ///
    /// @return  0 while no read of the chip has failed. For a chip that is not fitted, the flags
    ///          of the set-up's write it left unanswered.
    uint32_t errors(uint8_t chip = 0) const { return chip < CHIPS ? chips[chip].lastErrors : 0; }

private:
    /// DS20001919F, Table 1-2: INTF, followed by INTCAP and GPIO while IOCON keeps SEQOP at 0
    static constexpr uint8_t INTF = 0x07;
    static constexpr uint8_t READ_BYTES = 3;   // INTF, INTCAP and GPIO
    static constexpr uint8_t CHIP_PINS = 8;    // the pins one MCP23008 reads

    struct Listener {
        uint16_t mask;   // the pins one driver holds
        Change fn;       // what it gets
    };

    /// One MCP23008 with its transfers.
    struct Chip {
        /// Describes the chip at @p address, whose reads end in @p owner's done().
        Chip(PortExpander& owner, uint8_t index, uint8_t address);

        uint8_t regs[READ_BYTES] = {};   // INTF, INTCAP and GPIO as the last read found them
        I2cTransfer writeConfig;         // IOCON with INT open-drain
        I2cTransfer writePullUps;        // GPPU set to every pin
        I2cTransfer writeInterrupts;     // GPINTEN set to every pin
        I2cTransfer read;                // INTF, INTCAP and GPIO
        bool fitted = false;             // the chip answered at the set-up
        uint32_t fallsTaken = 0;         // the falls a working read has taken, moved by done()
        bool failing = false;            // the last read failed, moved by done()
        volatile uint32_t readUs = 0;
        volatile uint32_t lastErrors = 0;
    };

    /// Sets every chip up, reads every pin once, attaches the regular read to the driver tick and
    /// arms the interrupt on INT.
    ///
    /// @return  False when another PortExpander holds INT, no chip answers or the driver tick
    ///          refuses the read.
    bool setUp();

    /// Writes IOCON, GPPU and GPINTEN of @p chip, and stops at the first write that fails.
    ///
    /// @return  The controller's error flags of the write that failed, 0 when all worked.
    uint32_t configure(Chip& chip);

    /// Requests a read of every fitted chip and notes the reads as pending.
    ///
    /// @note  Any interrupt may call it.
    void requestReads();

    /// Notes the moment INT fell and requests a read of every fitted chip.
    ///
    /// @note  Runs in the pin interrupt.
    void fell();

    /// Hands the changes of one read of chip @p index to the drivers.
    ///
    /// @param errors  The controller's error flags, 0 when the read worked.
    /// @note          Runs in the bus's interrupt.
    void done(uint8_t index, uint32_t errors);

    /// Takes the levels of chip @p index's pins at @p timeUs and calls every driver whose pins
    /// changed.
    ///
    /// @param levels  The chip's pins, 1 for high.
    /// @note          Runs in the bus's interrupt.
    void take(uint8_t index, uint8_t levels, uint32_t timeUs);

    /// Hands the falling edge of INT to the PortExpander that holds the pin.
    ///
    /// @note  The pin interrupt calls it.
    static void onFall();

    I2cBus& bus;
    DriverTick& ticker;
    Chip chips[CHIPS];
    Listener listeners[PINS] = {};   // one driver for each pin at most
    volatile uint8_t count = 0;      // the listeners attached
    uint16_t held = 0;               // the pins the listeners hold
    bool setUpTried = false;
    bool setUpOk = false;
    bool armed = false;   // the set-up has armed the interrupt on INT

    volatile uint32_t fellUs = 0;   // nowUs() when INT last fell
    volatile uint32_t falls = 0;    // the falls of INT the pin interrupt noted
    volatile uint8_t pending = 0;   // the chips whose requested read has not ended, bit n for n
    volatile uint8_t rereads = 0;   // the rounds of reads since the last fall that found INT low
    volatile uint16_t pinLevels = 0xFFFF;
};

}   // namespace io
