"""The QRE pair board, a carrier for the two QRE1113 of one side's inlanes, on the 14 x 5 piece that
the port expander's board leaves of its 14 x 20 perfboard.

    python tools/perfboard/build.py model/parts/ir-reflective/qre-pair-board.layout.py

Each sensor takes a field of two rows by three columns, and four free rows lie between the two
fields. Both sensors sit alike, their leads in the corners of the field. One straight wire in the
middle column carries the 3.3 V, and each anode and each collector joins it with one tin bridge.
Both cathodes join the wire in column 16, so both emitters share one resistor of the IR board, R7
or R12.

The build takes two of these boards. The left inlanes' plugs into J-IR-INLANE-L
and the right inlanes' into J-IR-INLANE-R. The second one is sawn 14 holes long from the unused 6 x 28 perfboard. The netlist is the
pair7 board of schematic.py, and pair12 differs in its names alone.

The header is an angled one on the bottom, clear of the side the sensors look at. Its insulator
covers row N there, so every wire ends in row M and tin on the top joins it to the header's joint.
"""
from layout import Layout

# the port expander's board keeps columns 1 to 14, the saw takes column 15
OFFCUT_OF = "model/parts/port-expander/expander-board.layout.py"

L = Layout("14x20", title="QRE pair board, built twice: INLANE-L, and INLANE-R for channels 12 and 13",
           cut=(16, 20),
           netlist=("model/parts/ir-reflective/figures.py", "pair7"))

# pins 1 to 4: anode, cathode, collector, emitter
L.part("U4", "qre1113", ["D19", "D17", "E17", "E19"])
L.part("U5", "qre1113", ["J19", "J17", "K17", "K19"])
L.part("J-IR-INLANE-L", "header_male_90", ["N17", "N18", "N19", "N20"], out=(0, 1), under=True,
       title="J-IR-INLANE-L", sub="J-IR-INLANE-R on the second board")

# 3.3 V down the middle column
L.bare("D18", "M18")
for lead, rail in (("D19", "D18"), ("E17", "E18"), ("J19", "J18"), ("K17", "K18")):
    L.tin(lead, rail)
# both cathodes on column 16, which steps over to pin 1 on the top
L.tin("D17", "D16")
L.tin("J17", "J16")
L.bare("D16", "M16")
L.tin("M16", "M17", side="top")
# U4's emitter down the outer column, U5's straight down
L.tin("E19", "E20")
L.bare("E20", "M20")
L.bare("K19", "M19")
# over the header's insulator on the top
for col in (17, 18, 19, 20):
    L.tin(f"M{col}", f"N{col}", side="top")
LAYOUT = L
