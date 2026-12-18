# IR Ball Sensing Driver

The driver turns the IR channels into ball events. The sensors it reads are designed in [`docs/parts/ir-reflective/design.md`](../../parts/ir-reflective/design.md).

## What the driver does

The emitters pulse in two phases, lit and dark, and every registered channel is read in both. A ball changes the difference between the two readings. The room light drops out of that difference. A channel reports a ball once that difference crosses its threshold twice in a row, and reports the ball gone once it falls under the release threshold twice in a row.

## Driver events

The driver publishes two kinds of events. Each names the channel as its source, carries the instant of detection as its timestamp, and goes into the queue that [`input-handling.md`](../input-handling.md) describes.

| Event | When | Payload |
|---|---|---|
| `BALL_DETECTED` | a ball has arrived over the channel | none |
| `BALL_RELEASED` | the ball has gone again | the dwell in milliseconds |

Game logic can still poll the channel state with `getState()`.

## Beams across the track

A channel can also carry a beam across the track, such as the drain's, which a ball breaks. Its ball lowers the difference, so its entry in the config is marked `inverted` and holds `ball_build` under `clear_build`. The driver then takes every comparison the other way round. The fault rule of [device faults](#device-faults) stays off for such a channel, since a dark emitter reads like a broken beam.

The channel that serves the drain reports a ball after one reading past its threshold. A ball falls through the drain faster than it rolls over a track sensor, and one reading spans three phases where two span five. Its release still takes two readings.

[`firmware/src/drivers/ir-sensing.h`](../../../firmware/src/drivers/ir-sensing.h) holds the driver. [`ir-phases.h`](../../../firmware/src/drivers/ir-phases.h) holds the counter and the bus it reads through, and [`ir-phase-plan.h`](../../../firmware/src/drivers/ir-phase-plan.h) the phase plan.

## Reading the channels

Reading goes on continuously, in phases of one fixed length `T`. A phase toggles the emitters at its start, waits while the sensors answer that toggle, reads every registered channel, and evaluates what it read. The channels hang on converters that the Teensy reads over SPI. Reading one channel is one conversion: the converter samples the voltage at that channel and shifts a ten-bit number back over that bus.

A free-running counter in the Teensy controls those phases. It is channel 2 of QuadTimer3, recorded in [`docs/pin-assignment.md`](../../pin-assignment.md). It counts the 150 MHz peripheral clock divided by 4. Its 16-bit counter then spans 1.74 ms, which holds every phase up to the 1.5 ms fallback. It drives the CLOCK conductor, which switches every sensor LED to on and off. One cycle is `2T`, a dark phase and then a lit one at 50 % duty. The driver owns QuadTimer3, as [`general-design.md`](../general-design.md#exclusive-peripherals) records.

The firmware never stops or stretches that counter, so no phase waits for the driver.

A bench with one or two sensors can do without the converters. The Teensy's ADC1 then reads them on the pins of CS-A and CS-B at the same ten bits, and their emitters pulse through the LED switch on CLOCK at the machine's current. Such a sensor takes its supply from the Teensy's 3V3 pin alone, because a sensor on another rail drives the pin while the Teensy is off.

### Phase length

The phase length `T` is not a constant of the firmware. At initialization the driver computes it from the number of channels registered with it. The parameters that enter it:

```
D         a ball's dwell over a sensor            = 3 ms, estimated from the stock machine's measured emitter period
k         readings in a row a hit has to survive  = 2
f_SPI     the rate the ADCs tick                  = 1.35 MHz
t_conv    one channel, 24 ticks, three bytes      = 17.78 µs
t_ovh     the firmware's cost per channel     = 2 µs reserved, 0.95 µs measured under load
t_inv     the earliest a channel may be read          = 77 µs, the slowest sensor's half step, measured
jit       reserve kept at the end of the phase     = 10 µs, unused under load, where blocks ended by 570 µs
N         channels registered with the driver
t_budget  N · (t_conv + t_ovh), up to the next 10 µs    how long reading every channel takes
t_first   T − t_budget − jit                     when sensor reading has to start
```

The dwell sets the longest possible phase length. The two readings a hit has to survive have to fit inside that dwell. A reading is the lit value less the mean of the two dark values on either side of it. It therefore spans three phases, `[dark, lit, dark_next]`, which gives `(2k + 1) · T ≤ D`. At `k = 2` two readings therefore span five phases.

The read sets the shortest possible phase length. Every registered channel has to be read inside the current phase, one after another. None of them may be read right at the start of a phase, where a sensor's output still sits near the level of the previous one. The read block therefore starts no earlier than `t_inv` and ends with the phase. A phase can hold `N` channels only if `t_budget + t_inv + jit ≤ T`.

Between the two bounds, a longer phase leaves the sensors more time to settle and returns more signal. It also needs a longer dwell, which means a slower ball. `T_max` therefore follows from the dwell this design assumes and trades against ball speed. The fastest ball a phase still confirms covers the ball's diameter in `(2k + 1) · T`, 3 m/s at the phase this design runs. At initialization the driver works through these steps:

1. `T_max`, the longest phase the dwell allows: `D / (2k + 1)`, down to the next 10 µs.
2. `t_budget`, what reading the `N` channels costs: `N · (t_conv + t_ovh)`, up to the next 10 µs.
3. The range that works at all, `t_budget + t_inv + jit` up to `T_max`. An empty range means `N` does not fit, and the driver refuses to run.
4. `T`, by walking that range in steps of 10 µs and keeping the phase where the first channel has settled furthest and a pass still delivers `k` readings.
5. `t_first`, when the read block starts: `T − t_budget − jit`.

```
T_max     = 3 ms / 5, down to the next 10 µs               = 600 µs
t_budget  = 16 · (17.78 µs + 2 µs), up to the next 10 µs   = 320 µs
range       320 µs + 77 µs + 10 µs ≤ 600 µs                holds, so sixteen channels fit
T         = 600 µs, the longest phase in that range
t_first   = 600 µs − 320 µs − 10 µs                        = 270 µs
```

[`channel-model`](../../parts/ir-reflective/channel-model/index.html) picks the phase on further criteria, among them the false-report target and the weakest sensor's margin. The driver can follow it later with the same arithmetic.

### Execution and timing

No stage of a phase runs in the main loop. The Teensy's peripherals hold the exact timing.

| Stage | Constraint | Hardware |
|---|---|---|
| Phase start | a constant phase length | channel 2 of QuadTimer3, the counter that controls the phases |
| Settling | no channel read before `t_inv` into the phase | channel 3, which channel 2 restarts at every phase start. Its compare at `t_first` starts the transfer, and it keeps counting past that compare until channel 2 restarts it |
| Reading | all channels read before the phase ends | LPSPI4's FIFO, one receive interrupt per conversion, with the core free for the loop |
| Evaluating | finished before the next block's interrupt arrives | the interrupt of the last conversion |

The core spends one interrupt at `t_first` to start the transfer, one per conversion, and one evaluation per phase, whatever the loop is doing. The evaluation may run past the end of its phase. Its deadline is the start of the next read, `jit + t_first` after the last conversion. Nothing touches the sensors in between.

At sixteen channels, the conversions hold the sensors' SPI bus for 320 µs of every phase.

### Reading sensor values

The MCP3008 limits the SPI clock to **1.35 MHz**. One conversion takes 24 clocks at that rate, 17.78 µs. On top of its clock time, the driver reserves 2 µs per conversion for the chip's timing and for interrupting on completion.

LPSPI4 is the SPI bus of the converters, and the driver feeds it directly. LPSPI4's receive interrupt takes each conversion's reply and starts the next conversion. Once FreeRTOS has started, the driver sets that interrupt to the IR's priority in [`general-design.md`](../general-design.md#interrupts). The SPI library's asynchronous transfer attaches its DMA interrupt without a priority and gives the driver no access to that DMA channel. Its interrupt would therefore keep the priority that starting FreeRTOS gives every interrupt.

Every conversion runs as a separate transfer. The MCP3008 samples only when it is addressed anew, so one transfer spanning the whole block would return a single reading.

The driver starts a conversion only while `t_conv + t_ovh` still fits in what is left of the phase. The channels after the first one that does not fit go unread. The evaluation runs regardless.

The driver times every read block with `ARM_DWT_CYCCNT`. `t_ovh` is the longest block under load divided by `N`, less `t_conv`. It has to stay within `(T − jit − t_inv) / N − t_conv`. Measured under load, it comes to 0.95 µs, inside the 2 µs the driver reserves.

## Calibration

### Build step

The build step is a calibration run once with the sensors already in the playfield. It is run again whenever the playfield changes under a sensor.

The build step records two figures per channel: its value over a clear track and its value with a ball on it. The detector's collector current spreads from 60 µA to 410 µA under identical conditions, so a pair that fits one channel misses another by several times over. [`docs/parts/ir-reflective/design.md`](../../parts/ir-reflective/design.md#driver) holds what a channel is expected to deliver.

The pair also depends on where a channel sits in the read order, because the sensors are still rising when the read block starts. A channel read early returns a smaller difference for the same ball. Both effects are fixed per channel, so the build step settles the pair and the read order together. Adding or moving a channel voids both and needs a new build step. The read order puts the weakest sensor last, where the swing is largest.

The installation has to give every channel a clear-track difference of at least 1.5× its noise, because the start-up calibration scales each channel by that difference. Averaged over two hundred readings, the factor then stays within 5 %.

The machine runs the build step through the [IR recorder](../../../firmware/src/host/ir-recorder.h). It measures every channel over a clear track, then one channel with a ball on it, each over as many readings as the start-up calibration takes. An entry of `ir.channels` without build values registers its channel, so a new sensor is read and can be recorded. Service on the display records one sensor at a time. Such a recording keeps the read order, so its pair stays valid and the next start reads it. The operator test's ball sensors station records every sensor for the Arcade and then sets the read order from all pairs. A channel the new order moves loses its pair, since its new place changes what it reads. It is recorded again after the restart.

### At start-up

A build step cannot cover drift. The supply voltage sets how much light a channel puts out. It can sit anywhere in its tolerance band from one boot to the next. Ambient temperature moves the detector's collector current. The emitter ages over the years. All three scale the clear reading and the ball reading together, so a threshold built from two fixed numbers walks off the middle between them. The startup calibration therefore measures a scale factor for each channel. It averages two hundred readings, because a single reading would carry its noise into the channel's threshold. It waits five cycles first, while the sensor outputs and the converters' reference settle.

Reporting and release use two thresholds. A ball is reported once two readings in a row exceed `threshold`, and released once two in a row fall under `release`. Thus, a ball resting near `threshold` does not report and release on noise alone.

The release margin `m_r` is how far `release` sits under `threshold`. It is counted in multiples of `σ`, the noise a channel's value carries with nothing moving over it. Its size is set for one false release a year. A ball resting exactly on `threshold` is released only when the noise falls under `−m_r σ` twice in a row. `Q(m_r)² × readings per second = 1 / year` settles `m_r`, where `Q` is the tail of the normal distribution. `release` also has to stay 2 σ above `clear`, or a ball that leaves is never released. For a channel that means the margin condition, `(ball − clear) / 2 ≥ (m_r + 2) σ`.

A ball that settles on a sensor rocks there. Its value then swings by more than the noise. `release` therefore lies at least a quarter of `ball − clear` under `threshold`. That quarter still keeps `release` 2 σ above `clear` wherever the margin condition holds.

The calibration sets each channel by these rules:

- A channel whose average lies near `clear_build` gets the scale `average / clear_build`.
- A channel whose average lies near `ball_build` gets the scale `average / ball_build`.
- A channel whose average lies near neither keeps the scale 1.
- A beam compares its average with the midpoint of its build values, since a broken beam reads near zero and gives no ratio. A beam broken at start-up keeps the scale 1.
- `clear` and `ball` are `clear_build` and `ball_build` times that scale.
- `threshold` lies midway between them, at `(clear + ball) / 2`.
- `release` lies `m_r σ` or a quarter of `ball − clear` under `threshold`, whichever is more.

At calibration, a channel that misses the margin condition restarts the driver with a longer phase. With a longer phase `ball − clear` grows while `m_r` falls. In exchange, the fastest ball the driver detects gets slower. If a channel still misses the margin condition, a second restart falls back to 1.5 ms, the phase the stock machine runs. There is no third attempt. A channel that still fails is reported.

The startup calibration also reads the noise floor. The same two hundred readings take a quarter of a second and estimate σ on one clear channel to within 5 %. A σ 10 % low would turn one false release a year into one every ten days. The measured σ sets only `release`, because a phase tuned to it would fit the machine to the room it booted in.

> [!WARNING]
> ### TODO: measure σ on the finished board
>
> The σ in [`channel-model`](../../parts/ir-reflective/channel-model/index.html) is an estimate, so the phase and the margin condition rest on one. The start-up calibration measures σ on every boot, but uses it only for `release`. Nothing carries it back into the model. Run the calibration once on the finished board with the lighting subsystem running and the room lit by a flickering LED lamp rather than by daylight. Put the σ it reports into `channel-model`.

A ball lying on a channel at power-up needs no special handling. That channel reads about five times its clear value. Drift moves a reading only by tens of percent. The calibration therefore tells the two cases apart and scales against `ball_build`.

## Config

The build step's results stand in the [machine config](../components/config.md) as the list `ir.channels`, which is empty by default. Each entry holds one channel:

| Field | What it holds | Range |
|---|---|---|
| `channel` | the number the game uses for that sensor | 0 to 15, each channel once |
| `clear_build` | the channel's value over a clear track, in converter steps | 0 to 1023 |
| `ball_build` | the same with a ball on it | 0 to 1023, above `clear_build`, under it where `inverted` |
| `order` | the channel's place in the read order | 0 to 15 |
| `sensor` | the sensor the channel serves on the playfield | `drain`, `exit`, `scoop`, `top_lane_1` to `top_lane_3`, `ramp_1` to `ramp_3`, `inlane_1` to `inlane_4` or `orbit`, each sensor once |
| `inverted` | a ball lowers the channel's value, as on a beam across the track | true or false, false by default |

The main task hands the list over with `configure()`. Every entry registers its channel, and the driver reads the registered channels alone. An entry whose channel lies outside the range is left out, and so is a later entry of a channel an earlier one named. An entry whose `ball_build` equals its `clear_build`, or lies on the side of it that `inverted` excludes, registers its channel without thresholds. That channel is read, reports no ball and fails its calibration at start-up. A later entry that names a sensor an earlier one named keeps its channel and serves no sensor. `begin()` writes one warning to the log for each of the five mistakes. With an empty list `begin()` returns false, as it does until the build step has run once.

## Start-up

`begin()` sets the driver up in this order:

1. It attaches the driver's queue to the event queue.
2. It drives both chip selects high before SPI starts, or both converters answer at once.
3. It drives the LED gate low and never sets that pin to `INPUT_PULLUP`, which the isolator reads as a high.
4. It lets `SPI.begin()` set up the pins and the clock, and attaches LPSPI4's receive interrupt at the IR's priority.
5. It computes `T` and `t_first` from the channel count, or refuses to run.
6. It starts channels 2 and 3 of QuadTimer3, which run free from then on.
7. It discards the cycles in which the sensors and the converters' reference settle.
8. It runs the start-up calibration.

## Device faults

A channel counts as failed once its lit-minus-dark difference has stayed under half its clear value for 1 s. A ball over the sensor reflects more light and makes the difference larger, never smaller. A difference that stays low therefore means a failed channel.

A channel whose clear difference is small against its noise can miss a lost emitter, because the noise alone then keeps reaching half its clear value.

At start-up, the calibration expects every channel to read close to its clear value, or close to its ball value when a ball lies on it. A channel that reads neither counts as failed until the next start and reports no ball until then, since its thresholds rest on figures it no longer reads.

[`failed()`](../error-handling.md#device-faults) reports one bit per channel and no error code.
