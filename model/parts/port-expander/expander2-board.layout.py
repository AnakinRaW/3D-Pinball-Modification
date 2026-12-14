"""The second port expander board on a 10 x 24 perfboard. The netlist is the expander2 board of the
motherboard's schematic.py.

    python tools/perfboard/build.py model/parts/port-expander/expander2-board.layout.py

U2 lies along the board, its bus pins toward J-PE2-TEENSY on the left short edge. The flipper
buttons' header stands as 2 x 2 above U2's first two inputs, and the header of the six free inputs
as 2 x 6 above the next six. 3V3 runs along row D to VDD with C2 above it, and on under the socket
to A0 and RESET, which sets the address 0x21. SCL steps down to its pin and SDA passes under it along row H. INT reaches its pin in
an insulated wire along row I. The ground rail runs along the top edge, the cut edge and
the bottom edge, and U2's A1, A2 and VSS drop into it. The board is cut after column 15.
"""
from layout import Layout

L = Layout("10x24", title="Second port expander board", cut=(1, 15),
           netlist=("model/parts/motherboard/figures.py", "expander2"))

L.part("U2", "mcp23008_p", pin1="G6", along=(1, 0))

# J-PE2-TEENSY, an XH header, on the left short edge: GND, 3V3, SCL, SDA and INT from the top
L.part("J-PE2-TEENSY", "jst_xh", ["C1", "D1", "E1", "F1", "G1"], front=(-1, 0),
       title="J-PE2-TEENSY", sub="the Teensy motherboard")

# ground: from the header up into the rail along the top edge, the cut edge and the bottom edge;
# A2 and A1 share their tin, and they and VSS drop into the rail
L.bare("C1", "A1")
L.bare("A1", "A15")
L.bare("A15", "J15")
L.bare("J15", "J9")
L.tin("G8", "G9")
L.bare("G9", "J9")
L.bare("G14", "J14")

# 3V3 along row D to VDD, C2 above it to the rail, and on under the socket to A0 and RESET
L.bare("D1", "D6")
L.part("C2", "ceramic_k15", ["C5", "B5"])
L.tin("C5", "D5")
L.tin("B5", "A5")
L.tin("D5", "E5")
L.bare("E5", "E11")
L.bare("E11", "G11")
L.tin("G11", "G10")

# SCL steps down to its pin, SDA passes under it along row H
L.bare("E1", "E3")
L.bare("E3", "G3")
L.bare("G3", "G6")
L.bare("F1", "F2")
L.bare("F2", "H2")
L.bare("H2", "H7")
L.tin("H7", "G7")

# INT in a wire along row I, across the ground drops
L.tin("G1", "H1")
L.wire("H1", "H13", via=["I1", "I13"])
L.tin("H13", "G13")

# the flipper buttons' header as 2 x 2 above GP1 and GP0, each button's input and its ground in a
# column, the ground pins up into the rail
L.piece("J-PE2-FLIPPER", "a", "header_male", ["C14", "B14"], pins=[1, 2],
        title="J-PE2-FLIPPER", sub="the flipper buttons")
L.piece("J-PE2-FLIPPER", "b", "header_male", ["C13", "B13"], pins=[3, 4])
L.tin("D14", "C14")                      # E-9
L.tin("D13", "C13")                      # E-10
L.tin("B14", "A14")
L.tin("B13", "A13")

# the free inputs' header as 2 x 6 above GP2 to GP7 in the same way, E-11 to E-16 from the right
for i, col in enumerate(range(12, 6, -1)):
    L.piece("J-PE2-SPARE", "abcdef"[i], "header_male", [f"C{col}", f"B{col}"],
            pins=[2 * i + 1, 2 * i + 2], plate=False)
    L.tin(f"D{col}", f"C{col}")
    L.tin(f"B{col}", f"A{col}")
L.note("J-PE2-SPARE stands left of J-PE2-FLIPPER as six pairs and carries the free E-11 to E-16 "
       "from the right.")
L.note("Each of them sits on an odd pin from 1 to 11, with GND on the pin beside it toward the "
       "board edge.")
LAYOUT = L
