# Firmware coding guidelines

## Run time and memory

- **No dynamic memory after the start.** No `new`, no `malloc()` and no container that grows, in the main loop or in an interrupt. Every buffer and every object is allocated statically or during the start. LVGL's heap is a fixed pool outside this rule. A page takes its LVGL objects from it as it builds, together with what lives as long as they do, such as a lettering's text and a slide's places for its objects, and gives all of it back when it closes. Parsing a YAML file is the one exception beyond LVGL, since libyaml offers no hook for an allocator: it takes its memory from the heap inside one parse and returns all of it before the parse ends. A game's file is therefore read when the host switches games. A parse that finds no memory fails like a broken file.
- **An interrupt is short and never waits.** It calls no `Serial`, no `delay()` and allocates nothing. It calls FreeRTOS only through the `FromISR` functions, and only at a priority of 208 or higher, as [`general-design.md`](../docs/firmware/general-design.md#interrupts) sets. A variable shared with an interrupt is `volatile` or atomic.
- **The main loop never waits.** No `delay()` and no busy loop. A time comes from `nowUs()` and is compared with `before()` and the `elapsed` functions, which survive the counter's wrap.
- **A time in milliseconds that only counts on, such as the time in front of a log line, comes from `millis()`.** It counts the milliseconds since the start and wraps after 49.7 days, so a span taken as the difference of two readings stays right across the wrap.
- **No recursion and no variable-length arrays**, so every stack's depth can be computed.
- **An object in `DMAMEM` or `EXTMEM` needs a constructor that runs at the start.** The start-up copies no initial values into RAM2 or the PSRAM. A class the compiler can build at compile time, such as one with only default member values, therefore arrives there without its values and without its virtual table pointer, and its first virtual call crashes. Such an object stays in RAM1 and keeps its large buffers in the PSRAM.
- **The static variables of `host/` and `game/` that start at zero lie in RAM2.** Both linker scripts move them there by their folder, between `_sbss_ram2` and `_ebss_ram2`, and [`src/core/ram2-statics.cpp`](src/core/ram2-statics.cpp) clears that range before the constructors run. A large object there therefore needs no `DMAMEM`, and its constructor runs as in RAM1. A variable with a starting value other than zero stays in RAM1, since nothing copies starting values into RAM2. A buffer among them that a DMA reads or writes needs the cache handled around the transfer, as every buffer in RAM2 does. The heap lies behind them in RAM2 and carries the lighting's colors and its frame, so a large object among them goes into the PSRAM. [`tools/heap-floor.py`](tools/heap-floor.py) fails the build when the heap keeps less than its floor, and names each large variable among them. [`tools/ram1-floor.py`](tools/ram1-floor.py) names after every build each variable of 8 KB or more that still lies in RAM1.
- **The code of `host/` and `game/` runs from the flash.** Both linker scripts put it there by its folder, so a new file there needs no entry. A function there that runs in an interrupt or times edges carries `FASTRUN`, which keeps it in ITCM. The code that every event of a game runs lies in ITCM as well, since code fetched from the flash made an event of a large game take more than 1 ms. The linker scripts keep the folders `game/rules/engine/` and `game/rules/objects/` out of the flash, and the functions of `GameInterpreter` and the evaluator of the expressions that an event runs carry `FASTRUN`. The library `firmware` links its objects without an archive, which keeps their folders visible to the linker scripts.
- **The rest of the code in `src/` runs from ITCM, which takes RAM1 in banks of 32 KB.** [`tools/ram1-floor.py`](tools/ram1-floor.py) prints after every build how much more code fits before ITCM takes a further bank. Code past that edge takes 32 KB from RAM1 at once, so code that runs only at the start, on a change of the config, on a screen change or for a file access belongs in the flash. A file that holds only such code is named in both linker scripts, and such a function in another file carries `FLASHMEM`. Outside `host/` and `game/` no line of a linker script takes files by a pattern, so code that a driver's tick or an interrupt runs stays in ITCM.
- **A buffer names its memory**, `DMAMEM` or `EXTMEM`. Where DMA reads or writes a buffer the cache serves, the cache over it is cleaned or invalidated around the transfer.
- **A DMA that has to keep pace reads from RAM1 or RAM2, never from the PSRAM.** A frame of 160 LEDs that the LED output's DMA read from the PSRAM lost 12 of its bits on the bench, since the PSRAM answered too slowly to keep FlexIO2's shifters filled.

## Tests

- **Code lands with its tests.** A new library gets its test program, and a changed behavior gets its row in [`testing.md`](../docs/firmware/testing.md) and its test, in the same step as the code. Before code is reported done, each public function it touched is named with the test that covers it. Coverage through another component's tests does not count.
- **Tests that need no hardware run on the computer**, in the `computer` environment, which PlatformIO builds with its platform `native`. CI runs them. Tests that need the Teensy run on the bench from the test image.
- **A new driver joins the register of `every-driver`** in `tests/teensy/src/every-driver/`, with a case for each row its rules reach.
- **The test programs share one instance of each driver and component**, which `tests/teensy/include/test-drivers.h` declares, as the firmware's `main.cpp` holds one. A program keeps a further instance only where a test needs one never begun or one whose `begin()` fails. The drivers publish into the firmware's `events`, and the firmware's `deviceMonitor` watches them.
- **A large buffer of a test lies in the PSRAM the programs share**, at an offset from `test::scratch()`, unless the driver that reads it requires RAM1 or RAM2. The Teensy restarts before each program, so the programs' buffers never live at the same time, and the screen's picture memory keeps what they leave. [`tools/psram-floor.py`](tools/psram-floor.py) fails the build when the picture memory keeps less than its floor, and names each large variable in the PSRAM. RAM2's heap carries the lighting's colors and its frame. The test task's stack lies in RAM1, as the firmware's main task's does. [`tools/ram1-floor.py`](tools/ram1-floor.py) fails the build when RAM1 keeps less than its floor free.
- **The test programs' code runs from the flash**, since [`linker/teensy41-tests.ld`](linker/teensy41-tests.ld) puts it there. A loop or a handler that times edges carries `FASTRUN`, which keeps it in ITCM.
- **Every test in the code has its row in testing.md.** [`tools/test-coverage.py`](tools/test-coverage.py) fails CI otherwise and counts the rows still without a test.
- **A program with a computer test folder has a test for every `computer` row.** A row for code still to be written reads `computer, planned` in its Runs on column, and the mark comes off with its test. `tools/test-coverage.py` fails CI on a missing test and on a planned row that has one.

## Layout

The firmware's code stands in `src/`, in folders that follow `docs/firmware/`:

| Folder | Holds |
|---|---|
| `core/` | what every part uses: the clock, the event queue, the device monitor, the watchdog, the fault handler, the priority list, the task lock, the firmware's version, ArduinoJson's settings |
| `logging/` | the machine's log on the card, `DEBUG_LOG()` and `DEBUG_TRACE()` |
| `io/` | what reaches a device or a file for the parts above it, such as the card appender |
| `drivers/` | one driver per pair of files, the driver tick in `driver-base`, and the code a driver alone uses |
| `components/` | the components between the drivers and the game, and `controls`, the parts every screen and every slide builds from |
| `components/fonts/` | the screens' fonts, which [`tools/fonts.py`](../tools/fonts.py) converts from `firmware/fonts/` before every build and Git ignores |
| `game/` | the game: modes and their layers. `game/rules/` holds what carries a game file's rules in these folders. `expressions/` holds the compiler and the evaluator of its expressions with their grammar in `expression.y`. `engine/` holds the store of its variables, the scheduler of its events and timers and `Rule`, the base of every rule object. `objects/` holds the rule objects, such as the timer, the counter and the shot. `interpreter/` holds `GameInterpreter`, which runs every game from its definition, and the builder that fills a definition in C++. `loader/` holds `GameLoader`, which fills a definition from a game's files on the card, and `game-keys`, the tables of the keys those files take. `card-games` holds the games of the card, which the host lists and which share one interpreter. `game-lights` holds the light shows of the modes of the game read last. A built-in game's slide files stand in [`src/resources/games/<id>/slides/`](src/resources/games/). The templates of the games' controls stand in [`src/resources/templates/`](src/resources/templates/), and a built-in game's in `src/resources/games/<id>/templates/`. `tools/view-layouts.py` embeds them with the host's layout files |
| `host/` | the host, which runs the machine between the games and fills its screens. Its light shows stand in [`src/resources/lights/`](src/resources/lights/), which [`tools/view-layouts.py`](tools/view-layouts.py) embeds before every build as `host-shows.h`, which Git ignores |
| `host/stations/` | the operator test's stations, one class for each device, which move the device through its driver and fill the device's page of `host/views/test/` |
| `host/views/` | the host's screens, one class to a screen of host-screens.md on the base of `view.h`, which draw what the host hands them and report through one function what the player pressed. A screen's layout file has the class's name and stands in [`src/resources/views/`](src/resources/views/), and the class's header and source take the same name, such as `notice-view.h` for `notice-view.yml`. A view that belongs to a group of pages stands in the group's folder: `in-game/` over a running game, `stage/` at a game's start, `post-game/` after a game, `settings/`, `service/`, and `test/` for the operator test's pages. Its layout file stands in the folder of the same name below `src/resources/views/`, and no two layout files share a name. The base, the contracts, the slide files and the pages shown between the groups stand in `views/` itself. [`view-files.cpp`](src/host/views/view-files.cpp) holds the firmware's slide files, which read the layout files at the start. The class names the widgets it fills and the actions `on_press` takes, and [`view-contracts.cpp`](src/host/views/view-contracts.cpp) holds the file to them. [`tools/view-layouts.py`](tools/view-layouts.py) embeds the files before every build as `view-layouts.h`, which Git ignores |

The game check stands beside `src/` in `analysis/`: the rule analysis and the runs with random events. The Arcade and the computer tests build it, and the Teensy never does. Its headers are included by their path from `firmware/`, as `#include "analysis/rule-analysis.h"`.

Code taken from another project and changed here stands beside the code that uses it, as PWMServoT4 in `drivers/`. Libraries used unchanged come from PlatformIO's registry or Teensyduino, pinned in `platformio.ini`.

- **The firmware's headers are included in quotes, by their path from `src/`**, as `#include "drivers/lighting.h"`. A `.cpp` file includes the header of the same name by name. A library's header and a system header stand in angle brackets.
- **Every build reaches `src/` by its path.** The firmware builds it as its source. The computer tests build it with `test_build_src`, and `build_src_filter` in `[env:computer]` names the files that build without the Teensy, so a new file that does is added there. The same filter takes `analysis/` with `+<../analysis/>`. The test image and the bench programs take it as the library `firmware` through `firmware=symlink://${PROJECT_DIR}/../../src`. [`tools/firmware-src.py`](tools/firmware-src.py) gives that library every file but `main.cpp`, and a bench program names the files it needs in `custom_firmware_src`.
- **Every Teensy project takes [`teensy41.ini`](teensy41.ini)**, the firmware, the test image and each bench program. Its `[platformio]` section reads the file with `extra_configs`, `[paths] firmware` names the way from the project to `firmware/`, and its env extends `teensy41`. A project with further `extra_scripts` lists `${teensy41.extra_scripts}` among them, so the Arcade still lets go of the port for the upload.
- **The Arcade in `tools/arcade/` builds `src/` with Emscripten** from [`sim/`](sim/), which CMake drives. `sim/CMakeLists.txt` names the files of `src/` it takes, and a quoted include finds `sim/fakes` first, so `sim/fakes/drivers/ws2812-flexio2.h` keeps the frames where the browser reads them. Its `Arduino.h`, `IntervalTimer.h` and `core/task-lock.h` are the computer tests' fakes, and `sim/simulator.cpp` sets `GPT2_CNT` and `fakeMillis` before every pass. FastLED's WebAssembly header declares `millis()` with C linkage, so `sim/fakes/Arduino.h` declares it that way and `sim/fastled-platform.cpp` defines it. `sim/fakes/drivers/display.h` keeps the screen's pixels where the browser reads them. `sim/screen-simulator.cpp` answers the touch driver's reads on the computer tests' fake I²C bus with the finger the browser reports. It runs the screen component in every pass. Its scene `host` runs the firmware's game host and its screens through `sim/host-simulator.cpp`, as `main.cpp` starts them, with the boot film the config sets. The host lists the games of `src/game/games.cpp` and the card games in `/games`, which the Arcade fills from `games/` and from the loader test's games in `tests/test_game-loader/`. The video player, the sea lion and the bumpers are among the host's components. Stand-ins publish the drivers' events a click in the Arcade sets off, and a bumper's contact pulls its coil while a game runs. Its class `MenuStandIn` gives the gallery's scenes of a running game the host's menu, through `src/host/screen-access.h`. `sim/view-gallery.cpp` fills every view of `src/host/views/` with made-up data for the Arcade, and each press leads to the view the host would show next. `sim/layout-simulator.cpp` hands the Arcade the host's layout files and reads an edited text in place of one. It gives the places of the widgets a view built from a file and the JSON Schema the slide reader's tables make. The gallery's scene `game-slide` shows a slide of a game outside the firmware, which the loader read with the game, with the values the Arcade hands over. `sim/game-schema.cpp` gives the JSON Schema of a game's files from the loader's tables of their keys. `sim/game-check.cpp` reads a game's files the browser hands over with the loader and checks the game with the interpreter against the config's lamps, and gives every mistake, every warning of the rule analysis and the definition as the rules the Arcade draws. Its `playGame()` plays the game with random events. `sim/rule-trace.cpp` watches the interpreter of the game the host runs and hands the Studio each step of its rules with the handlers that ran, and starts the running game from a ball and values. `sim/video-simulator.cpp` runs the video player with the file system, the storage service and the sounds over a card that holds the files the browser hands over. The sounds run on `sim/fakes/drivers/audio.h`, which plays the files on the driver's real channels at the clock's pace and keeps each start, stop, end and change of volume as a command, which the Arcade plays through Web Audio from its copy of the card. `sim/CMakeLists.txt` takes every `.cpp` of `src/host/`, of `src/host/views/`, of `src/game/rules/` with their folders, of `analysis/` and every font of `src/components/fonts/`, so a new view or rule needs no entry. LVGL builds at the version `platformio.ini` pins, with `include/lv_conf.h`.
- **A fake for the computer tests stands at the path of the header it replaces**, below `tests/fakes/`, such as `tests/fakes/drivers/lighting.h`. The computer build looks up quoted headers in `tests/fakes` first.
- **A helper that several test programs need stands in a shared header.** The computer tests take theirs from `tests/support/`, as `#include "tests/support/machine-log.h"`, and the test image from `tests/teensy/include/`. A helper is shared only where every program that takes it still checks the same.

## Structure

- **Fixed-width integers** such as `uint32_t`, `constexpr` instead of `#define`, `enum class` instead of a plain `enum`.
- **No number without a name.** A constant names the design document, the model figure or the datasheet page it comes from.
- **A constant is a `constexpr`, never a `#define`.** `#define` is kept for build switches such as `DEBUG` and for macros such as `DEBUG_LOG()`. A `constexpr` has a type and stays inside its file or class.
- **Constants stand at the top.** A constant only one `.cpp` file uses stands right below its includes. A constant of a class's interface stands at the top of the class in its header.
- **No pin number is typed into the code.** The pins come from `src/core/pins.h`, which [`tools/pins.py`](tools/pins.py) generates from [`docs/pin-assignment.md`](../docs/pin-assignment.md) before every build, so the code and the allocation cannot disagree. A new signal of the table gets its constant in `tools/pins.py`, and the build fails without it.
- **Only a driver touches its hardware.** Registers and pins belong to the driver that owns them, and everything above it goes through the driver's interface.
- **A library is used through its API.** Code never reaches past a library into its internals, whether registers, private members or raw sectors. A problem is solved with the library's settings and its correct use first.
- **ArduinoJson is included through [`src/core/json.h`](src/core/json.h)**, which holds its settings. Files that include it share its code, so a file that set it apart would break the others' documents.
- **No exceptions and no RTTI**, built with `-fno-exceptions` and `-fno-rtti`. A failure is a return value, and every return value of a call that reaches hardware is checked.
- **The firmware's version stands in [`src/core/version.h`](src/core/version.h)** and is raised by hand with every release build that goes into the machine. The log writes it at every start. [`tools/firmware-commit.py`](tools/firmware-commit.py) writes the commit into `src/core/firmware-commit.h` before every build of the firmware. Git ignores the header.
- **`src/` takes nothing from `gist/`.** A gist is a note to read. Code in `src/` neither includes a gist nor copies one.
- **A gist is deleted once its driver stands as code** and holds nothing that the code and the documents lack. Every reference to it then points to the code.

## Comments and names

- **A public member's comment states its contract.** The contract is what a caller sees: what the member does, what it needs and what it returns. What happens inside is written in the `.cpp`, at the code that does it. "Attaches the pin with the SER0049's range, sets no pulse" on `ServoDriver::begin()` describes the inside and goes into `servo-driver.cpp`.
- **Inside a function, a comment says why.** A register value names its datasheet section.
- **A comment on a declaration is a Doxygen comment with `///`**, so an IDE shows it on hover and while a call is typed. Its first line is one full sentence saying what the member does. The behavior a caller sees follows after an empty `///` line. A parameter gets `@param` with its name and a full sentence where its name and type leave something open, such as its range or what happens to it. A parameter whose name and type say everything, such as `const Device& d`, gets no `@param`. A returned value gets `@return` where its meaning is not plain, such as what `false` means. Who may call the member, whether it waits, and remarks that concern no single parameter stand in `@note`. `@p name` marks a parameter inside the text. No other tag is used. Where the meaning of a value is not obvious, an example closes the comment, such as "Pair 0b10 gives the symbol of a 1, then the symbol of a 0."

  ```cpp
  /// Gets a color dimmed by a brightness.
  ///
  /// @param color       The color at full brightness.
  /// @param brightness  Runs from 0 to 255. 0 gives black. 255 gives @p color unchanged.
  /// @return            The dimmed color.
  CRGB dim(CRGB color, uint8_t brightness);
  ```

- **A comment is understood from the member's name and the comment alone.** It presumes no library. "As FastLED's scale8() scales it" sends the reader to FastLED, so the comment states the effect in plain words.
- **The contract names what a caller has to observe.** It names the precondition, such as a call after `begin()`. It says what an input outside its range does and what `false` or a failure value means. It names the task or the interrupt that may call the member, and whether the member waits.
- **A library explains only the job it does.** Why a caller needs something is written at the call site in the caller. Why the LED output's DMA needs interleaved words is written in the lighting driver, where it calls the encoder. The encoder describes only the words it computes.
- **An override documents only what differs from the contract in `Driver`.** `Driver` states once what `begin()` and `failed()` promise. An override's comment adds what this driver does beyond that, such as the cases in which its `begin()` returns `false`.
- **Unit and range live in the name and in a constant.** A quantity carries its unit in its name, such as `pullUs`, `TIMEOUT_MS` or `limitMa`. Its range stands in constants such as `SPEED_MIN_DEG_S` and `SPEED_MAX_DEG_S`. A setting's comment then names only its default and its config key, such as "servo.speed_deg_s's default".
- **A member's comment points into no file under `docs/` or `model/`.** A source stands only beside a number, at the end of its line, as in `// pin-assignment.md: LED chain A` or `// firmware model: t_monitor`, which names the model and the figure and no path.
- **Production code holds no remark about tests.** A comment in `src/` names no test that runs the code and no test that needs it, such as "so the computer tests run it".
- **A name says what the code does and to what.** This holds for a library, a file, a type and a member. `ws2812-color-encoder` names the job and its object. `ws2812-symbols`, `encoding` and `pulses` name a by-product or nothing.
- **A file's opening comment and a `library.json` description say in plain words what the library does for its user.** The first sentence says what the code is and points to no document. A closing line such as "Design: docs/firmware/drivers/servo.md" may name the design document. A mechanism appears only where it explains a benefit to the user: "FlexIO2 times every bit in hardware, so the LEDs show the right colors however busy the processor is."
- **"Its own" and "on its own" are never written**, in a comment, a name or a description. The noun alone says it.

## Code style

The code follows the style of PJRC's Teensy core and of Arduino:

| What | Written as | Example |
|---|---|---|
| Class, struct, enum type | PascalCase | `SolenoidDriver` |
| Function, method, variable, parameter, member | camelCase, members without a prefix | `fire()`, `lastPullUs` |
| Constant, `constexpr`, enumerator, macro | UPPER_CASE | `PULL_US`, `FileStatus::PENDING` |
| File | lowercase with hyphens | `solenoid-driver.cpp` |

```cpp
class SolenoidDriver {
public:
    /// Fires a coil once.
    ///
    /// @param coil  The coil, counted from 0.
    /// @return      False while the coil cools down, true once it fires.
    bool fire(uint8_t coil);

private:
    static constexpr uint32_t PULL_US = 30000;   // the solenoid design's pull time
    uint32_t lastPullUs = 0;
};
```

- Four spaces, no tabs. Lines end at 100 characters.
- Braces open on the line of the statement. `if`, `for` and `while` always take braces.
- `public:` and `private:` stand at the class's indentation.
- A comment inside a function stands with `//` on a separate line above the code it explains. A comment on a declaration takes `///`, as [Comments and names](#comments-and-names) gives. Every comment is written in full, plainly built sentences, as [rule 10](../RULES.md#10-writing-style) asks. Only a comment at the end of a line may be a fragment of a few words, as for a constant's source.
- [`.clang-format`](.clang-format) holds this layout, and CI checks every file of `src/`, `analysis/`, `include/` and `tests/` against it with the clang-format that `.github/workflows/firmware.yml` pins.

## Debug code

Debug code reaches only a debug build. The firmware that runs in the machine is a release build, and a release build is made only on purpose.

| Environment of `platformio.ini` | Builds | Defines |
|---|---|---|
| `debug` | the default under `default_envs`, with the debug code | `DEBUG`, through `build_src_flags` |
| `release` | the firmware for the machine, which every project in CI builds | `NDEBUG`, which removes every `assert()` |

`DEBUG` reaches the firmware's code and none of the libraries, because freertos-teensy names a constant `DEBUG`. `NDEBUG` reaches the libraries as well. A plain `python -m platformio run` or `-t upload` therefore builds the debug firmware, and the release firmware needs `-e release`.

Code that only serves debugging stands under `#if defined(DEBUG)`. Debug output goes through `DEBUG_LOG()` from [`src/logging/debug-log.h`](src/logging/debug-log.h), which the compiler removes without `DEBUG`, so no `Serial.print()` stays behind in the release firmware. The call stands behind `if (false)`, so a variable that only a log line reads raises no warning in the release build.

**No code in `src/` prints to `Serial` directly.** `Serial.printf()` waits for USB once its buffers are full. Two tasks printing at once corrupt its state, since the Teensy core's `usb_serial_write()` takes no lock. `DEBUG_LOG()` puts the line into a buffer. The main loop's `sendDebugLog()` hands USB only what it takes without waiting. Any task may call `DEBUG_LOG()`. In an interrupt the line is dropped and counted, so an interrupt notes an event with `DEBUG_TRACE()` from [`src/logging/debug-trace.h`](src/logging/debug-trace.h), which the main loop turns into a debug line.

**A log line formats no floating-point value.** On the Teensy 4.1 the C library took 200 bytes from the heap for the first two floats a task formatted with `%f`, so a float in a line breaks the rule against dynamic memory after the start. A value is written as an integer in a unit that keeps its digits, such as `%ld` mV, or as the text it was read from, such as a setting from the config file.

The machine's log on the card goes through the [logger](../docs/firmware/logging.md), with `logWarning()` and `logInfo()` from [`src/logging/logger.h`](src/logging/logger.h). A line worth keeping in the machine goes there, such as a setting out of its range or a failure at the start. A debug build shows it on USB as well, also before the log has begun.

**A loop writes one warning for a mistake it finds many times.** A loop over the entries of a setting, such as the lamps or the heights of a group, counts the entries that show the mistake and writes one warning after the loop, with the count and the first entry. The screen shows the first 16 warnings since the start, so a warning for each lamp would crowd out every other.

**Every refusal shows in a debug build.** A function that rejects its input or fails returns its error, and in a debug build it also names the refusal and its reason through `DEBUG_LOG()`. A silent `false` costs a search. `assert()` is kept for what can never happen, since a test that provokes a refusal has to run on.

## Tools

- **Warnings are errors for the firmware's code**, with `-Wall -Wextra -Werror` in `build_src_flags`. [`tools/quiet-libraries.py`](tools/quiet-libraries.py) hands those flags to `src/` where a project takes it as a library and to the tests as well, and compiles the other libraries and the Teensy core with `-w`, so a build reports only the warnings in the firmware's code.
- **clang-tidy checks the code in CI** with the checks [`.clang-tidy`](.clang-tidy) names, and any finding in `src/`, `analysis/` or `include/` fails the run. [`tools/tidy.py`](tools/tidy.py) runs it on the release build's compile commands and gives the files of `analysis/` the interpreter's, `--fix` applies the fixes it offers. A finding that is wrong for this code is silenced at its line with `// NOLINT(<check>)` and the reason.
- **Every dependency is pinned** to an exact version or commit.
- **The parser of a game file's expressions is generated from its grammar.** [`tools/grammar.py`](tools/grammar.py) runs GNU Bison on `src/game/rules/expressions/expression.y` and writes `expression-parser.cpp` and `expression-parser.h` beside it. Both are checked in, since a Windows machine builds the firmware without Bison. On Windows the script runs Bison through WSL. A change to the grammar is followed by a run of the script. CI fails where the files differ from the grammar.
