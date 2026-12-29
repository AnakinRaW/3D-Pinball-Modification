# Controls driver

The driver watches the toggle switch that [`docs/parts/controls/design.md`](../../parts/controls/design.md) describes. It publishes an event whenever the switch is moved. The game logic can ask for the switch's position at any time.

## Position

The driver reports the position printed on the switch, `1` or `0`. The switch closes a pin of the [port expander](../io/port-expander.md) to GND. The machine config's `toggle_switch.pin` sets the pin, E-3 by default. With `0` the machine has no toggle switch. A low pin means the contact is closed, which the [controls design](../../parts/controls/design.md#toggle-switch) puts in position 1.

## Driver events

| Field | Content |
|---|---|
| Type | `DriverEventType::TOGGLE_SWITCHED` |
| Source | The switch, always `0` in this build |
| Timestamp | The driver tick that saw the change, at most one tick after the flip |
| Payload | The new position, `1` or `0` |

The driver debounces the pin with the Bounce2 library in its lock-out mode. On every driver tick, Bounce2 reads the pin from the port expander's last read. It reports a change at once and then ignores the pin for 50 ms, since the contact bounces. A switch that rests in another position once the 50 ms have passed is reported on the next tick. The driver publishes each report to the event queue.

`position()` gives the position Bounce2 reported last.

## Missing switch

A machine without the switch, or without the MCP23008 that reads its pin, is no failure. `fitted()` then gives false, and a [game that needs the switch](../game-files.md#needed-parts) is marked in the game choice. A port expander that stops answering later leaves `position()` at the last report.

## Driver

[`firmware/src/drivers/toggle-switch.h`](../../../firmware/src/drivers/toggle-switch.h) holds the interface.
