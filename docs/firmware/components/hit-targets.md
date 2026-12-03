# Hit targets component

The hit targets component watches the playfield's hit targets connected to the expander board. A hit closes a target's contact for milliseconds. The component reports a target whose contact stays closed to the [device monitor](../error-handling.md#device-faults) as a failed part, and the part names the target.

## Targets

The device `hit targets` has one part for each target:

| Part | Target | Pin |
|---|---|---|
| 0 | Stand-up target 1 | E-4 |
| 1 | Stand-up target 2 | E-5 |
| 2 | Bell 1 | E-6 |
| 3 | Bell 2 | E-7 |

## Stuck target

A ball can stick at a bell, and a stand-up target can fail to spring back. The target's contact then stays closed. The [contact driver](../drivers/contacts.md) publishes a closure once, so every later hit on that target is lost.

A target counts as failed once its contact has stayed closed for 3 s. The device monitor reports the failure at its next check, which runs every 100 ms. A target whose contact opens again counts as working, and the monitor reports it recovered. The error code is 0.

## Component

[`firmware/src/components/hit-targets.h`](../../../firmware/src/components/hit-targets.h) holds the interface.
