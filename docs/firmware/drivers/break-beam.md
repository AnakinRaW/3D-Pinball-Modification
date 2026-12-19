# Break beam driver

The driver watches the break beam sensor at the ball drain and publishes an event for every ball that passes it.

## Ball Sensing

The beam sits on the IR board's channel whose entry in the machine config names the sensor `drain`, which the [IR driver](ir-sensing.md) reads. The IR driver hands every change of that channel's state to this driver from the converters' interrupt, and this driver publishes the event there. The drain's channel reports a ball after one reading past its threshold. This driver reports a break only when the beam had been clear for at least 10 ms before it, so the flicker at the beam's edge as a ball enters or leaves counts as one crossing.

Without an entry that names `drain` the driver does not begin, and no drained ball is seen.

## Driver events

| Field | Content |
|---|---|
| Type | `DriverEventType::BALL_DRAINED` |
| Source | The gate's index, always `0` in this build |
| Timestamp | `nowUs()` of the reading that broke the beam |
| Payload | None |

## Limitations

The break beam cannot tell apart two balls touching each other. This most likely counts as one event.

## Device faults

The beam counts as failed once it has stayed broken for 5 s, which no passing ball does. A broken cable, a receiver knocked out of line or a ball stuck in the gate cause it. A dead emitter leaves the channel at its dark value, which the IR driver's start-up calibration reports as a failed channel.

## Driver

[`firmware/src/drivers/break-beam.h`](../../../firmware/src/drivers/break-beam.h) holds the interface.
