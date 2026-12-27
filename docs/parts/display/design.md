# Display

## Use cases

The display can be used to show various things such as:

- The player changes the game and machine settings on the display by touch.
- The host shows device faults and debug values on the display, also over a running game.
- A game shows videos from the SD card in a part of the screen or over the whole screen, with or without the game's drawings in front.
- A full-screen movie plays at 25 frames a second while the sounds keep playing.

## Hardware

This modification uses an Adafruit 2090 2.8" capacitive touch display. The panel uses an ILI9341 controller. It takes commands and pixels over an 8-bit bus. Eight data lines carry one byte at a time. The display takes the byte when the write line WR goes high. D/C tells whether the byte is a command or the data that follows one. The display listens only while CS is low. A pixel takes two bytes of RGB565, high byte first.

The touch controller is a CST026 at the I²C address 0x38.

## Installation & Mounting

The module measures 81.3 mm by 62.5 mm. A printed frame holds the module by its four holes of 3 mm. The holes sit 76.2 mm by 57.2 mm apart. The module gets screwed into the diorama's background plate. The screen faces the player in landscape. 

## Circuit

A display board carries the Adafruit 757 and the FPC board A3. A flat flex cable runs from A3 to a second FPC board, A4, which lies flat beside the module. A4 is wired to the module's 8-bit header in reverse order, its pin 1 to the header's pin 20. Pins 13 to 20 also swap within their pairs, so the wires that run down to the header do not cross. Pin 13 swaps with 14, and so on up to 19 with 20.

With the type B cable, the [display board](display-board.svg) holds only with A3's header soldered to the face that puts pin 1 at the left, seen from above with the socket at the top. With the header on the other face, pin 1 sits at the right. The board then takes the [layout for the mirrored pins](display-board-mirrored.svg).

![Display schematic](display-schematic.svg)

### Bus

The data lines D0 to D7 run from pins [40](../../pin-assignment.md "D0 to the display"), [41](../../pin-assignment.md "D1 to the display"), [17](../../pin-assignment.md "D2 to the display"), [16](../../pin-assignment.md "D3 to the display"), [22](../../pin-assignment.md "D4 to the display"), [23](../../pin-assignment.md "D5 to the display"), [20](../../pin-assignment.md "D6 to the display") and [21](../../pin-assignment.md "D7 to the display"). 

FlexIO3 is a programmable I/O block of the i.MX RT. It puts one byte on the data lines with each write, and one of its timers drives WR on pin [39](../../pin-assignment.md "WR to the display"). CS on pin [38](../../pin-assignment.md "CS to the display controller") and D/C on pin [15](../../pin-assignment.md "D/C to the display") are plain digital outputs.

The driver sets the bus pins to their weakest drive and their slow slew rate. WR then rises too gently to ring, so the display takes each byte exactly once. That edge is still fast enough for FlexIO3's clock.

The data lines change at the start of each write. WR falls once their edges have ended. It rises in the middle of the write, where the panel takes the byte, and its rising edge has ended before the data lines change again. A data edge that couples into WR therefore finds WR away from its threshold. One timer clocks the data out, and a second follows it with that delay and drives WR.

The display only receives, so the display board holds RD at 5 V. RD reaches it over the flat flex cable like every other line. CCS is tied to 3.3Vout, which keeps the module's card socket off. MOSI is tied to GND at pin 1 of the SPI header. RST and the touch controller's IRQ run over the cable as well and end unconnected on the display board.

IM0 to IM3, MISO and CD stay unconnected as well. The module's jumpers set the 8-bit mode. Pins named alike on both headers are one line on the module. On the SPI header, CLK carries C/D and D/C carries WR. These two and that header's CS stay open.

### Cable

The bus cable has three housings at each end and joins its ends by signal. At the Teensy each housing holds one group of the bus's pins. At the display board each housing holds lines of one row of A3, so no line crosses another on the board. The bus lines are blue and the two GND wires black.

| Signal | Teensy end | Display end |
|---|---|---|
| GND | J-MB-DISP-A pin 1 | J-DISP-2 pin 1 |
| D1 | J-MB-DISP-A pin 2 | J-DISP-1 pin 2 |
| D0 | J-MB-DISP-A pin 3 | J-DISP-3 pin 3 |
| WR | J-MB-DISP-A pin 4 | J-DISP-2 pin 2 |
| CS | J-MB-DISP-A pin 5 | J-DISP-2 pin 3 |
| Backlight | J-MB-DISP-A pin 6 | J-DISP-3 pin 2 |
| GND | J-MB-DISP-B pin 1 | J-DISP-1 pin 1 |
| D5 | J-MB-DISP-B pin 2 | J-DISP-1 pin 4 |
| D4 | J-MB-DISP-B pin 3 | J-DISP-3 pin 5 |
| D7 | J-MB-DISP-B pin 4 | J-DISP-1 pin 5 |
| D6 | J-MB-DISP-B pin 5 | J-DISP-3 pin 6 |
| D/C | J-MB-DISP-C pin 1 | J-DISP-3 pin 1 |
| D3 | J-MB-DISP-C pin 2 | J-DISP-1 pin 3 |
| D2 | J-MB-DISP-C pin 3 | J-DISP-3 pin 4 |

### Touch

The touch controller sits on `Wire`, with SDA on pin [18](../../pin-assignment.md "SDA to the touch controller") and SCL on pin [19](../../pin-assignment.md "SCL to the touch controller"). The bus runs at the Standard-mode rate of 100 kHz.

Between the Teensy and the module both lines pass an Adafruit 757, a converter with a BSS138 and a 10 kΩ pull-up per line on each side. Its LV side takes the Teensy's 3.3 V over a third wire of the touch cable, its HV side the board's 5 V. The Teensy's pins therefore see only the Teensy's rail. Without the Teensy's 3.3 V the transistors are off. Their body diodes block toward the Teensy, so nothing reaches a Teensy that is off. On the module R13 and R14 pull the HV side to Vin as well. The converter's GND sits on the board's GND.

### Reset

After power-up, the module holds the panel and the touch controller in reset for up to 280 ms. Until then, both ignore every command. If the module's 3.3 V falls below 3 V during play, the module resets both again. The panel then comes back with its display off. The [display driver](../../firmware/drivers/display.md) then sets it up again. The [screen component](../../firmware/components/screen.md) redraws the picture.

### Supply

The module takes its 5 V from the power board's [J-DISP](../power/design.md#outputs) over the display board. A regulator on the module makes the 3.3 V. The display draws at most 198 mA from J-DISP.

### Backlight

The backlight dims under PWM from pin [37](../../pin-assignment.md "Backlight"). The module switches the backlight on with its transistor Q4 while its line Lite is high. On the module, R7 pulls Lite toward the module's 5 V and R5 toward its 3.3 V. Lite therefore sits above 3.3 V and stays apart from every Teensy pin.

Q1 on the display board pulls Lite to GND. Pin [37](../../pin-assignment.md "Backlight") drives Q1's base through R1 on the [Teensy motherboard](../motherboard/design.md#display). While the pin is high, Q1 saturates and the backlight is off. While the pin is low, the backlight is on. The share of each PWM period that the pin spends low sets the brightness.

R8 beside R1 holds the line at GND while the pin floats. The backlight is therefore on from power-up until the firmware drives the pin.

The PWM runs at 4 kHz, fast enough that no flicker shows. Q1 and Q4 take time to switch at every edge. A low frequency keeps that time a small share of each period, so the dimmest settings still light.

## Teensy pins

| Signal | What the pin has to be |
|---|---|
| D0 to D7 | Eight pins that FlexIO3 numbers in a row, since FlexIO3 puts out a byte on eight such pins at once. FlexIO3's pins 4 to 11 are such a run |
| WR | A FlexIO3 pin outside that run, which one of FlexIO3's timers drives. Here FlexIO3's pin 13 |
| CS, D/C | Plain digital outputs |
| Backlight | A PWM pin. FlexPWM2.3 drives pin [37](../../pin-assignment.md "Backlight"). Its other pin is a solenoid sense, an input, which leaves the frequency free |
| SDA, SCL | An I²C port apart from `Wire2`, which the rotary sensor and the port expander use. A touch controller that hangs with a line held low then blocks no other device. Sharing `Wire2` would save the two pins |

[`pin-assignment.md`](../../pin-assignment.md) lists the pins and what they cost elsewhere in the build.

## Firmware

The [screen component](../../firmware/components/screen.md) draws the picture using LVGL, from layers that lie on top of each other. From the front, they are the host's layer, the game overlay layer, the game content layer and the background. The game content layer shows one [slide](../../firmware/components/screen.md#slides) at a time. The [video player](../../firmware/components/video-player.md) plays a video in a viewport on a slide.

The [display driver](../../firmware/drivers/display.md) sends what LVGL draws over FlexIO3. The [touch driver](../../firmware/drivers/touch.md) reads the touch panel. The [backlight driver](../../firmware/drivers/display.md#backlight) dims the backlight. It turns the backlight off early in the Teensy's start-up and on once the panel shows black.

## Limitations

A moving picture can show a tear. A tear is a vertical line with the frame before on one side and the new frame on the other. It occurs because the module gives no signal when the panel builds its picture. A whole screen tears in 1.2 % of the screens sent. A video in a viewport tears more often.

The screen is white from power-up until the Teensy's start-up drives the backlight's pin, since R8 holds the backlight on while the pin floats.

The video rate needs the card formatted with 32 KB clusters. In its DMA mode SdFat costs one command per cluster. Smaller clusters therefore make a video stutter.

## Part list

| Qty | Part | Where |
|---|---|---|
| 1 | Adafruit 2090, 2.8" TFT with capacitive touch, ILI9341 and CST026 | in the diorama |
| 1 | Adafruit 757, bidirectional logic level converter, BSS138 | on the display board, in SDA and SCL between the Teensy and the module |
| 2 | QUARKZMAN FFC/FPC connector board | A3 on the display board, A4 beside the module |
| 1 | QUARKZMAN flat flex cable, type B | from A3 to A4 |
| 1 | onsemi BC550C, NPN transistor, TO-92 | Q1, on the display board, pulls Lite to GND |
| 1 | 1.2 kΩ | R1, on the Teensy motherboard, from pin [37](../../pin-assignment.md "Backlight") to the backlight line |
| 1 | 100 kΩ | R8, on the Teensy motherboard, from the backlight line to GND |
## Appendix: derivations

Every figure below is recomputed by [`figures.py`](../../../model/parts/display/figures.py) from the inputs it names. `tools/figcheck.py` compares each one against the line that states it.

### Bus

```
BUS       the FlexIO3 clock                        120 MHz
          its clocks for one write                 10 clocks
          one write on the bus                   = 83.3 ns
          the ILI9341's write cycle, at least      66 ns
          the clocks from the data change until
          WR falls                                 2 clocks
          the clock the trigger adds to each edge
          of WR, measured                          1 clocks
          WR falls after the data change         = 25 ns
          WR rises after the data change         = 50 ns
          WR low                                 = 25 ns
          WR high                                = 58.3 ns
          the ILI9341's WR low and WR high, each
          at least                                 15 ns
          a buffer's delay on the module, from     1.5 ns
          up to                                    6.3 ns
          the skew between WR and the data       = 4.8 ns
          setup at the panel, at least           = 45.2 ns
          hold at the panel, at least            = 28.5 ns
          the ILI9341's setup and hold, each at
          least                                    10 ns
EDGE      a bus pin at its weakest drive, typical  157 Ω
          the cable, at most                       60 cm
          one wire of the cable                    60 pF
          a buffer input on the module             5.5 pF
          an edge between 10 % and 90 %          = 22.6 ns
          that edge per volt of the swing        = 8.65 ns/V
          what the buffers allow, at most          10 ns/V
LEVELS    the Teensy's rail                        3.3 V
          its high, at least                     = 3.11 V
          the buffers' high input level            2 V
          the margin of the high                 = 1.11 V
          the Teensy's low, at most                0.15 V
          the buffers' low input level             0.8 V
          the margin of the low                  = 0.65 V
```

### Picture

```
FRAME     the panel in landscape, pixels across  = 320
          and rows down                          = 240
          one pixel on the bus                     2 bytes
          one frame                              = 150 KB
          that frame on the bus                  = 12.8 ms
          the full screen anew, at most          = 78.1 Hz
          the panel builds its picture             79 Hz
          one such build                         = 12.7 ms
          the screens in which the build
          overtakes the write                    = 1.2 %
          one burst, eight shifters of four
          bytes                                  = 32 bytes
          that burst on the bus                  = 2.67 µs
          the processor's clock                    600 MHz
          its clocks for one refill, at most,
          measured                                 255 clocks
          its share while the bus sends          = 16.0 %
          the clocks one burst gives a refill    = 1600 clocks
          the display's tick, which steps a
          restart                                  40 ms
LVGL      its two buffers of the whole screen in
          RAM2                                   = 300 KB
          its refresh period                       33 ms
          the picture memory, the PSRAM the
          firmware's static variables leave      = 6 MB
          the opaque full-screen pictures it
          holds                                  = 42
MOVIE     the frame rate of every movie            25 Hz
          one frame                              = 40 ms
          the movie the frames read ahead hold   = 1000 ms
          their room in the picture memory       = 3.66211 MB
CARD      the card's clusters                      32 KB
          a full-screen frame from the card, at
          most, measured                           18.01 ms
          one audio chunk, at most, measured       3.13 ms
          the audio chunks the four streams read
          meanwhile                              = 1.73
          their time                             = 5.4 ms
          the card's load at 25 frames a second  = 58.6 %
          the next frame read, the audio between = 23.41 ms
          the same under full load, at most,
          measured                                 23.09 ms
          LVGL draws a frame, at most, measured    7.09 ms
          the current frame drawn and sent       = 19.89 ms
```

### Touch bus

```
TOUCH     the bus clock                            100 kHz
          one byte on the bus                      9 bits
          one read, the address, the register,
          the address again and five bytes       = 750 µs
          the touch driver's tick                  20 ms
          its share of the bus at one read a tick= 3.75 %
          the converter's pull-up on SDA and SCL   10 kΩ
          the converter's pull-ups at the Teensy,
          both lines low                         = 0.67 mA
          the BSS138's gate threshold, at most     1.5 V
          each bus line, estimated                 100 pF
          a rising edge between 0.3 and 0.7 of
          the rail                               = 848 ns
          what Standard mode allows                1000 ns
```

### Supply

```
SUPPLY    the power board's rail                   5 V
          VCC, the module regulator's output,
          at most                                = 3.35 V
          each LED's resistor                      10 Ω
          an LED's forward voltage, at least       2.9 V
          one LED, at most                       = 45 mA
          the four LEDs                          = 180 mA
          the ILI9341, assumed                     10 mA
          the touch controller, at most            5 mA
          the module, at most                    = 197 mA
          R12 at RD, from the rail, at most      = 0.53 mA
          the converter's pull-ups at Vin, both
          lines low                              = 1 mA
          J-DISP carries, at most                = 198 mA
          the adapter with no load, at most        5.25 V
          what the regulator dissipates, at most = 0.4 W
          its thermal resistance, SOT25, no
          heatsink                                 184 °C/W
          the air around it                        40 °C
          its junction, at most                  = 113 °C
          its junction rating                      150 °C
          its input, at most                       6 V
          the rail's highest peak                  5.46 V
          the buffers' input at RD, at most        5.5 V
VCC       the regulator's accuracy                 1.5 %
          VCC, at least                          = 3.25 V
          the regulator's dropout at the module's
          current, at most                       = 131 mV
          Vin it needs, at least                 = 3.49 V
          the ILI9341's lowest supply              2.5 V
          the supervisor's threshold, below        3 V
          the ILI9341's highest supply             3.3 V
          VCC above it, at most                  = 50 mV
          the ILI9341's absolute maximum           4.6 V
START     the supervisor's reset after power-up,
          at most                                  280 ms
          the ILI9341, from its reset to its
          first command                            5 ms
          the driver's first command, after
          power-up                               = 285 ms
          the ILI9341, from Sleep Out to running   120 ms
          the touch controller, from its reset to
          its first answer                         300 ms
          the driver's first touch read, after
          power-up                               = 580 ms
```

### Backlight

```
LITE      R7, from Lite to the module's 5 V          1 kΩ
          R5, from Lite to VCC                       2.2 kΩ
          their tolerance, assumed                   5 %
          what Q1 sinks from Lite, at most         = 7.13 mA
          the BC550C's saturation, given at          10 mA
          and a base current of                      0.5 mA
          its collector there, at most               250 mV
          Q4's gate threshold, at least              0.8 V
          its base, at least                         580 mV
          and at most, assumed                       0.9 V
          R1                                         1.2 kΩ
          R8                                         100 kΩ
          the resistor kit's tolerance               5 %
          Q1's base current, at least              = 1.86 mA
          the pin's current, at most               = 2.42 mA
          what a Teensy pin allows                   4 mA
          the PWM's frequency                        4 kHz
          IEEE 1789's frequency above which any
          modulation has no observable effect        3 kHz
```

## Sources

- [`datasheets/ILI9341-Ilitek.pdf`](../../datasheets/ILI9341-Ilitek.pdf), ILI9341_DS_V1.11: the 8080-I write timing in 18.3.1, the absolute maximum in 18.1, the supply range and the input levels in 18.2.1, the reset timing in 15.4, Sleep Out, the RGB565 transfer and the frame memory
- [Adafruit 757, EAGLE files](https://github.com/adafruit/4-Channel-Level-Shifter-PCB), Adafruit FET 4-Channel Shifter.sch: the converter's transistors and pull-ups
- [`datasheets/BSS138-onsemi.pdf`](../../datasheets/BSS138-onsemi.pdf), Rev C: the gate threshold and the drain-source voltage
- [`datasheets/BC546-BC550-onsemi.pdf`](../../datasheets/BC546-BC550-onsemi.pdf), BC550/D Rev. 6: the saturation voltages, the condition they are given at, the lowest base voltage, the pinout and the package
- [`parts/power/design.md`](../power/design.md): the adapter's no-load maximum, the rail's peak and J-DISP
- [`datasheets/CH280QV10-CT-ChengHao.pdf`](../../datasheets/CH280QV10-CT-ChengHao.pdf), Rev. D: the panel Adafruit names for the 2090, its active area, its four backlight LEDs and their forward voltage, and the CST026 as its touch controller
- [Adafruit, 2090 product page](https://www.adafruit.com/product/2090): the module's size, its holes and weight, and the CST026
- [Adafruit, EAGLE files of the 2090](https://github.com/adafruit/Adafruit-2.8-TFT-with-Capacitive-Touch-PCB), rev D: the buffers and their direction, the pull-ups on RD, SDA and SCL, R5 and R7 on Lite, Q4 at the backlight's cathodes, the backlight's resistors, the supervisor and the unconnected TE
- [Adafruit, 2.8" and 3.2" Color TFT Touchscreen Breakout v2](https://cdn-learn.adafruit.com/downloads/pdf/adafruit-2-8-and-3-2-color-tft-touchscreen-breakout-v2.pdf): Vin from 3 V, the touch controller's address
- [`datasheets/SN74LVC245A-TI.pdf`](../../datasheets/SN74LVC245A-TI.pdf), SCAS218X: the input levels, the transition rate, the input capacitance and the delay, standing for the module's 74LVC245
- [`datasheets/AP2112-Diodes.pdf`](../../datasheets/AP2112-Diodes.pdf), DS39724: the dropout, the output current, the accuracy, the input range and the thermal resistance
- [`datasheets/APX803-Diodes.pdf`](../../datasheets/APX803-Diodes.pdf), DS32131: the reset timeout, the threshold variants and their hysteresis
- [`datasheets/CST026-Hynitron.pdf`](../../datasheets/CST026-Hynitron.pdf): the touch controller's supply current and its I²C clock
- [FocalTech, FT6x06 datasheet](https://cdn-shop.adafruit.com/datasheets/FT6x06%20Datasheet_V0.1_Preliminary_20120723.pdf), V0.1: the time from reset to the first I²C answer
- [`datasheets/IMXRT1060CEC.pdf`](../../datasheets/IMXRT1060CEC.pdf), Rev. 4: Table 27, the pads' drive strengths
- [i.MX RT1060 reference manual](https://www.pjrc.com/teensy/IMXRT1060RM_rev3.pdf), Rev. 3: Table 14-5, the FlexIO clock's limit; 50.3.3.1, the shifters that drive several pins; 50.6.1.4, the software reset during which FlexIO takes no register write; Table 4-3, no DMA request for FlexIO3
- [`firmware/bench/card-speed`](../../../firmware/bench/card-speed/card-speed.ino): the measured time of an audio chunk from the card
- [`firmware/bench/stack`](../../../firmware/bench/stack/src/main.cpp): the measured time of a full-screen frame from the card under FreeRTOS
- [`datasheets/UM10204-NXP.pdf`](../../datasheets/UM10204-NXP.pdf): the Standard-mode rise time
- [`research/teensy-4.1.md`](../../research/teensy-4.1.md): the pins are not 5 V tolerant
- [`pin-assignment.md`](../../pin-assignment.md): the display's pins and their cost
- IEEE Std 1789-2015, Recommended Practice 2: the frequency above which any modulation of a light has no observable effect
