"""The scoop board on a 10 x 24 perfboard cut to its first 13 columns: the scoop's channel apart
from the coil board, beside the scoop. The netlist is the scoop board of schematic.py.

    python tools/perfboard/build.py model/parts/solenoid/scoop-board.layout.py

5 V and ground come from the power board's J-SCOOP on the XH header at the left edge, and C92
holds them up at the input as C91 does on the coil board. 5 V runs straight along row C from the
header into the terminal's upper pin, ground along the bottom. The MOSFET stands with its leads
down one column, its tab to the right, the source at the bottom on the ground rail. Trigger 4
comes in on a single pin at the left edge and runs through R14 to the gate. R24 lies below R14 and
pulls the gate to the ground rail. D4 lies across the 5 V rail between the MOSFET's tab and the
coil's terminal at the right edge. The drain rises from the MOSFET to D4's anode and turns right
and up onto the terminal's lower pin.
"""
from layout import Layout

L = Layout("10x24", title="Scoop board", cut=(1, 13),
           netlist=("model/parts/solenoid/figures.py", "scoop"))
L.figure("5 V", "v_5v")

L.part("J-SCOOP-PWR", "jst_xh", ["C1", "D1"], front=(1, 0), title="J-SCOOP-PWR",
       sub="5 V and GND from the power board")
L.part("C92", "electrolytic_esl_c3", ["C4", "D4"])
L.part("J-SCOOP-TRIG", "header_male", ["G1"], title="J-SCOOP-TRIG", sub="trigger 4 from the Teensy")
L.part("R14", "resistor", ["G2", "G6"])
L.part("R24", "resistor", ["I6", "I2"])
L.part("Q4", "to220", ["G8", "H8", "I8"], tab=1)
L.part("D4", "diode_do41", ["B10", "F10"])
L.part("J-C4", "terminal_5mm", ["C13", "E13"], entry=(1, 0), title="J-C4",
       sub="the scoop's coil")

# 5 V along row C into the terminal, ground down column 4 under the resistors to the rail along
# the bottom, C92 between them
L.tin("C1", "C2")
L.bare("C2", "C13")
L.tin("B10", "C10")
L.tin("D1", "D2")
L.bare("D2", "D4")
L.bare("D4", "J4")
L.bare("J2", "J8")

# trigger 4 from the left edge along row G through R14 to the gate; R24 lies in row I from the
# gate's end of R14 to the ground rail
L.tin("G1", "G2")
L.tin("G6", "G7")
L.tin("G7", "G8")
L.tin("G6", "H6")
L.tin("H6", "I6")
L.tin("I2", "J2")

# the source straight down onto the ground rail; the drain right, up to D4's anode, along row F
# and up onto the terminal's lower pin
L.tin("I8", "J8")
L.tin("H8", "H9")
L.tin("H9", "H10")
L.bare("H10", "F10")
L.bare("F10", "F12")
L.tin("F12", "E12")
L.tin("E12", "E13")

L.limit("R14.2", "Q4.G", 10, fig="place_gate")
L.limit("R24.1", "Q4.G", 10, fig="place_gate")
L.limit("D4.A", "J-C4.2", 20, fig="place_flyback")
LAYOUT = L
