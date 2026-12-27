# Magnetic rotary sensor

The magnetic rotary sensor measures how far a magnet turns. The sensor is the Seeed Grove AS5600 module 101020692. It faces a magnet on the end of the sea lion's rod and hands the rod's angle to the Teensy over I²C.

It detects the rotation of the sea lion on the rotating assembly in the middle of the playfield.

## Requirements

- The firmware reports that the sea lion moved, by how much and in which direction.
- The sea lion assembly keeps rotating as it does in the stock machine.

## Grove AS5600 rotary sensor

The Grove AS5600 is a small board from Seeed that carries the AS5600. The AS5600 is a chip that measures the angle of a magnet turning in front of it. The Teensy reads the angle over I²C at the AS5600's full resolution of 12 bits. That resolution divides a turn into 4096 steps. The module's direction switch stands on CCW. The count then rises with a clockwise turn seen from above.

## Magnet and mount

A disc magnet of 6 mm by 2.5 mm, grade N35 and magnetized across its diameter, is mounted to the end of the sea lion rod, centered on the rod's axis.

The AS5600 faces the magnet at a gap of 0 to 1.9 mm. The datasheet allows the axis 0.25 mm from the center of the package for a magnet of that size. The AS5600 raises its gain for a weak field and lowers it for a strong one, and reports the setting as AGC. Every gap at which the AS5600 reports the magnet as neither too weak nor too strong works, so the mount needs no adjustment. The datasheet's advice to center the gain buys reserve against temperature and an aging magnet, which a rod indoors does not need. The driver reads the magnet's state at start-up.

![Magnetic rotary sensor assembly](magnetic-rotary-assembly.svg)

[`magnet-model`](magnet-model/index.html) is an interactive, static webpage. It computes the gap range and the angle error an off-center axis causes for a magnet of any diameter, height and grade. It also draws the side view.

## Circuit

![Magnetic rotary sensor schematic](magnetic-rotary-schematic.svg)

### Signal

The module sits on `Wire2`, the Teensy's third I²C port. SDA is on pin [25](../../pin-assignment.md "SDA on Wire2") and SCL on pin [24](../../pin-assignment.md "SCL on Wire2"). The [port expander](../port-expander/design.md) shares the bus.

The bus runs at 100 kHz, the Standard-mode rate `Wire2` starts with.

### Supply

VCC comes from the Teensy's 3V3.

## Firmware

The driver reads the rod's angle every 5 ms without waiting on the bus. It reports the rod's position counted from where the rod stood at start-up. 4096 steps are 360°. The driver publishes a new position to the event queue each time it differs from the last reported one by 1.1° (12 steps). Once the rod has not moved that far for 20 ms, the driver publishes one event saying the rod stands still. Rocking within the rod's play moves the reading by 20° and more, since the rod moves sideways as well and the magnet's field shifts across the sensor. The sea lion still comes to rest within 10.2° of where it rested before, measured by hand at the bench, so a shot is told from rocking by where the sea lion comes to rest. [`docs/firmware/drivers/magnetic-rotary.md`](../../firmware/drivers/magnetic-rotary.md) describes the driver.

The [rotating sea lion component](../../firmware/components/rotating-sea-lion.md) builds on the driver and provides the higher-level functions a game queries.

## Part list

| Qty | Part | Where |
|---|---|---|
| 1 | Seeed Grove AS5600 module, 101020692 | facing the rod's end |
| 1 | disc magnet, 6 x 2.5 mm, N35, diametrically magnetized | in the cap on the rod's end |

## Appendix: derivations

[`figures.py`](../../../model/parts/magnetic-rotary/figures.py) computes the figures below.

### Bus

```
BUS       the module's pull-up, R4 and R5          4.7 kΩ
          the cable to the module, at most         20 cm
          each of its lines to its neighbors       42.98 pF/m
          an I²C pin, at most, one at each end
          of the line                              10 pF
          the module's traces and connector,
          assumed                                  10 pF
          each bus line                          = 39 pF
          the AS5600's low input level, of VDD   = 0.3
          and its high input level, of VDD       = 0.7
          a rising edge between the two, with
          the module's pull-up                   = 154 ns
          what Standard-mode allows                1000 ns
```

### Read

```
READ      the bus clock                            100 kHz
          one byte on the bus                      9 bits
          one read, the address and two bytes
          with START and STOP                    = 290 µs
          the tick that requests it                5 ms
          the share of the bus that takes        = 5.8 %
          a read of the port expander, which a
          read may wait for                        570 µs
          a turn in                                4096 steps
          the fastest the rod may turn, half a
          turn between two reads                 = 89 Hz
```

### Supply

```
SUPPLY    the Teensy's rail                        3.3 V
          the AS5600 in its 3.3 V mode, from       3.0 V
          up to                                    3.6 V
          its current, always on                   6.5 mA
```

## Sources

- [`datasheets/AS5600-ams.pdf`](../../datasheets/AS5600-ams.pdf): the supply modes and current, the input levels, the resolution, the magnet's displacement, and the pull-up it leaves to UM10204
- [`datasheets/Grove-AS5600-Seeed-schematic.pdf`](../../datasheets/Grove-AS5600-Seeed-schematic.pdf): the module's regulator, pull-ups, test points and DIR switch
- [Seeed wiki, Grove AS5600](https://wiki.seeedstudio.com/Grove-12-bit-Magnetic-Rotary-Position-Sensor-AS5600/): the module's supply voltage
- [`datasheets/UM10204-NXP.pdf`](../../datasheets/UM10204-NXP.pdf): the I²C specification, Rev. 7.0, with the Standard-mode rise time and the capacitance of an I/O pin in Table 10
- [3M TS-0342-E](https://www.farnell.com/datasheets/655678.pdf): the capacitance of a 26 AWG line to its neighbors
- [`research/teensy-4.1.md`](../../research/teensy-4.1.md): the pins are not 5 V tolerant
- [`pin-assignment.md`](../../pin-assignment.md): `Wire2`
- [PJRC, `WireIMXRT.cpp`](https://github.com/PaulStoffregen/Wire/blob/master/WireIMXRT.cpp): the 100 kHz start
