"""The IR board on a 30 x 42 perfboard that stands upright, column 42 at the top. The netlist is
the main board of schematic.py.

    python tools/perfboard/build.py model/parts/ir-reflective/ir-board-upright-spaced.layout.py

Both housings of J-IR-ISO stand side by side at the bottom edge, where the isolator board joins.
U1 and U2 lie across the board above them, each with its control pins straight above its housing.
The sensor headers stand along the two long edges from the bottom up, in the order of the
converters' inputs, with at least one free column between them. Each signal therefore runs along
its header's column and down into its pin without crossing another. The regulator sits at the top.
Its ground crosses the LED bus and the 3V3 rail to the left ground rail, the one insulated wire.
"""
from layout import Layout, row_name

L = Layout("30x42", title="IR board, upright, headers spaced",
           netlist=("model/parts/ir-reflective/figures.py", "main"), upright=True)
L.figure("5 V", "v_in_machine")
VARIANT = ("IR board", ["upright, spaced"])


def h(r, c):
    return f"{row_name(r)}{c}"


def run(*points):
    """Bare wire from point to point, a single step as tin."""
    for (r1, c1), (r2, c2) in zip(points, points[1:]):
        step = abs(r1 - r2) + abs(c1 - c2) == 1
        (L.tin if step else L.bare)(h(r1, c1), h(r2, c2))


# ---- the two sensor bands, one along each long edge ---------------------------------------
# Each band holds eight channels, and every header has pin 1 at its lower end. From the edge
# inward: ground, the LED bus, 3V3, the row of the resistor ends, the header. The inlane
# boards have a header of four pins on each side, and the upper sensors board has one of six.
ROWS = {False: (0, 1, 3, 5, 6), True: (29, 28, 26, 24, 23)}   # gnd, bus, v33, ends, hdr
# the lowest column of each header, by its channel, in the order of the converters' inputs
FIRST = {False: {7: 10, 6: 15, 5: 19, 4: 23, 3: 27, 2: 31, 1: 35},
         True: {9: 10, 10: 14, 11: 18, 13: 30}}
GROUP = {7: (8, 7), 11: (11, 12), 13: (13, 14, 15, 16)}   # the channels of a group's header, upward
# each header's sensor by its channel, J-IR- before it, as schematic.py's CHANNELS gives it
NAMES = {1: "GREEN", 2: "FREE1", 3: "SCOOP", 4: "FREE2", 5: "BLUE", 6: "CROC", 7: "INLANE-L",
         9: "EXIT", 10: "BEAM", 11: "INLANE-R", 13: "TOP"}
SIGNAL = {}                                  # the column of each channel's signal


def band(right):
    gnd, bus, v33, ends, hdr = ROWS[right]
    for n, c in FIRST[right].items():
        if n == 13:
            pins, led, supply = 6, c + 5, c                # pin 1 is 3V3, pin 6 the cathode
            signals = {ch: c + 1 + k for k, ch in enumerate(GROUP[n])}
        elif n in GROUP:
            pins, led, supply = 2 + len(GROUP[n]), c, c + 1
            signals = {ch: c + 2 + k for k, ch in enumerate(GROUP[n])}
        else:
            pins, led, supply = 3, c + 2, c
            signals = {n: c + 1}
        SIGNAL.update(signals)
        L.part(f"J-IR-{NAMES[n]}", "header_male", [h(hdr, c + k) for k in range(pins)],
               title=NAMES[n])
        L.part(f"R{n}", "resistor", [h(bus, led), h(ends, led)])
        L.tin(h(ends, led), h(hdr, led))
        L.bare(h(hdr, supply), h(v33, supply))
        for ch, m in signals.items():
            L.part(f"R{16 + ch}", "resistor", [h(ends, m), h(gnd, m)])
            L.tin(h(ends, m), h(hdr, m))


band(False)
band(True)

# ---- the converters side by side, control pins toward the bottom, inputs toward the top ---
CTL, CH = 10, 13                             # the columns of the control pins and of the inputs
L.part("U1", "mcp3008_p", pin1=h(14, CH), along=(0, -1))
L.part("U2", "mcp3008_p", pin1=h(22, CH), along=(0, -1))
for n, m in SIGNAL.items():
    adc, ch, row = ("U1", n, 15 - n) if n <= 8 else ("U2", n - 8, 31 - n)
    hdr = ROWS[n > 8][4]
    L.limit(f"R{16 + n}.1", f"{adc}.{ch}", 70, fig="place_channel")
    if n == 7:
        run((hdr, m), (hdr, CH + 1), (row, CH + 1), (row, CH))      # past the pin of channel 8
    elif m < CH:
        run((hdr, m), (row, m), (row, CH))                          # in under the converter's end
    else:
        run((hdr, m), (row, m), (row, CH))

# ---- the rails: ground joins at the bottom, the LED bus and 3V3 at the top -----------------
run((0, 37), (0, 2), (1, 2), (1, 1), (28, 1), (28, 2), (29, 2), (29, 34))    # ground
L.bare(h(1, 4), h(1, 42))                               # the left LED bus, from Q1 up
L.bare(h(28, 12), h(28, 42))
L.bare(h(1, 42), h(28, 42))                             # the buses joined along the top edge
L.bare(h(3, 11), h(3, 41))                              # 3V3, the left band
L.bare(h(3, 41), h(26, 41))                             # 3V3 joined below the top edge
L.bare(h(26, 41), h(26, 2))                             # 3V3, the right band
L.bare(h(26, 2), h(12, 2))                              # and along the bottom to J-IR-ISO
L.tin(h(12, 2), h(12, 3))

# ---- J-IR-ISO at the bottom edge, U1's lines straight up, then U2's -----------------------
L.piece("J-IR-ISO", "a", "header_male", [h(r, 3) for r in range(7, 13)],
        pins=[1, 2, 3, 4, 5, 6], title="J-IR-ISO", sub="U1's lines and the supply")
L.piece("J-IR-ISO", "b", "header_male", [h(r, 3) for r in range(15, 20)],
        pins=[7, 8, 9, 10, 11], title="J-IR-ISO", sub="U2's lines and CLOCK")
L.bare(h(7, 1), h(7, CTL))                              # ground to U1's DGND
for r in (8, 9, 11, 16, 17, 19):                        # CS, MOSI and SCK of each converter
    L.bare(h(r, 3), h(r, CTL))
for ref, r in (("R37", 10), ("R38", 18)):               # DOUT through its resistor
    L.bare(h(r, 3), h(r, 5))
    L.part(ref, "resistor", [h(r, 5), h(r, 9)])
    L.tin(h(r, 9), h(r, CTL))

# ---- Q1 in the bottom corner, its tab toward the bottom edge -----------------------------
L.part("Q1", "to220", [h(3, 3), h(2, 3), h(1, 3)], tab=1)
L.tin(h(1, 3), h(0, 3))                                 # the source onto ground
run((2, 3), (2, 4), (1, 4))                             # the drain onto the bus
L.part("R33", "resistor", [h(12, 4), h(6, 4)])          # over U1's lines
L.part("R35", "resistor", [h(4, 5), h(0, 5)])
run((3, 3), (4, 3), (4, 5))                             # the gate
run((4, 4), (5, 4), (6, 4))
run((15, 3), (15, 4), (12, 4))                          # CLOCK
L.limit("R33.2", "Q1.G", 10, fig="place_local")
L.limit("R35.1", "Q1.G", 10, fig="place_local")

# ---- the converters' ground and supply, under them and around U1's supply pins -------------
run((7, CTL), (7, CTL + 1), (12, CTL + 1), (12, CTL))   # U1's DGND to its AGND
run((12, CTL), (12, 8), (15, 8), (15, CTL))             # around VREF and VDD to U2's DGND
run((15, CTL), (15, CTL + 1), (20, CTL + 1), (20, CTL))     # and to U2's AGND
L.tin(h(13, CTL), h(14, CTL))                           # 3V3_ADC at both converters
run((14, CTL), (14, CTL + 2), (21, CTL + 2), (21, CTL))
L.tin(h(21, CTL), h(22, CTL))
L.part("C1", "ceramic_k15", [h(14, 9), h(14, 8)])
L.tin(h(14, 9), h(14, CTL))
L.part("C2", "ceramic_k15", [h(21, 9), h(21, 8)])
L.tin(h(21, 9), h(21, CTL))
run((20, CTL), (20, 8), (21, 8))
L.bare(h(22, 2), h(22, 4))
L.tin(h(22, 4), h(22, 5))
L.part("R39", "resistor", [h(22, 5), h(22, 9)])
L.tin(h(22, 9), h(22, CTL))
L.part("C6", "ceramic_fg11", [h(24, 9), h(24, 7)])
L.bare(h(22, 9), h(24, 9))
run((21, 8), (21, 7), (24, 7))                          # its ground, under R39
L.limit("C1.1", "U1.16", 10, fig="place_decoupling")
L.limit("C2.1", "U2.16", 10, fig="place_decoupling")
L.limit("C6.1", "U2.16", 10, fig="place_local")
L.limit("C6.1", "U1.16", 26, fig="place_c6_far")

# ---- the regulator at the top, J-IR-PWR beside it ----------------------------------------
L.part("J-D24V5F3", "header_female", [h(15, 39), h(16, 39), h(17, 39), h(18, 39)],
       title="J-D24V5F3", sub="D24V5F3 socket")
L.bare(h(18, 37), h(18, 41))                            # 3V3 from the regulator
L.part("C5", "ceramic_fg11", [h(18, 37), h(17, 37)])   # on the module's VOUT and ground
L.part("J-IR-PWR", "jst_xh", [h(11, 39), h(10, 39)], front=(1, 0), title="J-IR-PWR")
run((10, 39), (10, 40), (16, 40), (16, 39))             # 5 V to the module's VIN
L.tin(h(11, 39), h(11, 38))
L.bare(h(17, 37), h(17, 39))
L.bare(h(17, 38), h(8, 38))                             # ground, over the rails to the left one
L.tin(h(8, 38), h(7, 38))
L.wire(h(7, 38), h(0, 38))
L.tin(h(0, 38), h(0, 37))
L.limit("C5.1", "J-D24V5F3.4", 10, fig="place_local")
LAYOUT = L
