# Magnetic rotary sensor driver

The driver reports how far the sea lion rod turns. It reads the AS5600 that [`docs/parts/magnetic-rotary/design.md`](../../parts/magnetic-rotary/design.md) describes, publishes every movement, and leaves the degrees to the [rotating sea lion component](../components/rotating-sea-lion.md).

## Driver events

| Field | Content |
|---|---|
| Type | `DriverEventType::ROTOR_MOVED` while the rod turns, `DriverEventType::ROTOR_STOPPED` once it stands still |
| Source | The sensor, always `0` in this build |
| Timestamp | `nowUs()` at the end of the read that saw the movement, or the standstill |
| Payload | The position in steps since `begin()`, rising in the direction the module's DIR switch counts up. It is a `uint32_t` that wraps, so a receiver compares two positions as `(int32_t)(a - b)`. A turn has 4096 steps |

The driver publishes the position once it lies 1.1° (12 steps) from the one it last published. A resting sea lion that rocks within the rod's play gives these events too. The rod moves sideways as well as turning, and the magnet's field shifting across the sensor reads as a turn of 20° and more. The [rotating sea lion component](../components/rotating-sea-lion.md) tells rocking from a shot by where the sea lion comes to rest. If the queue is full, the driver sends the event after the next read instead, with the position it has by then. No movement goes missing, because every event carries the whole position and not only the steps since the previous event.

After a movement, the driver publishes `ROTOR_STOPPED` once the position has stayed within those 1.1° for 4 ticks, which take 20 ms. The band is that narrow so that a sea lion coasting out of a spin is not taken for resting. The event carries the position the rod came to rest at.

`position()` gives the same count whenever the game wants it.

## Reading the sensor

The Teensy talks to the AS5600 over I²C at 100 kHz. The sensor gives the angle as a number from 0 to 4095 for one turn. After a full turn it starts again at 0. After each read the driver computes the difference to the last reading modulo 4096. This difference is the angle the rod turned between the two readings.

The driver adds each step to the sum of all previous steps. The rotating sea lion component therefore keeps the right position even when a full queue holds an event back. A component that added up raw angles itself would miscount a whole turn in that case.

The processor never waits for the sensor. Each 5 ms [driver tick](../driver-design.md#driver-intervaltimer) requests a read from the [I²C bus](../io/i2c-bus.md). A read occupies the bus for 290 µs. When it has ended, the bus calls the driver back with the two bytes. The driver then computes the step.

## Start-up

`begin()` reads the AS5600's STATUS and AGC registers once through the bus. STATUS says whether a magnet was detected and whether it is too weak or too strong. AGC gives the gain the AS5600 set for the field. `magnet()` reports both, so every start shows whether the magnet is in range. While `watchMagnet()` is on, the driver reads STATUS and AGC again between two angle reads and then writes the pointer back to RAW ANGLE, so the operator test shows the magnet's state while the rod turns. Whether the driver counts the rod's turns still follows the magnet `begin()` found.

`begin()` then reads the first angle and attaches the sensor's read to the driver tick.

`begin()` returns false when the AS5600 does not answer, or when the event queue or the driver tick has no room left. A missing magnet leaves the driver running and silent, and `magnet()` says why.

## Device faults

A read that ends with an error is dropped. The next tick requests a new one.

The sensor counts as failed once no angle has arrived for 1 s. A sensor that does not answer at `begin()` counts as failed at once and stays failed until the next start. The device monitor's first check therefore reports it. Error cases are a sensor that does not answer, a line held low or a lost bus. The error code [`failed()`](../error-handling.md#device-faults) returns is the controller's error flags of the last failed read.

## Existing libraries

The driver reads the AS5600 through the I²C bus, since the AS5600 libraries [RobTillaart/AS5600](https://github.com/RobTillaart/AS5600) and [Seeed_Arduino_AS5600](https://github.com/Seeed-Studio/Seeed_Arduino_AS5600) wait in `Wire` until each read has ended. At 100 kHz a read costs 490 µs of waiting, 9.8 % of the processor's time at one read every 5 ms. Seeed's library also waits without a time limit, so a sensor that does not answer stops the whole firmware.

## Driver

[`firmware/src/drivers/magnetic-rotary.h`](../../../firmware/src/drivers/magnetic-rotary.h) holds the interface.
