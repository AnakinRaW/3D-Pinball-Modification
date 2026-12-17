"""The IR isolator board on a 10 x 24 perfboard. The netlist is the iso board of schematic.py.

    python tools/perfboard/build.py model/parts/ir-reflective/isolator-board.layout.py

U3 lies turned on its adapter, side 1 toward J-IR-TEENSY at the left edge and side 2 toward the
two housings of J-IR-ISO, which stand upright in columns 17 and 22. Both headers number their pins
like the far ends of their cables, so every cable runs pin n to pin n, and the board sorts the
lines into U3's order. On side 1, 3V3, MOSI, CLOCK and GND run straight along their rows. MISO
crosses them under R34, which stands in column 3. SCK and CS-B each cross as an insulated wire, SCK
along the bottom edge and CS-B along the top edge. Two ground rails lie under the adapter, GND1
beside side 1 and GND2 beside side 2. On side 2, 3V3 and SCK run straight through both housings,
CS-B and CLOCK straight into the housing in column 17, and MOSI one row down into both. ADC-DOUT
climbs to its row in both housings as an insulated wire, and CS-A reaches the housing in column 22
as an insulated wire along the top edge. R36 stands in column 15 from the 3V3 line down to
ADC-DOUT's.
"""
from layout import Layout, row_name

L = Layout("10x24", title="IR isolator board",
           netlist=("model/parts/ir-reflective/figures.py", "iso"))


def h(r, c):
    return f"{row_name(r)}{c}"


L.part("U3", "adafruit1207", at=h(1, 7), rot=90, carries=True)

# side 1: J-IR-TEENSY at the left edge, pin 8 at the top, so 3V3, MOSI, CLOCK and GND meet U3 in
# their rows
L.piece("J-IR-TEENSY", "a", "header_male", [h(r, 1) for r in range(1, 9)],
        pins=[8, 7, 6, 5, 4, 3, 2, 1], title="J-IR-TEENSY", sub="to the Teensy")
for r in (1, 3, 6, 8):
    L.bare(h(r, 1), h(r, 7))
# MISO from row 2 down to OUTF under R34
L.bare(h(2, 1), h(2, 3))
L.part("R34", "resistor", [h(2, 3), h(7, 3)])
L.bare(h(7, 3), h(7, 7))
# CS-A from row 5 up into row 4
L.bare(h(5, 1), h(5, 3))
L.bare(h(5, 3), h(4, 3))
L.bare(h(4, 3), h(4, 7))
# CS-B from row 4 over the top edge down into row 5
L.tin(h(4, 1), h(4, 2))
L.wire(h(4, 2), h(5, 4), via=[h(0, 2), h(0, 4)])
L.tin(h(5, 4), h(5, 5))
L.bare(h(5, 5), h(5, 7))
# SCK from row 7 along the bottom edge up into row 2
L.tin(h(7, 1), h(7, 2))
L.wire(h(7, 2), h(2, 5), via=[h(9, 2), h(9, 5)])
L.tin(h(2, 5), h(2, 6))
L.tin(h(2, 6), h(2, 7))
# GND1 under the adapter beside side 1, C3 above VCC1
L.bare(h(1, 8), h(8, 8))
L.tin(h(8, 7), h(8, 8))
L.part("C3", "ceramic_k15", [h(1, 6), h(0, 6)])
L.tin(h(0, 6), h(0, 7))
L.tin(h(0, 7), h(0, 8))
L.tin(h(0, 8), h(1, 8))
L.limit("C3.1", "U3.VCC1", 10, fig="place_decoupling")

# side 2: GND2 under the adapter, C4 above VCC2
L.bare(h(1, 11), h(8, 11))
L.tin(h(8, 13), h(8, 12))
L.tin(h(8, 12), h(8, 11))
L.part("C4", "ceramic_k15", [h(0, 12), h(0, 11)])
L.tin(h(0, 11), h(1, 11))
L.tin(h(0, 12), h(0, 13))
L.tin(h(0, 13), h(1, 13))
L.limit("C4.1", "U3.VCC2", 10, fig="place_decoupling")

# U2's housing in column 17, pin 11 at the top: SCK, ADC-DOUT, MOSI, CS-B and CLOCK
L.piece("J-IR-ISO", "b", "header_male", [h(r, 17) for r in range(2, 7)],
        pins=[11, 10, 9, 8, 7], title="J-IR-ISO", sub="U2's lines and CLOCK")
# U1's housing in column 22, pin 6 at the top: 3V3, SCK, ADC-DOUT, MOSI, CS-A and GND
L.piece("J-IR-ISO", "a", "header_male", [h(r, 22) for r in range(1, 7)],
        pins=[6, 5, 4, 3, 2, 1], title="J-IR-ISO", sub="U1's lines and the supply")
L.bare(h(1, 13), h(1, 22))                              # 3V3
L.bare(h(2, 13), h(2, 22))                              # SCK through both housings
L.bare(h(3, 13), h(3, 15))                              # MOSI a row down into both housings
L.bare(h(3, 15), h(4, 15))
L.bare(h(4, 15), h(4, 22))
L.bare(h(5, 13), h(5, 17))                              # CS-B
L.bare(h(6, 13), h(6, 17))                              # CLOCK
# ADC-DOUT up into row 3 as an insulated wire, then through both housings
L.bare(h(7, 13), h(7, 15))
L.tin(h(7, 15), h(7, 16))
L.wire(h(7, 16), h(3, 16))
L.tin(h(3, 16), h(3, 17))
L.bare(h(3, 17), h(3, 22))
# CS-A over the top edge down into U1's housing
L.tin(h(4, 13), h(4, 14))
L.wire(h(4, 14), h(5, 21), via=[h(0, 14), h(0, 21)])
L.tin(h(5, 21), h(5, 22))
# GND along row 8 and up into U1's housing
L.bare(h(8, 13), h(8, 21))
L.bare(h(8, 21), h(6, 21))
L.tin(h(6, 21), h(6, 22))
# R36 from the 3V3 line down to ADC-DOUT's
L.part("R36", "resistor", [h(1, 15), h(7, 15)])
LAYOUT = L
