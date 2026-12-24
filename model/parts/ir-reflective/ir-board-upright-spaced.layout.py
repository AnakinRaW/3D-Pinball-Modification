"""The IR board on a 30 x 42 perfboard that stands upright, column 42 at the top, with a free
column between the sensor headers. The netlist is
the main board of schematic.py.

    python tools/perfboard/build.py model/parts/ir-reflective/ir-board-upright-spaced.layout.py
"""
from layout import Layout, row_name

L = Layout("30x42", title="IR board, upright, headers spaced",
           netlist=("model/parts/ir-reflective/figures.py", "main"), upright=True)
L.figure("5 V", "v_in_machine")
VARIANT = ("IR board", ["upright, spaced"])


def h(r, c):
    return f"{row_name(r)}{c}"


# ---- the two sensor bands, one along each long edge ---------------------------------------
# Each band holds eight channels, and every header has pin 1 at its lower end, with at least one free
# column to the next one. From the edge inward: ground, the LED bus, 3V3, the row of the resistor
# ends, the header. The inlanes' pair boards have a header of four pins on each side,
# the left inlanes' on the left. The drain's exit takes the lowest place of the right band.
ROWS = {False: (0, 1, 3, 5, 6), True: (29, 28, 26, 24, 23)}   # gnd, bus, v33, ends, hdr
# the lowest column of each header, by its channel, in the order of the converter's inputs
FIRST = {False: {7: 6, 6: 13, 5: 18, 4: 22, 3: 26, 2: 30, 1: 34},
         True: {9: 6, 10: 10, 11: 17, 12: 24, 14: 30, 15: 34, 16: 38}}
PAIR = {7: (8, 7), 12: (12, 13)}             # the channels on pins 3 and 4 of a pair's header
# each header's sensor by its channel, J-IR- before it, as schematic.py's CHANNELS gives it
NAMES = {1: "GREEN", 2: "FREE1", 3: "SCOOP", 4: "FREE2", 5: "ORBIT", 6: "BLUE", 7: "INLANE-L",
         9: "EXIT", 10: "BEAM", 11: "CROC", 12: "INLANE-R", 14: "TOP1", 15: "TOP2", 16: "TOP3"}
SIGNAL = {}                                  # the column of each channel's signal


def band(right):
    gnd, bus, v33, ends, hdr = ROWS[right]
    for n, c in FIRST[right].items():
        if n in PAIR:
            pins, led, supply = 4, c, c + 1
            signals = dict(zip(PAIR[n], (c + 2, c + 3)))
        else:
            pins, led, supply = 3, c + 2, c
            signals = {n: c + 1}
        SIGNAL.update(signals)
        L.part(f"J-IR-{NAMES[n]}", "header_male", [h(hdr, c + k) for k in range(pins)], title=NAMES[n])
        L.part(f"R{n}", "resistor", [h(bus, led), h(ends, led)])
        L.tin(h(ends, led), h(hdr, led))
        L.bare(h(hdr, supply), h(v33, supply))
        for ch, m in signals.items():
            L.part(f"R{16 + ch}", "resistor", [h(ends, m), h(gnd, m)])
            L.tin(h(ends, m), h(hdr, m))


band(False)
band(True)

# ---- the converters in the middle, their control pins on row O ---------------------------
p, q = 16, 26
L.part("U1", "mcp3008_p", pin1=h(11, p + 7), along=(-1, 0))
L.part("U2", "mcp3008_p", pin1=h(17, q), along=(1, 0))

# lanes: each signal along its header's column, then along a separate row to its pin's column,
# and into the pin; the lanes nearest the converter serve the farthest headers. None marks a
# header pin level with its converter pin. Channel 9 has no row left and takes an insulated wire.
LANE = {False: {8: 9, 7: 8, 6: 7, 5: None, 4: 7, 3: 8, 2: 9, 1: 10},
        True: {10: 19, 11: 20, 12: 21, 13: 22, 14: None, 15: 20, 16: 19}}
for right in (False, True):
    hdr = ROWS[right][4]
    for k in range(8):
        n = 9 + k if right else 8 - k
        m = SIGNAL[n]
        y, pin_row, adc, ch = (q + k, 17, "U2", n - 8) if right else (p + k, 11, "U1", n)
        L.limit(f"R{16 + n}.1", f"{adc}.{ch}", 70, fig="place_channel")
        if n not in LANE[right]:
            continue
        x = LANE[right][n]
        if x is None:
            L.bare(h(hdr, m), h(pin_row, m))
            continue
        L.bare(h(hdr, m), h(x, m))
        L.bare(h(x, m), h(x, y))
        L.bare(h(x, y), h(pin_row, y))
L.tin(h(23, 7), h(22, 7))
L.wire(h(22, 7), h(18, 26), via=[h(22, 26)])           # channel 9
L.tin(h(18, 26), h(17, 26))


# ---- the rails: ground joins at the bottom, the LED bus and 3V3 at the top -----------------
L.bare(h(0, 2), h(0, 35))                               # ground along the left edge
L.tin(h(0, 2), h(1, 2))
L.tin(h(1, 2), h(1, 1))
L.bare(h(1, 1), h(28, 1))                               # ground along the bottom edge
L.tin(h(28, 1), h(28, 2))
L.tin(h(28, 2), h(29, 2))
L.bare(h(29, 2), h(29, 39))                             # ground along the right edge
L.bare(h(1, 4), h(1, 42))                               # the left LED bus, from Q1 up
L.bare(h(28, 8), h(28, 42))
L.bare(h(1, 42), h(28, 42))                             # the buses joined along the top edge
L.bare(h(3, 7), h(3, 41))                               # 3V3, the left band
L.bare(h(26, 3), h(26, 41))                             # 3V3, the right band, from J-IR-ISO up
L.bare(h(3, 41), h(26, 41))                             # 3V3 joined below the top edge

# ---- Q1 in the bottom corner, its tab toward the bottom edge -----------------------------
L.part("Q1", "to220", [h(3, 3), h(2, 3), h(1, 3)], tab=1)
L.tin(h(1, 3), h(0, 3))                                 # the source onto ground
L.tin(h(2, 3), h(2, 4))                                 # the drain onto the bus
L.tin(h(2, 4), h(1, 4))
L.tin(h(3, 3), h(4, 3))                                 # the gate
L.bare(h(4, 3), h(4, 5))
L.part("R35", "resistor", [h(4, 5), h(0, 5)])
L.part("R33", "resistor", [h(9, 5), h(5, 5)])
L.tin(h(5, 5), h(4, 5))
L.bare(h(9, 2), h(9, 5))                                # CLOCK from J-IR-ISO
L.limit("R33.2", "Q1.G", 10, fig="place_local")
L.limit("R35.1", "Q1.G", 10, fig="place_local")

# ---- J-IR-ISO at the bottom edge, U2's lines on the left, U1's on the right ---------------
L.piece("J-IR-ISO", "b", "header_male", [h(r, 2) for r in range(9, 14)],
        pins=[7, 8, 9, 10, 11], title="J-IR-ISO", sub="U2's lines and CLOCK")
L.piece("J-IR-ISO", "a", "header_male", [h(r, 2) for r in range(14, 20)],
        pins=[1, 2, 3, 4, 5, 6], title="J-IR-ISO", sub="U1's lines and the supply")
# U1: DGND 16, CS 17, DIN 18, DOUT 19, CLK 20, AGND 21, VREF 22, VDD 23
# U2: VDD 26, VREF 27, AGND 28, CLK 29, DOUT 30, DIN 31, CS 32, DGND 33
L.bare(h(14, 16), h(14, 2))                             # U1's DGND to pin 1
L.tin(h(14, 2), h(14, 1))
L.bare(h(14, 17), h(15, 17))
L.bare(h(15, 17), h(15, 2))                             # CS-A
L.bare(h(14, 18), h(16, 18))
L.bare(h(16, 18), h(16, 2))                             # MOSI
L.bare(h(14, 19), h(17, 19))
L.bare(h(17, 19), h(17, 10))
L.part("R37", "resistor", [h(17, 6), h(17, 10)])
L.bare(h(17, 6), h(17, 2))                              # DOUT-A
L.bare(h(14, 20), h(18, 20))
L.bare(h(18, 20), h(18, 2))                             # SCK
L.bare(h(26, 3), h(19, 3))                              # 3V3 to pin 6
L.tin(h(19, 3), h(19, 2))
L.bare(h(14, 29), h(13, 29))
L.bare(h(13, 29), h(13, 2))                             # SCK-U2, through U1
L.bare(h(14, 30), h(12, 30))
L.bare(h(12, 30), h(12, 10))
L.part("R38", "resistor", [h(12, 6), h(12, 10)])
L.bare(h(12, 6), h(12, 2))                              # DOUT-B, through U1
L.tin(h(14, 31), h(13, 31))
L.tin(h(13, 31), h(12, 31))
L.wire(h(12, 31), h(11, 3), via=[h(12, 33), h(4, 33), h(4, 11), h(11, 11)])   # MOSI-U2
L.tin(h(11, 3), h(11, 2))
L.tin(h(14, 32), h(13, 32))
L.wire(h(13, 32), h(10, 3), via=[h(13, 37), h(2, 37), h(2, 10), h(10, 10)])   # CS-B
L.tin(h(10, 3), h(10, 2))

# ---- the converters' supply and its capacitors between them ------------------------------
L.bare(h(14, 22), h(14, 24))                            # 3V3_ADC across both converters
L.tin(h(14, 24), h(14, 25))
L.tin(h(14, 25), h(14, 26))
L.bare(h(14, 26), h(14, 27))
L.part("C1", "ceramic_k15", [h(15, 22), h(16, 22)])
L.part("C2", "ceramic_k15", [h(16, 24), h(15, 24)])
L.part("C6", "ceramic_fg11", [h(17, 24), h(18, 24)])
L.tin(h(14, 22), h(15, 22))
L.tin(h(14, 23), h(15, 23))
L.tin(h(15, 23), h(16, 23))
L.tin(h(16, 23), h(16, 24))
L.tin(h(16, 24), h(17, 24))
L.bare(h(14, 21), h(18, 21))                            # U1's AGND and the capacitors' ground
L.tin(h(16, 21), h(16, 22))
L.bare(h(18, 21), h(18, 25))
L.bare(h(18, 25), h(15, 25))
L.tin(h(15, 24), h(15, 25))
L.bare(h(15, 25), h(15, 40))                            # ground through U2 to the regulator
L.tin(h(14, 28), h(15, 28))
L.tin(h(14, 33), h(15, 33))
L.limit("C1.1", "U1.16", 10, fig="place_decoupling")
L.limit("C2.1", "U2.16", 10, fig="place_decoupling")
L.limit("C6.1", "U1.16", 10, fig="place_local")
L.limit("C6.1", "U2.16", 10, fig="place_local")
L.tin(h(17, 22), h(17, 21))
L.wire(h(17, 22), h(21, 2), via=[h(21, 22)])           # the converters' ground to the edge
L.tin(h(21, 2), h(21, 1))

# ---- J-IR-PWR at the top, the regulator below it -----------------------------------------
L.part("J-IR-PWR", "jst_xh", [h(15, 40), h(14, 40)], front=(1, 0), title="J-IR-PWR")
L.part("J-D24V5F3", "header_female", [h(13, 38), h(14, 38), h(15, 38), h(16, 38)],
       title="J-D24V5F3", sub="D24V5F3 socket")
L.bare(h(14, 40), h(14, 38))                            # 5 V down to the module's VIN
L.part("C5", "ceramic_fg11", [h(16, 36), h(15, 36)])   # its ground lead on the trunk
L.bare(h(16, 36), h(16, 41))                            # VOUT up onto 3V3
L.part("R39", "resistor", [h(18, 39), h(18, 35)])
L.tin(h(18, 39), h(17, 39))
L.tin(h(17, 39), h(16, 39))
L.limit("C5.1", "J-D24V5F3.4", 10, fig="place_local")
L.limit("R39.1", "J-D24V5F3.4", 10, fig="place_local")
L.tin(h(18, 35), h(17, 35))
L.wire(h(17, 35), h(14, 25), via=[h(11, 35), h(11, 25)])          # 3V3_ADC from R39
LAYOUT = L
