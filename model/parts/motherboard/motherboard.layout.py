"""The Teensy motherboard on a 30 x 42 perfboard. The netlist is the main board of schematic.py.

    python tools/perfboard/build.py model/parts/motherboard/motherboard.layout.py

The Teensy lies across the middle with its USB end toward the left edge. Every line of its top row
runs up to a header on the top edge and every line of its bottom row straight down to one on the
bottom edge, the headers of the top edge one free column apart. The scoop board's trigger leaves
the bottom row for a pin in row R, since the bottom edge has no free column below it. Chain A
leaves the bottom row at the Teensy's right end and crosses over in an insulated wire along row Z
to the ambient header. The display's bus takes three housings beside the Teensy pins they serve:
J-MB-DISP-A on the top edge above D0 to D3 and WR, J-MB-DISP-B on the bottom edge below D6, D7, CS
and D/C, and J-MB-DISP-C above the sense board's header. D4 and D5 sit between the coil board's
triggers, so they reach J-MB-DISP-C in two insulated wires, one along row I and one along row K
under the Teensy. The backlight line leaves the bottom row among the chains in an insulated wire
along row S to R1 beside J-MB-DISP-B. The break beam's emitter and receiver sit at the right end
below the Teensy, the emitter on the right edge with VIN from D1 in an insulated wire. The IR
isolator board's header takes lines from both rows and sits in pieces, one piece per row. The lines that have to leave at
an end run under the Teensy between its rows of pins: to the left the bus to the port expander
board and the servo's signal, to the right ground and 3.3 V for the sense board, the receiver and
the display's bus.
"""
from layout import Layout

L = Layout("30x42", title="Teensy motherboard",
           netlist=("model/parts/motherboard/figures.py", "main"))
L.figure("5 V", "lighting:v_rail")
L.figure("3.3V", "teensy-4.1:v_3v3")

L.part("A1", "teensy41", at="J14", rot=0)

# ---- the top row, straight up to the top edge -------------------------------------------
# ground from the Teensy's first ground pin up to the top edge and the display's first housing
L.bare("J15", "A15")
L.tin("A15", "A16")
# the display's first housing from column 16 to 21: GND, D1, D0, D3, D2 and WR, the latch toward
# the board so pin 1 takes the ground on the left; WR steps two columns left along row G past the
# columns SCL and SDA leave free by going down
L.part("J-MB-DISP-A", "jst_xh", ["A16", "A17", "A18", "A19", "A20", "A21"], front=(0, 1),
       title="J-MB-DISP-A", sub="the display")
for c in (17, 18, 19, 20):
    L.bare(f"J{c}", f"A{c}")
L.bare("J23", "G23")
L.bare("G23", "G21")
L.bare("G21", "A21")                     # WR
# the IR isolator board's first housing: CS-B, CS-A, CLOCK, SCK and GND
L.piece("J-IR-TEENSY", "a", "jst_xh", ["A28", "A27", "A26", "A25", "A24"],
        pins=[1, 2, 3, 4, 5], front=(0, -1), title="J-IR-TEENSY",
        sub="the IR isolator board, first housing")
for c in (24, 25, 26, 27):
    L.bare(f"J{c}", f"A{c}")
L.bare("A28", "L28")                     # GND, on down under the Teensy to the right end
# the coil board's XH header one column right of the IR housing: T1, T2 and T3 from the left,
# pin 1 under T3, the latch off the board; T1 steps one column right in row F, T2 one column
# right in row G, and T3 one column left in row E
L.part("J-COIL-TEENSY", "jst_xh", ["A32", "A31", "A30"], front=(0, -1), title="J-COIL-TEENSY",
       sub="the coil board")
L.bare("J29", "F29")
L.bare("F29", "F30")
L.bare("F30", "A30")                     # T1
L.bare("J30", "G30")
L.bare("G30", "G31")
L.bare("G31", "A31")                     # T2
L.bare("J33", "E33")
L.bare("E33", "E32")
L.bare("E32", "A32")                     # T3
# the sense board's XH header one column right of the coil housing: S1, S2, S3, 3V3 and GND from
# the left, pin 1 on the right; the senses step one column right, S3 first, ground comes down
# column 39 to the right end's rail, and 3V3 crosses it in a short insulated wire to column 42
L.part("J-SENSE-TEENSY", "jst_xh", ["A39", "A38", "A37", "A36", "A35"], front=(0, -1),
       title="J-SENSE-TEENSY", sub="the sense board")
for c, r in ((34, "F"), (35, "G"), (36, "H")):
    L.bare(f"J{c}", f"{r}{c}")
    L.bare(f"{r}{c}", f"{r}{c + 1}")
    L.bare(f"{r}{c + 1}", f"A{c + 1}")
L.bare("A39", "I39")
L.tin("A38", "B38")
L.wire("B38", "B41", short=True)
L.tin("B41", "B42")
# the display's third housing below the sense board's header, its ground on column 39 and the
# latch toward the board; D4 comes in a wire along row I, D5 in a wire along row K under the
# Teensy, each up the column of its pin
L.part("J-MB-DISP-C", "jst_xh", ["E39", "E40", "E41"], front=(0, 1), title="J-MB-DISP-C",
       sub="the display")
L.tin("J32", "I32")
L.wire("I32", "F40", via=["I40"])
L.tin("F40", "E40")                      # D4
L.tin("J31", "K31")
L.wire("K31", "F41", via=["K41"])
L.tin("F41", "E41")                      # D5

# ---- the left end: the bus to the port expander board and the rotary sensor ------------
# INT, SDA, SCL and 3V3 leave under the Teensy along rows O, N, M and L and run up side by side
# to the top edge, ground beside them from the Teensy's ground column; the rotary sensor's header
# sits across SDA, SCL, 3V3 and GND on the way
L.bare("J16", "L16")
L.bare("L16", "L5")
L.bare("L5", "A5")                       # 3V3
L.bare("J21", "M21")
L.bare("M21", "M4")
L.bare("M4", "A4")                       # SCL
L.bare("J22", "N22")
L.bare("N22", "N3")
L.bare("N3", "A3")                       # SDA
L.bare("P16", "O16")
L.bare("O16", "O2")
L.bare("O2", "A2")                       # INT
L.bare("E15", "E6")
L.bare("E6", "A6")                       # GND
L.bare("E6", "K6")                       # GND on down to the rotary sensor's header
L.part("J-PE-TEENSY", "jst_xh", ["A6", "A5", "A4", "A3", "A2"], front=(0, -1),
       title="J-PE-TEENSY", sub="the port expander board")
L.part("J-PE2-TEENSY", "jst_xh", ["E6", "E5", "E4", "E3", "E2"], front=(0, -1),
       title="J-PE2-TEENSY", sub="the second port expander board")
L.part("J-MB-ROTARY", "jst_xh", ["K6", "K5", "K4", "K3"], front=(0, -1),
       title="J-MB-ROTARY", sub="the rotary sensor")
L.part("R7", "resistor", ["G1", "G5"])  # INT's pull-up, lying across SDA and SCL to 3V3
L.tin("G1", "G2")
# D2 sits on the Teensy itself, from the VUSB hole onto the head of the Vin pin; the drawing
# shows it there
L.offboard("D2", "soldered onto the Teensy, from its VUSB hole to its VIN pin", key="diode_do41",
           at=["J14", "K15"])
# the servo's signal straight down to its pin
L.bare("P15", "R15")
L.part("J-MB-SERVO", "header_male", ["R15"], title="J-MB-SERVO", sub="the servo board")

# ---- the left end below: power in, VIN, the amplifier ------------------------------------
L.tin("J14", "J13")
L.tin("J13", "J12")
L.wire("J12", "Q12")                     # VIN across the bus
L.part("D1", "diode_do41", ["Q10", "U10"])
L.tin("Q10", "Q11")
L.tin("Q11", "Q12")
L.part("J-MB-PWR", "jst_xh", ["T2", "U2"], front=(-1, 0), title="J-MB-PWR",
       sub="5 V from the power board")
L.tin("T2", "S2")                        # its ground onto the ground run
L.bare("P14", "Z14")                     # ground down from the Teensy's bottom ground pin
L.bare("S14", "S1")                      # ground across to the header
L.bare("U1", "U10")                      # 5 V past the header's pin 1 straight to D1
L.bare("U1", "AC1")                      # 5 V down to the amplifier
L.bare("AC1", "AC3")
L.tin("AC3", "AC4")                      # the second VCC, clear of the I2S row
L.part("A2", "dfr0954", at="Y10", rot=90)
L.part("R4", "resistor", ["AC3", "Y3"])  # beside the module, from its second VCC to GAIN
L.tin("Y3", "Y4")
L.bare("Z14", "Z10")
L.bare("P18", "AA18")
L.bare("AA18", "AA10")
L.bare("P19", "AB19")
L.bare("AB19", "AB10")
L.tin("P17", "Q17")
L.wire("Q17", "AC11", via=["AC17"])       # DIN across LRC and BCLK
L.tin("AC11", "AC10")

# ---- the right end: ground and 3.3 V from under the Teensy ------------------------------
L.bare("L28", "L39")
L.bare("I39", "AD39")                    # ground down the right end
L.bare("N28", "AA28")                    # 3V3 from the Teensy's second 3V3 pin, up and down
L.bare("N28", "N35")
L.tin("N35", "N36")
L.wire("N36", "N41")
L.tin("N41", "N42")
L.bare("B42", "R42")                     # 3V3 down the right end

# ---- the bottom row, straight down to the bottom edge -----------------------------------
L.part("J-MB-AMBIENT", "header_male", ["AD20", "AD21", "AD22"], title="J-MB-AMBIENT",
       sub="chains A to C")
L.part("J-MB-PLAYFIELD", "header_male", ["AD23", "AD24", "AD25"], title="J-MB-PLAYFIELD",
       sub="chains D to F")
for c in range(21, 26):
    L.bare(f"P{c}", f"AD{c}")
# chain A leaves the bottom row at the Teensy's right end in an insulated wire down column 37,
# left along row Z and down column 20 to the ambient header
L.tin("P37", "Q37")
L.wire("Q37", "AC20", via=["Z37", "Z20"])
L.tin("AC20", "AD20")
# the IR isolator board's second housing: MOSI, MISO and 3V3, one row in from the edge
L.piece("J-IR-TEENSY", "b", "jst_xh", ["X28", "X27", "X26"], pins=[8, 7, 6],
        front=(0, 1), title="J-IR-TEENSY", sub="second housing")
L.bare("P26", "X26")
L.bare("P27", "X27")
# the touch controller's header one column left of the display's second housing: 3V3, SCL and
# SDA each step one column left below the IR housing, 3V3 first
L.part("J-MB-TOUCH", "jst_xh", ["AD29", "AD28", "AD27"], front=(0, -1),
       title="J-MB-TOUCH", sub="the touch controller")
L.bare("AA28", "AA27")
L.bare("AA27", "AD27")                   # 3V3
L.bare("P29", "AB29")
L.bare("AB29", "AB28")
L.bare("AB28", "AD28")                   # SCL
L.bare("P30", "AC30")
L.bare("AC30", "AC29")
L.bare("AC29", "AD29")                   # SDA
# the display's second housing straight below D6, D7, CS and D/C, then the backlight line on
# pin 1, the latch toward the board so pin 1 sits on the right
L.part("J-MB-DISP-B", "jst_xh", ["AD35", "AD34", "AD33", "AD32", "AD31"],
       front=(0, -1), title="J-MB-DISP-B", sub="the display")
for c in (31, 32, 33, 34):
    L.bare(f"P{c}", f"AD{c}")
# the backlight line from the bottom row in an insulated wire along row S to R1, which lies down
# column 35 to the housing; R8 lies along row AB from there to the ground column
L.tin("P20", "Q20")
L.wire("Q20", "S35", via=["S20"])
L.tin("S35", "T35")
L.part("R1", "resistor", ["T35", "X35"])
L.bare("X35", "AD35")
L.part("R8", "resistor", ["AB39", "AB35"])
# the scoop board's T4 straight down from the bottom row to its pin in row R
L.part("J-SCOOP-TRIG", "header_male", ["R35"], title="J-SCOOP-TRIG", sub="the scoop board")
L.bare("P35", "R35")
# the break beam's receiver right of chain A's wire, its line along row T across the wire and its
# ground on column 39; R3 lies along row R from the line to the 3V3 column
L.part("J-MB-RECEIVER", "jst_xh", ["T39", "T38"], front=(0, -1), title="J-MB-RECEIVER",
       sub="the receiver")
L.bare("P36", "T36")
L.bare("T36", "T38")
L.part("R3", "resistor", ["R36", "R42"])
# the break beam's emitter on the right edge below the 3V3 column, its ground from the ground
# column along row U; VIN comes from D1's cathode in an insulated wire along row Y and down
# column 41 to R2, which lies up column 42 to the feed
L.part("J-MB-EMITTER", "jst_xh", ["U42", "V42"], front=(-1, 0), title="J-MB-EMITTER",
       sub="the break beam's emitter")
L.bare("U39", "U42")
L.part("R2", "resistor", ["AB42", "X42"])
L.bare("V42", "X42")
L.tin("Q12", "R12")
L.wire("R12", "AB41", via=["Y12", "Y41"])
L.tin("AB41", "AB42")
LAYOUT = L
