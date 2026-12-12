# Arcade

A browser tool that shows the machine as the drawing in [`assets/playfield/`](../../assets/playfield/) or in 3D, and runs the firmware's lamps and screen behind it.

| View | Shows |
|---|---|
| Features | The features of the root README on the machine. A click on a part selects its feature or opens the part's card |
| Games | Every game of the memory card, the firmware and `games/`, as covers. The firmware's games are the ones `npm run wasm` finds in its module. A `thumbnail.png`, `.jpg` or `.webp` beside a `game.yml` is its picture. While the pinball firmware is connected the card's games come from the machine, and a game of `games/` installs on it, or updates where the repository's `version` is higher. The firmware's loader reads each game's files, so the launch card lists every mistake the machine would find with its file, line and column, and Rules opens the game's rule card beside the playfield, in the drawing or in 3D, with a badge in each line's color at its shots. Explore shows a rule as its steps, with an arrow from the flipper to each step's shot. The ramps above an arrow's shot show see-through, and in 3D so do the ramps between the camera and the arrow. Play opens a game the firmware carries or `games/` holds in the play view: the machine in 3D with the ball, its display taking the mouse or a finger as the touch panel, the keys beside it, and Start, Pause and Leave. A game played there saves as a run |
| Machine | The real machine over USB in Chrome or Edge. The rail holds what the Arcade shows more of than the machine's display: STATUS and SERVICE in the order of the display's SETTINGS menu, the machine config under SETTINGS, and the tools under TOOLS. A page still to be built shows what it will hold, and a tool grays out while nothing is connected. config.yml opens in an editor that completes its keys and values and checks it against the firmware's schema and YAML tree. Files takes files and folders dropped from the computer onto the card, saves the picked ones and deletes them. Log files shows both log files in their order, split by the firmware's starts, with filters for level, writer and start and a search. Firmware files runs the firmware's check of its resources on the card and copies the missing and outdated ones from the repository. Serial monitor shows every line the program on the Teensy sends, with the time it arrived, and sends a typed line back. It is the one page a program without the card service offers |
| Link pill | What runs on the Teensy, in every view: the pinball firmware with its version, another program, a Teensy that went away, or a tool that holds the port. A firmware still starting joins once its card service answers. After a restart, a new flash or a pulled cable the Arcade connects again by itself when the Teensy returns, until Disconnect. Its menu restarts the Teensy and disconnects |
| Studio | The game the studio edits, and a tab for each part of a game: Rules, Screens, Lights, Sounds and Simulate. A mode picked in Rules is the focus of the other tabs. Rules and Sounds show what they will hold |
| Studio, Lights | The firmware's lamps on the machine, with the light shows of [`lights/`](lights/) on the firmware's show player. The left panel lists the playground and the shows, with the tracks and steps of the open show. Its + adds a step at the playhead. The left panel folds each track. The stage shows the machine above the timeline of the open show, where each track has a head and each step is a bar naming its effect, targets, colors and times. A drag moves a bar, and either end sets where the step starts or ends. Play, Pause, Loop and the playhead show the show at any time, and a press anywhere on the timeline moves the playhead there. The timeline fits the show to its width until Ctrl with the wheel or the zoom buttons zoom it. Spread gives each step that overlaps another on its track a row, for every track or for one from its head. The line above the timeline sets its height. A click on the machine sets the targets of the picked step, Shift adding to them. The right panel sets the keys of the picked step and lists the show player's mistakes. Text opens the show's YAML beside the timeline, and the line between them sets its width. The playground starts an effect with one click on lamps, named groups and strips, from the left panel. Its running effects form a stack that is dragged to reorder their priorities and muted one by one. Add as step puts the effect tried into a show. LED places, below the playground's controls, moves the perimeter LEDs on the machine in 3D: a click on the machine moves the picked anchor there, and the LEDs between two anchors follow evenly. It changes only the Arcade's view, never the machine config. The right panel shows the current the machine draws with the 3 A or the 6 A adapter. Undo takes each change back with Ctrl+Z as well. Ctrl+Y or Ctrl+Shift+Z does it again. Save writes the show into the repository through the dev server |
| Studio, Screens | The host's layout files, such as `notice-view.yml`, and the slides of the game the studio edits, on the machine's display. A switch at the top of the left panel turns between the host's files and the slides of the game the studio edits. A list with a search below it picks the open file of that side. The panel shows the widgets of the open file as a tree whose branches fold. Its + adds a widget. The display shows the file in one of the scenes that build from it, picked in the row above the display. A press on the display picks a widget, a drag moves it and each edge and corner of the picked widget sizes it. The bar above the display zooms it, fits it to the stage or shows it at 100 %, one pixel of the page for each pixel of the display, which it opens at. A widget picked in the tree shows marked on the display, which turns to a scene that builds it. The right panel sets the keys of the picked widget and lists the slide reader's mistakes with their lines. The file's text stands below, above, left or right of the display behind a line that sets its share. It shows from the start, and Text closes and opens it. The text completes keys and values from the reader's schema. Inside a text's braces it completes the values the file takes, which the field of a widget's text offers as buttons as well. It warns of a name in braces the file does not take. It names what a key or a kind under the mouse is and marks its mistakes at their lines. Ctrl with the wheel zooms each text. The display draws every change at once. Undo takes each change back with Ctrl+Z as well. Ctrl+Y or Ctrl+Shift+Z does it again. Save writes the file into the repository through the dev server. The right panel lists every page of the host under its group, each with made-up data, and a press opens it. Play in the bar above the display hands the display to the mouse or a finger as on the touch panel: a press goes to the page, and the page leads on as the host's would. A stand-in game runs behind the pages of a game, where a swipe from the right edge pulls in the host's menu. Edit returns to the editor on the open file |
| Studio, Simulate | The simulated machine: the machine in 3D beside its display at twice its size, worked with the mouse or a finger as on the touch panel. The power switch in the right panel starts the firmware's game host on a fresh module, as the machine starts after a power cycle, and switches it off again. The boot film plays where the machine config sets `host.boot_film`, through the firmware's video player from a simulated card with its sound, and its coils pull their parts on the machine. The games of `games/` lie on the simulated card, so the host lists them beside the built-in game. The game picked in the bar runs once the host offers the game choice. A click on a bumper closes its contact, a click on the drain breaks its beam and a click on the sea lion turns it a quarter. The toggle switch in the right panel flips. A ball put on the machine rolls on it in 3D and in the drawing. The arrow keys, Shift, Z and / work the flippers, Space, Enter or the down arrow pulls and lets go of the plunger, and N shoves the cabinet. The flippers and the plunger are hand levers, so they work with the machine off as well. The kit's noises come from recordings of the kit in `assets/sounds`. The ball rolls louder and higher the faster it runs. Its knocks against wood, rubber and steel, the bell, a bumper's coil and the flippers sound as they happen. The display in 3D shows the machine's screen while the machine runs, here and in the play view. The sensors the ball crosses feed the game their drivers' events, and the virtual mode scores the spinner's turns. A game saves as a run with the ball's track and the seed the game draws from, which plays back on a fresh module with play, pause, pace, a single step and a seek, the ball drawn where the track has it. The bar weighs the frames of the last second against what they cost on the Teensy, as the bench measured it |

The machine in 3D is `assets/cgi/machine.glb`. Without it, or in a browser without WebGL 2, the views show the drawing.

## Commands

The commands run in this folder and need Node.js 22 or newer.

| | |
|---|---|
| `npm install` | Installs the dependencies at the versions `package-lock.json` pins |
| `npm run wasm` | Builds the firmware from [`firmware/sim`](../../firmware/sim/) into `src/wasm/`, which the Studio, the Machine view's config check and their tests need |
| `npm run dev` | Starts the app on http://localhost:5173 and reloads it on every change. The dev server relays the Teensy's lines, as [Relay](#relay) gives. It writes the host's layout files and the built-in games' slides that the Screens tab saves, under `/layouts/<name>`, the light shows that the Lights tab saves, under `/lights/<name>`, and the LED places, under `/led-places` |
| `npm test` | Runs the Vitest tests. Without `npm run wasm` the firmware's tests are skipped |
| `npm run build` | Checks the types and writes the app to `dist/` |
| `npm run check-game -- <folder>` | Reads a game's folder with the firmware's loader, as the machine reads it from the card, prints every mistake as `file:line:column: text` and exits with 1 where it finds one. The lamps are those of `firmware/src/resources/config.yml`, or of the file `--config` names. It needs `npm run wasm` |
| `python scripts/figures.py` | Writes the readout's currents from the models into `config/figures.json`. `--check` exits with 1 where they differ |
| `python scripts/servo-drawing.py <servo.glb>` | Traces the separator's servo from a GLB export of its CAD model into the flat drawing `src/ui/machine/station/servo-drawing.ts`. It needs NumPy, Pillow and contourpy |

`npm run wasm` needs Emscripten at the version [`firmware/sim/emsdk-version`](../../firmware/sim/emsdk-version) names, and CMake and Ninja:

```
git clone https://github.com/emscripten-core/emsdk %LOCALAPPDATA%\emsdk
%LOCALAPPDATA%\emsdk\emsdk install 7.0.0
%LOCALAPPDATA%\emsdk\emsdk activate 7.0.0
python -m pip install cmake ninja
```

## Relay

While `npm run dev` runs and an Arcade page holds the Teensy's port, the dev server keeps the lines that cross the port in memory and offers them over HTTP under http://localhost:5173/teensy. A Claude session reads along this way while the Arcade holds the port, and sends a line to the program through it. The lines are those of the Machine view's serial monitor, so the card service's answers stay out of them. A built page has no relay.

| Request | Answers |
|---|---|
| `GET /teensy/lines` | The held lines, oldest first, one JSON object per line of text (NDJSON) |
| `GET /teensy/lines?since=<seq>` | The held lines after the line numbered `seq` |
| `GET /teensy/lines?last=<n>` | The newest `n` held lines. `last=0` gives none |
| `GET /teensy/lines?follow` | The held lines, then every new line as it arrives, for as long as the request stays open. It combines with `since` and `last` |
| `POST /teensy/send` | Sends the body as one line to the program, through the page that holds the port. A line break at the end of the body is dropped |
| `POST /teensy/release` | Closes the port in the page for the tool the body names, and answers `{"released":true}` once the port is free. The page keeps it closed, also across a restart of the Teensy, until the port is returned. `{"released":false}` means no page held the port |
| `POST /teensy/return` | Has the page open the port again, or open it once the Teensy is back, and answers `{"returned":true}`. `{"returned":false}` means no page had released it |
| `GET /teensy/state` | `{"open":true,"card":false,"released":false,"held":120,"last":120}`: whether a page holds the port, whether the card service answered there, whether a page released the port to a tool, how many lines the relay holds and the number of the newest |

A line comes as `{"seq":17,"t":1764505331123,"dir":"in","text":"ir 0 512 498"}`:

| Field | Holds |
|---|---|
| `seq` | The line's number, counted from 1 at the dev server's start. A reconnected Teensy or a reloaded page continues the count |
| `t` | The time the page received the line, in milliseconds since 1970 |
| `dir` | `in` for a line the Teensy sent, `out` for a line sent to it from the page or through the relay |
| `text` | The line without its line break |

The relay holds the newest 20 000 lines. A page reports its state every 2 s, and the relay counts a page it has not heard from for 6 s as gone. A request answers with one of these:

| Status | Means |
|---|---|
| 200 | The answer above. A send answers `{"sent":"<line>"}` once the page wrote the line to the port |
| 400 | The body holds a line break before its end |
| 413 | The body is longer than 1024 characters |
| 502 | The port refused, with the reason in `error` |
| 503 | A send found no page that holds the Teensy's port |
| 504 | The page did not answer within 3 s |

The Teensy has one serial port, and a tool that opens it while the Arcade holds it finds it taken. [`firmware/tools/arcade_port.py`](../../firmware/tools/arcade_port.py) therefore releases the port for the tool and returns it when the tool ends. Every upload of PlatformIO does so through `firmware/tools/arcade-upload.py`, and so do `card-upload.py` and `teensy-tests.py`. Without a running dev server they work as before.

```
curl -s "http://localhost:5173/teensy/lines?last=50"
curl -sN "http://localhost:5173/teensy/lines?follow&last=0"
curl -s --data-binary "rate 100" http://localhost:5173/teensy/send
```

## Sources

The app reads these files when it builds and holds no copy of them:

| File | Gives |
|---|---|
| `assets/playfield/playfield.svg`, `playfield.json` | The drawing, its lamps and strips, and the parts of each feature |
| `assets/cgi/machine.glb` | The machine in 3D |
| `README.md`, `docs/features.md` | The features and their texts |
| `firmware/src` | The lamps, the lighting driver, the config, the screen, the touch driver, the YAML tree, the slide reader and the game loader with the interpreter, through `npm run wasm` |
| `firmware/src/resources/views/**/*.yml` | The layout files of the host's views, which the Screens tab draws and edits |
| `firmware/src/resources/games/*/slides/*.yml` | The slides of the firmware's built-in games, which the Screens tab draws and edits |
| `firmware/src/resources/config.yml` | The repository's machine config, whose lamps, named groups and chains the drawing and the Studio show, and which the Machine view offers |
| `firmware/card-resources.json` | The files the firmware takes from the card, with their sources, which Firmware files copies |
| `games/*/**` | The repository's games, their `.yml` and `.lights` files |
| `firmware/tests/test_game-loader/*/**` | The loader test's games, which the Games view lists under Tests and the simulated card holds |
| [`config/config.yml`](config/config.yml) | The IR calibration and the pull times the machine config does not hold yet, invented, in the memory card's format |
| `firmware/src/components/config.schema.json` | The shared schema; the Arcade reports config entries it does not yet support |
| [`config/machine.yml`](config/machine.yml) | The drawing's strips with their lamp groups, its parts with their drivers and channels, and the ramps. A lamp of the drawing, such as `lamp-star-100`, is the config's lamp `star_100` |
| [`config/figures.json`](config/figures.json) | The currents the readout adds up, from the models under `model/` |
| [`config/led-places.json`](config/led-places.json) | Where the perimeter strips' LEDs lie on the machine in 3D, as anchors of an LED and its point in the drawing's millimeters, with the stretches each strip hides. The Lights tab's LED places writes it |

## Layout

| Path | Holds |
|---|---|
| `src/model/` | The machine's log read, the config's schema, the sources read, the lamps on their chains, a feature's highlight, a part's card and the current |
| `src/link/` | The Teensy's port over Web Serial with its lines, the link to the firmware's card service, the page's half of the relay, and the copies between the card and the computer |
| `server/` | The dev server's relay of the Teensy's lines and its writers of the host's layout files and of the light shows |
| `src/sim/` | The WebAssembly module, the config check, the light shows, and the display's colors and touches |
| `src/three/` | The machine in 3D |
| `src/ui/` | The views |
| `src/ui/machine/` | The Machine view: the link to the Teensy, the rail and one file per page under `pages/`. Its [`CLAUDE.md`](src/ui/machine/CLAUDE.md) holds how a page is built |
| `src/ui/studio/` | The studio: its bar, the registry of its tabs and the focus. Its [`CLAUDE.md`](src/ui/studio/CLAUDE.md) holds how a tab is built |
| `lights/` | The light shows |
| `scripts/` | `build-wasm.mjs` for `npm run wasm`, `figures.py` for `config/figures.json`, and `servo-drawing.py` for the servo's drawing |
| `tests/` | The Vitest tests, one file per part of the app |
