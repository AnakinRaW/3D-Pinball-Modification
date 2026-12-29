# Contacts

A contact closes an input of the port expander to GND while a ball touches it. The drain's ball store and the playfield's hit targets are built from such contacts.

## Drain ball store

The ball store in the [drain](../../firmware/components/drain.md#ball-store) holds up to two balls in front of the seesaw. Three conductive foils from the spare parts of the stock machine sense them.

| Foil | Lies | Wired to |
|---|---|---|
| front | on the track floor between the seesaw's two fingers, which stand 9 mm apart | E-2 of the port expander |
| back | on the track floor behind the rear finger, up to the store's entry | E-1 of the port expander |
| wall | on the track's side wall, along both places | GND on the [port expander board](../port-expander/design.md) |

The front foil ends and the back foil begins at the rear finger's hole through the track.

The front finger stands 8 mm from the side wall and the rear finger 7.5 mm, measured to their centers. Both stand farther from the wall than the middle of a ball that leans against it, so they press the ball toward the wall. The front finger stands farther out than the rear one, which lets the front ball pass it more easily in a release. The front finger's hole is 2.5 mm wide. The rear finger's hole is 2.8 mm wide and leaves the finger more play. The [separator page](../../../tools/separator/separator.html) draws the drilling pattern.

A stored ball rests on a floor foil and leans against the wall foil. It thereby ties that floor foil to GND. The track has to hold every ball in the store against the side wall, because a ball off the wall closes nothing. The track floor is therefore sanded with very fine sandpaper until it falls toward the wall foil. It is sanded to fall toward the exit as well, so the front ball rolls off once the front finger sinks.

A ball touches the floor in a single point. It therefore never closes both floor foils at once. One ball never reads as two. Two balls that touch each other change no reading, because each of them already ties its floor foil to the wall foil at GND.

## Hit targets

A hit target is a contact that the ball closes when it hits the target.

### Bells

The stock machine has two bells. To reuse them as hit targets, each bell needs to form a contact with a conductive foil at GND. A ball that hits a bell touches the foil and the bell at once. The bell then sits at GND.

The bells therefore need to have their paint removed with sandpaper, so the ball meets bare metal there. The foil is a conductive fabric tape glued onto the playfield. It gives way under the ball, so it makes better contact than a metal sheet. Because of the targets' design, this foil must not touch the bumper foil.

The foil is one piece around the bell. A fast ball can jump at an edge of the foil and then ring the bell without touching the foil. The parts around a bell leave little room for the foil, so it fills that room and its edges are pressed flat.

A washer under each bell raises it. A rolling ball climbs a little on the bell as it hits, because the bell's surface rubs against the turning ball. That lifts the ball off the foil. A raised bell meets the ball higher up and presses it down onto the foil instead.

Bell 1 is wired to the input E-6 of the port expander and bell 2 to E-7. J-PE-BELLS on the [port expander board](../port-expander/design.md) carries a GND pin beside each bell's input. Both GND pins are wired to the foil.

### Stand-up targets

> [!TODO]

## Circuit

![Contacts on the port expander](contacts-schematic.svg)

### Signal

Each floor foil of the ball store and each hit target closes an input of the [port expander](../port-expander/design.md) U1 to GND. U1's internal pull-up holds an open input high. A closed contact pulls its input under U1's low threshold.

U1 copies its inputs at every change, so a closure reaches the Teensy however short it is.

## Firmware

The [contact driver](../../firmware/drivers/contacts.md) publishes each closure as `CONTACT_CLOSED`. The ball store's foils are sources `0` and `1`, which the [drain component](../../firmware/components/drain.md) reads. The bells are sources `5` and `6`.

## Known limitations

A very hard hit on a bell can go uncounted, although the bell rings.

## Part list

| Qty | Part | Where |
|---|---|---|
| 2 | stock bell, paint removed with sandpaper | bell 1 on E-6, bell 2 on E-7 |
| 2 | washer | under each bell, which it raises |
| 1 | conductive fabric tape with conductive adhesive | glued onto the playfield around the bells, wired to the GND rail |
| 3 | conductive foil from the spare parts of the stock machine | glued into the ball store, the front foil on E-2, the back foil on E-1, the wall foil wired to the GND rail |
| shared | Microchip MCP23008-E/P | U1, listed and counted in the [port expander](../port-expander/design.md#part-list) |

## Appendix: derivations

[`figures.py`](../../../model/parts/contacts/figures.py) computes the figures below.

### Levels

```
LEVELS    U1's weak pull-up current, at most       115 µA
          the ball's contact, as at a shell        30 Ω
          a touched bell's input, at most        = 3.5 mV
          the 3V3 rail, at least                   3.267 V
          U1's low threshold, of the rail          20 %
          that threshold, at least               = 0.65 V
          the ball's contact, at most            = 5.68 kΩ
```

### Drain ball store

```
STORE     a stored ball's floor foil and wall
          foil in series                         = 60 Ω
          a stored ball's input, at most         = 6.9 mV
```

## Sources

- [`datasheets/MCP23008-MCP23S08-Microchip.pdf`](../../datasheets/MCP23008-MCP23S08-Microchip.pdf), DS20001919F: the low threshold D031 and the pull-up current D070
- [`parts/solenoid/design.md`](../solenoid/design.md#sense): the ball's measured contact between foil and shell
- [`parts/port-expander/design.md`](../port-expander/design.md): U1 and its inputs
- [`research/teensy-4.1.md`](../../research/teensy-4.1.md): the 3V3 rail
