"""The port expander board on a 14 x 20 perfboard, built standing on its short edge. The netlist
is the expander board of the motherboard's schematic.py.

    python tools/perfboard/build.py model/parts/port-expander/expander-board.layout.py

U1 stands across the board, its bus pins toward J-PE-TEENSY on the left short edge and its eight
inputs toward the contacts' headers, one column in from the right short edge. 3V3 runs along row C
to VDD with C1 beside it, and down under the socket to RESET. SCL and SDA step down to the header,
and the two pull-ups lie from row C down to them. The header's ground runs up the left edge into
one ground rail along the top edge, the right short edge and the bottom edge. C1 stands across from
row C to the rail. The address pins and VSS share column 8, which runs down into the rail, and each
contact header's ground pin sits on it. INT leaves under the socket and reaches the header in an
insulated wire. The bells' header stands one row in from the top edge, with its pins in the
stand-up targets' order and GND on the left, so the rail along the top edge passes above it and
each of its GND pins takes the rail in one step. The other contact headers stand in the column next
to the right short edge, a free hole between two of them, and each GND pin takes its ground from
the rail beside it. From the top they hold the stand-up targets, the toggle switch and the ball
store. The switch's input runs straight along its row, the others step to their pins, the outer
rows stepping first. E-8 stays free.
"""
from layout import Layout

L = Layout("14x20", title="Port expander board",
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
L.bare("N8", "N20")
L.bare("N20", "A20")
L.bare("A20", "A1")
L.tin("A12", "B12")
L.tin("A14", "B14")

# INT under the socket and across the ground column in a wire
L.tin("K9", "K10")
L.wire("K10", "I2", via=["M10", "M2"])
L.tin("I2", "I1")

# the inputs right along their rows to their headers, the outer rows stepping first; the bells'
# inputs rise in columns 13 and 15 on either side of their header's middle GND pin
for row, to, col in (("F", "B", 13), ("G", "B", 15)):
    L.bare(f"{row}12", f"{row}{col}")
    L.bare(f"{row}{col}", f"{to}{col}")
for row, to, col in (("H", "E", 16), ("I", "G", 17), ("L", "M", 13), ("K", "L", 14)):
    L.bare(f"{row}12", f"{row}{col}")
    L.bare(f"{row}{col}", f"{to}{col}")
    L.bare(f"{to}{col}", f"{to}19")
L.bare("J12", "J19")
L.piece("J-PE-BELLS", "a", "header_male", ["B12", "B13", "B14", "B15"],
        pins=[4, 3, 2, 1], title="J-PE-BELLS", sub="the bells")
L.piece("J-PE-STANDUP", "a", "header_male", ["D19", "E19", "F19", "G19"],
        pins=[4, 3, 2, 1], title="J-PE-STANDUP", sub="the stand-up targets")
L.tin("D19", "D20")
L.tin("F19", "F20")
L.piece("J-PE-SWITCH", "a", "header_male", ["I19", "J19"],
        pins=[2, 1], title="J-PE-SWITCH", sub="the toggle switch")
L.tin("I19", "I20")
L.piece("J-PE-STORE", "a", "header_male", ["L19", "M19", "N19"],
        pins=[3, 2, 1], title="J-PE-STORE", sub="the ball store")
LAYOUT = L
