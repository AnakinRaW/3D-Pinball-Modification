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

The QRE1113 under the track past the seesaw serves the [drain component](../../firmware/components/drain.md)'s `exit` and plugs into J-IR-EXIT. The hole in the track leaves its whole view free and its wall is painted black, since a covered view and a bright wall both raise the reading of the clear track.

The two inlanes of a side share an inlane board. The U lane and the three top lanes share the upper sensors board. The emitters of such a board share one resistor on the IR board, which is sized so that a single emitter survives the whole current.

The upper sensors board's U lane sensor sits at the back wall. A ball that leaves the lane before it goes unseen.

![Left inlane board on perfboard](inlane-left.svg)

![Right inlane board on perfboard](inlane-right.svg)

![Upper sensors board on perfboard](upper-sensors.svg)

Each sensor's header at the IR board carries the sensor's name. The firmware's config counts the channels from 0, so it names the channel below by one less.

| Header | Sensor | Channel | Emitter resistor |
|---|---|---|---|
| J-IR-GREEN | the green ramp, stock board | 1 | R1, 100 Ω |
| J-IR-FREE1 | free | 2 | R2, 220 Ω |
| J-IR-SCOOP | the scoop, OPB608A | 3 | R3, 100 Ω |
| J-IR-FREE2 | free | 4 | R4, 220 Ω |
| J-IR-BLUE | the blue ramp, stock board | 5 | R5, 100 Ω |
| J-IR-CROC | the red ramp behind the crocodile, stock board | 6 | R6, 100 Ω |
| J-IR-INLANE-L | the left inlanes, left inlane board | 7 and 8 | R7, 100 Ω |
| J-IR-EXIT | the drain's exit, QRE1113 | 9 | R9, 100 Ω |
| J-IR-BEAM | the break beam at the drain | 10 | R10, 220 Ω |
| J-IR-INLANE-R | the right inlanes, right inlane board | 11 and 12 | R11, 100 Ω |
| J-IR-TOP | the U lane and the three top lanes, upper sensors board | 13 to 16 | R13, 68 Ω |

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

[`figures.py`](../../../model/parts/ir-reflective/figures.py) computes every value of this design from the datasheet readings and measurements it names. `python tools/figcheck.py model/parts/ir-reflective/figures.py --graph r_led_min` prints one of them with its formula and its inputs.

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

The sensors are assumed to stay at or below 40 °C, since the open frame has no heat source near them.

| Resistor | Range | Set by |
|---|---|---|
| Emitter, QRE1113 | <u>57 Ω</u> … 220 Ω | **Below:** the emitter burns out. At V<sub>OUT</sub> max and the hot V<sub>F</sub> its current passes the 37.5 mA that its power rating leaves at the sensors' highest temperature. **Above:** the datasheet characterizes the detector at 20 mA only, which no channel reaches. 220 Ω is the largest value the bench tested |
| Emitter, OPB608A | <u>74 Ω</u> … 100 Ω | **Below:** the emitter burns out past the 34 mA its power rating leaves at the sensors' highest temperature. **Above:** at 220 Ω the bench saw no ball |
| Emitter, stock board | <u>53 Ω</u> … 433 Ω | **Below:** the emitter burns out past the 40 mA that its I<sub>F</sub> absolute maximum leaves at the sensors' highest temperature. **Above:** the emitter current drops below the 4 mA the detector is characterized at. The datasheet says nothing about what comes back there |
| Pull-down | 1 kΩ … 5 kΩ | **Below:** the gap between a ball and a clear track shrinks into the noise. At 1 kΩ, the 36.6 µA measured from a ball gives about 11 steps of a ten-bit read. **Above:** the converter cannot read a source this large in the time it has and mixes one channel into the next. The same room light also makes more voltage, until it alone fills the range a ball would need |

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

The board's rail is the converters' reference. It differs slightly between the two phases, since only the lit one loads it with the emitters. The driver does not correct the dark reading for that. A clear channel reads 1.15 steps in the dark phase, so the correction would stay far below one step. It becomes worthwhile once a channel reads around a hundred steps with its emitter off.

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

The datasheet rates the SPI clock at 2.7 V and at 5 V. At 3.3 V the slower of the two governs, 1.35 MHz.

No capacitor sits at a converter input. A small one would not settle within the converter's sample window, and a large one would slow the sensor's response.

### Supply and input filter

With sixteen channels the board draws up to 253 mA. All of it enters through the socket of the supply module. In the machine the module feeds that socket. On the bench the Teensy's 3V3 pin feeds it, with eight channels at most. The bench case is sized against the 250 mA that pin allows. Whatever else of this modification hangs on the Teensy shares it.

In normal operation a [**Pololu D24V5F3**](https://www.pololu.com/product/2842) step-down module sits in that socket. The machine's 5 V from the [power board](../power/design.md) feeds it. It holds 3.3 V within 4 % and carries 500 mA. Its input works down to 3.4 V, which the rail stays above even while the bumper solenoids fire.

On the test bench the module stays out. The Teensy's 3V3 pin then feeds the socket at VOUT and GND.

Three parts sit on the board's supply path:

- C5, 22 µF at the 3V3 entry. It halves the excursion on the rail at the start of a phase. In the dark phase the light load puts the module into bursts of pulses. C5 trims the overshoot of each burst.
- R39, 47 Ω, and **C6, 22 µF**, between 3V3 and 3V3_ADC, the branch that carries the two converters alone. They keep the module's ripple out of the rail the converters measure against. The bursts of the dark phase recur at 9 kHz and up, where an inductor or a ferrite bead would filter nothing, so R39 is a resistor. C6 sits beside the converters and also serves them as the bypass DS21295D asks for.

The two rails differ by the 66 mV R39 drops. 3V3 feeds every sensor board, U3's VCC2 and R36; 3V3_ADC feeds nothing but VDD and VREF of U1 and U2.


#### Separating power rails

In the machine the board has a separate rail, so either side can be live while the other is dark, in any order. [Teensy pins must not be driven while the controller is off](../../research/teensy-4.1.md#driving-a-pin-while-the-board-is-unpowered). A converter input must not be driven while its supply is off.

U3 is an ISO7761F ([datasheet](../../datasheets/ISO7761-TI.pdf)), a six-channel digital isolator carrying five channels from the Teensy to the board and DOUT back. Each side has a separate supply pin: VCC1 from the Teensy's 3V3, VCC2 from the board's rail. Each side also has a separate ground. GND1 takes the Teensy's ground and returns side 1 and C3 alone. GND2 takes the IR board's ground. The IR board takes its ground from the power board alone. The board thus reaches the star point on one path. The LED bus returns its current without crossing the Teensy's ground. The **F** suffix means that an output goes low while the other side's supply is off, so neither side then reads a high.

The four resistors around U3 keep the DOUT path defined:

- R37 and R38 bound the current if both converters drive DOUT at once. This can happen while the supplies come up, since U3's outputs are undetermined until then.
- R36 holds DOUT at a level while neither converter drives it. U3's internal pull-down of 1.5 MΩ is too weak for that beside the switching LED bus.
- R34 bounds the current should the Teensy's MISO pin and U3's output ever drive against each other.

##### U3 sits on the isolator board

The isolator board is a 10 x 24 perfboard that carries U3, R34, R36, C3 and C4. The cable between the boards carries SCK, MOSI and ADC-DOUT in two leads each, one per converter, so U1's and U2's lines need no crossing on the IR board. J-IR-ISO has a housing of six pins for U1's lines and the supply and one of five pins for U2's lines and CLOCK, on both boards. The isolator board joins each pair. The IR board keeps U1's lines apart from U2's.

### One LED driver for the whole bus

The stock machine gives every channel a separate LED driver transistor. This board shares one transistor and one Teensy pin across all channels. The signal path stays separate per channel. Every emitter therefore pulses together. No sensor sits in another's field of view, so nothing is lost by pulsing them at once.

The transistor Q1 is an IRL540N. Its datasheet specifies the on-resistance only from 4.0 V at the gate, and the board drives the gate with 3.3 V. The design therefore takes 0.1 Ω, an estimate, which costs the emitters 23 mV with every channel lit. The gate voltage still lies well above the threshold of 2.0 V at most.

### Connections

#### To the power distribution

The D24V5F3 plugs into a socket on the board. J-IR-PWR takes the power board's 5 V and feeds the socket's VIN contact. SHDN stays open, since the module pulls it to VIN.

> The D24V5F3 has no reverse-voltage protection. Turned round in its socket, the module takes 5 V on its GND pin. Its pin names are checked against the socket's before power goes on.

VOUT powers the IR board and U3's side 2: in the machine from the D24V5F3, on the bench from the Teensy's 3V3 pin. Side 1 takes the Teensy's 3.3 V, so it can never drive MISO above the Teensy's rail. Side 1 costs the Teensy up to 10.3 mA. On the bench both supplies leave that one pin: 161 mA at eight channels against the 250 mA it allows.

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

An inlane board takes four conductors, the left one from J-IR-INLANE-L and the right one from J-IR-INLANE-R:

| Wire | Pin | Function |
|---|---|---|
| yellow | 1 | the common LED cathode, through 100 Ω onto the LED bus |
| red | 2 | 3.3 V to the inlane board |
| black | 3 | Signal of U5, channel 8 or 11 |
| green | 4 | Signal of U4, channel 7 or 12 |

The upper sensors board takes six conductors from J-IR-TOP:

| Wire | Pin | Function |
|---|---|---|
| red | 1 | 3.3 V to the upper sensors board |
| black | 2 | Signal of U6 at the U lane, channel 13 |
| green | 3 | Signal of U7 at the left top lane, channel 14 |
| white | 4 | Signal of U8 at the middle top lane, channel 15 |
| blue | 5 | Signal of U9 at the right top lane, channel 16 |
| yellow | 6 | the common LED cathode, through 68 Ω onto the LED bus |

> Sensor cables keep away from the 5 V lanes and the solenoids, which disturb the reading.

## Notes for PCB building

- C5 and C6 should be X5R or X7R, rated 10 V or more, and reach 11 µF at 3.3 V bias, the figure the design is computed with. A Y5V loses too much of its nominal value to DC bias to reach it. An aluminum electrolytic fails on ESR.

### Placement distances

The figures are assumptions. No datasheet states one.

- the 100 nF parts should sit within 10 mm of the supply pin they decouple, C3 at U3's VCC1 and C4 at its VCC2, which sit at opposite corners of the package
- C5 should stay within 10 mm of the module's socket, C6 within 10 mm of one converter's VDD pin and within 26 mm of the other's
- R33 and R35 should stay within 10 mm of Q1's gate
- each channel's 4.7 kΩ should stay within 70 mm of its converter input, so the stub adds little to the source the converter samples

![IR board on perfboard](ir-board.svg)

![IR isolator board on perfboard](isolator-board.svg)

## Part list

The IR board and the isolator board need these parts beyond the Teensy 4.1 and the sensor boards.

| Qty | Part | Type | Use |
|---|---|---|---|
| 1 | Resistor 47 Ω | | **R39.** With C6 the ripple filter in the supply branch of the two converters. At 1.4 mA it drops 66 mV and dissipates 92 µW |
| up to 3 | Resistor 220 Ω | | **R2, R4, R10.** LED current limit, one per channel. Mandatory, the sensor board has none |
| 3 | Resistor 100 Ω | | **R1, R5, R6**, the three channels the stock sensor boards sit on. Same position, brighter emitter |
| 1 | Resistor 100 Ω | | **R3**, the scoop's channel with the OPB608A |
| 1 | Resistor 100 Ω | | **R9**, the exit's channel |
| 2 | Resistor 100 Ω | | **R7, R11**, one for the two emitters of each inlane board |
| 1 | Resistor 68 Ω | | **R13**, the four emitters of the upper sensors board |
| 2 | Resistor 1.2 kΩ | | **R37, R38** at each converter's DOUT pin, bounding the current should both converters drive that net at once |
| 2 | Resistor 2.2 kΩ | | **R33** limits the current into Q1's gate. **R34** sits on the isolator board and limits the current in the MISO line should the Teensy pin and U3 ever drive against each other. Both hold U3's output inside its 2 mA figure |
| up to 16 | Resistor 4.7 kΩ | | **R17 … R32.** Signal pull-down, one per channel position, fitted whether or not a sensor is connected |
| 1 | Resistor 10 kΩ | | **R36**, on the isolator board. Pulls ADC-DOUT to the board's rail, so U3's input has a defined level with both converters deselected |
| 1 | Resistor 100 kΩ | | **R35.** Gate pull-down at Q1, holds the LED bus off while the board's rail comes up |
| 2 | Ten-bit 8-channel SPI converter | MCP3008, PDIP-16 | **U1, U2.** Sixteen channel positions onto one SPI bus |
| 1 | Six-channel digital isolator | ISO7761F, SOIC-16 wide, on an adapter | **U3**, on the isolator board. Five channels from the Teensy to the IR board and DOUT back, one supply pin per side |
| 1 | Logic-level MOSFET, N-channel | IRL540N, TO-220 | Shared LED switch **Q1** |
| 4 | Ceramic 100 nF | | **C1, C2** at each converter's VDD; **C3** at U3's VCC1, **C4** at its VCC2, both on the isolator board |
| 1 | Ceramic 22 µF, X5R or X7R, 10 V or more, ≥ 11 µF at 3.3 V bias | radial MLCC | **C5.** Bulk at the 3V3 entry. Carries the 233 mA phase-start step until the regulator responds |
| 1 | Ceramic 22 µF, X5R or X7R, 10 V or more, ≥ 11 µF at 3.3 V bias | radial MLCC | **C6.** Beside the converters, behind R39: gives the regulator's ripple a path to ground, the power-save bursts at 9 kHz included, and is the bypass their sheet asks for |
| 1 | Connector, 8-pin | | **J-IR-TEENSY** to the Teensy, on the isolator board |
| 1 | Connector, 11-pin | | **J-IR-ISO** between the two boards, in housings of 6 and 5 pins on each board |
| 1 | Socket header, 4-pin | | For the D24V5F3 |
| 1 | XH header, 2-pin | | **J-IR-PWR**, the power board's 5 V |
| up to 8 | Connector, 3-pin | | One per sensor board of one channel, as the [table of the headers](#sensor-boards) names them |
| 2 | Connector, 4-pin | | **J-IR-INLANE-L** and **J-IR-INLANE-R**, one per inlane board |
| 1 | Connector, 6-pin | | **J-IR-TOP** for the upper sensors board |


### Rebuilt sensor boards

The sensors beyond the three that come out of the stock machine sit on boards built for this modification, with the collector taken straight to the rail.

| Qty | Part | Type | Use |
|---|---|---|---|
| up to 3 | Reflective sensor | QRE1113 | Emitter and detector of the exit and the two free channels |
| 4 | Reflective sensor | QRE1113 | **U4, U5** on each of the two inlane boards |
| 2 | Pin header, 4-pin, angled | | **J-IR-INLANE-L** and **J-IR-INLANE-R** at the inlane boards |
| 4 | Reflective sensor | QRE1113 | **U6, U7, U8, U9** on the upper sensors board |
| 1 | Pin header, 6-pin, angled | | **J-IR-TOP** at the upper sensors board |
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

A single QRE1113 keeps 220 Ω, where its jump stands far above the noise. The exit takes 100 Ω, which doubles that jump. The OPB608A needs 100 Ω. Its phototransistor answers weak light disproportionately little, so halving the resistor raised its jump from nothing to 44 steps.

#### The new sensor boards get no collector resistor

This design reads the node with a converter where the stock board drives a transistor base, so the 1.585 kΩ has no job here. The 4.7 kΩ pull-down alone limits the phototransistor's current. The three boards from the stock machine keep theirs. They give up roughly 25 % of read performance and in exchange already fit in the machine.

## Sources

[`figures.py`](../../../model/parts/ir-reflective/figures.py) names the page or the figure of the sheet behind each reading.

- [The stock sensor board](../../research/Rokr/2_ir-reflective-sensor-p33.md) and [the Teensy 4.1](../../research/teensy-4.1.md)
- The sensors: [Sharp GP2S700HCP](../../datasheets/IR-reflective-gp2s700hcp_e.pdf), [onsemi QRE1113](../../datasheets/QRE1113-onsemi.pdf) and [TT Electronics OPB608](../../datasheets/OPB608-TT.pdf)
- The converters: [Microchip MCP3004/3008](../../datasheets/MCP3004-3008-Microchip.pdf), DS21295D
- The supply module: [Pololu D24V5F3](https://www.pololu.com/product/2842), its [schematic](../../datasheets/D24V5Fx-Pololu-schematic.pdf) and its regulator, the [Renesas ISL85415](../../datasheets/ISL85415-Renesas.pdf), FN8373.2
- The isolator: [TI ISO7761](../../datasheets/ISO7761-TI.pdf), SLLSER1H
- The LED switch: [Infineon IRL540N](../../datasheets/IRL540N-Infineon.pdf), Rev. 2.1
- The Teensy's pin limits: [NXP IMXRT1060CEC](../../datasheets/IMXRT1060CEC.pdf), Rev. 4
