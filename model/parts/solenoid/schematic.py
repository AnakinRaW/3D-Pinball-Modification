"""The solenoid boards, pin by pin. figures.py loads this file, and the perfboard layouts, the
KiCad export and the checks of docs/parts/solenoid/ read it from there.

Connector pin orders: J-COIL-TEENSY carries trigger 3 to 1 on pins 1 to 3, and J-SCOOP-TRIG
trigger 4 on its one pin. J-SENSE-TEENSY, an XH header, carries GND, 3V3 and sense 3 to 1 on pins
1 to 5. J-COIL-PWR and J-SCOOP-PWR, XH headers, carry GND on pin 1 and 5 V on pin 2. Each J-Cn
carries 5 V on pin 1 and the drain on pin 2: J-C1 to J-C3 are pin headers for the stock coils'
plugs, J-C4 on the scoop board is a screw terminal for the scoop's coil, whose wires end bare. J-M
carries shell 1 to 3 on pins 1 to 3 and the foil on pin 4.
"""
from figcheck import TEENSY_RAIL, Schematic

SCHEMATIC = Schematic()

COIL = SCHEMATIC.board("coil", "Coil board")
SCOOP = SCHEMATIC.board("scoop", "Scoop board")
COIL.part("J-COIL-TEENSY", "jst_xh", pins=3)
COIL.part("J-COIL-PWR", "jst_xh", pins=2)
COIL.part("C91", "electrolytic_esl_c3", type="KEMET ESL107M016AC3AA", value="c_c91")
COIL.part("C93", "electrolytic_zlh_8x20", type="Rubycon 16ZLH1000MEFC8X20", value="c_c93")
SCOOP.part("J-SCOOP-TRIG", "header_male", pins=1)
SCOOP.part("J-SCOOP-PWR", "jst_xh", pins=2)
SCOOP.part("C92", "electrolytic_esl_c3", type="KEMET ESL107M016AC3AA", value="c_c91")
for n in range(1, 5):
    b, cable = (COIL, f"J-COIL-TEENSY.{4 - n}") if n < 4 else (SCOOP, "J-SCOOP-TRIG.1")
    b.part(f"J-C{n}", "terminal_5mm" if n == 4 else "header_male", pins=2)
    b.part(f"Q{n}", "to220", type="IRL540N")
    b.part(f"D{n}", "diode_do41", type="1N5819")
    b.part(f"R1{n}", "resistor", value="r_gate")
    b.part(f"R2{n}", "resistor", value="r_gate_pd")
    b.net(f"TRIGGER{n}", cable, f"R1{n}.1", color="blue", label=f"TRIGGER {n}",
          teensy=f"Solenoid trigger {n}")
    b.net(f"GATE{n}", f"R1{n}.2", f"R2{n}.1", f"Q{n}.G", color="blue", label=f"GATE {n}")
    b.net(f"DRAIN{n}", f"Q{n}.D", f"D{n}.A", f"J-C{n}.2", label=f"DRAIN {n}")
COIL.net("5V", "J-COIL-PWR.2", "C91.+", "C93.+", *(f"D{n}.K" for n in range(1, 4)),
         *(f"J-C{n}.1" for n in range(1, 4)), color="red", label="5 V", rail="5V")
COIL.net("PGND", "J-COIL-PWR.1", "C91.-", "C93.-", *(f"Q{n}.S" for n in range(1, 4)),
         *(f"R2{n}.2" for n in range(1, 4)), color="black", label="GND", rail="gnd")
SCOOP.net("5V-SCOOP", "J-SCOOP-PWR.2", "C92.+", "D4.K", "J-C4.1", color="red", label="5 V",
          rail="5V")
SCOOP.net("PGND-SCOOP", "J-SCOOP-PWR.1", "C92.-", "Q4.S", "R24.2", color="black", label="GND",
          rail="gnd")

SENSE = SCHEMATIC.board("sense", "Sense board")
SENSE.part("J-SENSE-TEENSY", "jst_xh", pins=5)
SENSE.part("J-M", "pads", pins=4, title="playfield wires on the edge pads")
SENSE.part("R91", "resistor", value="r_foil")
for n in range(1, 4):
    SENSE.part(f"R4{n}", "resistor", value="r_series")
    SENSE.part(f"R3{n}", "resistor", value="r_pulldown")
    SENSE.part(f"C{n}", "ceramic_k15", type="K104K15X7RF5TL2", value="c_filter")
    SENSE.net(f"SENSE{n}", f"J-SENSE-TEENSY.{6 - n}", f"R4{n}.1", color="green",
              label=f"SENSE {n}", teensy=f"Solenoid sense {n}")
    SENSE.net(f"SHELL{n}", f"R4{n}.2", f"R3{n}.1", f"C{n}.1", f"J-M.{n}", color="green",
              label=f"SHELL {n}")
    SENSE.contact(f"J-M.{n}", "J-M.4", what=f"the ball between the foil and shell {n}")
SENSE.net("3V3", "J-SENSE-TEENSY.2", "R91.1", color="yellow", label="3V3", rail=TEENSY_RAIL)
SENSE.net("FOIL", "R91.2", "J-M.4", color="yellow", label="FOIL")
SENSE.net("GND", "J-SENSE-TEENSY.1", *(f"R3{n}.2" for n in range(1, 4)),
          *(f"C{n}.2" for n in range(1, 4)), color="black", label="GND", rail="gnd")
