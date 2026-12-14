"""The port expander board on a 14 x 20 perfboard cut after column 14, built standing on its short
edge. The netlist is the expander board of the motherboard's schematic.py.

    python tools/perfboard/build.py model/parts/port-expander/expander-board.layout.py

U1 stands across the board, its bus pins toward J-PE-TEENSY on the left short edge and its eight
inputs toward the contacts' headers beside it. 3V3 runs along row C to VDD with C1 beside it, and
down under the socket to RESET. SCL and SDA step down to the header, and the two pull-ups lie from
row C down to them. The header's ground runs up the left edge into one ground rail along the top
edge, the cut edge and the bottom edge. C1 stands across from row C to the rail. The address pins
and VSS share column 8, which runs down into the rail. INT leaves under the socket and reaches the
header in an insulated wire. Its pull-up lies beside the wire's end, up column 3 to 3V3. Each
contact's input steps one hole right from its pin into its header in column 13, and each header's
ground pin sits on the rail in column 14. The bells and the stand-up targets take a 2 x 2 header
each, the toggle switch and the free E-8 a 1 x 2 each, and the ball store's header stands along
column 13 with its ground pin tinned to the rail.
"""
from layout import Layout

L = Layout("14x20", title="Port expander board", cut=(1, 14),
           netlist=("model/parts/motherboard/figures.py", "expander"))

L.part("U1", "mcp23008_p", pin1="D9", along=(0, 1))

# J-PE-TEENSY, an XH header, on the left short edge: GND, 3V3, SCL, SDA and INT from the top
L.part("J-PE-TEENSY", "jst_xh", ["E1", "F1", "G1", "H1", "I1"], front=(-1, 0),
       title="J-PE-TEENSY", sub="the Teensy motherboard")
# its ground up the left edge into the rail along the top edge
L.bare("E1", "A1")

# 3V3 up to row C, along it to VDD, and down under the socket to RESET
L.bare("F1", "F3")
L.bare("F3", "C3")
L.bare("C3", "C12")
L.tin("C12", "D12")
L.bare("C10", "I10")
L.tin("I10", "I9")
L.part("C1", "ceramic_k15", ["C10", "A10"])

# SCL and SDA step down to the header, the pull-ups lie from row C down to them
L.bare("D9", "D6")
L.bare("D6", "G6")
L.bare("G6", "G1")
L.bare("E9", "E7")
L.bare("E7", "H7")
L.bare("H7", "H1")
L.part("R6", "resistor", ["G4", "C4"])
L.part("R5", "resistor", ["H6", "C6"])

# ground: the address pins, VSS and the header on column 8, down into the rail around the
# contacts' headers
L.bare("F9", "H9")
L.tin("F9", "F8")
L.bare("F8", "N8")
L.tin("L9", "L8")
L.bare("N8", "N14")
L.bare("N14", "A14")
L.bare("A14", "A1")

# INT under the socket and across the ground column in a wire, up to the header, and R7 from
# beside the wire's end up column 3 to 3V3, across SDA and SCL
L.tin("K9", "K10")
L.wire("K10", "J2", via=["M10", "M2"])
L.tin("J2", "I2")
L.tin("I2", "I1")
L.tin("J2", "J3")
L.part("R7", "resistor", ["J3", "F3"])

# every input one step right from its pin into its header, the headers' ground pins on the rail
# in column 14
for row in "EFGHIJKL":
    L.tin(f"{row}12", f"{row}13")
L.piece("J-PE-BELLS", "a", "header_male", ["G13", "G14"], pins=[1, 2],
        title="J-PE-BELLS", sub="the bells")
L.piece("J-PE-BELLS", "b", "header_male", ["F13", "F14"], pins=[3, 4])
L.piece("J-PE-STANDUP", "a", "header_male", ["I13", "I14"], pins=[1, 2],
        title="J-PE-STANDUP", sub="the stand-up targets")
L.piece("J-PE-STANDUP", "b", "header_male", ["H13", "H14"], pins=[3, 4])
L.part("J-PE-SWITCH", "header_male", ["J13", "J14"], title="J-PE-SWITCH", sub="the toggle switch")
L.part("J-PE-SPARE", "header_male", ["E13", "E14"], plate=False)
L.note("J-PE-SPARE stands beside J-PE-BELLS and carries the free E-8 on pin 1 and GND on pin 2.")
L.piece("J-PE-STORE", "a", "header_male", ["M13", "L13", "K13"],
        pins=[1, 2, 3], title="J-PE-STORE", sub="the ball store")
L.tin("M13", "M14")
LAYOUT = L
