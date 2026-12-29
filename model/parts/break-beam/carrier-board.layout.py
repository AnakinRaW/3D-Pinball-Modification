"""The break beam's carrier board on a 6 x 28 perfboard. The netlist is the carrier board of
schematic.py.

    python tools/perfboard/build.py model/parts/break-beam/carrier-board.layout.py

The board lies above the drain's niches. The receiver Q1 in column 3 and the emitter D3 in column
19 are soldered from below and hang into the niches with their lenses facing each other. Their
leads come out on the top, so every wire runs there and is soldered straight onto them. J-IR-BEAM
is an angled header on the top edge in columns 25 to 27, its pins bent off the board. Its joints
are on the bottom, so each wire goes through a hole beside its pin, and tin joins the two there.
The 3.3 V runs from the emitter's anode down to row F and along it to the receiver's collector, up
column 2 and along row A to pin 1. The receiver's emitter runs up column 3 and along row C to pin
2. The LED cathode runs along row F and up column 27 to pin 3. No two of them cross.
"""
from layout import Layout

L = Layout("6x28", title="Break beam carrier board",
           netlist=("model/parts/break-beam/figures.py", "carrier"))

L.part("Q1", "tekt5400s", ["E3", "F3"], under=True, facing=1)
L.part("D3", "am4457f3c", ["E19", "F19"], under=True, facing=-1)
L.part("J-IR-BEAM", "header_male_90", ["A25", "A26", "A27"], out=(0, -1), title="J-IR-BEAM",
       sub="the IR board")

# 3.3 V from the emitter's anode past the receiver's collector, then up and along row A to pin 1
L.bare("E17", "E19", side="top")
L.bare("E17", "F17", side="top")
L.bare("F2", "F17", side="top")
L.bare("A2", "F2", side="top")
L.bare("A2", "A24", side="top")
# the receiver's emitter up column 3 and along row C to pin 2
L.bare("C3", "E3", side="top")
L.bare("C3", "C26", side="top")
L.bare("B26", "C26", side="top")
# the LED cathode along row F and up column 27 to pin 3
L.bare("F19", "F27", side="top")
L.bare("B27", "F27", side="top")
# the header's joints are on the bottom, where tin takes each pin to its wire
L.tin("A24", "A25")
L.tin("A26", "B26")
L.tin("A27", "B27")
LAYOUT = L
