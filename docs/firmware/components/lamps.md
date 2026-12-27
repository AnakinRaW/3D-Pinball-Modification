# Lamps

The lamps component organizes the machine's lamps in fixed groups and runs the effects on them. The game decides what every lamp shows. The [lighting driver](../drivers/lighting.md) sends the colors to the chains.

![Lamps architecture](lamps-architecture.svg)

## Groups

The groups follow the [lighting design](../../parts/lighting/design.md#light-layout). Each lamp is one of the LEDs the light layout lists as lit. 

On the perimeters, the [lighting driver](../drivers/lighting.md)'s profile decides which LEDs are lamps: every second visible one with the 3 A adapter, every visible one with the 6 A adapter.

| Group | Type | Lamps |
|---|---|---|
| `perimeterLeft` | `Strip` | along the left of the playfield frame |
| `perimeterRight` | `Strip` | along the right of the playfield frame |
| `perimeter` | `Strip` | both perimeters as one, up the left, across the top and down the right |
| `ceiling` | `Strip` | over the diorama |
| `ambient` | `Strip` | the perimeters and the ceiling as one, up the left, across the ceiling and down the right |
| `playfield` | `LampRange` | every single lamp on the playfield |

The [config](#config) places each group on a chain and gives it its LEDs. The playfield has three sections, lower, middle and upper, each on a chain. Every playfield lamp has a name in the config, such as `drain`, and takes one LED of its section or several. An LED that no lamp takes stays dark. `playfield` holds the lamps in the config's order.

A named group lists playfield lamps under a name, such as `stars`, in the order an effect runs along them. `lamps.range("stars", layer)` gives the group as a `LampRange`, and `lamps.lamp("drain", layer)` a single lamp. A name that the config does not hold gives no lamps, so a game written for another layout lights nothing there.

A strip may run hidden for a stretch. Its hidden LEDs stay dark and are no lamps.

The left and the right perimeter hide different LEDs and take different courses up the machine. The same run started on both in one pass still has to show its light at the same height on both sides at every moment. A run on a perimeter therefore moves by height. The [config](#config) gives the height of a few LEDs of each perimeter, at the places where the strip changes direction. Between two of them, the height grows evenly from LED to LED. While the run passes hidden LEDs, it is out of sight.

A run on one perimeter can jump over the hidden LEDs instead. `perimeterLeft.skipGaps().run(…)` moves from the last lit LED before a hidden stretch straight to the first one after it.

A run on `perimeter`, `ambient` or `ceiling` always jumps over hidden LEDs, so a run around the machine never stalls.

Each perimeter's chain starts at the playfield's lower end. The ceiling's chain starts at its left end. A path through several strips leaves one lamp spacing between them.

The groups come in three types.

| Type | Lamps |
|---|---|
| `Lamp` | a single lamp |
| `LampRange` | several lamps of the playfield, such as a named group, in their order. Each lamp keeps a separate effect. `range[i]` gives one of them as a `Lamp` |
| `Strip` | a row of lamps along a path, such as a perimeter. An effect always covers the whole strip, so a strip cannot address a single lamp. |

## Effects

An effect defines how the color of a lamp or a strip changes over time. The lamps component provides different effects such as blinking or fading as separate calls. An effect runs until it ends or another effect replaces it. 

Every effect works on a single lamp as well as on several. The one exception is `run()`, which moves a pattern from lamp to lamp and therefore exists only on a `LampRange` and a `Strip`.

| Call | Effect |
|---|---|
| `set(c)` | lights steadily in color `c` |
| `off()` | turns the lamps dark |
| `blink(c, onMs, offMs, off)` | lights in `c` for `onMs`, then goes off for `offMs`, over and over. While off, the lamps are left as they are, or turn dark with `Off::DARK` |
| `alternate(a, b, aMs, bMs)` | lights in `a` for `aMs`, then in `b` for `bMs`, over and over |
| `pulse(a, b, periodMs)` | fades from `a` to `b` and back once per period |
| `fade(c, ms)` | fades from the current color to `c` within `ms` and stays there. A strip fades from the color its first lamp shows |
| `run(pattern, direction, c, step, back)` | moves a pattern in color `c` over the color `back`, such as a chase or an asteroid. `step` is the ms per lamp on a `LampRange` and the mm per second on a `Strip` |

An effect takes its colors as a `Paint`. A `Paint` is a single `Color` or one of FastLED's palettes, such as `RainbowColors_p`. For a single color, a call takes the color directly, as in `set(Color::RED)`.

A palette gives an effect many colors instead of one. Its colors change in one of three ways.

| The colors change | Chosen with |
|---|---|
| over time | `By::TIME` |
| along the lamps | `By::POSITION` |
| with the effect's brightness | `By::VALUE` |

`back` is optional for `run()`. Without it, the run leaves the lamps it does not light as they are.

`Color::dim(percent)` gives a color at a part of its brightness, such as `Color::RED.dim(30)` for 30 % red.

Every effect is a class derived from `Effect`. For each moment, an effect says how far a lamp stands between its two colors. The calls above start the built-in effects. `play(effect, from, to)` starts any effect, also one a game writes.

## Overlapping effects

Every lamp and every strip holds up to five effects at once, one for each mode of the game. If a lamp already holds an effect of the same mode, a new effect replaces it.

Each effect has the priority of its mode. The effect with the highest priority shows. Between equal priorities, the later call shows. The other effects lie below it and keep running while covered. When the effect on top ends, the next one shows.

A mode uses the lamps in three steps.

1. When the mode starts, it takes its groups from `lamps.groups(layer())`. Its [layer](../game-abstraction.md#modes) holds its key and its priority.
2. While the mode runs, it starts effects on those groups.
3. When the mode ends, the mode stack calls `lamps.remove(layer)`. Every effect of the mode leaves every lamp, and the effects below show again.

A lamp that already holds five effects refuses a sixth and counts it.

Two calls remove an effect before its mode ends.

| Call | Effect |
|---|---|
| `clear()` | removes the effect its mode set, so the effect below shows |
| `lasting(ms)` | removes the effect `ms` after the call, so a short show needs no second call to end |

Every effect call returns its lamps, so `lasting(ms)` can follow it, as in `flash.perimeter.pulse(a, b, periodMs).lasting(ms)`.

`since(startMs)` starts an effect as though it had begun at `startMs`, so an effect started again stays in step.

`Color::NONE` is the color for "leave this lamp to the effect below". `run()` takes it where a call leaves out `back`, and `blink()` shows it while off. `Color::BLACK` covers the effect below instead.

## Shows

A show is a `.lights` file of timed steps. Each step starts an effect on lamps or on a strip. The steps lie on tracks. A higher track covers a lower one. Where an effect of a higher track ends, the lower track shows again as though it had run the whole time. The [show player](../../../firmware/src/components/show-player.h) plays a show on the layer of the mode that runs it. A lamp, a group or a strip the config does not know is an error with the file, the line and the column.

A computer on the USB port plays its colors on the LEDs through the [live lights](../../../firmware/src/host/live-lights.h) while no game runs. The Arcade plays its light shows and its brightness calibration on the machine this way. The computer works out every effect, and the lighting driver still holds the LEDs under the adapter's cap.

## Brightness

A game sets how bright the playfield lights and the ambient lights may be at most, each from 0 to 1. The value is a share of an LED's full brightness, so 0.5 gives half of it. Both start at 1. `clear()` sets them back to 1 between two games.

The playfield lights always reach their brightness. The ambient lights get what the adapter's current leaves beside them. The component works that out in every frame, so a game sets a color and gets it as bright as the moment allows. A strip in a single color may shine brighter than a white one, since it draws less. The [lighting design](../../parts/lighting/design.md#current-ceiling) gives the limits for both adapters.

A blinking playfield would make the ambient lights brighter in every pause. The component therefore keeps the playfield's current reserved for a second after the playfield last drew it, and then releases it slowly. When the playfield brightens, the ambient lights dim in the same frame.

An ambient LED counts with its color at full value, however dim the effect shows it. The limit therefore stays the same while a strip fades in, and the fade keeps its shape.

## Frames

The main loop calls `update(now)` in every pass. Every 10 ms, `update()` works out what every effect shows at that moment, from the time since the effect began. The lamps change only when `update()` works out a new frame. For each lamp, it writes the color of its top effect into the lamp's chain. A lamp of the playfield gets its color scaled to the playfield brightness, and a lamp of the perimeters or the ceiling to the brightness the frame leaves for it. `update()` then hands the frame to the lighting driver without waiting.

Playfield inserts of one size look equally bright whether one LED lights them or three, so each LED of a playfield lamp shows an even share of the lamp's color. The config's `lamps.led_shares` gives a larger insert a larger share, up to the whole color on every LED. A lamp of three LEDs keeps a third of the steps of each color on each LED, so its dim colors change in coarser steps. A lit color never rounds to dark, so the lowest step of a color shows on every LED of such a lamp.

With the 3 A adapter a lamp of three LEDs or more lights every second one from its first, so a lamp of three lights its first and its last. The lit LEDs share the color, so the lamp stays as bright as with the 6 A adapter. A lamp of two lights both. The config's `lamps.leds_3a` names the LEDs that light for a single lamp, such as one LED of a lamp of two.

10 ms were chosen so that every frame has been sent well before the next one starts. `show()` therefore never has to wait. Sending a frame takes at most 2.75 ms for the longest chain in the machine. 10 ms are also short enough for fades and runs to change smoothly. A shorter period would only take more time from the main loop.

## Config

Each group's chain and LEDs stand in the [machine config](config.md), under `lamps.perimeter_left`, `lamps.perimeter_right`, `lamps.ceiling`, `lamps.playfield_lower`, `lamps.playfield_middle` and `lamps.playfield_upper`. The named groups stand under `lamps.groups`:

```yaml
lamps:
  perimeter_left: { chain: A, leds: …, gaps: [[…, …], …], heights: [[…, …], …] }
  playfield_middle:
    chain: E
    leds: …
    lamps:
      scoop: …
      target_left: [ …, … ]
  groups:
    targets: [target_left, target_right]
```

| Key under a group | Default | Range |
|---|---|---|
| `chain` | none | A to F |
| `leds` | none | 0 to 160 LEDs |
| `lamps` | none | playfield sections only: each lamp's name with its LED, or the list of its LEDs, counted from 0 on the section's chain |
| `gaps` | none | strips only: the hidden stretches, each as its first LED and its count |
| `heights` | none | perimeters only: LEDs with their height in mm above the playfield's lower end, each as the LED and its height, in the order of the LEDs |

A named group under `lamps.groups` is the list of its lamps' names.

A group without a chain holds no lamps. A chain carries one group, so a later group that names a taken chain holds no lamps. The lighting driver takes each chain's LEDs from the groups.

`begin()` leaves out each entry of the config that holds a mistake and goes on with the rest.

A perimeter without heights places its LEDs one LED spacing of the strip apart, its first LED at the playfield's lower end.

## Interface

The component's interface stands in [`firmware/src/components/lamps.h`](../../../firmware/src/components/lamps.h), the colors and the effects in [`lamp-effects.h`](../../../firmware/src/components/lamp-effects.h), the shows and their format in [`show-player.h`](../../../firmware/src/components/show-player.h).
