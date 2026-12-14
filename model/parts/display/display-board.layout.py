"""The display board on an 18 x 24 perfboard. The netlist is the display board of schematic.py.

    python tools/perfboard/build.py model/parts/display/display-board.layout.py

The flat flex cable from the display ends in the socket of the FPC board A3, which stands on a 2 x
10 socket header at the board's right end, its socket at the top. With the type B cable, A3's header
is soldered to the face that puts pin 1 at the left. The data sit at the left end of A3's header,
the control lines and the supply at the right end. The odd pins sit on A3's inner row, and their
lines step up under A3 in bare wire. Ground and the odd data lines turn left to J-DISP-1 in column
8, and ground runs on past it to the level converter A2 and on along row C to J-DISP-2 on the left
edge. CS and WR run up and along the top two rows to J-DISP-2, which keeps the top edge above A3's
socket clear for the flat flex cable. The even data lines run straight down to J-DISP-3 on the
bottom edge, and D/C comes round along row Q to the same housing. Pin 20's 5 V runs up column 23 to
the supply header on the right edge, and pin 19's ground along row E beside it. Insulated wires join
RD to 5 V across D/C's line, carry 5 V along row I to the converter's HV, join the two grounds along
row D, and take SCL and SDA to the converter's channels 1 and 2. A2 passes the touch lines up to the
XH header on the left edge above it.

The backlight's switch Q1 stands below A3 between the data lines and D/C. The backlight line
comes up from J-DISP-3 to its base, Lite comes straight down from A3's pin 14 to its collector,
and its emitter takes ground in an insulated wire along row N to the converter's ground pin.

Pins 12 and 13 of A3 carry IRQ and RST from the module and stay unconnected on this board.
"""
from layout import Layout

L = Layout("18x24", title="Display board",
           netlist=("model/parts/display/figures.py", "display"))
L.figure("5 V", "lighting:v_rail")
L.offboard("A1", "the display module, on the flat flex cable and A4")
L.offboard("A4", "the FPC board at the module, the cable's other end")

# A3's odd pins on row K, its even pins on row L, pins 1 and 2 in column 12
L.part("A3", "quarkzman_fpc20", at="K12", rot=0)
L.part("A2", "adafruit757", at="O3", rot=270)
L.part("J-TOUCH", "jst_xh", ["G1", "F1", "E1"], front=(1, 0), title="J-TOUCH",
       sub="to the Teensy")
L.part("J-DISP-1", "jst_xh", ["C8", "D8", "E8", "F8", "G8"], front=(-1, 0), title="J-DISP-1",
       sub="to the Teensy")
L.part("J-DISP-2", "jst_xh", ["C1", "B1", "A1"], front=(1, 0), title="J-DISP-2",
       sub="to the Teensy")
L.part("J-DISP-3", "jst_xh", ["R17", "R16", "R15", "R14", "R13", "R12"], front=(0, -1),
       title="J-DISP-3", sub="to the Teensy")
L.part("J-DISP-PWR", "jst_xh", ["E24", "F24"], front=(-1, 0), title="J-DISP-PWR",
       sub="5 V and GND from the power board")

# the odd pins' lines step up under A3: ground and D1, D3, D5 and D7 turn left to J-DISP-1, ground
# on along row C past its housing pin and down column 4 to the converter's HV side
for c, r in {16: "C", 15: "D", 14: "E", 13: "F", 12: "G"}.items():
    L.bare(f"K{c}", f"{r}{c}")
    L.bare(f"{r}{c}", f"{r}{8 if c != 16 else 4}")
L.bare("C4", "O4")
L.bare("O4", "O6")
L.tin("O3", "O4")
L.tin("O6", "O7")
# CS and WR up under A3 and along the top two rows to J-DISP-2 on the left edge, its ground from
# the end of row C; pin 19's ground up column 21 and along row E to the supply header
L.bare("K20", "A20")
L.bare("A20", "A1")
L.bare("K19", "B19")
L.bare("B19", "B1")
L.bare("C4", "C1")
L.bare("K21", "E21")
L.bare("E21", "E24")
# the two grounds joined in a wire along row D
L.tin("D22", "E22")
L.wire("D22", "D17")
L.tin("D17", "D16")
# the even pins' lines straight down to J-DISP-3; D/C down column 20 and along row Q
for c in (12, 13, 14, 15):
    L.bare(f"L{c}", f"R{c}")
L.bare("L20", "Q20")
L.bare("Q20", "Q17")
L.tin("Q17", "R17")
# pin 20's 5 V out along row L and up column 23 to the supply header; RD in a short wire across
# D/C's line; 5 V in a wire along row I to the converter's HV
L.tin("L21", "L22")
L.tin("L22", "L23")
L.bare("L23", "F23")
L.tin("F23", "F24")
L.tin("L19", "M19")
L.wire("M19", "M21", short=True)
L.tin("M21", "L21")
L.tin("H22", "H23")
L.wire("H22", "I7", via=["I22"])
L.tin("I7", "J7")
# the converter's 5 V side: SCL in a wire to channel 1, SDA in a wire to channel 2
L.tin("K17", "J17")
L.wire("J17", "K8", via=["J9", "K9"])
L.tin("K8", "K7")
L.tin("L16", "M16")
L.wire("M16", "L8", via=["M8"])
L.tin("L8", "L7")

# the touch bus's 3.3 V side up to J-TOUCH at the left edge above A2, clear of the module so the
# plug goes in from above: 3V3 up column 3, SCL up column 2, SDA up column 1
L.bare("J3", "E3")
L.bare("E3", "E1")
L.tin("K3", "K2")
L.bare("K2", "F2")
L.tin("F2", "F1")
L.tin("L3", "L2")
L.tin("L2", "L1")
L.bare("L1", "G1")

# the backlight's switch: Q1 standing in row O, its base from J-DISP-3 up column 16, Lite straight
# down from A3's pin 14, its emitter's ground in a wire along row N to the converter's ground
L.part("Q1", "to92_bc550c", ["O18", "O17", "O16"], flat=-1)
L.bare("R16", "P16")
L.bare("P16", "P17")
L.tin("P17", "O17")
L.bare("L18", "O18")
L.tin("O16", "N16")
L.wire("N16", "P7", via=["N9", "P9"])
L.tin("P7", "O7")

LAYOUT = L
VARIANT = ("Display board", ["A3 as drawn"])
