"""The playfield board on a 14 x 20 perfboard. The netlist is the playfield board of schematic.py.

    python tools/perfboard/build.py model/parts/lighting/playfield-board.layout.py

U1 stands upright in the upper half, the input resistors beside its inputs, the chains coming down
from the Teensy header at the top edge. Power enters on the screw terminal at the right edge, 5 V
on its upper pin. 5 V runs along row K, ground along the bottom edge in row N, and the three chain
headers stand in row M between them, each the same way round: 5 V, data, ground. A header's 5 V pin
is wired up onto row K, its ground pin tinned down onto row N, and its data pin meets the output
resistor, which lies across row K from row H. C2 stands across from row K to row M between the
second and the third header. The terminal's ground reaches the bottom edge in tin down column 20.
U1's ground runs down the socket's middle onto a short ground rail along row I, which reaches the
bottom edge along the left edge. The terminal's 5 V crosses onto column 18, which carries it down
to row K and up to row B, along which it reaches U1's supply pin.
"""
from layout import Layout

L = Layout("14x20", title="Playfield board", netlist=("model/parts/lighting/figures.py", "playfield"))
L.figure("5 V", "v_rail")

L.part("J-PLAYFIELD-TEENSY", "header_male", ["A5", "A6", "A7"], title="J-PLAYFIELD-TEENSY",
       sub="to the Teensy")
L.part("J-PLAYFIELD-PWR", "terminal_5mm", ["I20", "K20"], entry=(1, 0), title="J-PLAYFIELD-PWR",
       sub="5 V and GND from the power board")
L.part("U1", "cd74hct125e", pin1="B11", along=(0, 1))
L.part("C1", "ceramic_k15", ["B16", "C16"])
L.part("C2", "electrolytic_zlh_8x20", ["K13", "M13"])
L.part("R1", "resistor", ["C5", "C10"])
L.part("R2", "resistor", ["F6", "F10"])
L.part("R3", "resistor", ["G19", "G15"])
L.part("R4", "resistor", ["H4", "L4"])
L.part("R5", "resistor", ["H9", "L9"])
L.part("R6", "resistor", ["H17", "L17"])
L.part("J-LD", "header_male", ["M3", "M4", "M5"], title="J-LD", sub="chain D")
L.part("J-LE", "header_male", ["M8", "M9", "M10"], title="J-LE", sub="chain E")
L.part("J-LF", "header_male", ["M16", "M17", "M18"], title="J-LF", sub="chain F")

# 5 V from the terminal's upper pin across onto column 18, which carries it down to row K and up to
# row B; 5 V along row K. The terminal's ground down column 20 to the bottom edge, along it to the
# left edge and up to the short ground rail of row I
L.tin("I20", "I19")
L.tin("I19", "I18")
L.bare("K18", "K3")
L.tin("K20", "L20")
L.tin("L20", "M20")
L.tin("M20", "M19")
L.tin("M19", "N19")
L.bare("N19", "N1")
L.bare("N1", "I1")
L.bare("I1", "I12")
# the headers: 5 V wired up onto row K, ground tinned down onto row N, data from the output
# resistor above
for v, d, g in ((3, 4, 5), (8, 9, 10), (16, 17, 18)):
    L.bare(f"M{v}", f"K{v}")
    L.tin(f"M{g}", f"N{g}")
    L.tin(f"L{d}", f"M{d}")
L.tin("M13", "N13")                       # C2's minus
# ground of U1 on one rail under its socket: column 12 straight down onto the ground rail, pins
# 1, 4 and 7 tinned onto it from the left, pins 13 and 10 across to it along rows C and F
L.bare("B12", "I12")
L.tin("B11", "B12")
L.tin("E11", "E12")
L.tin("H11", "H12")
L.bare("C14", "C12")
L.tin("C14", "D14")
L.bare("F14", "F12")
L.bare("C14", "C16")                      # C1's ground
# 5 V of U1 and C1, up column 18 from row K and along row B
L.bare("K18", "B18")
L.bare("B18", "B14")
# the chains from the header to the input resistors, and on into the buffer
L.bare("C5", "A5")
L.bare("F6", "A6")
L.bare("A7", "A19")
L.bare("A19", "G19")
L.tin("C11", "C10")
L.tin("F11", "F10")
L.tin("G14", "G15")
# the outputs to the output resistors: 1Y under R2 and along row G, 2Y two steps left, 3Y right
L.bare("D11", "D8")
L.bare("D8", "G8")
L.bare("G8", "G4")
L.tin("G4", "H4")
L.tin("G11", "G10")
L.tin("G10", "G9")
L.tin("G9", "H9")
L.bare("H14", "H17")

L.limit("C1.1", "U1.14", 10, fig="place_bypass")
for r, pin in (("R1", "2"), ("R2", "5"), ("R3", "9")):
    L.limit(f"{r}.2", f"U1.{pin}", 10, fig="place_in")
L.limit("C2.+", "J-PLAYFIELD-PWR.1", 20, fig="place_bulk")
LAYOUT = L
