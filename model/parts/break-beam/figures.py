"""The figures of the ball drain break beam, as inputs plus formulas."""
from figcheck import *

MODEL = Model.at(__file__, "break-beam", drawings=["break-beam-schematic.svg", "carrier-board.svg"],
                 documents=["../../firmware/drivers/break-beam.md"])
fig, ds, gr, msr, asm, dec = MODEL.declarers()

EMITTER = "AM4457F3C-Kingbright.pdf"
RECEIVER = "TEKT5400S-Vishay.pdf"
AM = "Kingbright AM4457F3C, DSAQ0403 Rev. V.3A"
TK = "Vishay TEKT5400S, 81569 Rev. 1.6"

EM = "Emitter"
RX = "Receiver"
BALL = "Ball"

# -- the emitter, behind the IR board's J-IR-BEAM -------------------------------
with MODEL.block("EMITTER", section=EM):
    # The IR board's rail feeds the emitter's anode, and its LED switch pulls the cathode low
    # through R10 while a phase is lit.
    MODEL.uses("v_out_min", of="ir-reflective")
    MODEL.uses("v_ds_irl", of="ir-reflective")
    ds("vf_max", 1.6, "V", sheet=EMITTER, src=f"{AM}, page 2, Electrical / Optical Characteristics, "
       "forward voltage maximum at I_F = 20 mA")
    ds("i_f_test", 20, "mA", sheet=EMITTER, src=f"{AM}, pages 1 and 2, the forward current the "
       "radiant intensity and the forward voltage are given at", stated=False)
    MODEL.uses("r_led", of="ir-reflective")
    MODEL.uses("kit_tol", of="ir-reflective")
    MODEL.uses("v_out_max", of="ir-reflective")
    MODEL.uses("t_a", of="ir-reflective")
_DERATING = f"{AM}, page 3, Forward Current Derating Curve"
gr("i_f_knee", 50, "mA", sheet=EMITTER, src=f"{_DERATING}, the permissible current up to its knee")
gr("t_knee", 25, "°C", sheet=EMITTER, src=f"{_DERATING}, the ambient at its knee")
gr("i_f_end", 10, "mA", sheet=EMITTER, src=f"{_DERATING}, the permissible current where the slope "
   "ends")
gr("t_end", 85, "°C", sheet=EMITTER, src=f"{_DERATING}, the ambient where the slope ends")
with MODEL.block("RATINGS", section=EM):
    ds("p_d_led", 90, "mW", sheet=EMITTER, src=f"{AM}, page 2, Absolute Maximum Ratings, power "
       "dissipation")
    MODEL.uses("p_kit", of="ir-reflective")
with MODEL.block("EMITTER", section=EM):
    fig("u_re_min", "V", "v_out_min - vf_max - v_ds_irl", "down",
        moves="+v_out_min -vf_max -v_ds_irl")
    fig("r_e_max", "Ω", "r_led * (1 + kit_tol)", moves="+r_led +kit_tol")
    fig("i_f_min", "mA", "u_re_min / r_e_max", "down",
        moves="+v_out_min -vf_max -r_led -kit_tol")
    fig("r_e_min", "Ω", "r_led * (1 - kit_tol)", moves="+r_led -kit_tol")

    # The sheet gives no least forward voltage, so the most current is taken with none left.
    fig("i_f_max", "mA", "v_out_max / r_e_min", "up", moves="+v_out_max +kit_tol -r_led")
    fig("i_f_derated", "mA",
        "i_f_knee - (i_f_knee - i_f_end) * ((t_a - t_knee) / (t_end - t_knee))", "down",
        moves="+i_f_knee +i_f_end +t_knee +t_end -t_a")
with MODEL.block("RATINGS", section=EM):
    fig("p_r_e_max", "mW", "v_out_max ** 2 / r_e_min", "up", moves="+v_out_max +kit_tol -r_led")

    # Whatever the emitter's forward voltage, it dissipates most where that voltage
    # takes half of the rail.
    fig("p_led_max", "mW", "(v_out_max / 2) ** 2 / r_e_min", "up",
        moves="+v_out_max +kit_tol -r_led")

# -- the light reaching the receiver, a Vishay TEKT5400S ----------------------
with MODEL.block("LIT", section=RX):
    ds("ie_min", 2, "mW/sr", sheet=EMITTER, src=f"{AM}, page 1, Selection Guide, radiant intensity "
       "minimum at I_F = 20 mA, the value after CIE127-2007")
    msr("d_gap", 3.9, "cm", src="the gap between the two niches across the drain, measured on the "
        "stock machine")
    ds("ica_min", 2, "mA", sheet=RECEIVER, src=f"{TK}, Basic Characteristics, collector light "
       "current minimum at Ee = 1 mW/cm², λ = 950 nm, V_CE = 5 V")
    ds("ica_typ", 4, "mA", sheet=RECEIVER, src=f"{TK}, Basic Characteristics, the same row, "
       "typical")
    ds("ee_test", 1, "mW/cm²", sheet=RECEIVER, src=f"{TK}, Basic Characteristics, the irradiance "
       "the light current is given at", stated=False)
    ds("v_ce_test", 5, "V", sheet=RECEIVER, src=f"{TK}, Basic Characteristics, the "
       "collector-emitter voltage the light current is given at", stated=False)
    gr("ica_01", 0.21, "mA", sheet=RECEIVER, src=f"{TK}, Figure 4, the 0.1 mW/cm² curve read at "
       "V_CE = 1 V")
    gr("ica_02", 0.53, "mA", sheet=RECEIVER, src=f"{TK}, Figure 4, the 0.2 mW/cm² curve read at "
       "V_CE = 1 V")
    gr("ee_01", 0.1, "mW/cm²", sheet=RECEIVER, src=f"{TK}, Figure 4, the irradiance of its lowest "
       "curve", stated=False)
    gr("ee_02", 0.2, "mW/cm²", sheet=RECEIVER, src=f"{TK}, Figure 4, the irradiance of the curve "
       "above it", stated=False)
    dec("v_ce_read", 1, "V", src="the collector-emitter voltage Figure 4 is read at, on the "
        "curves' flat part below the voltage the receiver keeps across itself at its least light "
        "current", stated=False)
    ds("lam_p", 940, "nm", sheet=EMITTER, src=f"{AM}, page 2, wavelength of peak emission, typical")
    ds("lam_test", 950, "nm", sheet=RECEIVER, src=f"{TK}, Basic Characteristics, the wavelength "
       "the light current is given at")
    gr("s_940", 89, "%", sheet=RECEIVER, src=f"{TK}, Figure 7, relative spectral sensitivity at "
       "the emitter's peak")
    gr("s_950", 80, "%", sheet=RECEIVER, src=f"{TK}, Figure 7, relative spectral sensitivity at "
       "the wavelength the light current is given at")

    # The sheet's intensity against current is a straight line through the origin.
    fig("ie_least", "mW/sr", "ie_min * (i_f_min / i_f_test)", "down",
        moves="+ie_min +v_out_min -i_f_test -vf_max -r_led -kit_tol")
    fig("ee_least", "mW/cm²", "ie_least / d_gap ** 2", "down",
        moves="+ie_min +v_out_min -d_gap -vf_max -r_led")

    # Figure 4's curves at 1 V, scaled to the least part by its table's least and
    # typical current, and carried below the lowest curve with the slope between the
    # two lowest curves.
    def _ica_least(ica_min, ica_typ, ica_01, ica_02, ee_01, ee_02, ee_least):
        slope = ln(ica_02 / ica_01) / ln(ee_02 / ee_01)
        return ica_min / ica_typ * ica_01 * exp(slope * ln(ee_least / ee_01))
    fig("ica_least", "mA", _ica_least, "down",
        moves="+ica_min +ica_01 +ee_02 +ie_min +v_out_min -ica_typ -ica_02 -d_gap -vf_max -r_led")

# -- the channel's reading -----------------------------------------------------
with MODEL.block("READING", section=RX):
    # The receiver's emitter drives the channel node, which R26 pulls down to ground.
    MODEL.uses("r_pd", of="ir-reflective")
    MODEL.uses("step_max", of="ir-reflective")
    fig("r_pd_lo", "kΩ", "r_pd * (1 - kit_tol)", moves="+r_pd -kit_tol")
    fig("u_lit", "V", "ica_least * r_pd_lo", "down", moves="+ica_min +r_pd -ica_typ -d_gap -kit_tol")
    fig("steps_lit", "steps", "u_lit / step_max", "down", moves="+ica_min +r_pd -d_gap -step_max")
    ds("i_ceo_max", 100, "nA", sheet=RECEIVER, src=f"{TK}, Basic Characteristics, collector dark "
       "current maximum at V_CE = 20 V, E = 0")
    fig("r_pd_hi", "kΩ", "r_pd * (1 + kit_tol)", moves="+r_pd +kit_tol")
    fig("u_dark", "mV", "i_ceo_max * r_pd_hi", "up", moves="+i_ceo_max +r_pd +kit_tol")
    fig("steps_dark", "steps", "u_dark / step_max", "up", moves="+i_ceo_max +r_pd -step_max")

    # the least ball signal the IR channels accept, a pull-down at its floor
    MODEL.uses("knob_pd_steps_1k", of="ir-reflective")

# -- the ball -----------------------------------------------------------------
with MODEL.block("BALL", section=BALL):
    MODEL.uses("ball_diameter", of="ir-reflective")
    MODEL.uses("v_ball", of="ir-reflective")
    MODEL.uses("t_phase", of="ir-reflective")
    MODEL.uses("t_monitor", of="firmware", stated=False)
    dec("t_blocked_fail", 5, "s", stated=False, src="how long the beam may stay broken before the "
        "driver reports DeviceFailed, far longer than any passing ball keeps it broken")
    dec("t_dead", 10, "ms", stated=False, src="the driver takes breaks inside this window as one "
        "crossing: a ball cannot pass back through the beam in the machine's drain, so the window "
        "only has to outlast the flicker of one crossing")
    fig("t_block", "ms", "ball_diameter / v_ball", moves="+ball_diameter -v_ball")
    # the drain rule: the IR driver's one reading past the threshold on the channel marked drain
    MODEL.uses("phases_per_drain_value", of="ir-reflective")
    MODEL.uses("v_hit_drain", of="ir-reflective")

# -- what the design requires, stated over the quantities rather than over any
# formula above
_I = MODEL.invariant
_I("the forward voltage taken at 20 mA bounds it at the emitter's least current",
   "i_f_min <= i_f_test")
_I("the emitter's current stays inside its derating at the ambient the build assumes",
   "i_f_max <= i_f_derated")
_I("the emitter dissipates less than it allows", "p_led_max < p_d_led")
_I("R10 stays inside its rating with the whole rail across it", "p_r_e_max <= p_kit")
_I("the receiver is at least as sensitive at the emitter's peak as where its current is given",
   "s_940 >= s_950")
_I("the clear beam moves the reading by more than the least ball signal the IR channels accept",
   "steps_lit - steps_dark > knob_pd_steps_1k")

MODEL.curve("Forward Current Derating Curve",
            [("t_knee", "i_f_knee"), ("t_end", "i_f_end")],
            rises=False,
            on=[("t_a", "i_f_derated")])
MODEL.curve("Figure 4 at 1 V, light current against irradiance",
            [("ee_01", "ica_01"), ("ee_02", "ica_02")],
            rises=True)
MODEL.curve("Figure 7, relative spectral sensitivity past its peak",
            [("lam_p", "s_940"), ("lam_test", "s_950")],
            rises=False)

# -- wiring --------------------------------------------------------------------
# schematic.py declares the carrier board pin by pin. It reaches the Teensy only through the IR
# board's converters.
MODEL.schematic("schematic.py")
MODEL.names("R10", "R26", why="the IR board's emitter resistor and pull-down of the beam's channel, "
            "which the ir-reflective part list holds")

MODEL.draws(pool="device monitor")
