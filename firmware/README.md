# Firmware

The firmware runs on the Teensy 4.1. Its design stands in [`docs/firmware/`](../docs/firmware/).

| Folder | Contents |
|---|---|
| `src/` | The firmware's source, and in [`src/resources/`](src/resources/) the files for the memory card's root, such as the machine config. |
| `include/` | The settings headers that the firmware, the test image and the bench programs share, such as the FreeRTOS settings. |
| `tests/` | The tests of the firmware's code, with every Teensy test in the test image `tests/teensy/`. |
| `bench/` | The measurement programs behind the bench figures. |
| `tools/` | The build scripts and the sketches that prepare the bench. |
| [`gist/`](gist/) | Code notes for the drivers and components. |

## Building

The firmware builds with [PlatformIO](https://platformio.org). [`platformio.ini`](../platformio.ini) in the repository's root pins the Teensyduino release, the libraries and their versions, and the programs in `bench/` copy it.

```
python -m platformio run               builds the debug firmware, run in the repository's root
python -m platformio run -t upload     builds it and flashes it onto the Teensy
python -m platformio run -e release    builds the firmware for the machine
python -m platformio test -e computer  runs the tests that need no hardware
python firmware/tools/tidy.py          checks the code with clang-tidy
```

The firmware links with [`linker/teensy41.ld`](linker/teensy41.ld), PJRC's linker script with lines that keep LVGL's code, every string literal, the code of `src/host/` and `src/game/` and the firmware's start-up code in the flash. Without them LVGL alone takes about 200 KB more of RAM1. Both scripts place the static variables of `src/host/` and `src/game/` that start at zero in RAM2, which [`src/core/ram2-statics.cpp`](src/core/ram2-statics.cpp) clears at the start. The test image links with [`linker/teensy41-tests.ld`](linker/teensy41-tests.ld), which puts the code and the constant data of its test programs into the flash as well. Every Teensy build fails when RAM1 keeps less than 16 KB free for local variables, which [`tools/ram1-floor.py`](tools/ram1-floor.py) checks after linking. It also names every variable of 8 KB or more left in RAM1.

The firmware defines `USE_ARDUINO_DEFINES` before it includes `arduino_freertos.h`, because FastLED and [WDT_T4](https://github.com/tonton81/WDT_T4) need Arduino's macros.

## Testing

The tests stand in [`docs/firmware/testing.md`](../docs/firmware/testing.md). The Teensy tests run on the bench from the repository's root:

```
python firmware/tools/teensy-tests.py --upload     builds and flashes the test image, then runs every Teensy test
python firmware/tools/teensy-tests.py "servo.*"    runs the servo program on the image already flashed
python firmware/tools/teensy-tests.py --soak       runs them for the durations testing.md states
python firmware/tools/teensy-tests.py --bench      adds the bench tests, for a person at the bench
python firmware/tools/test-coverage.py --missing   counts the rows of testing.md that have a test, and names the others
```
