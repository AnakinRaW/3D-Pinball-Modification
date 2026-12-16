# 3D Pinball Modification

The Robotime ROKR Pinball Machine (EG01) is a wooden 3D puzzle that builds into a working tabletop pinball machine. This project gives more features of a real pinball machine: a touch screen that the flipper buttons also work, more sensors, a scoop, RGB lights and a sound system, multiple games and highscore tracking and of course **multiball support**. Everything runs on a Teensy 4.1.

<img src="assets/playfield/features.svg" width="560" alt="The modified machine from above, with numbered features">

## Features

1. **Multiball:** two balls may be in play at the same time.
2. **Scoop:** a scoop catches the ball and holds it until the game throws it out with a coil.
3. **Rotating sea lion:** a shot that turns the sea lion scores, by how far and in which direction it turns.
4. **Stand-up targets:** new stand-up targets on the playfield register every hit.
5. **Tracks:** all four tracks see the ball.
6. **Top lanes:** three top lanes each have a sensor and a light.
7. **Inlanes:** each of the four inlanes gets a light and a sensor.
8. **Bells:** each bell becomes a hit target.
9. **Screen and touch:** a 2.8 inch touch display shows the score, pictures, animations and videos. The player picks a game and changes the settings on it.
10. **Flipper buttons:** the flipper buttons work the screen as touch does, by stepping through its controls and pressing one.
11. **Ambient light:** RGB strips along the sides of the playfield and the diorama's ceiling run effects and palettes.
12. **Speaker:** the music and up to three effects play at once. The music goes on where an effect interrupted it.

[`docs/features.md`](docs/features.md) compares every feature with the stock machine and lists the modes, the games and the light effects.

## Playing

The machine starts with an intro film. The player picks a game on the screen, by touch or with the flipper buttons. A menu at the screen's edge sets sound and lights during play. Up to four players take turns and enter their names for the high scores.

## Games on a memory card

A game is a set of files on the memory card: `game.yml` with its rules, a file for each mode, and its sounds, videos, pictures and light shows. A new game needs no firmware build. [`docs/firmware/game-files.md`](docs/firmware/game-files.md) gives the format.

## The Arcade

The Arcade is a browser app that shows the machine in 3D and runs the firmware's lights and screens without the hardware. Connected over USB, it installs games and manages the machine. [`tools/arcade/README.md`](tools/arcade/README.md) gives how to start it.

## Status

The firmware runs on a Teensy 4.1 at the bench. It drives the touch display with the host's screens, the intro film, the sound, the LED chains, the drain's servo and the memory card with the settings and the log. The drivers for the contacts, the coils, the IR ball sensors and the sea lion's rotary sensor are being built. The game host, which loads and runs the games, comes next.

## Repository

| Content | Location |
|---|---|
| Firmware: source, tests and code notes | [`firmware/`](firmware/) |
| Firmware design, one document per driver and component | [`docs/firmware/`](docs/firmware/) |
| PCB designs (schematics & layout) | [`hardware/pcb/`](hardware/pcb/) |
| 3D CAD files | [`hardware/cad/`](hardware/cad/) |
| Features of the modified machine | [`docs/features.md`](docs/features.md) |
| Documentation | [`docs/`](docs/) |
| Design, one directory per subsystem | [`docs/parts/`](docs/parts/) |
| Datasheets | [`docs/datasheets/`](docs/datasheets/) |
| Research | [`docs/research/`](docs/research/) |
| Ideas, not part of the design | [`docs/ideas/`](docs/ideas/) |
| Part list (BOM) | [`docs/parts-list.md`](docs/parts-list.md) |
| The drawing, the machine in 3D, the intro film, the trailer and other media | [`assets/`](assets/) |
| Checking tools | [`tools/`](tools/) |
| Arcade: the machine's features and games in the browser | [`tools/arcade/`](tools/arcade/) |
| Separator geometry: the drain's ball separator computed and drawn in the browser | [`tools/separator/separator.html`](tools/separator/separator.html) |

## Reversibility

The modification is reversible. No stock board is re-soldered and no part loses its original purpose, so the stock machine can be returned to its original functionality.

## Bench warnings

- Do not plug or unplug the Teensy while the machine is powered, and do not connect a powered board to an unpowered Teensy. Its pins must not carry voltage while it is off.
- With the Teensy connected powered from USB, ensure that grounds between Teensy and an externally powered board are connected.
- Do not use an adapter that puts out more than 5.5 V or is rated above 6 A. The power board has no overvoltage protection, and the Teensy's VIN ends at 5.5 V. Above 6 A a short on a board's feed wire no longer trips the adapter and overheats the wire.

## Disclaimer

This modification is developed with AI and in the context that electricity is involved, reuse any information at your own risk.

## License

MIT, see [LICENSE](LICENSE).
