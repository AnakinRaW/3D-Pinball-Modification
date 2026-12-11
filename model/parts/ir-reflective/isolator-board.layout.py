"""The IR isolator board on a 10 x 24 perfboard. The netlist is the iso board of schematic.py.

    python tools/perfboard/build.py model/parts/ir-reflective/isolator-board.layout.py

U3 lies turned on its adapter, side 1 toward J-IR-TEENSY at the left edge and side 2 toward the
two housings of J-IR-ISO, which stand upright in columns 17 and 22. Each of the Teensy's lines
runs straight along its row into side 1, MISO through R34. Two ground rails lie under the
adapter, GND1 beside side 1 and GND2 beside side 2. On side 2 the lines run right in U3's order.
The housing in column 17 takes U2's lines, SCK, MOSI and ADC-DOUT passing through it on their way
to the housing in column 22, which takes U1's lines and the supply. CS-A crosses the first
housing as an insulated wire. R36 lies from the 3V3 line down to ADC-DOUT's.
"""
from layout import Layout, row_name

L = Layout("10x24", title="IR isolator board",
           netlist=("model/parts/ir-reflective/figures.py", "iso"))


def h(r, c):
    return f"{row_name(r)}{c}"


L.part("U3", "adafruit1207", at=h(1, 7), rot=90, carries=True)

# side 1: J-IR-TEENSY at the left edge, each line straight along its row
L.piece("J-IR-TEENSY", "a", "header_male", [h(r, 1) for r in range(1, 9)],
        pins=[1, 2, 3, 4, 5, 6, 7, 8], title="J-IR-TEENSY", sub="to the Teensy")
for r in (1, 2, 3, 4, 5, 6, 8):
    L.bare(h(r, 1), h(r, 7))
L.part("R34", "resistor", [h(7, 2), h(7, 6)])
L.tin(h(7, 1), h(7, 2))
L.tin(h(7, 6), h(7, 7))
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

# U2's housing in column 17: SCK and MOSI straight, CS-B, CLOCK and ADC-DOUT each a row up
L.piece("J-IR-ISO", "b", "header_male", [h(r, 17) for r in range(2, 7)],
        pins=[7, 8, 9, 10, 11], title="J-IR-ISO", sub="U2's lines and CLOCK")
L.bare(h(5, 13), h(5, 15))                              # CS-B
L.bare(h(5, 15), h(4, 15))
L.bare(h(4, 15), h(4, 17))
L.bare(h(6, 13), h(6, 16))                              # CLOCK
L.bare(h(6, 16), h(5, 16))
L.tin(h(5, 16), h(5, 17))
L.bare(h(7, 13), h(7, 17))                              # ADC-DOUT up into the housing
L.tin(h(7, 17), h(6, 17))

# U1's housing in column 22: the supply, SCK and MOSI straight through, ADC-DOUT and GND up
L.piece("J-IR-ISO", "a", "header_male", [h(r, 22) for r in range(1, 7)],
        pins=[1, 2, 3, 4, 5, 6], title="J-IR-ISO", sub="U1's lines and the supply")
L.bare(h(1, 13), h(1, 22))                              # 3V3
L.bare(h(2, 13), h(2, 22))                              # SCK
L.bare(h(3, 13), h(3, 22))                              # MOSI
L.bare(h(6, 17), h(6, 20))                              # ADC-DOUT on from U2's housing
L.bare(h(6, 20), h(5, 20))
L.bare(h(5, 20), h(5, 22))
L.bare(h(8, 13), h(8, 21))                              # GND
L.bare(h(8, 21), h(6, 21))
L.tin(h(6, 21), h(6, 22))
# CS-A over U2's housing as an insulated wire, along the top edge
L.tin(h(4, 13), h(4, 14))
L.wire(h(4, 14), h(4, 21), via=[h(0, 14), h(0, 21)])
L.tin(h(4, 21), h(4, 22))
# R36 from the 3V3 line down to ADC-DOUT's
L.part("R36", "resistor", [h(1, 19), h(6, 19)])
LAYOUT = L
