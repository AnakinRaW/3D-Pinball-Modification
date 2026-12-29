# Connectors

## Kinds

The kind of a connector tells what it carries, so a plug fits only where it belongs.

| Kind | Carries | Pin order |
|---|---|---|
| XH header, 2 pins | a 5 V supply pair, and nothing else | pin 1 GND, pin 2 5 V |
| XH header, 3 to 6 pins | a signal cable to the Teensy. Where it carries the Teensy's 3V3 or GND, a plug turned round would reverse a chip's supply | as each board's table gives, the same at both ends of a cable |
| Pin header, 3 pins, at J-LA to J-LF | an LED chain | pin 1 5 V, pin 2 data, pin 3 GND on both boards, with a mark on the 5 V side of header and plug |
| Screw terminal | J-IN, the scoop's coil and the lighting's power at both ends of its pairs | pin 1 5 V, pin 2 GND or the drain |
| Pin header | the other signals and the plugs of stock parts | as each board's table gives |

Seen from above with the latch at the bottom, an XH header has pin 1 on the left, on every board, and an XH header that carries GND carries it on pin 1. A screw terminal seen from above with its wire openings at the bottom has pin 1 on the right, so a supply's GND sits on the left at every connector. J-IN on the power board has them the other way round. Every housing numbers its pins in order along its row. `tools/perfboard` checks all three. A cable between two XH headers is crimped straight, pin n to pin n. A cable whose ends order the signals differently joins its ends by signal, as the board's table gives per end.

The XH set is JST's XH series on 2.5 mm, or a copy of it. [`XH-JST.pdf`](datasheets/XH-JST.pdf) rates a contact for 3 A at AWG 22 on page 1, with a contact resistance of 10 mΩ new and 20 mΩ after the environmental tests. Its crimp contacts take AWG 30 to 22 on page 2. A pin header takes the XH set's housings as well, which have no latch there. A cable on a pin header takes an XH housing where the XH set has one with that pole count. Otherwise it takes a Dupont housing.

## By subsystem

| Subsystem | Connection | Poles | Made with | Reason |
|---|---|---|---|---|
| Power board | J-IN | 2 | screw terminal | The adapter's full current on 16 AWG, which fits no XH contact. Without Q1, a swapped pair destroys the Teensy and the ICs |
| | J-LIGHT1, J-LIGHT2 | 2 each | screw terminal | The [lighting design](parts/lighting/design.md#supply) requires an 18 AWG pair, which fits no XH contact. With a terminal at both ends of the pair, the buffers still get enough supply voltage, because the lighting driver spreads a rise over three frames |
| | J-SOL, J-SCOOP, J-SERVO, J-MAIN, J-IR, J-DISP | 2 each | XH header | 5 V. The coils' pulse through J-SOL stays under the contact's 3 A |
| Teensy motherboard | the Teensy | 2 × 24 | socket headers | The Teensy stays pluggable |
| | J-MB-PWR, from J-MAIN | 2 | XH header | 5 V |
| | J-MB-SERVO | 1 | pin header | The servo's signal |
| Port expander board | J-PE-TEENSY, both ends | 5 | XH header | The board's lines to the Teensy, with its 3V3 and GND |
| Second port expander board | J-PE2-TEENSY, both ends | 5 | XH header | The board's lines to the Teensy, with its 3V3 and GND |
| IR sensing | J-IR-PWR at the IR board | 2 | XH header | The power board's 5 V for the D24V5F3, which has no reverse-voltage protection. The latch keeps the pair the right way round |
| | the D24V5F3 on the IR board | 4 | socket header | The module stays pluggable. On the bench the Teensy's 3V3 feeds the socket in its place |
| | J-IR-TEENSY at the Teensy motherboard | 8 | pin header | The board's lines to the Teensy, with the Teensy's 3V3 and GND. A plug turned round reverses the isolator's supply. The mark at pin 1 of header and plug guards against that |
| | J-IR-TEENSY at the isolator board | 8 | pin header | The cable ends in one Dupont housing, with each line on the pin of the same number as at the motherboard |
| | the eight sensor headers of one channel, such as J-IR-EXIT and J-IR-SCOOP | 3 each | pin header | 3.3 V, with no Teensy pin behind it. The stock sensors' cables end in Dupont plugs. A new sensor board's cable is soldered at the sensor |
| | J-IR-INLANE-L and J-IR-INLANE-R, both ends | 4 each | pin header, angled at the inlane board | 3.3 V, with no Teensy pin behind it. One cable serves the two inlane sensors of a side |
| | J-IR-TOP, both ends | 6 | pin header, angled at the upper sensors board | 3.3 V, with no Teensy pin behind it. One cable serves the U lane and the three top lanes |
| Solenoids | J-COIL-PWR of the coil board | 2 | XH header | The coils' current |
| | J-COIL-TEENSY of the coil board, both ends | 3 | XH header | The bumpers' three triggers |
| | J-SCOOP-TRIG of the scoop board, both ends | 1 | pin header | The scoop's trigger |
| | J-SCOOP-PWR of the scoop board | 2 | XH header | The scoop's coil current |
| | J-C1 to J-C3 | 2 each | pin header | A coil has no polarity. The stock coils' cables end in Dupont plugs |
| | J-C4 of the scoop board | 2 | screw terminal | The scoop's coil, whose wires end bare |
| | J-SENSE-TEENSY of the sense board, both ends | 5 | XH header | The three senses, the Teensy's 3V3 and GND. At the sense board the latch faces off the board |
| | J-M | 4 | soldered into the sense board's edge pads, eyelets at the foil and the shells | 3.3 V. The series resistors sit between J-M and the Teensy |
| Lighting, each of the two boards | J-LIGHT1-PWR, J-LIGHT2-PWR | 2 | screw terminal | The other end of J-LIGHT1 or J-LIGHT2. The board comes off |
| | data from the Teensy, both ends | 3 | pin header | The board's three chains at 3.3 V. The board's ground comes over J-LIGHT1 or J-LIGHT2 |
| | J-LA to J-LC on lighting board 1, J-LD to J-LF on lighting board 2 | 3 each | pin header | 5 V with a whole chain's current. A plug turned round puts 5 V on the strip's GND. The mark on the 5 V side guards against that |
| | segment to segment | 3 each | soldered | |
| Audio | the DFR0954 on the Teensy motherboard | 2 × 6 | socket headers | DFRobot includes no header |
| | the speaker | 2 | the DFR0954's speaker socket, the stock plug at the speaker | Polarity does not matter |
| Servo | J-SERVO-PWR of the servo board | 2 | XH header | 5 V beside a Teensy pin |
| | J-SERVO-SIG of the servo board | 1 | pin header | The Teensy's signal |
| | servo plug | 3 | pin header | The servo's cable stays whole |
| Magnetic rotary sensor | J-MB-ROTARY at the Teensy motherboard | 4 | XH header | 3.3 V and I²C. The module end keeps its Grove plug |
| Display | J-DISP-PWR, the cable from J-DISP | 2 | XH header | The display board comes off |
| | J-TOUCH, both ends | 3 | XH header | 3V3, SCL and SDA of the Teensy |
| | J-MB-DISP-A to J-MB-DISP-C at the Teensy, J-DISP-1 to J-DISP-3 at the display board | 6, 5 and 3 at the Teensy, 5, 3 and 6 at the display board | XH header | A Teensy housing holds one group of pins, a display housing one row of A3, so the cable joins its ends by signal, as the [display design](parts/display/design.md#cable) gives |
| | the Adafruit 757 on the display board | 2 × 6 | socket headers | The 757 comes with two 6-pin headers |
| | A3 on the display board | 2 × 10 | socket header | A3 stays pluggable |
| | the flat flex cable, A3 to A4 | 20 | the FPC boards' sockets | The display comes off at A3's socket |
| | A4 to the module's 8-bit header | 20 | soldered | No header fits behind the module |
| Break beam | J-IR-BEAM at the carrier board | 3 | angled pin header | The carrier board is a sensor board of the IR board, so its cable is wired like every sensor's. The emitter and the receiver are soldered to the board |
| Controls | toggle switch | 2 | the stock plug's counterpart at the switch, J-PE-SWITCH's housing at the port expander board | J-PE-SWITCH carries E-3 and GND. A switch has no polarity |
| | J-PE2-FLIPPER, at the second port expander board | 4 | pin header | The two flipper buttons' lines into U2's E pins, each with a GND pin beside it |
| Contacts | J-PE-STORE, at the port expander board | 3 | pin header | The two floor foils' lines into the port expander's E pins and the wall foil's GND |
| | J-PE-STANDUP and J-PE-BELLS, at the port expander board | 4 each | pin header | Two contact lines into the port expander's E pins, each with a GND pin beside it |
| | J-PE-SPARE, at the port expander board | 2 | pin header | The free E-8 with a GND pin beside it, for a contact still to come |
| | J-PE2-SPARE, at the second port expander board | 12 | pin header | E-11 to E-16, each with a GND pin beside it. E-11 takes a hit target for tests on the bench, and E-12 to E-16 are free for contacts still to come |

## By pole count

| Poles | Screw terminal | XH header | Pin header or socket header | Counterpart to a stock or module plug |
|---|---|---|---|---|
| 1 | | | 4 (J-MB-SERVO, J-SERVO-SIG, 2 J-SCOOP-TRIG) | |
| 2 | 6 (J-IN, J-LIGHT1, J-LIGHT2, J-C4, J-LIGHT1-PWR, J-LIGHT2-PWR) | 12 (J-SOL, J-SCOOP, J-SERVO, J-MAIN, J-IR and J-DISP on the power board, J-COIL-PWR, J-SCOOP-PWR, J-SERVO-PWR, J-MB-PWR, J-DISP-PWR, J-IR-PWR) | 5 (J-PE-SWITCH, J-PE-SPARE, J-C1 to J-C3) | the toggle switch |
| 3 | | 6 (J-TOUCH, J-MB-TOUCH, 2 J-COIL-TEENSY, J-MB-DISP-C, J-DISP-2) | J-LA to J-LF, the IR board's 8 sensor headers of one channel, J-IR-BEAM at the carrier board, 4 lighting data, J-PE-STORE, the servo plug | |
| 4 | | 1 (J-MB-ROTARY) | 8 (J-IR-INLANE-L and J-IR-INLANE-R at both ends, J-PE-STANDUP, J-PE-BELLS, J-PE2-FLIPPER, the D24V5F3's socket) | the rotary sensor's Grove plug |
| 5 | | 8 (2 J-SENSE-TEENSY, 2 J-PE-TEENSY, 2 J-PE2-TEENSY, J-MB-DISP-B, J-DISP-1) | | |
| 6 | | 2 (J-MB-DISP-A, J-DISP-3) | 2 (J-IR-TOP at both ends) and 4 socket headers, two for the Adafruit 757 and two for the DFR0954 | |
| 8 | | | 2 (J-IR-TEENSY at the motherboard and at the isolator board) | |
| 12 | | | 1 (J-PE2-SPARE, 2 × 6) | |
| 20 | | | 1 socket header, 2 × 10, for A3 | the sockets of A3 and A4 for the flat flex cable |
| 24 | | | 2 socket headers for the Teensy | |

## Wire colors

| Color | Carries | Ends at the Teensy on |
|---|---|---|
| Black | GND | GND |
| Red | 5 V, also behind a diode or a resistor, as VIN behind D1, the emitter behind R2 and GAIN behind R4 | VIN only |
| Yellow | 3.3 V supply, also behind a resistor, as the Teensy's 3V3, the IR board's rail and the foil behind R91 | 3V3 |
| Blue | 3.3 V logic going out from the Teensy, also behind a series resistor or the isolator | an output |
| Green | 3.3 V signals coming in, such as a sense, a contact, an IR channel, MISO or INT | an input. Each one reads 0 V against GND with the supply on before the Teensy is first plugged in |
| White | I²C at 3.3 V, and every line behind a level shifter or a driver, as the lighting data, the servo pulse, the display module's I²C, the coil drains, the LED bus and the speaker | the pins of `Wire` and `Wire2` only |

| Where | Colors |
|---|---|
| A cable that comes with a part or from the stock machine, as the servo's, the speaker's and the coils' | the colors of that cable. Black there can carry a signal |
| The IR board's sensor headers of one channel, the stock sensors' cables and a new sensor board's alike | red 3.3 V, black signal, yellow LED cathode |
| J-IR-INLANE-L, J-IR-INLANE-R and J-IR-TOP | red 3.3 V, black, green and on J-IR-TOP white and blue for the signals in the order of their pins, yellow LED cathode |
| Display board | white on both sides of the Adafruit 757. The touch cable brings a yellow 3.3 V. J-DISP-PWR brings a red 5 V and a black GND |
