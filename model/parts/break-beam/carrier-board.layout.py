"""The break beam's carrier board on a 6 x 28 perfboard. The netlist is the carrier board of
schematic.py.

    python tools/perfboard/build.py model/parts/break-beam/carrier-board.layout.py

The board lies above the drain's niches. The emitter D3 in column 2 and the receiver Q1 in column
17 are soldered from below and hang into the niches with their lenses facing each other. Their
leads step out on the top in tin to holes clear of their bodies. J-IR-BEAM is an angled header on the
top edge in columns 25 to 27, its pins bent off the board. The 3.3 V runs along row A from the
emitter's anode past the receiver's collector to pin 1. The receiver's emitter runs along row D
and up column 26 to pin 2. The LED cathode runs along row E and up column 27 to pin 3.
"""
from layout import Layout

L = Layout("6x28", title="Break beam carrier board",
           netlist=("model/parts/break-beam/figures.py", "carrier"))

L.part("D3", "am4457f3c", ["B2", "C2"], under=True, facing=1)
L.part("Q1", "tekt5400s", ["C17", "B17"], under=True, facing=1)
L.part("J-IR-BEAM", "header_male_90", ["A25", "A26", "A27"], out=(0, -1), title="J-IR-BEAM",
       sub="the IR board")

# the sensors' leads step out on the top, where their joints are
L.tin("B2", "A2", side="top")
L.tin("C2", "D2", side="top")
L.tin("B17", "A17", side="top")
L.tin("C17", "D17", side="top")
# 3.3 V along row A from the emitter's anode past the receiver's collector to pin 1
L.bare("A2", "A25")
# the receiver's emitter along row D and up column 26 to pin 2
L.bare("D17", "D26")
L.bare("A26", "D26")
# the LED cathode along row E and up column 27 to pin 3
L.tin("D2", "E2")
L.bare("E2", "E27")
L.bare("A27", "E27")
LAYOUT = L
