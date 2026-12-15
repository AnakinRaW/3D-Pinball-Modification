"""The Teensy motherboard and the port expander boards, pin by pin. figures.py loads this file.
Every part on a board is listed by the subsystem it serves, and its value is that subsystem's
figure.

Connector pin orders: every housing counts its pins along its row, and an XH header carries GND
on pin 1. J-MB-PWR carries GND on pin 1 and 5 V on pin 2. J-IR-TEENSY carries GND, SCK, CLOCK,
CS-A and CS-B on pins 1 to 5 in one housing and MOSI, MISO and 3V3 on pins 6 to 8 in the other.
Its isolator board end orders them differently, as design.md's J-IR-TEENSY table gives. J-COIL-TEENSY
carries trigger 3 to 1 on pins 1 to 3, as the coil board's end does. J-SCOOP-TRIG and J-SENSE-TEENSY mate pin for pin with the headers of the same name
on the solenoid boards, J-SENSE-TEENSY with GND, 3V3 and sense 3 to 1 on pins 1 to 5.
J-MB-AMBIENT carries chains A to C and J-MB-PLAYFIELD chains D to F on pins 1 to 3. J-MB-TOUCH
carries SDA, SCL and 3V3 on pins 1 to 3. The display's bus takes three housings, each beside the
Teensy pins it serves. J-MB-DISP-A carries GND, D1, D0, D3, D2 and WR on pins 1 to 6, J-MB-DISP-B
the backlight line, D/C, CS, D7 and D6 on pins 1 to 5, and J-MB-DISP-C GND, D4 and D5 on pins 1
to 3.
J-PE-TEENSY joins the motherboard to the port expander board and carries GND, 3V3, SCL, SDA and
INT on pins 1 to 5, pin for pin at both ends.
J-PE2-TEENSY carries them the same way to the second port expander board. J-PE2-FLIPPER carries
E-9, GND, E-10 and GND on pins 1 to 4, a GND beside each flipper button's input. J-MB-ROTARY
carries GND, 3V3, SCL and SDA on pins 1 to 4. J-PE-STORE carries the wall foil's GND, E-1 and E-2 on pins 1 to 3.
J-PE-SWITCH carries the toggle switch's E-3 on pin 1 and its GND on pin 2. J-PE-STANDUP carries
E-4, GND, E-5 and GND on pins 1 to 4, a GND beside each stand-up target's input, and J-PE-BELLS
carries E-6, GND, E-7 and GND the same way for the two bells. J-PE-SPARE carries the free E-8 on
pin 1 and a GND on pin 2. J-PE2-SPARE carries the free E-11 to E-16 on its odd pins 1 to 11, each
with a GND on the even pin after it. J-MB-EMITTER carries GND on pin 1
and the feed behind R2 on pin 2, J-MB-RECEIVER GND on pin 1 and the receiver's output on pin 2.
J-MB-SERVO carries the servo board's signal on a single Dupont pin.
"""
from figcheck import TEENSY_RAIL, Schematic

SCHEMATIC = Schematic()

MB = SCHEMATIC.board("main", "Teensy motherboard")
MB.part("A1", "teensy41", type="Teensy 4.1")
MB.part("A2", "dfr0954", type="DFR0954", listed_in="audio")
MB.part("D1", "diode_do41", type="1N5819", listed_in="power")
MB.part("D2", "diode_do41", type="1N5819", listed_in="power")
MB.part("R1", "resistor", value="r_b", listed_in="display")
MB.part("R2", "resistor", value="r_e", listed_in="break-beam")
MB.part("R3", "resistor", value="r_pu", listed_in="break-beam")
MB.part("R4", "resistor", value="r_gain", listed_in="audio")
MB.part("R8", "resistor", value="r_pd_b", listed_in="display")

MB.part("J-MB-PWR", "jst_xh", pins=2)
MB.part("J-MB-SERVO", "header_male", pins=1)
MB.part("J-MB-AMBIENT", "header_male", pins=3)
MB.part("J-MB-PLAYFIELD", "header_male", pins=3)
MB.part("J-MB-TOUCH", "jst_xh", pins=3)
MB.part("J-MB-DISP-A", "jst_xh", pins=6)
MB.part("J-MB-DISP-B", "jst_xh", pins=5)
MB.part("J-MB-DISP-C", "jst_xh", pins=3)
MB.part("J-IR-TEENSY", "jst_xh", pins=8)
MB.part("J-COIL-TEENSY", "jst_xh", pins=3)
MB.part("J-SCOOP-TRIG", "header_male", pins=1)
MB.part("J-SENSE-TEENSY", "jst_xh", pins=5)
MB.part("J-PE-TEENSY", "jst_xh", pins=5)
MB.part("J-PE2-TEENSY", "jst_xh", pins=5)
MB.part("J-MB-ROTARY", "jst_xh", pins=4)
MB.part("J-MB-EMITTER", "jst_xh", pins=2)
MB.part("J-MB-RECEIVER", "jst_xh", pins=2)

# -- supply -------------------------------------------------------------------------------------
MB.net("5V", "J-MB-PWR.2", "D1.A", "A2.VCC#2", "R4.1", color="red", label="5 V", rail="5V")
MB.net("VIN", "D1.K", "D2.K", "A1.Vin", "R2.1", color="red", label="VIN", rail="VIN")
MB.net("GND", "J-MB-PWR.1", "A1.GND", "A1.GND#2", "A1.GND#3", "A2.GND", "J-MB-DISP-A.1",
       "J-MB-DISP-C.1", "J-IR-TEENSY.1", "J-SENSE-TEENSY.1", "J-PE-TEENSY.1", "J-PE2-TEENSY.1",
       "J-MB-ROTARY.1",
       "J-MB-EMITTER.1", "J-MB-RECEIVER.1", "R8.1", color="black", label="GND", rail="gnd")
MB.net("3V3", "R3.2", "J-MB-TOUCH.3", "J-IR-TEENSY.8", "J-SENSE-TEENSY.2", "J-PE-TEENSY.2",
       "J-PE2-TEENSY.2", "J-MB-ROTARY.2",
       "A1.3.3V", "A1.3.3V#2", color="yellow", label="3V3", rail=TEENSY_RAIL)
MB.unconnected("D2.A", why="D2 is soldered onto the Teensy, from its VUSB hole, which the "
               "inventory's teensy41 entry does not hold among its pins, to its VIN pin")

# -- servo --------------------------------------------------------------------------------------
MB.net("SERVO", "A1.0", "J-MB-SERVO.1", color="blue", label="servo", teensy="Servo signal")

# -- audio --------------------------------------------------------------------------------------
MB.net("GAIN", "R4.2", "A2.GAIN", color="red", label="GAIN")
for pin, name in ((2, "DIN"), (3, "LRC"), (4, "BCLK")):
    MB.net(name, f"A1.{pin}", f"A2.{name}", color="blue", label=name,
           teensy=f"{name} to the DFR0954")
MB.unconnected("A1.33", why="MCLK, which I2S2 drives and the DFR0954 does not take, "
               "docs/pin-assignment.md")
MB.unconnected("A2.SD", why="the module pulls SD up itself, which plays the left channel, "
               "DFR0954-DFRobot-schematic.pdf")
MB.unconnected("A2.NC", why="NC on the module, DFR0954-DFRobot-schematic.pdf")
MB.unconnected("A2.SPK+", "A2.SPK-", why="the stock speaker's plug goes into the module's "
               "speaker socket, which carries SPK+ and SPK-")
MB.unconnected("A2.VCC", "A2.GND#2", why="the module joins its two VCC pins and its two GND "
               "pins, DFR0954-DFRobot-schematic.pdf")

# -- lighting -----------------------------------------------------------------------------------
for i, (chain, pin) in enumerate(zip("ABCDEF", (32, 6, 7, 8, 9, 10))):
    conn = "J-MB-AMBIENT" if i < 3 else "J-MB-PLAYFIELD"
    MB.net(f"CHAIN{chain}", f"A1.{pin}", f"{conn}.{i % 3 + 1}", color="blue",
           label=f"chain {chain}", teensy=f"LED chain {chain}")

# -- IR sensing ---------------------------------------------------------------------------------
for pin, sig, n, color in ((13, "SCK", 2, "blue"), (11, "MOSI", 6, "blue"),
                           (15, "CS-A", 4, "blue"), (16, "CS-B", 5, "blue"),
                           (14, "CLOCK", 3, "blue"), (12, "MISO", 7, "green")):
    MB.net(sig, f"A1.{pin}", f"J-IR-TEENSY.{n}", color=color, label=sig, teensy=sig)

# -- display ------------------------------------------------------------------------------------
for pin, sig, n in ((23, "D1", "A.2"), (22, "D0", "A.3"), (21, "D3", "A.4"), (20, "D2", "A.5"),
                    (17, "WR", "A.6"), (29, "D/C", "B.2"), (28, "CS", "B.3"), (27, "D7", "B.4"),
                    (26, "D6", "B.5"), (38, "D4", "C.2"), (39, "D5", "C.3")):
    MB.net(f"DISP-{sig.replace('/', '')}", f"A1.{pin}", f"J-MB-DISP-{n}", color="blue",
           label=sig, teensy=f"{sig} to the display" if sig != "CS" else
           "CS to the display controller")
MB.net("BACKLIGHT", "A1.5", "R1.1", color="blue", label="backlight", teensy="Backlight")
MB.net("BACKLIGHT-R1", "R1.2", "R8.2", "J-MB-DISP-B.1", color="blue", label="backlight")
MB.net("TOUCH-SCL", "A1.24", "J-MB-TOUCH.2", color="white", label="SCL",
       teensy="SCL to the touch controller")
MB.net("TOUCH-SDA", "A1.25", "J-MB-TOUCH.1", color="white", label="SDA",
       teensy="SDA to the touch controller")

# -- Wire: the rotary sensor, and over J-PE-TEENSY and J-PE2-TEENSY the two port expander boards ------
MB.net("SDA", "A1.18", "J-PE-TEENSY.4", "J-PE2-TEENSY.4", "J-MB-ROTARY.4", color="white",
       label="SDA", teensy="SDA on Wire")
MB.net("SCL", "A1.19", "J-PE-TEENSY.3", "J-PE2-TEENSY.3", "J-MB-ROTARY.3", color="white",
       label="SCL", teensy="SCL on Wire")
MB.net("INT", "A1.1", "J-PE-TEENSY.5", "J-PE2-TEENSY.5", color="green", label="INT",
       teensy="Interrupt from the port expander")

# -- solenoids ----------------------------------------------------------------------------------
for n, pin in ((1, 41), (2, 40), (3, 37), (4, 30)):
    MB.net(f"TRIGGER{n}", f"A1.{pin}", f"J-COIL-TEENSY.{4 - n}" if n < 4 else "J-SCOOP-TRIG.1",
           color="blue", label=f"trigger {n}", teensy=f"Solenoid trigger {n}")
for n, pin in ((1, 36), (2, 35), (3, 34)):
    MB.net(f"SENSE{n}", f"A1.{pin}", f"J-SENSE-TEENSY.{6 - n}", color="green",
           label=f"sense {n}", teensy=f"Solenoid sense {n}")

# -- break beam ---------------------------------------------------------------------------------
MB.net("FEED", "R2.2", "J-MB-EMITTER.2", color="red", label="feed")
MB.net("RECEIVER", "A1.31", "R3.1", "J-MB-RECEIVER.2", color="green", label="receiver",
       teensy="Receiver output of the ball drain gate")

# -- the port expanders, one board each ---------------------------------------------------------
# U1 at the address 0x20 reads the contacts, U2 at 0x21 the flipper buttons. Each board has a cable
# to the motherboard.


def contacts_chip(b):
    """U1 with C1, the bus pull-ups R5 and R6, the INT pull-up R7 and the contacts' headers on
    board b. Returns the pins it puts on GND, 3V3, SCL, SDA and INT."""
    b.part("U1", "mcp23008_p", type="MCP23008-E/P", listed_in="port-expander")
    b.part("R5", "resistor", value="r_pu_board", listed_in="port-expander")
    b.part("R6", "resistor", value="r_pu_board", listed_in="port-expander")
    b.part("R7", "resistor", value="r_int", listed_in="port-expander")
    b.part("C1", "ceramic_k15", type="K104K15X7RF5TL2", value="c1", listed_in="port-expander")
    b.part("J-PE-STORE", "header_male", pins=3)
    b.part("J-PE-SWITCH", "header_male", pins=2)
    b.part("J-PE-STANDUP", "header_male", pins=4)
    b.part("J-PE-BELLS", "header_male", pins=4)
    b.part("J-PE-SPARE", "header_male", pins=2)
    for n, conn, pin in ((1, "J-PE-STORE", 2), (2, "J-PE-STORE", 3), (3, "J-PE-SWITCH", 1),
                         (4, "J-PE-STANDUP", 1), (5, "J-PE-STANDUP", 3), (6, "J-PE-BELLS", 1),
                         (7, "J-PE-BELLS", 3), (8, "J-PE-SPARE", 1)):
        b.net(f"E-{n}", f"U1.{9 + n}", f"{conn}.{pin}", color="green", label=f"E-{n}")
    b.contact("J-PE-STORE.2", "J-PE-STORE.1",
              what="a stored ball between the front and the wall foil")
    b.contact("J-PE-STORE.3", "J-PE-STORE.1",
              what="a stored ball between the back and the wall foil")
    b.contact("J-PE-SWITCH.1", "J-PE-SWITCH.2", what="the toggle switch in position 1")
    b.contact("J-PE-BELLS.1", "J-PE-BELLS.2", what="the ball between bell 1 and the bell foil")
    b.contact("J-PE-BELLS.3", "J-PE-BELLS.4", what="the ball between bell 2 and the bell foil")
    # the stand-up targets have no design yet, so J-PE-STANDUP declares no contact, and
    # J-PE-SPARE waits for a contact still to come
    b.unconnected("U1.7", why="NC, DS20001919F Table 1-1")
    return {"GND": ["U1.3", "U1.4", "U1.5", "U1.9", "C1.2", "J-PE-STORE.1", "J-PE-SWITCH.2",
                    "J-PE-STANDUP.2", "J-PE-STANDUP.4", "J-PE-BELLS.2", "J-PE-BELLS.4",
                    "J-PE-SPARE.2"],
            "3V3": ["U1.6", "U1.18", "C1.1", "R5.2", "R6.2", "R7.2"],
            "SCL": ["U1.1", "R6.1"], "SDA": ["U1.2", "R5.1"], "INT": ["U1.8", "R7.1"]}


def flipper_chip(b):
    """U2 with C2, the flipper buttons' header and the free inputs' header on board b, its A0 at
    3V3 for the address 0x21. Returns the pins it puts on GND, 3V3, SCL, SDA and INT."""
    b.part("U2", "mcp23008_p", type="MCP23008-E/P", listed_in="port-expander")
    b.part("C2", "ceramic_k15", type="K104K15X7RF5TL2", value="c1", listed_in="port-expander")
    b.part("J-PE2-FLIPPER", "header_male", pins=4)
    b.part("J-PE2-SPARE", "header_male", pins=12)
    for n, pin in ((9, 1), (10, 3)):
        b.net(f"E-{n}", f"U2.{n + 1}", f"J-PE2-FLIPPER.{pin}", color="green", label=f"E-{n}")
    # the free inputs wait for contacts still to come, so J-PE2-SPARE declares no contact
    for n in range(11, 17):
        b.net(f"E-{n}", f"U2.{n + 1}", f"J-PE2-SPARE.{2 * (n - 11) + 1}", color="green",
              label=f"E-{n}")
    b.contact("J-PE2-FLIPPER.1", "J-PE2-FLIPPER.2", what="the left flipper button's microswitch")
    b.contact("J-PE2-FLIPPER.3", "J-PE2-FLIPPER.4", what="the right flipper button's microswitch")
    b.unconnected("U2.7", why="NC, DS20001919F Table 1-1")
    return {"GND": ["U2.3", "U2.4", "U2.9", "C2.2", "J-PE2-FLIPPER.2", "J-PE2-FLIPPER.4",
                    *(f"J-PE2-SPARE.{pin}" for pin in range(2, 13, 2))],
            "3V3": ["U2.5", "U2.6", "U2.18", "C2.1"],
            "SCL": ["U2.1"], "SDA": ["U2.2"], "INT": ["U2.8"]}


def bus(b, header, chip):
    """The XH header to the motherboard on board b, and the nets it carries to the chip."""
    b.part(header, "jst_xh", pins=5)
    b.net("GND", f"{header}.1", *chip["GND"], color="black", label="GND", rail="gnd")
    b.net("3V3", f"{header}.2", *chip["3V3"], color="yellow", label="3V3", rail=TEENSY_RAIL)
    b.net("SDA", f"{header}.4", *chip["SDA"], color="white", label="SDA", teensy="SDA on Wire")
    b.net("SCL", f"{header}.3", *chip["SCL"], color="white", label="SCL", teensy="SCL on Wire")
    b.net("INT", f"{header}.5", *chip["INT"], color="green", label="INT",
          teensy="Interrupt from the port expander")


PE = SCHEMATIC.board("expander", "Port expander board")
bus(PE, "J-PE-TEENSY", contacts_chip(PE))
PE2 = SCHEMATIC.board("expander2", "Second port expander board")
bus(PE2, "J-PE2-TEENSY", flipper_chip(PE2))
