"""The IR board, its isolator board, the two inlane boards and the upper sensors board, pin by pin.
figures.py loads this file, and the perfboard layouts, the KiCad export and the checks of
docs/parts/ir-reflective/ read it from there.

Channel n of sixteen takes Rn into the LED bus and R(16 + n) as its pull-down. U1 reads channels 1
to 8 on CH0 to CH7, U2 channels 9 to 16. CHANNELS names each channel's sensor, and the header takes
that name, as J-IR-EXIT for the drain component's exit sensor. The free ones wait for a sensor.

The three sensor boards from the stock machine sit on the green ramp, the blue ramp and the red ramp
behind the crocodile, so their channels carry 100 Ω. The scoop's OPB608A and the
exit's QRE1113 take 100 Ω as well.
The break beam's carrier board plugs into J-IR-BEAM.

One inlane board carries the two inlane sensors of a side. Such a pair shares one header,
J-IR-INLANE-L or J-IR-INLANE-R, and one emitter resistor of 100 Ω, R7 or R11. The upper sensors
board carries the U lane's sensor and the top lanes' three in the same way, with J-IR-TOP and R13
of 68 Ω. R8, R12 and R14 to R16 do not exist.

The isolator U3 sits on the isolator board beside the IR board, with J-IR-TEENSY, R34, R36, C3
and C4. J-IR-ISO joins the two boards. SCK, MOSI and ADC-DOUT run in two leads each, one per
converter, and the isolator board joins each pair, so the IR board never joins U1's control
lines to U2's.

Connector pin orders: J-IR-TEENSY and J-IR-ISO carry the same signal on the same pin at both ends,
so each cable runs pin n to pin n. A sensor's header carries 3V3 on pin 1, the channel on pin 2 and the LED
cathode on pin 3, the sensor board's pin order. A pair's header carries the common LED cathode on
pin 1, 3V3 on pin 2, and the channels from pin 3: 8 and 7 on J-IR-INLANE-L, 11 and 12 on
J-IR-INLANE-R. J-IR-TOP keeps the order of a single sensor, with 3V3 on pin 1, channels 13 to 16 on
pins 2 to 5 and the common LED cathode on pin 6. J-D24V5F3, the module's
socket, carries SHDN, VIN, GND and VOUT on pins 1 to 4, in the module's order. J-IR-PWR takes the
power board's 5 V, with GND on pin 1 and 5 V on pin 2, and feeds the socket's VIN contact.

A resistor drawn lying has pin 1 on its left, one drawn standing pin 1 at its top; a capacitor
has pin 1 at its supply plate.
"""
from figcheck import TEENSY_RAIL, Schematic, drives

SCHEMATIC = Schematic()

# the sensor behind each header, by its channel, and for a group on one header by the lowest one
CHANNELS = {1: "GREEN", 2: "FREE1", 3: "SCOOP", 4: "FREE2", 5: "BLUE", 6: "CROC", 7: "INLANE-L",
            9: "EXIT", 10: "BEAM", 11: "INLANE-R", 13: "TOP"}
J = {n: f"J-IR-{name}" for n, name in CHANNELS.items()}

# U3, the ISO7761F, is not in the perfboard inventory: SLLSER1H page 5, Table 4-1, pin functions
ISO_PINS = ("VCC1", "INA", "INB", "INC", "IND", "INE", "OUTF", "GND1",
            "GND2", "INF", "OUTE", "OUTD", "OUTC", "OUTB", "OUTA", "VCC2")
ISO_ROLES = ("supply", "in", "in", "in", "in", "in", "out", "gnd",
             "gnd", "in", "out", "out", "out", "out", "out", "supply")
ISO_S2 = ("ISO7761-TI.pdf (SLLSER1H) page 5, Table 4-1: OUTA to OUTE are outputs of side 2, "
          "powered from VCC2")

MAIN = SCHEMATIC.board("main", "IR board")
MAIN.part("J-IR-ISO", "header_male", pins=11)
MAIN.part("J-D24V5F3", "header_female", pins=4, title="D24V5F3 socket")
MAIN.part("J-IR-PWR", "jst_xh", pins=2)
MAIN.part("U1", "mcp3008_p", type="MCP3008")
MAIN.part("U2", "mcp3008_p", type="MCP3008")
MAIN.part("Q1", "to220", type="IRL540N")
for ref, value in (("R33", "r_gate"), ("R35", "r_gate_pd"), ("R37", "r_dout"), ("R38", "r_dout"),
                   ("R39", "r_ref")):
    MAIN.part(ref, "resistor", value=value)
for ref in ("C1", "C2"):
    MAIN.part(ref, "ceramic_k15", type="K104K15X7RF5TL2", value="c_decoupling")
MAIN.part("C5", "ceramic_fg11", type="FG11X7R1C226MRT06", value="c_entry")
MAIN.part("C6", "ceramic_fg11", type="FG11X7R1C226MRT06", value="c_ref")

# the isolator board's outputs over J-IR-ISO, one lead per converter
for sig, pin, adc in (("SCK-U1", 5, "U1.13"), ("MOSI-U1", 3, "U1.11"), ("CS-A-2", 2, "U1.10"),
                      ("SCK-U2", 11, "U2.13"), ("MOSI-U2", 9, "U2.11"), ("CS-B-2", 8, "U2.10")):
    MAIN.net(sig, f"J-IR-ISO.{pin}", adc, color="blue", label=f"{sig.rsplit('-', 1)[0]} (board)")
MAIN.net("CLOCK-2", "J-IR-ISO.7", "R33.1", color="blue", label="CLOCK (board)")
MAIN.net("GATE", "R33.2", "R35.1", "Q1.G", color="blue")
MAIN.net("DOUT-A", "J-IR-ISO.4", "R37.1", color="green", label="ADC-DOUT")
MAIN.net("DOUT-B", "J-IR-ISO.10", "R38.1", color="green", label="ADC-DOUT")
MAIN.net("DOUT-U1", "R37.2", "U1.12", color="green")
MAIN.net("DOUT-U2", "R38.2", "U2.12", color="green")

# sixteen channel positions: eight with a header each, the inlanes' four in two pairs and the U
# lane with the three top lanes in one group. PINS gives each group's pins: the LED cathode, 3V3, the channels.
PAIRS = {7: (8, 7), 11: (11, 12)}
GROUPS = {**PAIRS, 13: (13, 14, 15, 16)}
PINS = {7: (1, 2, 3, 4), 11: (1, 2, 3, 4), 13: (6, 1, 2, 3, 4, 5)}
GROUP_OF = {n: low for low, channels in GROUPS.items() for n in channels}
LED_R = {1: "r_led_sharp", 5: "r_led_sharp", 6: "r_led_sharp", 3: "r_led_opb", 9: "r_led_exit",
         7: "r_led_inlane", 11: "r_led_inlane", 13: "r_led_upper"}     # the other channels take r_led
for n in range(1, 17):
    group = GROUP_OF.get(n)
    MAIN.part(f"R{16 + n}", "resistor", value="r_pd")
    adc, ch = ("U1", n) if n <= 8 else ("U2", n - 8)
    pin = f"{J[n]}.2" if group is None else f"{J[group]}.{PINS[group][2 + GROUPS[group].index(n)]}"
    MAIN.net(f"CH{n}", f"{adc}.{ch}", f"R{16 + n}.1", pin, color="green", label=f"CH{n}")
    if n not in J:
        continue
    MAIN.part(J[n], "header_male", pins=3 if group is None else 2 + len(GROUPS[n]))
    MAIN.part(f"R{n}", "resistor", value=LED_R.get(n, "r_led"))
    MAIN.net(f"LED{n}", f"{J[n]}.{PINS[n][0] if group else 3}", f"R{n}.2", color="white")
MAIN.net("LED-BUS", *(f"R{n}.1" for n in J), "Q1.D", color="white", label="LED BUS")

# supply
MAIN.unconnected("J-D24V5F3.1", why="SHDN stays open, since the module pulls it to VIN, design.md")
MAIN.net("5V", "J-IR-PWR.2", "J-D24V5F3.2", color="red", label="5 V", rail="5V")
MAIN.net("3V3", "J-D24V5F3.4", "C5.1", "R39.1", "J-IR-ISO.6",
         *(f"{J[n]}.{PINS[n][1] if n in GROUPS else 1}" for n in J), color="yellow", label="3V3",
         rail="3V3")
MAIN.net("3V3_ADC", "R39.2", "C6.1", "C1.1", "C2.1", "U1.15", "U1.16", "U2.15", "U2.16",
         color="yellow", label="3V3_ADC", rail="3V3_ADC")
MAIN.net("GND", "J-IR-PWR.1", "J-D24V5F3.3", "J-IR-ISO.1", "Q1.S", "R35.2",
         "C1.2", "C2.2", "C5.2", "C6.2", "U1.9", "U1.14", "U2.9", "U2.14",
         *(f"R{16 + n}.2" for n in range(1, 17)), color="black", label="GND", rail="gnd")

# the two inlane boards, built alike, each at the far end of its header's cable. A
# QRE1113's pins 1 to 4 are the anode, the cathode, the collector and the emitter.
for (low, (third, fourth)), side in zip(PAIRS.items(), ("left", "right")):
    QRES = SCHEMATIC.board(f"inlane-{side}", f"Inlane {side}")
    QRES.part(J[low], "header_male_90", pins=4)
    for ref in ("U4", "U5"):
        QRES.part(ref, "qre1113", type="QRE1113")
    QRES.net(f"LED{low}", f"{J[low]}.1", "U4.2", "U5.2", color="white")
    QRES.net("3V3", f"{J[low]}.2", "U4.1", "U4.3", "U5.1", "U5.3", color="yellow", label="3V3",
             rail="3V3")
    QRES.net(f"CH{third}", f"{J[low]}.3", "U5.4", color="green", label=f"CH{third}")
    QRES.net(f"CH{fourth}", f"{J[low]}.4", "U4.4", color="green", label=f"CH{fourth}")

# the upper sensors board, U6 at the U lane and U7 to U9 at the top lanes from the left
UPPER = SCHEMATIC.board("upper-sensors", "Upper sensors")
UPPER.part(J[13], "header_male_90", pins=6)
UPPER_QRES = ("U6", "U7", "U8", "U9")
for ref in UPPER_QRES:
    UPPER.part(ref, "qre1113", type="QRE1113")
UPPER.net("LED13", f"{J[13]}.6", *(f"{ref}.2" for ref in UPPER_QRES), color="white")
UPPER.net("3V3", f"{J[13]}.1", *(f"{ref}.{pin}" for ref in UPPER_QRES for pin in (1, 3)),
         color="yellow", label="3V3", rail="3V3")
for pin, (n, ref) in enumerate(zip(GROUPS[13], UPPER_QRES), 2):
    UPPER.net(f"CH{n}", f"{J[13]}.{pin}", f"{ref}.4", color="green", label=f"CH{n}")

ISO = SCHEMATIC.board("iso", "IR isolator board")
ISO.part("J-IR-TEENSY", "header_male", pins=8)
ISO.part("J-IR-ISO", "header_male", pins=11)
ISO.part("U3", "iso7761f", type="ISO7761F", pins=ISO_PINS, roles=ISO_ROLES)
for ref, value in (("R34", "r_miso"), ("R36", "r_dout_pu")):
    ISO.part(ref, "resistor", value=value)
for ref in ("C3", "C4"):
    ISO.part(ref, "ceramic_k15", type="K104K15X7RF5TL2", value="c_decoupling")

# side 2's outputs run from VCC2, which the roles tuple cannot tell from VCC1
for pin in ("OUTA", "OUTB", "OUTC", "OUTD", "OUTE"):
    ISO.role(f"U3.{pin}", drives(f"U3 {pin}", "push-pull", rail="3V3", src=ISO_S2))

# the Teensy's side, J-IR-TEENSY to U3's side 1, each pin carrying the signal of the motherboard's
# pin of the same number
for sig, n, pin in (("SCK", 2, "INA"), ("CLOCK", 3, "INE"), ("CS-A", 4, "INC"), ("CS-B", 5, "IND"),
                    ("MOSI", 6, "INB")):
    ISO.net(sig, f"J-IR-TEENSY.{n}", f"U3.{pin}", color="blue", label=sig, teensy=sig)
ISO.net("MISO", "J-IR-TEENSY.7", "R34.1", color="green", label="MISO", teensy="MISO")
ISO.net("MISO-OUTF", "R34.2", "U3.OUTF", color="green")
ISO.net("3V3-TEENSY", "J-IR-TEENSY.8", "U3.VCC1", "C3.1", color="yellow", label="3V3",
        rail=TEENSY_RAIL)
ISO.net("GND1", "J-IR-TEENSY.1", "U3.GND1", "C3.2", color="black", label="GND", rail="gnd")

# the board's side, U3's side 2 to J-IR-ISO in two housings, each pin carrying the signal of the IR
# board's pin of the same number: pins 1 to 6 for U1's lines and the supply, pins 7 to 11 for U2's
# lines and CLOCK; SCK, MOSI and ADC-DOUT reach one pin in each
ISO.net("SCK-2", "U3.OUTA", "J-IR-ISO.5", "J-IR-ISO.11", color="blue", label="SCK (board)")
ISO.net("MOSI-2", "U3.OUTB", "J-IR-ISO.3", "J-IR-ISO.9", color="blue", label="MOSI (board)")
ISO.net("CS-A-2", "U3.OUTC", "J-IR-ISO.2", color="blue", label="CS-A (board)")
ISO.net("CS-B-2", "U3.OUTD", "J-IR-ISO.8", color="blue", label="CS-B (board)")
ISO.net("CLOCK-2", "U3.OUTE", "J-IR-ISO.7", color="blue", label="CLOCK (board)")
ISO.net("ADC-DOUT", "U3.INF", "R36.2", "J-IR-ISO.4", "J-IR-ISO.10", color="green",
        label="ADC-DOUT")
ISO.net("3V3", "J-IR-ISO.6", "U3.VCC2", "C4.1", "R36.1", color="yellow", label="3V3",
        rail="3V3")
ISO.net("GND", "J-IR-ISO.1", "U3.GND2", "C4.2", color="black", label="GND", rail="gnd")
