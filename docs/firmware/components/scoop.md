# Scoop component

The scoop component gives a game access to the scoop. It combines the unsensed coil of the [solenoid driver](../drivers/solenoid.md), one IR channel of the [IR ball sensing driver](../drivers/ir-sensing.md) and the scoop lamp of the [lamps component](lamps.md). The host hands the events of these parts to this component alone, as [`game-abstraction.md`](../game-abstraction.md#playfield-components) describes.

## Requirements

The game wants to ...
- know when a ball enters the scoop.
- know how long a ball has been in the scoop.
- know when a ball leaves the scoop, and how long it stayed.
- fire the scoop's coil.
- control the scoop lamp.

## Ball in the scoop

The IR channel whose entry in `ir.channels` names the sensor `scoop` sees a ball resting in the scoop and reports it while it rests there. Without such an entry the component sees no ball.

![Scoop with a resting ball and with its coil fired](scoop.svg)

`holding()` tells whether a ball rests in the scoop. `heldMs()` gives how long it has rested there. Both read the channel's current state, so they are right even for a ball that lies in the scoop at power-up.

## Eject

`fire()` pulls the scoop's coil once. The coil's armature throws the ball out of the scoop. Gravity returns the armature. `fire()` pulls the coil whether a ball rests in the scoop or not, so a game can also fire it for show. It returns false while the coil is still on or cooling down, as the [solenoid driver](../drivers/solenoid.md#solenoid-protection) sets out.

A ball that leaves the scoop raises `BALL_LEFT_SCOOP`. A ball still resting after a pull has not been thrown out. A game that wants it out fires again.

## Scoop lamp

`lamp(layer)` gives the game the scoop lamp, as the [lamps component](lamps.md#overlapping-effects) hands out every lamp.

## Pinball events

| Event | When | Payload |
|---|---|---|
| `BALL_IN_SCOOP` | the IR channel reports a ball arriving | none |
| `BALL_LEFT_SCOOP` | the IR channel reports the ball gone | how long it stayed, in milliseconds |

## Interface

The interface stands in [`scoop.h`](../../../firmware/src/components/scoop.h).
