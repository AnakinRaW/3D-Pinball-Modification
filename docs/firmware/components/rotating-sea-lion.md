# Rotating sea lion component

The rotating sea lion component gives a game access to the rotating sea lion. It reports a shot that turns the sea lion. The [magnetic rotary sensor driver](../drivers/magnetic-rotary.md) reports where the rod stands and when it comes to rest. The host hands those events to this component alone, as [`game-abstraction.md`](../game-abstraction.md#playfield-components) describes.

## Requirements

The game has the following requirements for this component:

The game wants to ...
- know whether the sea lion moved as the result of a ball shot. Non-shot-based movements such as those caused by vibration should be ignored.
- know the direction of movement
- set the minimum angle a rotation is treated as a shot
- know whether the sea lion completed a full turn and how many turns there had been in the past.
- reset the turn counter and current turn completion level

The machine's vibration, the rod's play and a nudge short of the set angle count for nothing.

## Pinball event

| Event | When | Payload |
|---|---|---|
| `SEA_LION_SHOT` | The sea lion stands still again after a movement from rest that turned it at least the set angle | The whole angle of that movement in whole degrees, positive clockwise and negative counterclockwise, seen from above |

A movement begins when the sea lion leaves its resting position and ends with the driver's `ROTOR_STOPPED`. The component reads each movement from the `ROTOR_STOPPED` event. Therefore a shot's angle is the difference between the resting position that `ROTOR_STOPPED` carries and the one the last shot ended at. A rest short of the set angle keeps that position, so a slow turn that rests on the way adds up to one shot. The component is initialized with the driver's start-up position, which it sets as the first reference without ever reporting it.

After a `SEA_LION_SHOT`, `completedTurn()` tells whether that shot completed a full turn. A shot completes a turn when it carries the sea lion a further whole turn away from where it stood at `reset()`. The turn therefore runs in the shot's direction, and the sign of the `SEA_LION_SHOT` gives it. `turns()` counts the full turns of all shots since `reset()`. The shots add up with their signs, so a shot back takes a turn away and completes none.

The game sets the angle a shot needs with `setShot()`, 30° until it does. Rocking within the rod's play leaves the sea lion resting within 10.2° of where it rested before, so the vibration of the machine and a nudge give no shot. The set angle is a first value from the bench and is tuned on the finished machine. A movement short of the set angle gives no shot and adds nothing to the turns.

## Interface

[`firmware/src/components/rotating-sea-lion.h`](../../../firmware/src/components/rotating-sea-lion.h) holds the interface.
