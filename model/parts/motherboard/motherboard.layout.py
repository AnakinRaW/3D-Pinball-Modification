"""The Teensy motherboard on a 30 x 42 perfboard that stands upright. The netlist is the main board
of schematic.py.

    python tools/perfboard/build.py model/parts/motherboard/motherboard.layout.py

The Teensy stands in the middle with its USB socket toward the bottom. The display's housings and
the touch controller's take the left edge beside their pins, and the IR isolator board's header
follows below them. The sense board, the coil board and the scoop's trigger take the
top edge, and the power comes in at the top right. The three housings on Wire2 sit one behind the
other on the right, on four rows that run through their pins. The amplifier takes the lower right
corner.

Ground runs along the top edge, down the right side to the amplifier, and under the Teensy to its
ground pin on the left. From there it runs down the left edge behind the display's housings to the
IR board's. The 5 V runs down the right edge and along the bottom to D1. The IR board's clock,
pulse, data lines and 3.3 V run down under the Teensy between its rows of pins, and D1 lies across
five of its lines.

The holes are named by their place on the standing board: x counts from the left edge, y from the
top edge. TOP is the row of the Teensy's upper pins.
"""
from layout import Layout, row_name

L = Layout("30x42", title="Teensy motherboard", upright=True,
           netlist=("model/parts/motherboard/figures.py", "main"))
L.figure("5 V", "lighting:v_rail")
L.figure("3.3V", "teensy-4.1:v_3v3")

TOP = 6
LEFT, RIGHT = 10, 16                       # the columns of the Teensy's pins
UP, DOWN, WEST, EAST = (1, 0), (-1, 0), (0, -1), (0, 1)   # the way a latch faces
PINS_LEFT = [33, 34, 35, 36, 37, 38, 39, 40, 41, "GND", 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23,
             "3V3", "GND2", "VIN"]
PINS_RIGHT = [32, 31, 30, 29, 28, 27, 26, 25, 24, "3V3", 12, 11, 10, 9, 8, 7, 6, 5, 4, 3, 2, 1, 0,
              "GND"]


def h(x, y):
    return f"{row_name(x)}{42 - y}"


def left(pin):
    return TOP + PINS_LEFT.index(pin)


def right(pin):
    return TOP + PINS_RIGHT.index(pin)


def run(*points):
    """Bare wire from point to point, a single step as tin."""
    for (x1, y1), (x2, y2) in zip(points, points[1:]):
        step = abs(x1 - x2) + abs(y1 - y2) == 1
        (L.tin if step else L.bare)(h(x1, y1), h(x2, y2))


def wire(*points, **opt):
    L.wire(h(*points[0]), h(*points[-1]), via=[h(*p) for p in points[1:-1]], **opt)


def column(x, y, n):
    """n holes down from (x, y)."""
    return [h(x, y + i) for i in range(n)]


L.part("A1", "teensy41", at=h(LEFT, left("VIN")), rot=0)
L.offboard("D2", "soldered onto the Teensy, from its VUSB hole to its VIN pin", key="diode_do41",
           at=[h(LEFT, left("VIN")), h(LEFT + 1, left("GND2"))])

# ---- the top edge: the sense board, the coil board, the scoop and the power ----------------
# The columns above the Teensy's card slot stay free, so the memory card slides out upward.
L.part("J-SENSE-TEENSY", "jst_xh", [h(x, 1) for x in (9, 8, 7, 6, 5)], front=UP,
       title="J-SENSE-TEENSY", sub="the sense board")
for pin, x in ((36, 5), (35, 6), (34, 7)):
    run((LEFT, left(pin)), (x, left(pin)), (x, 1))
L.part("J-COIL-TEENSY", "jst_xh", [h(x, 1) for x in (20, 19, 18)], front=UP,
       title="J-COIL-TEENSY", sub="the coil board")
L.part("J-SCOOP-TRIG", "header_male", [h(22, 1)], title="J-SCOOP-TRIG", sub="the scoop board")
for pin, x in ((31, 18), (30, 19), (29, 20), (28, 22)):
    run((RIGHT, right(pin)), (x, right(pin)), (x, 1))
L.part("J-MB-PWR", "jst_xh", [h(25, 1), h(26, 1)], front=DOWN, title="J-MB-PWR",
       sub="5 V from the power board")

# ---- ground, 5 V and 3.3 V -----------------------------------------------------------------
GND_L = left("GND")
run((LEFT, GND_L), (11, GND_L), (11, 0), (25, 0), (25, 2), (28, 2), (28, 39), (21, 39),
    (21, 36), (20, 36))
run((11, 0), (9, 0), (9, 1))
run((26, 1), (29, 1), (29, 40), (10, 40), (10, 37))             # 5 V to D1
RAIL_R = right("3V3")
run((19, RAIL_R), (14, RAIL_R), (14, 4))                        # 3.3 V under the Teensy to the top
run((14, RAIL_R), (13, RAIL_R), (13, 32), (1, 32))                # and to the IR board
run((14, 4), (14, 3))
wire((14, 3), (8, 3))                                          # over the ground to the sense board
run((8, 3), (8, 2), (8, 1))

# ---- the left edge: the display and the touch controller -------------------------------------
BL = left(37)
L.part("J-MB-DISP-A", "jst_xh", column(1, BL, 6)[::-1], front=EAST, title="J-MB-DISP-A",
       sub="the display")
for pin in (38, 39, 40, 41):
    run((LEFT, left(pin)), (1, left(pin)))
run((LEFT, BL), (8, BL))
L.part("R1", "resistor", [h(8, BL), h(4, BL)])
run((4, BL), (1, BL))
L.part("R8", "resistor", [h(3, GND_L), h(3, BL)])
run((LEFT, GND_L), (0, GND_L))

DC = left(15)
L.part("J-MB-DISP-C", "jst_xh", column(1, DC, 3), front=WEST, title="J-MB-DISP-C",
       sub="the display")
for pin in (15, 16, 17):
    run((LEFT, left(pin)), (1, left(pin)))

SDA = left(18)
L.part("J-MB-TOUCH", "jst_xh", column(1, SDA + 1, 3), front=WEST, title="J-MB-TOUCH",
       sub="the touch controller")
run((LEFT, SDA), (2, SDA), (2, SDA + 1), (1, SDA + 1))
run((LEFT, SDA + 1), (3, SDA + 1), (3, SDA + 2), (1, SDA + 2))
V3 = left("3V3")
run((LEFT, V3), (9, V3))
wire((9, V3), (4, V3), (4, SDA + 3))                            # 3.3 V over the data lines
run((4, SDA + 3), (3, SDA + 3), (1, SDA + 3))

D6 = left(20)
L.part("J-MB-DISP-B", "jst_xh", column(1, D6 + 3, 5)[::-1], front=EAST, title="J-MB-DISP-B",
       sub="the display")
for i, x in enumerate((5, 6, 7, 8)):
    run((LEFT, D6 + i), (x, D6 + i), (x, D6 + i + 3), (1, D6 + i + 3))
GND_B = D6 + 7
run((LEFT, left("GND2")), (9, left("GND2")), (9, GND_B), (0, GND_B), (0, GND_L))
run((0, GND_B), (0, 39), (1, 39))                               # ground to the IR board

# ---- the right: Wire2, the chains and the servo ------------------------------------------------
BUS = right(27)
for ref, x, n, sub in (("J-MB-ROTARY", 20, 4, "the rotary sensor"),
                       ("J-PE2-TEENSY", 23, 5, "the second port expander board"),
                       ("J-PE-TEENSY", 26, 5, "the port expander board")):
    L.part(ref, "jst_xh", column(x, BUS + 5 - n, n)[::-1], front=EAST, title=ref, sub=sub)
run((RIGHT, BUS), (26, BUS))                                    # INT
run((RIGHT, BUS + 2), (17, BUS + 2), (17, BUS + 1), (26, BUS + 1))      # SDA
run((RIGHT, BUS + 3), (18, BUS + 3), (18, BUS + 2), (26, BUS + 2))      # SCL
run((19, RAIL_R), (19, BUS + 3), (26, BUS + 3))                         # 3.3 V
run((20, BUS + 4), (28, BUS + 4))                                       # ground

CH = right(11)                             # pin 11 leaves under the Teensy, so its row is free
L.part("J-MB-LIGHT2", "header_male", column(20, CH, 3), title="J-MB-LIGHT2",
       sub="chains D to F")
L.part("J-MB-LIGHT1", "header_male", column(20, CH + 3, 3), title="J-MB-LIGHT1",
       sub="chains A to C")
for i in range(1, 6):
    run((RIGHT, CH + i), (20, CH + i))
run((RIGHT, TOP), (17, TOP))
wire((17, TOP), (17, CH))                                       # chain D from the top right pin
run((17, CH), (18, CH), (20, CH))
L.part("J-MB-SERVO", "header_male", [h(20, right(1))], title="J-MB-SERVO", sub="the servo board")
run((RIGHT, right(1)), (20, right(1)))

# ---- the lower left: the IR isolator board ---------------------------------------------------------
L.part("J-IR-TEENSY", "header_male", column(1, 32, 8)[::-1], title="J-IR-TEENSY",
       sub="the IR isolator board")
run((RIGHT, right(12)), (14, right(12)), (14, 33), (1, 33))     # MISO
run((RIGHT, right(11)), (15, right(11)), (15, 34), (1, 34))     # MOSI
run((RIGHT, right(0)), (17, right(0)), (17, 35), (1, 35))       # CS-B
run((RIGHT, right(5)), (17, right(5)), (18, right(5)))          # CS-A
wire((18, right(5)), (18, 29))                                  # over the audio and the servo
run((18, 29), (18, 30), (18, 36), (1, 36))
run((LEFT, left(14)), (11, left(14)), (11, 30), (11, 31))       # CLOCK
wire((11, 31), (11, 38), (9, 38), (9, 37), (8, 37))
run((8, 37), (7, 37), (1, 37))
run((LEFT, left(13)), (12, left(13)), (12, 30), (12, 31))       # SCK
wire((12, 31), (12, 39), (8, 39), (8, 38))
run((8, 38), (7, 38), (1, 38))

# ---- the lower right: the amplifier, and the diode ahead of the Teensy ---------------------------
# The module's speaker end faces the board's lower edge, so the speaker's plug goes in from outside.
L.part("A2", "dfr0954", at=h(26, 33), rot=180)
run((RIGHT, right(4)), (27, right(4)), (27, 36), (26, 36))      # BCLK
run((RIGHT, right(3)), (25, right(3)), (25, 35), (26, 35))      # LRC
run((RIGHT, right(2)), (24, right(2)), (24, 37), (26, 37))      # DIN
run((20, 37), (19, 37), (19, 40))                             # 5 V
L.part("R4", "resistor", [h(19, 37), h(19, 33)])
run((19, 33), (20, 33))
L.part("D1", "diode_do41", [h(LEFT, 31), h(LEFT, 37)])
run((LEFT, left("VIN")), (LEFT, 31))
LAYOUT = L
