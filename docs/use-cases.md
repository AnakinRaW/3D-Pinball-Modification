# Use cases

A use case that no document realizes yet is marked **Not covered**, followed by what is missing.

## Playing a ball

| Use case | Realized in |
|---|---|
| At power-up the machine shows the game choice, with the built-in game as the first card. When the built-in game is the only one, it starts at once. Without a card, a warning shows and the built-in game starts. | [Host](firmware/game-abstraction.md#host), [game host tests](firmware/testing.md#game-host) |
| A game is loaded anew once its post-game phase has ended. | [Host](firmware/game-abstraction.md#host), [game lifecycle](firmware/game-abstraction.md#game-lifecycle) |
| A loaded game starts once its start conditions hold, as a rule once every ball lies in the drain's store. | [Game lifecycle](firmware/game-abstraction.md#game-lifecycle) |
| A lane sensor sees even the fastest ball, one the plunger fires at full strength. | [IR ball sensing](parts/ir-reflective/design.md#requirements), [phase length](firmware/drivers/ir-sensing.md#phase-length) |
| The machine sees a ball resting at a position for as long as it rests there. The game learns how long it rested. | [IR ball sensing](parts/ir-reflective/design.md#requirements), [IR driver events](firmware/drivers/ir-sensing.md#driver-events) |
| Room light and the flicker of LED lamps never count as a ball. | [IR driver](firmware/drivers/ir-sensing.md#what-the-driver-does), [IR ball sensing](parts/ir-reflective/design.md#driver) |
| The game knows the order of everything the ball did and the time between two hits. | [Input handling](firmware/input-handling.md#requirements) |
| The game asks at any moment whether a ball sits at a sensor, in the beam or against a bumper. | [IR ball sensing](parts/ir-reflective/design.md#design-1), [break beam driver](firmware/drivers/break-beam.md#driver), [solenoid driver](firmware/drivers/solenoid.md#driver) |
| The game sees a ball roll through each top lane. | [Playfield components](firmware/game-abstraction.md#playfield-components) |
| A top bumper kicks a ball that touches it. A ball can bounce back and forth between the bumpers. | [Solenoids](parts/solenoid/design.md#requirements), [solenoid driver](firmware/drivers/solenoid.md#sensing-and-firing) |
| The bumpers kick only while a game is in play. | [Host](firmware/game-abstraction.md#host), [solenoid tests](firmware/testing.md#solenoids) |
| A ball resting against a bumper makes it kick once. | [Solenoid protection](firmware/drivers/solenoid.md#solenoid-protection) |
| The game sees each bumper hit and which bumper it was. | [Bumpers](firmware/components/bumpers.md#pinball-event) |
| The game sees each hit on a bell once, however the contact bounces. | [Hit targets](firmware/components/hit-targets.md), with the [limitation](parts/contacts/design.md#known-limitations) for very hard hits |
| The game sees a hit on each stand-up target. | **Not covered.** The stand-up targets have no design yet. |
| A shot that turns the rotating sea lion counts with its direction and its full turns. The game sets how far the sea lion has to turn for a shot. | [Rotating sea lion](firmware/components/rotating-sea-lion.md) |
| Vibration of the machine and a nudge too small for a shot never count as a shot. | [Rotating sea lion](firmware/components/rotating-sea-lion.md#requirements), [rotary sensor driver](firmware/drivers/magnetic-rotary.md#driver-events) |
| A ball still on the playfield carries on when the game changes. | [Host](firmware/game-abstraction.md#host) |
| Up to four players take turns. Each player has a score and a count of balls. | [Players and balls](firmware/game-files.md#players-and-balls), [what the host expects of a game](firmware/game-abstraction.md#what-the-host-expects-of-a-game) |
| A player joins with a tap while the first player's first ball runs. | [Players and balls](firmware/game-files.md#players-and-balls) |
| A game gives a player an extra ball. The same player then plays again. | [Players and balls](firmware/game-files.md#players-and-balls) |
| At the end of a ball, the bonus counts up item by item before the next ball comes. | [Players and balls](firmware/game-files.md#players-and-balls) |

## Scoring

| Use case | Realized in |
|---|---|
| The game awards points for lanes, shots and hits by rules the game sets. | [Game files](firmware/game-files.md#actions) |
| The score stays on the screen over every mode's slide. | [Screen slides](firmware/components/screen.md#slides) |
| After every game, each player enters a name or skips it. Every score that makes the game's high-score list is entered there. The list survives a power cut. Without a card, the built-in game's list lasts until power-off. | [What the host expects of a game](firmware/game-abstraction.md#what-the-host-expects-of-a-game), [saved data](firmware/game-abstraction.md#saved-data) |
| The ball count shows on the lights of the shooter lane, where the stock ball count board sat. | [Light layout](parts/lighting/design.md#light-layout), [lamp groups](firmware/components/lamps.md#groups) |
| A game keeps values in variables. A variable holds a value for each player, for each ball, for the whole game or across restarts. | [Variables](firmware/game-files.md#variables) |
| A multiplier acts on every award of points. | [Variables](firmware/game-files.md#variables) |
| A game counts every hit on the playfield, whichever part the ball hits. | [Events](firmware/game-files.md#events) |

## Drain and ball store

| Use case | Realized in |
|---|---|
| The machine notices every ball that leaves play through the drain. | [Break beam](parts/break-beam/design.md), [break beam driver](firmware/drivers/break-beam.md#ball-sensing) |
| The game learns when a drained ball has rolled into the store. Two balls that drain together still count as two. | [Ball store](firmware/components/drain.md#ball-store), [release](firmware/components/drain.md#release) |
| The machine knows how many balls the store holds, also right after power-up. | [Ball store](firmware/components/drain.md#ball-store) |
| On the game's request the ball separator lets exactly one ball into the plunger lane. It moves only between its two end positions, at a limited speed. | [Release](firmware/components/drain.md#release), [servo](parts/servo/design.md#requirements), [servo driver](firmware/drivers/servo.md#servo-positions) |
| A release that brings no ball into the plunger lane is reported. The game decides whether to try again. | [Release](firmware/components/drain.md#release) |
| The next ball comes into the plunger lane once the drained one is in the store. | [Players and balls](firmware/game-files.md#players-and-balls) |
| The game ends once its last ball has drained. | [Game lifecycle](firmware/game-abstraction.md#game-lifecycle) |
| The ball separator moves only while no coil pulls. | **Not covered** during a game. The power budget relies on it. The [operator test](firmware/operator-test.md#safety) keeps the two apart. Nothing in a game does. A multiball releases a ball while the bumpers can fire. |
| The drain lamp shows what the game sets. | [Drain lamp](firmware/components/drain.md#drain-lamp) |

## Scoop

| Use case | Realized in |
|---|---|
| The game learns when a ball enters the scoop and when it leaves. | [Scoop](firmware/components/scoop.md#pinball-events) |
| The game knows how long a ball has rested in the scoop, also for a ball that lay there at power-up. | [Ball in the scoop](firmware/components/scoop.md#ball-in-the-scoop) |
| The game throws the ball out of the scoop when its rules say so, or fires the coil for show. | [Eject](firmware/components/scoop.md#eject) |
| A new game empties the scoop during its intro. | [Game lifecycle](firmware/game-abstraction.md#game-lifecycle) |
| The scoop lamp shows what the game sets. | [Scoop lamp](firmware/components/scoop.md#scoop-lamp) |

## Modes

| Use case | Realized in |
|---|---|
| A ball save returns a ball that drains soon after its launch. | [Players and balls](firmware/game-files.md#players-and-balls) |
| A skill shot, a ball save and a multiball run as modes of a game, several at the same time. | [Modes](firmware/game-abstraction.md#modes) |
| Where two modes want the same hit, the mode of higher priority decides first. | [Modes](firmware/game-abstraction.md#modes) |
| A multiball puts the second ball into play while the first is still on the playfield. | [Modes](firmware/game-abstraction.md#modes), [ball store](firmware/components/drain.md#ball-store) |
| Each mode sets its lights, its slide on the screen and its music. When it ends, what the mode below set comes back. | [Overlapping effects](firmware/components/lamps.md#overlapping-effects), [screen slides](firmware/components/screen.md#slides), [music](firmware/components/sounds.md#music) |

## Rules

| Use case | Realized in |
|---|---|
| A game has timers. A timer counts down and raises an event when it runs out. It can also raise an event at a set interval. | [Game files](firmware/game-files.md) |
| The game starts, stops, pauses, resumes and restarts a timer. It gives a timer more time and reads the time a timer has left. | [Game files](firmware/game-files.md) |
| A game has hurry-ups. A hurry-up's value falls over time until a shot collects it. | [Game files](firmware/game-files.md) |
| A game has shots. A shot is lit or unlit, and its lamp shows which. The game tells a hit on a lit shot from a hit on an unlit one. | [Game files](firmware/game-files.md) |
| Shots form groups. A group lights or clears its shots at once, moves the lit shots on, lights one at random and reports when none is left lit. | [Game files](firmware/game-files.md) |
| A game has award lists. A list hands out its awards in a set order or shuffled. A shuffled list repeats no award before all were given. | [Game files](firmware/game-files.md) |
| A game counts events toward a target. It collects several events in any order, or in a fixed order within a time window. | [Game files](firmware/game-files.md) |
| A game's rules end after a fixed number of steps, whatever the events. A replay of a game reaches the same score. | [Conditions and values](firmware/game-files.md#conditions-and-values), [time](firmware/game-files.md#time) |

## Lights

| Use case | Realized in |
|---|---|
| Every playfield light shows the color the game sets: steady, blinking, alternating, pulsing, fading or a run along several lights. | [Lamp effects](firmware/components/lamps.md#effects) |
| The ambient strips along the sides and over the diorama run effects and palettes along their whole length. | [Lamp groups](firmware/components/lamps.md#groups), [lamp effects](firmware/components/lamps.md#effects) |
| A short flash ends by itself. | [Overlapping effects](firmware/components/lamps.md#overlapping-effects) |
| The game dims the playfield lights and the ambient lights separately. | [Brightness](firmware/components/lamps.md#brightness) |
| The lights never draw more current than the adapter can give. The larger adapter lights every LED of the perimeters. | [Adapter profile](firmware/drivers/lighting.md#adapter-profile), [current ceiling](parts/lighting/design.md#current-ceiling) |
| Lights at the track, the targets, the rollovers and the scoop mark what the game asks for. | [Light layout](parts/lighting/design.md#light-layout) |
| Action lights on the playfield mark the goals of the game's modes. | **Not covered.** Their positions are not decided. |
| The machine runs an attract show while it waits for a player. | **Not covered.** A game's intro could hold until the player starts. No game and no document does so. |

## Sound and music

| Use case | Realized in |
|---|---|
| Background music plays during a game, once or over and over. A win or a loss plays music. | [Sounds](firmware/components/sounds.md#music-and-effects), [music](firmware/components/sounds.md#music) |
| Effects such as a bumper hit or the drain play over the music, several at once. | [Sounds](firmware/components/sounds.md#music-and-effects), [audio driver](firmware/drivers/audio.md#channels) |
| Each game brings sounds on the SD card. | [Sounds](firmware/components/sounds.md) |
| Music and effects each have a volume, which the game sets. No volume overdrives the speaker. | [Volume](firmware/components/sounds.md#volume), [audio](parts/audio/design.md#requirements), [audio driver](firmware/drivers/audio.md#volume) |
| A sound starts, stops and changes its volume without a click. | [Audio driver](firmware/drivers/audio.md#volume) |
| No sound drops out while the card writes the log or a high score. | [Channel player](firmware/drivers/audio.md#channel-player), [file channel](firmware/file-channel.md) |
| A video's sound takes the place of the music. The music goes on where it stopped. | [Video player](firmware/components/video-player.md#playing), [music](firmware/components/sounds.md#music) |
| A game reacts to the toggle switch, such as by turning its background music off and on as the stock machine did. | [Controls driver](firmware/drivers/controls.md), [game abstraction](firmware/game-abstraction.md) |

## Display and video

| Use case | Realized in |
|---|---|
| A game shows pictures from the SD card, such as a background or icons. | [Pictures](firmware/components/screen.md#pictures) |
| A game shows small animations made of pictures. | [Video player](firmware/components/video-player.md#existing-libraries) |
| A game shows a message box over the game's drawing. | [Layers](firmware/components/screen.md#layers) |
| A game plays a video in a part of the screen or over the whole screen, with or without the game's drawings in front. | [Video player](firmware/components/video-player.md#playing), [display](parts/display/design.md#use-cases) |
| A full-screen video plays at its full frame rate while the sounds keep playing. A video with sound stays in step with its sound. | [Display](parts/display/design.md#use-cases), [video player](firmware/components/video-player.md#playing) |
| A video plays only while its mode's slide shows. | [Video owner](firmware/components/video-player.md#owner) |
| The game learns when a video has played to its end. | [End of a video](firmware/components/video-player.md#end-of-a-video) |
| The game reacts when the player taps or holds the screen, or presses a button on it. The game knows where the screen was touched. | [Touch](firmware/components/screen.md#touch), [touch driver](firmware/drivers/touch.md#driver-events), [screen in a game file](firmware/game-files.md#screen) |
| The player works the host's pages, the dialogs, the keyboard and a game's choice with the flipper buttons, without a finger on the screen. A game reacts to a flipper press that no control took. | [Flipper buttons](firmware/components/screen.md#flipper-buttons), [events in a game file](firmware/game-files.md#events) |
| The picture comes back after a supply dip has reset the panel. | [Display driver](firmware/drivers/display.md#device-faults), [reset](parts/display/design.md#reset) |

## Menu and settings

| Use case | Realized in |
|---|---|
| The player opens the menu over a running game and closes it again. | **Not covered.** The host's layer and its gestures exist. No document designs the menu. |
| The player picks another game in the menu. The game picked starts once the running one has stopped. | **Not covered.** The host can switch games. No document designs the menu that asks it to. |
| The player changes the volumes and other settings on the display by touch. A changed setting survives a restart. | **Not covered.** The config can change and save a setting. No document designs the menu that does it. |
| All games share settings such as the volumes, so no game needs code for them. | **Not covered.** The host is meant to provide them. No document says which settings or how. |
| The operator edits the machine's settings on a computer in the config file on the SD card. | [Config](firmware/components/config.md) |
| A missing or broken config file leaves every setting at its default. A value out of its range is set to the nearer limit. Each case writes a line to the log. | [Config](firmware/components/config.md#reading) |

## Start-up and power

| Use case | Realized in |
|---|---|
| The machine runs from either of its two adapters. | [Power](parts/power/design.md#requirements) |
| A short or a lasting overload makes the adapter shut the power off. | [Adapter](parts/power/design.md#adapter) |
| Swapped polarity at the input damages nothing once the optional switch is fitted. | [Power](parts/power/design.md#requirements) |
| Every coil pulls once at power-up, one after another, so the machine shows at once that it starts. | [Main program](firmware/general-design.md#main-program), [solenoid driver](firmware/drivers/solenoid.md#sensing-and-firing) |
| The screen turns black at power-up, with no garbage on it. | [Display driver](firmware/drivers/display.md#start-up) |
| The ball sensors calibrate themselves at every start, also with a ball lying on one. | [IR driver](firmware/drivers/ir-sensing.md#at-start-up) |
| The ball separator moves slowly to its start position at power-up. | [Servo driver](firmware/drivers/servo.md#start-up) |
| A new game starts with no light, sound, picture or video left from the game before. | [Host](firmware/game-abstraction.md#host), [lamps](firmware/components/lamps.md#interface), [sounds](firmware/components/sounds.md#interface), [layers](firmware/components/screen.md#layers), [video player](firmware/components/video-player.md#interface) |
| The machine shows while the SD card is being written, so it is not switched off then. | **Not covered.** The storage driver reports when writing starts and ends. Nothing shows it. |

## Faults the machine shows

| Use case | Realized in |
|---|---|
| A device that fails leaves the game running without it. | [Device faults](firmware/error-handling.md#device-faults) |
| The machine plays without an SD card, without the display module or without the PSRAM. A card pulled during a game stops only the sounds, pictures and videos. | [Driver design](firmware/driver-design.md), [storage](firmware/drivers/storage.md#device-faults), [pictures](firmware/components/screen.md#pictures) |
| A covered or dead sensor, a ball stuck in the drain's beam, a ball resting against a bumper and a lost sensor bus are each reported. | [IR driver](firmware/drivers/ir-sensing.md#device-faults), [break beam driver](firmware/drivers/break-beam.md#device-faults), [solenoid driver](firmware/drivers/solenoid.md#device-faults), [contact driver](firmware/drivers/contacts.md#device-faults), [rotary sensor driver](firmware/drivers/magnetic-rotary.md#device-faults) |
| The machine lists its failed devices on the display, also over a running game. | **Not covered.** The host keeps the list. No document designs how it is shown. |
| The log records each device that fails and each that recovers. | **Not covered.** The host keeps the list for the menu. Nothing writes it to the log. |
| A game adapts to a failed device, such as skipping the ball save while the ball separator has failed. | **Not covered.** No game sees a fault. |
| A game goes on once the break beam has failed. | **Not covered.** A game ends a ball on the drain's event, which a failed beam never sends. |
| A coil is never held on, whatever the firmware does. | [Solenoid protection](firmware/drivers/solenoid.md#solenoid-protection), [watchdog](firmware/error-handling.md#watchdog), [drive](parts/solenoid/design.md#drive) |
| A firmware that hangs or crashes restarts by itself. The log names the cause. | [Watchdog](firmware/error-handling.md#watchdog), [restart causes](firmware/error-handling.md#restart-causes) |

## Maintenance

| Use case | Realized in |
|---|---|
| The operator records each ball sensor's values after a change to the playfield. | [IR driver](firmware/drivers/ir-sensing.md#build-step), [host screens](firmware/host-screens.md#decisions), [operator test](firmware/operator-test.md#the-arcade) |
| The operator retunes a sensor that misses balls by swapping one resistor on its board. | [Adjustment knobs](parts/ir-reflective/design.md#adjustment-knobs) |
| The operator sets the servo's end positions and speed, the coils' pull times, the adapter and the starting volumes in the config. | [Servo](firmware/drivers/servo.md#config), [solenoids](firmware/drivers/solenoid.md#config), [lighting](firmware/drivers/lighting.md#config), [sounds](firmware/components/sounds.md#config) |
| The operator checks at every start whether the sea lion's magnet sits at the right gap. | [Rotary sensor driver](firmware/drivers/magnetic-rotary.md#start-up) |
| The operator reads the machine's log on a computer. The log keeps the latest lines and never outgrows its limit. | [Logging](firmware/logging.md), [its two files](firmware/logging.md#files) |
| The operator makes pictures, videos and sounds for a game from ordinary files. | [Media](../assets/media.md) |
| The operator can add a game as a file on the SD card, with no firmware build. | [Game files](firmware/game-files.md), [game abstraction](firmware/game-abstraction.md) |
| A game with an error in its file does not start. Its card in the menu shows the error with its file, line and column. | [Loading and checking](firmware/game-files.md#loading-and-checking) |
| The operator updates the firmware. | **Not covered.** The firmware's build and flash toolchain is not chosen yet. |
| The operator tests each subsystem on the bench before it goes into the machine. | [Testing](firmware/testing.md) |
| The operator restores the stock machine. | [Reversibility](../RULES.md#12-reversibility) |
