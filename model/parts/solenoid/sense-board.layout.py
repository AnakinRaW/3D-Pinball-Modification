"""The sense board on a 6 x 28 perfboard. The netlist is the sense board of schematic.py.

    python tools/perfboard/build.py model/parts/solenoid/sense-board.layout.py

Everything runs from the Teensy's XH header at the left edge, its latch facing off the board, to
the edge pads of the right end, one lane to a net, with ground along both long edges. At the right end each shell's pull-down and capacitor
reach a ground rail. The three pull-downs lie parallel at 45 degrees: R33 runs up to the top rail, R31
and R32 run down to the bottom rail.
"""
from layout import Layout

L = Layout("6x28", title="Sense board", netlist=("model/parts/solenoid/figures.py", "sense"))
L.part("J-SENSE-TEENSY", "jst_xh", ["F1", "E1", "D1", "C1", "B1"], front=(-1, 0),
       title="J-SENSE-TEENSY",
       sub="to the Teensy")
L.part("J-M", "pads", ["B>", "C>", "D>", "E>"], title="J-M", sub="playfield wires on the edge pads")
L.part("R41", "resistor", ["B3", "B7"])
L.part("R42", "resistor", ["C6", "C10"])
L.part("R43", "resistor", ["D3", "D7"])
L.part("R91", "resistor", ["E6", "E10"])
L.part("C2", "ceramic_k15", ["C21", "A21"])
L.part("C3", "ceramic_k15", ["D21", "F21"])
L.part("R33", "resistor", ["D22", "A25"])
L.part("R31", "resistor", ["B26", "F22"])
L.part("R32", "resistor", ["C27", "F24"])
L.part("C1", "ceramic_k15", ["B27", "A27"])

L.wire("A12", "F12", side="bottom")      # each end in a separate hole, tinned to its rail
L.tin("A12", "A13")
L.tin("F11", "F12")
L.tin("F12", "F13")
for a, b in (("B1", "B3"), ("C1", "C6"), ("D1", "D3"), ("E1", "E6"), ("F1", "F11"), ("F13", "F24"), ("A13", "A27"),
             ("B7", "B28"), ("C10", "C28"), ("D7", "D28"), ("E10", "E28")):
    L.bare(a, b)
for a, b in (("B28", "B>"), ("C28", "C>"), ("D28", "D>"), ("E28", "E>")):
    L.tin(a, b, side="top")

for n, (c, r) in enumerate((("C1", "R31"), ("C2", "R32"), ("C3", "R33")), 1):
    for ref in (c, r):
        L.limit(f"{ref}.1", f"J-M.{n}", 21, fig="place_filter")
LAYOUT = L
