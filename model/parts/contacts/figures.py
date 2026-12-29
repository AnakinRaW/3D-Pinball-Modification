"""The figures of the contacts on the port expander, the drain ball store's foils
and the stock machine's two bells, as inputs plus formulas."""
from figcheck import *

MODEL = Model.at(__file__, "contacts", drawings=["contacts-schematic.svg"],
                 documents=["../../firmware/drivers/contacts.md",
                            "../../firmware/components/hit-targets.md"])
fig, ds, gr, msr, asm, dec = MODEL.declarers()

EXP = "MCP23008-MCP23S08-Microchip.pdf"
LEVELS = "Levels"

# -- U1's inputs, the rail behind them and the ball's contact -----------------
with MODEL.block("LEVELS", section=LEVELS):
    MODEL.uses("v_3v3_min", of="teensy-4.1")
    MODEL.uses("r_contact", of="solenoid")
    MODEL.uses("i_pu_gp", of="port-expander")
    ds("vil_frac_exp", 20, "%", sheet=EXP, src="DS20001919F, D031: GPIO input low voltage V_IL "
       "maximum, 0.2 VDD, Schmitt trigger")

# -- derived: a touched bell's input ------------------------------------------
with MODEL.block("LEVELS", section=LEVELS):
    # U1's pull-up drives its whole current through the ball into the bells' foil at GND.
    fig("v_touched", "mV", "i_pu_gp * r_contact", "up", moves="+i_pu_gp +r_contact")
    fig("v_il_exp", "V", "v_3v3_min * vil_frac_exp.raw", "down", moves="+v_3v3_min +vil_frac_exp")

    # The most the ball's contact with a bell may have before a touched bell stays over U1's
    # low threshold.
    fig("r_contact_max", "kΩ", "v_il_exp / i_pu_gp", "down",
        moves="+v_3v3_min +vil_frac_exp -i_pu_gp")

# -- derived: a stored ball's input ------------------------------------------
STORE = "Drain ball store"
msr("d_fingers", 9, "mm", src="the distance between the seesaw's two fingers, measured on the "
    "stock ball separator with a ruler")
for _key, _mm, _what in (
        ("a_front", 8, "the front finger's center from the track's side wall"),
        ("a_rear", 7.5, "the rear finger's center from the track's side wall"),
        ("d_hole_front", 2.5, "the diameter of the front finger's hole through the track"),
        ("d_hole_rear", 2.8, "the diameter of the rear finger's hole through the track")):
    msr(_key, _mm, "mm", src=f"{_what}, measured on the built separator, to about half a "
        "millimeter for a wall distance")
with MODEL.block("STORE", section=STORE):
    # A stored ball closes two contacts in series, the floor foil and the wall foil, each taken
    # as the shells' measured contact.
    fig("r_store", "Ω", "2 * r_contact", "up", moves="+r_contact")
    fig("v_store", "mV", "i_pu_gp * r_store", "up", moves="+i_pu_gp +r_store")

# -- the contact driver, docs/firmware/drivers/contacts.md --------------------
dec("t_quiet", 10, "ms", src="how long a contact has to have been open before the driver publishes "
    "its closure, decided: an estimate above the few milliseconds a contact bounces and far below "
    "the time between two hits of one target")
dec("t_fail_contacts", 1, "s", src="how long no read of the port expander may work before the "
    "contacts count as failed: long enough for several of the driver tick's reads, short enough "
    "for a game to react")
MODEL.uses("t_poll", of="port-expander")
for _key, _name, _unit in (("t_quiet", "QUIET_US", "µs"), ("t_fail_contacts", "FAIL_MS", "ms")):
    MODEL.in_code(_key, file="firmware/src/drivers/contacts.h", name=_name, unit=_unit)

# -- the hit targets, docs/firmware/components/hit-targets.md ------------------
dec("t_hold_target", 3, "s", src="how long a hit target's contact may stay closed before the "
    "target counts as failed, decided: a hit closes a contact for milliseconds and no ball rests "
    "against a target on the tilted playfield, so the time lies far above any hit and still reports "
    "a stuck ball while it sits")
MODEL.in_code("t_hold_target", file="firmware/src/components/hit-targets.h", name="HOLD_MS",
              unit="ms")
dec("t_open_bell", 100, "ms", src="how long a bell's contact has to have been open before its "
    "closure counts as a hit, decided: an estimate above the gaps in the contact of a ball that "
    "lies at a bell and trembles, and below the time between two hits of one bell")
MODEL.in_code("t_open_bell", file="firmware/src/components/hit-targets.h", name="BELL_OPEN_US",
              unit="µs")
MODEL.uses("t_monitor", of="firmware")
MODEL.names("D031", "D070", why="the MCP23008 datasheet's parameter numbers for the low threshold and the weak pull-up current, which the Sources cite")
MODEL.draws(pool="device monitor")   # the contact driver watched by the device monitor
MODEL.draws(pool="device monitor")   # the hit targets watched by the device monitor

# -- requirements -------------------------------------------------------------
_I = MODEL.invariant
_I("a touched bell pulls its input under U1's low threshold", "v_touched <= v_il_exp")
_I("the ball's contact, taken from the shells' measurement, stays under what a bell tolerates",
   "r_contact <= r_contact_max")
_I("a stored ball pulls its input under U1's low threshold", "v_store <= v_il_exp")
_I("a stored ball's two contacts stay under what an input tolerates", "r_store <= r_contact_max")
_I("several of the driver tick's reads of the port expander fail before the contacts count as "
   "failed", "t_fail_contacts > 2 * t_poll")
_I("a bell's contact has to be open for longer than the contact driver asks of any contact",
   "t_open_bell > t_quiet")
_I("a stuck target is reported by a check of the device monitor after the hold time",
   "t_hold_target > t_monitor")

# -- wiring -------------------------------------------------------------------
for _n, _e in ((1, "E-6"), (2, "E-7")):
    MODEL.net(f"Bell {_n}",
              contact(f"the ball between bell {_n} and the bells' foil at GND",
                      src="design.md, the bells' foil takes its ground from the Teensy motherboard"),
              pull(f"U1's pull-up at {_e}", TEENSY_RAIL,
                   src="port-expander/design.md, the driver switches every input's pull-up on"),
              reads(f"U1 at {_e}", src="DS20001919F, Table 1-1: GP5 and GP6 are U1's inputs"))

for _slot, _e, _gp in (("front", "E-2", "GP1"), ("back", "E-1", "GP0")):
    MODEL.net(f"Ball store {_slot}",
              contact(f"a ball between the {_slot} floor foil and the wall foil at GND",
                      src="design.md, the wall foil takes its ground from the Teensy motherboard"),
              pull(f"U1's pull-up at {_e}", TEENSY_RAIL,
                   src="port-expander/design.md, the driver switches every input's pull-up on"),
              reads(f"U1 at {_e}", src=f"DS20001919F, Table 1-1: {_gp} is one of U1's inputs"))
