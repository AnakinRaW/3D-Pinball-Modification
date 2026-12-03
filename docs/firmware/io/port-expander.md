# Port expander

The port expander gives the drivers eight more input pins, E-1 to E-8. The MCP23008 that [`docs/parts/port-expander/design.md`](../../parts/port-expander/design.md) describes reads them on the [I²C bus](i2c-bus.md) `wireBus`. A driver attaches to the pins its hardware is wired to. The port expander calls the driver back whenever one of those pins changes its level. The driver decides what the change means.

## Reading the pins

When a pin changes, the MCP23008 pulls its interrupt line INT low. At that moment it also takes a snapshot of all eight pins. INT stays low until the Teensy has read the chip.

The interrupt handler notes the time and requests one read from the I²C bus. The read returns the snapshot and the pins as they are now. A pin that changed back before the read still shows its change in the snapshot. The port expander reports the changes in the snapshot first and then those after it, each with the time of the interrupt. After a restart, INT can already be low before the Teensy watches it. No fall then marks the change. The port expander also reads the chip at a fixed interval. That read finds such a change and stamps it with the time of the read.

The read takes 570 µs on the bus.

A read that fails leaves INT low, so no new edge comes. Every 100 ms the [driver tick](../driver-design.md#driver-intervaltimer) therefore requests a read as well.

## Set-up

The first `attach()` sets the expander up. It writes GPPU and GPINTEN, which switch on the pull-up and the interrupt on change at every pin. Every other setting keeps its power-on value. Every pin is then an input. A change at any pin pulls INT low.

The set-up then reads the chip once to learn every pin's starting level. Later changes are found against these levels. Last, the set-up arms the pin interrupt, which reacts when INT falls.

`attach()` works before the main loop only, so the set-up needs no lock. It returns false when the MCP23008 does not answer, when the driver tick has no slot left for the regular read, or when another driver holds one of the pins.

## Errors

The port expander does not report faults itself. It remembers when a read last worked. It also keeps the error code of the last read that failed. A driver that uses the expander's pins checks both in its `failed()`. When no read has worked for longer than the driver allows, the driver counts as failed and reports that error code.

## Existing libraries

The port expander works the MCP23008 through the I²C bus, because the MCP23008 libraries wait in `Wire` until each transfer has ended. Those libraries are [RobTillaart/MCP23008](https://github.com/RobTillaart/MCP23008) and the MCP23X08 class of [Adafruit's MCP23017 library](https://github.com/adafruit/Adafruit-MCP23017-Arduino-Library).

## Interface

[`firmware/src/io/port-expander.h`](../../../firmware/src/io/port-expander.h) holds the interface.
