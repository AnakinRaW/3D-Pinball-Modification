# Hit targets component

A ball can stick at a bell, and a stand-up target can fail to spring back. The target's contact then stays closed. The [contact driver](../drivers/contacts.md) publishes a closure once, so every later hit on that target is lost. The hit targets component reports such a target to the [device monitor](../error-handling.md#device-faults) as a failed part, and the part names the target. The contact driver cannot judge this itself, since a stored ball holds the ball store's foils on E-1 and E-2 closed for as long as it stays.

## Targets

The device `hit targets` has one part for each target:

| Part | Target | Pin |
|---|---|---|
| 0 | Stand-up target 1 | E-4 |
| 1 | Stand-up target 2 | E-5 |
| 2 | Bell 1 | E-6 |
| 3 | Bell 2 | E-7 |

## Stuck target

A target counts as failed once its contact has stayed closed for 3 s. A hit closes a contact for milliseconds, and no ball rests against a target on the tilted playfield. The device monitor reports the failure at its next check, which runs every 100 ms. A target whose contact opens again counts as working, and the monitor reports it recovered. The error code is 0.

While the contact driver reports the contacts failed, every target counts as working. The port expander's levels are out of date then, and the fault of the contacts already shows.

## Closure

The component notes the moment of each `CONTACT_CLOSED` from a target in the main loop and hands the event on to the next component. Once per pass of the main loop, it forgets the closure of every target whose contact is open. A closed target without a noted closure gets the moment of the pass. This covers a contact closed at the start, which gives no event.

The device monitor asks on the driver tick, and a target whose closure the main loop has not noted yet counts as working there. A check between a new closure and the main loop would otherwise find the contact closed with the moment of an earlier hit, and report a target that works.

## Component

[`firmware/src/components/hit-targets.h`](../../../firmware/src/components/hit-targets.h) holds the interface.
