"""The power board on an 18 x 24 perfboard. The netlist is the power board of schematic.py.

    python tools/perfboard/build.py model/parts/power/power-board.layout.py

The board reads from the top down. J-IN sits at the top edge. Its two thick leads run straight
down, ground in column 3 and 5 V in column 5, through C1 and C2, which lie across them. At C2 the
5 V lead turns right into the rail along row I, and the ground lead runs on down and turns right
into the rail along row M. The unfused coil outputs J-SCOOP and J-SOL sit in row K between the
two rails. The fuse stands upright from the 5 V rail down to the fused rail along the bottom edge,
its body bridging the ground rail. The four fused XH headers sit in row P between the ground rail
and the fused rail. Every pin that meets a rail does so over a short bare wire, never a bridge of
tin, and a free row keeps each pin's joint clear of the other net's rail. The lights' terminals
sit at the right edge on the rails' ends. Q1 and R1 are left out, so ground runs straight onto
J-IN's negative.
"""
from layout import Layout

L = Layout("18x24", title="Power board", netlist=("model/parts/power/figures.py", "power"))
L.figure("5 V", "lighting:v_rail")
L.figure("1.3 mm", "d_rail_wire")

L.unfitted("Q1", joins=("D", "S"), why="the optional reverse-polarity switch, left out: the "
           "ground rail runs straight onto J-IN's negative")
L.unfitted("R1", why="Q1's gate resistor, left out with Q1")

# J-IN at the top edge, its leads straight down through C1 and C2 and round the corner into the
# rails, which run to the lights' terminals at the right edge
L.part("J-IN", "terminal_5mm", ["A5", "A3"], entry=(0, -1), title="J-IN", sub="the adapter",
       reversed="the board was built before the order of H20 held for screw terminals")
L.bare("A5", "I5", gauge="1.3 mm")       # 5 V down
L.bare("I5", "I24", gauge="1.3 mm")      # 5 V rail
L.bare("A3", "M3", gauge="1.3 mm")       # ground down
L.bare("M3", "M22", gauge="1.3 mm")      # ground rail
L.part("C1", "electrolytic_zlh_8x20", ["E5", "E3"])
L.part("C2", "electrolytic_zlh_8x20", ["I5", "I3"])

# the coils' outputs between the rails, latch up: 5 V wired up, ground wired down
for x, ref, sub in ((8, "J-SCOOP", "the scoop board"), (12, "J-SOL", "the coil board")):
    L.part(ref, "jst_xh", [f"K{x + 1}", f"K{x}"], front=(0, -1), title=ref, sub=sub)
    L.bare(f"K{x}", f"I{x}")
    L.bare(f"K{x + 1}", f"M{x + 1}")

# the fuse upright from the 5 V rail down to the fused rail along the bottom edge
L.part("F1", "fuse_holder_5x20", ["I20", "R20"])
L.bare("R5", "R20")

# the fused headers in row P between the ground rail and the fused rail, latch down: ground wired
# up, 5 V wired down
for x, ref, sub in ((4, "J-SERVO", "the servo board"), (8, "J-MAIN", "the motherboard"),
                    (12, "J-IR", "the IR board"), (16, "J-DISP", "the display board")):
    L.part(ref, "jst_xh", [f"P{x}", f"P{x + 1}"], front=(0, 1), title=ref, sub=sub)
    L.bare(f"P{x}", f"M{x}")
    L.bare(f"P{x + 1}", f"R{x + 1}")

# the lights' terminals at the right edge, both with 5 V above ground: J-LIGHT1 with 5 V on the 5 V
# rail's end and its ground over row K and column 22 from the ground rail's end; J-LIGHT2 with its
# ground over column 22 and row O, and its 5 V up from the 5 V rail in an insulated wire
L.part("J-LIGHT1", "terminal_5mm", ["I24", "K24"], entry=(1, 0), title="J-LIGHT1",
       sub="the ambient board")
L.part("J-LIGHT2", "terminal_5mm", ["M24", "O24"], entry=(1, 0), title="J-LIGHT2",
       sub="the playfield board")
L.bare("K22", "O22")
L.bare("K22", "K24")
L.bare("O22", "O24")
L.tin("M24", "M23")
L.wire("M23", "J23", short=True)
L.tin("J23", "I23")

L.limit("C1.+", "J-IN.1", 21, fig="place_bulk")
L.limit("C2.+", "J-IN.1", 21, fig="place_bulk")
LAYOUT = L
