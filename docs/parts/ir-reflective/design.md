# IR ball sensing
## Requirements

The IR channels are how the game knows where the ball is.

| | |
|---|---|
| **Moving ball** | Report a ball crossing a point on the track, fast enough that a plunger launch is not missed |
| **Resting ball** | Report a ball at rest in a position, a lock or the drain trough, for as long as it stays there |
| **Robustness** | Hold both while environmental light changes during a game |
| **Sensor count** | Up to sixteen positions on one board. Sixteen is the case every figure is derived at. A smaller count only relaxes it |
| **Isolation** | No conductor drives current into a Teensy pin while the Teensy is unpowered, in any state and in any switching order. |

## TL;DR from the stock machine

The stock board, its measurements and its reconstructed circuit are documented in [`research/Rokr/2_ir-reflective-sensor-p33.md`](../../research/Rokr/2_ir-reflective-sensor-p33.md). The interface established there is:

- Pin 1 supply,
- Pin 2 phototransistor emitter output,
- Pin 3 IR LED cathode

There is no ground pin, and no current limit for the LED on the sensor board.

The stock machine pulses the emitters to keep ambient light out of the reading.

## Design

IR sensors tell this modification whether a ball has passed a point on the playfield or rests at one.

### Sensor boards

Three sensor boards come out of the stock machine. This modification keeps these boards, as they are already shaped for their install locations. Each new sensor board takes over their three-pin interface, so every channel is sensed the same way.

The [break beam](../break-beam/design.md) at the drain plugs into J-IR-BEAM. Its carrier board takes the same interface. A ball lowers its reading and raises a reflective channel's.

The QRE1113 under the track past the seesaw serves the [drain component](../../firmware/components/drain.md)'s `exit` and plugs into J-IR-EXIT. The track's hole covers half of its view, so its emitter resistor is 68 Ω.

The two QRE1113 of a side's inlanes sit on one board, the QRE pair board, and its cable has four conductors. They share the 3.3 V and one LED cathode, so one resistor of 100 Ω carries the current of both emitters. Each emitter thereby gets about the current that 220 Ω gives a single one. Each sensor keeps a separate signal line and channel.

Two emitters on one resistor split its current by their forward voltages, so the two sensors of a pair may differ in brightness. The build values are taken per channel and cover that difference. Even one emitter carrying the whole current stays inside its rating.

![QRE pair board on perfboard](qre-pair-board.svg)

Each sensor's header at the IR board carries the sensor's name. The firmware's config counts the channels from 0, so it names the channel below by one less.

| Header | Sensor | Channel | Emitter resistor |
|---|---|---|---|
| J-IR-GREEN | the green ramp, stock board | 1 | R1, 100 Ω |
| J-IR-FREE1 | free | 2 | R2, 220 Ω |
| J-IR-SCOOP | the scoop, OPB608A | 3 | R3, 100 Ω |
| J-IR-FREE2 | free | 4 | R4, 220 Ω |
| J-IR-ORBIT | the U lane, QRE1113 | 5 | R5, 220 Ω |
| J-IR-BLUE | the blue ramp, stock board | 6 | R6, 100 Ω |
| J-IR-INLANE-L | the left inlanes, QRE pair board | 7 and 8 | R7, 100 Ω |
| J-IR-EXIT | the drain's exit, QRE1113 | 9 | R9, 68 Ω |
| J-IR-BEAM | the break beam at the drain | 10 | R10, 220 Ω |
| J-IR-CROC | the red ramp behind the crocodile, stock board | 11 | R11, 100 Ω |
| J-IR-INLANE-R | the right inlanes, QRE pair board | 12 and 13 | R12, 100 Ω |
| J-IR-TOP1 to J-IR-TOP3 | the three top lanes from the left, QRE1113 | 14 to 16 | R14 to R16, 220 Ω |

### Central board

A central IR board connects the sensor boards to the Teensy microcontroller and carries their supply.

### Power Supply Design: 5 V vs 3.3 V

Either supply design can carry the ball sensing. The stock machine supplies these boards from 5 V. Nothing on them asks for more than 3.3 V.

This modification chooses a **3.3 V supply design**. Teensy pins are not 5 V tolerant, so a 3.3 V board keeps the whole low-voltage side in one domain. The board takes its 3.3 V from outside, either from the Teensy or from a regulator module ([see below](#supply-and-input-filter)).

A 5 V board would need no regulator. It was rejected for two reasons:

1. Putting 5 V into the design unnecessarily raises the risk that a Teensy pin sees overvoltage
2. A sensor reading is measured against the supply, so when the supply moves the reading moves with it. A 5 V design takes its supply straight from the machine, where [lighting](../lighting/design.md) and solenoids move it. A separate 3.3 V supply holds the rail steady.

## Design A: Continuously lit LED, rejected

In this design the emitter burns continuously. The level itself is the measurement: a ball is a rise above what the empty track returns. Nothing cancels ambient light out of that reading, so the location has to be dark.

Pin 3 sits permanently at GND through 220 Ω. Pin 2 reaches the input across a 10 kΩ pull-down to GND. The emitter runs at 9.4 mA nominal and 10.3 mA at V<sub>OUT</sub> max with V<sub>F</sub> min. The node ceiling is 2.98 V.

![Design A: continuously lit LED, rejected](continuous-schematic.svg)

The phototransistor cannot tell where the IR came from, so the input carries the sum of the emitter's reflection and all ambient IR: daylight, lamps, light bounced off nearby objects.

| Objection | Evidence |
|---|---|
| Ambient movement swamps the signal | In the test build, small movements near the sensor shifted the level by several times what the 9 mm ball produces. A fixed threshold no longer separates ball from disturbance |
| Not calibratable | The baseline moves with time of day, room lighting and playfield surroundings. A threshold calibrated at build time is wrong an hour later. Direct sunlight can saturate the phototransistor outright |
| The stock machine does not do it either | It pulses at 333 Hz and subtracts, [as measured](../../research/Rokr/2_ir-reflective-sensor-p33.md) |

The design works where a location stays dark, as in a tunnel or under the playfield. There it delivers up to 4× the signal of a pulsed channel. That gain does not pay for carrying two designs at once, so every channel uses Design B.

## Design B: Pulsing IR measurement

This follows the principle of the stock machine. The emitter is pulsed and every channel is read twice, once lit and once dark. The difference is the emitter's light, so ambient light cancels out of the reading whatever it does.

One transistor switches all emitters together, so a single Teensy pin controls the whole bus. Each phototransistor works into a separate pull-down and is read independently in both phases.

![Chosen variant: pulsed LED with differential measurement](pulsed-schematic.svg)

| Net | Wiring |
|---|---|
| Supply | Pin 1 of every sensor board to the board's 3.3 V |
| Signal, per channel | Pin 2 of each board to an analog input, with a 4.7 kΩ pull-down to GND at the sensor-side node. The pull-down converts the photocurrent into a voltage; without it the output carries no measurable signal |
| LED drive, common | The LED cathode of each board through a separate resistor to a shared LED bus, 220 Ω on most channels. The bus goes to the drain of one switching transistor, source to GND, gate driven through a 2.2 kΩ from the isolator's CLOCK output, with a 100 kΩ pull-down to GND at the gate |
| Ground | No ground line runs to the sensor boards. The returns are Pin 2 through its pull-down and Pin 3 through its 220 Ω and the transistor |

Every value here is derived in [the appendix](#appendix-derivations).

Everything here is per channel and holds at any channel count. The totals of the bus and the supply depend on how many channels are populated and stand under [supply](#supply-and-input-filter).

## Adjustment knobs

What a channel delivers is one number: the LED-on reading minus the LED-off reading. It is small without a ball and jumps up when a ball passes. The firmware compares that jump against a threshold calibrated per channel. Channels may therefore carry different resistor values. A swap on one moves only that channel's reading.

| Issue | Reason | Change |
|---|---|---|
| One channel catches the ball sometimes and misses it sometimes, while its neighbors are reliable. The jump is there, but too small to threshold against | Too little IR comes back: that sensor sits further from the ball, at a worse angle, or over a duller patch | Make its emitter brighter: that channel's **220 Ω → 150 Ω**, raising it from 9.4 to about 13.7 mA nominal, 15.2 mA worst case |
| One channel sits near the top of its range whether a ball is there or not, so a ball cannot push it any higher. It either never reports one or reports one permanently | Ambient IR alone already drives the phototransistor to its limit, leaving no headroom for the reflection | Make it less sensitive: that channel's **4.7 kΩ → 2.2 kΩ**, or 1.5 kΩ where that is not enough. The same photocurrent then produces less voltage, so the range opens up again |

### Limits

A swap has to pass two checks.

#### 1. For the channel itself

| Resistor | Range | Set by |
|---|---|---|
| Emitter, QRE1113 | <u>57 Ω</u> … 220 Ω | **Below:** the emitter burns out. At V<sub>OUT</sub> max and the hot V<sub>F</sub> its current passes the 37.5 mA that its power rating leaves at the sensors' highest temperature. **Above:** the datasheet characterizes the detector at 20 mA only, which no channel reaches. 220 Ω is the largest value the bench tested |
| Emitter, OPB608A | <u>74 Ω</u> … 100 Ω | **Below:** the emitter burns out past the 34 mA its power rating leaves at the sensors' highest temperature. **Above:** at 220 Ω the bench saw no ball |
| Emitter, stock board | <u>53 Ω</u> … 433 Ω | **Below:** the emitter burns out past the 40 mA that its I<sub>F</sub> absolute maximum leaves at the sensors' highest temperature. **Above:** the emitter current drops below the 4 mA the detector is characterized at. The datasheet says nothing about what comes back there |
| Pull-down | 1 kΩ … 5 kΩ | **Below:** the gap between a ball and a clear track shrinks into the noise. At 1 kΩ, 36.6 µA gives about 11 steps of a ten-bit read. **Above:** the converter cannot read a source this large in the time it has and mixes one channel into the next. The same room light also makes more voltage, until it alone fills the range a ball would need |

*The <u>underlined</u> bound destroys hardware when crossed; the others stop the channel from working and damage nothing.*

#### 2. For the whole board
```
Σ (U_R / R_emitter)  +  Σ (3449 mV / (1585 Ω + R_pull-down))  +  I_fixed  MUST BE ≤  I_supply

where  U_R = 2314 mV on a QRE1113, 2269 mV on a stock board, 2539 mV on the OPB608A
       I_supply = 500 mA and I_fixed =  8.3 mA  fed from the module, all channels
       I_supply = 250 mA and I_fixed = 18.6 mA  fed from the Teensy's 3V3 pin on the
                                               bench, eight channels at most
```

## Pin allocation

[`pin-assignment.md`](../../pin-assignment.md) lists the pins this subsystem takes and what each one locks out. These constraints set the choice:

- The SPI bus is reserved for the converters. A second device on this bus will not work reliably, because U3 drives MISO whenever the Teensy is powered, even while no converter is selected. Each converter adds only a chip select.
- The two chip selects need no special function. The clock line takes a PWM channel, so the timer hardware switches the emitter pulse instead of an interrupt.

## Software

### Design

The IR sensing is a library with an interface for initialization and reporting. The library is also the driver: it pulses the emitters, keeps the timing, and calibrates and evaluates the channels.

The library publishes events. Two event kinds, one level query and initialization are the whole interface.

| | |
|---|---|
| `BALL_DETECTED` | a ball has arrived over a channel |
| `BALL_RELEASED` | the ball has gone again |
| `getState()` | the current state, and how long the channel has held it, for logic that asks rather than reacts |

Both events carry the channel and the moment of detection. They go into the event queue that [`input-handling.md`](../../firmware/input-handling.md) describes. `Released` also carries the dwell in milliseconds.

### Driver

The driver measures, compares and reports. A ball over a sensor reflects more IR back and raises the reading. A cycle has two phases. The driver reads every channel in both, once with the emitters lit and once with them dark. It compares the difference between lit and dark against the channel's threshold.

This comparison cancels steady ambient light. Flickering light from the build's LEDs or from the room still changes between the two phases. The driver therefore takes the mean of the dark reading before the lit phase and the dark reading after it. A cycle starts on a dark phase, so a value is complete after 3 phases, in the cycle after its lit phase.

```
dark        mean(dark_now, dark_next)
value       lit − dark
```

Each channel has two thresholds: a ball is detected above the higher one and released below the lower one. Thresholds are per channel, since sensors at different positions in the machine return different values. The ball detection threshold sits halfway between what that channel reads over a clear track and what it reads with a ball on it. The ball release threshold sits below the detection threshold by a margin the driver takes from the noise it measures at start.

```
clear      value over a clear track,     measured at build time, per channel
ball       value with a ball on it,      measured at build time, per channel
scale      how much of that the channel still returns, read at each start
threshold  scale × (clear + ball) / 2
release    threshold − margin,      margin from the noise floor read at each start
```
`clear` and `ball` are fixed in the code per channel. `scale` is measured at initialization as the ratio between what a channel returns now and what it returned when those two were taken. It takes out what has changed since, such as dust on the sensor or its aging. A channel may hold a ball at initialization, so the driver calibrates against whichever of `clear` and `ball` the reading sits nearer to.

A ball status change is reported once two readings in a row cross the same threshold. The second reading guards against false positives.

The driver is a state machine that a timer ticks. The tick keeps the measurement independent of the main loop and has to come on time.

Every channel is read as late in the phase as it can be. The sensor is still settling after the LED switches, so a later reading carries more signal. The driver knows how many channels are fitted. At initialization it places the read block so that the block ends with the phase and does not extend into the next one. The block also must not start before every sensor has passed half of its step after the LED switches. Before that instant a channel still carries more of the previous phase than of this one. The slowest sensor on the bench passes it 77 µs into the phase.

The stock machine limits how long a phase may be. Its emitter pulses with a measured 3 ms period. It needs both halves of that period to tell a ball from ambient light. A ball it catches therefore stays over the sensor for at least one full period.

The driver sets the phase length from the fitted channels and their resistors. It weighs the settling of the sensors against the rejection of noise.

Sensors differ in their collector current and in where they sit on the playfield, so one channel can be stronger or weaker than another. The driver reads the strongest channel first and the weakest last.

[`ir-sensing.md`](../../firmware/drivers/ir-sensing.md) documents the driver's initialization, the start-up calibration and further constraints. [`channel-model`](channel-model/index.html) is a static interactive page that computes the phase, the pull-down and the detection margin that follows from them.

## IR board

Two boards carry what the channels need. The IR board sits between the power distribution and the sensor boards. It holds the two converters, the LED switch, the supply and **up to sixteen channel positions**. Each position carries the circuit from Design B. The isolator U3 sits on the isolator board, between the IR board and the Teensy.

![IR board schematic](ir-board-schematic.svg)

![IR isolator board schematic](isolator-board-schematic.svg)

### Digital data reading

The channels are digitized on the board and cross to the Teensy over SPI. A Teensy analog input would measure the same node just as well. The difference shows while the Teensy is off. A node wired to an analog pin would then let the board's rail drive current into the Teensy ([below](#separating-power-rails)).

#### Multiplexing

Reading N channels on the Teensy directly would take N of its eighteen analog pins, among them pins that carry the I²C buses or the serial ports. Two analog-to-digital converters (ADC) on the IR board bring the pin cost down to one SPI bus and two chip selects.

The MCP3008 ([datasheet](../../datasheets/MCP3004-3008-Microchip.pdf)) is an eight-channel ten-bit ADC with an SPI interface, an internal channel multiplexer and a sample-and-hold. Two of them cover sixteen positions.

| Converter signal | Wiring |
|---|---|
| CH0 … CH7 | max eight channel nodes each, max sixteen across the pair |
| VREF, VDD | 3V3_ADC, the board's rail behind R39. The reference is the rail, so the reading is ratiometric |
| AGND, DGND | GND |
| CLK, DIN | from U3 over J-IR-ISO, one lead per device |
| DOUT | through R37 or R38 and a separate lead to U3, one device at a time under its chip select |
| CS | from U3 over J-IR-ISO, one output each |

A channel resolves to ten bits, one step of 3.3 mV at V<sub>REF</sub> max.

### Supply and input filter

With sixteen channels the board draws up to 270 mA. All of it enters through the socket of the supply module. In the machine the module feeds that socket. On the bench the Teensy's 3V3 pin feeds it, with eight channels at most. The bench case is sized against the 250 mA that pin allows. Whatever else of this modification hangs on the Teensy shares it.

In normal operation a [**Pololu D24V5F3**](https://www.pololu.com/product/2842) step-down module sits in that socket. The machine's 5 V from the [power board](../power/design.md) feeds it. It holds 3.3 V within 4 % and carries 500 mA. Its input works down to 3.4 V, which the rail stays above even while the bumper solenoids fire.

On the test bench the module stays out. The Teensy's 3V3 pin then feeds the socket at VOUT and GND.

Three parts sit on the board's supply path:

- C5, 22 µF at the 3V3 entry. It halves the excursion on the rail at the start of a phase. In the dark phase the light load puts the module into bursts of pulses. C5 trims the overshoot of each burst.
- R39, 47 Ω, and **C6, 22 µF**, between 3V3 and 3V3_ADC, the branch that carries the two converters alone. They keep the module's ripple out of the rail the converters measure against. C6 sits at the converters' VDD pins. There it also carries their conversion current as the bypass DS21295D asks for at the pin.

The two rails differ by the 66 mV R39 drops. 3V3 feeds every sensor board, U3's VCC2 and R36; 3V3_ADC feeds nothing but VDD and VREF of U1 and U2.


#### Separating power rails

In the machine the board has a separate rail, so either side can be live while the other is dark, in any order. [Teensy pins must not be driven while the controller is off](../../research/teensy-4.1.md#driving-a-pin-while-the-board-is-unpowered). A converter input must not be driven while its supply is off.

U3 is an ISO7761F ([datasheet](../../datasheets/ISO7761-TI.pdf)), a six-channel digital isolator carrying five channels from the Teensy to the board and DOUT back. Each side has a separate supply pin: VCC1 from the Teensy's 3V3, VCC2 from the board's rail. Each side also has a separate ground. GND1 takes the Teensy's ground and returns side 1 and C3 alone. GND2 takes the IR board's ground. The IR board takes its ground from the power board alone. The board thus reaches the star point on one path. The LED bus returns its current without crossing the Teensy's ground. The **F** suffix means that an output goes low while the other side's supply is off, so neither side then reads a high.

The four resistors around U3 keep the DOUT path defined: R37 and R38 bound the current if both converters drive it at once, R36 holds it at a level when neither does, and R34 bounds the current should the Teensy's MISO pin and U3's output ever drive against each other.

##### U3 sits on the isolator board

The isolator board is a 10 x 24 perfboard that carries U3, R34, R36, C3 and C4. On the IR board the control pins of U1 and U2 face each other in reversed order. U3's outputs reach neither converter in copper without a crossing. The cable between the boards therefore carries SCK, MOSI and ADC-DOUT in two leads each, one per converter. J-IR-ISO has a housing of six pins for U1's lines and the supply and one of five pins for U2's lines and CLOCK, on both boards. The isolator board joins each pair. The IR board keeps U1's lines apart from U2's.

### One LED driver for the whole bus

The stock machine gives every channel a separate LED driver transistor. This board shares one transistor and one Teensy pin across all channels. The signal path stays separate per channel. Every emitter therefore pulses together. No sensor sits in another's field of view, so nothing is lost by pulsing them at once.

### Connections

#### To the power distribution

The D24V5F3 plugs into a socket on the board. J-IR-PWR takes the power board's 5 V and feeds the socket's VIN contact. SHDN stays open, since the module pulls it to VIN.

> The D24V5F3 has no reverse-voltage protection. Turned round in its socket, the module takes 5 V on its GND pin. Its pin names are checked against the socket's before power goes on.

VOUT powers the IR board and U3's side 2: in the machine from the D24V5F3, on the bench from the Teensy's 3V3 pin. Side 1 takes the Teensy's 3.3 V, so it can never drive MISO above the Teensy's rail. Side 1 costs the Teensy up to 10.3 mA. On the bench both supplies leave that one pin: 149 mA at eight channels against the 250 mA it allows.

The cable to the Teensy has eight conductors and one 8-pin Dupont housing at each end. A plug turned round reverses U3's supply, so header and plug carry a mark at pin 1. [`pin-assignment.md`](../../pin-assignment.md) holds the Teensy pin allocation.

>Before the Teensy is plugged in for the first time, every pin of the Teensy cable should be measured against the IR board's ground, with the isolator board connected and the IR board powered through the module's socket. All values must measure under 0.25 V, ideally 0 V. Otherwise a board-rail net has reached the connector and would kill an unpowered Teensy. The ground pin must show no connection to the IR board's ground, or the two grounds have met on the isolator board.

| Signal | J-IR-TEENSY pin at the Teensy motherboard | J-IR-TEENSY pin at the IR isolator board | Direction |
|---|---|---|---|
| GND | 1 | 1 | the Teensy's ground, to U3's GND1 and C3 alone |
| SCK | 2 | 2 | Teensy to the board |
| CLOCK | 3 | 3 | Teensy to the board |
| CS-A | 4 | 4 | Teensy to the board |
| CS-B | 5 | 5 | Teensy to the board |
| MOSI | 6 | 6 | Teensy to the board |
| MISO | 7 | 7 | board to the Teensy, through U3 |
| 3V3 | 8 | 8 | the Teensy's rail, supplying U3's side 1 |

Two cables join the boards: six conductors for U1's lines and the supply, five for U2's lines and CLOCK.

| Signal | J-IR-ISO pin at the IR isolator board | J-IR-ISO pin at the IR board | IR board end |
|---|---|---|---|
| GND | 1 | 1 | the board's ground, to U3's GND2 and C4 |
| CS-A (board) | 2 | 2 | U1 |
| MOSI (board) | 3 | 3 | U1 |
| ADC-DOUT | 4 | 4 | R37 |
| SCK (board) | 5 | 5 | U1 |
| 3V3 | 6 | 6 | the board's rail, supplying U3's side 2 and R36 |
| CLOCK (board) | 7 | 7 | R33 |
| CS-B (board) | 8 | 8 | U2 |
| MOSI (board) | 9 | 9 | U2 |
| ADC-DOUT | 10 | 10 | R38 |
| SCK (board) | 11 | 11 | U2 |

Each sensor board of one channel takes three conductors, wired identically:

| Wire | Sensor pin | Function |
|---|---|---|
| red | 1 | 3.3 V to the sensor board |
| black | 2 | Signal from the sensor board |
| yellow | 3 | LED cathode, through 220 Ω onto the LED bus |

A QRE pair board takes four conductors, from J-IR-INLANE-L for the left inlanes and from J-IR-INLANE-R for the right ones:

| Wire | Pin | Function |
|---|---|---|
| yellow | 1 | the common LED cathode, through 100 Ω onto the LED bus |
| red | 2 | 3.3 V to the pair board |
| black | 3 | Signal of U5, channel 8 or 12 |
| green | 4 | Signal of U4, channel 7 or 13 |

> Sensor cables keep away from the 5 V lanes and the solenoids, which disturb the reading.

## Notes for PCB building

- C5 and C6 should be X5R or X7R, rated 10 V or more, and reach 11 µF at 3.3 V bias, the figure every derivation uses. A Y5V loses too much of its nominal value to DC bias to reach it. An aluminum electrolytic fails on ESR.

### Placement distances

The figures are assumptions. No datasheet states one.

- the 100 nF parts should sit within 10 mm of the supply pin they decouple, C3 at U3's VCC1 and C4 at its VCC2, which sit at opposite corners of the package
- C5 and R39 should stay within 10 mm of the module's socket, C6 within 10 mm of U1's and U2's VDD pins, between the two converters
- R33 and R35 should stay within 10 mm of Q1's gate
- each channel's 4.7 kΩ should stay within 70 mm of its converter input, so the stub adds little to the source resistance the acquisition window is derived from

![IR board on perfboard](ir-board.svg)

![IR isolator board on perfboard](isolator-board.svg)

## Part list

The IR board and the isolator board need these parts beyond the Teensy 4.1 and the sensor boards.

| Qty | Part | Type | Use |
|---|---|---|---|
| 1 | Resistor 47 Ω | | **R39.** With C6 the ripple filter in the supply branch of the two converters. At 1.4 mA it drops 66 mV and dissipates 92 µW |
| up to 7 | Resistor 220 Ω | | **R2, R4, R5, R10, R14 … R16.** LED current limit, one per channel. Mandatory, the sensor board has none |
| 3 | Resistor 100 Ω | | **R1, R6, R11**, the three channels the stock sensor boards sit on. Same position, brighter emitter |
| 1 | Resistor 100 Ω | | **R3**, the scoop's channel with the OPB608A |
| 2 | Resistor 100 Ω | | **R7, R12**, one for the two emitters of each QRE pair board |
| 1 | Resistor 68 Ω | | **R9**, the exit channel |
| 2 | Resistor 1.2 kΩ | | **R37, R38** at each converter's DOUT pin, bounding the current should both converters drive that net at once |
| 2 | Resistor 2.2 kΩ | | **R33** limits the current into Q1's gate. **R34** sits on the isolator board and limits the current in the MISO line should the Teensy pin and U3 ever drive against each other. Both hold U3's output inside its 2 mA figure |
| up to 16 | Resistor 4.7 kΩ | | **R17 … R32.** Signal pull-down, one per channel position, fitted whether or not a sensor is connected |
| 1 | Resistor 10 kΩ | | **R36**, on the isolator board. Pulls ADC-DOUT to the board's rail, so U3's input has a defined level with both converters deselected |
| 1 | Resistor 100 kΩ | | **R35.** Gate pull-down at Q1, holds the LED bus off while the board's rail comes up |
| 2 | Ten-bit 8-channel SPI converter | MCP3008, PDIP-16 | **U1, U2.** Sixteen channel positions onto one SPI bus |
| 1 | Six-channel digital isolator | ISO7761F, SOIC-16 wide, on an adapter | **U3**, on the isolator board. Five channels from the Teensy to the IR board and DOUT back, one supply pin per side |
| 1 | Logic-level MOSFET, N-channel | IRL540N, TO-220 | Shared LED switch **Q1** |
| 4 | Ceramic 100 nF | | **C1, C2** at each converter's VDD; **C3** at U3's VCC1, **C4** at its VCC2, both on the isolator board |
| 1 | Ceramic 22 µF, X5R or X7R, 10 V or more, ≥ 11 µF at 3.3 V bias | radial MLCC | **C5.** Bulk at the 3V3 entry. Carries the 250 mA phase-start step until the regulator responds |
| 1 | Ceramic 22 µF, X5R or X7R, 10 V or more, ≥ 11 µF at 3.3 V bias | radial MLCC | **C6.** At the converters' VDD pins, behind R39: gives the regulator's ripple a path to ground, the power-save bursts at 9 kHz included, and is the bypass their sheet asks for at the pin |
| 1 | Connector, 8-pin | | **J-IR-TEENSY** to the Teensy, on the isolator board |
| 1 | Connector, 11-pin | | **J-IR-ISO** between the two boards, in housings of 6 and 5 pins on each board |
| 1 | Socket header, 4-pin | | For the D24V5F3 |
| 1 | XH header, 2-pin | | **J-IR-PWR**, the power board's 5 V |
| up to 12 | Connector, 3-pin | | One per sensor board of one channel, as the [table of the headers](#sensor-boards) names them |
| 2 | Connector, 4-pin | | **J-IR-INLANE-L** and **J-IR-INLANE-R**, one per QRE pair board |


### Rebuilt sensor boards

The sensors beyond the three that come out of the stock machine sit on boards built for this modification, with the collector taken straight to the rail.

| Qty | Part | Type | Use |
|---|---|---|---|
| up to 7 | Reflective sensor | QRE1113 | Emitter and detector of the exit, the U lane, the three top lanes and the two free channels |
| 4 | Reflective sensor | QRE1113 | **U4, U5** on each of the two QRE pair boards |
| 2 | Pin header, 4-pin, angled | | **J-IR-INLANE-L** and **J-IR-INLANE-R** at the QRE pair boards |
| 1 | Reflective sensor | OPB608A | Emitter and detector of the scoop |

#### The detector for these boards

The stock GP2S700HCP is a leadless package which is hard to hand-solder, so the rebuilt boards take through-hole sensors. The QRE1113 sits on every rebuilt board but the scoop's. The OPB608A sits in the scoop, where its package fits and the ball lies close to the sensor.

The three sensors were compared on the bench under the same conditions. One board, one patch, one ball and the same room light served each, fed from the Teensy's 3.3 V and read with a 4.7 kΩ pull-down. The jump is the reading with a ball lying on the sensor minus the clear reading, in steps of the ten-bit converter. The noise is that of one value on the clear track.

| Sensor | Emitter resistor | Jump | Noise |
|---|---|---|---|
| QRE1113 | 220 Ω | 119 steps | 0.5 steps |
| QRE1113 | 100 Ω | 241 steps | 0.8 steps |
| OPB608A | 220 Ω | none | |
| OPB608A | 100 Ω | 44 steps | 0.45 steps |
| GP2S700HCP, stock board | 100 Ω | 660 steps | 0.4 steps |

A single QRE1113 keeps 220 Ω, where its jump stands far above the noise. The OPB608A needs 100 Ω. Its phototransistor answers weak light disproportionately little, so halving the resistor raised its jump from nothing to 44 steps.

#### The new sensor boards get no collector resistor

This design reads the node with a converter where the stock board drives a transistor base, so the 1.585 kΩ has no job here. The three boards from the stock machine keep theirs. They give up roughly 25 % of read performance and in exchange already fit in the machine.

## Appendix: derivations

[`figures.py`](../../../model/parts/ir-reflective/figures.py) computes the figures below.

### Base quantities

Everything below is built from these.

```
T_A       at the sensors, an open frame with no heat
          source nearby, on a hot day          ≤ 40 °C
          the IR board's parts are checked at their
          datasheet junction temperature instead
V_OUT     the module holds 3.3 V within 4 %      3.168 … 3.432 V
          the module's VOUT and GND pins pass one
          socket contact each, 20 mΩ, and drop at
          the board's 270 mA                     10.8 mV
          rail min with the bus on              = 3.157 V
          rail max, the module's 3.432 V carried
          with 0.5 % on top as the working bound = 3.449 V
V_F       LED forward voltage, read at the current each case settles at.
          QRE1113, Figure 8, on the eleven rebuilt boards at 220 Ω:
          25 °C             1.22 V at 10 mA, 1.29 V at 20 mA,
                            1.46 V at 50 mA
          75 °C             1.13 V at 10 mA, 1.20 V at 20 mA,
                            1.39 V at 50 mA
          table maximum     1.6 V at 20 mA
          GP2S700HCP, Figure 3, on the three stock boards:
          25 °C curve       1.09 V at 1 mA, 1.25 V at 10 mA,
                            1.32 V at 20 mA, 1.46 V at 50 mA
          75 °C curve       1.18 V at 10 mA, 1.38 V at 50 mA,
                            the lowest curve published
          table maximum     1.4 V at 20 mA
          the stock board's diode-range reading of 1.082 V is
          the 25 °C curve at the meter's 0.86 mA
          OPB608A, on the scoop's board:
          table minimum     1.0 V at 20 mA, 25 °C
          hot               1.0 − (1.29 − 1.20)    = 0.91 V, taken to fall
                            as the QRE1113's does from 25 to 75 °C
V_DS      drop across Q1, a full bus of sixteen channels:
          IRL540N, 56 mΩ on the typical 3.0 V
          curve                               = 14.0 mV
          IRL540N, 0.1 Ω estimated            =   25 mV
          each case below names the one it takes

U_R       across the emitter resistor of a QRE1113 channel, three cases,
          V_DS and V_F at the extreme that hurts each:
          3.300 − 1.22 − 0.012                = 2.066 V  nominal, Q1 typical,
                                                         25 °C at 10 mA, the lowest
                                                         current Figure 8 plots
          3.449 − 1.135 − 0                   = 2.314 V  most current: V_OUT max,
                                                         75 °C at 10.5 mA, and
                                                         R_DS(on) has no specified minimum
          3.158 − 1.6 − 0.022                 = 1.532 V  least current: V_OUT min,
                                                         table maximum, the IRL540N estimate
          the most current on the other two sensors:
          3.449 − 1.18 − 0                    = 2.269 V  stock board, 75 °C curve at 10 mA
          3.449 − 0.91 − 0                    = 2.539 V  scoop, the OPB608A hot

I_LED     U_R / 220 Ω, the QRE1113 channels    =  9.4 mA nominal
                                               = 10.5 mA worst case
                                               =  7.0 mA least
          U_R / 100 Ω, the three stock channels = 22.7 mA worst case
          U_R / 100 Ω, the scoop's channel      = 25.4 mA worst case
          U_R / 100 Ω, a pair's two QRE1113     = 23.0 mA worst case
          U_R / 68 Ω, the exit channel's QRE1113 = 31.7 mA worst case
          V_OUT max / 220 Ω, the break beam's
          emitter with no V_F left              = 15.7 mA worst case
I_C       V_OUT max / 4.7 kΩ, no collector load = 0.73 mA per channel
I_ADC     per converter, 550 µA IDD max
          plus 150 µA VREF drain               =  0.7 mA
          both fitted, sixteen channels        =  1.4 mA
I_ISO     the 3.3 V DC maximums with every input
          at its supply, side 2            =  6.9 mA
                            side 1             = 10.3 mA
I_BUS     six × 10.5 mA, two × a pair's 23.0 mA,
          three × the stock
          channels' 22.7 mA, the scoop's 25.4 mA,
          the exit's 31.7 mA and the break beam's
          15.7 mA                              =  250 mA at sixteen channels
I_TOT     I_BUS + N × I_C + I_ADC per converter
          fitted + I_ISO side 2                =  270 mA at sixteen channels
                                               =  139 mA at eight, U2 unfitted
          both sides from the Teensy on the bench =  149 mA at eight, the most
                                                         the bench runs
```

V<sub>DS</sub> is taken at the bus current it helps produce. The loop closes in one step because V<sub>DS</sub> is 1.6 % of U<sub>R</sub> at the bound it sets.

### I_fixed, the board's draw beside the emitters and the channel nodes

Which of the two cases applies follows from what feeds the module's socket.

```
from the module, side 1 still on the Teensy
  I_ADC 1.4 + I_ISO side 2 6.9                     =   8.3 mA against 500 mA
  what the emitters may draw                               479 mA
from the Teensy's 3V3 pin, both isolator sides out of it
  on the bench, eight channels at most
  I_ADC 1.4 + I_ISO side 1 10.3 + side 2 6.9       =  18.6 mA against 250 mA
  what the emitters may draw                               225 mA
```

The module feeds all sixteen channels in the machine, which leaves 479.9 mA for the emitters. Six channels at 220 Ω, four at 100 Ω, two pairs at 100 Ω, the exit channel at 68 Ω and the break beam spend 250 mA of that. The Teensy's 3V3 pin feeds one converter's eight channels at most on the bench.

### Dissipation, one line per part

The resistors are checked against the kit's 0.25 W and Q1 against its junction limit.

```
Q1        (250 mA)² × 0.1 Ω, the estimate          =  6.3 mW → junction 40.4 °C
          at 62 °C/W, of 175 °C
220 Ω     (10.5 mA)² × 220 Ω                       = 24.3 mW → 9.7 % of 0.25 W
100 Ω     (22.7 mA)² × 100 Ω, the three stock channels = 51.5 mW → 21 % of 0.25 W
          (25.4 mA)² × 100 Ω, the scoop's channel  = 64.5 mW → 26 % of 0.25 W
          (23.0 mA)² × 100 Ω, a pair's resistor    = 53.1 mW → 21 % of 0.25 W
4.7 kΩ    (3.449 V)² / 4.7 kΩ, node at its ceiling =  2.5 mW → 1.0 %
R36       (0.325 mA)² × 9.5 kΩ, a DOUT held low    =  1.0 mW → 0.40 %
R35       (3.375 V)² / 100 kΩ, gate at V_OUT max   =  114 µW
R37, R38  (0.325 mA)² × 1.26 kΩ, the same current  =  133 µW
R39       (1.4 mA)² × 47 Ω                         =   92 µW
R33       (33 µA)² × 2.2 kΩ, the gate's own draw   =  2.4 µW
R34       no DC current while MISO is an input     =     0
```

### 220 Ω, LED series resistor

```
P     = I_LED worst² × 220 Ω                  ≈ 24 mW  → the kit's 0.25 W is 10.3× that
        at the lower knob bound, 31 mA through 68 Ω ≈ 66 mW  → 26 % of 0.25 W
        the lower bound of 57 Ω is derived under the knob bounds below
```

V<sub>F</sub> rises with the current and falls with the temperature. The QRE1113's Figure 8 plots it against the ambient temperature at 10, 20 and 50 mA. Its table gives 1.2 V typical and 1.6 V maximum at 20 mA. The emitter is rated for 50 mA continuous and 75 mW, derated by 1.00 mW/°C above 25 °C. That leaves 60 mW at the 40 °C the sensors are bounded at. At the table maximum of V<sub>F</sub> the 60 mW are reached at 37.5 mA, under the 50 mA rating. The worst case of the channels at 220 Ω sits 3.6× inside that.

The OPB608A's sheet gives the same ratings with a derating of 1.08 mW/°C, which leaves 58.8 mW at 40 °C. At its V<sub>F</sub> maximum of 1.7 V that is 34 mA, and the scoop's worst case sits 1.4× inside it. The sheet plots V<sub>F</sub> against temperature for a typical unit only. The hot V<sub>F</sub> is therefore taken to fall from the 1.0 V table minimum as the typical curve falls at 20 mA from 20 to 80 °C.

The stock boards' GP2S700HCP holds its 50 mA up to 25 °C, and its Figure 1 falls straight from there to 10 mA at 85 °C. That leaves 40 mA at 40 °C, which the three stock channels at 100 Ω stay 1.8× inside.

R<sub>min</sub> pairs the **lowest** V<sub>F</sub> with the **highest** regulator output. Both push up the current the LED has to survive. At 68 Ω the current reaches 31 mA on the QRE1113's 75 °C reading. The wall is the 37.5 mA the QRE1113 takes at 40 °C. It sits at 57 Ω.

### Q1 is an IRL540N

Q1 is an IRL540N switching 250 mA. Its sheet specifies R<sub>DS(on)</sub> only from V<sub>GS</sub> = 4.0 V, all as maxima at I<sub>D</sub> = 15 to 18 A: 0.044 Ω at 10 V, 0.053 Ω at 5.0 V, 0.063 Ω at 4.0 V. The gate gets `V_rail × 100 kΩ / 102.2 kΩ` across R33 and R35, 3.089 V at V_OUT min. Fig. 1's typical 3.0 V curve gives 56 mΩ below that, a drop of 14.0 mV, which the nominal case takes. **0.1 Ω is an estimate above that curve, not a reading**. The least-current case is quoted at the 25 mV it gives. At 1 Ω instead, the drop would be 250 mV, 10.8 % of U<sub>R</sub>, which the per-channel calibration absorbs. V<sub>GS(th)</sub> is 1.0 V min and 2.0 V max, so 3.3 V turns the part on with 1.3 V over the worst-case threshold.

### Phase-start droop

Turning the LED bus on steps the rail load from 20.0 mA to 270.1 mA. The output capacitance carries the step until the module's control loop reacts. The peak droop is the step against the closed-loop output impedance at the crossover frequency, `ΔI / (2π · f_c · C)`. The ISL85415 on the module runs with internal compensation, since the [Pololu schematic](../../datasheets/D24V5Fx-Pololu-schematic.pdf) ties COMP to VCC. [FN8373.2](../../datasheets/ISL85415-Renesas.pdf) publishes no bandwidth for that case. Its guidance for external compensation keeps `f_c` under 100 kHz and reaches 75 kHz in the worked example. This design takes 20 kHz as the pessimistic reading.

```
ΔI            I_TOT lit 270.1 mA − I_TOT dark 20.0 mA     =  250 mA
C_module      two 10 µF on VOUT per the Pololu schematic,
              derated to half under DC bias, as FN8373.2
              itself advises for ceramics               =   10 µF
C5            22 µF, derated the same way               =   11 µF
Droop         ΔI / (2π · f_c · C), C5 fitted, 21 µF:
              at 75 kHz                                 =   25 mV
              at 20 kHz                                 =   95 mV
              module alone, 10 µF, at 20 kHz            =  199 mV
              module alone, at 10 kHz                   =  398 mV
```

Figures 47 and 48 of FN8373.2 show the part's load transient for a 500 mA step at 800 kHz, on an output capacitance the figures do not state: about 160 mV from power-save and about 95 mV from PWM, recovered within 200 µs. Scaled to 250 mA that is 48 to 80 mV, the order of the 95 mV above. The rail's minimum with the bus on is 3.157 V, so the converters' 2.7 V floor stands 362 mV below the droop with C5 fitted. On the module's capacitance alone at 10 kHz it stands 59 mV below. The droop costs the emitter 95 mV of the 2314 mV across the emitter resistor, 4.1 % of the current. That loss lasts for the first tens of µs of the lit phase. The first channel is read 270 µs into it.

### What C5 does

C5 halves the excursion R39 and C6 have to settle before the first read. Its ESR adds `ΔI × ESR` to the step. The ESR therefore stays under 0.4 Ω to keep that inside the 95 mV droop. An aluminum electrolytic at 2 Ω would put 500 mV there. In the dark phase the module runs in power-save. There FN8373.2 has a comparator hold the output in a band of 1 %, 33 mV at 3.3 V, refilled by bursts of pulses of about 300 mA. Figure 45 shows about 40 mV peak to peak at 20 mA with a burst every 80 µs. The comparator sets that band, which C5 leaves unchanged. C5 trims the overshoot of the last pulse of each burst, `Q_pulse / C`, from about 23 to 11 mV. It also stretches the burst period from about 28 to 46 µs at the 20 mA the dark phase draws with every channel at its maximum.

### Load release overshoots by the same order

The reference overshoots with the rail, so the reading is unaffected and the channel node cannot leave the converter's input range. U3 sees the excursion on VCC2: 3.432 V plus at most about 70 mV is 3.50 V, inside the 5.5 V at which its recommended operating conditions end.

### The 5 V the module runs from

The module's input works down to 3.4 V. The [power design](../power/design.md) keeps it at 4.74 V or more with every load drawing at once, the solenoids included.

### What R39 and C6 take off the reference

The rail is the converters' reference, so whatever the module puts on it enters the reading directly. Two disturbances sit there. In the lit phase the module switches at 500 kHz. There C6 is 0.03 Ω once DC bias halves it, so the pair divides by 64 dB. In the dark phase the module runs in power-save at 8 to 20 mA, depending on how much ambient light the channels carry. Per FN8373.2 a comparator then refills a 1 % band with bursts of pulses. They make about 44 mV peak to peak and recur every 46 to 111 µs, 9 to 22 kHz. A filter built for 500 kHz takes off almost nothing there. The corner therefore sits at 310 Hz, 47 Ω against 11 µF derated. That leaves 1.5 mV of the 44 mV at the 9 kHz end. The reading follows V<sub>REF</sub>, so 1.5 mV of 3383 mV is 0.044 % of it: 0.45 step where ambient fills the channel's range, and under 0.1 step below 230 of the 1024. The branch draws the converters' 1.4 mA, so R39 costs 66 mV of constant offset. The per-channel calibration absorbs it. The converters also run 66 mV below the rail that U3 drives their inputs from, against the 0.6 V above VDD their inputs are rated for. R39 and C6 feed the two converters, so the branch carries their 1.4 mA and the reference sits behind the filter. The rest of the board takes the rail ahead of them: the sensor boards through Pin 1 of every channel connector, and U3's VCC2. When the emitters start to pulse, the branch's mean shifts. The filter follows it over five time constants, 2.6 ms, which the driver's discarded start-up cycles cover.

An inductor or a ferrite bead in place of R39 works at 500 kHz and does nothing at 9 kHz. 10 µH is 31 Ω at the switching frequency and 0.57 Ω at the burst rate. A bead of the 600 Ω class sits near its DC resistance there. The dark-phase ripple sets the filter, so the filter is a resistor with a capacitance that puts the corner well under 9 kHz.

### Why the dark reading is subtracted as it stands

The converter reports `1024 × V_IN / V_REF`, where V<sub>REF</sub> is the rail. Between the two phases the rail load steps by 250 mA. V<sub>REF</sub> therefore differs between them by the module's load regulation plus the drop across its socket. The dark reading is thus taken against a slightly different ruler than the lit one. Scaling it by the ratio of the two rail voltages would remove that.

### Nothing scales the dark reading

Such a factor moves the dark reading by the factor's departure from unity times that reading. Inverting this gives the departure at which the factor would shift the reading by one converter step. That needs no figure for the module's load regulation, which is unpublished. A sensor at its installed position reads 3.8 mV with its emitter dark and the track clear, which is 1.15 steps. The ratio would therefore have to stand 86.9 % off unity. A switching module stands near one per cent.

A brighter room would change that answer. The input to watch is the dark reading rather than the rail: a factor earns its place once a channel reads around a hundred converter steps with its emitter off. The start-up calibration reads every channel's dark level, so the driver sees that case arriving.

```
residual   what remains after the correction is the part
           of the difference that does not repeat
bound      the reading stays usable while the residual
           holds under one step of 1024                 = 3.2 mV of rail difference
```

After each 250 mA step the module also has to land in the same mode, PWM or power-save. Otherwise the difference does not repeat and no constant covers it. The mode changes where the inductor goes into discontinuous conduction, at half its ripple current `ΔI_L = (V_IN − V_OUT) · V_OUT / (V_IN · L · f)`. With the 22 µH and 500 kHz of the D24V5F3 that is 51 mA. The dark phase at 20 mA sits a factor of two and a half below it. The lit phase at 270 mA sits a factor of more than five above it.

The LED current is the rail less a forward voltage that stays put. The signal therefore follows the rail 1.6 times over, `3.30 / 2.05`. The reference follows the rail once. The reading thus moves by 0.6 of the rail's relative movement, ±2.4 % over the module's 4 % window. The rail stands the same in every lit phase, so the per-channel calibration takes up that factor. It changes nothing from one cycle to the next.

### The converter, what the part has to do

Figures from DS21295D.

| Quantity | Limit | In this design |
|---|---|---|
| Supply and reference | VDD 2.7 to 5.5 V, VREF 0.25 V to VDD | 3.091 to 3.383 V, V_OUT min and max less the 66 mV across R39, VREF tied to VDD |
| Input range | VSS to VREF | a new board takes the collector to the rail, so its node reaches 3.449 V at V_OUT max, 66 mV above the VREF of 3.383 V behind R39. A node that high is a channel flooded with light. It reads full scale instead of a number. The stock boards divide the rail through their collector load and stop lower |
| All inputs and outputs | −0.6 V to VDD + 0.6 V | inside. U3 drives the digital inputs from the rail ahead of R39, at most 66 mV above the VDD behind it |
| Throughput | 200 ksps at 5 V, 75 ksps at 2.7 V | the 2.7 V row governs at 3.3 V |
| Clock | 3.6 MHz at 5 V, 1.35 MHz at 2.7 V | 1.35 MHz, `fCLK = 18 × fSAMPLE` |

### Acquisition, and why no capacitor sits at a converter input

The worst case is the dark channel, where the phototransistor is off and only the pull-down loads the node.

```
C          C_PIN 7 pF at the pad and C_SAMPLE 20 pF behind
           the switch, both per Figure 4-1
τ_adc      4.7 kΩ × 27 pF + 1.0 kΩ × 20 pF            = 147 ns
window     1.5 clocks at 1.35 MHz                     = 1.11 µs = 7.6 τ_adc
needed     ln(1024) for ten bits                      = 6.9 τ_adc → 1.09×
```

The 1 kΩ switch resistance and the 20 pF are typical figures with no stated maximum. At three times the switch resistance the window falls to 5.9 τ_adc, so this margin rests on the typical.

The 6.9 τ_adc cover the change from one channel to the next. The sample capacitor still holds the previous channel's charge. Moving it to within half a step takes `ln(1024)` τ_adc. At the 7.6 τ_adc available the previous channel leaves `e^(−7.6) × 1024` = 0.5 steps behind.

Switching between the two converters costs nothing beyond that. `t_DIS` is 100 ns max, so the deselected converter releases DOUT before the other one is addressed. Both can therefore share one MISO conductor.

### R37 and R38, 1.2 kΩ at each converter's DOUT pin

While either supply passes through the 1.7 to 2.25 V band of the isolator's undervoltage lockout, the isolator's outputs are undetermined. A spurious edge on SCK can then start both selected converters clocking data out at once. The two then hold opposing bits until firmware raises a chip select. DS21295D rates no output current at all, so the resistors set the bound. At the low end of their tolerance they hold the two outputs to 1.52 mA, inside the 2 mA the design allows when two outputs drive against each other. What they cost is the low level. The converter holds DOUT at V<sub>OL</sub> 0.4 V maximum. R36 adds its drop across R37 on top. With R37 at its high end and R36 at its low end the low sits at 0.76 V, inside the 0.94 V that `0.3 × VCC2 max` leaves as a guaranteed low.

### R36, 10 kΩ from ADC-DOUT to the board's rail

Both converters release DOUT whenever neither is selected. The level then comes from the isolator's internal 1.5 MΩ pull-down alone, which the switching LED bus can move. The pull-up puts a defined high there instead. It also settles both states with one side unpowered. With the Teensy off it holds the net at the board's rail, which the isolator's barrier keeps away from the connector. With the board off it holds U3's input INF near ground through the dead rail. A converter pulling DOUT low sinks 0.33 mA at most. Its datasheet specifies the 0.4 V low at I<sub>OL</sub> = 1 mA and VDD = 4.5 V.

### R34, 2.2 kΩ in the MISO line at U3's output

Should firmware ever configure the MISO pin as an output, the Teensy and U3 drive against each other through R34. The current then stays at 1.60 mA at most, inside the 2 mA the isolator's outputs are specified at. R33 does the same at Q1's gate, where an isolator output supplies the charging current. The gate-resistor block below derives it against the gate charge.

### U3 costs up to 10.3 mA on the Teensy's rail and 6.9 mA on the board's

Both are maximums of the 3.3 V DC row with every input at the supply of its side. That row is the worse of the two DC rows. The AC rows bracket the 2.7 Mbps that the 1.35 MHz clock carries: 6.5 and 6.3 mA at 1 Mbps, 7.5 and 8.6 mA at 10 Mbps. Interpolated to this rate they give 6.7 and 6.7 mA, under the DC figures on both sides.

Reading DOUT crosses the barrier twice.

```
18.5 ns   U3, the Teensy's clock edge to the converter's CLK
 200 ns   converter t_DO at VDD = 2.7 V
  69 ns   R37 into the ADC-DOUT net and its two leads to the isolator board, 1.26 kΩ against
          15 pF on the boards and 40 pF in the leads, 55 pF assumed
18.5 ns   U3, INF to OUTF
  46 ns   R34 into the conductor and the pin, 2.31 kΩ against 20 pF assumed
 352 ns   of the 370 ns half period at 1.35 MHz
```

`t_pd` is 18.5 ns max at 3.3 V ± 10 % over the full temperature range, and channel-to-channel skew is 4.4 ns max, which leaves the converter's 50 ns setup and hold untouched.

### The read block and the phase

```
protocol        start bit, SGL/DIFF, three address bits, one clock
                to close sample and hold, a null bit, ten data bits,
                per DS21295D section 5.0                 = 17 clocks
frame           an SPI port moves whole bytes, and section 6.1
                arranges the transaction as three of them = 24 clocks
per conversion  24 clocks / 1.35 MHz                     = 17.78 µs
block           N × 17.78 µs, at N = 16                  =  284 µs
                                at N = 8                 =  142 µs
budget          plus 2 µs per conversion reserved for the
                firmware's overhead, measured at 0.95 µs
                under load                               =  320 µs at N = 16
phase           600 µs, from the dwell, below
first read      phase − budget − 10 µs of start jitter   =  270 µs at N = 16
                the slowest sensor passes half its step 77 µs
                after its LED switches, measured, so the phase a
                board needs is t_budget + 77 µs, which holds to
                N = 25 at this phase
```

The datasheet's throughput figures pair 3.6 MHz with 200 ksps and 1.35 MHz with 75 ksps, so a conversion takes 18 clocks. That is the converter's ceiling with no clock wasted. A byte-oriented port spends 24.

### 2.2 kΩ, gate resistor

A MOSFET gate is a capacitor. No current flows through it while it is held on. Each switching edge has to charge it. Only this resistor limits that charging current.

```
I_peak = 3.3 V / 2.2 kΩ                             = 1.50 mA → inside U3's 2 mA figure
t      ≈ Q_g / (I_peak / 2), IRL540N at 74 nC       ≈   99 µs  = 16 % of a 600 µs phase
  with 100 Ω instead: 3.3 V / 100 Ω                 =   33 mA → 16× the 2 mA figure
```

Q<sub>g</sub> is 74 nC max at V<sub>GS</sub> = 5.0 V and I<sub>D</sub> = 18 A for the IRL540N. The slow edge costs no signal: the earliest channel is sampled 270 µs into its phase, by which time the LED has been at full current for 171 µs.

### 4.7 kΩ, signal pull-down

The phototransistor delivers a current; the pull-down turns it into the measured voltage, `U = I_photo · R`. Four requirements set the value:

```
Headroom          U_max = the rail, no collector load     =  3.449 V at V_OUT max
                  V_DD + 0.6 V is what the converter takes =  4.049 V
Resolution        36.6 µA × 4.7 kΩ = 0.172 V               ≈ 54 steps of 1024 at V_REF nominal
                                                              52 steps at V_REF max
                  × 96 % swing at the first read            ≈ 50 steps
Ambient headroom  saturates at 3.157 V / 6.285 kΩ          ≈ 502 µA  at V_OUT min
                  at 10 kΩ instead                         ≈ 273 µA  → 4.7 kΩ has 1.8× the margin
Settling          τ at the fitted pull-down, measured       =   70 µs
                  t_r/t_f max 100 µs at R_L = 1 kΩ         → ≈ 470 µs at 4.7 kΩ (10 to 90 %)
                  τ = 470 µs / 2.2                         = 214 µs  scaled from the maximum
                  the same scaling on the 20 µs typical     =  43 µs
                  Figure 6 read at 4.7 kΩ instead of scaled ≈  62 µs
                  swing at the first read, 270 µs into a
                  600 µs phase, sixteen channels:
                                                              96 % at τ =  70 µs
                                                              47 % at τ = 214 µs
                                                              97 % at τ =  62 µs
                                                             100 % at τ =  43 µs
                  sign inverts below τ · ln(2 / (1 + x))   = 48.5 µs at τ = 70 µs → 5.6×
                  that instant rises with τ toward T/2, so a
                  read past the phase midpoint holds its sign
                  for any part
```

### τ is measured, and Figure 6 is what it confirms

The two readings of the datasheet stand a factor of 3.4 apart. Scaling the 100 µs maximum at 1 kΩ linearly with the load gives 214 µs. Figure 6 plots response time against load resistance on log axes. It rises from 52 µs at 1 kΩ to 94 µs at 10 kΩ, a factor of 1.8 where the linear scaling takes a factor of ten. Carrying the same maximum along that shape gives 62 µs at the 71 µs the curve reads there. A falling edge at the node with a ball on the track puts τ at 53 µs, so Figure 6 holds and the linear scaling does not. Every figure below takes 70 µs, the reading rounded up to the next ten.

A sweep of the read instant through the phase measured each sensor kind at the 4.7 kΩ pull-down. The ball rested in a hole above the sensor, as it does in the machine. The slowest edge, a QRE1113 switching off, took τ = 62 µs, so the 70 µs covers every kind. The OPB608A follows no single τ. It reads no change for the first 30 µs after its LED switches on and passes half of its step only at 77 µs, later than τ · ln 2 puts that instant. The phase's lower bound therefore takes the 77 µs.

### The swing is the periodic one, not a single step

At 50 % duty neither phase reaches its endpoint, so the phase-to-phase difference stays under what one step from rest would give. With `x = e^(−T/τ)` the two endpoints settle at `A / (1 + x)` and `A · x / (1 + x)`. The difference at time `t` into either phase is

```
swing(t) = A · [ 1 − 2 · e^(−t/τ) / (1 + x) ]

at T = 600 µs, τ = 70 µs, t = 270 µs:  x = 0.000189
  swing = A · [ 1 − 2 · 0.0211 / 1.0002 ] = 0.958 · A
zero at e^(−t/τ) = (1 + x) / 2, so t     = τ · ln(2 / (1 + x))
```

Below that instant the decaying dark trace still sits above the rising lit trace, so the difference carries the opposite sign. The figures take the LED current as a step. The 99 µs gate edge is 1.41 τ, which makes them slightly optimistic.

### Where the ball signal comes from

The ball signal is measured. A stock sensor board sat at its installed position over the track, with 100 Ω in the emitter line and the 4.7 kΩ pull-down. It was read with a ball on the track and with the track clear, each against its dark reading. [The sensor board's notes](../../research/Rokr/2_ir-reflective-sensor-p33.md) hold the four readings. The ball leaves 172 mV across the pull-down, of which 165 mV stands at the first read.

The datasheet characterizes I<sub>C</sub> at 60 µA minimum and 410 µA maximum, at I<sub>F</sub> = 4 mA, V<sub>CE</sub> = 2 V and d = 4 mm against an aluminum-evaporated mirror on glass. It carries no curve of I<sub>C</sub> against forward current, so that condition and this one cannot be converted into each other. The emitters here run at 20.5 mA, 5.12× the characterizing current. The 9 mm ball also returns far less than a mirror. Scaled linearly back to 4 mA the measurement is 7.16 µA against that 60 µA minimum. The ball accounts for the gap. The measurement holds at 25 °C. Figure 4 puts the collector current at 92 % of that at the 40 °C the sensors are bounded at. The LED's falling V<sub>F</sub> gives 1 to 2 % of it back.

A smaller pull-down is faster and more tolerant of ambient light, and less sensitive. At the 270 µs read instant 4.7 kΩ carries 165 mV against 80 mV at 2.2 kΩ. Above the fitted value the signal keeps climbing. The acquisition window ends the sweep rather than the settling.

### The first read carries 96 % of the swing

Settling and cycle rate pull against each other. At the measured τ the phase is long enough that the loss is four percent: 165 mV of the 172 mV a settled read would give, 50 steps of a ten-bit read.

| Channels | Budget | First read | Swing, worst case | Effective signal |
|---|---|---|---|---|
| 3, the stock sensors | 60 µs | 530 µs | 100 % | 172 mV, 52 steps |
| 8 | 160 µs | 430 µs | 100 % | 171 mV, 52 steps |
| **16, the design case** | 320 µs | 270 µs | 96 % | 165 mV, 50 steps |

The swing column follows the measured τ. Sixteen channels move the first read earliest into the phase and still hold 96 % of the swing.

### Why Pin 1 needs no external resistor

```
I_C,max = 3.449 V / 4.7 kΩ ≈ 0.73 mA  ≪ 20 mA (datasheet I_C maximum), V_OUT max
```

The pull-down alone limits the phototransistor branch. That holds on a stock board with its 1.585 kΩ as much as on a rebuilt board with nothing between the collector and the rail. Only the LED path on Pin 3 has no limit on the board and needs one externally.

### Bounds on the adjustment knobs

Each is the point at which the design stops being safe or stops working.

```
Emitter  lower bounds take V_OUT max and the hot V_F, read at the
        current each case lands on:
        QRE1113, one channel U_R at 37.5 mA = 3.449 − 1.330         = 2.119 V
                             R = 2.119 V / 37.5 mA (60 mW at 40 °C) =  57 Ω
                             68 Ω is the E12 value above it, also
                             at 5 % under its value
        OPB608A              R = 2.539 V / 34 mA (58.8 mW at 40 °C) =  74 Ω
        stock board          U_R at 40 mA = 3.449 − 1.35           = 2.097 V
                             R = 2.097 V / 40 mA (I_F max at 40 °C) =  53 Ω
        lower, every channel N × I(R) + N × I_C + I_ADC + I_ISO ≤ I_supply,
                             I(R) solved with V_F from the QRE1113's
                             75 °C reading:
                             the module, N = 16, I_supply 500 mA   =   73 Ω
                             the Teensy's 3V3 pin on the bench with
                             both isolator sides, N = 8, 250 mA    =   78 Ω
        upper, QRE1113       the datasheet characterizes I_C at I_F = 20 mA
                             only, which no channel reaches. 220 Ω is the
                             largest value the bench tested
        upper, stock board   the smallest U_R, V_OUT min and V_F max:
                             U_R = 3.158 − 1.4 − 0.022             = 1.732 V
                             datasheet characterizes I_C at I_F = 4 mA:
                             R = 1.732 V / 4 mA                    =  433 Ω

4.7 kΩ lower                 resolution at a 36.6 µA delta:
                             1 kΩ → 37 mV → 11.1 steps of 3.30 mV, at V_REF max
        upper                the acquisition window reaches the 6.9 τ floor
                             ten bits need at (R × 27 pF + 20 ns) × 6.9 = 1.11 µs
                             → R                                    = 5.19 kΩ
                             the ambient headroom there is 466 µA against
                             502 µA at 4.7 kΩ
        supply              at the 1 kΩ bound, 1.33 mA per channel, and
                             sixteen of those with I_BUS, I_ADC and
                             I_ISO side 2                          =  280 mA
                             so this knob alone cannot break the budget

R33    lower                R = 3.3 V / 2 mA                       = 1.73 kΩ
gate    upper                t = Q_g × 2R / 3.3 V ≤ 221 µs, the first
                             read less the τ · ln 2 a channel needs
                             once the LED is on
                             → R = 221 µs × 3.3 V / (2 × 74 nC)    = 4.7 kΩ
                             R33 5 % off where it hurts and the rail
                             at its ends, at least                 = 1.82 kΩ
                             at most                               = 4.49 kΩ
                             the kit's 2.2 kΩ sits inside that window

100 kΩ lower                 gate voltage = 3.3 V × R / (R + 2.2 kΩ)
                             must clear the IRL540N's V_GS(th) max,
                             2.0 V
                             3 kΩ → 1.90 V, too close; 10 kΩ → 2.70 V
        upper                gate leakage × R stays below the threshold:
                             100 nA × 1 MΩ = 100 mV

600 µs lower                 the block has to end with the phase and start
phase                        past the half step of the slowest sensor,
                             measured at                                  = 77 µs
                             t_budget plus that, at N = 16                =  407 µs
                             t_budget rounds up to the next 10 µs, so the
                             firmware holds while 16 · (17.78 + overhead) ≤ 510 µs:
                             t_ovh                                        ≤ 14.0 µs
        upper                a value spans three phases, the dark before
                             the lit and the dark of the cycle after, and
                             two consecutive values share the middle one,
                             so m values span 2·m + 1 phases.
                             D ≥ 3 ms from the stock machine's sampling,
                             two values for the confirmation:
                             5 · T ≤ D, so T                             ≤ 600 µs
                             the phase sits on that bound, not inside it.
                             At 750 µs two values span 3.75 ms and the
                             dwell carries one
```

The IRL540N gives I<sub>GSS</sub> as 100 nA maximum at V<sub>GS</sub> = ±16 V. It only sets the upper bound of a value that is already an order of magnitude away, so the conclusion does not rest on it.

Each of those walls has one standard value inside it:

```
100 Ω    above the stock board's 53 Ω bound   → 22 mA solving V_F on the LED's curve, 47 mW
390 Ω    below the stock board's 433 Ω bound  → 4.4 mA at the weakest corner
2.2 kΩ   twice the 1 kΩ resolution floor      → 80 mV, 24 steps per 36.6 µA
4.7 kΩ   under the 5.19 kΩ acquisition wall   → 7.6 τ of window, 502 µA of headroom
```

### The pull-down's upper bound

The effective signal is `I × R × swing(R)`. τ grows with R, so from 4.7 kΩ upwards the rising resistance and the falling swing cancel. The signal flattens while two other margins keep shrinking:

| R | τ | swing at the first read | effective signal at 36.6 µA | ambient light that maxes the channel out | acquisition window |
|---|---|---|---|---|---|
| 1 kΩ | 15 µs | 100 % | 37 mV | 1221 µA | 23.6 τ |
| 2.2 kΩ | 33 µs | 100 % | 80 mV | 834 µA | 14.0 τ |
| **4.7 kΩ** | 70 µs | 96 % | 165 mV | 502 µA | 7.6 τ |
| 10 kΩ | 149 µs | 68 % | 249 mV | 273 µA | 3.8 τ, under the 6.9 τ ten bits need |

## Sources

- [`research/Rokr/2_ir-reflective-sensor-p33.md`](../../research/Rokr/2_ir-reflective-sensor-p33.md): the stock board's circuit, the measured 1.585 kΩ, the 333 Hz pulsing and the ambient-light reasoning behind it
- [`research/teensy-4.1.md`](../../research/teensy-4.1.md): the 3.3 V input limit, the 4 mA per-pin recommendation, and what PJRC says about driving a pin while the board is unpowered
- [Sharp GP2S700HCP datasheet](../../datasheets/IR-reflective-gp2s700hcp_e.pdf), Sheet D3-A02201EN: V<sub>F</sub>, I<sub>F</sub> and I<sub>C</sub> maximums, the I<sub>C</sub> transfer characteristic at I<sub>F</sub> = 4 mA, Figure 3 for V<sub>F</sub> against forward current at five temperatures, Figure 6 for response time against load resistance, optimal sensing distance
- [Microchip MCP3004/3008 datasheet](../../datasheets/MCP3004-3008-Microchip.pdf), DS21295D: channel count, resolution, supply and reference range, throughput and clock limits, clocks per conversion, sample capacitor and switch resistance, operating current, the clock-to-data delay, the absence of any output current rating, absolute maximum ratings, the bypass capacitor at the device pin in 6.4
- [Pololu D24V5F3](https://www.pololu.com/product/2842): the 3.3 V output within 4 %, the 500 mA rating, the 3.4 V minimum input, the 500 kHz switching frequency with its reduction at light load; its [schematic](../../datasheets/D24V5Fx-Pololu-schematic.pdf) for the ISL85415, the 22 µH inductor, the two 10 µF output capacitors, and COMP and FS tied to VCC
- [Renesas ISL85415 datasheet](../../datasheets/ISL85415-Renesas.pdf), FN8373.2: internal compensation with COMP at VCC, the loop-bandwidth guidance under 100 kHz with its 75 kHz worked example, the 50 % DC-bias derating advice for ceramic output capacitors, Figures 47 and 48 for the load transient
- [TI ISO7761 datasheet](../../datasheets/ISO7761-TI.pdf), SLLSER1H: the channel directions of the ISO7761, supply and absolute maximum ratings, the F suffix and its default output state with `t_DO`, the undervoltage lockout thresholds and the undetermined band between them, V<sub>OH</sub> with I<sub>OH</sub>, the input thresholds, the 1.5 MΩ input pull-down of Figure 7-3, the supply current rows at 3.3 V, propagation delay and channel-to-channel skew
- [IRL540N datasheet](../../datasheets/IRL540N-Infineon.pdf), Infineon IRL540NPbF Rev. 2.1: R<sub>DS(on)</sub> against gate voltage, the typical 3.0 V curve of Fig. 1, gate threshold voltage, total gate charge, `I_GSS` of ±100 nA at V<sub>GS</sub> = ±16 V, the junction limit and the thermal resistance
- [NXP IMXRT1060CEC](../../datasheets/IMXRT1060CEC.pdf), Rev. 4: Table 7 for the `Vin/Vout` absolute maximum of `OVDD + 0.3 V`, Table 10 for the NVCC_GPIO range and Table 22 for V<sub>OH</sub> against I<sub>OH</sub>
