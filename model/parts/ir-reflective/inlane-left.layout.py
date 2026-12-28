"""The left inlane board, a carrier for the QRE1113 of the two left inlanes, on an offcut of 8 by 10
holes with its edge pads along a long side.

    python tools/perfboard/build.py model/parts/ir-reflective/inlane-left.layout.py

The drawing shows the board as it is built in, seen from above: U4 under the outer lane on the left,
U5 under the inner lane, and the header at the right edge, its pins toward the stars in the middle
of the playfield, in the pin order of the right inlane board in inlane-right.layout.py. The ball
rolls from the top of the drawing to its bottom, and in both sensors the way from anode to cathode
runs along it. Their centers are six holes apart. The sensors sit near the top edge and the header
at the bottom corner. U4's signal runs above both sensors, so one row of holes stays free there.

Both sensors sit alike, their leads in the corners of a field of two rows by three columns. One
straight wire in the middle column carries the 3.3 V, and the anodes and the collectors join it with
tin. The cathodes join the wire in column 4, so both emitters share R7 of the IR board.

The board needs all ten rows, and the edge pads stay unused.

The header is an angled one on the bottom, clear of the side the sensors look at. Its insulator
covers its joints there, so every wire ends beside them and tin on the top joins it to its pin. U4's
signal comes down row J and ends above pin 4, the other wires end in row I.
The board plugs into J-IR-INLANE-L. The netlist is the inlane-left board of schematic.py.
"""
from layout import Layout

L = Layout("8x10", title="Inlane left", upright=True,
           netlist=("model/parts/ir-reflective/figures.py", "inlane-left"))

# pins 1 to 4: anode, cathode, collector, emitter
L.part("U4", "qre1113", ["A7", "A5", "B5", "B7"])
L.part("U5", "qre1113", ["G7", "G5", "H5", "H7"])
L.part("J-IR-INLANE-L", "header_male_90", ["J1", "J2", "J3", "J4"], out=(0, 1), under=True,
       title="J-IR-INLANE-L", sub="the IR board")


def run(*holes):
    """Bare wire from hole to hole, a single step as tin."""
    for x, y in zip(holes, holes[1:]):
        step = abs(ord(x[0]) - ord(y[0])) + abs(int(x[1:]) - int(y[1:])) == 1
        (L.tin if step else L.bare)(x, y)


run("A6", "H6", "H2", "I2")                             # 3.3 V, through U5's collector to pin 2
for lead, rail in (("A7", "A6"), ("B5", "B6"), ("G7", "G6")):
    L.tin(lead, rail)
run("A5", "A4", "G4", "G1", "I1")                       # the cathodes to pin 1
L.tin("G5", "G4")
run("H7", "I7", "I3")                                   # U5's emitter to pin 3
run("B7", "B8", "J8", "J5")                             # U4's emitter to pin 4
# over the header's insulator on the top
for col in (1, 2, 3):
    L.tin(f"I{col}", f"J{col}", side="top")
L.tin("J5", "J4", side="top")
LAYOUT = L
