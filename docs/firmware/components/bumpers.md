# Bumpers component

The bumpers component tells the game which of the three top bumpers a ball fired, and it holds the four lamps of the bumper section. A bumper fires by itself: its contact pulls its coil through the [solenoid driver](../drivers/solenoid.md#sensing-and-firing), and the driver reports each pull as `SOLENOID_HIT`. The host hands those events to this component alone, as [`game-abstraction.md`](../game-abstraction.md#playfield-components) describes.

## Requirements

The game wants to ...
- know each hit of a bumper and which bumper it was
- count the hits of each bumper over a game
- light the lamps of the bumper section, one at a time or all four together

## Pinball event

| Event | When | Source |
|---|---|---|
| `BUMPER_HIT` | The driver reports a pull of a sensed solenoid | The bumper, 1 to 3 as the [playfield drawing](../../../assets/playfield/playfield.svg) numbers them. The sensed solenoids 0 to 2 are the bumpers 1 to 3, as the [solenoid design](../../parts/solenoid/design.md) assigns its channels |

The event carries the time of the hit and no payload. The host clears the hits as a game starts.

## Lamps

The bumper section's lamps are the lamps of the machine config's group `bumper_section`, numbered 1 to 4 in the order the group lists them. The component gives a game one of them or all four on the game's layer.

## Interface

[`firmware/src/components/bumpers.h`](../../../firmware/src/components/bumpers.h) holds the interface.
