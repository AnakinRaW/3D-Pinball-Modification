# Operator test

The operator test checks the machine's devices one at a time, as the test menu of a pinball machine does. A device that fails in a game shows up as a red tile on the Status page. The test is where its cause is found: a coil that does not pull, a magnet too far from its sensor, a card that does not write. The test also sets the values that are judged at the machine, such as a coil's pull time, which is judged by its sound and by how far the ball flies.

The code stands in [`operator-test.h`](../../firmware/src/host/operator-test.h), the stations in [`host/stations/`](../../firmware/src/host/stations/) and their views in [`host/views/test/`](../../firmware/src/host/views/test/).

## The host's test state

The test takes the machine from the [game host](game-abstraction.md#host) for as long as one of its pages shows. Entering the test clears the lamps, the screen's slides and the sounds as `GameHost::stop()` does. While the test runs, no game starts. The host's show plays on and stops only while the Lights station shows, which drives the lamps. Every driver event goes to the test first and then on to the components, so the screen still takes the touch. Device faults still go into the host's list, so the Status page and the test's tiles stay correct.

The test starts only between games, from the Service page, from a tile of the Status page or from the Arcade. During a game, the menu at the right edge leads to the Status page alone. A tile there opens the dialog of a failed device. A game's components see only what a game needs, while a test needs the raw values: the sea lion's angle, a coil armed by hand, the drain beam's state. The test therefore reads the drivers directly and runs no game.

Leaving the test's last page ends the test. A stack that something else cleared ends it as well. The host then clears the lamps, the screen's slides and the sounds the test left. Its show plays again.

## Menu and stations

The menu holds a tile for each device, in the order of the Status page's tiles. Each tile carries a bulb in the colors of the Status page. The bulb lights for a moment at every report of its device, also while a station of another device is open. Walking around the machine and touching each part therefore shows on the menu which parts answer, without opening a station.

A device has a station once its driver runs in the firmware. A station's header carries the device's bulb. A failure shows under the header. The targets and bells have no driver yet, so their tiles stay dim and open nothing.

| Station | Shows | Actions | Saves |
|---|---|---|---|
| Sea lion | Where the rod points as a compass, its angle, its turns and what the sensor makes of the magnet | ZERO | Nothing |
| Drain beam | The beam between emitter and receiver, whole while it is clear and ending at a ball while something breaks it | None | Nothing |
| Ball sensors | Each sensor's bulb, value and name, and the chosen sensor's levels | On the display, a tap that chooses a sensor. The Arcade measures the clear track and a ball, saves a sensor's values and sets the read order | The sensors' values and the read order |
| Solenoids | Each coil's pull time and hits | FIRE, BUMPERS, CYCLE, ARM, a step of the chosen coils' pull times | The pull times |
| Separator | The servo's end angles and speed | A move to either end, a step of each setting | The angles and the speed |
| Lights | The pattern that runs, and the lamp or the strip the Arcade lights alone | Every lamp white, the colors in turn, a run along the strips, all lamps off | Nothing |
| Memory card | The result of the last test and the log's lost lines | A test file written, read back and compared | Nothing |
| Toggle | The switch's position | None | Nothing |

The speaker has no station. Its levels stay on the Sound page, where the player sets them as well. The screen's tile opens the touch calibration of the Service page.

A station refreshes its values every 50 ms, which is fast enough for a turning rod. CYCLE pulls one coil after the other with 1 s between two pulls, so each pull is heard apart from the next. FIRE pulls every chosen coil at the same time and BUMPERS the three bumpers, which shows whether the supply carries them together.

## Settings

A changed value acts on the driver at once, so a pull time is tried with the next FIRE. The page shows UNSAVED until SAVE writes the value into the [config](components/config.md). A save the config holds up behind an earlier one is retried until it goes through. Leaving the page takes back every unsaved value. The page therefore asks nothing on the way out. A value tried and forgotten never stays in the driver.

## Safety

The test reaches a device only through its driver's calls, so the driver's limits hold as in a game.

- A coil pulls only through `SolenoidDriver::fire()`, so the [solenoid driver](drivers/solenoid.md)'s pull-time limit and cool-down hold. A pull waits until the last pull and its cool-down have ended. At most three coils pull together, the most the [power board](../parts/power/design.md) is designed for.
- The servo and the coils never work at the same time. A coil waits until the servo has ended its travel. The servo waits until the last pull and its cool-down have ended.
- ARM arms the bumpers' contacts only from the Solenoids station. While they are armed, neither a coil nor the servo moves by hand. They disarm by themselves 60 s after ARM, so a forgotten screen does not leave the coils live.
- Leaving the test disarms the contacts, stops the sensor's magnet reading and moves the servo back to its start once no coil pulls.

## The Arcade

The Arcade runs each station from a page for its device, with what the small display has no room for, such as a curve of the sea lion's angle or every coil in one table. The station stays in the firmware, so the Arcade presses the same buttons the display's touch does and the safety above holds unchanged. While the Arcade runs a station, the display shows it as well.

| Command | What the firmware does |
|---|---|
| `TEST OPEN <device>` | Opens the device's station in place of a station on top. The device is the station's layout without `-test-view`, as `solenoids` |
| `TEST PRESS <action> [item]` | Presses a button of the station on top, by the name its layout's `on_press` gives it, as `fire`. A button of a list, such as a coil's tile, takes its item. A station also takes actions that only the Arcade presses: `fire_coil <coil>`, `shorter <coil>` and `longer <coil>` fire one coil and step its pull time, whichever coils are chosen. `single <place>` lights the lamp at that place among the playfield's lamps, counted from 1. `strip <number>` lights one strip: 1 the left perimeter, 2 the right perimeter, 3 the ceiling. On the ball sensors' station, `clear` measures every sensor over a clear track, `ball <place>` measures the sensor at that place of the read order with a ball on it, counted from 0, `save <place>` saves that sensor's values, and `order` sets the read order from every sensor's values |
| `TEST CLOSE` | Leaves every page of the test, which ends it |
| `TEST WATCH` | Sends the values of the page that shows as one line each time a value changes. The line names the page's layout and each value with its name, as [`test-view.h`](../../firmware/src/host/views/test/test-view.h) gives. `TEST END` follows when no page of the test shows |
| `TEST STOP` | Ends the lines |

A command that does nothing gets `TEST FAIL` and the reason, such as a game that runs.

The Arcade's Devices page shows every device at once without the test. `STATUS WATCH` sends the light of each tile and the devices' live values as one line each time one changes, and `STATUS STOP` ends the lines. The lines only read the drivers, so a game and the test run on beside them. [`status-lines.h`](../../firmware/src/host/status-lines.h) gives the values.

## Known limitations

- The service area has no PIN. A player who opens Menu can reach the test and fire the coils.
- The sea lion's zero is its position at power-up, since the rotary sensor reports angles relative to where it started. ZERO changes only the shown angle.
- The servo and the coils stay apart only within the test. During a game the power budget for the two stays open in [use-cases](../use-cases.md).
