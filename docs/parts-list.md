# Part list (BOM)

*Parts marked * are optional.*

## Base kit

| Item | Qty |
|---|---|
| Robotime ROKR Pinball Machine EG01 | 1 |

## Electronics

### Breakout boards

| Part | Qty | Description | Spec | Supplier |
|---|---|---|---|---|
| Teensy 4.1 | 1 | Microcontroller | [`teensy-4.1`](https://www.pjrc.com/store/teensy41.html) | [PJRC](https://www.pjrc.com/store/teensy41.html) |
| Pololu D24V5F3 | 1 | 3.3 V step-down module, plugged into the IR board, fed from the power board | [`parts/ir-reflective/design.md`](parts/ir-reflective/design.md#supply-and-input-filter) | [Pololu](https://www.pololu.com/product/2842) |
| Adafruit 2090 | 1 | 2.8" TFT with capacitive touch, ILI9341 and CST026, in the diorama | [`parts/display/design.md`](parts/display/design.md) | [Adafruit 2090](https://www.adafruit.com/product/2090) |
| Adafruit 757 | 1 | Bidirectional logic level converter, BSS138, in the display's touch bus | [`parts/display/design.md`](parts/display/design.md#touch) | [Adafruit 757](https://www.adafruit.com/product/757) |
| QUARKZMAN FFC/FPC connector board, 20 pins | 2 | Socket for the display's flat flex cable, A3 on the display board and A4 beside the module | [`research/Custom/quarkzman-fpc.md`](research/Custom/quarkzman-fpc.md) | [Amazon B0D846Z73P](https://www.amazon.de/dp/B0D846Z73P) |
| DFRobot DFR0954 | 1 | I²S class D amplifier module, MAX98357A | [`datasheets/MAX98357A-MAX98357B-Maxim.pdf`](datasheets/MAX98357A-MAX98357B-Maxim.pdf), [module schematic](datasheets/DFR0954-DFRobot-schematic.pdf) | [DFRobot DFR0954](https://www.dfrobot.com/product-2614.html) |
| Seeed 101020692 | 1 | Grove magnetic rotary position sensor, an AS5600 on I²C | [`datasheets/AS5600-ams.pdf`](datasheets/AS5600-ams.pdf), [module schematic](datasheets/Grove-AS5600-Seeed-schematic.pdf) | [Seeed Studio 101020692](https://www.seeedstudio.com/Grove-12-bit-Magnetic-Rotary-Position-Sensor-AS5600-p-4192.html) |

### Passive components

| Part | Qty | Description | Spec | Supplier |
|---|---|---|---|---|
| Rubycon 16ZLH1000MEFC8X20 | 5 | 1000 µF 16 V electrolytic, the bulk at the power board's input (C1, C2), at each of the two lighting boards (C2 there) and beside C91 on the coil board (C93) | [`parts/power/design.md`](parts/power/design.md#input), [`datasheets/ZLH-Rubycon.pdf`](datasheets/ZLH-Rubycon.pdf) | [DigiKey](https://www.digikey.de/en/products/result?keywords=16ZLH1000MEFC8X20) |
| KEMET ESL107M016AC3AA | 3 | 100 µF 16 V electrolytic, the bulk at the solenoid coil board (C91), the scoop board (C92) and the servo (C1) | [`parts/solenoid/design.md`](parts/solenoid/design.md#supply), [`parts/servo/design.md`](parts/servo/design.md#supply) | [DigiKey](https://www.digikey.de/en/products/result?keywords=ESL107M016AC3AA) |
| Vishay K104K15X7RF5TL2 | 12 | 100 nF 50 V X7R ceramic, radial: the decoupling at the buffers, the converters, the isolator and the port expanders, and the solenoid board's sense filters | [`parts/lighting/design.md`](parts/lighting/design.md#level-shifting), [`parts/solenoid/design.md`](parts/solenoid/design.md#sense), [`parts/ir-reflective/design.md`](parts/ir-reflective/design.md#supply-and-input-filter), [`parts/port-expander/design.md`](parts/port-expander/design.md#supply), [`parts/servo/design.md`](parts/servo/design.md#supply) | [DigiKey](https://www.digikey.de/en/products/result?keywords=K104K15X7RF5TL2) |
| TDK FG11X7R1C226MRT06 | 2 | 22 µF 16 V X7R ceramic, radial, the IR board's C5 and C6 | [`parts/ir-reflective/design.md`](parts/ir-reflective/design.md#supply-and-input-filter) | [DigiKey](https://www.digikey.de/en/products/result?keywords=FG11X7R1C226MRT06) |
| T2A fuse, 5 × 20 mm* | 1 | 2 A time-lag, F1 on the power board | [`parts/power/design.md`](parts/power/design.md#input-protection) | |
| justPi resistor kit JUS-19729 | 1 | 200 carbon-film resistors, 20 each of ten values, 5 %, 0.25 W: every resistor of the build | [Botland product page](https://botland.de/widerstands-kits/19729-satz-justpi-widerstaende-cf-tht-14w-beschrieben-200-stk-5903351243117.html) | [Botland](https://botland.de/widerstands-kits/19729-satz-justpi-widerstaende-cf-tht-14w-beschrieben-200-stk-5903351243117.html) |

The build takes these values from the resistor kit:

| Value | Qty | Where |
|---|---|---|
| 47 Ω | 1 | R39 on the IR board |
| 68 Ω | 1 | R13 on the IR board for the upper sensors board |
| 100 Ω | 7 | R1, R5 and R6 on the IR board for the three stock sensor boards, R3 for the scoop's OPB608A, R9 for the exit's QRE1113, R7 and R11 for the two inlane boards |
| 220 Ω | up to 3 | R2, R4 and R10 on the IR board, for the QRE1113 sensor boards and the break beam's emitter |
| 330 Ω | 7 | R4 to R6 on each lighting board, R91 on the solenoid sense board |
| 1.2 kΩ | 8 | R1 on the Teensy motherboard, R11 to R13 on the solenoid coil board, R14 on the scoop board, R2 on the servo board, R37 and R38 on the IR board |
| 2.2 kΩ | 9 | R1 to R3 on each lighting board, R3 on the servo board, R33 and R34 on the IR board |
| 4.7 kΩ | up to 19 | R17 to R32 on the IR board, R5 to R7 on the port expander board |
| 10 kΩ | 13 | R1* on the power board with Q1, R21 to R23 on the solenoid coil board, R24 on the scoop board, R31 to R33 and R41 to R43 on the sense board, R1 on the servo board, R36 on the IR board |
| 100 kΩ | 3 | R4 and R8 on the Teensy motherboard, R35 on the IR board |

### Semiconductors

| Part | Qty | Description | Spec | Supplier |
|---|---|---|---|---|
| TI CD74HCT125E | 3 | Quad buffer, DIP-14: U1 on each of the two lighting boards and U1 on the servo board | [TI CD74HCT125](https://www.ti.com/lit/ds/symlink/cd74hct125.pdf) | [DigiKey](https://www.digikey.de/en/products/result?keywords=CD74HCT125E) |
| Microchip MCP3008, PDIP-16 | 2 | Ten-bit 8-channel SPI converter, U1 and U2 on the IR board | [`datasheets/MCP3004-3008-Microchip.pdf`](datasheets/MCP3004-3008-Microchip.pdf) | [DigiKey](https://www.digikey.de/en/products/result?keywords=MCP3008-I%2FP) |
| TI ISO7761FDWR, SOIC-16 wide | 1 | Six-channel digital isolator, U3 on the IR board | [`datasheets/ISO7761-TI.pdf`](datasheets/ISO7761-TI.pdf) | [DigiKey](https://www.digikey.de/en/products/result?keywords=ISO7761FDWR) |
| SparkFun COM-28391 | 1 | 8 MB PSRAM, an AP Memory APS6404L-3SQR, soldered to the Teensy's smaller memory pads | [`parts/psram/design.md`](parts/psram/design.md) | [SparkFun COM-28391](https://www.sparkfun.com/products/28391) |
| Microchip MCP23008-E/P, PDIP-18 | 2 | I²C port expander with eight inputs: U1 on the port expander board, which reads the contacts, and U2 on the second port expander board, which reads the flipper buttons | [`parts/port-expander/design.md`](parts/port-expander/design.md), [`datasheets/MCP23008-MCP23S08-Microchip.pdf`](datasheets/MCP23008-MCP23S08-Microchip.pdf) | [Microchip MCP23008](https://www.microchip.com/en-us/product/MCP23008) |
| Infineon IRL540N, TO-220 | 5 | Logic-level N-channel MOSFET: Q1 to Q3 on the solenoid coil board, Q4 on the scoop board and Q1 on the IR board | [`datasheets/IRL540N-Infineon.pdf`](datasheets/IRL540N-Infineon.pdf) | [DigiKey](https://www.digikey.de/en/products/result?keywords=IRL540NPBF) |
| ST STP160N3LL, TO-220* | 1 | N-channel MOSFET, Q1 on the power board, the reverse-polarity switch | [`datasheets/STP160N3LL-ST.pdf`](datasheets/STP160N3LL-ST.pdf) | [DigiKey](https://www.digikey.de/en/products/result?keywords=STP160N3LL) |
| onsemi BC550C, TO-92 | 1 | NPN transistor, Q1 on the display board, which switches the backlight | [`datasheets/BC546-BC550-onsemi.pdf`](datasheets/BC546-BC550-onsemi.pdf) | [DigiKey](https://www.digikey.de/en/products/result?keywords=BC550C) |
| Taiwan Semiconductor 1N5819, DO-41 | 6 | Schottky diode: D1 to D4 across the coils, D1 on the Teensy motherboard in front of VIN, D2 from the Teensy's VUSB hole to its VIN pin | [`datasheets/1N5817-1N5819-TSC.pdf`](datasheets/1N5817-1N5819-TSC.pdf) | [DigiKey](https://www.digikey.de/en/products/detail/taiwan-semiconductor-corporation/1N5819-R0G/7357079) |
| onsemi QRE1113 | up to 11 | Reflective sensor, through-hole, for the rebuilt IR sensor boards | [`parts/ir-reflective/design.md`](parts/ir-reflective/design.md#rebuilt-sensor-boards) | [DigiKey](https://www.digikey.de/en/products/detail/onsemi/QRE1113/2175990) |
| TT Electronics OPB608A | 1 | Reflective sensor, through-hole, for the scoop's IR sensor board | [`parts/ir-reflective/design.md`](parts/ir-reflective/design.md#rebuilt-sensor-boards) | [DigiKey](https://www.digikey.de/en/products/result?keywords=OPB608A) |
| Kingbright AM4457F3C | 1 | Side-looking 940 nm infrared LED, the emitter of the ball drain gate | [`datasheets/AM4457F3C-Kingbright.pdf`](datasheets/AM4457F3C-Kingbright.pdf) | [DigiKey 754-2088-ND](https://www.digikey.de/en/products/detail/kingbright/AM4457F3C/7318897) |
| Vishay TEKT5400S | 1 | Side-looking phototransistor with daylight filter, the receiver of the ball drain gate | [`datasheets/TEKT5400S-Vishay.pdf`](datasheets/TEKT5400S-Vishay.pdf) | [DigiKey TEKT5400S-ND](https://www.digikey.de/en/products/detail/vishay-semiconductor-opto-division/TEKT5400S/1681176) |

Both reflective sensors are bought, since neither their performance nor their fit in the machine is known yet. The rebuilt sensor boards carry the one that does better.

### Other

| Part | Qty | Description | Spec | Supplier |
|---|---|---|---|---|
| SEZO WS2812B strip | 1 | 2 m, 160 LEDs/m, 2.7 mm wide: the perimeters, the ceiling and the playfield lights | [`research/Custom/sezo-ws2812b-strip.md`](research/Custom/sezo-ws2812b-strip.md) | [Amazon](https://amzn.eu/d/0jcgB8mw) |
| BTF-Lighting WS2812B-2020 strip * | 1 | 1 m, 160 LEDs/m, 5 mm wide: playfield lights, in place of SEZO segments | [`research/Custom/ws2812b-2020-strip.md`](research/Custom/ws2812b-2020-strip.md) | [Amazon](https://www.amazon.de/dp/B0DP4RHFT7) |
| DFRobot SER0049 | 1 | 9 g micro servo, 180°, with clutch and stall protection | [`datasheets/SER0049-DFRobot.pdf`](datasheets/SER0049-DFRobot.pdf) | [DFRobot SER0049](https://www.dfrobot.com/product-2120.html) |
| Microswitch, changeover, long lever | 2 | The left and the right flipper button | [`parts/controls/design.md`](parts/controls/design.md#flipper-buttons) | [Amazon B0D4K8N7BN](https://www.amazon.de/dp/B0D4K8N7BN) |
| Adafruit 3992 | 1 | Push-pull solenoid, the scoop's coil | [`parts/solenoid/design.md`](parts/solenoid/design.md) | [Adafruit 3992](https://www.adafruit.com/product/3992) |
| JST XH set | 1 | 2.5 mm headers with housings and crimp contacts, 20 each of 2 and 3 pins, 15 of 4, 10 each of 5 and 6: the supply pairs' headers and the cables' housings | [`connectors.md`](connectors.md#kinds), [`datasheets/XH-JST.pdf`](datasheets/XH-JST.pdf) | |
| Adafruit 1207 | 1 | SOIC-16 to DIP adapter that carries U3, the ISO7761F, in the through-hole build | [`parts/ir-reflective/design.md`](parts/ir-reflective/design.md#part-list) | [Adafruit 1207](https://www.adafruit.com/product/1207) |
| Eyelet terminal | 6 | Three for M2.5 or larger at the bumper shells. One for M3 or larger at the bumper foil, held there by a conductive screw. Two of any size at the bells | [`parts/solenoid/design.md`](parts/solenoid/design.md#connectors), [`parts/contacts/design.md`](parts/contacts/design.md#bells) | |
| Fuse holder, 5 × 20 mm* | 1 | Holds F1 on the power board | [`parts/power/design.md`](parts/power/design.md#input-protection) | |
| Disc magnet | 1 | 6 x 2.5 mm, N35, diametrically magnetized, in the cap on the sea lion rod's end | [`parts/magnetic-rotary/design.md`](parts/magnetic-rotary/design.md#part-list) | |
| 5 V adapter | 1 | 3 A or 6 A, short-circuit and overload protected | [`parts/power/design.md`](parts/power/design.md#adapter) | |
| microSD card | 1 | Class A1 or A2, in the Teensy's slot | [`firmware/drivers/storage.md`](firmware/drivers/storage.md), [`parts/display/design.md`](parts/display/design.md#picture) | |

## Mechanical / 3D-printed

| Part | Qty | Material | Spec | Source file |
|---|---|---|---|---|
| Printed light diffuser | one per new playfield light in sight | | [`parts/lighting/design.md`](parts/lighting/design.md#mounting) | |

## Consumables

| Item | Qty | Spec | Supplier |
|---|---|---|---|
| Wire, 16 AWG, from the barrel jack to J-IN | a pair of up to 30 cm | [`parts/power/design.md`](parts/power/design.md#input) | |
| Wire, 18 AWG stranded, from J-LIGHT1 and J-LIGHT2 to the lighting boards, a ferrule on each end | two pairs of up to 30 cm, 8 ferrules | [`parts/lighting/design.md`](parts/lighting/design.md#supply) | |
| Wire, 22 AWG, from the power board's other outputs | one pair per output | [`parts/power/design.md`](parts/power/design.md#wiring) | |
| Dupont cables, 26 AWG, point to point from the boards to the small consumers | as needed | [`parts/power/design.md`](parts/power/design.md#wiring) | |
| QUARKZMAN flat flex cable, 20 conductors, 0.5 mm pitch, type B, 250 mm | 1 | [`research/Custom/quarkzman-fpc.md`](research/Custom/quarkzman-fpc.md) | [Amazon B0G15RKF2G](https://www.amazon.de/dp/B0G15RKF2G) |
| Neutral-curing RTV silicone, to hold and insulate A4's wires at the module | one tube | | [Amazon B0DT461WL7](https://www.amazon.de/dp/B0DT461WL7) |
| Perfboard, 2.54 mm pitch, in several sizes, with 2.54 mm pin headers | as needed | | |
