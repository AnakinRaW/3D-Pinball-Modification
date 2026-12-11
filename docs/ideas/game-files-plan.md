# Game files: plan

The work comes in two stages. The first stage builds the light shows from `.lights` files and the slides on the screen through LVGL. It ends with the host's screens drawn from files and with an editor for such files in the Arcade. Complete games in `game.yml` follow in the second stage, later. [`game-files.md`](../firmware/game-files.md) gives the game files, the host's layouts and the classes. Each piece comes with computer tests and its rows in [`testing.md`](../firmware/testing.md).

## Stage 1: shows and slides

Every step of this stage stands as code. The pieces needed only code that existed before them: `Layer`, the lamps with [`since()`](../../firmware/src/components/lamps.h), the screen, the picture memory, the video player, the storage driver and the host's views.

### Step 1: the YAML tree and the lamp names

`YamlTree` holds a parsed YAML file in memory the caller hands it. Every entry gives its name, its text, its line and its column. libyaml takes its memory from the heap during each parse, which `firmware/CLAUDE.md` allows during the start and when the host switches games.

The config names each lamp and the machine's groups. A show names its lamps, so the names come before the show player.

### Step 2: the show player

The show player reads a `.lights` file into a `YamlTree` and plays it on one layer. A higher track covers a lower one. Where an effect of a higher track ends, the lower track shows again as though it had run the whole time. A lamp name the config does not know is an error with the file, the line and the column. The Arcade's Studio plays the same shows through the firmware's WebAssembly module.

### Step 3: the slides

The slide class builds LVGL objects from a list of widgets. [`slide-test.md`](slide-test.md) plans it with a test in the Arcade. The widgets and the class serve the host's screens as well. The class therefore builds into any object it is handed and leaves deleting what it built to its caller.

### Step 4: the first host layout

The view [`notice-view`](../../firmware/src/host/views/notice-view.h) reports the faults the machine found at its start. It takes its layout from the file `notice-view.yml` in `firmware/src/resources/views/`. The file holds the widgets with their places and their parameters. [`game-files.md`](../firmware/game-files.md#screen) gives the widgets a host's file may hold. The view's class keeps what the view does. It fills the named widgets and turns each press into its action.

The build embeds the file unchanged in the flash. At start-up the host reads it into a `YamlTree`. The slide reader of [`slide-test.md`](slide-test.md#step-4-the-slide-reader) fills the widgets from the tree. The slide class builds them. A computer test reads every embedded file in the same way and fails on any error. A broken layout therefore never reaches a build that CI passes.

The Arcade's Screens tab shows the view from the file. The Arcade reads the file from the repository and builds the view again after each change, without a build.

Reading the host's layouts at start-up has a budget of 200 ms. The test `start-up.layouts` reads all 34 layouts with their 51,433 bytes in 131.7 ms on the Teensy. The card takes 31.6 ms of that, and up to 40.5 ms in other runs. The start asks it once for each of the 12 directories above the layouts, and for a file only below a directory the card holds. Parsing the files takes 62.0 ms, and filling the widgets takes 33.1 ms. Moving libyaml's code and the tree's into ITCM saves 23.5 ms of the parsing and takes a further 32 KB of RAM1, more than the start-up time is worth.

### Step 5: the editor in the Arcade

The Arcade gets an editor for the host's layouts and the game's slides. The widget classes produce the part of the JSON Schema that covers the widgets.

The editor starts as the text of a file beside the screen. The text takes the schema for its completion and its errors. The screen is the firmware's WebAssembly module. It builds the slide or the view from the text after each change. The slide reader's errors stand beside their lines.

The editor then grows a palette of the widgets, a tree of the file and a panel with the parameters of the selected widget. The schema gives the panel its fields. A widget moves and changes its size under the mouse. Undo takes a change back. A click on the screen selects the widget in the text. The editor writes the file in the repository through the Arcade's development server. The text stays the source of what the screen shows.

### Step 6: the host's other views

The host's other views take their layouts from files, as the notice did in [step 4](#step-4-the-first-host-layout). They go one view at a time, in the order `machine-views`, `settings-views`, `name-views`, `stage-views` and `game-views`. `repeat` builds an entry for each item the host hands over, such as a tile for each device or a row for each ball sensor. Three widgets follow the finger: the ring of game cards, the menu at the right edge and the mark of the touch calibration. C++ draws them. The file places them and sets their parameters. The game choice and the menu come last, since they need those widgets.

## Stage 2: complete games

### Step 1: classes that need no game or host code

The classes of this step stand as code in [`firmware/src/game/rules/`](../../firmware/src/game/rules/). The storage driver lists a directory.

1. Expressions: a compiler from text such as `"lanes == 3"` and from action lines such as `score += jackpot` to bytecode, and an evaluator on whole numbers with a fixed stack. Names resolve to indices into the tables of variables, event fields and component states. A parser generator builds the compiler's parser from the grammar of expressions and action lines, which stands beside the code.
2. The variable store: the variables in a fixed table with a value for each of up to four players, the scopes `player`, `ball`, `game` and `machine`, the multiplier under `times`, a generator with a seed, the `machine` variables read and written through the file system, and an LVGL subject for each bound variable. A player change swaps the values the subjects show.
3. The scheduler: a queue for the events the objects raise, the timers ordered by their due time, and both merged with the pinball events by time.
4. The rule classes: timer with tick and its changes, hurry-up, counter, accrual, sequence, shot, shot group and award list. Each takes events and the time and raises an event. Each keeps one state for each player.
5. A directory listing in the storage driver, so the host finds `/games/*/game.yml`.

### Step 2: the game abstraction in code

`Game`, `Mode`, `ModeStack` and `Machine` stand as code in `firmware/src/game/`, and the host in `firmware/src/host/`. A game gives its cover, its number of players and each player's score, as [what the host expects of a game](../firmware/game-abstraction.md#what-the-host-expects-of-a-game) sets out. The event types carry fixed numbers, which replays and the Arcade share.

The host takes the work every game shares:

- At power-up it shows the game choice, with the built-in game as the first card. A single game starts at once. Without a card, a warning shows and the built-in game starts.
- After every game it asks each player for a name. The host then compares every score with the game's list and writes `highscores.yml`. Without a card, the built-in game's list stays in RAM until power-off.
- A swipe from the right edge opens its menu.

### Step 3: the game interpreter

`GameInterpreter` runs every game from its definition, and `InterpretedMode` runs each mode. A built-in game is a function that fills the definition and no class. Both stand as code in [`firmware/src/game/rules/interpreter/`](../../firmware/src/game/rules/interpreter/). This covers the phases, the modes with their handlers, `take` and the actions, the file of the machine variables, and a builder that assembles a game in C++, such as `mode(JACKPOT).priority(30).on(EventType::SEA_LION_SHOT, {...})`. The builder takes modes, objects, events and colors as typed names, so a misspelled one fails to compile. Variables, lamps and the action lines stay text, since the lamps come from the machine config. The builder writes every name as text into the definition, and the host checks them when it starts, so a game built in C++ passes the same check as a file. A computer test checks every built-in game against the machine config the firmware carries.

The players take turns ball by ball, with the actions `player.add`, `ball.end` and `extra_ball`, and a bonus mode runs between a ball's end and the next ball. Once the drain component exists as code, a game answers its `ball_drained` with `ball.end`. A mode's show comes from the loader, which reads the show files. Combos, buttons, choices, the settings and the states of the scoop and the drain wait for their components.

### Step 4: the first game

Free play is the built-in game and the first game built with the builder. Its definition stands in [`free-play.cpp`](../../firmware/src/game/free-play.cpp). `GameInterpreter` runs it on the Teensy, in the computer tests and in the Arcade. Replays record it.

### Step 5: the loader

The loader reads `game.yml` and the files in `modes/` and fills the definition the interpreter runs. It stands as code in [`firmware/src/game/rules/loader/`](../../firmware/src/game/rules/loader/). A game with one error does not start, and every error names the file, the line and the column. The host lists the games on the card. They share one interpreter in the PSRAM, which reads a game's files again whenever another game was read after it. Free play stands again as game files in the loader's computer test, and a replay reaches the same scores, players and modes with the C++ game and with the files.

A game on the card reads the slides its modes name from `slides/` while the loader reads it. Those slides take the place of the slides of the game read before. The loader checks every key against tables that hold what each key takes. The Arcade's WebAssembly module writes the JSON Schema of `game.yml` and of a mode's file from the same tables.

### Step 6: the Arcade

The Arcade lists the games of the card, the firmware and the repository, in [`games.ts`](../../tools/arcade/src/model/games.ts). The firmware's loader and the interpreter's check read each game's files in the Arcade's WebAssembly module. The launch card lists every mistake with its file, its line and its column, and Rules draws the game's modes, objects and handlers from the definition. `npm run check-game` runs the same check in Node.js.

### Step 7: the bench

The test `game-host.timing` measures the time an event takes, the time a pass takes and the time a game takes to load, on a game with two modes, a slide and five rule objects. The game loads in 114.5 ms. An event takes 179 µs on average and 396 µs at most, and a pass takes 1 µs on average and 111 µs at most. The test `start-up.layouts` measures the time the start-up takes to read the host's layouts, which [step 4](#step-4-the-first-host-layout) gives.

## Open

1. Do games written in C++ stay beside `game.yml`? The `Game` interface takes both, and the first game exists in both forms after step 5.
2. Is the built-in game a `game.yml` with its pictures and sounds in the flash, which the same loader reads, or a game built in C++ with the builder? The file keeps one check for every game and leaves no game in C++. Each full-screen picture costs 153.6 KB of flash.
3. Does a rule the classes cannot express get a new class in the firmware, which serves every game after one build, or a script mode, which needs no build? A video minigame is such a rule. Its input is the touch screen alone, since the toggle switch sits too far from the flippers for quick play.

## Deferred

A Python step that translates `game.yml` into C++ pays off only if several games are built before the loader exists.

A step of the build that translates the host's layouts into C++ pays off only if reading them at start-up takes longer on the Teensy than the [budget](#step-4-the-first-host-layout) allows. It would produce the widgets the slide reader fills, so the files and the editor stay as they are.
