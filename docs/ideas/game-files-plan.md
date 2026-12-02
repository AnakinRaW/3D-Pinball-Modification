# Game files: plan

The work comes in two stages. The first stage builds the light shows from `.lights` files and the slides on the screen through LVGL. It ends with the first of the host's screens drawn from a file and with an editor for such files in the Arcade. Complete games in `game.yml` follow in the second stage, later, together with the host's other screens. [`game-files.md`](../firmware/game-files.md) gives the game files, the host's layouts and the classes. Each piece comes with computer tests and its rows in [`testing.md`](../firmware/testing.md).

## Stage 1: shows and slides

The pieces of this stage need only code that exists: `Layer`, the lamps with [`since()`](../../firmware/src/components/lamps.h), the screen, the picture memory, the video player, the storage driver and the host's views.

### Step 1: the YAML tree and the lamp names

`YamlTree` holds a parsed YAML file in memory its user gives. Every entry gives its name, its text, its line and its column. libyaml takes its memory from the heap during each parse, which `firmware/CLAUDE.md` allows during the start and when the host switches games.

The config names each lamp and the machine's groups. A show names its lamps, so the names come before the show player.

### Step 2: the show player

The show player reads a `.lights` file into a `YamlTree` and plays its tracks on one layer with `since()`. A higher track covers a lower one. When an effect of a higher track ends, the player starts the lower track's effect again and dates it back with `since()` to the moment it first began, so a pulse or a run goes on in step. A restored `fade()` starts from the color the lamp shows at that moment. A lamp name the config does not know is an error with the file, the line and the column. The Arcade's Studio plays the same shows through the firmware's WebAssembly module.

### Step 3: the slides

The slide class builds LVGL objects from a list of widgets. [`slide-test.md`](slide-test.md) plans it with a test in the Arcade. The widgets and the class serve the host's screens as well. The class therefore builds into any object it is handed and leaves deleting what it built to its caller.

### Step 4: the first host layout

The view [`notice-view`](../../firmware/src/host/views/notice-view.h) reports the faults the machine found at its start. It takes its layout from the file `notice-view.yml` beside its class. The file holds the widgets with their places and their parameters, from the widgets [`game-files.md`](../firmware/game-files.md#screen) gives the host. The view's class keeps what the view does. It fills the named widgets and turns each press into its action.

The build embeds the file unchanged in the flash. At start-up the host reads it into a `YamlTree`. The slide reader of [`slide-test.md`](slide-test.md#step-4-the-slide-reader) fills the widgets from the tree. The slide class builds them. A computer test reads every embedded file in the same way and fails on any error. A broken layout therefore never reaches a build that CI passes.

The Arcade's Screens tab shows the view from the file. A comparison in the WebAssembly module holds the pixels of the view from the file equal to those of the C++ view it replaces. The Arcade reads the file from the repository and builds the view again after each change, without a build.

Reading the host's layouts at start-up has a budget of 100 ms. On the Teensy, 64 KB of sample YAML took 144–172 ms before lazy formatting, exceeding that budget in this stress case. The expected 20–28 KB of host layouts is estimated at 45–75 ms at that rate. A variant that formats an entry's name only when reporting an error took 1.70 ms/KB cold and 1.15 ms/KB warm, compared with 2.68 and 2.23 ms/KB before the change; libyaml alone took 0.58 ms/KB. That puts the expected host layouts at 23–48 ms with lazy formatting. The first real embedded layouts will be measured on the Teensy; a build step that translates them into C++ stays deferred unless they exceed the budget.

### Step 5: the editor in the Arcade

The Arcade gets an editor for the host's layouts and the game's slides. The widget classes produce the part of the JSON Schema that covers the widgets.

The editor starts as the text of a file beside the screen. The text takes the schema for its completion and its errors. The screen is the firmware's WebAssembly module. It builds the slide or the view from the text after each change. The slide reader's errors stand beside their lines.

The editor then grows a palette of the widgets, a tree of the file and a panel with the parameters of the selected widget. The schema gives the panel its fields. A widget moves and changes its size under the mouse. Undo takes a change back. A click on the screen selects the widget in the text. The editor writes the file in the repository through the Arcade's development server. The text stays the source of what the screen shows.

## Stage 2: complete games

### Step 1: classes that need no game or host code

1. Expressions: a compiler from text such as `"lanes == 3"` and from action lines such as `score += jackpot` to bytecode, and an evaluator on whole numbers with a fixed stack. Names resolve to indices into the tables of variables, event fields and component states. The compiler's grammar for expressions and action lines is written down in EBNF beside its code.
2. The variable store: the variables in a fixed table with a value for each of up to four players, the scopes `player`, `ball`, `game` and `machine`, the multiplier under `times`, a generator with a seed, the `machine` variables read and written through the file system, and an LVGL subject for each bound variable. A player change swaps the values the subjects show.
3. The scheduler: a queue for the events the objects raise, the timers ordered by their due time, and both merged with the pinball events by time.
4. The rule classes: timer with tick and its changes, hurry-up, counter, accrual, sequence, shot, shot group and award list. Each takes events and the time and raises an event. Each keeps one state for each player.
5. A directory listing in the storage driver, so the host finds `/games/*/game.yml`.

### Step 2: the game abstraction in code

`Game`, `Mode`, `ModeStack`, `Machine` and the host move from [`firmware/gist/game-abstraction.cpp`](../../firmware/gist/game-abstraction.cpp) into `firmware/src/game/`. A game gives its cover, its number of players and each player's score, as [what the host expects of a game](../firmware/game-abstraction.md#what-the-host-expects-of-a-game) sets out. The event types get fixed numbers, which replays and the Arcade share.

The host takes the work every game shares:

- At power-up it shows the game choice, with the built-in game as the first card. A single game starts at once. Without a card, a warning shows and the built-in game starts.
- After every game it asks each player for a name. The host then compares every score with the game's list and writes `highscores.yml`. Without a card, the built-in game's list stays in RAM until power-off.
- A swipe from the right edge opens its menu.

The host's other views take their layouts from files, as the report did in the [first stage](#step-4-the-first-host-layout). They go one view at a time, in the order `machine-views`, `settings-views`, `name-views`, `stage-views` and `game-views`. The comparison in the WebAssembly module holds each to the pixels of its C++ view. The ring of game cards, the menu at the right edge and the mark of the touch calibration become widgets of the host. C++ draws each of them and follows the finger. The file places it and sets its parameters. `repeat` builds an entry for each item the host hands over, such as a card for each game or a row for each ball sensor. The game choice and the menu come last, since they need those widgets.

### Step 3: the game interpreter

`RuleGame` runs a game from the objects, and `RuleMode` runs each mode. This covers the phases, the modes with their handlers, `take` and the actions, and a builder that assembles a game in C++, such as `mode("jackpot").priority(30).on("ball_in_scoop", {...})`. Names stay text and are checked when the game starts, so a game built in C++ passes the same check as a file. The ball's classes follow once the drain component exists as code: the turns of the players, `ball.end` with the bonus, `extra_ball` and `player.add`.

### Step 4: the first game

The first game is built with the builder. It runs in the computer tests and in the Arcade, and replays record it.

### Step 5: the loader

The loader reads `game.yml`, the files in `modes/` and the files in `slides/` into a second `YamlTree`, creates the objects from it and checks all files before the game starts. A game with one error does not start, and every error names the file, the line and the column. It takes the slides through the slide reader. The classes of the rules produce the rest of the JSON Schema. The host lists the games on the card. The first game is written again as `game.yml`. Replays then have to reach the same score and the same modes with the C++ game and with the file.

### Step 6: the Arcade

The Arcade lists the games of the card, the firmware and the repository, and reads each file's title and top-level keys, in [`games.ts`](../../tools/arcade/src/model/games.ts). Showing the loader's errors and drawing a game's rules from the file remain. The loader also runs on the computer as a command in Node.js on the same WebAssembly module.

### Step 7: the bench

A test on the Teensy measures the time an event takes, the time a pass takes, the time a game takes to load and the time the start-up takes to read the host's layouts.

## Open

1. Do games written in C++ stay beside `game.yml`? The `Game` interface takes both, and the first game exists in both forms after step 5.
2. Is the built-in game a `game.yml` with its pictures and sounds in the flash, which the same loader reads, or a game built in C++ with the builder? The file keeps one check for every game and leaves no game in C++. Each full-screen picture costs 153.6 KB of flash.
3. Does a rule the classes cannot express get a new class in the firmware, which serves every game after one build, or a script mode, which needs no build? A video minigame is such a rule. Its input is the touch screen alone, since the toggle switch sits too far from the flippers for quick play.

## Deferred

A Python step that translates `game.yml` into C++ pays off only if several games are built before the loader exists.

A step of the build that translates the host's layouts into C++ pays off only if reading them at start-up takes longer on the Teensy than the [budget](#step-4-the-first-host-layout) allows. It would produce the widgets the slide reader fills, so the files and the editor stay as they are.
