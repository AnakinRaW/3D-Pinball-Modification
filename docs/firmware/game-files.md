# Game files

A game is either written in C++ against the [game abstraction](game-abstraction.md) or described in the file `game.yml` on the SD card. A game in `game.yml` needs no C++ and no firmware build. The firmware runs it with C++ classes for the rules that many games share, such as a timer, a counter or a shot. Each entry of the file creates an object of one of these classes and gives it its values: what a lane is worth, how long the ball save lasts, which lamps blink and which video plays.

A game described in `game.yml` becomes a `Game` with its `Mode`s, so the host, the mode stack and the components run it as they run any game. Each class's interface mirrors its entry one to one, so a game assembled in C++ from the classes and a game read from the file are the same objects. A game is its definition. [`GameBuilder`](../../firmware/src/game/rules/interpreter/game-builder.h) fills one in C++ entry by entry, and [`GameInterpreter`](../../firmware/src/game/rules/interpreter/game-interpreter.h) runs every game from its definition.

## A game on the card

A game lies in `/games/<id>`, with `game.yml` at its top. Each mode is a file in `modes/`, and the file's name is the mode's name, such as `modes/jackpot.yml`. Each slide is a file in `slides/` in the same way. Its sounds lie in `audio/`, its videos in `video/`, its light shows in `lights/` and its pictures in `pictures/`. The id is the directory's name.

`game.yml` opens with the format's version, `format: 1`, the game's version and its title. The game's version, such as `version: 1.2.0`, rises by hand with every change to the game and is independent of the firmware's. The Arcade compares it part by part as numbers with the version on the machine's card and offers the update when the repository's is higher. `players` gives the most players the game allows, at most four. `balls` gives the balls each player plays. `game.yml` also holds the variables, the groups, the shots, the combos, the settings and the phases. A picture `thumbnail.png` beside `game.yml` is the game's cover in the [game choice](../../firmware/src/host/views/games-view.h). The host shows the `thumbnail.img` that [`tools/picture.py`](../../tools/picture.py) writes from it. Without a cover, the card shows the title alone. A silent video `video/preview.rgb` of 220 × 64 pixels is the game's preview, which plays on the cover. [Pictures, videos and sounds](../../assets/media.md#videos) gives how a video is made.

## Phases

A game runs through the phases of the [game lifecycle](game-abstraction.md#game-lifecycle). `intro` and `post_game` each hold actions under `do` and a condition under `done_when`. The actions run when the phase begins. The phase ends once the condition holds. Play ends after the last ball of the last player.

## Variables

A variable is a number the game keeps, such as the score. Its scope sets who owns the number and when it returns to its start value. A `player` variable gives each player a number for the whole game, such as the score. A `ball` variable gives each player a number that returns to its start value at every ball, such as the lanes of this ball. A `game` variable is one number that all players share. A `machine` variable keeps its number after power-off, such as the count of games played. The machine variables of a game stand in `/games/<id>/machine.yml`, which the game reads when it is chosen and writes in `end()`. A machine variable with a `title`, such as `title: Games played`, shows under it on the page of the game's statistics on the host.

A variable can hold a list of numbers of a fixed `size`, such as one entry for each hero of a game. `heroes[i]` reads or changes one entry. `sum(heroes)` adds the entries up. `count(heroes)` counts the entries that are not zero. `find(heroes, 0)` gives the index of the first entry that holds 0, or -1 where none does, such as for the next hero not yet played. The size is fixed, so every expression still ends after a fixed number of steps. A constant index outside the list is an error of the loader. A computed index outside the list stops at the first or the last entry.

`champions` turns player variables into champion categories with a title each, such as `sea_lion_shots: Sea Lion Spinner`.

A variable can name a second variable under `times` as its multiplier. Every addition to the first variable is then multiplied by the second one's value. With a multiplier at 3, a lane worth 100 points adds 300 to the score.

## Modes

A mode names its priority. It starts on the events under `start_on` and stops on those under `stop_on`, after `timeout`, or with the action `stop`. A mode with `runs: play` runs for the whole of Play. Every other mode stops when a ball ends. The mode with priority 0 is the base mode.

What a mode shows lies on its layer and ends with it. A mode holds the objects of its rules, such as its timers and counters. They start afresh with the mode and keep one state for each player. Two modes may each hold an object of one name, such as a timer `check`. A name in a mode's lines names that mode's object first, then the one object of that name in the game. A name such as `ramps.check` names the object `check` of the mode `ramps`. Only the state of the player up changes. The time of an object stands still while its player is not up, so a timer runs on from where it stood once its player is up again.

A mode raises `mode.<name>.started` as it starts, which its own handlers take, such as to start a timer. Its timeout is a timer under the mode's name, so `timer.add <name> 5s` gives the mode more time and `timer.<name>.remaining` reads what is left. A mode ends as completed or as failed. It completes once the condition under `done_when` holds. It fails when its timeout runs out, when `stop` ends it or when its ball ends. On its end it raises `mode.<name>.completed` or `mode.<name>.failed`. For each player the game counts how often a mode was played and completed, as `mode.<name>.played` and `mode.<name>.completed`. With `once: game`, a mode starts at most once for each player and game. A mode can name its `group`, such as `missions`. `completed(missions)` then counts the missions a player has completed, so a final mode can start once all of them are done. `start missions 2` starts the mission at place 2 of the group, counted from 0 in the order of the modes' names. A place outside the group starts no mode.

A mode can let a variable fall over a time, as a hurry-up does. `hurry: {jackpot: {from: 50000, to: 10000, over: 20s}}` sets `jackpot` to 50 000 when the mode starts and lowers it evenly to 10 000 over 20 s. The value falls in steps of 100 ms, so the value an event reads follows from the event's time. It raises `hurry.<name>.done` once it reaches its end value. `from` can be an expression, such as `from: base_jackpot * 2`, whose value the mode reads as it starts.

## Players and balls

Up to four players take turns. The action `player.add` adds a player while the first player's first ball runs. The action `ball.end` ends a ball. Every mode without `runs: play` then stops. The mode with `kind: bonus` then starts, and the game raises `ball.ended`, on which the bonus mode counts the ball's bonus. The next ball waits until the bonus mode ends by its `timeout`, its `done_when` or the action `stop`. No mode starts while it runs. The action `extra_ball` gives the player up a further ball, which comes before the next player's. The first player's next ball follows the last player's, and Play ends after the last player's last ball.

The balls in play are the balls the store of the [drain](components/drain.md) lacks, so a ball in the plunger lane is in play. The count follows the balls the store reports. A released ball comes into play when it leaves the store. `ball.launched` is raised at the first top lane a ball passes after its release. A drained ball leaves play once it reaches the store. A ball resting in the [scoop](components/scoop.md) counts as locked. The action `ball.add` releases a further ball from the store into the plunger lane. A player's ball ends once no ball is left in play. A rule that answers `ball_drained` with `ball.add` keeps the ball going. A ball save is a mode with such a rule and a timeout. `multiball.started` is raised when a second ball comes into play. `multiball.ended` is raised when only one is left. The machine holds two balls, so a multiball has two. The action `scoop.eject` kicks the scoop's ball out. A ball that rests a second in the scoop is kicked out as well, unless a choice is open. An expression reads `balls.in_play` and `scoop.holding`.

## Events

`game.yml` names a pinball event by its type in lowercase, such as `top_lane_passed`. `ramp_passed` is a ball through a ramp, its source the ramp from 1 to 3 from the left: green, blue and red. `bumper_hit` is a ball that fired a bumper, its source the bumper from 1 to 3. `bell_hit` and `target_hit` are a ball that hit a bell or a stand-up target, the bells numbered 1 and 2 and the targets 1 on the left and 2 on the right. `inlane_passed` is a ball through an inlane, its source the inlane from 1 to 4 from the left. `orbit_passed` is a ball through the orbit. A source after a colon narrows it to one source, such as `screen_tapped:1`. A condition in braces after the event lets a handler, a start or a stop take the event only while the condition holds, such as `ball.ended{ball == 1}`. Two handlers of one mode can therefore take one event under different conditions. The objects raise further events named after them, such as `timer.<name>.done`. Play raises `play.started` as it begins, which a mode can start on. The action `raise jackpot_lit` raises an event the game names, such as for one mode to tell another. A value after the name, as in `raise jackpot_lit 5`, reaches the handlers as `event.value`. The name holds letters, digits and underscores and names no pinball event. A mode's handlers run actions for an event. With `take: true`, the event goes no further down the mode stack.

## Conditions and values

A condition or a computed value is an expression in a short language of whole numbers, variables, arithmetic and comparisons. The language has no loops, so every expression ends after a fixed number of steps. An expression reads the variables, the event and the states of the components, such as `scoop.holding`. `random(1, 6)` draws a whole number from a generator whose seed the game draws at its start. A game assembled in C++ passes its conditions as the same expression text.

A name in an expression consists of letters, digits and underscores, and its parts join with dots. A hyphen stands for minus. A comparison gives 1 or 0. A value of 0 counts as false and any other as true. `and`, `or` and `not` combine conditions. `not` binds weaker than a comparison, so `not lanes == 3` reads as `not (lanes == 3)`. `min`, `max` and `abs` work on values. A number may carry the unit `ms`, `s` or `min`, which gives milliseconds: `2s` reads as 2000 and `2min` as 120 000. A time in a key takes the same units. A number has 64 bits, so a score reaches billions. Every operation stops at the range of a 64-bit number instead of wrapping around. A division by 0 gives 0. GNU Bison generates the compiler's parser from the grammar in [`expression.y`](../../firmware/src/game/rules/expressions/expression.y).

## Actions

A handler lists actions, one to a line. An action changes a variable with `=`, `+=` or `-=`, such as `score += jackpot`, or names a command with its arguments, such as `start jackpot` or `sound jackpot.wav`. The loader compiles each line like an expression. Actions under `after 1500ms:` run later. They belong to the mode and end with it.

## Time

The rules read the time from the events, and the timers run on that time. The outcome of a game therefore depends on the events and their times alone. With the generator's seed recorded, a replay reaches the same score.

## Timers

A timer counts down from its time and raises `timer.<name>.done` when it runs out, such as the time limit of a mode. `timers` names each timer with its time. A timer with a tick also raises `timer.<name>.tick` at that interval, carrying the milliseconds left. No tick comes at the moment it runs out. The actions start, stop, pause, resume and restart a timer and give it more time or take time away. A timer taken to 0 runs out at once. An expression reads `timer.<name>.remaining`. A timer holds 30 minutes at most.

## Counters

A counter counts events toward a target, such as five hits on a bumper to light the scoop. It raises `counter.<name>.counted` with the count at every event and `counter.<name>.done` at its target. There it starts over at 0 and counts no more until its mode starts again. With `repeat`, it counts on from 0 at once. The target can be an expression, such as `target: lanes_needed + 1`, which the counter reads at every count.

An accrual collects several events in any order, each once, such as each of the three top lanes. It raises `accrual.<name>.advanced` at each new event and `accrual.<name>.done` once it holds all of them. It then starts over as a counter does.

A sequence follows events in a fixed order, each within a set time of the one before, such as the left orbit, then the ramp, then the scoop. It raises `sequence.<name>.advanced` at every step and `sequence.<name>.done` after the last. Both carry the step their event matched as their source, counted from 1. A run whose time runs out raises `sequence.<name>.broken` and starts over. A complete sequence starts over as a counter does.

## Award lists

An award list hands out awards one at a time, such as Extra Ball, 2x Scoring and Light Lock behind the scoop. Each award raises `awards.<name>.given` with the award's number, counted from 0, as its source and its value. `awards.prizes.given:1` therefore takes the second award alone. The list gives its awards in their order, shuffled or by weight. A shuffled list gives no award twice before it has given every one. No round opens with the award that closed the round before. A weighted list draws each award by its weight, as a mystery award does. It never gives the same award twice in a row, unless that award alone has a weight. After the last award the list starts over. A slide reads the award that comes next.

## Lamps

A lamp or a group is named as the [machine config](components/config.md) names it, such as `drain` or `stars`. A strip of the cabinet is named as well: `perimeter_left`, `perimeter_right` and `ceiling`, both perimeters as one `perimeter`, and all three as one `ambient`. The color `rainbow` spreads its colors along the lamps it lights. A game adds groups for its rules under `groups` in `game.yml`. A mode lights lamps with `lamps` for as long as it runs, with a light show from `lights/` under `lights`, or with the action `lamp`. A lamp under `lamps` can name a condition, such as `insert_2: {color: blue, when: rank >= 2}`, and then lights only while the condition holds. A row of lamps that each name a higher value thereby shows a number such as a rank. `effect: blink` or `effect: pulse` moves a lamp over `period`, which is 1s where none is named. A blink shows its color for half the period and the lamps below for the other half, or the second color that `with` names. A pulse fades to `with` and back, or to dark. The color `off` lights a lamp dark and hides the lamps of the modes below.

## Shots

A shot is a place on the playfield the player aims at, such as a bell, a lane, a track or the scoop. `shots` names each shot with the event that hits it and the lamp that marks it. A shot is off, lit or lit in a color. Each mode lights a shot on its layer, and a shot holds the lights of four modes. The light of the mode with the highest priority shows, and a hit collects that one. A shot's light from a mode goes out when the mode ends, and the light of another mode then shows. `unlight` puts out what the mode lit. Each player has a separate state of every shot. The actions `light`, `unlight` and `rove` change it. `rove` moves the lit state within a group of shots to the next shot, on an event or after a time. Every hit raises `shot.<name>.hit`. A hit on a lit shot also raises `shot.<name>.collected` and puts the shot out, unless the shot names `stay`. A group lights or puts out all its shots at once and lights one of its shots that are out at random. It raises `group.<name>.complete` once all its shots are lit and `group.<name>.cleared` once the last lit shot goes out. An expression reads `shot.<name>.lit` and `shot.<name>.ago`, the time since the shot's last hit.

## Combos

A combo is a run of shots, each hit within a set time of the one before. `combos` names each combo with its shots and that time. The shots either follow an order or are any lit shot. The combo counts its run in `combo.<name>.count` and raises `combo.<name>.advanced` at every shot of the run. The event carries the shot's place in the combo as its source, counted from 1. When the time runs out, it raises `combo.<name>.broken` and its count starts over.

## Screen

A slide lists widgets such as labels, pictures and videos, each with its place on the screen. A slide can also hold the [host's controls](host-screens.md#controls), such as its buttons and cards. A widget names its color from the [host's palette](host-screens.md#colors), such as `gold`. A label names one of the host's fonts. A label shows variables in braces, such as `"{score}"`, and follows their changes. A mode names its slide by the file, such as `slide: jackpot.yml`, and the loader takes it from `slides/`. The overlay `slides/overlay.yml` stays over every slide. The background `slides/background.yml` lies behind every slide. A slide is transparent where it has no widget, so the background shows through there. A game takes touches as `screen_tapped` and `screen_held`. A swipe from the right edge belongs to the [host](game-abstraction.md#what-the-host-expects-of-a-game).

The widget `players` shows the players with their scores and + PLAYER, which adds a player as `player.add` does. It takes its widgets from a template, a file in the slide format, which the key `template` names. The firmware carries [`templates/players.yml`](../../firmware/src/resources/templates/players.yml) and [`templates/players-turn.yml`](../../firmware/src/resources/templates/players-turn.yml). A game's `templates/<name>.yml` replaces the firmware's template of that name or adds a new one. The names and values a template uses stand in [`players-widget.h`](../../firmware/src/components/players-widget.h). A widget's `states` lists the keys that change in a state, such as `turn`.

The touch screen is the player's only input. A button raises `button.<name>.pressed` when the player presses it. A slide can hold a choice, a row of options the player picks from by touch, such as the next mode. An option shows a text or a picture. A condition can hold an option back. The choice raises `choice.<name>.picked` with the option the player tapped as its source and its value, counted from 0. Once its time has run out, it picks its default option. A game that lets the player choose holds the ball in the scoop until the choice is made.

The host's screens take the same format. Each view in [`host/views/`](../../firmware/src/host/views/) takes its layout from a file of its name in [`resources/views/`](../../firmware/src/resources/views/), such as `notice-view.yml`. The file stands in the folder of the view's group, as the view's class does, such as `in-game/toast-view.yml`. The build embeds these files in the flash. A file of the same path under `/views/` on the card, such as `/views/in-game/toast-view.yml`, takes the place of the embedded one, so a layout changes without a new firmware. A file on the card with a mistake leaves the embedded layout, since the host's notices have to show without a card as well. The host reads the layouts at start-up with the reader that reads a game's slides. LVGL's XML loader is missing from the LVGL 9.6.0 package the firmware builds with, so it cannot read these files. The view's class fills the named widgets and does what a press asks. It fills a copy of each widget for one build, so every build starts from what the file holds. Each view names the widgets it fills and the actions its presses report. The reader holds a host's file to that list. A file that lacks one of those widgets holds a mistake. So does a file that leaves one of those actions without a widget. A page therefore always builds with its controls. The firmware's built-in games carry their slides in the same way, in [`resources/games/`](../../firmware/src/resources/games/), such as `free-play/slides/play.yml`. A file of the same path under `/games/` on the card takes the place of the embedded one. Their pictures and sounds lie in the flash as well. A full-screen picture takes 153.6 KB of it.

A host's file takes further widgets, which a game's slide never holds. `on_press` names the view's action that a press on the widget reports, such as `back`. `repeat` builds an entry for each item the view hands over, such as a row for each sensor. `content` names another host's file that the view builds inside the widget, such as `game-card` in the ring of the game choice, which the view builds once for each game it shows. The view decides when it builds the file and fills it. The file has to hold what the view fills there, or the reader reports it. Widgets that follow the finger exist only in a host's file. The JSON Schema gives the widgets of a slide and those of a host's file separately, so a slide that holds a host's widget fails its check.

## Rule card

The rule card explains a game to a player, as the card on a machine's apron does. `card` in `game.yml` lists its lines in their order. Each line has `title`, the feature in capitals, and `text`, one sentence on it. `shots` names the shots or groups whose badges the line places on the playfield. `explore` names the mode whose steps explain the feature. A game holds eight lines at most. A line's text shows figures in braces as a step's does, such as `{ramp_points}`, so its numbers come from the values the game plays with. A setting shows the value the machine plays with, and a variable its starting value.

A shot's `title` is its name for a player. Its arrow ends at the placement of the playfield's drawing that `place` names, or at its lamp. It starts at the flipper `from` names, or at the flipper on the far side, and passes the placements `path` lists. A mode's `title` and `about` name it and say in one sentence what it is about. Its `steps` explain it in their order. Each step has `text`, the `shots` it marks and the `object` whose figures it shows. A step's text shows figures in braces: a variable or a setting by its name, such as `{score}`, an object's figure, such as `{hits.target}`, `{clock.time}` or `{bonus.from}`, and a mode's `{rescue.timeout}`. An object of another mode is named the same way, so a step of a final mode can show the figures of the modes before it. A counter shows `target`, a timer `time` and `tick`, a hurry-up `from`, `to` and `time`, a sequence, a combo and a choice `time`, and an award list `count`.

The loader checks every name in the card and the steps, so a broken name is a mistake with its file, its line and its column. The game keeps the card's lines. The words of the shots and the modes stay in the files, where the Arcade reads them.

## Settings

A game can offer settings the player changes on the touch screen, such as the balls for each player or a competition mode. `settings` names each setting with its label, its default and its range or its options. The host shows them on the game's page of its settings and keeps them in `/games/<id>/settings.yml`. A rule reads a setting as `setting.<name>`. `balls` in `game.yml` can name one as well.

## Loading and checking

The loader reads all files of a game and checks them before the game starts: every key, every lamp against the config, every name, every file the game names and every expression. A game with one error does not start. Every error carries the file, the line and the column, such as `modes/lanes.yml:7:42: lamp "top-lane-4" unknown`. A key that only a newer firmware reads reports that the game needs a newer firmware. The host loads every game at start-up, so a broken game shows its error on its card before anyone picks it. A game assembled in C++ passes the same check at the same moment. The classes produce a JSON Schema that lists every entry with its keys and their types. The schema checks the keys of the files. The grammar checks the text of a line.

## Example

`game.yml`:

```yaml
format: 1
version: 1.0.0
title: Star Hunt
players: 4
balls: 3

variables:
  score: 0
  jackpot: {value: 0, scope: ball}

intro:
  do: [scoop.eject, music intro.wav]
  done_when: music.ended and not scoop.holding

post_game:
  do: [music outro.wav]
  done_when: music.ended
```

`modes/jackpot.yml`:

```yaml
priority: 30
start_on: [ball.launched]
timeout: 20s
lights: jackpot.lights
hurry:
  jackpot: {from: 50000, to: 10000, over: 20s}
slide: jackpot.yml
on:
  ball_in_scoop:
    - score += jackpot
    - sound jackpot.wav
    - stop jackpot
```
