# Checking a game's rules as a whole

The loader's check reads a game file by file. It finds a broken name, a value out of range, a duplicate and a game past the firmware's limits. It does not see how the files work together. A mode that nothing starts, a counter that nothing reads and two handlers that raise each other's events all pass it. The game then misbehaves only once it is played.

This draft adds a second pass, the rule analysis. It runs after the loader's check has passed and reads the whole definition as one graph. Its findings are warnings, so the game still starts. check-game and the Studio show them in amber beside the loader's red mistakes.

## The graph

The analysis builds one graph from the definition, and every check below is a question asked of it.

An event is a node. Its producers are what raises it:

- The machine raises the pinball events, `play.started`, `ball.ended`, `multiball.started` and the other events of the format at any time during Play.
- An object raises its events once its mode runs and the object's input can happen. A counter raises `counter.<name>.done` only while its counted events can occur. A timer raises `timer.<name>.done` only once something starts it.
- A mode raises `mode.<name>.started` once it can start. It raises `mode.<name>.completed` only where it has a `done_when` or a reachable `complete`, and `mode.<name>.failed` only where it has a timeout, a `stop_on`, a reachable `stop` or no `runs: play`.
- A handler that can run raises what its `raise` actions name. A shot raises `shot.<name>.collected` only while some mode can light it.

Its consumers are what listens: the handlers, `start_on`, `stop_on`, the events an object counts, collects or follows, and a sequence's `break_on`.

A mode is reachable when the game starts it or when one of its starts can happen. The base mode and a mode with `runs: play` start with Play, the bonus mode with every ball's end. Every other mode needs an event of its `start_on` that a reachable producer raises, or a `start` action in a handler that can run. A handler can run when its mode is reachable and one of its events can be raised. The analysis begins with the machine's events and the modes the game starts, then adds what these make possible until nothing new is added.

A variable carries its writers and its readers. A writer is an action that changes it, a hurry-up, or its start value. A reader is an expression, a slide's label, a line of the rule card or a step, a multiplier under `times`, or a champion category.

A condition takes part as written. The analysis evaluates an expression only where every name in it is a constant, such as a setting's range or a variable that nothing writes. Elsewhere it counts the condition as one that can hold, so a warning never rests on a guess about the values a game reaches.

Each finding carries the file, line and column of the entry it names, as the loader's mistakes do, and a second place where one helps, such as the handler that would have raised the missing event.

## Reachability

### A mode that never starts

A mode outside the reachable set never runs. The warning names the events of its `start_on` and why each cannot happen: nothing raises it, only an unreachable mode raises it, or the object that raises it never runs.

`modes/meteor_mb.yml:3:11: mode "meteor_mb" never starts: only "comet" raises "comet_done", and "comet" never starts`

A mode of a group that only `start <group> <place>` starts is reachable through that action, and the analysis reads a constant place to know which mode it starts.

### A handler that never runs

A handler of a reachable mode whose events can never be raised never runs. The usual causes are an event raised in another mode that never starts, `mode.<name>.completed` of a mode that has no way to complete, and the event of a timer that nothing starts.

`modes/base.yml:14:3: handler "mode.comet.completed" never runs: mode "comet" has no done_when and no complete`

A handler whose condition evaluates to false as a constant never runs either, such as `{balls == 4}` where `balls` is a setting from 1 to 3.

### A condition that never holds

A `done_when`, a start's or a stop's condition, an award's `when` or a lamp's `when` that cannot become true is reported where its variables have no writer that can run. `done_when: comets == 3` in a game where nothing adds to `comets` is the typical case. A condition that is true at the mode's start makes the mode complete at once, which is reported as well, such as `done_when: comets >= 0`.

### A phase that never ends

`intro` and `post_game` end once their `done_when` holds. A `done_when` that never holds leaves the game in that phase.

## Unused parts

An unused part is not wrong, but it is usually the trace of a rule that was meant and never finished. Each finding names the part and what would use it.

- An object that nothing reads: a timer, counter, accrual, sequence, award list, hurry-up, combo or choice whose events have no consumer and whose figures no expression, slide, card line or step reads.
- A timer that nothing starts, apart from a mode's timeout.
- A variable that nothing reads, or that something reads and nothing writes apart from its start value. `score` and the variables the host reads are always read.
- A raised event that no handler, start, stop or object listens to.
- A shot that no mode lights and no handler, group, combo or card line names. A shot that modes light but whose `hit` and `collected` nothing takes is reported as a lit shot without effect.
- A collection that reaches nobody. A collection's events reach only the mode whose light was collected. A shot that the base mode lights while only another mode's handler takes its `collected` therefore runs no handler. A `start_on` hears every collection, so a start of another mode counts as a consumer.
- A file in `slides/`, `audio/`, `video/`, `lights/`, `pictures/` or `templates/` that no entry names.
- A group of lamps under `groups`, a group of shots, a setting or a machine variable that nothing names.
- A group of modes with one mode in it.

## Loops

The firmware handles an event that an action raises after the event in hand has reached every mode. A loop of raises therefore never blocks the machine: it fills the queue of events. The firmware drops the events that no longer fit. The game then misses events it needed. The analysis finds the loops before that.

### A loop of raised events

A loop is a path in the graph from an event back to itself in which every step happens in the same moment: a handler that raises an event, a `start` or `stop` whose mode events start another handler, a counter's `advance` in a handler of that counter's `counted`. A step that waits breaks the loop. Waiting steps are a timer with a time above 0, actions under `after`, a sequence's or a combo's window and every pinball event, since a ball has to move for it.

A loop whose steps carry no condition repeats until the queue is full.

`modes/base.yml:9:3: "lane_lit" raises "lanes_full", whose handler at modes/bonus_x.yml:4:3 raises "lane_lit" again`

Where one of its steps carries a condition, the loop may end. The warning names the conditions it depends on.

### Modes that start and stop each other

Mode A starts on `mode.B.ended` and stops B on its start, while B starts on `mode.A.ended`. The same loop search finds it, since starting and stopping a mode raise its events in the same moment.

### A mode that ends as it starts

A handler of `mode.<name>.started` that runs `stop` or `complete` without a condition ends the mode as it starts. The mode then shows nothing and its lamps never light.

## Stacking

Two modes interact only while both run. The analysis therefore first decides which modes can run at the same time. The base mode runs with every mode. Two modes of one group never run together. No mode starts while the bonus mode runs. Every other pair counts as able to run together.

### An event that a higher mode takes

A handler with `take: true` keeps its event from every mode below it, while `start_on` and `stop_on` still hear it. Where a higher mode takes an event without a condition and a lower mode that can run at the same time has a handler or an object that needs that event, the lower one misses it as long as the higher one runs. The warning names both modes and the event.

`modes/skill.yml:6:3: "skill" takes "top_lane_passed", which the accrual "lanes" of "base" counts while "skill" runs`

Where the lower mode's handler can never run because a mode that always runs with it takes the event, the finding is the handler that never runs.

### Modes of one priority

Two modes of one priority that can run together leave the order of their handlers and their lamps to the firmware, which the files do not show. The analysis reports the pair.

### A lamp, a slide or a shot that never shows

A lamp that a mode lights stays hidden while a higher mode lights it as well, and `off` in the higher mode hides it on purpose. Where the higher mode always runs whenever the lower one does, such as two modes with `runs: play`, the lower mode's light never shows. A slide behaves the same way. Hiding by `off` is no finding.

A shot holds the lights of eight modes. More than eight modes that light one shot and can run together are reported.

### A mode that ends before the events it raised

The firmware handles the events of a handler's `raise` and of an award once the event in hand has reached every mode. A handler that raises an event, or gives an award, and then ends its mode with `stop` or `complete` misses that event in that mode. The analysis reports such a handler where the same mode also listens to the raised event.

## Players and balls

### A ball that never ends

A ball ends once no ball is left in play. A handler that answers `ball_drained` with `ball.add` keeps the ball going, which is how a ball save works. A mode that does so without a condition and that has no timeout, no `stop_on`, no `done_when` and no reachable `stop` or `complete` keeps the ball going for ever, so the game never ends. The warning names the mode and its handler.

### A game that never ends

`extra_ball` in a handler of an event that comes every ball, such as `ball.ended` or `ball.launched`, without a condition gives every ball a further ball. The warning names the handler.

## Event sources

An event can name its source after a colon. The analysis checks a constant source against what raises the event:

- a pinball event against the parts of the machine config, such as `ramp_passed:4` on a machine with three ramps,
- `counter.<name>.counted:<n>` against the counter's events,
- `awards.<name>.given:<n>` against the list's awards,
- `group.<name>.hit:<n>` and `group.<name>.collected:<n>` against the group's shots,
- `choice.<name>.picked:<n>` against the choice's options,
- `sequence.<name>.advanced:<n>` and `combo.<name>.advanced:<n>` against their steps.

A source that cannot occur makes the handler one that never runs. A constant place in an action is checked the same way, such as `light lanes red 5` on a group of three shots or `start missions 7` on a group of four modes, which the firmware passes over without a word.

## The rule card

- A card line whose `shots` no mode lights shows a badge on a shot that the game never uses.
- A card line whose `explore` names a mode that never starts explains a feature the game cannot reach.
- A card line that names no mode and no shot cannot tell which rules it describes. The Studio shows it as not built.

## Checks by playing

A static check proves what can never happen. What can happen but rarely does needs play. The outcome of a game depends only on its events, their times and the seed, so the Arcade's WebAssembly module can play a game many times with random events and repeat every run exactly from its seed.

Such a run reports what the static analysis cannot decide:

- the handlers, the modes and the awards that never ran in any run, with the share of runs in which each other one ran,
- a queue of events that overflowed, with the seed and the event that overflowed it,
- a ball or a game that has not ended after a limit of time,
- a variable that stopped at the range of a 64-bit number,
- the score's spread across the runs, by mode, which shows a mode that pays far more or far less than the others.

The random events follow the machine: a pinball event comes from a part the machine has, the drain ends a ball after a drawn time, and the scoop holds a ball where the rules light it. A finding keeps its seed, so the Studio opens it as a saved run.

## Where it runs

The analysis is code of the firmware's rules, beside the loader's check, so the Arcade's WebAssembly module and the computer tests run the same code. The Teensy loads every game at start-up and has no place to show a warning, so its start-up runs the loader's check alone.

check-game prints the warnings after the mistakes, each marked as a warning. It exits with 1 on a mistake as before. A warning makes it exit with 1 only with `--strict`. `--play <runs>` adds the checks by playing with that number of runs and prints each finding with its seed.

The Studio's problems pill counts the mistakes in red and the warnings in amber, and marks each in the tree, in the Flow and at its line of the text.

A warning that is meant, such as a sound kept for a later version, is accepted in the Studio alone. The Studio keeps the accepted warnings in the browser's storage by the game's id, each by its text and the entry it names, so an accepted warning stays accepted when lines above it move. The game's files carry nothing of it. check-game shows every warning.
