# The Machine view

The Machine view shows the real machine on the USB cable. Its rail takes the entries of the SETTINGS menu on the machine's display that the Arcade shows more of than the display does, in the display's order: STATUS and SERVICE. SERVICE also holds a page for each device of the operator test, as the display's test menu opens from its Service page. SETTINGS holds the machine config, and TOOLS what the display lacks. The link to the Teensy is the pill at the right of the top bar, in every view, and names the firmware's version once the pinball firmware answers. The storyboards behind this layout are the published Artifact "Arcade Storyboards".

## Building a page

A page is one file under `pages/`, registered in [`sections.ts`](sections.ts). Every page of the rail already has its file. A page still to be built shows `Placeholder` from `src/ui/Placeholder.tsx`, and building it replaces that file's body.

- **The Arcade rebuilds nothing the display already offers.** A page earns its place in the rail with what the display cannot show, such as live values, a curve or a log. A setting the display edits as well stays on the display.
- **The file keeps its name and its key.** The key in `sections.ts` is the page's address and its `data-section` in the rail. A page exports its component as the default export, or `sections.ts` maps the named export, as for Files.
- **A page stays inside its file and its folder.** Parts that only one page needs go into `pages/<Page>/` beside it. Code that two pages share goes into `src/model/` or `src/link/`, as the rest of the Arcade keeps it. The device pages share their frame and their link to the station in `station/`.
- **Every page opens whatever the link.** `works(link)` in `sections.ts` decides whether the page works with the link as it is. A page that does not work is grayed in the rail and still opens. Its controls are disabled, and a notice above it names what it needs: the Teensy on the cable, or the pinball firmware on it. The page mounts again once its link comes, so it starts its work then. A tool that reaches the machine grays out while nothing is connected: Files and Log files need the pinball firmware, the serial monitor any program. Another program on the Teensy grays out every page of the pinball firmware.
- **`badge()` puts a mark beside the page's name**, such as the count of sensors without thresholds. It is read on every draw of the rail, so it reads signals.
- **The pill owns the link.** A page adds no Connect, Restart or Disconnect of its own. It reads the link from [`connection.ts`](connection.ts).
- **A page shows controls and figures.** An explanation belongs in a code comment, not in the app.
- **Styles go into `src/styles.css`** under a comment naming the page, and take their colors from the tokens at its top.
- **Each page gets its tests** in `tests/machine-<key>.test.tsx`, against the fakes in `tests/fake-program.ts` and `tests/fake-port.ts`. `tests/machine.test.tsx` keeps the rail, the link and the pages that existed before the rail. The page's rows join the Arcade's tests in the same change.

## What `connection.ts` gives a page

| Name | Gives |
|---|---|
| `linkState` | The link in one word: `off`, `connecting`, `firmware`, `other`, `away` or `lent` |
| `connection` | The card service of the pinball firmware, once it answered: the files of the card, their copies and the restart, through `CardLink` in `src/link/card-link.ts` |
| `firmware` | The version and build the card service greeted with, such as `0.1.0 debug` |
| `run(text, work)` | One piece of work on the card at a time, with the status line under the rail. `progress(text)` updates that line while the work runs |
| `cardChanged` | Counts up after every finished piece of work, so a page reads the card again |
| `port`, `portLines`, `linesVersion`, `sendLine` | The open port whatever program runs, the lines that crossed it and a line sent back |
| `checker` | The firmware's config check in WebAssembly, where `npm run wasm` built it |

[`config-text.ts`](config-text.ts) holds the text of the machine config, which the pages config.yml and Lamps edit together, and `ConfigToolbar` the bar that reads and writes it, on the card and, through the dev server, in the repository as the defaults. The browser keeps the text for its tab over a reload. `LiveSwitch` hands a page's colors to the LEDs of the connected machine through [`live-lights.ts`](live-lights.ts), which the studio's Lights tab shares.

## What `station/` gives a device page

A device page runs the firmware's station of its device, as [`operator-test.md`](../../../../../docs/firmware/operator-test.md#the-arcade) gives. The firmware keeps every rule of the test, so a page only presses buttons and shows values.

| Name | Gives |
|---|---|
| `StationFrame` | The page's frame: it opens the device's station while the page shows, and shows the device's light, its failure, the reason the last press did nothing and the wait for the machine |
| `press(action, item)` | A press of a station's button, by the name its layout's `on_press` gives it. A button of a list takes its item |
| `num(name)`, `text(name)` | A value of the station, as its view names it |
| `value(name)`, `live(device)` | A value that is null until the station sends it, and whether the device's station runs and answers |
| `Card`, `Figure`, `Stepper`, `Bulb`, `Press` | The page's blocks: a titled card, a figure that shows "–" without a value, a value stepped with − and +, a light and a button |
| `useTrail`, `Curve` | A figure's values while the page shows, and a curve of them |
| `Cutout`, `boxAround`, `pointOf` | A cut of the machine's drawing around parts, with one part turned and the page's marks drawn over it |
| `SeaLionCut`, `DrainCut`, `SolenoidsCut` | The cuts of the sea lion in its compass, the drain with its beam and ball, and the coils with their contacts and their pulls |
| `ServoDrawing`, `hornDegrees` | The servo drawn flat from its CAD model with its horn turned up from level, and the horn's angle above level from the servo's position and its settings |
| `Lever` | The toggle switch in its position |

A page that draws the machine takes the drawing and its lamps from `machineModel` in [`drawing.ts`](drawing.ts), which the app fills.

`station/servo-drawing.ts` is written by `scripts/servo-drawing.py` from a GLB export of the bodies SER0049 and Horn of `hardware/cad/drain/servo-mount-pushrod.step` on the branch `cad-models`. The GLB stays out of the repository. The script draws the STEP's cylinders as exact arcs and takes them from its table `CIRCLES`, read with SolidCraft's `body_topology`. A changed servo or horn takes a new export, new circles and a run of the script.

The Devices page reads the firmware's status lines through `useStatus()` and `statusValue(name)` in [`status.ts`](status.ts). Its gauges sit in `pages/Devices/`.

Leaving the last device's page closes the test. A device page that follows another keeps the test running.

**A page that needs a value the firmware does not send yet** proposes the command in chat. The firmware's card service and `card-link.ts` change together, on an instruction, with tests on both sides. A page never parses the log for a value the firmware could answer.

## The pages

| Group | Page | Shows | From |
|---|---|---|---|
| STATUS | Devices | The tiles of the display's STATUS page, each with its light and its device's live values as gauges. A click on a tile opens the device's page. The view opens on it. Each device's lines from the log of this start are still to be built | The firmware's `STATUS` lines, read in `src/link/status-lines.ts`. `tests/machine-devices.test.tsx` covers the page |
| SERVICE | Ball sensors | The ball sensors' station: a tile for every sensor with its light and value, the chosen sensor's value as a curve across the four levels of its start-up calibration, and the recording of every sensor: the clear track, the ball on each sensor, then the read order set and a restart | The firmware's `TEST` commands and lines. `tests/machine-test-stations.test.tsx` covers the page |
| SERVICE | Sea lion, Drain beam, Solenoids, Separator, Lights, Memory card, Toggle | The station of each device that has one, run from the Arcade, with what the display has no room for: the sea lion turning in its compass on a cut of the drawing with its angle as a curve, the drain with its beam and the balls counted and drawn as a timeline, the coils on a cut of the drawing and every coil in one row, the servo drawn from its CAD model, the playfield and the diorama, where a click lights a lamp or a strip alone, the card's tests and the toggle's flips counted. The Arcade counts while the page shows | The firmware's `TEST` commands and lines. One test file, `tests/machine-test-stations.test.tsx`, covers the pages |
| SETTINGS | config.yml | The machine config in the editor, checked by the firmware's YAML tree. Load defaults puts the repository's config in and marks the lines that differ from the text before | Built |
| SETTINGS | Lamps | The lamps of the same config on the drawing: the chain of each strip and section, the lamps along each wire, the named groups, the picked lamp's LEDs, share and the LEDs it lights with the 3 A adapter, and an open strip's count and gaps, which two clicks make. Wire by click puts the lamps clicked one after the other onto the wire, and Live lights the picked lamp alone, as the machine shows it with the config's adapter, or the open strip | Built. `tests/machine-lamps.test.tsx` covers the page |
| SETTINGS | Game settings | Each game on the machine with a form of its settings from `settings.yml`, a mark on a value off its default, the defaults of the repository's `game.yml`, and the reset of its statistics | Built. `tests/machine-game-settings.test.tsx` covers the page |
| TOOLS | Files | The raw files of the card. A click opens a file beside the list: text in an editor that saves straight back to the card, a picture of the screen, a sound or a video playing while it arrives, in the viewer of `src/ui/viewer/` that the studio shares | Built. `tests/machine-files.test.tsx` covers the viewer |
| TOOLS | Log files | Both log files of the card, split by the firmware's starts | Built |
| TOOLS | Firmware files | Each resource of `firmware/card-resources.json` with its state after the firmware's `CARD CHECK`, and the copy of the missing and outdated ones from the repository | Built |
| TOOLS | Serial monitor | Every line of the program on the Teensy, in and out, and a line sent back. The send field offers the firmware's commands from `src/link/port-commands.ts` while a line is typed, and names the typed command's values and what it does under the field. Works with any program | Built |

## Outside the rail

- **Games installs a game on the machine.** A game of the repository or of a folder the browser opened gets "Install on the machine", or "Update on the machine" where its `version` is higher than the one on the card. "Remove from the machine" is still to be built. Files stays the raw view of every file.
- **The studio** has its own guide in [`../studio/CLAUDE.md`](../studio/CLAUDE.md).
