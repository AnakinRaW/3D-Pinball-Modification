"""The figures of the port expander on its board, as inputs plus formulas."""
from figcheck import *

MODEL = Model.at(__file__, "port-expander",
                 drawings=["port-expander-schematic.svg", "expander-board.svg",
                           "expander2-board.svg", "port-expander2-schematic.svg"],
                 documents=["../../firmware/io/port-expander.md"])
fig, ds, gr, msr, asm, dec = MODEL.declarers()

EXP = "MCP23008-MCP23S08-Microchip.pdf"
I2C = "UM10204-NXP.pdf"
BUS = "Bus"
READ = "Read"
SUPPLY = "Supply"

# -- the bus, Wire, which U1 shares with the rotary sensor --------------------
with MODEL.block("BUS", section=BUS):
    MODEL.uses("r_pu", of="magnetic-rotary", label="rotary module")
    dec("r_pu_board", 4.7, "kΩ", src="R5 and R6, SDA and SCL to the 3V3 rail on the port expander "
        "board, a value of the resistor kit; with them a rising edge stays inside "
        "Standard-mode on the boards' load alone", label="R5 and R6")
    MODEL.uses("c_bus", of="magnetic-rotary")
    asm("c_board", 100, "pF", src="each bus line's share of the traces on both boards and of "
        "J-PE-TEENSY's cable between them, together with U1's pin, taken generously; no measurement",
        label="J-PE-TEENSY's cable")
    asm("c_board2", 100, "pF", src="each bus line's share of the second port expander board's "
        "traces and of J-PE2-TEENSY's cable, together with U2's pin, taken as for the first board; "
        "no measurement", label="J-PE2-TEENSY's cable")
    ds("c_b_max", 400, "pF", sheet=EXP, src="DS20001919F, D102: the capacitive loading SDA allows, "
       "CB maximum")
    MODEL.uses("vil_frac", of="magnetic-rotary", stated=False)
    MODEL.uses("vih_frac", of="magnetic-rotary", stated=False)
    MODEL.uses("t_r_std", of="magnetic-rotary")
    MODEL.uses("r_pullup", of="teensy-4.1")
    MODEL.uses("v_3v3_min", of="teensy-4.1", stated=False)
    MODEL.uses("v_3v3_max", of="teensy-4.1")
    ds("i_ol_std", 3, "mA", sheet=I2C, src="UM10204 Rev. 7.0, Table 10: LOW-level output current "
       "IOL at VOL = 0.4 V, Standard-mode, minimum")
    fig("r_bus", "kΩ", "1 / (1 / r_pu + 1 / r_pu_board)", moves="+r_pu +r_pu_board")
    fig("c_line", "pF", "c_bus + c_board + c_board2", "up", moves="+c_bus +c_board +c_board2")

    # The rising edge between the input levels, with the bus's pull-ups alone: the Teensy's
    # own pull-up in parallel only makes it faster.
    fig("t_r_bus", "ns", "r_bus * c_line * ln((1 - vil_frac) / (1 - vih_frac))", "up",
        moves="+r_pu +r_pu_board +c_bus +c_board +c_board2 +vih_frac -vil_frac")

    # The same edge with R5 and R6 as the only pull-ups and the boards as the whole load.
    fig("t_r_board", "ns", "r_pu_board * (c_board + c_board2) * ln((1 - vil_frac) / (1 - vih_frac))",
        "up", moves="+r_pu_board +c_board +c_board2 +vih_frac -vil_frac")

    # What a device sinks to hold a line low: every pull-up on the bus in parallel, the
    # Teensy's own included, from the highest rail to zero volts.
    fig("r_sink", "kΩ", "1 / (1 / r_bus + 1 / r_pullup)", "down",
        moves="+r_pu +r_pu_board +r_pullup")
    fig("i_sink", "mA", "v_3v3_max / r_sink", "up", moves="+v_3v3_max -r_pu -r_pu_board -r_pullup")

# -- the read, which the I²C bus runs on Wire, docs/firmware/io/port-expander.md
with MODEL.block("READ", section=READ):
    MODEL.uses("f_scl", of="firmware")
    MODEL.uses("n_bits_byte", of="magnetic-rotary")
    dec("n_bytes_read", 6, "bytes", src="the bytes on the bus in one read: the address to write, "
        "INTF's register address, the address again to read, then INTF, INTCAP and GPIO, which "
        "follow one another while IOCON keeps SEQOP at its power-on 0, DS20001919F, Register 1-6")
    dec("n_conds", 3, "", src="the START, the repeated START and the STOP of one read, each taking "
        "about one clock period", stated=False)
    MODEL.uses("t_read", of="magnetic-rotary")
    MODEL.uses("t_tick", of="firmware", stated=False)
    MODEL.uses("n_capture", of="firmware", stated=False)  # what a Change callback may capture
    dec("t_poll", 100, "ms", src="how often the driver tick requests a read without INT, which "
        "repeats a read that failed and so left INT low")

    # The bytes, and the START, repeated START and STOP, each about one clock period.
    fig("t_read_exp", "µs", "(n_bytes_read * n_bits_byte + n_conds) / f_scl", "up",
        moves="+n_bytes_read +n_bits_byte +n_conds -f_scl")
    fig("poll_share", "%", "t_read_exp / t_poll", "up",
        moves="+n_bytes_read +n_bits_byte +n_conds -f_scl -t_poll")

# -- the supply, from the Teensy's 3V3 ----------------------------------------
with MODEL.block("SUPPLY", section=SUPPLY):
    ds("vdd_min_exp", 1.8, "V", sheet=EXP, src="DS20001919F, page 1: operating voltage from 1.8 V "
       "for I²C at 100 kHz")
    ds("vdd_max_exp", 5.5, "V", sheet=EXP, src="DS20001919F, page 1: operating voltage up to 5.5 V")
    ds("i_dd_board", 1, "mA", sheet=EXP, src="DS20001919F, D004: supply current I_DD maximum, at "
       "SCL = 1 MHz")
    ds("i_pu_gp", 115, "µA", sheet=EXP, src="DS20001919F, D070: GPIO weak pull-up current IPU "
       "maximum, at VDD = 5 V with the pin at VSS; the sheet gives no figure at 3.3 V, where the "
       "current is smaller")
ds("n_gp", 8, "", sheet=EXP, src="DS20001919F, Table 1-1: the inputs GP0 to GP7")
ds("r_gppu", 100, "kΩ", sheet=EXP, src="DS20001919F, 1.6.7: the internal pull-up a set GPPU bit "
   "switches on at an input", group="Signal", stated="loose")
with MODEL.block(SUPPLY, stated="loose"):
    dec("c1", 100, "nF", src="C1, the 100 nF ceramic the build decouples every IC with")
    dec("d_c1", 10, "mm", src="the most C1 may sit from VDD on perfboard, as C6 on the IR "
        "board may")
with MODEL.block("SUPPLY", section=SUPPLY):
    fig("i_inputs", "mA", "i_pu_gp * n_gp", "up", moves="+i_pu_gp +n_gp")

    # R5 and R6 while SDA and SCL are both low.
    fig("i_r_bus", "mA", "2 * v_3v3_max / r_pu_board", "up", moves="+v_3v3_max -r_pu_board")
    fig("i_board", "mA", "i_dd_board + i_inputs + i_r_bus", "up",
        moves="+i_dd_board +i_pu_gp +n_gp +v_3v3_max -r_pu_board")

    # INT while a chip holds it low: R7 and the Teensy's internal pull-up in parallel.
    dec("r_int", 4.7, "kΩ", src="R7, INT to the 3V3 rail on the motherboard, a value of the "
        "resistor kit", label="R7 between INT")
    ds("i_ol_int", 1.6, "mA", sheet=EXP, src="DS20001919F, D080: INT's low level of 0.6 V at most "
       "holds at IOL = 1.6 mA, given at VDD = 4.5 V")
    fig("i_int", "mA", "v_3v3_max * (1 / r_int + 1 / r_pullup)", "up",
        moves="+v_3v3_max -r_int -r_pullup")

    # U2 on the second board, with the pull-ups of the two inputs that carry a flipper button.
    dec("n_flip", 2, "", src="the flipper buttons on U2's GP0 and GP1; U2's other inputs carry no "
        "contact, so their pull-ups draw nothing", stated=False)
    fig("i_flip", "mA", "i_pu_gp * n_flip", "up", moves="+i_pu_gp +n_flip")
    fig("i_board2", "mA", "i_dd_board + i_flip + i_int", "up",
        moves="+i_dd_board +i_pu_gp +n_flip +v_3v3_max -r_int -r_pullup")

MODEL.draws("i_board", pool=TEENSY_RAIL)    # U1 and R5, R6, fed from the Teensy's 3V3
MODEL.draws("i_board2", pool=TEENSY_RAIL)   # U2 and R7, fed from the Teensy's 3V3

_I = MODEL.invariant
_I("a rising edge on the shared bus stays inside Standard-mode", "t_r_bus <= t_r_std")
_I("a rising edge stays inside Standard-mode with R5 and R6 alone on the boards' load",
   "t_r_board <= t_r_std")
_I("each bus line stays under the load U1 allows on SDA", "c_line <= c_b_max")
_I("a device holding a line low sinks no more than an I²C output has to", "i_sink <= i_ol_std")
_I("a chip holding INT low sinks no more than the current its low level is given at",
   "i_int <= i_ol_int")
_I("U1 runs inside its supply range on the Teensy's 3V3",
   "vdd_min_exp <= v_3v3_min and v_3v3_max <= vdd_max_exp")
_I("a read of the rotary sensor and a read of U1 fit into one tick together, so the rotary "
   "sensor's read ends before its next request even when it waits for U1's",
   "t_read + t_read_exp < t_tick")
_I("the driver tick's read comes on whole ticks", "(t_poll / t_tick).raw.is_integer()")

# -- wiring -------------------------------------------------------------------
# SDA and SCL are Wire's, which docs/pin-assignment.md gives to the rotary sensor and to the
# port expander. The nets merge with the rotary sensor's, which bring the Teensy's own pull-up.
_R56 = "design.md, R5 on SDA and R6 on SCL, 4.7 kΩ to the port expander board's 3V3, the Teensy's"
MODEL.net("SDA",
          drives("U1 SDA", "open-drain", src="UM10204, every I²C device drives SDA open-drain"),
          pull("R5", TEENSY_RAIL, src=_R56),
          teensy="SDA on Wire")
MODEL.net("SCL",
          reads("U1 SCL", src="DS20001919F, Table 1-1: SCL is U1's serial clock input"),
          pull("R6", TEENSY_RAIL, src=_R56),
          teensy="SCL on Wire")
_ODR = ("DS20001919F, Register 1-6: the port expander's set-up writes IOCON.ODR = 1 at each chip "
        "before GPINTEN, so INT drives open-drain and active low")
MODEL.net("INT",
          drives("U1 INT", "open-drain", src=_ODR),
          drives("U2 INT", "open-drain", src=_ODR),
          pull("R7", TEENSY_RAIL, src="design.md, R7 from INT to 3V3 on the motherboard"),
          pull("the Teensy's internal pull-up", TEENSY_RAIL,
               src="the port expander's set-up runs the INT pin as INPUT_PULLUP"),
          teensy="Interrupt from the port expander")

MODEL.draws(pool="driver tick")      # a read requested every t_poll
MODEL.in_code("t_poll", file="firmware/src/io/port-expander.h", name="POLL_US", unit="µs")
