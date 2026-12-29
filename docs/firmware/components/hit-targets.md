# Hit targets component

The hit targets component watches the playfield's hit targets connected to the expander board. A hit closes a target's contact only for a moment. The component turns each closure into the target's pinball event, `target_hit` or `bell_hit` with the target's number, as a game file names it. It reports a target whose contact stays closed to the [device monitor](../error-handling.md#device-faults) as a failed part, and the part names the target.

## Targets

The machine config's list `hit_targets` names the targets. Each entry gives the expander pin a target's contact closes and the event a hit raises. A target can sit on any pin of E-3 to E-16 that neither the toggle switch nor a flipper button takes. An entry on another pin, on a pin an earlier entry takes, or with another event is left out with a warning.

Without the list the component takes the stock machine's targets:

| Target | Pin | Event |
|---|---|---|
| Stand-up target 1 | E-4 | `target_hit:1` |
| Stand-up target 2 | E-5 | `target_hit:2` |
| Bell 1 | E-6 | `bell_hit:1` |
| Bell 2 | E-7 | `bell_hit:2` |

The device `hit targets` has one part for each target, in the order of the list.

## Repeated contact at a bell

A ball that lies at a bell touches it with little force, so its contact can open and close with every tremble of the machine. A ball can also bounce off a bell and touch it again at once. A bell's closure therefore counts as a hit only when the contact was open for at least 100 ms before it. Every closure of a stand-up target counts, since its spring opens the contact after the hit.

## Stuck target

A ball can stick at a bell, and a stand-up target can fail to spring back. The target's contact then stays closed. The [contact driver](../drivers/contacts.md) publishes a closure once, so every later hit on that target is lost.

A target counts as failed once its contact has stayed closed for 3 s. The device monitor reports the failure at its next check, which runs every 100 ms. A target whose contact opens again counts as working, and the monitor reports it recovered. The error code is 0.

## Component

[`firmware/src/components/hit-targets.h`](../../../firmware/src/components/hit-targets.h) holds the interface.
