# Solenoid driver

The driver watches the contacts of the three sensed solenoids, fires the coil of whichever one a ball reached, and publishes the hit. A fourth channel drives an unsensed solenoid, one without a contact. The game logic fires it. The top bumpers are built on the sensed solenoids and the scoop on the unsensed one.

## Sensing and firing

A ball that closes the circuit between the conductive foil and a sensed solenoid's shell pulls that solenoid's sense line high. The driver runs on a pin interrupt on both edges of each sense line. When a line goes high, the handler raises the coil's trigger pin and then publishes the hit.

Firing the sensed solenoids belongs in the handler because a sensed solenoid has to answer the ball quickly and cannot wait for game logic to pick up the event.

The game logic can fire every solenoid as well. It requests a pull with `fire()`, which returns false while the coil is still on or cooling down. It cannot hold a coil on or release it directly.

At start-up `begin()` pulls every coil once, as the stock machine does at power-on. It pulls them one after another, so the supply carries a single coil at a time.

The contacts fire their coils only while they are armed. After `begin()` they are disarmed. The [host](../game-abstraction.md#host) arms them while a game is played. A disarmed contact publishes no hit either. `fire()` works whether the contacts are armed or not.

## Driver events

| Field | Content |
|---|---|
| Type | `DriverEventType::SolenoidHit` |
| Source | The sensed solenoid, `0` to `2` |
| Timestamp | `nowUs()` in the handler, the moment the contact closed |
| Payload | None |

## Solenoid protection

A rising edge on a sense line pulls its coil once, even when the contact stays closed. A released coil can fire again only after the cool-down. A sensed solenoid's contact also has to have been open for that long.

| Rule | Value |
|---|---|
| Duration of a solenoid pull | ~30 ms, shorter per coil in the [config](#config) |
| Duration of the cool-down phase after a solenoid pull | ~10 ms |

Every 5 ms the [driver tick](../driver-design.md#driver-intervaltimer) checks how long each coil has been on and switches it off one tick period before its pull time. With the default of 30 ms it switches a coil off after 25 ms, so a pull lasts 25 to 30 ms. The cool-down counts from the moment the tick switched the coil off.

If the firmware itself fails, the [watchdog](../error-handling.md#watchdog) resets the Teensy. The main loop feeds it only while `overdue()` reports that no coil has been on for longer than 31 ms.

At a firmware reset, the Teensy does not drive the trigger pins, and the pull-down resistors on the coil board switch every coil off.

## Config

Each coil's pull time stands in the [machine config](../components/config.md), one entry per coil in the order of the trigger pins:

| Key | Default | Range |
|---|---|---|
| `solenoid.pull_ms.0` to `solenoid.pull_ms.3` | 30 | 5 to 30 ms |

The driver's `begin()` runs before the config's `begin()`, so its start-up pulls take the default of 30 ms. The main task hands the pull times to `configure()` right after the config's `begin()`.

## Device faults

A sensed solenoid counts as failed once its contact has stayed closed for 2 s. This might be caused by a ball resting against a shell or a sense line touching the foil.

## Driver

```cpp
class SolenoidDriver : public Driver {
public:
    // attaches the queue and attaches the release to the driver tick; false when the driver
    // tick is full, and the driver then never energizes a coil
    bool begin() override;

    struct Settings;   // each coil's pull time in ms, in the order of the trigger pins

    // takes each coil's pull time, held between the tick's period and 30 ms; the main task, from
    // the config right after the config's begin(). Until then every coil pulls for 30 ms
    void configure(const Settings& settings);

    // starts a pull of the coil; false while it is still on or cooling down
    bool fire(uint8_t coil);

    // arms the contacts of the sensed solenoids, or disarms them with false; a disarmed contact
    // neither fires its coil nor publishes a hit. Disarmed after begin()
    void arm(bool armed);

    // gets the coils that have been on for longer than 31 ms, one bit each; the main loop feeds
    // the watchdog only while this is 0
    uint8_t overdue() const;

    // the state the game logic may query between events
    bool ballOn(uint8_t solenoid) const;

    // gets which sensed solenoids have failed, one bit each: a contact closed for 2 s; no error code
    Fault failed() const override;
};
```
