"""The IR board on a 30 x 42 perfboard. The netlist is the main board of schematic.py.

    python tools/perfboard/build.py model/parts/ir-reflective/ir-board.layout.py
"""
from layout import Layout, row_name

L = Layout("30x42", title="IR board",
           netlist=("model/parts/ir-reflective/figures.py", "main"))
L.figure("5 V", "v_in_machine")
VARIANT = ("IR board", ["lying"])


def h(r, c):
    return f"{row_name(r)}{c}"


def mirror(c, right):
    return 43 - c if right else c


# ---- the two sensor bands, one along each short edge ------------------------------------
# Each band holds eight channels, and every header has pin 1 at its lower end. From the edge
# inward: the LED bus, ground, 3V3, the row of the resistor ends, the header. Each 220 ohm lies from the bus to its LED pin
# across ground and 3V3; each 4.7 kohm lies beside it, from ground to its signal pin across
# 3V3. The left band sits one row lower than the right one, so the converters' supply pins
# come close enough for C6.
# The two inlane boards have a header of four pins, the left one in the left band, and
# the upper sensors board of the U lane and the top lanes has one of six. The
# drain's exit takes the lowest place of the right band.
TOP = {False: {1: 2, 2: 5, 3: 9, 4: 12, 5: 16, 6: 20, 7: 25},          # each header's top row,
       True: {13: 8, 11: 15, 10: 21, 9: 25}}     # by its channel
GROUP = {7: (8, 7), 11: (11, 12), 13: (13, 14, 15, 16)}   # the channels of a group's header, upward
# each header's sensor by its channel, J-IR- before it, as schematic.py's CHANNELS gives it
NAMES = {1: "GREEN", 2: "FREE1", 3: "SCOOP", 4: "FREE2", 5: "BLUE", 6: "CROC", 7: "INLANE-L",
         9: "EXIT", 10: "BEAM", 11: "INLANE-R", 13: "TOP"}
SIGNAL = {}                                 # the row of each channel's signal


def pin_row(n):
    return 11 + n if n <= 8 else 25 - n     # U1 with pin 1 on top, U2 with pin 1 at the bottom


def band(right):
    bus, gnd, v33, ends, hdr = (mirror(c, right) for c in (1, 3, 5, 7, 8))
    for n, r in TOP[right].items():
        if n == 13:
            last, led, supply = r + 5, r, r + 5          # pin 1 is 3V3, pin 6 the cathode
            signals = {ch: supply - 1 - k for k, ch in enumerate(GROUP[n])}
        elif n in GROUP:
            last = led = r + 1 + len(GROUP[n])
            supply = led - 1
            signals = {ch: led - 2 - k for k, ch in enumerate(GROUP[n])}
        else:
            last, led, supply = r + 2, r, r + 2
            signals = {n: r + 1}
        SIGNAL.update(signals)
        L.part(f"J-IR-{NAMES[n]}", "header_male", [h(k, hdr) for k in range(last, r - 1, -1)],
               title=NAMES[n])
        L.part(f"R{n}", "resistor", [h(led, bus), h(led, ends)])
        L.tin(h(led, ends), h(led, hdr))
        L.bare(h(supply, hdr), h(supply, v33))
        for ch, m in signals.items():
            L.part(f"R{16 + ch}", "resistor", [h(m, ends), h(m, gnd)])
            L.tin(h(m, ends), h(m, hdr))
    L.bare(h(1, bus), h(28 if not right else 27, bus))   # the LED bus in the outer column
    L.bare(h(1 if not right else 9, gnd), h(27 if not right else 28, gnd))
    L.bare(h(4 if not right else 13, v33), h(29, v33))                   # 3V3, down to the bottom edge


band(False)
band(True)
L.bare(h(0, 2), h(0, 41))                               # the LED bus along the top edge
L.tin(h(1, 1), h(1, 2))                                 # the bands' buses onto it, past the corners
L.tin(h(1, 2), h(0, 2))
L.tin(h(1, 42), h(1, 41))
L.tin(h(1, 41), h(0, 41))
L.bare(h(29, 5), h(29, 38))                             # 3V3 along the bottom edge

# ---- the converters, their control pins facing each other --------------------------------
L.part("U1", "mcp3008_p", pin1=h(12, 16), along=(0, 1))
L.part("U2", "mcp3008_p", pin1=h(16, 28), along=(0, -1))

# lanes: each signal along its header row, then along a separate column to its pin row, and
# into the pin; the inner lanes turn first
TURN = {False: {4: 9, 3: 11, 2: 13, 1: 15, 5: 10, 6: 12, 7: 14, 8: 15},
        True: {13: 35, 14: 35, 15: 35, 16: 35, 12: 33, 11: 32, 10: 31, 9: 30}}
for right, pin_col in ((False, 16), (True, 28)):
    hdr = mirror(8, right)
    for n, x in TURN[right].items():
        m, y = SIGNAL[n], pin_row(n)
        if x != hdr:
            L.bare(h(m, hdr), h(m, x))
        if y != m:
            L.bare(h(m, x), h(y, x))
        L.bare(h(y, x), h(y, pin_col))
        adc, ch = ("U1", n) if not right else ("U2", n - 8)
        L.limit(f"R{16 + n}.1", f"{adc}.{ch}", 70, fig="place_channel")


# ---- top: the LED switch and its gate resistors ------------------------------------------
L.bare(h(1, 3), h(1, 27))                               # ground along row B from the left band
L.part("Q1", "to220", [h(1, 29), h(1, 28), h(1, 27)], tab=1)
L.tin(h(0, 28), h(1, 28))                               # drain onto the LED bus
L.bare(h(1, 29), h(3, 29))                              # the gate down past Q1's body
L.part("R35", "resistor", [h(3, 29), h(7, 29)])
L.tin(h(3, 29), h(3, 28))
L.part("R33", "resistor", [h(3, 24), h(3, 28)])
L.bare(h(1, 27), h(28, 27))                             # ground from Q1's source down to J-IR-PWR
L.tin(h(7, 29), h(7, 28))                               # R35's ground lead onto the trunk
L.tin(h(7, 28), h(7, 27))
L.tin(h(9, 25), h(9, 26))                               # U2's DGND onto the trunk
L.tin(h(9, 26), h(9, 27))


L.limit("R33.2", "Q1.G", 10, fig="place_local")
L.limit("R35.1", "Q1.G", 10, fig="place_local")

# ---- the converters' supply: 3V3_ADC along column 19 to U1, C6 between the two VDD pins ---
L.bare(h(6, 19), h(12, 19))
L.tin(h(12, 19), h(13, 19))
L.part("C1", "ceramic_k15", [h(10, 19), h(10, 18)])
L.tin(h(10, 18), h(10, 17))
L.bare(h(1, 17), h(19, 17))                             # ground from row B down under U1
L.bare(h(14, 17), h(14, 19))
L.tin(h(19, 19), h(19, 18))
L.tin(h(19, 18), h(19, 17))
L.part("C6", "ceramic_fg11", [h(14, 22), h(14, 21)])
L.tin(h(14, 19), h(14, 20))
L.tin(h(14, 20), h(14, 21))
L.tin(h(14, 22), h(14, 23))
L.tin(h(14, 23), h(14, 24))
L.tin(h(15, 24), h(15, 25))
L.tin(h(15, 25), h(16, 25))
L.part("C2", "ceramic_k15", [h(17, 25), h(18, 25)])
L.tin(h(17, 24), h(17, 25))
# U2's AGND and C2 tinned across onto the ground trunk under the socket; DGND takes row 7
L.tin(h(18, 25), h(18, 26))
L.tin(h(18, 26), h(18, 27))
L.tin(h(14, 25), h(14, 26))
L.tin(h(14, 26), h(14, 27))
L.limit("C1.1", "U1.16", 10, fig="place_decoupling")
L.limit("C2.1", "U2.16", 10, fig="place_decoupling")
L.limit("C6.1", "U1.16", 10, fig="place_local")
L.limit("C6.1", "U2.16", 10, fig="place_local")

# ---- U1's lines down to the first housing of J-IR-ISO, DOUT through R37 -----------------
L.bare(h(18, 19), h(18, 20))
L.bare(h(18, 20), h(28, 20))                            # CS-A
L.bare(h(17, 19), h(17, 21))
L.bare(h(17, 21), h(28, 21))                            # MOSI
L.bare(h(16, 19), h(16, 22))
L.part("R37", "resistor", [h(20, 22), h(16, 22)])
L.bare(h(20, 22), h(28, 22))
L.bare(h(15, 19), h(15, 23))
L.bare(h(15, 23), h(28, 23))                            # SCK
L.piece("J-IR-ISO", "a", "header_male", [h(28, c) for c in range(19, 25)],
        pins=[1, 2, 3, 4, 5, 6], title="J-IR-ISO", sub="U1's lines and the supply")
L.bare(h(19, 17), h(28, 17))                            # ground down to the housing
L.tin(h(28, 17), h(28, 18))
L.tin(h(28, 18), h(28, 19))
L.tin(h(28, 24), h(29, 24))                             # 3V3 from the rail along the edge

# ---- U2's lines up to the second housing, DOUT through R38 ------------------------------
L.bare(h(10, 25), h(10, 24))
L.bare(h(10, 24), h(7, 24))                             # CS-B
L.bare(h(11, 25), h(11, 23))
L.bare(h(11, 23), h(7, 23))                             # MOSI
L.bare(h(12, 25), h(12, 22))
L.part("R38", "resistor", [h(8, 22), h(12, 22)])
L.tin(h(8, 22), h(7, 22))
L.bare(h(13, 25), h(13, 21))
L.bare(h(13, 21), h(7, 21))                             # SCK
L.piece("J-IR-ISO", "b", "header_male", [h(7, c) for c in range(21, 26)],
        pins=[11, 10, 9, 8, 7], title="J-IR-ISO", sub="U2's lines and CLOCK")
L.bare(h(7, 25), h(4, 25))                              # CLOCK up to R33
L.tin(h(4, 25), h(4, 24))
L.tin(h(4, 24), h(3, 24))

# ---- the regulator above J-IR-PWR, C5 and R39 at its VOUT ---------------------------------
L.part("J-D24V5F3", "header_female", [h(25, 25), h(25, 26), h(25, 27), h(25, 28)],
       title="J-D24V5F3", sub="D24V5F3 socket")        # its GND on the ground trunk
L.bare(h(25, 28), h(29, 28))                            # VOUT down to the 3V3 rail
L.part("C5", "ceramic_fg11", [h(23, 28), h(23, 27)])   # its ground lead on the trunk
L.tin(h(23, 28), h(24, 28))
L.tin(h(24, 28), h(25, 28))
L.part("R39", "resistor", [h(26, 28), h(26, 24)])
L.bare(h(14, 24), h(26, 24))                            # 3V3_ADC up to C6 and U2
L.part("J-IR-PWR", "jst_xh", [h(28, 27), h(28, 26)], front=(0, -1), title="J-IR-PWR")
L.bare(h(25, 26), h(28, 26))                            # 5 V from J-IR-PWR up to the module's VIN
L.limit("C5.1", "J-D24V5F3.4", 10, fig="place_local")

# ---- insulated wires ---------------------------------------------------------------------
L.tin(h(28, 39), h(28, 40))
L.wire(h(28, 39), h(22, 28), via=[h(28, 31), h(22, 31)])   # the right band's ground to the trunk
L.tin(h(22, 28), h(22, 27))
L.tin(h(6, 19), h(6, 20))
L.wire(h(6, 20), h(16, 26), via=[h(6, 26)])             # 3V3_ADC from U1 above J-IR-ISO/b to U2
L.tin(h(16, 26), h(16, 25))
LAYOUT = L
