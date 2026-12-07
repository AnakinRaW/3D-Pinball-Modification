# Operator test

The operator test is a test mode in the host's service area. It checks every device of the machine one at a time, as the test menus of real pinball machines do. Each device has a station. A station shows live what the device reports, triggers the actions of an actuator, and changes the device's settings where the [config](../firmware/components/config.md) holds them.

## Entry

- A TEST row in `ServiceView` of [`service-view.h`](../../firmware/src/host/views/service/service-view.h), beside RECORD, CALIBRATE and ADAPTER, opens the test menu.
- A tap on a tile of the Status page, `WarningLightsView` in [`warning-lights-view.h`](../../firmware/src/host/views/service/warning-lights-view.h), opens the station of that device. A tile that glows red leads straight to the device that failed.
- While a game runs, a dialog asks first whether to end it.

```mermaid
graph LR
  SET[Settings] --> SVC[Service]
  SVC -->|TEST| M[Test menu]
  STAT[Status tiles] -->|tap tile| S[Station]
  M -->|tap tile| S
  S -->|BACK| M
  M -->|BACK| SVC
  S -->|RECORD / CALIBRATE| EX[Existing flows]
```

## The host's test state

The [game host](../firmware/game-abstraction.md) gains a state TEST beside the game. Entering it stops the game the way `launch()` does and disarms the coil contacts. From then on every driver event goes to `OperatorTest` instead of to the components and the game. A game sees only components, while a test needs the raw values: the IR reading, the rotary sensor's steps, a coil armed by hand. A built-in test game would carry a game's lifecycle and high scores for nothing, since neither plays a part in a test.

Device faults keep going into the host's fault list, so the Status page stays correct while the test runs. Leaving the test shows the game choice. The next game start sets the components up again, so the [drain](../firmware/components/drain.md) counts the balls in the ball store anew instead of trusting a count from before the test.

```mermaid
graph LR
  SV[ServiceView TEST] --> H[GameHost]
  WL[WarningLightsView tile] --> H
  D[Drivers] -->|DriverEvent| H
  H -->|state TEST| OT[OperatorTest]
  H -->|state GAME| C[Components] --> G[Game]
  OT --> ST[Station]
  ST --> TB[TestBench]
  TB --> D
  ST --> V[Station view]
  ST -->|SAVE| CFG[Config]
```

## Stations

Each device has a station class with a view drawn for that device: a compass for the sea lion, bars for the IR sensors, a card per coil. A generic station that lists values as rows would take less code, but it shows no compass and no bars.

The stations follow the Status tiles one to one. The index of a tile is the index of its station, so the jump from the Status page needs no table. The Warnings tile has no station.

```cpp
// what a station may use; the host hands it to OperatorTest::begin()
struct TestBench {
    SolenoidDriver& coils;  ServoDriver& servo;  IrDriver& ir;
    MagneticRotaryDriver& rotary;  ContactDriver& contacts;
    BreakBeamDriver& beam;  ToggleSwitch& toggle;
    Lamps& lamps;  Sounds& sounds;  Screen& screen;  Config& config;
};

class Station {
public:
    virtual const char* title() const = 0;
    virtual void enter(lv_obj_t* parent) = 0;            // builds the view, safe start state
    virtual void leave() = 0;                             // ends every action, disarms, reverts
    virtual bool driverEvent(const DriverEvent& e) { return false; }
    virtual void update(uint32_t now) {}                  // refreshes the view at the test's rate
    virtual bool dirty() const { return false; }          // a value differs from the saved one
    virtual void save(Config& config) {}                  // set() for every changed key
    virtual void revert() {}                              // hands the saved values back to the driver
};

class OperatorTest {
public:
    void begin(TestBench& bench);
    void open(uint8_t station);              // MENU opens the tile grid
    void close();                            // leaves the station, back to Service
    void driverEvent(const DriverEvent& e);  // counts activity, hands it to the open station
    void update(uint32_t now);
};

// GameHost gains
void enterTest(uint8_t station);   // stops the game as launch() does, disarms, routes events to the test
void leaveTest();                  // shows the game choice
```

The code would go to `firmware/src/host/operator-test.h`, the stations to `firmware/src/host/stations/` and their views to `firmware/src/host/views/test-views.h`.

## Test menu

```
┌ BACK        TEST                 ┐
│ [● Lion]   [● Beam]   [● Bumpers]│
│ [● Balls]  [● Targets][● Separ.] │
│ [● Lights] [● Speaker][● Card]   │
│ [● Toggle] [● Screen]            │
└──────────────────────────────────┘
```

The menu is a grid of tiles in the order of the Status tiles. Each tile carries a round status lamp, the bulb, which shows the device's fault state in the colors of the Status page. The bulb blinks for 1 s at every report of the device. `OperatorTest` counts the reports of all devices, not only those of the open station. Walking around the machine and touching each part therefore shows on the menu which parts answer, without opening a single station.

## Show or edit

| Device | In the test | Reason |
|---|---|---|
| Sensors: IR, break beam, contacts, toggle switch, rotary sensor, touch | Show only | A sensor has nothing to set live. Recording and calibrating stay with the existing flows RECORD and CALIBRATE, which the stations link to |
| Coils | Live and SAVE: `solenoid.pull_ms.0` to `.3` | A pull time is judged by its sound and by how far the ball flies, so at the machine |
| Servo of the separator | Live and SAVE: `servo.start_deg`, `servo.end_deg`, `servo.speed_deg_s` | The end positions depend on the mechanics and need a ball to check |
| Speaker | Live and SAVE: `audio.music_volume`, `audio.effects_volume` | A starting volume is chosen by ear |
| Lights | Actions only | The adapter is chosen with ADAPTER on the Service page and takes effect after a restart. The lamp map is a YAML structure, edited on the computer |

A change acts on the driver at once. SAVE calls `Config::set()` for every changed key and then `Config::save()`, which writes `/config.yml` without holding up the main loop. Leaving a station without SAVE hands the saved values back to the driver. The config refuses a second save while one is writing. A toast then says so.

## Safety

- A coil pulls only through `SolenoidDriver::fire()`, so the [solenoid driver](../firmware/drivers/solenoid.md)'s pull-time limit and cool-down hold in the test as in a game. One coil pulls at a time.
- The bumpers are armed only while the coil station is open. A red banner BUMPERS ARMED under the header shows it. The bumpers disarm after 60 s without a touch. A coil without a documented heat limit must not be left armed by a forgotten screen.
- The servo and the coils sit on separate stations and never work at the same time. The power budget asks for that.
- ALL ON stays under the current cap, since the [lighting driver](../firmware/drivers/lighting.md) limits the current.
- The main loop never blocks. The watchdog runs as in a game. The views refresh every 50 ms.

## Station screens

Every station has the same header: BACK on the left, the title, and the device's status bulb, green when it works, amber for a warning, red when it failed. A changed value that is not yet saved shows in amber. SAVE is the gold main button. Leaving with unsaved changes asks "Discard changes?". Numbers show in cyan in JetBrains Mono. Colors, touch targets of at least 44 px, dialogs and toasts follow [host-screens](../firmware/host-screens.md).

| Station (tile) | Devices | Shows live | Actions | Edits |
|---|---|---|---|---|
| Sea lion sensor | [Rotary sensor](../firmware/drivers/magnetic-rotary.md) | Compass needle, angle in degrees, full turns, direction, magnet found, too weak or too strong, AGC as a bar | ZERO sets the shown angle to zero for this visit | Nothing |
| Drain beam | [Break beam](../firmware/drivers/break-beam.md) | Bulb "blocked", count of passes, time of the last break | Reset the count | Nothing |
| Bumpers | Three bumper coils and the [scoop](../firmware/components/scoop.md) coil | Per coil the pull time, a hit count and a bulb "ball rests on the contact" | FIRE per coil, ARM BUMPERS, CYCLE ALL | `solenoid.pull_ms.0` to `.3` |
| Ball sensors | [IR channels](../firmware/drivers/ir-sensing.md) | Per channel a bar with the difference and marks for clear, threshold, release and ball; the state; how long the last ball stayed | A tap on a channel opens its detail with RECORD | Nothing, recording goes through RECORD |
| Targets & bells | [Contacts](../firmware/drivers/contacts.md) E-1 to E-4 | Contact closed, hit count | A hit flashes the matching lamp | Nothing |
| Separator | [Servo](../firmware/drivers/servo.md), ball store contacts, IR at the exit | Balls in the store, the front and back contacts, the exit's bulb | GO START, GO END, RELEASE BALL | `servo.start_deg`, `servo.end_deg`, `servo.speed_deg_s` |
| Lights | [Lamps](../firmware/components/lamps.md) | Adapter profile, brightness under the cap in percent | ALL ON, COLORS (red, green, blue, white), SINGLE (forward and back through the lamps with their names), DEMO SHOW | Nothing |
| Speaker | [Sounds](../firmware/components/sounds.md) | The current volumes | Test effect, test music | `audio.music_volume`, `audio.effects_volume` |
| Memory card | [Storage](../firmware/drivers/storage.md) | Card present, fault state, lost log lines, write activity | Write and read back a test file | Nothing |
| Toggle | [Toggle switch](../firmware/drivers/controls.md) | A picture of the switch in its position, count of flips | None | Nothing |
| Screen | [Display](../firmware/drivers/display.md) and [touch](../firmware/drivers/touch.md) | Color bars, a dot where the finger touches with its coordinates | CALIBRATE | Nothing, calibrating goes through CALIBRATE |

The linked driver documents give the range of every editable value.

### Bumpers

```
┌ BACK      BUMPERS             ● ┐
│▓▓▓▓▓▓ BUMPERS ARMED ▓▓▓▓▓▓▓▓▓▓▓▓│
│ Bumper 1   18 ms   hits 3 [FIRE]│
│ Bumper 2   30 ms   hits 0 [FIRE]│
│ Bumper 3   30 ms   hits 1 [FIRE]│
│ Scoop      25 ms          [FIRE]│
│   (scroll) [ARM] [CYCLE ALL]    │
└─────────────────────────────────┘
```

The station offers three ways to test a coil:

- FIRE pulls the coil once with its pull time.
- ARM BUMPERS arms the bumper contacts. A ball laid on a bumper by hand fires it, and every hit counts.
- CYCLE ALL pulls one coil after the other with 1 s between two pulls, as Williams machines do. Any tap ends the cycle.

A tap on a coil's name opens its detail: the pull time in large digits, [−] and [+] in steps of 1 ms, FIRE and SAVE. Setting a coil becomes one loop at the machine: −, FIRE, listen, SAVE.

### Sea lion sensor

```
┌ BACK      SEA LION            ● ┐
│          N                      │
│      ╱  ↑  ╲     127°           │
│     W   │   E    turns +2       │
│      ╲  │  ╱     → clockwise    │
│          S       magnet OK      │
│                  AGC ▮▮▮▯▯      │
│ [ZERO]                          │
└─────────────────────────────────┘
```

The needle turns with the sea lion like a compass. When the sea lion turns and the sensor reports nothing, the magnet's state shows whether the magnet sits too far from the sensor.

### Ball sensors

```
┌ BACK   BALL SENSORS           ● ┐
│ Top lane 1 ▕████░░│░░░▏  idle   │
│ Top lane 2 ▕█████████▏ BALL 42ms│
│ Inlane 1   ▕███░░░│░░░▏  idle   │
│   (scroll)                      │
└─────────────────────────────────┘
```

The vertical mark in a bar is the channel's threshold. A ball rolled by hand through a lane shows how far its reading rises above the threshold. A small rise reveals a sensor about to fail before it misses a ball in a game.

## What the drivers have to provide

| Driver | Today | Needed |
|---|---|---|
| `SolenoidDriver` | `configure()` before `begin()` | `configure()` from the main loop while running; a new pull time holds from the next pulse |
| `ServoDriver` | `configure()` before `begin()` | The same while running; new values hold from the next `moveTo()`, and `travelMs()` follows |
| IR driver | `getState()` | `reading(channel)`: the difference, clear, ball, threshold and release |
| Rotary sensor, contacts, break beam, toggle switch, lighting, sound | `position()`, `magnet()`, `closed()`, `blocked()`, `brightness()`, the volumes | Nothing |

## Fixed numbers

| Number | Value | Reason |
|---|---|---|
| Pull-time step | 1 ms | Fine enough to hear a difference, few enough taps across the driver's range |
| Pause between two pulls in CYCLE ALL | 1 s | Long enough to tell which coil pulled and to let it cool |
| Armed bumpers without a touch | 60 s | Long enough to fetch a ball, short enough that a forgotten screen does not leave the coils live |
| View refresh | 50 ms | A needle and a bar follow the hand smoothly without loading the main loop |
| Tile blink | 1 s | Visible from beside the machine while touching a part |

## Order of work

The stations for the drivers that exist in [`firmware/src/`](../../firmware/src/) can come first: lights, separator, drain beam, toggle, speaker, memory card and screen. The coils, the IR sensors, the rotary sensor and the contacts exist only as documents and drafts in [`firmware/gist/`](../../firmware/gist/). Their stations come with their drivers.

## Known limitations

- The service area has no PIN. A player who opens Settings can reach the test and fire the coils.
- The sea lion's zero is its position at power-up, since the rotary sensor reports angles relative to where it started. ZERO changes only the shown angle.
- The test keeps the servo and the coils apart only within the test. During a game the power budget for the two stays open in [use-cases](../use-cases.md).
