# Break beam at the ball drain

A break-beam gate across the drain reports the ball leaving play. Its emitter is a Kingbright AM4457F3C infrared LED. Its receiver is a Vishay TEKT5400S phototransistor with a daylight filter.

## Circuit

A carrier board above the drain holds the emitter D3 and the receiver Q1. It is the sensor board of channel 10 of the [IR board](../ir-reflective/design.md#ir-board). Its cable J-IR-BEAM carries the IR board's rail, the channel and the emitter's cathode, in the sensor boards' pin order.

![Break beam schematic](break-beam-schematic.svg)

### Signal

The receiver sits between the IR board's rail and the channel node, which R26 with 4.7 kΩ pulls to ground. A clear beam lifts the node. A ball in the beam lets it fall to ground. The reading therefore runs opposite to the reflective channels, where a ball raises it.

The weakest receiver lifts the clear beam's reading by 47 steps at least. The IR channels accept a ball signal down to 11 steps. With the beam dark, the receiver's leakage leaves 0.15 steps at most.

### Supply

The emitter's anode sits on the IR board's rail. Its cathode returns through R10 with 220 Ω to the LED bus, which the board's switch pulls to ground while a phase is lit. The emitter thus pulses with the reflective channels' emitters and carries 6.6 to 16.6 mA while lit.

## Teensy pins

The break beam takes no Teensy pin. Its channel reaches the Teensy through the IR board's converters.

## Firmware

The [IR driver](../../firmware/drivers/ir-sensing.md) reads the channel in the same phases as the track sensors. A channel marked `drain` in the machine config reports a ball after one reading past its threshold, where every other channel waits for two. With a phase of 600 µs this reports a ball up to 5 m/s. The [break-beam driver](../../firmware/drivers/break-beam.md) listens to that channel and publishes the event to the [event queue](../../firmware/input-handling.md).

## Mounting

The carrier board lies across the stock machine's niches on either side of the drain. D3 and Q1 are soldered to it from below and hang into the niches, 3.9 cm apart with their lenses facing each other. Their leads are soldered on the top, which also carries J-IR-BEAM's angled pin header.

![Break beam carrier board](carrier-board.svg)

## Part list

| Qty | Part | Where |
|---|---|---|
| 1 | Kingbright AM4457F3C, side-looking infrared LED, 940 nm | D3, the emitter, on the carrier board in one niche |
| 1 | Vishay TEKT5400S, side-looking phototransistor with daylight filter | Q1, the receiver, on the carrier board in the opposite niche |

## Appendix: derivations

[`figures.py`](../../../model/parts/break-beam/figures.py) computes the figures below.

### Emitter

```
EMITTER   the IR board's rail with the bus on,
          at least                                 3.158 V
          the emitter's forward voltage at 20 mA,
          at most                                  1.6 V
          the drop across the LED switch at the
          full bus                                 22 mV
          across R10, at least                   = 1.53 V
          R10                                      220 Ω
          its tolerance                            5 %
          R10 at its most                        = 231 Ω
          the emitter's current, at least        = 6.6 mA
          the rail at its most                     3.449 V
          R10 at its least                       = 209 Ω
          the emitter's current with no forward
          voltage left, at most                  = 16.6 mA
          the ambient the build assumes            40 °C
          what the emitter's derating allows
          there                                  = 40 mA
RATINGS   R10's power, at most                   = 57 mW
          its rating                              0.25 W
          the emitter's power, at most           = 14.3 mW
          what the emitter allows                  90 mW
```

### Receiver

```
LIT       the emitter's intensity at 20 mA, at
          least                                    2 mW/sr
          at its least current                   = 0.66 mW/sr
          the gap between the two niches           3.9 cm
          the irradiance at the receiver, at
          least                                  = 0.043 mW/cm²
          the receiver's light current at
          1 mW/cm² and 5 V, at least               2 mA
          and typically                            4 mA
          its sensitivity at the emitter's
          940 nm, Figure 7                         89 %
          at the 950 nm the current is given at    80 %
          Figure 4 at 1 V, typically, at
          0.1 mW/cm²                               0.21 mA
          and at 0.2 mW/cm²                        0.53 mA
          the light current at the irradiance
          above and 1 V, at least                = 0.034 mA
READING   R26, the channel's pull-down             4.7 kΩ
          R26 at its least                       = 4.465 kΩ
          what the light current lifts the node
          by, at least                           = 0.155 V
          one converter step, at most              3.304 mV
          the clear beam's reading, at least     = 47 steps
          the receiver's dark current, at most     100 nA
          R26 at its most                        = 4.935 kΩ
          what it drops across R26, at most      = 0.5 mV
          the dark beam's reading, at most       = 0.15 steps
          the least ball signal the IR channels
          accept                                   11 steps
```

### Ball

```
BALL      the steel ball                           9 mm
          the fastest ball the build assumes       3 m/s
          how long it blocks the beam            = 3 ms
          one phase                                600 µs
          phases from the ball's entry to its
          report, at most                        = 3
          the fastest ball the drain rule
          reports                                = 5 m/s
```

## Sources

- [`datasheets/AM4457F3C-Kingbright.pdf`](../../datasheets/AM4457F3C-Kingbright.pdf), DSAQ0403 Rev. V.3A: the forward voltage and the radiant intensity at 20 mA, the intensity's rise with the current, the ratings and the derating curve
- [`datasheets/TEKT5400S-Vishay.pdf`](../../datasheets/TEKT5400S-Vishay.pdf), 81569 Rev. 1.6: the light current and its curves, the dark current, the spectral sensitivity and the daylight filter
- [the IR design](../ir-reflective/design.md) and its [`figures.py`](../../../model/parts/ir-reflective/figures.py): the IR board's rail, R10, R26, the converter's step, the phase, the LED switch's drop, the resistor kit's rating, the ball, the fastest ball and the ambient the build assumes
