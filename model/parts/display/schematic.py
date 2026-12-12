"""The display board, the module and the cables between them and the Teensy, pin by pin.
figures.py loads this file, and the checks of docs/parts/display/ read it from there.

A1 is the Adafruit 2090, its pins those of the 8-bit header JP1, pins 1 to 20, then those of the
SPI header JP2, pins 1 to 20. Pins of one name are one line on the module, and the netlist keeps
them apart, since the module and not the wiring joins them. A2 is the Adafruit 757: SCL passes
its channel 1, SDA its channel 2. A3 is the FPC board on the display board, A4 the one at the
module. The flat flex cable joins pin n of A3 to pin n of A4, and a wire joins pin n of A4 to pin
21 - n of the module's 8-bit header, so each net names A3, A4 and the module's pin together. Pins
13 to 20 swap within their pairs, 13 with 14 and on to 19 with 20, because those pairs' wires run
down to the header and would otherwise cross.

Connector pin orders: J-DISP-PWR carries GND on pin 1 and 5 V on pin 2. J-TOUCH carries the
Teensy's SDA, SCL and 3V3 on pins 1 to 3, as J-MB-TOUCH does. The bus's housings follow the rows
of A3: J-DISP-1 carries GND, D1, D3, D5 and D7 on pins 1 to 5, J-DISP-2 GND, CS and WR on pins 1
to 3, and J-DISP-3 D/C, the backlight line, D0, D2, D4 and D6 on pins 1 to 6. The cable
from the motherboard's J-MB-DISP-A to J-MB-DISP-C sorts its wires over to them by signal.
"""
from figcheck import TEENSY_RAIL, Schematic

# Adafruit's EAGLE schematic of the 2090, rev D, gives the module no pin table; every bus line
# from the 8-bit header enters a 74LVC245 input, and the other pins' roles do not reach a Teensy
# net
MODULE_PINS = (
    # JP1, the 8-bit header
    ("GND", "gnd"), ("Vin", "supply"), ("CS", "in"), ("C/D", "in"), ("WR", "in"), ("RD", "in"),
    ("RST", "in"), ("Lite", "in"), ("IRQ", "other"), ("SCL", "other"), ("SDA", "other"),
    ("GND", "gnd"), *((f"D{i}", "in") for i in range(8)),
    # JP2, the SPI header
    ("GND", "gnd"), ("Vin", "supply"), ("3Vo", "supply"), ("CLK", "in"), ("MISO", "other"),
    ("MOSI", "in"), ("CS", "in"), ("D/C", "in"), ("RST", "in"), ("Lite", "in"), ("GND", "gnd"),
    ("IRQ", "other"), ("SDA", "other"), ("SCL", "other"), ("IM3", "other"), ("IM2", "other"),
    ("IM1", "other"), ("IM0", "other"), ("CCS", "in"), ("CD", "other"))


SCHEMATIC = Schematic()

DISPLAY = SCHEMATIC.board("display", "Display")
DISPLAY.part("A1", "adafruit2090", type="Adafruit 2090", pins=tuple(n for n, _ in MODULE_PINS),
             roles=tuple(r for _, r in MODULE_PINS))
DISPLAY.part("A2", "adafruit757", type="Adafruit 757")
DISPLAY.part("A3", "quarkzman_fpc20", type="QUARKZMAN FPC board")
DISPLAY.part("A4", "quarkzman_fpc20", type="QUARKZMAN FPC board")
DISPLAY.part("J-DISP-PWR", "jst_xh", pins=2)
DISPLAY.part("J-TOUCH", "jst_xh", pins=3)
DISPLAY.part("J-DISP-1", "jst_xh", pins=5)
DISPLAY.part("J-DISP-2", "jst_xh", pins=3)
DISPLAY.part("J-DISP-3", "jst_xh", pins=6)
DISPLAY.part("Q1", "to92_bc550c", type="BC550C")

# the bus: from the Teensy over J-DISP-1 to J-DISP-3, the flat flex cable and A4 to the 8-bit
# header; the FPC boards' pin n is the header's pin 21 - n, since A4 lies beside the header with
# its pin 1 level with the header's pin 20
BUS = (("D0", "3.3", 8), ("D1", "1.2", 7), ("D2", "3.4", 6), ("D3", "1.3", 5), ("D4", "3.5", 4),
       ("D5", "1.4", 3), ("D6", "3.6", 2), ("D7", "1.5", 1))
for sig, bus, fpc in BUS:
    DISPLAY.net(sig, f"J-DISP-{bus}", f"A3.{fpc}", f"A4.{fpc}", f"A1.{sig}", color="blue",
                label=sig, teensy=f"{sig} to the display")
DISPLAY.net("WR", "J-DISP-2.3", "A3.15", "A4.15", "A1.WR", color="blue", label="WR",
            teensy="WR to the display")
DISPLAY.net("D/C", "J-DISP-3.1", "A3.18", "A4.18", "A1.C/D", color="blue", label="D/C",
            teensy="D/C to the display")
DISPLAY.net("CS", "J-DISP-2.2", "A3.17", "A4.17", "A1.CS", color="blue", label="CS",
            teensy="CS to the display controller")

# the touch bus through the converter
DISPLAY.net("SCL", "J-TOUCH.2", "A2.A1", color="white", label="SCL",
            teensy="SCL to the touch controller")
DISPLAY.net("SDA", "J-TOUCH.1", "A2.A2", color="white", label="SDA",
            teensy="SDA to the touch controller")
DISPLAY.net("3V3", "J-TOUCH.3", "A2.LV", color="yellow", label="3V3", rail=TEENSY_RAIL)
DISPLAY.net("SCL-MOD", "A2.B1", "A3.11", "A4.11", "A1.SCL", color="white", label="SCL")
DISPLAY.net("SDA-MOD", "A2.B2", "A3.10", "A4.10", "A1.SDA", color="white", label="SDA")

# the supply: 5 V on Vin's line and on RD's, which the display board joins; ground on the
# header's pins 1 and 12
DISPLAY.net("5V", "J-DISP-PWR.2", "A2.HV", "A3.20", "A4.20", "A1.Vin", "A3.16", "A4.16", "A1.RD",
            color="red", label="5 V", rail="5V")
DISPLAY.net("GND", "J-DISP-PWR.1", "J-DISP-1.1", "J-DISP-2.1", "A2.GND", "A2.GND#2",
            "A3.19", "A3.9", "A4.19", "A4.9", "A1.GND", "A1.GND#2", "Q1.E",
            color="black", label="GND", rail="gnd")

# the SPI header's ties: CCS to 3.3Vout, MOSI to GND at pin 1
DISPLAY.net("3VO", "A1.3Vo", "A1.CCS", color="yellow", label="3Vo", rail="module 3.3Vout")
DISPLAY.net("MOSI-GND", "A1.MOSI", "A1.GND#3", color="black", label="GND", rail="gnd")

# the backlight: Q1 pulls Lite to GND while the Teensy's pin drives its base high through R1 on
# the motherboard, where R8 holds the line at GND while the pin floats
DISPLAY.net("BASE", "J-DISP-3.2", "Q1.B", color="blue", label="backlight", teensy="Backlight")
DISPLAY.net("LITE", "Q1.C", "A3.14", "A4.14", "A1.Lite", color="white", label="Lite")

# RST and the touch controller's IRQ reach the display board over the cable and end there
DISPLAY.net("RST", "A3.13", "A4.13", "A1.RST", color="white", label="RST")
DISPLAY.net("IRQ", "A3.12", "A4.12", "A1.IRQ", color="white", label="IRQ")
DISPLAY.unconnected("A1.IM0", "A1.IM1", "A1.IM2", "A1.IM3", "A1.MISO", "A1.CD",
                    why="the module's jumpers set the 8-bit mode, and the card's MISO and its "
                        "card detect stay unconnected")
DISPLAY.unconnected("A1.CLK", "A1.D/C", "A1.CS#2",
                    why="the SPI header's lines of C/D, WR and CS, which the 8-bit header carries")
DISPLAY.unconnected("A1.Vin#2", "A1.GND#4", "A1.RST#2", "A1.Lite#2", "A1.IRQ#2", "A1.SDA#2",
                    "A1.SCL#2", why="the same lines as the 8-bit header's pins of that name")
DISPLAY.unconnected("A2.A3", "A2.A4", "A2.B3", "A2.B4",
                    why="channels 3 and 4 of the converter stay unused")
