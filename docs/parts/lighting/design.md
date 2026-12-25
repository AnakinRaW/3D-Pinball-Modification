# Lighting

Every light of the modification is an RGB LED whose color is set separately. The Teensy drives the lights on multiple chains through level shifters.

## Stock lighting

The stock lights are single-colored, soldered to the mainboards or switched only in groups, so none of them can be reused. [`research/Rokr/4_lighting.md`](../../research/Rokr/4_lighting.md) lists them.

## LEDs

The modification keeps the stock light positions but also adds new lights for game mechanics. 

Most lights come from a cuttable strip of WS2812B LEDs, 2 m long and 2.7 mm wide. This format also barely fits the stock plastic trenches along the playfield's side panels. A WS2812B is an RGB LED with a built-in controller. It takes its color from a data line and passes the remaining data on to the next LED, so the LEDs on one data line form a chain. A segment is a piece cut from the strip and fitted at one place. The segments of a chain are wired one after the other.

A playfield light may instead be cut from a [BTF-Lighting WS2812B-2020 strip 5 mm wide](../../research/Custom/ws2812b-2020-strip.md). Its LEDs take the same data and draw no more than the LEDs of the strip above. They therefore go into the same chains. The current ceiling below holds for them as well.

The sides and the diorama ceiling take 115.5 cm of the strip and the other stock positions about 45 cm.

The ball count board P28 is taken out whole and kept intact. Six LEDs take its positions.

## Light layout

Positions follow the stock inventory in [`research/Rokr/4_lighting.md`](../../research/Rokr/4_lighting.md), with the three stock strips replaced by strips with 160 LEDs/m.

Each perimeter runs hidden for a stretch, whose LEDs stay dark. With the 3 A adapter the perimeters light only every second visible LED, as the [current ceiling](#current-ceiling) sets out. A playfield light of three LEDs or more does the same, as the [lamps component](../../firmware/components/lamps.md#frames) sets out. The table lists every LED planned and the ones the 3 A adapter lights. The 6 A adapter lights them all except the hidden ones.

| Location | Chain | LEDs | Lit with 3 A |
|---|---|---|---|
| Perimeter left | A | 79 | 30 |
| Perimeter right | B | 79 | 32 |
| Playfield score stars | C | 21 | 20 |
| Drain | C | 3 | 2 |
| Inner and outer lane lights* | C | 4 | 4 |
| Diorama ceiling | D | 26 | 26 |
| Shooter Lane Lights (stock: P28) | E | 6 | 6 |
| Track Arrows | E | 12 | 8 |
| Targets* | E | 2 | 2 |
| Scoop* | F | 1 | 1 |
| Bumper section | F | 8 | 8 |
| Top lane rollovers* | F | 3 | 3 |
| **Total** |  | **244** | **142** |

A star marks a light that is new in this machine.

The LEDs are organized in chains by where they sit and by how the game uses them. There are two kinds:

1. Playfield lights are single lights that stand for something in the game, such as a bumper or a score star. A component switches each of them. They share chains by location, which keeps the chains and their wiring short. A playfield light may take several LEDs in a row of its chain where they fit its insert better. Its LEDs share its color evenly, so it shines as bright as a light of one LED, unless the config gives it a larger share. Each of those LEDs counts in the table above. The [current ceiling](#current-ceiling) charges each LED with its light's share, so a light of three LEDs at the even share costs about what a light of one LED costs.
2. Ambient lights along the perimeter and in the ceiling act as strips. Effects run along a strip as a whole, so the game never needs to know which LED is which. Each strip forms a chain, since the three together hold most of the LEDs.

Chains A, B and D are the three ambient strips. Chain C covers the lower playfield. Chain E covers the middle and the shooter lane. Chain F covers the upper playfield and the scoop.

> [!TODO]
> Picture of the playfield with new light positions.

## Mounting

Each new playfield light sits in a hole drilled through the playfield. The hole is 6 to 10 mm wide, depending on the position. A 3D-printed diffuser plugs the hole, as in the stock machine, and the LED sits inside it. A light that stays out of sight needs no plug and a much smaller hole.

The perimeter segments lie in the transparent trenches along the side panels, like the stock strips. The ceiling segment is glued to the diorama ceiling, like the stock strip.

## Current ceiling

The strip's currents are [measured](../../research/Custom/sezo-ws2812b-strip.md). The colors were measured on a piece of two LEDs cut from it, the dark draw on the whole strip. At full brightness one LED draws 5.55 mA for red, 6.15 mA for green and 6.1 mA for blue, 17.8 mA for white. Its controller draws 0.42 mA even while the LED is dark. All LEDs of the layout together draw 0.1 A that way.

This machine is designed for power supplies which deliver 3 to 6 A. The [power design](../power/design.md#adapter) reserves 0.91 A for the permanent consumers, the Teensy with its SD card, the audio, the display, the IR board and the servo at rest. Without the solenoids, that leaves at least 2.09 A for the lighting.

The adapter's rating is set in the [machine config](../../firmware/components/config.md). The [lighting driver](../../firmware/drivers/lighting.md) picks the matching profile from that setting at start-up. The 3 A profile is the default and the fallback after any error.

The playfield lights stand for the game, so they get the current they ask for. The ambient lights share what the cap leaves. The [lamps component](../../firmware/components/lamps.md#brightness) works that out for every frame, from what the playfield shows in it and from the ambient lights' colors. A single color draws about a third of white, so it may shine brighter than white.

The table gives the limits of the planned layout. Each playfield light shows the share of its color per LED that the [machine config](../../firmware/components/config.md) gives it, the even share by default. A brightness is FastLED's value from 0 to 255. A row for the ambient lights has all of them lit in one color.

| | 3 A adapter | 6 A adapter |
|---|---|---|
| Perimeter LEDs lit | every second visible one | every visible one |
| Playfield lights, brightness at most | 255 | 255 |
| White ambient lights, playfield in full white | 190 | 128 |
| Yellow ambient lights, playfield in full white | 255 | 195 |
| Red, green or blue ambient lights, playfield in full white | 255 | 255 |
| White ambient lights, playfield dark | 255 | 128 |
| Cap | 2 A | 2.92 A |

With the 6 A adapter every visible perimeter LED is lit, and a white one stays at 128 even where the cap leaves more. A perimeter strip then draws about as much as one with the 3 A adapter in full white. How warm a strip gets in its trench beyond that is not measured. A color that draws less than white may go as far beyond 128 as it takes to draw the same.

A game sets the most brightness of the playfield and of the ambient lights itself. With the 6 A adapter the cap leaves room for three coils pulling at once. With the 3 A adapter the lighting at its cap leaves no room for a coil. A pull-in then draws past the adapter, as the power design describes.

Before each frame the lighting driver dims every light until FastLED's sum of the measured currents fits the cap. The ambient lights already keep to what the cap leaves, so the driver dims nothing in play.

## Circuit

![Lighting board: level shifter and chain outputs](lighting-schematic.svg)

The lighting runs on two identical boards. The ambient board drives chains A to C, the perimeters and the lower playfield. The playfield board drives chains D to F, the ceiling and the rest of the playfield.

### Level shifting

A Teensy pin outputs only 3.3 V. The LED chain needs at least 3.5 V for a high bit, so the data lines need level shifting to 5 V.

#### One CD74HCT125E

One CD74HCT125E on each board shifts the data lines to 5 V. It has four channels. Its inputs accept 3.3 V as a valid high. Three of the channels carry the board's chains.

| Connection | Requirement |
|---|---|
| VCC, pin 14 | 5 V. The part is specified from 4.5 to 5.5 V and has no 3.3 V operating range |
| Decoupling | C1, 100 nF between pin 14 and pin 7, under 10 mm from pin 14 |
| OE, pins 1, 4, 10, 13 | All to ground. OE is active low, and an open OE leaves the output in high impedance |
| Used inputs | 2.2 kΩ from the Teensy pin to each, under 10 mm from the input. Each input has a clamp diode to VCC. With the machine off and the Teensy on USB, the resistor holds the pin's current into it to 1.6 mA |
| Unused inputs | To ground |

For the LEDs to read a high bit, each buffer has to put out at least 3.5 V. The buffer puts out at least 3.7 V.

The 2.2 kΩ resistors that protect the Teensy pins also slow the data edges slightly, but the signal still reaches the LEDs well inside their timing.

### Signal wiring

#### A series resistor sits in each data line

The resistor sits at the buffer's output. On a long cable it damps the ringing a steep edge would cause. If a data wire touches 5 V or ground, the 330 Ω resistor also limits the output's current to 18 mA, inside the 35 mA the output is rated for. It then carries under half of the 0.25 W the resistor kit rates it. The value lies above the 47 to 220 Ω PJRC names as probably best for matching the wire. With the wire and the first LED's input estimated at 150 pF, it shortens a high at that LED by 91 ns at most. With the 20 ns the input resistor costs, that stays inside the LED's 150 ns tolerance.

### Supply

Each board takes the machine's 5 V at its power input and passes it on to its three chain outputs. The buffer also takes its 5 V at that input. The input is a pair of 18 AWG stranded wires, at most 30 cm long. Each end carries a ferrule and is screwed into a terminal, so either board comes off. The board's ground comes over that pair from the power board's star point, so no ground wire runs from the Teensy.

> On the bench, with the Teensy on USB, connect the Teensy's GND with the board's GND from the power supply.

C1 sits at U1's supply pin. It delivers the short current peak the buffer draws each time it switches.

C2 is a 1000 µF electrolytic within 20 mm of the board's power input. It carries the board's rail when the LED current steps, until the current in the feed follows. Its impedance is at most 29 mΩ at 100 kHz. The lighting's current cap holds for all chains together, so either board can draw the whole cap. The lighting driver spreads a rise over three frames: from one frame to the next the lights' total rises by at most a third of the cap. When the whole cap switches on that way on one board, its buffer keeps at least 4.78 V with the 3 A supply and 4.68 V with the 6 A supply. Those figures include the pair's copper and the four terminal contacts.

## Teensy pins

| Signal | What the pin has to be |
|---|---|
| Data of chains A to F | A FlexIO2 output for each chain, so one FlexIO2 timer clocks all six. |

[`pin-assignment.md`](../../pin-assignment.md) lists the pins and what they cost elsewhere in the build.

## Firmware

The [lighting driver](../../firmware/drivers/lighting.md) sends the frames to the chains. The [lamps component](../../firmware/components/lamps.md) organizes the lamps in groups and runs the effects the game sets on them.

## Part list

| Qty | Part | Where |
|---|---|---|
| 1 | SEZO WS2812B strip, 2.7 mm wide, 160 LEDs/m, 2 m | the perimeters, the ceiling and the playfield segments |
| 1 * | BTF-Lighting WS2812B-2020 strip, 5 mm wide, 160 LEDs/m, 1 m | playfield lights, in place of SEZO segments |
| 2 | CD74HCT125E quad buffer, DIP-14 | U1 on each board, the level shifter |
| 6 | 2.2 kΩ resistor | R1 to R3 on each board, from the Teensy pins to the buffer inputs |
| 6 | 330 Ω resistor | R4 to R6 on each board, in the data lines at the buffer outputs |
| 2 | 100 nF ceramic capacitor | C1 on each board, at the buffer's supply pin |
| 2 | Rubycon 16ZLH1000MEFC8X20, 1000 µF, 16 V | C2 on each board, at J-AMBIENT-PWR and J-PLAYFIELD-PWR |

## Sources

- [SEZO WS2812B LED strip](https://amzn.eu/d/0jcgB8mw): the strip's length, its 2.7 mm width and its 160 LEDs/m, as the supplier states them
- [OctoWS2811](https://www.pjrc.com/teensy/td_libs_OctoWS2811.html): buffer chip and series resistor guidance
- [i.MX RT1060 reference manual](https://www.pjrc.com/teensy/IMXRT1060RM_rev3.pdf), Rev. 3, FlexIO and IOMUXC: the shifters and the timer that send the chains, and the FlexIO2 signals on the chains' pins
- [TI CD74HCT125 datasheet](https://www.ti.com/lit/ds/symlink/cd74hct125.pdf), document SCHS415A: pin functions, 4.5 to 5.5 V supply range, active low OE, output voltage at 4 mA, the input levels, the input clamp diodes and their current, the input capacitance and the longest input edge
- [Rubycon ZLH datasheet](https://www.rubycon.co.jp/wp-content/uploads/catalog-aluminum/ZLH.pdf): C2's impedance, 16ZLH1000MEFC8X20, read from [DigiKey's listing](https://www.digikey.de/en/products/result?keywords=16ZLH1000MEFC8X20)
- [`parts/solenoid/design.md`](../solenoid/design.md): the feed's inductance
- [`research/Rokr/4_lighting.md`](../../research/Rokr/4_lighting.md): stock LED inventory, strip lengths and LED spacing, housing dimensions
- [`research/Rokr/1_power-supply.md`](../../research/Rokr/1_power-supply.md): measured solenoid current, stock load inventory
- [`research/teensy-4.1.md`](../../research/teensy-4.1.md): 3.3 V logic, per-pin current
