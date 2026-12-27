# Port expander

The port expanders give the Teensy more inputs. Two MCP23008 read them and signal the Teensy on an interrupt line when one changes. The Teensy then reads the inputs over I²C.

## Circuit

U1, R5, R6, R7 and C1 sit on the port expander board, which a cable joins to the [Teensy motherboard](../motherboard/design.md). U2 and C2 sit on the second port expander board, which a second cable joins to the motherboard.

![Port expander schematic](port-expander-schematic.svg)

![Second port expander schematic](port-expander2-schematic.svg)

### Signal

U1 is an MCP23008-E/P in a DIP-18 package. It sits on `Wire2`, the Teensy's third I²C port. SDA is on pin [25](../../pin-assignment.md "SDA on Wire2") and SCL on pin [24](../../pin-assignment.md "SCL on Wire2"). The [magnetic rotary sensor](../magnetic-rotary/design.md) shares the bus. U1's address pins A0, A1 and A2 sit at GND, which gives it the address 0x20. The rotary sensor answers at 0x36.

U1 and the Teensy only pull SDA and SCL low. R5 and R6 pull the lines back up to the 3V3 rail.

INT goes to pin [27](../../pin-assignment.md "Interrupt from the port expander"). U1 pulls INT low when an input changes. RESET sits at VDD.

U1's inputs GP0 to GP7 are the pins E-1 to E-8. Each takes a contact that closes to GND, such as a hit target, a foil of the ball store or the [toggle switch](../controls/design.md#toggle-switch) on E-3. U1's internal pull-up of 100 kΩ holds an open input high. The firmware switches the pull-up on at every input, so an input without a target stays high as well. E-8 is free and comes out on a header beside a GND pin.

U2 is a second MCP23008-E/P on the same bus. Its A0 sits at VDD and its A1 and A2 at GND, which gives it the address 0x21. U2 shares INT with U1. The firmware sets both chips to pull INT low only, as an open drain. R7 and the Teensy's internal pull-up pull INT back up to the 3V3 rail. Without the first port expander board, the Teensy's internal pull-up alone holds INT high.

U2's inputs GP0 and GP1 are the pins E-9 and E-10. They take the left and the right flipper button, each a microswitch that closes to GND. GP2 to GP7 are the pins E-11 to E-16. They come out on a header, each beside a GND pin. Their internal pull-ups hold them high. E-11 takes a hit target for tests on the bench, and E-12 to E-16 are free. The [contact driver](../../firmware/drivers/contacts.md) watches every pin that takes a contact, so a hit target on a free pin needs only an entry in the machine config. The machine config also names the pins of the toggle switch and of the flipper buttons, so each of them can move to another pin or be left out. E-1 and E-2 keep the ball store's foils, which share one plug with their ground.

### Supply

VDD comes from the Teensy's 3V3. C1 and C2 are 100 nF ceramics. Each decouples the VDD of its chip and sits within 10 mm of it.

## Firmware

When INT goes low, the firmware reads the inputs over `Wire2`. The read clears INT. [`docs/firmware/io/port-expander.md`](../../firmware/io/port-expander.md) describes how the firmware reads the pins.

## Part list

| Qty | Part | Where |
|---|---|---|
| 2 | Microchip MCP23008-E/P, PDIP-18 | U1, U2 |
| 2 | 100 nF ceramic | C1 at U1's VDD, C2 at U2's VDD |
| 2 | 4.7 kΩ | R5 and R6, from SDA and SCL to 3V3 |
| 1 | 4.7 kΩ | R7, from INT to 3V3 |

## Appendix: derivations

[`figures.py`](../../../model/parts/port-expander/figures.py) computes the figures below.

### Bus

```
BUS       the rotary module's pull-up              4.7 kΩ
          R5 and R6 on the expander board          4.7 kΩ
          the two in parallel                    = 2.35 kΩ
          the rotary sensor's side, each line      39 pF
          each line, for U1, its board, the
          motherboard and
          J-PE-TEENSY's cable, assumed             100 pF
          each line, for U2, its board and
          J-PE2-TEENSY's cable, assumed            100 pF
          each bus line in all                   = 239 pF
          what U1 allows on SDA                    400 pF
          a rising edge between the low and the
          high input level                       = 476 ns
          the same with R5 and R6 alone, on the
          boards' load alone                    = 797 ns
          what Standard-mode allows                1000 ns
          the Teensy's own pull-up                 22 kΩ
          every pull-up in parallel              = 2.12 kΩ
          the Teensy's 3.3 V at most               3.333 V
          what a device sinks to hold a line
          low, at most                           = 1.57 mA
          what an I²C output has to sink           3 mA
```

### Read

```
READ      the bus clock                            100 kHz
          one byte on the bus                      9 bits
          the bytes of one read, the address,
          INTF's address, the address again,
          INTF, INTCAP and GPIO                    6 bytes
          one read, with its START, repeated
          START and STOP                         = 570 µs
          a read of the rotary sensor, which it
          may wait for                             290 µs
          the read the driver tick requests,
          every                                    100 ms
          the share of the bus that takes        = 0.57 %
```

### Supply

```
SUPPLY    U1's supply range in Standard-mode,
          from                                     1.8 V
          up to                                    5.5 V
          U1's and U2's current, each, at most     1 mA
          an input's pull-up into a closed
          contact, at most                         115 µA
          the eight inputs                       = 0.92 mA
          R5 and R6 while both lines are low     = 1.42 mA
          R7 between INT and 3V3                   4.7 kΩ
          INT's current into a chip holding it
          low, with the Teensy's own pull-up     = 0.87 mA
          what INT's low level is given at         1.6 mA
          U1, R5, R6, R7 and the Teensy's
          pull-up on the Teensy's 3V3            = 4.20 mA
          the pull-ups of the two flipper
          buttons' inputs on U2                  = 0.23 mA
          U2 and its two inputs on the Teensy's
          3V3                                    = 1.3 mA
```

## Sources

- [`datasheets/MCP23008-MCP23S08-Microchip.pdf`](../../datasheets/MCP23008-MCP23S08-Microchip.pdf), DS20001919F: the pins, the address, the reset, the interrupt output, the internal pull-ups, the supply range and current, and the load SDA allows
- [`datasheets/UM10204-NXP.pdf`](../../datasheets/UM10204-NXP.pdf): the I²C specification, Rev. 7.0, with the current an output has to sink in Table 10
- [`magnetic-rotary/design.md`](../magnetic-rotary/design.md#bus): the rotary module's pull-up, its cable and the Standard-mode rise time
- [`research/teensy-4.1.md`](../../research/teensy-4.1.md): the Teensy's internal pull-up and the 3.3 V rail
