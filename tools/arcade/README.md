# Arcade

A browser app that shows the machine in 3D or as the drawing, runs the firmware's lamps, screens and games in WebAssembly, and manages the real machine over USB.

## Start

```
npm run dev
```

It opens on http://localhost:5173 and needs Node.js 22 or newer. Before the start it runs `npm install` and `npm run wasm` where they are out of date. The WebAssembly module needs Emscripten at the version [`firmware/sim/emsdk-version`](../../firmware/sim/emsdk-version) names, and CMake and Ninja:

```
git clone https://github.com/emscripten-core/emsdk %LOCALAPPDATA%\emsdk
%LOCALAPPDATA%\emsdk\emsdk install 7.0.0
%LOCALAPPDATA%\emsdk\emsdk activate 7.0.0
python -m pip install cmake ninja
```

Without Emscripten the app starts with the module it has.

`npm test` compares the figures with the models, which needs the package PyYAML:

```
python -m pip install pyyaml
```

## Views

| View | Shows |
|---|---|
| Features | The features of the root README on the machine |
| Games | The games of the memory card, the firmware, `games/` and any folder the browser opens, with their rules, their options and their mistakes, the lists of high scores a game of the card keeps, and a game to play in 3D |
| Machine | The real machine over USB in Chrome or Edge: its status, its config, the card's files opened and played in place, its logs and the serial monitor |
| Studio | A game being made, in the tabs Rules, Screens, Lights, Sounds and Simulate with the game's files below each, which [`src/ui/studio/CLAUDE.md`](src/ui/studio/CLAUDE.md) lists |

## Commands

| | |
|---|---|
| `npm run dev` | Starts the app, as above |
| `npm run wasm` | Builds the module from [`firmware/sim`](../../firmware/sim/) into `src/wasm/` |
| `npm test` | Runs the Vitest tests. Without the module the firmware's tests are skipped |
| `npm run build` | Checks the types and writes the app to `dist/` |
| `npm run check-game -- <folder>` | Prints every mistake the firmware's loader finds in a game's folder and every warning of the rule analysis, and exits with 1 where it finds a mistake. `--strict` fails on a warning, `--play <runs>` plays every setup of the game with random events, `--choose` one setup |
| `python scripts/figures.py` | Writes the currents of the models into `config/figures.json`, as `python tools/figcheck.py --write` does in the repository's root |
| `python scripts/servo-drawing.py <servo.glb>` | Traces the servo's drawing from its CAD model |

## Relay

While `npm run dev` runs and an Arcade page holds the Teensy's port, the dev server offers the port's lines under http://localhost:5173/teensy. A tool that needs the port takes it through [`firmware/tools/arcade_port.py`](../../firmware/tools/arcade_port.py), which every upload, `card-upload.py` and `teensy-tests.py` do.

| Request | Answers |
|---|---|
| `GET /teensy/lines` | The held lines, oldest first, as NDJSON. `?since=<seq>`, `?last=<n>` and `?follow` narrow and stream them |
| `POST /teensy/send` | Sends the body as one line to the program |
| `POST /teensy/release` | Frees the port for a tool, `{"released":true}` |
| `POST /teensy/return` | Has the page take the port back, `{"returned":true}` |
| `GET /teensy/state` | Whether a page holds the port, whether the card service answered, whether the port is released, and the count of held lines |

A line reads `{"seq":17,"t":1764505331123,"dir":"in","text":"ir 0 512 498"}`, with `dir` `out` for a line sent to the Teensy. The relay holds the newest 20 000 lines. A page reports its state every 2 s, and the relay counts a page it has not heard from for 6 s as gone.

| Status | Means |
|---|---|
| 400 | The body holds a line break before its end |
| 413 | The body is longer than 1024 characters |
| 502 | The port refused, with the reason in `error` |
| 503 | No page holds the Teensy's port |
| 504 | The page did not answer within 3 s |

```
curl -s "http://localhost:5173/teensy/lines?last=50"
curl -sN "http://localhost:5173/teensy/lines?follow&last=0"
curl -s --data-binary "rate 100" http://localhost:5173/teensy/send
```

## Layout

| Path | Holds |
|---|---|
| `src/model/` | The sources read, the config's schema, the lamps on their chains and the current |
| `src/link/` | The Teensy's port over Web Serial and the link to the firmware's card service |
| `src/sim/` | The WebAssembly module and what reads it |
| `src/media/` | The pictures, sounds and videos of a game, made in the browser from files it decodes |
| `src/three/` | The machine in 3D |
| `src/ui/` | The views, with a `CLAUDE.md` for the Machine view's pages and the studio's tabs |
| `server/` | The dev server's relay and the writers of the files the Studio saves |
| `config/` | The drawing's strips and parts, the LED places in 3D, and the figures from the models |
| `lights/` | The light shows |
| `scripts/` | The module's build, the check before `npm run dev`, and the Python generators |
| `tests/` | The Vitest tests |
