# Firmware

The firmware for the Teensy 4.1 that drives the modification.

| Location | Contents |
|---|---|
| [`general-design.md`](general-design.md), [`architecture.svg`](architecture.svg) | The firmware's layers, interrupt priorities, tasks and main program |
| [`driver-design.md`](driver-design.md), [`input-handling.md`](input-handling.md), [`error-handling.md`](error-handling.md) | The rules every driver follows, the event queue, device faults and the watchdog |
| [`logging.md`](logging.md), [`file-channel.md`](file-channel.md), [`testing.md`](testing.md) | Logging, the file channel, the tests |
| [`host-screens.md`](host-screens.md) | The host's screens: the game choice, the menu over a game, the name entry, the warning lights and the look they share |
| [`game-abstraction.md`](game-abstraction.md) | The host that runs the games and the interface of a game |
| [`operator-test.md`](operator-test.md) | The test menu that checks the devices one at a time |
| [`replays.md`](replays.md) | The recording of every game into a replay file on the card |
| [`game-files.md`](game-files.md) | A game as a file on the card, the layouts of the host's screens, and the classes that run them |
| [`game-check.md`](game-check.md) | The rule analysis and the checks by playing that find a game's faults before it reaches the machine |
| [`drivers/`](drivers/), [`io/`](io/), [`components/`](components/) | One document per driver, the I/O layer beneath the drivers, one document per component |
| [`firmware/gist/`](../../firmware/gist/) | Code notes the real firmware starts from |
