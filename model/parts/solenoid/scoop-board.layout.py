"""The scoop board on a 6 x 28 perfboard cut to its first 13 columns: the scoop's channel apart
from the coil board, beside the scoop. The netlist is the scoop board of schematic.py.

    python tools/perfboard/build.py model/parts/solenoid/scoop-board.layout.py

5 V and ground come from the power board's J-SCOOP on the XH header at the left edge, and C92
holds them up at the input as C91 does on the coil board. 5 V runs along the top edge, ground along the bottom.
The MOSFET stands with its leads down one column, its tab to the left, the source at the bottom on
the ground rail. Trigger 4 comes in on a single pin and runs through R14 to R24 and up to the gate
under the tab. The drain
leaves the MOSFET to the right, rises to D4's anode and steps over to the coil's terminal at the
right edge. 5 V reaches the terminal's other pin in an insulated wire from the end of the rail.
"""
from layout import Layout

L = Layout("6x28", title="Scoop board", cut=(1, 13),
           netlist=("model/parts/solenoid/figures.py", "scoop"))
L.figure("5 V", "v_5v")

L.part("J-SCOOP-PWR", "jst_xh", ["C1", "D1"], front=(1, 0), title="J-SCOOP-PWR",
       sub="5 V and GND from the power board")
L.part("C92", "electrolytic_esl_c3", ["B4", "C4"])
L.part("J-SCOOP-TRIG", "header_male", ["E3"], title="J-SCOOP-TRIG", sub="trigger 4 from the Teensy")
L.part("R14", "resistor", ["E5", "E6"], standing=True)
L.part("R24", "resistor", ["E7", "F7"], standing=True)
L.part("Q4", "to220", ["C9", "D9", "E9"], tab=-1)
L.part("D4", "diode_do41", ["A11", "B11"], standing=True)
L.part("J-C4", "terminal_5mm", ["E13", "C13"], entry=(1, 0), title="J-C4",
       sub="the scoop's coil")

# 5 V up to the rail along the top, ground down to the rail along the bottom, C92 between them
L.bare("C1", "C2")
L.bare("C2", "A2")
L.bare("A2", "A11")
L.tin("D1", "D2")
L.bare("D2", "F2")
L.bare("F2", "F9")
L.bare("D2", "D4")
L.tin("C4", "D4")
L.tin("B4", "A4")

# trigger 4 through R14 to R24, and up to the gate under the MOSFET's tab
L.tin("E3", "E4")
L.tin("E4", "E5")
L.tin("E6", "E7")
L.tin("E7", "E8")
L.bare("E8", "C8")
L.tin("C8", "C9")

# the source straight down onto the ground rail; the drain right, up to D4's anode and over onto
# the terminal's top pin; 5 V from the end of the rail to its bottom pin
L.tin("E9", "F9")
L.tin("D9", "D10")
L.tin("D10", "D11")
L.bare("D11", "B11")
L.tin("B11", "B12")
L.tin("B12", "C12")
L.tin("C12", "C13")
L.tin("A11", "A12")
L.wire("A12", "E12", side="bottom")
L.tin("E12", "E13")

L.limit("R14.2", "Q4.G", 10, fig="place_gate")
L.limit("R24.1", "Q4.G", 10, fig="place_gate")
L.limit("D4.A", "J-C4.2", 20, fig="place_flyback")
LAYOUT = L
