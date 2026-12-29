# Drain component

The drain component gives a game access to the drain and the ball store. It combines the [break beam](../drivers/break-beam.md) across the drain, the [servo](../drivers/servo.md) that works the ball separator, two foil contacts of the [contact driver](../drivers/contacts.md), one IR channel of the [IR ball sensing driver](../drivers/ir-sensing.md) and the drain lamp of the [lamps component](lamps.md). The host hands the events of these parts to this component alone, as [`game-abstraction.md`](../game-abstraction.md#playfield-components) describes.

## Requirements

The game wants to ...
- know when a ball leaves play.
- know how many balls the store holds and how many it has released that are still out.
- release one ball from the store into the plunger lane.
- know whether a released ball has passed the separator.
- control the drain lamp.

## Ball store

The machine can handle at most two balls. A ball leaves play through the drain, crosses the break beam and rolls into the store. The store holds both balls in a row in front of the ball separator, a seesaw that the servo tilts.

In the start position, the seesaw holds the balls back. In the end position, it lets the front ball roll into the plunger lane and holds the ball behind it back. The track's slope is slight, so the second ball may stay where it is instead of rolling up to the front.

![Ball store in the start and the end position](drain-ball-store.svg)

Two foil contacts and one IR channel watch the store.

| Sensor | Kind | Sits | Reports |
|---|---|---|---|
| `front` | foil contact on E-2 | on the track floor between the seesaw's two fingers | a ball waiting at the front |
| `back` | foil contact on E-1 | on the track floor behind the rear finger | a second ball in the store |
| `exit` | IR channel whose entry in `ir.channels` names the sensor `exit` | under the track past the seesaw, at the entry to the plunger lane | a released ball that has passed the seesaw |

A ball closes `front` or `back` by tying its floor foil to the wall foil at GND. The [ball store's hardware](../../parts/contacts/design.md#drain-ball-store) describes the foils.

## Counting the balls

A resting ball does not close its contact reliably, since the slightest vibration can open it for a moment. A closed contact therefore proves a ball, and an open one proves nothing. The break beam sees every ball that comes in, and `exit` sees every ball that goes out.

`stored()` is therefore a count, which moves in these cases:

- It rises once `front` and `back` together show more balls than it holds.
- It rises 3 s after a drain whose ball the contacts have not shown, since the ball has nowhere to go but the store. The 3 s are an estimate.
- It rises to the number of balls the player confirms before a game.
- It falls at the end of a game by each ball that may not be there, so the next game asks for it again. Such a ball was only confirmed by the player, or its release failed. A ball the contacts show stays counted.
- It falls with every released ball. A ball that passes `exit` without a release lowers it as well, unless the contacts still show every counted ball.

At power-up the count starts with the balls the contacts show. It starts anew after the operator test, which moves the separator without a release.

`BALL_STORED` is raised for each ball by which the count rises, but not for the balls the count starts with. A ball that rolls from `back` up to `front` takes up to 2 s and raises none. Two balls that cross the break beam as one `BALL_DRAINED` raise two.

## Release

A ball at rest on the slight slope sometimes stays where it lies when the front finger drops. Turning the separator quickly back and forth can set it rolling. `release()` therefore runs these steps:

1. The separator moves to its end position and waits for `exit` to report the ball.
2. Without a report it turns between its two positions a few times, ends in the end position and waits again. This repeats for a set number of rounds.
3. Without a report after the last round the release ends with `RELEASE_FAILED`. The separator stays at its end position, and the host asks the player to shake the machine. The ball stays counted until it leaves.

A report from `exit` gives `BALL_RELEASED` at any step, also after `RELEASE_FAILED`, and sends the separator back. The end of the game sends it back as well and ends the release. The next release can start once it has arrived. The section `drain` of the [machine config](config.md) sets the wait, the rounds and the turns.

The slot between the seesaw's two fingers has room for one ball. The front ball therefore blocks the ball behind it, and the turns let no second ball out.

## Drain lamp

`lamp(layer)` gives the game the drain lamp, as the [lamps component](lamps.md#overlapping-effects) hands out every lamp.

## Pinball events

| Event | When | Payload |
|---|---|---|
| `BALL_DRAINED` | the break beam reports a ball leaving play | none |
| `BALL_STORED` | a ball has arrived in the store | the balls counted in the store |
| `BALL_RELEASED` | `exit` reports the released ball | the balls left in the store |
| `RELEASE_FAILED` | `exit` has reported no ball by the end of the last round | none |

Device faults stay with the host, as for every component. A beam that stays broken or a failed servo is therefore no event of this component.

## Interface

The interface stands in [`drain.h`](../../../firmware/src/components/drain.h).
