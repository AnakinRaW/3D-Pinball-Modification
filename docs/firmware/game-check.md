# Game check

A game file can pass the loader's check and still misbehave once it is played. The loader reads one file at a time and finds a broken name, a value out of range or a game past the firmware's limits. A mode that nothing starts, a counter that nothing reads and two handlers that raise each other's events pass it. The game check finds such faults before a game reaches the machine, in two passes on the firmware's code: the rule analysis reads the rules as a whole, and the checks by playing run the game many times with random events.

Every finding of both passes is a warning. A warning keeps no game from starting, since a part kept for a later version is as valid as a forgotten one. The loader's mistakes stay mistakes and keep a game from starting, as before.

## Where it runs

The game check is firmware code in [`firmware/analysis/`](../../firmware/analysis/), so the Arcade's WebAssembly module and the computer tests run the code the machine runs. The Teensy's start-up runs the loader's check alone. The machine has no place to show a warning. The analysis also keeps its graph in tables of about 1 MB, as much as the Teensy 4.1 has of RAM1 and RAM2 together.

`npm run check-game` in `tools/arcade/` prints the warnings after the mistakes and exits with 1 on a mistake. A warning makes it exit with 1 only under `--strict`. `--play <runs>` adds the checks by playing, from the seed `--seed` gives, once for every combination of the [options'](game-files.md#options) choices. `--choose` plays one setup, such as `play=challenge,difficulty=hard`, and names a setting's value as well. A finding of a run names its seed and its setup, and a handler, a mode or an award counts as never run only where no setup ran it. The module's `checkGame()` gives each problem its severity and, for a warning, the entry it concerns, so an accepted warning stays accepted when the lines above it move. `playSetup()` gives the findings of the runs of one setup with their seeds, and `playGame()` those of the default setup. The Studio accepts a warning that is meant in the browser's storage, so a game's files carry nothing of it.

## Rule analysis

[`rule-analysis.h`](../../firmware/analysis/rule-analysis.h) runs once the interpreter's check has passed. It reads the definition and the interpreter's resolved events as one graph. An event is a node, the handlers, starts, stops and objects that raise it are its producers, and those that listen to it are its consumers. A mode is reachable once the game starts it or one of its starts can happen. The analysis starts from the machine's events and the modes the game starts, and adds what these make possible until nothing new comes.

A condition takes part as written. The analysis evaluates an expression only where every name in it is a constant, such as a setting's range or a variable that nothing changes. Elsewhere the condition counts as one that can hold, so a warning never rests on a guess about the values a game reaches.

The findings fall into these groups, each with the file, line and column of the entry it names:

| Group | Finds |
|---|---|
| Reachability | a mode that never starts, a handler that never runs, a condition that never holds or holds at a mode's start, an intro or a post-game that never ends |
| Unused parts | an object, a variable, a setting, a group or a file that nothing names or reads, a raised event that nobody hears, a group of modes with one mode |
| Loops | events that raise each other in one moment, with the conditions that may end the loop, and a mode that ends as it starts |
| Stacking | an event a higher mode takes from a lower one, modes of one priority that run together, a lamp or a slide that a higher mode always covers, a shot that more modes light at the same time than it keeps lights for, a mode that ends before the event it raised |
| Players and balls | a ball save that never ends, an extra ball at every ball |
| Event sources | a source after a colon that the machine or the object never gives, and a constant place outside a group |
| Rule card | a line whose shot no mode lights, whose mode never starts, or that names nothing |
| Options and goals | an option whose choices change nothing and that nothing reads, two choices of one option that play the same game, a goal whose condition reads only what nothing changes, a list of times whose time no slide shows, an option or a setting with `scores: shared` that changes the score |

A lamp or a slide counts as covered only under a mode that always runs, the base mode or one with `runs: play` and no end. Whether one mode runs whenever another does is otherwise a question of the values a game reaches.

## Checks by playing

[`random-play.h`](../../firmware/analysis/random-play.h) plays a checked game many times and reports what the analysis cannot decide: a queue of events that overflowed, a ball or a game that does not end, a variable at the range of a 64-bit number, and the handlers, modes and awards that never ran. It also gives the score each mode paid in the runs it ran in, and how often the goal held with the middle of the times to it. A goal that no run reached is a finding.

The outcome of a game follows from its events, their times and its seed alone, as [game files](game-files.md#time) sets out. A run therefore repeats exactly from its seed, alone or after other runs. Three settings keep it so: each run starts its clock at the same time, the card answers every request at once, and the machine's variables return to their values before each run and after the last.

A stand-in drain and scoop take the place of the machine's, and the random events follow the machine:

| Event | Comes |
|---|---|
| Release and launch | as the game asks the drain for a ball. The launch passes a top lane |
| Hit | every 0.5–2 s while a ball is on the playfield, from a part the machine has. One hit in four finds a lit shot, as a player aims at one |
| Scoop | as a hit. The ball stays until the game kicks it out, and its time on the playfield runs on afterwards |
| Drain | 5–55 s after a launch, 30 s on average |
| Choice | a press of a button the running modes' slides show |

A ball that has not ended after 10 minutes, a game after an hour, and an intro or a post-game after 2 minutes end the run with a finding. An equal finding of several runs is reported once, with the seed of the first run, the count of the runs and, for a ball, the modes that ran when it reached its limit.

## Known limitations

The player of the checks by playing is a stand-in. Its rates are decisions, not measurements, so a mode that needs a skilled player can show as never run, and a ball save that restarts often can reach the ball's limit. A finding of a run is a place to look.

The checks by playing hold every setting at its default unless `--choose` names its value. A mode that only another value of a setting starts therefore shows as never run.

The analysis gives up on a constant condition past 8 values of a variable and counts it as one that can hold.
