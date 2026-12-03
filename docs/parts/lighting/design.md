# Lighting

Every light of the modification is an RGB LED whose color is set separately. The Teensy drives the lights on multiple chains through level shifters.

## Stock lighting

The stock lights are single-colored, soldered to the mainboards or switched only in groups, so none of them can be reused. [`research/Rokr/4_lighting.md`](../../research/Rokr/4_lighting.md) lists them.

## LEDs

The modification keeps the stock light positions but also adds new lights for game mechanics. 

Most lights come from a cuttable strip of WS2812B LEDs, 2 m long and 2.7 mm wide. This format also barely fits the stock plastic trenches along the playfield's side panels. A WS2812B is an RGB LED with its own controller. It takes its color from a data line and passes the remaining data on to the next LED, so the LEDs on one data line form a chain. A segment is a piece cut from the strip and fitted at one place. The segments of a chain are wired one after the other.

A playfield light may instead be cut from a [BTF-Lighting WS2812B-2020 strip 5 mm wide](../../research/Custom/ws2812b-2020-strip.md). Its LEDs take the same data and draw no more than the SEZO's, so they go into the same chains and the current ceiling below holds for them.

The sides and the diorama ceiling take 115.5 cm of the strip and the other stock positions about 45 cm.

The ball count board P28 is taken out whole and kept intact. Six LEDs take its positions.

## Light layout

Positions follow the stock inventory in [`research/Rokr/4_lighting.md`](../../research/Rokr/4_lighting.md), with the three stock strips replaced by strips with 160 LEDs/m.

With the 3 A adapter the perimeters light only every second LED, as the [current ceiling](#current-ceiling) sets out. The table lists every LED planned and the ones the 3 A adapter lights. The 6 A adapter lights them all.

| Location | Chain | LEDs | Lit with 3 A |
|---|---|---|---|
| Perimeter left | A | 79 | 40 |
| Perimeter right | B | 79 | 40 |
| Diorama ceiling | C | 26 | 26 |
| Playfield score stars | D | 10 | 10 |
| Drain | D | 1 | 1 |
| Shooter Lane Lights (stock: P28) | D | 6 | 6 |
| Inner and outer lane lights* | D | 4 | 4 |
| Track Arrows | E | 4 | 4 |
| Scoop* | E | 1 | 1 |
| Targets* | E | 4 | 4 |
| Bumper section | F | 4 | 4 |
| Top lane rollovers* | F | 3 | 3 |
| Playfield action lights* | D - F | 20 | 20 |
| **Total** |  | **241** | **163** |

A star marks a light that is new in this machine.

The LEDs are organized in chains by where they sit and by how the game uses them. There are two kinds:

1. Playfield lights are single lights that stand for something in the game, such as a bumper or a score star. A component switches each of them. They share chains by location, which keeps the chains and their wiring short. A playfield light may take several LEDs in a row of its chain for more brightness. Each of those LEDs counts in the table above and in the [current ceiling](#current-ceiling).
2. Ambient lights along the perimeter and in the ceiling act as strips. Effects run along a strip as a whole, so the game never needs to know which LED is which. Each strip forms a chain, since the three together hold 184 of the 241 LEDs.

Chains A to C are the three ambient strips. Chain D covers the lower playfield, chain E the middle and chain F the upper playfield.

The new lights without a chain get one once their positions are fixed.

The locations of the **playfield action lights** are not yet decided. Their amount is estimated to plan for reserve. 

> [!TODO]
> Picture of the playfield with new light positions.

## Mounting

Each new playfield light sits in a hole drilled through the playfield. The hole is 6 to 10 mm wide, depending on the position. A 3D-printed diffuser plugs the hole, as in the stock machine, and the LED sits inside it. A light that stays out of sight needs no plug and a much smaller hole.

The perimeter segments lie in the transparent trenches along the side panels, like the stock strips. The ceiling segment is glued to the diorama ceiling, like the stock strip.

## Current ceiling

The strip's currents are [measured](../../research/Custom/sezo-ws2812b-strip.md), the colors on a piece of two LEDs cut from it and the dark draw on the whole strip. At full brightness one LED draws 5.55 mA for red, 6.15 mA for green and 6.1 mA for blue, 17.8 mA for white. Its controller draws 0.42 mA even while the LED is dark, 0.1 A for all 241 LEDs.

This machine is designed for power supplies which deliver 3 to 6 A. The [power design](../power/design.md#adapter) reserves 0.91 A for the permanent consumers, the Teensy with its SD card, the audio, the display, the IR board and the servo at rest. Not counting solenoids here, that leaves at least 2.09 A for the lighting.

The adapter's rating is set in the [machine config](../../firmware/components/config.md). The [lighting driver](../../firmware/drivers/lighting.md) picks the matching profile from that setting at start-up. It works out the ambient lights' limit with the sum below for the LEDs the config places, so the limit follows the layout. The table gives the limits of the planned layout. A brightness is FastLED's value from 0 to 255. The 3 A config is the default and fallback setting for any error case.

| | 3 A adapter | 6 A adapter |
|---|---|---|
| Perimeter LEDs lit | every second, 80 | all, 158 |
| Playfield lights, brightness at most | 255 | 255 |
| Ambient lights, brightness at most | 110 | 128 |
| Cap | 2 A | 2.92 A |

The playfield lights may reach full brightness. The ambient lights may reach what the cap leaves in FastLED's sum with the whole layout at full white, rounded down to a brightness value. They need no more than 128 in any case. Within these limits a game sets the brightness of both itself, as the [lamps component](../../firmware/components/lamps.md#brightness) describes. With the 6 A adapter the cap leaves room for three coils pulling at once. With the 3 A adapter the lighting at its cap leaves no room for a coil. A pull-in then draws past the adapter, as the power design describes.

The lighting driver holds the cap with FastLED's `calculate_max_brightness_for_power_mW()`. Before each frame it dims every light until the sum fits the cap. FastLED works out the sum from the measured currents, which the driver hands it as its power model. Inside the brightness limits above the whole layout stays under the cap in that sum, so the driver dims nothing in play.

## Circuit

![Lighting board: level shifter and chain outputs](lighting-schematic.svg)

The lighting runs on two identical boards. The ambient board drives chains A to C, the perimeters and the ceiling. The playfield board drives chains D to F.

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

A series resistor sits in each data line at the buffer's output. On a long cable it damps the ringing a steep edge would cause. If a data wire touches 5 V or ground, the 330 Ω resistor also limits the output's current to 18 mA, inside the 35 mA the output is rated for. It then carries under half of the 0.25 W the resistor kit rates it. The value lies above the 47 to 220 Ω PJRC names as probably best for matching the wire. With the wire and the first LED's input estimated at 150 pF, it shortens a high at that LED by 91 ns at most. With the 20 ns the input resistor costs, that stays inside the LED's 150 ns tolerance.

### Supply

Each board takes the machine's 5 V at its power input and passes it on to its three chain outputs. The buffer also takes its 5 V at that input. The input is a pair of 16 AWG solid wires, at most 30 cm long, screwed into a terminal at each end, so either board comes off. The board's ground comes over that pair from the power board's star point, so no ground wire runs from the Teensy.

> On the bench, with the Teensy on USB, connect the Teensy's GND with the board's GND from the power supply.

C1 sits at U1's supply pin. It delivers the short current peak the buffer draws each time it switches.

C2 is a 1000 µF electrolytic within 20 mm of the board's power input. It carries the board's rail when the LED current steps, until the current in the feed follows. Its impedance is at most 29 mΩ at 100 kHz. The cap holds for all chains together, so either board can draw all of it. The lighting driver spreads a rise over three frames: from one frame to the next the lights' total rises by at most a third of the cap. With the whole cap switching on that way on one board, its buffer keeps at least 4.79 V with the 3 A supply and 4.69 V with the 6 A supply. The pair's copper and the four terminal contacts are counted in that.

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
