# Flipper button driver

The driver watches the two flipper buttons and publishes an event whenever a button is pressed or let go. The game logic can also ask at any time whether a button is held. Each button is a microswitch that closes a pin of the [port expander](../io/port-expander.md) to GND. The machine config's `flipper_buttons.left_pin` and `flipper_buttons.right_pin` set the pins, E-9 and E-10 by default. With `0` the machine has no flipper buttons.

## Driver events

| Field | Content |
|---|---|
| Type | `DriverEventType::FLIPPER_BUTTON` |
| Source | The button, `0` for the left and `1` for the right |
| Timestamp | The driver tick that saw the change, at most one tick after the press or the release |
| Payload | `1` for a press, `0` for a release |

The driver debounces each button with the Bounce2 library in its lock-out mode, as the [controls driver](controls.md#driver-events) does with the toggle switch and with the same window. On every driver tick, Bounce2 reads the button's pin from the port expander's last read. It reports a change at once and then ignores the button for the window, since the switch bounces. A button that rests in the other state once the window has passed is reported on the next tick. The two buttons have separate windows, so a press of one never waits for the other.

## Missing buttons

A machine without the buttons, or without an MCP23008 that reads each of their pins, is no failure. `fitted()` then gives false, and a [game that needs the buttons](../game-files.md#needed-parts) is marked in the game choice. A port expander that stops answering later leaves `pressed()` at the last report.

## Driver

[`firmware/src/drivers/flipper-buttons.h`](../../../firmware/src/drivers/flipper-buttons.h) holds the interface.
