"""The display board for an FPC board A3 with its header soldered to the other face, on an 18 x 24
perfboard. The netlist is the display board of schematic.py.

    python tools/perfboard/build.py model/parts/display/display-board-mirrored.layout.py

The flat flex cable from the display ends in the socket of the FPC board A3, which stands on a 2 x
10 socket header at the board's right end, its socket at the top and its pin 1 at the right. The
data sit at the right end of A3's header, the control lines and the supply at the left end. The odd
pins sit on A3's inner row, and their lines step up under A3 in bare wire and turn off before its
socket, so the top edge above A3 stays clear for the flat flex cable. Ground and the odd data lines
turn right to J-DISP-1 on the right edge. Pin 19's ground, CS and WR turn left to J-DISP-2 on the
top edge beside A3, CS in an insulated wire over WR's line. Pin 19's ground runs on along row C and
down column 4 to the level converter A2 and the supply header on the bottom edge. An insulated wire
along row B joins pin 9's ground to it. The even data lines run straight down to J-DISP-3 on the
bottom edge, and D/C comes round along row Q to the same housing. Pin 20's 5 V runs down column 11
and along row Q to the supply header. Insulated wires join RD to 5 V across D/C's line, carry 5 V up
column 6 to the converter's HV, and take SCL and SDA to the converter's channels 1 and 2. A2 passes
the touch lines up to the XH header on the left edge above it.

The backlight's switch Q1 stands below A3 between Lite and the data lines. The backlight line comes
up from J-DISP-3 to its base, Lite comes straight down from A3's pin 14 to its collector, and its
emitter takes ground in an insulated wire along row P to the converter's ground pin.

Pins 12 and 13 of A3 carry IRQ and RST from the module and stay unconnected on this board.
"""
from layout import Layout

L = Layout("18x24", title="Display board",
           netlist=("model/parts/display/figures.py", "display"))
L.figure("5 V", "lighting:v_rail")
L.offboard("A1", "the display module, on the flat flex cable and A4")
L.offboard("A4", "the FPC board at the module, the cable's other end")

# A3's odd pins on row K, its even pins on row L, pins 1 and 2 in column 21
L.part("A3", "quarkzman_fpc20_mirrored", at="K21", rot=0)
L.part("A2", "adafruit757", at="O3", rot=270)
L.part("J-TOUCH", "jst_xh", ["G1", "F1", "E1"], front=(1, 0), title="J-TOUCH",
       sub="to the Teensy")
L.part("J-DISP-1", "jst_xh", ["F24", "G24", "H24", "I24", "J24"], front=(-1, 0),
       title="J-DISP-1", sub="to the Teensy")
L.part("J-DISP-2", "jst_xh", ["A7", "A8", "A9"], front=(0, 1), title="J-DISP-2",
       sub="to the Teensy")
L.part("J-DISP-3", "jst_xh", ["R16", "R17", "R18", "R19", "R20", "R21"], front=(0, 1),
       title="J-DISP-3", sub="to the Teensy")
L.part("J-DISP-PWR", "jst_xh", ["R5", "R6"], front=(0, 1), title="J-DISP-PWR",
       sub="5 V and GND from the power board")

# the odd pins' lines step up under A3 and turn off before its socket, which the flat flex cable
# enters from the top edge: ground and the odd data lines right to J-DISP-1, pin 19's ground, CS
# and WR left and up to J-DISP-2
for c, row in ((17, "F"), (18, "G"), (19, "H"), (20, "I"), (21, "J")):
    L.bare(f"K{c}", f"{row}{c}")
    L.bare(f"{row}{c}", f"{row}24")
for c, row, to in ((12, "I", 7), (14, "G", 8)):
    L.bare(f"K{c}", f"{row}{c}")
    L.bare(f"{row}{c}", f"{row}{to}")
    L.bare(f"{row}{to}", f"A{to}")
# CS in a wire over WR's line to pin 3 of J-DISP-2
L.bare("K13", "H13")
L.tin("H13", "H12")
L.wire("H12", "A10", via=["H10"])
L.tin("A10", "A9")
# pin 19's ground along row C and down column 4 to the supply header, the converter's two
# grounds tapped on the way; pin 9's ground joined in a wire along row B
L.bare("C7", "C4")
L.bare("C4", "R4")
L.bare("R4", "R5")
L.bare("O4", "O6")
L.tin("O6", "O7")
L.tin("O3", "O4")
L.tin("F17", "E17")
L.wire("E17", "B6", via=["B17"])
L.tin("B6", "C6")
# the even data lines straight down to J-DISP-3; D/C down column 13 and along row Q
for c in (18, 19, 20, 21):
    L.bare(f"L{c}", f"R{c}")
L.bare("L13", "Q13")
L.bare("Q13", "Q16")
L.bare("Q16", "R16")
# pin 20's 5 V down column 11 and along row Q to the supply header; RD in a short wire across
# D/C's line; 5 V in a wire up column 6 to the converter's HV
L.tin("L12", "L11")
L.bare("L11", "Q11")
L.bare("Q11", "Q6")
L.bare("Q6", "R6")
L.bare("L14", "M14")
L.tin("M14", "N14")
L.wire("N14", "N12", short=True)
L.tin("N12", "N11")
L.tin("Q6", "P6")
L.wire("P6", "J6")
L.tin("J6", "J7")
# the converter's 5 V side: SCL in a wire along row J to channel 1, SDA along row M to channel 2
L.tin("K16", "J16")
L.wire("J16", "K8", via=["J9", "K9"])
L.tin("K8", "K7")
L.tin("L17", "M17")
L.wire("M17", "L8", via=["M8"])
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

# the backlight's switch: Q1 standing in column 16, Lite down column 15 to its collector, its base
# from J-DISP-3 up column 17, its emitter's ground in a wire along row P to the converter's ground
L.part("Q1", "to92_bc550c", ["N16", "O16", "P16"], flat=-1)
L.bare("L15", "N15")
L.tin("N15", "N16")
L.bare("R17", "O17")
L.tin("O17", "O16")
L.tin("P16", "P15")
L.wire("P15", "P7")
L.tin("P7", "O7")

LAYOUT = L
VARIANT = ("Display board", ["A3 mirrored"])
