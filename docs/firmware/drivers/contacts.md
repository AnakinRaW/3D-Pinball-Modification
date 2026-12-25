# Contact driver

The driver watches the contacts on the pins of the [port expander](../io/port-expander.md) and publishes every contact that closes. The ball store's floor foils always sit on E-1 and E-2, since they share one plug. The machine config sets the pins of the [toggle switch](controls.md) and of the [flipper buttons](flipper-buttons.md), and every other pin takes a contact. The [hit targets component](../components/hit-targets.md) takes the playfield's hit targets from the machine config, on any contact pin but the foils'.

## Driver events

| Field | Content |
|---|---|
| Type | `DriverEventType::CONTACT_CLOSED` |
| Source | The pin, `0` for E-1 up to `15` for E-16 |
| Timestamp | The moment INT fell, which the port expander reports with the change |
| Payload | The time the contact was open before, in µs. `0` stands for an unknown time |

The driver publishes a closure only when the contact had been open for at least 10 ms before it, so a bouncing contact gives one event. A full queue drops the event.

A debouncing library such as Bounce2 would lose hits. It reads a pin only when it is updated. A ball that grazes a contact can close it for less than one driver tick. The driver takes every closure from the port expander's snapshot instead.

`closed()` gives the pins whose contact is closed, as the last read of their chip found them.

The [hit targets component](../components/hit-targets.md) reads `closed()` to report a target whose contact stays closed.

## Device faults

The contacts count as [failed](../error-handling.md#device-faults) once no read of a fitted chip has worked for 1 s. Error cases are an expander that does not answer, a line held low or a lost bus. The error code `failed()` returns is the controller's error flags of the failing chip's last failed read. An MCP23008 that is missing at the start is no failure. Its contacts stay open, and `fitted()` leaves them out.

## Driver

[`firmware/src/drivers/contacts.h`](../../../firmware/src/drivers/contacts.h) holds the interface.
