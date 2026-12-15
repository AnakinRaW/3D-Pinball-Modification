# Contact driver

The driver watches the contacts on the pins E-1, E-2 and E-4 to E-7 of the [port expander](../io/port-expander.md) and publishes every contact that closes. The ball store's floor foils sit on E-1 and E-2. The playfield's hit targets sit on E-4 to E-7: the stand-up targets on E-4 and E-5, the bells on E-6 and E-7.

## Driver events

| Field | Content |
|---|---|
| Type | `DriverEventType::CONTACT_CLOSED` |
| Source | The pin, `0` for E-1 up to `6` for E-7 |
| Timestamp | The moment INT fell, which the port expander reports with the change |
| Payload | None |

The driver publishes a closure only when the contact had been open for at least 10 ms before it, so a bouncing contact gives one event. A full queue drops the event.

A debouncing library such as Bounce2 would lose hits. It reads a pin only when it is updated. A ball that grazes a contact can close it for less than one driver tick. The driver takes every closure from the port expander's snapshot instead.

`closed()` gives the pins whose contact is closed, as the port expander's last read found them.

The [hit targets component](../components/hit-targets.md) reads `closed()` to report a target whose contact stays closed.

## Device faults

The contacts count as [failed](../error-handling.md#device-faults) once no read of the port expander has worked for 1 s. Error cases are an expander that does not answer, a line held low or a lost bus. The error code `failed()` returns is the controller's error flags of the last failed read. Without the first MCP23008, which reads the contacts' pins, the contacts count as failed from `begin()` until the next start.

## Driver

[`firmware/src/drivers/contacts.h`](../../../firmware/src/drivers/contacts.h) holds the interface.
