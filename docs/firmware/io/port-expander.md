# Port expander

The port expander gives the drivers up to sixteen more input pins. Two MCP23008, which [`docs/parts/port-expander/design.md`](../../parts/port-expander/design.md) describes, sit on the [I²C bus](i2c-bus.md) `wireBus`. The first reads E-1 to E-8, the second E-9 to E-16. A build may leave out either chip, and the firmware runs each such build unchanged. A driver attaches to the pins its hardware is wired to. The port expander calls the driver back whenever one of those pins changes its level. The driver decides what the change means.

## Reading the pins

When a pin changes, its MCP23008 pulls the interrupt line INT low. At that moment the chip also takes a snapshot of its eight pins. INT stays low until the Teensy has read the chip. Both chips share INT and drive it open-drain, so the line is high only while neither chip pulls it low.

The interrupt handler notes the time and requests one read of each fitted chip from the I²C bus, since the fall does not tell which chip pulled INT low. The read returns the snapshot and the pins as they are now. A pin that changed back before the read still shows its change in the snapshot. The port expander reports the changes in the snapshot first and then those after it, each with the time of the interrupt. After a restart, INT can already be low before the Teensy watches it. No fall then marks the change. The port expander also reads the chip at a fixed interval. That read finds such a change and stamps it with the time of the read.

The read takes 570 µs on the bus.

A read that fails leaves INT low, so no new edge comes. Every 100 ms the [driver tick](../driver-design.md#driver-intervaltimer) therefore requests a read of each fitted chip as well.

The Teensy notices a change only when INT falls. When one chip pulls INT low while the other still holds it low, the line does not fall again. That change would then wait for the regular read. After reading both chips, the port expander therefore looks at INT. A line that is still low means a chip has a new change. The port expander then reads both chips again, at most twice per fall.

## Set-up

The first `attach()` sets the chips up. At each chip it first writes IOCON, which makes INT open-drain, so no chip drives INT high while the other pulls it low. It then writes GPPU and GPINTEN, which switch on the pull-up and the interrupt on change at every pin. Every other setting keeps its power-on value. Every pin is then an input. A change at any pin pulls INT low.

A chip that does not answer counts as not fitted. Its pins stay high as open contacts leave them. No transfer addresses it again. The set-up needs one chip that answers. A machine without any is no failure.

The set-up then reads each fitted chip once to learn every pin's starting level. Later changes are found against these levels. Last, the set-up switches on the pin's pull-up, which holds the open-drain INT high, and arms the pin interrupt, which reacts when INT falls.

`attach()` works before the main loop only, so the set-up needs no lock. It returns false when no MCP23008 answers, when the driver tick has no slot left for the regular read, or when another driver holds one of the pins.

## Errors

The port expander does not report faults itself. It remembers for each chip when a read last worked. It also keeps each chip's error code of the last read that failed. A driver that uses the expander's pins checks both in its `failed()`. When no read has worked for longer than the driver allows, the driver counts as failed and reports that error code. A driver whose pins lie on a chip that is not fitted reports no fault, since the machine lacks its part.

## Existing libraries

The port expander works the MCP23008 through the I²C bus, because the MCP23008 libraries wait in `Wire` until each transfer has ended. Those libraries are [RobTillaart/MCP23008](https://github.com/RobTillaart/MCP23008) and the MCP23X08 class of [Adafruit's MCP23017 library](https://github.com/adafruit/Adafruit-MCP23017-Arduino-Library).

## Interface

[`firmware/src/io/port-expander.h`](../../../firmware/src/io/port-expander.h) holds the interface.
