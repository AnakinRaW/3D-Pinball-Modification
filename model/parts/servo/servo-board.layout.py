"""The servo board on a 10 x 24 perfboard. The netlist is the servo board of schematic.py.

    python tools/perfboard/build.py model/parts/servo/servo-board.layout.py

The supply comes in on the XH header at the right end of the top edge, beside the servo's plug and
C1, so the servo's current takes a short way. The signal comes in on the single pin at the left
edge, runs through R3 into the buffer U1 and out through R2 to the servo's plug at the right edge.
5 V runs along row B under the header, ground along the bottom edge. Two insulated wires cross the
servo's pulse: one takes 5 V down to C1 and the plug, the other takes the header's ground down to
C1's minus and the ground rail.
"""
from layout import Layout

L = Layout("10x24", title="Servo board", netlist=("model/parts/servo/figures.py", "servo"))
L.figure("5 V", "v_5v")

L.part("J-SERVO-PWR", "jst_xh", ["A22", "A23"], front=(0, 1), title="J-SERVO-PWR",
       sub="5 V and GND from the power board")
L.part("J-SERVO-SIG", "header_male", ["H1"], title="J-SERVO-SIG", sub="the Teensy's signal")
L.part("J-SERVO-PLUG", "header_male", ["I24", "H24", "G24"], title="J-SERVO-PLUG",
       sub="the servo")
L.part("U1", "cd74hct125e", pin1="F10", along=(1, 0))
L.part("C1", "electrolytic_esl_c3", ["H20", "I20"])
L.part("C2", "ceramic_k15", ["C8", "D8"])
L.part("R1", "resistor", ["H5", "D5"])
L.part("R3", "resistor", ["H7", "H11"])
L.part("R2", "resistor", ["H12", "H17"])

# 5 V: the header's pin 1 steps down onto the rail along row B; U1's pin 14 hangs from its end,
# and C2 from the pin
L.tin("A23", "B23")
L.bare("B23", "B10")
L.tin("B10", "C10")
L.bare("C10", "C8")
# ground: the header's pin 2 down to C1's minus in an insulated wire over the 5 V rail and the
# pulse, and on along the bottom edge
L.tin("A22", "A21")
L.wire("A21", "I21", side="bottom")
L.tin("I21", "I20")
L.tin("I21", "I22")
L.bare("J10", "J22")
# ground of U1 and its neighbors: a run along row D from R1 past C2 under the socket, which
# pins 9 to 13 join from above, down column 14 past pin 5 onto the rail; pin 1 and pin 7
# straight down onto the rail, pins 4 and 5 joined beside each other
L.bare("D5", "D14")
L.tin("C11", "C12")
L.tin("C12", "D12")
L.tin("C14", "C15")
L.tin("C14", "D14")
L.bare("D14", "J14")
L.bare("J10", "F10")
L.bare("F16", "J16")
L.tin("F13", "F14")
# signal: the pin, past R1, into R3; R3 up to pin 2; pin 3 out to R2, which lies across
# the ground drops; R2 to the plug
L.bare("H1", "H7")
L.bare("F11", "H11")
L.bare("F12", "H12")
L.tin("H17", "G17")
L.bare("G17", "G24")
# the plug's 5 V from the rail in an insulated wire over the pulse, onto the plug and along row H
# to C1's plus, which stands two columns clear of the plug; its ground from the ground wire's end
# along row I and down onto the rail
L.tin("B23", "C23")
L.wire("C23", "H23", side="bottom")
L.tin("H23", "H24")
L.tin("H23", "H22")
L.bare("H22", "H20")
L.tin("J22", "I22")
L.bare("I22", "I24")

L.limit("C2.1", "U1.14", 10, fig="place_bypass")
L.limit("C1.+", "J-SERVO-PLUG.2", 20, fig="place_bulk")
LAYOUT = L
