"""The upper sensors board, a carrier for the QRE1113 of the U lane and the three of the top lanes,
on a 26 x 31 perfboard sawn to 18 rows, with a notch for a screw at the front and the empty stretch
between the U lane's sensor and the wall cut off.

    python tools/perfboard/build.py model/parts/ir-reflective/upper-sensors.layout.py

The top side is drawn as it is built in: column 1 at the cabinet's right wall, row A toward the
player.

LANES gives the column of each top lane's sensor on the side of the wall. ORBIT gives the place of
the U lane's sensor. The wires follow from them.

The top lanes' sensors stand with the way from anode to cathode along the ball's way.

The U lane's sensor sits on two by two holes, its legs bent in under the body, except for the
collector's, which takes the next row. That turns the sensor along the loop's track and leaves a
free hole between the collector and the cathode. The two 3.3 V pins lie across from each other, with
the signal and the cathode at the other corners, so the 3.3 V crosses the signal once, in the
board's only insulated wire. One bare wire feeds the three top lanes and the collector, another runs
from the anode along the edge of the cut to pin 1. The cathodes take the outer way round, along the
front and round the notch for the screw, so the four emitters share R13 of the IR board. The four
signals run between the two and come together only before the header.

The header is an angled one on the bottom, clear of the side the sensors look at, and points at the
wall. Its insulator covers column 1 there, so every wire ends in column 2 and tin on the top joins
it to the header's joint. The netlist is the upper-sensors board of schematic.py.
"""
from layout import Layout, row_index, row_name

L = Layout("26x31", title="Upper sensors", rows=18, turned=True,
           notch=[("A28", "H31"), ("K1", "R21")],
           netlist=("model/parts/ir-reflective/figures.py", "upper-sensors"))

LANES = (24, 14, 4)                         # U7, U8 and U9, the wall-side pin in row B
ORBIT = ("Q", 29)                           # U6, its wall-side pin of the lower row
LOW = row_index("B")                        # the lowest row of the top lanes' sensors
PIN6 = row_index("E")                       # the row of the cathode's pin, pin 1 five above it
EDGE = 2                                    # the column beside the header, where every wire ends
BESIDE = 27                                 # the column beside the notch


def h(r, c):
    return f"{row_name(r)}{c}"


def run(*points):
    """Bare wire from point to point, a single step as tin."""
    for (r1, c1), (r2, c2) in zip(points, points[1:]):
        step = abs(r1 - r2) + abs(c1 - c2) == 1
        (L.tin if step else L.bare)(h(r1, c1), h(r2, c2))


# pins 1 to 4: anode, cathode, collector, emitter. The top lanes' sensors take a field of three
# rows by two columns, the collector in row B toward the wall.
for ref, c in zip(("U7", "U8", "U9"), LANES):
    L.part(ref, "qre1113", [h(LOW + 2, c + 1), h(LOW, c + 1), h(LOW, c), h(LOW + 2, c)])
    L.tin(h(LOW + 2, c + 1), h(LOW + 1, c + 1))     # the anode and the collector onto the 3.3 V
    L.tin(h(LOW, c), h(LOW + 1, c))
    L.tin(h(LOW, c + 1), h(LOW - 1, c + 1))         # the cathode onto the front wire
# the U lane's sensor takes two rows by two columns, the cathode at the back away from the wall, and
# its collector the row below them
u, o = row_index(ORBIT[0]), ORBIT[1]
L.part("U6", "qre1113", [h(u + 1, o), h(u + 1, o + 1), h(u - 1, o + 1), h(u, o)])
L.part("J-IR-TOP", "header_male_90", [h(PIN6 + 5 - k, 1) for k in range(6)], out=(-1, 0),
       under=True, title="J-IR-TOP", sub="the IR board")

left, middle, right = LANES
far = left + 1
top = PIN6 + 5                              # pin 1's row, the last one beside the header
CUT = far - 3                               # the last column beside the stretch cut off
# 3.3 V through the top lanes and up to the U lane's collector, from its anode along the cut to
# pin 1, and the insulated wire that joins the two over the signal
run((LOW + 1, far), (LOW + 1, right))
run((LOW + 2, far), (u - 4, far), (u - 4, o + 1), (u - 1, o + 1))
run((u + 1, o), (u + 1, CUT), (top, CUT), (top, EDGE))
L.tin(h(u - 5, far), h(u - 5, far + 1))
L.wire(h(u - 5, far + 1), h(u, far + 1))
L.tin(h(u, far + 1), h(u + 1, far + 1))
# the cathodes along the front to pin 6, and round the notch to the U lane's sensor
run((LOW - 1, far), (LOW - 1, EDGE), (PIN6, EDGE))
run((LOW, far), (LOW, BESIDE), (u - 6, BESIDE), (u - 6, o + 2), (u + 1, o + 2), (u + 1, o + 1))
# the signals: U6 to pin 2, U7 to pin 3, U8 to pin 4 and U9 to pin 5
run((u, o), (u - 2, o), (u - 2, left), (top - 2, left), (top - 2, EDGE + 8), (top - 1, EDGE + 8),
    (top - 1, EDGE))
run((LOW + 2, left), (LOW + 2, left - 2), (PIN6 + 1, left - 2), (PIN6 + 1, EDGE + 6),
    (PIN6 + 3, EDGE + 6), (PIN6 + 3, EDGE))
run((LOW + 2, middle), (LOW + 3, middle), (LOW + 3, EDGE + 4), (PIN6 + 2, EDGE + 4),
    (PIN6 + 2, EDGE))
run((LOW + 2, right), (PIN6 + 1, right), (PIN6 + 1, EDGE))
for k in range(6):                          # over the header's insulator on the top
    L.tin(h(PIN6 + k, EDGE), h(PIN6 + k, 1), side="top")
LAYOUT = L
