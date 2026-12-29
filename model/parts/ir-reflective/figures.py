"""The figures of the IR ball sensing design, as inputs plus formulas."""
from figcheck import *

MODEL = Model.at(__file__, "ir-reflective",
                 drawings=["ir-board-schematic.svg", "isolator-board-schematic.svg", "pulsed-schematic.svg",
                           "continuous-schematic.svg", "ir-board.svg",
                           "ir-board-upright-spaced.svg", "isolator-board.svg",
                           "inlane-right.svg", "inlane-left.svg",
                           "upper-sensors.svg"],
                 documents=["../../firmware/drivers/ir-sensing.md"])
fig, ds, gr, msr, asm, dec = MODEL.declarers()
MODEL.ignores("bench-measurement.de.md", "the bench record the measured inputs cite, which the "
              "source check reads")


def _to_printed(q, unit, decimals):
    """A quantity at the given number of decimals, as the voltages it is taken from are read."""
    return Q.of(round(q.to(unit), decimals), unit)


SENSOR = "IR-reflective-gp2s700hcp_e.pdf"
QRE = "QRE1113-onsemi.pdf"
OPB = "OPB608-TT.pdf"
ADC = "MCP3004-3008-Microchip.pdf"
ISO = "ISO7761-TI.pdf"
IRL = "IRL540N-Infineon.pdf"
REG = "ISL85415-Renesas.pdf"
POLOLU = "D24V5Fx-Pololu-schematic.pdf"

# the sections that state figures
KNOB_CHANNEL = "1. For the channel itself"
KNOB_BOARD = "2. For the whole board"
DRIVER = "Driver"
MULTIPLEX = "Multiplexing"
SUPPLY = "Supply and input filter"
RAILS = "Separating power rails"
LED_BUS = "One LED driver for the whole bus"
PWR = "To the power distribution"
PARTS = "Part list"
PI = Q(3.141592653589793)

# -- decisions: the values this design picked ---------------------------------
dec("n_channels", 16, "", src="sixteen positions, the case every figure is derived at")
dec("n_stock", 3, "", src="the three sensors the stock machine fits")
dec("n_drain", 1, "", src="the break beam at the drain, whose carrier board plugs into J-IR-BEAM")
dec("n_eight", 8, "", src="eight positions, one converter fitted")
MODEL.uses("t_monitor", of="firmware")
dec("t_channel_fail", 1, "s", src="how long a channel's difference may stay under half its clear "
    "value before the driver reports DeviceFailed")
dec("n_cal", 200, "", src="readings the start-up calibration averages per channel, the quarter "
    "second that also gives the noise floor")
dec("e_cal", 5, "%", src="the factor error the averaging may leave, well under the drift of tens "
    "of per cent the factor corrects")

# the clear-track difference a channel needs, in multiples of the noise of one reading, so that
# the factor averaged over n_cal readings keeps its error within e_cal
fig("clear_over_noise_min", "×", "1 / (e_cal * sqrt(n_cal))", "up", moves="-e_cal -n_cal",
    stated=False)
dec("budget_grain", 10, "µs", src="the step the firmware rounds the read block up to, so a phase "
    "holds whole tens")
dec("n_contacts", 2, "", src="the module's VOUT and GND pins, each in one contact of its socket "
    "on the board")
dec("switch_r_factor", 3, "", src="three times the converter's switch resistance, the what-if the "
    "acquisition window is tested against")
dec("k_confirm", 2, "", src="readings in a row a hit has to survive before a ball is reported")
dec("k_confirm_drain", 1, "", src="readings that report a ball on the channel marked drain, "
    "decided: a ball falls through the drain faster than it rolls over a track sensor")
dec("r_led", 220, "Ω", src="E12 value inside the knob bounds derived below: the 220 Ω of the "
    "resistor kit")
dec("r_led_sharp", 100, "Ω", src="the three stock channels, set from the measured ball signal of "
    "27 converter steps at 220 Ω, research/Rokr/2_ir-reflective-sensor-p33.md: the 100 Ω of the "
    "resistor kit")
dec("n_opb", 1, "", src="the scoop's sensor, an OPB608A: its package fits the scoop, "
    "where the ball lies close to the sensor")
dec("n_inlane_boards", 2, "", src="the inlane boards, two QRE1113 on each: one for the left "
    "inlanes and one for the right")
dec("r_led_inlane", 100, "Ω", src="one resistor for the two emitters of an inlane board, whose "
    "cathodes share one wire: about half the 220 Ω of a single one, so each emitter keeps about its "
    "current. The 100 Ω of the resistor kit")
dec("n_upper", 4, "", src="the QRE1113 of the U lane and the three top lanes, which share the "
    "upper sensors board")
dec("r_led_upper", 68, "Ω", src="one resistor for the four emitters of the upper sensors board, "
    "whose cathodes share one wire: the smallest of the resistor kit that keeps one emitter inside its "
    "rating should it carry the whole current")
dec("r_led_opb", 100, "Ω", src="the scoop's channel, set from the bench comparison: the OPB608A "
    "gave no ball signal at 220 Ω and 44 steps at 100 Ω. The 100 Ω of the resistor kit")
dec("n_exit", 1, "", src="the drain component's exit sensor, a QRE1113 under the track past the "
    "seesaw")
dec("r_led_exit", 100, "Ω", src="the exit channel, a decision for more ball signal than the 220 Ω "
    "of the common channel gives: the bench comparison read 241 steps of jump at 100 Ω and 119 at "
    "220 Ω. The 100 Ω of the resistor kit")
dec("r_pd", 4.7, "kΩ", src="E12 value inside the knob bounds derived below: the 4.7 kΩ of the "
    "resistor kit")
dec("r_gate", 2.2, "kΩ", src="R33, E12 value inside the gate bounds: the 2.2 kΩ of the resistor "
    "kit")
dec("r_gate_pd", 100, "kΩ", src="R35, E12 value inside the gate bounds: the 100 kΩ of the resistor "
    "kit")
dec("r_miso", 2.2, "kΩ", src="R34: the 2.2 kΩ of the resistor kit")
dec("r_dout", 1.2, "kΩ", src="R37 and R38: the 1.2 kΩ of the resistor kit")
dec("r_dout_pu", 10, "kΩ", src="R36: the 10 kΩ of the resistor kit")
dec("r_ref", 47, "Ω", src="R39, puts the filter corner under the burst rate: the 47 Ω of the "
    "resistor kit")
ds("kit_tol", 5, "%", src="the justPi resistor kit JUS-19729 every resistor comes from, Botland "
   "product page: tolerance 5 %")
MODEL.uses("v_3v3_max", of="teensy-4.1")
dec("i_dout_contention_max", 2, "mA", src="the current two converter outputs may drive into each "
    "other until firmware raises a chip select: DS21295D rates none, and 2 mA keeps it at the "
    "order of the 1 mA its V_OL is specified at, as the isolator's outputs are held to their 2 mA")
dec("ripple_steps_max", 1, "step", src="the reference ripple a full-scale reading may carry, one "
    "converter step: a ball moves a reading by about 50 steps, so a step of ripple stays far "
    "under any threshold")
dec("r_pd_floor", 1, "kΩ", src="the pull-down's lower end in the knob table, where a ball still "
    "gives about 11 steps of a ten-bit read")
dec("c_ref", 22, "µF", src="C6, printed value")
dec("c_entry", 22, "µF", src="C5, printed value")
dec("c_decoupling", 100, "nF", src="C1 to C4, one at each supply pin: the 0.1 µF SLLSER1H asks for "
    "at VCC1 and VCC2; at the converters DS21295D 6.4 asks for 1 µF at the pin, which C6 beside their "
    "VDD pins supplies")
dec("t_phase", 600, "µs", src="the phase, sitting on the dwell bound derived below")
dec("t_phase_fallback", 1.5, "ms", src="the phase the driver falls back to after two failed "
    "initializations, the stock machine's own half period")
MODEL.uses("f_bus", of="teensy-4.1")
dec("qt_prescale", 4, "×", src="QuadTimer3's prescaler, the smallest power of two whose span holds "
    "the fallback phase")
MODEL.uses("qt_range", of="teensy-4.1")
with MODEL.block(stated=False):
    dec("v_mod_nom", 3.3, "V", src="the D24V5F3 variant chosen for the 3.3 V rail")
    dec("working_margin", 0.5, "%", src="carried on top of the module maximum as the working bound")
dec("bits", 10, "", src="the MCP3008's resolution")
MODEL.uses("i_teensy_3v3", of="teensy-4.1")
dec("r_led_e12_below", 68, "Ω", src="the E12 value above the single-channel bound, also at 5 % "
    "under its value")
dec("r_led_alt_high", 390, "Ω", src="one standard value below the characterizing point")
dec("r_pd_alt", 2.2, "kΩ", src="one standard value, twice the resolution floor")
dec("r_pd_alt_high", 10, "kΩ", src="the pull-down one decade up, weighed in the sweep below")
dec("r_gate_pd_low", 3, "kΩ", src="the gate pull-down weighed and rejected on the threshold")
dec("r_gate_pd_mid", 10, "kΩ", src="the next gate pull-down up, also weighed")
dec("l_bead_alt", 10, "µH", src="the inductor weighed against R39")
dec("phase_alt", 750, "µs", src="the next phase up, weighed against the dwell")

# -- assumptions: no datasheet gives these ------------------------------------
asm("t_a", 40, "°C", src="an open frame with no heat "
    "source nearby, on a hot day",
    group=KNOB_CHANNEL, stated="loose")
msr("i_photo", 36.6, "µA", src="bench, measurement B at the installed position with 100 Ω in the "
    "emitter line: 171.9 mV across the 4.7 kΩ, from 215 mV with a ball against 46.9 mV on a clear "
    "track, each minus its dark reading, research/Rokr/2_ir-reflective-sensor-p33.md",
    group="Pull-down", section=KNOB_CHANNEL, stated=True)
# The loop from V_DS to the bus current closes in one step, since V_DS is a small share of U_R.
asm("rds_irl_est", 0.1, "Ω", src="an estimate above Fig. 1's typical 3.0 V curve, since the "
    "IRL540N specifies R_DS(on) only from V_GS = 4.0 V",
    group=LED_BUS, stated="loose")
asm("contact_r", 20, "mΩ", src="one 2.54 mm pin in its socket contact")
asm("f_c_pess", 20, "kHz", src="pessimistic reading of the module's crossover, against the 75 kHz "
    "of the FN8373.2 worked example. The D24V5F3 ties COMP to VCC, and FN8373.2 publishes no "
    "bandwidth for that internal compensation")
asm("f_c_worst", 10, "kHz", src="the crossover the module's own capacitance is quoted at")
asm("t_ovh", 2, "µs", src="reserved per conversion for the firmware's overhead")
msr("t_ovh_measured", 0.95, "µs",
    src="bench, the test image's ir-sensing.overhead for 10 s while a video ran to the display "
    "driver and the lights sent dark frames on chain A at about 90 per second: the longest of "
    "16 667 read blocks of sixteen conversions took 299 653 ns, 18.73 µs per conversion against "
    "the 17.78 µs of its clocks")
asm("t_jitter", 10, "µs", src="reserve kept at the end of the phase, sized by the worst case for a "
    "trigger that fires late")
msr("block_end_latest", 570, "µs", src="bench, the test image's ir-sensing.read-window for "
    "10 s while a video ran to the display driver and the lights sent dark frames on chain A at "
    "about 90 per second: 16 665 read blocks of sixteen conversions, read from 270 to 570 µs of "
    "the 600 µs phase, the end rounded up, none past its phase")
asm("stray_dout", 15, "pF", src="stray at the ADC-DOUT net")
asm("c_iso_lead", 40, "pF", src="the two ADC-DOUT leads of J-IR-ISO between the IR board and the "
    "isolator board, taken generously for Dupont leads of up to 20 cm; not measured")
asm("stray_miso", 20, "pF", src="stray at the MISO conductor and the Teensy pin")
asm("derate", 50, "%", src="ceramic capacitance kept under DC bias, as FN8373.2 itself advises")
asm("vcc2_overshoot", 70, "mV", src="load-release overshoot on VCC2, the order of the droop")
asm("pulse_overshoot_module", 23, "mV", src="Q_pulse / C on the module's capacitance alone")
asm("rds_hypothetical", 1, "Ω", src="the R_DS(on) the IRL540N estimate is tested against, an order "
    "of magnitude above it")
asm("esr_electrolytic", 2, "Ω", src="the ESR an aluminum electrolytic would bring in place of C5")

# -- Design A, rejected: the emitter on the rail through 220 Ω, no switch -------
fig("i_led_a_nominal", "mA", "(v_mod_nom - vf_nominal_read) / r_led", stated=False)
fig("u_node_a_max", "V", "v_out_max * r_pd_alt_high / (r_pd_alt_high + r_col)", "up",
    stated=False)
dec("r_pd_alt_low", 1.5, "kΩ", src="the pull-down a channel gets whose node still saturates at "
    "2.2 kΩ, the troubleshooting table")
# how many channels the module affords at the brighter resistor, beside the rest at 220 Ω
fig("n_brighter_fit", "", "floor_to((left_module - i_bus) / (i_led_worst_150 - i_led_worst), '', 1)",
    stated=False)
ds("fs_5v", 200, "kHz", src="DS21295D, the 200 ksps it pairs with the 3.6 MHz clock at VDD = 5 V",
   sheet=ADC)
fig("clocks_conversion_min", "clocks", "f_clk_5v / fs_5v", stated=False)

# -- measured on the stock machine --------------------------------------------
dec("r_col_new", 0, "kΩ", src="the new boards take the collector straight to the rail. The stock "
    "board's 1.585 kΩ limits the collector to 549 µA where the part allows 20 mA, so it limits "
    "nothing any candidate needs limited, and it costs a quarter of the node's range")
msr("r_col", 1.585, "kΩ", src="the collector load on the stock P33 sensor board, read with a "
    "meter, research/Rokr/2_ir-reflective-sensor-p33.md")
msr("dark_reading", 3.8, "mV", src="bench, measurement B at the installed position with the "
    "emitter dark and the track clear, research/Rokr/2_ir-reflective-sensor-p33.md")
_SWEEP = ("bench, the read instant swept through 1000 µs phases on U1 CH0 at the 4.7 kΩ "
          "pull-down, each sensor in a hole with the ball resting above it as in the "
          "machine, 200 lit and 200 dark readings averaged per instant")
msr("t_half_slowest", 77, "µs",
    src=_SWEEP + ": the OPB608A, the slowest sensor, passed half its step 72 and 77 µs after "
    "the LED switched on in two runs. QRE1113 passed it at 54 and 71 µs and the stock "
    "GP2S700HCP board at 28 µs. The time holds the edge of Q1's gate",
    group=DRIVER, stated="loose")
msr("tau_bench_max", 62, "µs",
    src=_SWEEP + ": the slowest τ any edge took, a QRE1113 switching off. The other edges "
    "took 29 to 47 µs")
msr("t_dead_opb", 30, "µs",
    src=_SWEEP + ": the OPB608A reads no change for the first 30 µs after its LED switches "
    "on, in both runs")
msr("tau_sensor", 70, "µs", src="bench, falling edge at the 4.7 kΩ pull-down with a ball on the "
    "track: 53 µs read, plus the 20 % the reading may be off by, rounded up to the next ten "
    "because a larger τ is the safe side")
asm("dwell", 3, "ms", src="estimated from the stock machine's measured emitter period: it needs "
    "both windows of that period, so a ball it catches dwells at least one full period")
MODEL.uses("v_ir_end", of="power")
msr("vf_diode_range", 1.082, "V", src="the stock board read in a meter's diode range, which sits "
    "on the 25 °C curve at the meter's test current")
msr("i_meter", 0.86, "mA", src="the meter's diode-range test current, from the 1.365 V it showed "
    "across the measured 1.585 kΩ")

# -- datasheet: Pololu D24V5F3 and the ISL85415 on it -------------------------
ds("mod_tol", 4, "%", src="Pololu D24V5F3 product page "
   "2842, output voltage 3.3 V within 4 %",
   group=SUPPLY, stated="loose")
ds("i_module", 500, "mA", src="Pololu D24V5F3, maximum output current",
   group=SUPPLY, stated="loose")
ds("v_mod_in_min", 3.4, "V", src="Pololu D24V5F3, minimum input voltage",
   group=SUPPLY, stated="loose")
ds("l_mod", 22, "µH", src="D24V5F3 inductor", sheet=POLOLU)
ds("f_sw", 500, "kHz", src="FN8373.2, the switching frequency with FS tied to VCC, as the "
   "D24V5F3 schematic ties it", sheet=REG)
ds("c_module_printed", 10, "µF", src="two 10 µF on VOUT", sheet=POLOLU)
ds("psm_band", 1, "%", src="FN8373.2, the power-save comparator holds the output in a band of 1 %",
   sheet=REG)
ds("psm_ripple", 40, "mV", src="FN8373.2 Figure 45, about 40 mV peak to peak at 20 mA", sheet=REG)
ds("psm_burst_current", 300, "mA", src="FN8373.2, the pulses a burst is made of", sheet=REG)
ds("f_c_example", 75, "kHz", src="FN8373.2, the worked example for external compensation reaches "
   "75 kHz", sheet=REG)
ds("f_c_ceiling", 100, "kHz", src="FN8373.2 keeps the crossover under 100 kHz", sheet=REG)
gr("transient_psm", 160, "mV", src="FN8373.2 Figures 47 and 48, a 500 mA step from power-save, "
   "read off the plot. The figures do not state their output capacitance", sheet=REG)
gr("transient_pwm", 95, "mV", src="FN8373.2 Figures 47 and 48, the same step from PWM, read off "
   "the plot", sheet=REG)
ds("transient_step", 500, "mA", src="FN8373.2 Figures 47 and 48, the step size", sheet=REG)
ds("transient_freq", 800, "kHz", src="FN8373.2 Figures 47 and 48, the switching frequency of those "
   "figures", sheet=REG)
ds("recovery", 200, "µs", src="FN8373.2 Figures 47 and 48, recovered within 200 µs", sheet=REG)
ds("psm_burst_period_ds", 80, "µs", src="FN8373.2 Figure 45, a burst every 80 µs at 20 mA",
   sheet=REG)
ds("v_in_machine", 5, "V", src="the machine's rail, the ROKR EG01 5 V adapter input")

# -- datasheet: Sharp GP2S700HCP, D3-A02201EN ---------------------------------
_C25 = "GP2S700HCP D3-A02201EN Figure 3, V_F against I_F, 25 °C curve"
_C75 = "GP2S700HCP D3-A02201EN Figure 3, V_F against I_F, 75 °C curve"
for _k, _i, _v in [("vf25_1ma", 1, 1.09), ("vf25_10ma", 10, 1.25),
                   ("vf25_20ma", 20, 1.32), ("vf25_50ma", 50, 1.46)]:
    gr(_k, _v, "V", src=_C25, sheet=SENSOR)
    gr(_k + "_at", _i, "mA", src=_C25, sheet=SENSOR)
gr("vf75_10ma", 1.18, "V", src=_C75, sheet=SENSOR)
gr("vf75_10ma_at", 10, "mA", src=_C75, sheet=SENSOR)
gr("vf75_50ma", 1.38, "V", src=_C75, sheet=SENSOR)
gr("vf75_50ma_at", 50, "mA", src=_C75, sheet=SENSOR)
ds("t_curve_25", 25, "°C", src="GP2S700HCP D3-A02201EN Figure 3, the lower curve's temperature",
   sheet=SENSOR)
ds("t_curve_75", 75, "°C", src="GP2S700HCP D3-A02201EN Figure 3, the upper curve's temperature",
   sheet=SENSOR)
gr("vf_nominal_read", 1.24, "V", src="GP2S700HCP D3-A02201EN Figure 3, the 25 °C curve read at the "
   "9.3 mA the nominal case settles at", sheet=SENSOR)
ds("vf_table_max", 1.4, "V", src="GP2S700HCP D3-A02201EN, V_F maximum at I_F = 20 mA", sheet=SENSOR)
ds("vf_table_typ", 1.2, "V", src="GP2S700HCP D3-A02201EN, V_F typical at I_F = 20 mA", sheet=SENSOR)
ds("i_f_max", 50, "mA", src="GP2S700HCP D3-A02201EN, absolute maximum forward current",
   sheet=SENSOR)

# Figure 1 holds 50 mA flat to 25 °C and falls straight to 10 mA at 85 °C, so the
# rating the ratings table prints is the one that applies below the knee only.
_F1 = "GP2S700HCP D3-A02201EN Figure 1, I_F against ambient temperature"
gr("i_f_knee", 50, "mA", src=_F1 + ", where the flat part ends", sheet=SENSOR)
gr("i_f_knee_at", 25, "°C", src=_F1 + ", the temperature axis", sheet=SENSOR)
gr("i_f_end", 10, "mA", src=_F1 + ", where the falling line ends", sheet=SENSOR)
gr("i_f_end_at", 85, "°C", src=_F1 + ", the temperature axis", sheet=SENSOR)
ds("i_c_abs_max", 20, "mA", src="GP2S700HCP D3-A02201EN, absolute maximum collector current",
   sheet=SENSOR)
ds("i_f_char", 4, "mA", src="GP2S700HCP D3-A02201EN, the forward current I_C is characterized at",
   sheet=SENSOR)
ds("i_c_ds_min", 60, "µA", src="GP2S700HCP D3-A02201EN, I_C minimum at I_F = 4 mA, V_CE = 2 V, d = "
   "4 mm against an aluminum mirror", sheet=SENSOR)
ds("i_c_ds_max", 410, "µA", src="GP2S700HCP D3-A02201EN, I_C maximum at the same condition",
   sheet=SENSOR)
ds("v_ce_char", 2, "V", src="GP2S700HCP D3-A02201EN, the V_CE I_C is characterized at",
   sheet=SENSOR)
ds("r_load_test", 1, "kΩ", src="GP2S700HCP D3-A02201EN, the load R_L the response time is "
   "specified at", sheet=SENSOR)
ds("t_rf_max_1k", 100, "µs", src="GP2S700HCP D3-A02201EN, t_r and t_f maximum at R_L = 1 kΩ",
   sheet=SENSOR)
ds("t_rf_typ_1k", 20, "µs", src="GP2S700HCP D3-A02201EN, t_r and t_f typical at the same load",
   sheet=SENSOR)
ds("rise_low", 10, "%", src="GP2S700HCP D3-A02201EN, the lower end of the rise-time band",
   sheet=SENSOR)
ds("rise_high", 90, "%", src="GP2S700HCP D3-A02201EN, the upper end", sheet=SENSOR)
gr("fig6_1k", 52, "µs", src="GP2S700HCP D3-A02201EN Figure 6, response time at 1 kΩ", sheet=SENSOR)
gr("fig6_4k7", 71, "µs", src="GP2S700HCP D3-A02201EN Figure 6, read at 4.7 kΩ", sheet=SENSOR)
gr("fig6_10k", 94, "µs", src="GP2S700HCP D3-A02201EN Figure 6, at 10 kΩ", sheet=SENSOR)
# -- bench comparison of the three sensors ----------------------------------
# One sensor at a time on the same board, over the same patch, with the same ball and room light,
# fed from the Teensy's 3.3 V, read by the IR driver through the Teensy's ten-bit converter with a
# 4.7 kΩ pull-down. The jump is the value with the ball lying on the sensor minus the clear value.
_BENCH = "bench comparison, design.md, Rebuilt sensor boards"
_BG = "The detector for these boards"
for _k, _v in [("jump_qre_220", 119), ("jump_qre_100", 241), ("jump_opb_100", 44),
               ("jump_sharp_100", 660)]:
    msr(_k, _v, "steps", src=_BENCH, group=_BG, section=_BG, stated="loose")
for _k, _v in [("noise_qre_220", 0.5), ("noise_qre_100", 0.8), ("noise_opb_100", 0.45),
               ("noise_sharp_100", 0.4)]:
    msr(_k, _v, "steps", src=_BENCH, group=_BG, section=_BG, stated="loose")

# The noise of one value on the clear track under a flickering room light, read through the
# converters. The start-up calibration measures it again on every start.
_START = "At start-up"
_ROOM = ("bench, a QRE1113 with 100 Ω on U1 CH0 in 1000 µs phases, 4 s runs, the emitter's "
         "dark readings giving the room light and the driver's value its spread, the largest "
         "of the runs without movement")
msr("sigma_room", 0.52, "steps", src=_ROOM, group=_START, section=_START, stated="loose")
msr("flicker_room", 10, "%", src=_ROOM + ", the 100 Hz amplitude against the mean room light",
    group=_START, section=_START, stated="loose")

# -- datasheet: onsemi QRE1113 ----------------------------------------------
ds("vf_qre_typ", 1.2, "V", src="QRE1113 onsemi, V_F typical at I_F = 20 mA", sheet=QRE)
ds("vf_qre_max", 1.6, "V", src="QRE1113 onsemi, V_F maximum at I_F = 20 mA", sheet=QRE)
ds("i_f_max_qre", 50, "mA", src="QRE1113 onsemi, continuous forward current", sheet=QRE)
ds("p_led_qre", 75, "mW", src="QRE1113 onsemi, emitter power dissipation", sheet=QRE)
ds("derate_qre", 1.00, "mW/°C", src="QRE1113 onsemi note 1, derated linearly above 25 °C",
   sheet=QRE)
ds("t_derate_qre", 25, "°C", src="QRE1113 onsemi note 1, where the derating starts", sheet=QRE)
ds("i_f_char_qre", 20, "mA", src="QRE1113 onsemi, the forward current I_C(ON) is characterized at",
   sheet=QRE)
_Q25 = "QRE1113 onsemi Figure 8, V_F against ambient temperature, read at 25 °C"
_Q75 = "QRE1113 onsemi Figure 8, V_F against ambient temperature, read at 75 °C"
for _k, _i, _v25, _v75 in [("10ma", 10, 1.22, 1.13), ("20ma", 20, 1.29, 1.20),
                           ("50ma", 50, 1.46, 1.39)]:
    gr("vfq25_" + _k, _v25, "V", src=_Q25, sheet=QRE)
    gr("vfq25_" + _k + "_at", _i, "mA", src=_Q25, sheet=QRE)
    gr("vfq75_" + _k, _v75, "V", src=_Q75, sheet=QRE)
    gr("vfq75_" + _k + "_at", _i, "mA", src=_Q75, sheet=QRE)

# -- datasheet: TT Electronics OPB608A, Rev G --------------------------------
ds("vf_opb_min", 1.0, "V", src="OPB608 Rev G, infrared LED V_F minimum at I_F = 20 mA", sheet=OPB)
ds("vf_opb_max", 1.7, "V", src="OPB608 Rev G, infrared LED V_F maximum at I_F = 20 mA", sheet=OPB)
ds("i_f_max_opb", 50, "mA", src="OPB608 Rev G, OPB608A forward DC current", sheet=OPB)
ds("p_led_opb", 75, "mW", src="OPB608 Rev G, OPB608A total power dissipation", sheet=OPB)
ds("derate_opb", 1.08, "mW/°C", src="OPB608 Rev G note 3, derated linearly", sheet=OPB)
_O20 = "OPB608 Rev G page 6, LED V_F against I_F, read on the 20 °C curve"
_O80 = "OPB608 Rev G page 6, LED V_F against I_F, read on the 80 °C curve"
for _k, _i, _v20, _v80 in [("10ma", 10, 1.26, 1.17), ("20ma", 20, 1.32, 1.23),
                           ("50ma", 50, 1.44, 1.34)]:
    gr("vfo20_" + _k, _v20, "V", src=_O20, sheet=OPB)
    gr("vfo20_" + _k + "_at", _i, "mA", src=_O20, sheet=OPB)
    gr("vfo80_" + _k, _v80, "V", src=_O80, sheet=OPB)
    gr("vfo80_" + _k + "_at", _i, "mA", src=_O80, sheet=OPB)

gr("i_c_at_40c", 92, "%", src="GP2S700HCP D3-A02201EN Figure 4, collector current against ambient "
   "temperature", sheet=SENSOR)
gr("i_c_at_25c", 100, "%", src="GP2S700HCP D3-A02201EN Figure 4 normalizes I_C to its value at "
   "25 °C, which is the curve's anchor", sheet=SENSOR)
gr("fig6_1k_at", 1, "kΩ", src="GP2S700HCP D3-A02201EN Figure 6, the load axis", sheet=SENSOR)
gr("fig6_4k7_at", 4.7, "kΩ", src="GP2S700HCP D3-A02201EN Figure 6, the load axis", sheet=SENSOR)
gr("fig6_10k_at", 10, "kΩ", src="GP2S700HCP D3-A02201EN Figure 6, the load axis", sheet=SENSOR)

# -- datasheet: IRL540N -------------------------------------------------------
gr("rds_irl_typ", 56, "mΩ", sheet=IRL, src="IRL540N, Fig. 1, typical output characteristics at T_J "
   "= 25 °C: the 3.0 V curve passes 1.8 A at V_DS = 0.1 V, below the gate Q1 gets")
ds("qg_irl", 74, "nC", src="IRL540N, Q_g maximum at V_GS = 5.0 V and I_D = 18 A")
ds("vgs_rds_irl", 4.0, "V", src="IRL540N, the lowest V_GS its R_DS(on) is specified at",
   group=LED_BUS, stated="loose")
ds("vgs_th_irl_max", 2.0, "V", src="IRL540N, V_GS(th) maximum",
   group=LED_BUS, stated="loose")
ds("vgs_th_irl_min", 1.0, "V", src="IRL540N, V_GS(th) minimum")
ds("vgs_rating_irl", 16, "V", src="IRL540N, the V_GS I_GSS is specified at")
ds("i_gss", 100, "nA", src="IRL540N, I_GSS maximum at V_GS = ±16 V")
ds("r_leak_test", 1, "MΩ", src="the resistance the gate-leakage bound is taken at")
ds("t_j_max", 175, "°C", sheet=IRL, src="IRL540N, Absolute Maximum Ratings, operating junction "
   "temperature, maximum")
ds("r_th_ja", 62, "°C/W", sheet=IRL, src="IRL540N, Thermal Resistance, junction-to-ambient, "
   "maximum")
ds("p_kit", 0.25, "W", src="the same kit and page: power rating 0.25 W")

# -- datasheet: MCP3008, DS21295D ---------------------------------------------
ds("f_clk", 1.35, "MHz", src="DS21295D, the clock at VDD = 2.7 V", sheet=ADC,
   group=MULTIPLEX, stated="loose")
ds("f_clk_5v", 3.6, "MHz", src="DS21295D, the clock at VDD = 5 V", sheet=ADC)
ds("clocks_protocol", 17, "clocks", src="DS21295D section 5.0", sheet=ADC)
ds("clocks_frame", 24, "clocks", src="DS21295D section 6.1, three whole bytes", sheet=ADC)
ds("acq_clocks", 1.5, "clocks", src="DS21295D, the acquisition window", sheet=ADC)
ds("v_in_over_vdd", 0.6, "V", src="DS21295D Absolute Maximum Ratings, all inputs and outputs with "
   "respect to VSS, −0.6 V to VDD + 0.6 V", sheet=ADC)
ds("c_pin", 7, "pF", src="DS21295D Figure 4-1, the pad capacitance", sheet=ADC)
ds("c_sample", 20, "pF", src="DS21295D Figure 4-1, the sample capacitor", sheet=ADC)
ds("r_switch", 1, "kΩ", src="DS21295D Figure 4-1, the switch resistance, typical", sheet=ADC)
ds("t_do_adc", 200, "ns", src="DS21295D, t_DO at VDD = 2.7 V", sheet=ADC)
ds("t_dis_adc", 100, "ns", src="DS21295D, t_DIS maximum", sheet=ADC)
ds("t_setup_adc", 50, "ns", src="DS21295D, setup and hold", sheet=ADC)
ds("i_adc_idd", 550, "µA", src="DS21295D, IDD maximum", sheet=ADC)
ds("i_adc_vref", 150, "µA", src="DS21295D, the VREF drain", sheet=ADC)
ds("v_ol_adc", 0.4, "V", src="DS21295D, V_OL maximum at I_OL = 1 mA and VDD = 4.5 V", sheet=ADC)
ds("i_ol_adc", 1, "mA", src="DS21295D, the I_OL that V_OL is specified at", sheet=ADC)
ds("vdd_adc_at_vol", 4.5, "V", src="DS21295D, the VDD that V_OL is specified at", sheet=ADC)
ds("vdd_floor", 2.7, "V", src="DS21295D, minimum VDD", sheet=ADC)
ds("vdd_ceiling", 5.5, "V", src="DS21295D, maximum VDD", sheet=ADC)
ds("vref_floor", 0.25, "V", src="DS21295D, minimum VREF", sheet=ADC)
ds("adc_abs_margin", 0.6, "V", src="DS21295D, inputs and outputs rated to VDD + 0.6 V", sheet=ADC)

# -- datasheet: ISO7761F, SLLSER1H --------------------------------------------
ds("i_iso_s1", 10.3, "mA", src="SLLSER1H, the 3.3 V DC row, side 1, every input at its supply",
   sheet=ISO,
   group=PWR, stated="loose")
ds("i_iso_s2", 6.9, "mA", src="SLLSER1H, the same row, side 2", sheet=ISO)
ds("i_iso_ac_s1_1m", 6.5, "mA", src="SLLSER1H, side 1 at 1 Mbps", sheet=ISO)
ds("i_iso_ac_s2_1m", 6.3, "mA", src="SLLSER1H, side 2 at 1 Mbps", sheet=ISO)
ds("i_iso_ac_s1_10m", 7.5, "mA", src="SLLSER1H, side 1 at 10 Mbps", sheet=ISO)
ds("i_iso_ac_s2_10m", 8.6, "mA", src="SLLSER1H, side 2 at 10 Mbps", sheet=ISO)
ds("i_out_iso", 2, "mA", src="SLLSER1H, the I_OH the outputs are specified at", sheet=ISO)
ds("t_pd_iso", 18.5, "ns", src="SLLSER1H, propagation delay maximum at 3.3 V ± 10 % over the full "
   "temperature range", sheet=ISO)
ds("vcc_iso_max", 5.5, "V", src="SLLSER1H, recommended operating conditions, VCC1 and VCC2 "
   "maximum", sheet=ISO)
ds("skew_iso", 4.4, "ns", src="SLLSER1H, channel-to-channel skew maximum", sheet=ISO)
ds("r_in_iso", 1.5, "MΩ", src="SLLSER1H Figure 7-3, the internal input pull-down", sheet=ISO,
   group=RAILS, stated="loose")
ds("uvlo_lo", 1.7, "V", src="SLLSER1H, the lower undervoltage lockout threshold", sheet=ISO)
ds("uvlo_hi", 2.25, "V", src="SLLSER1H, the upper threshold", sheet=ISO)
ds("v_il_factor", 30, "%", src="SLLSER1H, V_IL guaranteed at 0.3 × VCC", sheet=ISO)
ds("v_ih_factor", 70, "%", src="SLLSER1H, V_IH guaranteed at 0.7 × VCC", sheet=ISO)
ds("iso_rate_lo", 1, "MHz", src="SLLSER1H, the lower AC row, a data rate of 1 Mbps", sheet=ISO)
ds("iso_rate_hi", 10, "MHz", src="SLLSER1H, the upper AC row, a data rate of 10 Mbps", sheet=ISO)
dec("bits_per_clock", 2, "", src="the bits a square clock carries per period, which is how "
    "SLLSER1H states its data rates for a clock input")

# -- base quantities ----------------------------------------------------------
with MODEL.block(stated=False):
    fig("v_mod_min", "V", "v_mod_nom * (1 - mod_tol.raw)")
    fig("v_mod_max", "V", "v_mod_nom * (1 + mod_tol.raw)")
    fig("socket_drop", "mV", "n_contacts.raw * contact_r * i_tot", moves="+contact_r +i_led_worst")
    fig("v_out_min", "V", "v_mod_min - socket_drop", moves="+v_mod_nom -mod_tol -contact_r")
    fig("v_out_max", "V", "v_mod_max * (1 + working_margin.raw)",
        moves="+v_mod_nom +mod_tol +working_margin")
MODEL.range("v_mod_min", "v_mod_max", nominal="v_mod_nom")
MODEL.range("v_out_min", "v_out_max")


def _vf75(vf75_10ma, vf75_10ma_at, vf75_50ma, vf75_50ma_at, i):
    """The 75 °C curve of Figure 3, between the two points it publishes."""
    return interp_log([(vf75_10ma_at, vf75_10ma), (vf75_50ma_at, vf75_50ma)], i)


fig("v_f_75c_at_t_a", "V",
    "_vf75(vf75_10ma, vf75_10ma_at, vf75_50ma, vf75_50ma_at, i_f_max_at_t_a)", stated=False)
fig("v_ds_irl_typ", "mV", "i_bus * rds_irl_typ", stated=False)
fig("v_ds_irl", "mV", "i_bus * rds_irl_est",
    group=LED_BUS, stated="loose")
def _vf_on(r, v_rail, curve):
    """The forward voltage an emitter settles at through r, read on the curve."""
    return interp_log(curve, _i_led_at(r, v_rail, curve))


with MODEL.block(stated=False):
    # the QRE1113's V_F where the worst case settles, on Figure 8's 75 °C reading
    fig("vf_qre_most", "V", "_vf_on(r_led, v_out_max, [(vfq75_10ma_at, vfq75_10ma), "
        "(vfq75_20ma_at, vfq75_20ma), (vfq75_50ma_at, vfq75_50ma)])",
        moves="+vfq75_10ma +vfq75_20ma", stated=False)
    # the nominal case settles under 10 mA, the lowest current Figure 8 plots
    fig("u_r_nominal", "V", "v_mod_nom - vfq25_10ma - _to_printed(v_ds_irl_typ, 'mV', 1)",
        moves="+v_mod_nom -vfq25_10ma")
    fig("u_r_most", "mV", "v_out_max - vf_qre_most", moves="+v_out_max -vfq75_10ma",
        group="where", section=KNOB_BOARD, stated=True)
    fig("u_r_least", "V", "v_out_min - vf_qre_max - _to_printed(v_ds_irl, 'mV', 0)",
        moves="+v_out_min -vf_qre_max -rds_irl_est")
    fig("u_r_most_sharp", "mV", "v_out_max - vf75_10ma", moves="+v_out_max -vf75_10ma",
        group="where", section=KNOB_BOARD, stated=True)
    # two emitters share an inlane board's resistor, so each sees twice its value
    fig("vf_qre_most_inlane", "V", "_vf_on(2 * r_led_inlane, v_out_max, "
        "[(vfq75_10ma_at, vfq75_10ma), (vfq75_20ma_at, vfq75_20ma), (vfq75_50ma_at, vfq75_50ma)])",
        moves="+vfq75_10ma +vfq75_20ma", stated=False)
    fig("u_r_most_inlane", "V", "v_out_max - vf_qre_most_inlane", moves="+v_out_max -vfq75_10ma",
        stated=False)
    # the exit channel's QRE1113 behind its smaller resistor, on the same 75 °C reading
    fig("vf_qre_most_exit", "V", "_vf_on(r_led_exit, v_out_max, [(vfq75_10ma_at, vfq75_10ma), "
        "(vfq75_20ma_at, vfq75_20ma), (vfq75_50ma_at, vfq75_50ma)])",
        moves="+vfq75_20ma +vfq75_50ma", stated=False)
    fig("u_r_most_exit", "V", "v_out_max - vf_qre_most_exit", moves="+v_out_max -vfq75_20ma",
        stated=False)
    # and four on the upper sensors board, so each sees four times its value
    # each settles under 10 mA, the lowest current Figure 8 plots, on the line through 10 and 20 mA
    fig("vf_qre_most_upper", "V", "_vf_on(n_upper.raw * r_led_upper, v_out_max, "
        "[(vfq75_10ma_at, vfq75_10ma), (vfq75_20ma_at, vfq75_20ma), (vfq75_50ma_at, vfq75_50ma)])",
        moves="+vfq75_10ma -vfq75_20ma", stated=False)
    fig("u_r_most_upper", "V", "v_out_max - vf_qre_most_upper", moves="+v_out_max -vfq75_10ma",
        stated=False)
    # The OPB608A's V_F curves are typical. The lowest unit is taken to fall with
    # temperature as the typical one does at 20 mA between its 20 °C and 80 °C curves.
    fig("vf_opb_hot", "V", "vf_opb_min - (vfo20_20ma - vfo80_20ma)",
        moves="+vf_opb_min -vfo20_20ma +vfo80_20ma", stated=False)
    fig("u_r_most_opb", "mV", "v_out_max - vf_opb_hot", moves="+v_out_max -vf_opb_min",
        group="where", section=KNOB_BOARD, stated=True)
# V_DS against U_R is what one more pass of the V_DS to I_bus loop would move the current by
fig("v_ds_of_u_r_least", "%", "v_ds_irl / u_r_least", stated=False)
with MODEL.block(stated=False):
    fig("i_led_nominal", "mA", "u_r_nominal / r_led", moves="+v_mod_nom -vfq25_10ma -r_led")
    fig("i_led_worst", "mA", "u_r_most / r_led", moves="+v_out_max -vfq75_10ma -r_led")
    fig("i_led_worst_sharp", "mA", "u_r_most_sharp / r_led_sharp",
        moves="+v_out_max -vf75_10ma -r_led_sharp")
    fig("i_led_worst_opb", "mA", "u_r_most_opb / r_led_opb",
        moves="+v_out_max -vf_opb_min -r_led_opb")
    fig("i_led_least", "mA", "u_r_least / r_led", moves="+v_out_min -vf_qre_max -r_led")
    fig("i_led_worst_exit", "mA", "u_r_most_exit / r_led_exit",
        moves="+v_out_max -vfq75_20ma -r_led_exit", stated=False)
    # through an inlane board's resistor, both emitters together
    fig("i_led_worst_inlane", "mA", "u_r_most_inlane / r_led_inlane",
        moves="+v_out_max -vfq75_10ma -r_led_inlane")
    # through the upper sensors board's resistor, its four emitters together
    fig("i_led_worst_upper", "mA", "u_r_most_upper / r_led_upper",
        moves="+v_out_max -vfq75_10ma -r_led_upper")

    # the break beam's emitter: its sheet gives no least forward voltage, so the most
    # current is taken with none left
    fig("i_led_worst_drain", "mA", "v_out_max / r_led", "up", moves="+v_out_max -r_led")

    # Taken on a new board, where nothing sits between the collector and the rail. The three stock
    # channels draw less through the 1.585 kΩ of each, so counting every channel at this figure is the
    # safe side of the budget.
    fig("i_c", "mA", "v_out_max / (r_col_new + r_pd)", moves="+v_out_max -r_pd")
    fig("i_adc_one", "mA", "i_adc_idd + i_adc_vref")
    fig("i_adc_both", "mA", "2 * i_adc_one")
    fig("i_bus", "mA",
        "(n_channels.raw - n_stock.raw - n_opb.raw - n_drain.raw - n_exit.raw "
        "- 2 * n_inlane_boards.raw - n_upper.raw) * i_led_worst "
        "+ n_inlane_boards.raw * i_led_worst_inlane + i_led_worst_upper "
        "+ n_stock.raw * i_led_worst_sharp + n_opb.raw * i_led_worst_opb "
        "+ n_drain.raw * i_led_worst_drain + n_exit.raw * i_led_worst_exit",
        moves="+n_channels +v_out_max +n_stock +n_opb +n_drain +n_exit +n_inlane_boards -r_led "
        "-r_led_sharp -r_led_opb -r_led_exit -r_led_inlane -r_led_upper")
    fig("i_tot", "mA", "i_bus + n_channels.raw * i_c + i_adc_both + i_iso_s2",
        moves="+i_led_worst +n_channels +i_adc_idd -r_led -r_led_sharp",
        group=SUPPLY, stated="loose")
    # channels 1 to 8: the three stock boards, the scoop's, the left inlanes' pair and the rest
    fig("i_tot_eight", "mA",
        "(n_eight.raw - n_stock.raw - n_opb.raw - 2) * i_led_worst + i_led_worst_inlane"
        " + n_stock.raw * i_led_worst_sharp + n_opb.raw * i_led_worst_opb"
        " + n_eight.raw * i_c + i_adc_one + i_iso_s2")
    # the bench feeds one converter's channels from the Teensy's 3V3 pin at most
    fig("i_tot_bench", "mA", "i_tot_eight + i_iso_s1", moves="+i_iso_s1 -r_led",
        group=PWR, stated="loose")

fig("i_dark", "mA", "n_channels.raw * i_c + i_adc_both + i_iso_s2", stated=False)

# -- I_fixed ------------------------------------------------------------------
fig("i_fixed_module", "mA", "i_adc_both + i_iso_s2",
    group="where", section=KNOB_BOARD, stated=True)
fig("i_fixed_teensy", "mA", "i_adc_both + i_iso_s1 + i_iso_s2",
    group="where", section=KNOB_BOARD, stated=True)
with MODEL.block(stated=False):
    fig("left_teensy", "mA", "i_teensy_3v3 - i_fixed_teensy - n_eight.raw * i_c", "down")
    fig("left_module", "mA", "i_module - i_fixed_module - n_channels.raw * i_c", "down")

# -- dissipation, one line per part -------------------------------------------
    fig("p_q1", "mW", "i_bus ** 2 * rds_irl_est", moves="+i_led_worst +rds_irl_est -r_led")
    fig("t_j_q1", "°C", "t_a + p_q1 * r_th_ja", "up",
        moves="+t_a +i_led_worst +rds_irl_est +r_th_ja")
with MODEL.block(stated=False):
    fig("p_r_led", "mW", "i_led_worst ** 2 * r_led", moves="+v_out_max -r_led")
    fig("p_r_led_pct", "%", "p_r_led / p_kit")

fig("p_r_led_sharp", "mW", "i_led_worst_sharp ** 2 * r_led_sharp", moves="+v_out_max -r_led_sharp",
    stated=False)
fig("p_r_led_sharp_pct", "%", "p_r_led_sharp / p_kit", stated=False)
fig("p_r_led_inlane", "mW", "i_led_worst_inlane ** 2 * r_led_inlane",
    moves="+v_out_max -r_led_inlane", stated=False)
fig("p_r_led_inlane_pct", "%", "p_r_led_inlane / p_kit", stated=False)
fig("p_r_led_upper", "mW", "i_led_worst_upper ** 2 * r_led_upper",
    moves="+v_out_max -r_led_upper", stated=False)
fig("p_r_led_upper_pct", "%", "p_r_led_upper / p_kit", stated=False)
fig("p_r_led_opb", "mW", "i_led_worst_opb ** 2 * r_led_opb", moves="+v_out_max -r_led_opb",
    stated=False)
fig("p_r_led_exit", "mW", "i_led_worst_exit ** 2 * r_led_exit", moves="+v_out_max -r_led_exit",
    stated=False)
fig("p_r_led_opb_pct", "%", "p_r_led_opb / p_kit", stated=False)

with MODEL.block(stated=False):
    # A new board's node reaches the rail, a stock board's only the divider's share of it.
    fig("u_node_max", "V", "v_out_max * r_pd / (r_col_new + r_pd)", moves="+v_out_max")
    fig("p_r_pd", "mW", "u_node_max ** 2 / r_pd")
    fig("p_r_pd_pct", "%", "p_r_pd / p_kit")

# Each resistor of the DOUT path at the end of its tolerance that hurts the figure it enters.
fig("r_dout_lo", "kΩ", "r_dout * (1 - kit_tol)", moves="+r_dout -kit_tol", stated=False)
fig("r_dout_hi", "kΩ", "r_dout * (1 + kit_tol)", moves="+r_dout +kit_tol", stated=False)
fig("r_dout_pu_lo", "kΩ", "r_dout_pu * (1 - kit_tol)", moves="+r_dout_pu -kit_tol", stated=False)
fig("r_miso_hi", "kΩ", "r_miso * (1 + kit_tol)", moves="+r_miso +kit_tol", stated=False)

# The most a converter sinks while it pulls DOUT low, both resistors at their low end.
fig("i_dout_low", "mA", "v_out_max / (r_dout_lo + r_dout_pu_lo)", "up",
    moves="+v_out_max +kit_tol -r_dout -r_dout_pu", stated=False)

with MODEL.block(stated=False):
    # R36 dissipates most at that current with its low end.
    fig("p_r36", "mW", "i_dout_low ** 2 * r_dout_pu_lo")
    fig("p_r36_pct", "%", "p_r36 / p_kit")
    fig("v_gate_max", "V", "v_out_max * r_gate_pd / (r_gate_pd + r_gate)",
        moves="+v_out_max +r_gate_pd -r_gate")
    fig("p_r35", "µW", "v_gate_max ** 2 / r_gate_pd")
    fig("p_r37", "µW", "i_dout_low ** 2 * r_dout_hi", "up")
    fig("p_r39", "µW", "i_adc_both ** 2 * r_ref",
        group=PARTS, stated="loose")
    fig("i_gate_divider", "µA", "v_mod_nom / r_gate_pd")
    fig("p_r33", "µW", "i_gate_divider ** 2 * r_gate")

# -- 220 Ω, the emitter series resistor ---------------------------------------
    fig("p_kit_over_p_r_led", "×", "p_kit / p_r_led")
    fig("i_at_e12_below", "mA", "u_r_at_i_f_max / r_led_e12_below")
    fig("p_at_e12_below", "mW", "i_at_e12_below ** 2 * r_led_e12_below")
    fig("p_at_e12_below_pct", "%", "p_at_e12_below / p_kit")


def _i_led_at(r, v_rail, curve):
    """The emitter current through r, V_F read at the current it settles at.

    The seed is any current inside the curve; the loop leaves it behind.
    """
    i = curve[0][0]
    for _ in range(60):
        i = (v_rail - interp_log(curve, i)) / r
    return i


def _bisect_r(target_power, v_rail, curve, lo, hi):
    """The resistor at which the emitter branch dissipates target_power."""
    for _ in range(60):
        mid = (lo + hi) / 2
        if _i_led_at(mid, v_rail, curve) ** 2 * mid > target_power:
            lo = mid
        else:
            hi = mid
    return (lo + hi) / 2


with MODEL.block(stated=False):
    def _i_f_max_at_t_a(i_f_knee, i_f_end, i_f_knee_at, i_f_end_at, t_a):
        span = (t_a - i_f_knee_at) / (i_f_end_at - i_f_knee_at)
        return i_f_knee - (i_f_knee - i_f_end) * span.raw
    fig("i_f_max_at_t_a", "mA", _i_f_max_at_t_a, "down", moves="+i_f_knee -t_a",
        group="Emitter, stock board", section=KNOB_CHANNEL, stated=True)

    # The QRE1113 and the OPB608A give a power rating derated above 25 °C, so the current
    # their emitters stand at T_A is that power over V_F at its table maximum.
    fig("p_led_qre_at_t_a", "mW", "p_led_qre - derate_qre * (t_a - t_derate_qre)", "down",
        moves="+p_led_qre -derate_qre -t_a")
    fig("i_f_max_qre_at_t_a", "mA", "p_led_qre_at_t_a / vf_qre_max", "down",
        moves="+p_led_qre -derate_qre -t_a -vf_qre_max",
        group="Emitter, QRE1113", section=KNOB_CHANNEL, stated=True)
    fig("p_led_opb_at_t_a", "mW", "p_led_opb - derate_opb * (t_a - t_derate_qre)", "down",
        moves="+p_led_opb -derate_opb -t_a")
    fig("i_f_max_opb_at_t_a", "mA", "p_led_opb_at_t_a / vf_opb_max", "down",
        moves="+p_led_opb -derate_opb -t_a -vf_opb_max",
        group="Emitter, OPB608A", section=KNOB_CHANNEL, stated=True)
    fig("i_f_max_over_worst", "×", "i_f_max_qre_at_t_a / i_led_worst")
    fig("i_f_max_over_sharp", "×", "i_f_max_at_t_a / i_led_worst_sharp", moves="-t_a")
    fig("i_f_max_over_opb", "×", "i_f_max_opb_at_t_a / i_led_worst_opb", moves="-t_a")

# -- Q1 and the IRL540N -------------------------------------------------------
    fig("v_gate_min", "V", "v_out_min * r_gate_pd / (r_gate_pd + r_gate)")
    fig("v_ds_at_1ohm", "mV", "i_bus * rds_hypothetical")
    fig("v_ds_at_1ohm_pct", "%", "v_ds_at_1ohm / u_r_most")
    fig("gate_over_th_irl", "V", "v_mod_nom - vgs_th_irl_max")

# -- phase-start droop --------------------------------------------------------
with MODEL.block(stated=False):
    fig("delta_i", "mA", "i_tot - i_dark", moves="+v_out_max +n_channels -r_led",
        group=PARTS, stated="loose")
    fig("c_module_derated", "µF", "2 * c_module_printed * derate.raw")
    fig("c5_derated", "µF", "c_entry * derate.raw")
    fig("c_total_derated", "µF", "c_module_derated + c5_derated")


def _droop(di, f, c):
    return di / (2 * PI * f * c)


with MODEL.block(stated=False):
    fig("droop_75k", "mV", "_droop(delta_i, f_c_example, c_total_derated)")
    fig("droop_20k", "mV", "_droop(delta_i, f_c_pess, c_total_derated)",
        moves="+delta_i -c_entry -f_c_pess")
    fig("droop_module_20k", "mV", "_droop(delta_i, f_c_pess, c_module_derated)")
    fig("droop_module_10k", "mV", "_droop(delta_i, f_c_worst, c_module_derated)")
    fig("transient_scaled_pwm", "mV", "transient_pwm * (delta_i / transient_step)")
    fig("transient_scaled_psm", "mV", "transient_psm * (delta_i / transient_step)")
    fig("floor_margin_c5", "mV", "v_out_min - droop_20k - vdd_floor")
    fig("floor_margin_module", "mV", "v_out_min - droop_module_10k - vdd_floor")
    fig("droop_of_u_r", "%", "droop_20k / u_r_most")

    fig("c5_esr_bound", "Ω", "droop_20k / delta_i")
    fig("esr_at_2ohm", "mV", "delta_i * esr_electrolytic")
    fig("psm_band_mv", "mV", "psm_band.raw * v_mod_nom")
    fig("pulse_overshoot_c5", "mV", "pulse_overshoot_module * (c_module_derated / c_total_derated)")

# The comparator lets the rail fall through its band before a burst refills it, and the
# last pulse overshoots the top. The dark-phase load drains that span from the capacitance,
# so a burst comes every C times the span over the load: soonest at the most the dark phase
# draws, latest at the converters and the isolator alone.
fig("psm_burst_ripple", "mV", "psm_band_mv + pulse_overshoot_c5", stated=False)
fig("t_burst_module", "µs", "c_module_derated * (psm_band_mv + pulse_overshoot_module) / i_dark",
    stated=False)
fig("t_burst_fast", "µs", "c_total_derated * psm_burst_ripple / i_dark", stated=False)
fig("t_burst_slow", "µs", "c_total_derated * psm_burst_ripple / i_fixed_module", stated=False)
fig("burst_freq_high", "kHz", "1 / t_burst_fast", stated=False)
fig("burst_freq_low", "kHz", "1 / t_burst_slow",
    group=SUPPLY, stated="loose")
# R39 and C6 settle the reference to the mean of the branch's load in a few time constants.
dec("n_tau_settle", 5, "", src="the time constants a first-order filter takes to settle within 1 %")
fig("tau_ref", "µs", "r_ref * c_ref * derate.raw", stated=False)
fig("t_ref_settle", "ms", "n_tau_settle.raw * tau_ref", stated=False)

# The reference overshoots with the rail when the bus lets go, so the readings are unaffected.
fig("vcc2_excursion", "V", "v_mod_max + vcc2_overshoot", stated=False)

# -- the module's input -------------------------------------------------------
fig("sag_margin", "V", "v_ir_end - v_mod_in_min", "down", stated=False)

# -- R39 and C6 at the reference ----------------------------------------------
with MODEL.block(stated=False):
    fig("z_c6_at_fsw", "Ω", "1 / (2 * PI * f_sw * c_ref * derate.raw)")
    fig("filter_attenuation", "dB", "db(r_ref / z_c6_at_fsw)")
    fig("filter_corner", "Hz", "1 / (2 * PI * r_ref * c_ref * derate.raw)", moves="-r_ref -c_ref")
    fig("ripple_left", "mV", "psm_burst_ripple * (filter_corner / burst_freq_low)",
        moves="+psm_burst_ripple -r_ref -c_ref -burst_freq_low")
    fig("r39_offset", "mV", "i_adc_both * r_ref", moves="+r_ref +i_adc_idd",
        group=SUPPLY, stated="loose")
    fig("v_ref_min", "V", "v_out_min - r39_offset")
    fig("v_ref_max", "V", "v_out_max - r39_offset", moves="+v_out_max -r_ref")
MODEL.range("v_ref_min", "v_ref_max")
with MODEL.block(stated=False):
    fig("ripple_of_v_ref", "%", "ripple_left / v_ref_max")
    fig("ripple_steps_full", "step", "Q(2 ** bits.raw) * ripple_of_v_ref.raw")


fig("z_10uh_at_fsw", "Ω", "2 * PI * f_sw * l_bead_alt", stated=False)
fig("z_10uh_at_burst", "Ω", "2 * PI * burst_freq_low * l_bead_alt", stated=False)

# -- the reference correction -------------------------------------------------
with MODEL.block(stated=False):
    fig("dark_steps", "steps", "dark_reading / step_max", moves="+dark_reading -v_ref_max",
        group=DRIVER, stated="loose")

    # What the correction can move is (k - 1) times the dark reading. Inverting it
    # gives the k - 1 at which it would move one converter step, which needs no
    # figure for the module's unpublished load regulation.
    fig("correction_worth_at", "%", "Q(1) / dark_steps", moves="+v_ref_max -dark_reading")

fig("one_step_of_rail", "mV", "v_mod_nom / Q(2 ** bits.raw)", stated=False)


# The rail differs between the phases by the same amount every time only while each phase finds the
# module in one mode. It leaves PWM for power-save where the inductor's current turns discontinuous.
# The dark phase sits under that current and the lit phase above it.
fig("dcm_boundary", "mA",
    "(v_in_machine - v_mod_nom) * v_mod_nom / (v_in_machine * l_mod * f_sw) / 2",
    moves="-l_mod -f_sw", stated=False)


fig("signal_follows_rail", "×", "v_mod_nom / u_r_nominal", stated=False)
fig("reading_over_window", "%", "(signal_follows_rail - Q(1)) * mod_tol.raw", stated=False)

# -- acquisition --------------------------------------------------------------
with MODEL.block(stated=False):
    fig("c_node", "pF", "c_pin + c_sample")
    fig("tau_adc", "ns", "r_pd * c_node + r_switch * c_sample", moves="+r_pd +c_sample +r_switch")
    fig("acq_window", "µs", "acq_clocks.raw / f_clk", moves="+acq_clocks -f_clk")
    fig("window_in_tau", "τ_adc", "acq_window / tau_adc",
        moves="+acq_clocks -f_clk -r_pd -c_sample")

fig("tau_needed", "τ_adc", "ln(Q(2 ** bits.raw))", stated=False)
fig("window_over_needed", "×", "window_in_tau / tau_needed", stated=False)
with MODEL.block(stated=False):
    fig("window_at_3x_switch", "τ_adc",
        "acq_window / (r_pd * c_node + switch_r_factor.raw * r_switch * c_sample)")
    fig("previous_channel_left", "steps", "exp(-window_in_tau) * Q(2 ** bits.raw)")

# -- R37, R38, R36, R34, U3 ---------------------------------------------------
    fig("dout_contention", "mA", "v_out_max / (2 * r_dout_lo)", "up",
        moves="+v_out_max +kit_tol -r_dout")
    fig("dout_low_level", "V",
        "v_ol_adc + (v_out_max - v_ol_adc) * r_dout_hi / (r_dout_hi + r_dout_pu_lo)", "up",
        moves="+v_out_max +r_dout +v_ol_adc +kit_tol -r_dout_pu")
    fig("guaranteed_low", "V", "v_il_factor.raw * v_out_min", "down")
with MODEL.block(stated=False):

    # MISO sits on side 1, which runs from the Teensy's own 3.3 V.
    fig("miso_contention", "mA", "v_3v3_max / (r_miso * (1 - kit_tol))", "up",
        moves="+v_3v3_max +kit_tol -r_miso")

    # What U3 draws at the clock's data rate, between the sheet's AC rows. The DC row, every input
    # at its supply, is the higher one, so the budgets take that.
    def _i_iso_ac_s1(i_iso_ac_s1_1m, i_iso_ac_s1_10m, f_clk, iso_rate_lo, iso_rate_hi,
                     bits_per_clock):
        f = (bits_per_clock.raw * f_clk - iso_rate_lo) / (iso_rate_hi - iso_rate_lo)
        return i_iso_ac_s1_1m + (i_iso_ac_s1_10m - i_iso_ac_s1_1m) * f.raw
    fig("i_iso_ac_s1", "mA", _i_iso_ac_s1, stated=False)

    def _i_iso_ac_s2(i_iso_ac_s2_1m, i_iso_ac_s2_10m, f_clk, iso_rate_lo, iso_rate_hi,
                     bits_per_clock):
        f = (bits_per_clock.raw * f_clk - iso_rate_lo) / (iso_rate_hi - iso_rate_lo)
        return i_iso_ac_s2_1m + (i_iso_ac_s2_10m - i_iso_ac_s2_1m) * f.raw
    fig("i_iso_ac_s2", "mA", _i_iso_ac_s2)
    fig("c_dout", "pF", "stray_dout + c_iso_lead")
    fig("t_r37_net", "ns", "r_dout_hi * c_dout")
    fig("t_r34_net", "ns", "r_miso_hi * stray_miso")
    fig("half_period", "ns", "1 / (2 * f_clk)", moves="-f_clk")
    fig("dout_round_trip", "ns", "2 * t_pd_iso + t_do_adc + t_r37_net + t_r34_net",
        moves="+t_pd_iso +t_do_adc +r_dout +r_miso")

# -- the read block and the phase ---------------------------------------------
    fig("t_conversion", "µs", "clocks_frame.raw / f_clk", moves="+clocks_frame -f_clk")
    fig("block_16", "µs", "n_channels.raw * t_conversion")
    fig("block_8", "µs", "n_eight.raw * t_conversion")
    fig("budget_16", "µs",
        "ceil_to(n_channels.raw * (t_conversion + t_ovh), 'µs', budget_grain.to('µs'))",
        moves="+n_channels +t_ovh +clocks_frame -f_clk")
    fig("first_read_16", "µs", "t_phase - budget_16 - t_jitter",
        moves="+t_phase +f_clk -n_channels -t_ovh -t_jitter")

def _channels_the_phase_holds(t_phase, t_conversion, t_ovh, t_half_slowest, t_jitter,
                              budget_grain):
    grain, n = budget_grain.to("µs"), 1
    while ceil_to((n + 1) * (t_conversion + t_ovh), "µs", grain) \
            + t_half_slowest + t_jitter <= t_phase:
        n += 1
    return Q(n)
fig("channels_the_phase_holds", "", _channels_the_phase_holds, stated=False)

# -- every resistor's window: the least and the most a fitted value may be, its
# tolerance and the rail's ends taken where they hurt
# The emitter resistors between the single-channel bound and the characterizing point.
fig("r_led_min", "Ω", "r_min_single / (1 - kit_tol)", "up",
    moves="+v_out_max +kit_tol +t_a -p_led_qre", stated=False)
fig("r_led_min_stock", "Ω", "r_min_single_sharp / (1 - kit_tol)", "up",
    moves="+v_out_max +kit_tol +t_a -i_f_knee -vf75_50ma", stated=False)
fig("r_led_min_opb", "Ω", "r_min_single_opb / (1 - kit_tol)", "up",
    moves="+v_out_max +kit_tol +t_a -p_led_opb", stated=False)
fig("r_led_max", "Ω", "knob_r_upper / (1 + kit_tol)", "down",
    moves="+v_out_min -i_f_char -vf_table_max -kit_tol", stated=False)

# The pull-down between its resolution floor and the acquisition wall.
fig("r_pd_min", "kΩ", "r_pd_floor / (1 - kit_tol)", "up", moves="+r_pd_floor +kit_tol",
    stated=False)
fig("r_pd_max", "kΩ", "knob_pd_acq_wall / (1 + kit_tol)", "down",
    moves="+acq_clocks -f_clk -c_sample -kit_tol", stated=False)

with MODEL.block(stated=False):
    # The gate edge the phase tolerates. The LED bus has its current by the end of the edge, and
    # from there a channel needs the sign inversion's τ · ln 2 before it carries more of this
    # phase than of the last, so the edge may last until the first read less that.
    fig("gate_charge_limit", "µs", "first_read_16 - sign_inversion", "down",
        moves="+t_phase +f_clk -n_channels -t_ovh -t_jitter -tau_sensor")

    # R33: at its low end the gate's charging current stays inside the isolator output's 2 mA on
    # the rail's high end, and at its high end the IRL540N's charge still lands within the gate
    # edge the phase tolerates on the rail's low end.
    fig("r_gate_min", "kΩ", "v_out_max / (i_out_iso * (1 - kit_tol))", "up",
        moves="+v_out_max +kit_tol -i_out_iso")
    fig("r_gate_max", "kΩ", "gate_charge_limit * v_out_min / (2 * qg_irl * (1 + kit_tol))", "down",
        moves="+gate_charge_limit +v_out_min -qg_irl -kit_tol")

# R34: at its low end the Teensy and U3 drive against each other inside the isolator's 2 mA,
# and at its high end a DOUT bit still comes home inside the half period.
fig("r_miso_min", "kΩ", "v_3v3_max / (i_out_iso * (1 - kit_tol))", "up",
    moves="+v_3v3_max +kit_tol -i_out_iso", stated=False)
fig("r_miso_max", "kΩ",
    "(half_period - 2 * t_pd_iso - t_do_adc - t_r37_net) / (stray_miso * (1 + kit_tol))", "down",
    moves="-f_clk -t_pd_iso -t_do_adc -r_dout -stray_dout -c_iso_lead -stray_miso -kit_tol",
    stated=False)

# R35: at its low end it still leaves the gate above the IRL540N's highest threshold behind
# R33 at its high end, and at its high end the gate's leakage still holds the IRL540N's
# lowest threshold off.
fig("r_gate_pd_min", "kΩ",
    "r_gate * (1 + kit_tol) * vgs_th_irl_max / ((v_out_min - vgs_th_irl_max) * (1 - kit_tol))",
    "up", moves="+r_gate +kit_tol +vgs_th_irl_max -v_out_min", stated=False)
fig("r_gate_pd_max", "kΩ", "vgs_th_irl_min / (i_gss * (1 + kit_tol))", "down",
    moves="+vgs_th_irl_min -i_gss -kit_tol", stated=False)

# The share of the rail R37 may take of the swing above V_OL and still leave a guaranteed low.
# The pull-up and the threshold both follow the rail, and the margin shrinks with it, so the
# rail's low end is the one that governs.
fig("dout_share_max", "", "(v_il_factor * v_out_min - v_ol_adc) / (v_out_min - v_ol_adc)",
    moves="+v_il_factor +v_out_min -v_ol_adc", stated=False)

# R36: at its low end, against R37 at its high end, it still leaves that low; at its high end
# it still holds a high against the isolator's pull-down at the input.
fig("r_dout_pu_min", "kΩ", "r_dout_hi * (1 - dout_share_max) / (dout_share_max * (1 - kit_tol))",
    "up", moves="+r_dout +kit_tol +v_ol_adc -v_il_factor -v_out_min", stated=False)
fig("r_dout_pu_max", "kΩ", "r_in_iso * (1 - v_ih_factor) / (v_ih_factor * (1 + kit_tol))", "down",
    moves="+r_in_iso -v_ih_factor -kit_tol", stated=False)

# R37 and R38: at their low end two converters fighting stay inside the current the design
# allows them, and at their high end, against R36 at its low end, the low still holds.
fig("r_dout_min", "kΩ", "v_out_max / (2 * i_dout_contention_max * (1 - kit_tol))", "up",
    moves="+v_out_max +kit_tol -i_dout_contention_max", stated=False)
fig("r_dout_max", "kΩ", "r_dout_pu_lo * dout_share_max / ((1 - dout_share_max) * (1 + kit_tol))",
    "down", moves="+r_dout_pu +v_il_factor +v_out_min -kit_tol -v_ol_adc", stated=False)

# R39: at its low end the reference ripple a full-scale reading carries stays under its
# ceiling, and at its high end the converters behind it, with the phase-start droop, stay
# above their floor.
# derate cancels: C6 and the capacitance that sets the burst rate derate alike
fig("r_ref_min", "Ω", "psm_burst_ripple * Q(2 ** bits.raw) / (ripple_steps_max.raw * v_ref_min * "
    "2 * PI * c_ref * derate.raw * burst_freq_low * (1 - kit_tol))", "up",
    moves="+psm_burst_ripple +bits +kit_tol -ripple_steps_max -c_ref -burst_freq_low",
    stated=False)
fig("r_ref_max", "Ω", "(v_out_min - droop_20k - vdd_floor) / (i_adc_both * (1 + kit_tol))", "down",
    moves="+v_mod_nom -vdd_floor -i_adc_idd -kit_tol", stated=False)

# -- the gate resistor --------------------------------------------------------
fig("gate_i_peak", "mA", "v_mod_nom / r_gate", moves="+v_mod_nom -r_gate", stated=False)
with MODEL.block(stated=False):
    fig("gate_time_irl", "µs", "qg_irl / (gate_i_peak / 2)", moves="+qg_irl +r_gate -v_mod_nom")
    fig("gate_time_of_phase", "%", "gate_time_irl / t_phase")
    fig("gate_peak_at_100r", "mA", "v_mod_nom / r_led_sharp")
    fig("gate_peak_over_iso", "×", "gate_peak_at_100r / i_out_iso")

fig("led_settled_before_read", "µs", "first_read_16 - gate_time_irl", stated=False)

# -- the signal pull-down -----------------------------------------------------
with MODEL.block(stated=False):

    # A new board's node reaches the rail, which is above VREF but far inside what the part tolerates:
    # a reading there clips at full scale, and a clipped channel is the flooded one the design rejects
    # anyway. What has to hold is the absolute maximum, and that is a different figure.
    # The node it is compared with rides the same rail, so both take its top.
    fig("v_in_abs_max", "V", "v_out_max + v_in_over_vdd", "down", moves="+v_out_max +v_in_over_vdd",
        tracks="v_out_max")
    fig("signal_settled", "V", "i_photo * r_pd", moves="+i_photo +r_pd")
    fig("step_nominal", "mV", "(v_mod_nom - r39_offset) / Q(2 ** bits.raw)", stated=False)
    fig("signal_steps_nominal", "steps", "signal_settled / step_nominal")
    fig("signal_steps_max", "steps", "signal_settled / step_max", moves="+i_photo +r_pd -v_out_max")

def _swing_sensor(first_read_16, tau_sensor, t_phase):
    x = exp(-(t_phase / tau_sensor))
    return Q(1) - 2 * exp(-(first_read_16 / tau_sensor)) / (1 + x)
fig("swing_sensor", "%", _swing_sensor, moves="+t_phase -tau_sensor -n_channels", stated=False)

fig("signal_steps_first_read", "steps", "signal_steps_max * swing_sensor.raw", stated=False)

# The load costs headroom rather than buying it, so the three stock channels are the worst case
# for every ambient figure below and the new boards have more room than these say.
# What the three stock boards do differently, kept so the rebuilt board's reason is checkable.
fig("stock_node_loss", "%", "Q(1) - r_pd / (r_col + r_pd)", moves="+r_col -r_pd",
    group="The new sensor boards get no collector resistor", stated="loose")
with MODEL.block(stated=False):
    fig("r_node_total", "kΩ", "r_col + r_pd")
    fig("ambient_headroom", "µA", "v_out_min / r_node_total", moves="+v_out_min -r_col -r_pd")
    fig("ambient_headroom_10k", "µA", "v_out_min / (r_col + r_pd_alt_high)")
    fig("headroom_ratio", "×", "ambient_headroom / ambient_headroom_10k")
    fig("t_rf_scaled", "µs", "t_rf_max_1k * (r_pd / r_load_test).raw")
    # The maximum at 1 kΩ scales to the fitted pull-down in two ways. A linear scaling is far
    # slower than the edge measured at the node. The shape of Figure 6 comes close to it, so the
    # response does not grow linearly with the load.
    fig("tau_from_max", "µs", "t_rf_max_1k * (r_pd / r_load_test).raw / rise_to_tau.raw",
        moves="+t_rf_max_1k +r_pd")
    fig("tau_from_typ", "µs", "t_rf_typ_1k * (r_pd / r_load_test).raw / rise_to_tau.raw")
    fig("tau_fig6", "µs", "t_rf_max_1k * (fig6_4k7 / fig6_1k).raw / rise_to_tau.raw")


def _swing(t, tau, T):
    """The difference between the two phases at the instant t into them, as a share of the step.

    Neither phase of the length T settles fully. With x = e^(-T/tau) the lit phase ends at
    1 / (1 + x) and the dark one at x / (1 + x), so the difference is 1 - 2 e^(-t/tau) / (1 + x).
    Before tau ln(2 / (1 + x)) it carries the opposite sign. The emitter is taken to switch at
    once, which the edge of Q1's gate makes slightly optimistic.
    """
    x = exp(-(T / tau))
    return Q(1) - 2 * exp(-(t / tau)) / (1 + x)


with MODEL.block(stated=False):
    fig("swing_from_max", "%", "_swing(first_read_16, tau_from_max, t_phase)")
    fig("swing_fig6", "%", "_swing(first_read_16, tau_fig6, t_phase)")
    fig("swing_typ", "%", "_swing(first_read_16, tau_from_typ, t_phase)")

    def _sign_inversion(tau_sensor, t_phase):
        x = exp(-(t_phase / tau_sensor))
        return tau_sensor * -ln((1 + x) / Q(2)).raw
    fig("sign_inversion", "µs", _sign_inversion)

    fig("first_read_over_inversion", "×", "first_read_16 / sign_inversion")

# -- Figure 6, the swing, and where the ball signal comes from ----------------

fig("fig6_rise_1_to_10k", "×", "fig6_10k / fig6_1k", stated=False)
fig("fig6_4k7_over_1k", "×", "fig6_4k7 / fig6_1k", stated=False)


fig("gate_edge_in_tau", "τ", "gate_time_irl / tau_sensor", stated=False)
with MODEL.block(stated=False):
    # The ball signal is measured. The sheet characterizes I_C against a mirror and gives no curve
    # of it against the forward current, so its figures cannot be converted to a ball at this one.
    fig("i_led_nominal_sharp", "mA",
        "(v_mod_nom - vf_nominal_read - _to_printed(v_ds_irl_typ, 'mV', 1)) / r_led_sharp",
        moves="+v_mod_nom -vf_nominal_read -r_led_sharp")
    fig("i_photo_scaled_to_char", "µA", "i_photo * (i_f_char / i_led_nominal_sharp)")
    fig("emitter_over_char", "×", "i_led_nominal_sharp / i_f_char")

fig("signal_at_first_read", "mV", "signal_settled * swing_sensor.raw", stated=False)

# -- the swing table ----------------------------------------------------------
# Each row writes its keys into the formulas, so one loop body serves every row.
for _n, _count, _label in ((3, "n_stock", "3, the stock sensors"),
                           (8, "n_eight", "8")):
    fig(f"budget_{_n}", "µs",
        f"ceil_to({_count}.raw * (t_conversion + t_ovh), 'µs', budget_grain.to('µs'))", stated=False)

for _n, _label in ((3, "3, the stock sensors"), (8, "8"), (16, "16, the design case")):
    with MODEL.block(stated=False):
        fig(f"row{_n}_first_read", "µs", f"t_phase - budget_{_n} - t_jitter")
        fig(f"row{_n}_swing", "%", f"_swing(row{_n}_first_read, tau_sensor, t_phase)")
        fig(f"row{_n}_signal", "mV", f"signal_settled * row{_n}_swing.raw")
        fig(f"row{_n}_steps", "steps", f"row{_n}_signal / step_max")


# -- bounds on the adjustment knobs -------------------------------------------
with MODEL.block(stated=False):
    fig("v_f_qre_at_i_f_max", "V", "interp_log("
        "[(vfq75_10ma_at, vfq75_10ma), (vfq75_20ma_at, vfq75_20ma), (vfq75_50ma_at, vfq75_50ma)], "
        "i_f_max_qre_at_t_a)", stated=False)
    fig("u_r_at_i_f_max", "V", "v_out_max - v_f_qre_at_i_f_max", moves="+v_out_max -vfq75_50ma")
    fig("r_min_single", "Ω", "u_r_at_i_f_max / i_f_max_qre_at_t_a", "up",
        moves="+v_out_max +t_a +derate_qre +vf_qre_max -p_led_qre",
        group="Emitter, QRE1113", section=KNOB_CHANNEL, stated=True)
    fig("u_r_at_i_f_max_opb", "V", "v_out_max - vf_opb_hot", moves="+v_out_max -vf_opb_min")
    fig("r_min_single_opb", "Ω", "u_r_at_i_f_max_opb / i_f_max_opb_at_t_a", "up",
        moves="+v_out_max +t_a +derate_opb +vf_opb_max -p_led_opb",
        group="Emitter, OPB608A", section=KNOB_CHANNEL, stated=True)
    fig("u_r_at_i_f_max_sharp", "V", "v_out_max - v_f_75c_at_t_a", moves="+v_out_max -vf75_50ma")
    fig("r_min_single_sharp", "Ω", "u_r_at_i_f_max_sharp / i_f_max_at_t_a", "up",
        moves="+v_out_max +t_a -i_f_knee -vf75_50ma",
        group="Emitter, stock board", section=KNOB_CHANNEL, stated=True)


def _r_for_supply(i_supply, i_fixed, n, i_c, v_rail, curve):
    """The emitter resistor at which n channels exactly fill i_supply."""
    per = (i_supply - i_fixed - n * i_c) / n
    return (v_rail - interp_log(curve, per)) / per


with MODEL.block(stated=False):
    fig("knob_r_lower_8_teensy", "Ω", "_r_for_supply(i_teensy_3v3, i_fixed_teensy, n_eight.raw, "
        "i_c, v_out_max, [(vfq75_10ma_at, vfq75_10ma), (vfq75_20ma_at, vfq75_20ma), "
        "(vfq75_50ma_at, vfq75_50ma)])", "up")
    fig("knob_r_lower_16_module", "Ω", "_r_for_supply(i_module, i_fixed_module, n_channels.raw, "
        "i_c, v_out_max, [(vfq75_10ma_at, vfq75_10ma), (vfq75_20ma_at, vfq75_20ma), "
        "(vfq75_50ma_at, vfq75_50ma)])", "up")
    # the stock boards' sensor, characterized at 4 mA
    fig("u_r_least_sharp", "V", "v_out_min - vf_table_max - _to_printed(v_ds_irl, 'mV', 0)",
        moves="+v_out_min -vf_table_max -rds_irl_est")
    fig("knob_r_upper", "Ω", "u_r_least_sharp / i_f_char", "down",
        moves="+v_out_min -i_f_char -vf_table_max",
        group="Emitter, stock board", section=KNOB_CHANNEL, stated=True)

    fig("knob_pd_50mv", "mV", "i_photo * r_pd_floor")
    fig("step_max", "mV", "v_ref_max / Q(2 ** bits.raw)",
        group=MULTIPLEX, stated="loose")
    fig("knob_pd_steps_1k", "steps", "knob_pd_50mv / step_max",
        group="Pull-down", section=KNOB_CHANNEL, stated=True)
    fig("t_switch_sample", "ns", "r_switch * c_sample")
    fig("knob_pd_acq_wall", "kΩ", "(acq_window / tau_needed.raw - t_switch_sample) / c_node",
        "down", moves="+acq_clocks -f_clk -c_sample")
    fig("knob_pd_ambient_at_wall", "µA", "v_out_min / (r_col + knob_pd_acq_wall)")
    fig("knob_pd_i_c_1k", "mA", "v_out_max / (r_col + r_pd_floor)")
    fig("knob_pd_i_tot_1k", "mA", "i_bus + n_channels.raw * knob_pd_i_c_1k + i_adc_both + i_iso_s2")

fig("knob_gate_lower", "kΩ", "v_out_max / i_out_iso", "up", stated=False)
fig("knob_gate_upper_irl", "kΩ", "gate_charge_limit * v_out_min / (2 * qg_irl)", "down", stated=False)
with MODEL.block(stated=False):
    fig("knob_gate_at_3k", "V", "v_mod_nom * r_gate_pd_low / (r_gate_pd_low + r_gate)")
    fig("knob_gate_at_10k", "V", "v_mod_nom * r_gate_pd_mid / (r_gate_pd_mid + r_gate)")
    fig("knob_gate_leakage", "mV", "i_gss * r_leak_test")
    fig("knob_phase_lower", "µs", "budget_16 + t_half_slowest + t_jitter", "up",
        moves="+n_channels +t_ovh +t_half_slowest -f_clk")
    fig("phases_per_two_values", "", "2 * k_confirm.raw + 1", moves="+k_confirm", stated=False)
    fig("v_hit", "m/s", "ball_diameter / (phases_per_two_values * t_phase)",
        moves="+ball_diameter -t_phase -k_confirm", stated=False)
    fig("v_hit_fallback", "m/s", "ball_diameter / (phases_per_two_values * t_phase_fallback)",
        moves="+ball_diameter -t_phase_fallback -k_confirm", stated=False)
    fig("phases_per_drain_value", "", "2 * k_confirm_drain.raw + 1", moves="+k_confirm_drain",
        stated=False)
    fig("v_hit_drain", "m/s", "ball_diameter / (phases_per_drain_value * t_phase)",
        moves="+ball_diameter -t_phase -k_confirm_drain", stated=False)

    # how long QuadTimer3 counts before its counter wraps, at the prescaler the driver sets
    fig("t_qt_span", "ms", "qt_range * qt_prescale / f_bus", "down",
        moves="+qt_range +qt_prescale -f_bus", stated=False)
    fig("knob_firmware_bound", "µs",
        "floor_to(t_phase - t_half_slowest - t_jitter, 'µs', budget_grain.to('µs'))",
        "down")
    fig("knob_t_ovh_ceiling", "µs", "knob_firmware_bound / n_channels.raw - t_conversion", "down",
        moves="+t_phase +f_clk -n_channels -t_half_slowest")
    fig("knob_five_at_750", "ms", "phases_per_two_values * phase_alt")

    # one standard value inside each of those walls
    fig("i_at_100r", "mA",
        "_i_led_at(r_led_sharp, v_out_max, [(vf75_10ma_at, vf75_10ma), (vf75_50ma_at, vf75_50ma)])")
    fig("p_at_100r", "mW", "i_at_100r ** 2 * r_led_sharp")
    fig("i_at_390r", "mA", "u_r_least_sharp / r_led_alt_high")
    fig("steps_at_2k2", "steps", "sweep_r_pd_alt_signal / step_max")
    fig("ambient_at_4k7", "µA", "ambient_headroom")

# -- the pull-down's upper bound, one row per value ---------------------------
# A single-pole step crosses the sheet's 10 % and 90 % marks ln(9) time
# constants apart, which is how a 10-to-90 % rise time becomes a τ.
fig("rise_to_tau", "", "ln((1 - rise_low.raw) / (1 - rise_high.raw))", stated=False)

# From the fitted value upward the signal gains less than the resistance, while the ambient headroom
# and the converter's window keep shrinking.
# Each row names its resistor by the key of the input that declares it, so no
# resistance is written into a formula.
for _key, _row in (("r_pd_floor", "1 kΩ"), ("r_pd_alt", "2.2 kΩ"),
                   ("r_pd", "4.7 kΩ"), ("r_pd_alt_high", "10 kΩ")):
    with MODEL.block(stated=False):
        fig(f"sweep_{_key}_tau", "µs", f"tau_sensor * ({_key} / r_pd).raw")
        fig(f"sweep_{_key}_swing", "%", f"_swing(first_read_16, sweep_{_key}_tau, t_phase)")
        fig(f"sweep_{_key}_signal", "mV", f"i_photo * {_key} * sweep_{_key}_swing.raw")
        fig(f"sweep_{_key}_ambient", "µA", f"v_out_min / (r_col + {_key})")
        fig(f"sweep_{_key}_window", "τ", f"acq_window / ({_key} * c_node + r_switch * c_sample)")

# -- what the tables and the build notes state ---------------------------------
_PLACE = "Placement distances"
with MODEL.block(_PLACE, stated="loose"):
    asm("place_decoupling", 10, "mm", src="how close a 100 nF sits to the pin it decouples, a "
        "distance perfboard allows; no datasheet states one")
    asm("place_local", 10, "mm", src="how close a part sits to the node it serves, the module's socket, Q1's "
        "gate and the converters' VDD pins alike; no datasheet states one")
    asm("place_c6_far", 26, "mm", src="how far C6 may sit from the farther converter's VDD pin: a "
        "converter draws under 1 mA, and the 100 nF at its pin carries the fast part")
    asm("place_channel", 70, "mm", src="how far a channel's pull-down may sit from its converter "
        "input, so the stub adds little to the source resistance")
asm("ball_diameter", 9, "mm", src="the steel ball the EG01 kit supplies, taken as 9 mm; no "
    "measurement of it is recorded")
dec("v_ball", 3, "m/s", src="the fastest ball this build assumes, which the break beam and the "
    "solenoids' sense lines take as well")
msr("stock_pulse_rate", 333, "Hz", src="the stock mainboard's emitter drive, 1.5 ms on and 1.5 ms "
    "off at the P33 sensor board, docs/research/Rokr/2_ir-reflective-sensor-p33.md")
dec("r_led_brighter", 150, "Ω", src="the E12 value below 220 Ω, for a channel that returns too "
    "little light")
dec("c_bulk_rating", 10, "V", src="the voltage rating asked of C5 and C6, three times the rail")

# A resistor change moves the operating point, so V_F is taken at the new current, on the
# QRE1113's curves.
with MODEL.block("Adjustment knobs", stated="loose"):
    fig("i_led_nominal_150", "mA", "_i_led_at(r_led_brighter, v_mod_nom, "
        "[(vfq25_10ma_at, vfq25_10ma), (vfq25_20ma_at, vfq25_20ma), (vfq25_50ma_at, vfq25_50ma)])")
    fig("i_led_worst_150", "mA", "_i_led_at(r_led_brighter, v_out_max, "
        "[(vfq75_10ma_at, vfq75_10ma), (vfq75_20ma_at, vfq75_20ma), (vfq75_50ma_at, vfq75_50ma)])")

# The channel ceiling is the divider at V_OUT max, so a different collector load
# moves it. Both alternatives to the stock 1.585 kΩ are quoted by that shift.
# -- the plotted curves, as the points read off them --------------------------
# A curve reading appears nowhere in the sheet's text, so `--sheets` cannot
# look it up. Grouping the points of one curve gives the next best thing: the
# shape has to hold, each reading has to sit between the points around it, and
# where the sheet's table covers the same condition the reading has to sit
# inside it. A transposed digit or a point taken off the wrong axis fails here.
MODEL.curve("Figure 3, V_F against I_F at 25 °C",
            [("vf25_1ma_at", "vf25_1ma"), ("vf25_10ma_at", "vf25_10ma"),
             ("vf25_20ma_at", "vf25_20ma"), ("vf25_50ma_at", "vf25_50ma")],
            rises=True,
            bounded=[("vf25_20ma", "vf_table_typ", "vf_table_max")])

MODEL.curve("Figure 3, V_F against I_F at 75 °C",
            [("vf75_10ma_at", "vf75_10ma"), ("vf75_50ma_at", "vf75_50ma")],
            rises=True)

MODEL.curve("QRE1113 Figure 8, V_F against I_F at 25 °C",
            [("vfq25_10ma_at", "vfq25_10ma"), ("vfq25_20ma_at", "vfq25_20ma"),
             ("vfq25_50ma_at", "vfq25_50ma")],
            rises=True,
            bounded=[("vfq25_20ma", "vf_qre_typ", "vf_qre_max")])

MODEL.curve("QRE1113 Figure 8, V_F against I_F at 75 °C",
            [("vfq75_10ma_at", "vfq75_10ma"), ("vfq75_20ma_at", "vfq75_20ma"),
             ("vfq75_50ma_at", "vfq75_50ma")],
            rises=True,
            on=[("i_led_worst", "vf_qre_most")])

MODEL.curve("OPB608 page 6, V_F against I_F at 20 °C",
            [("vfo20_10ma_at", "vfo20_10ma"), ("vfo20_20ma_at", "vfo20_20ma"),
             ("vfo20_50ma_at", "vfo20_50ma")],
            rises=True,
            bounded=[("vfo20_20ma", "vf_opb_min", "vf_opb_max")])

MODEL.curve("OPB608 page 6, V_F against I_F at 80 °C",
            [("vfo80_10ma_at", "vfo80_10ma"), ("vfo80_20ma_at", "vfo80_20ma"),
             ("vfo80_50ma_at", "vfo80_50ma")],
            rises=True)

MODEL.curve("Figure 6, response time against load resistance",
            [("fig6_1k_at", "fig6_1k"), ("fig6_4k7_at", "fig6_4k7"),
             ("fig6_10k_at", "fig6_10k")],
            rises=True,
            bounded=[("fig6_1k", "t_rf_typ_1k", "t_rf_max_1k")])

MODEL.curve("Figure 1, forward current against ambient temperature",
            [("i_f_knee_at", "i_f_knee"), ("i_f_end_at", "i_f_end")],
            rises=False,
            on=[("t_a", "i_f_max_at_t_a")],
            bounded=[("i_f_knee", "i_f_max", "i_f_max")])

MODEL.curve("Figure 4, collector current against ambient temperature",
            [("t_curve_25", "i_c_at_25c"), ("t_a", "i_c_at_40c")],
            rises=False)

# -- what has to hold whatever the formulas are -------------------------------
# Each of these is a requirement of the design, written without reference to
# any formula above. A slip that satisfies the arithmetic still has to satisfy
# these, and several of them are the safety claims of the whole subsystem.
_I = MODEL.invariant
_I("the phase this design runs still confirms the fastest ball the build assumes",
   "v_hit >= v_ball")
_I("the drain's channel reports a ball faster than the fastest the build assumes",
   "v_hit_drain > v_ball")
_I("the three emitter cases are ordered", "i_led_least < i_led_nominal < i_led_worst")
_I("the rail brackets its nominal", "v_out_min < v_mod_nom < v_out_max")
_I("the reference brackets, and sits under the rail", "v_ref_min < v_ref_max < v_out_max")
_I("the board fits the module", "i_tot < i_module")
_I("the measured firmware overhead fits what the phase allows",
   "t_ovh_measured <= knob_t_ovh_ceiling")
_I("the overhead the firmware reserves covers the measured one", "t_ovh_measured <= t_ovh")
_I("under a flickering room light the QRE1113's jump keeps the multiple of the noise the "
   "calibration needs", "jump_qre_100 / sigma_room >= clear_over_noise_min")
_I("one converter's channels fit the Teensy's 3V3 pin on the bench", "i_tot_bench < i_teensy_3v3")
_I("every emitter survives the maximum its ambient allows",
   "i_led_worst < i_f_max_qre_at_t_a and i_led_worst_sharp < i_f_max_at_t_a "
   "and i_led_worst_opb < i_f_max_opb_at_t_a and i_led_worst_exit < i_f_max_qre_at_t_a")
_I("one emitter of an inlane board or of the upper sensors board survives the whole current, "
   "however they share it",
   "i_led_worst_inlane < i_f_max_qre_at_t_a and i_led_worst_upper < i_f_max_qre_at_t_a")
_I("the power ratings leave less than the continuous current ratings",
   "i_f_max_qre_at_t_a <= i_f_max_qre and i_f_max_opb_at_t_a <= i_f_max_opb")
_I("the phototransistor survives its absolute maximum", "i_c < i_c_abs_max")
_I("the channel node stays inside what the converter tolerates", "u_node_max < v_in_abs_max")
_I("signal and measured ambient together stay inside what the node can hold",
   "i_photo + dark_reading / r_pd < ambient_at_4k7")
_I("the swing is a fraction of the settled signal", "0 < swing_sensor.raw < 1")
_I("the acquisition window covers what ten bits need", "window_in_tau > tau_needed")
_I("the first read sits past the sign inversion", "first_read_16 > sign_inversion")
_I("the first read sits past the half step of the slowest sensor measured",
   "first_read_16 > t_half_slowest")
_I("every sensor measured settles faster than the τ the firmware takes",
   "tau_bench_max <= tau_sensor")
_I("the phase clears its lower bound", "knob_phase_lower <= t_phase")
_I("under load the read block ends ahead of the reserve kept at the phase's end",
   "block_end_latest <= t_phase - t_jitter")
_I("QuadTimer3's counter spans the longest phase the driver may run",
   "t_phase < t_qt_span and t_phase_fallback < t_qt_span")
_I("the isolator's board side stays inside its supply range when the bus lets go",
   "vcc2_excursion < vcc_iso_max")
_I("the isolator's DC row covers what it draws at the clock's data rate",
   "i_iso_ac_s1 < i_iso_s1 and i_iso_ac_s2 < i_iso_s2")
_I("the module stays in power-save in the dark phase and in PWM in the lit one",
   "i_dark < dcm_boundary < i_tot_eight")
_I("a DOUT bit is home inside the half period", "dout_round_trip < half_period")
_I("every emitter resistor is above its sensor's single-channel bound",
   "r_min_single < r_led and r_min_single_sharp < r_led_sharp and r_min_single_opb < r_led_opb "
   "and r_min_single < r_led_exit and r_min_single < r_led_inlane "
   "and r_min_single < r_led_upper")
_I("the stock boards' emitter resistor is below their characterizing point",
   "r_led_sharp < knob_r_upper")
_I("every emitter resistor stays inside the kit's rating",
   "p_r_led < p_kit and p_r_led_sharp < p_kit and p_r_led_opb < p_kit and p_r_led_exit < p_kit "
   "and p_r_led_inlane < p_kit and p_r_led_upper < p_kit")
_I("Q1 stays inside its dissipation rating", "t_j_q1 < t_j_max")
_I("the gate draws no more than the isolator output gives", "gate_i_peak <= i_out_iso")
_I("the gate clears the worse of the two thresholds", "v_gate_min > vgs_th_irl_max")
_I("a converter's low is inside the isolator's guaranteed low", "dout_low_level < guaranteed_low")
_I("the rail with the bus on stays above the converter's floor",
   "v_out_min - droop_20k > vdd_floor")
_I("the module's input stays above its minimum with every load drawing", "v_ir_end > v_mod_in_min")
_I("the pull-down is under the acquisition wall", "r_pd < knob_pd_acq_wall")
_I("the emitter resistors, R1 to R16, sit inside their window, at each value",
   "r_led_min_stock <= r_led_sharp <= r_led_max and r_led_min <= r_led "
   "and r_led_min_opb <= r_led_opb and r_led_min <= r_led_exit "
   "and r_led_min <= r_led_inlane and r_led_min <= r_led_upper")
_I("R17 to R32 sit inside their window", "r_pd_min <= r_pd <= r_pd_max")
_I("R33 sits inside its window", "r_gate_min <= r_gate <= r_gate_max")
_I("R34 sits inside its window", "r_miso_min <= r_miso <= r_miso_max")
_I("R35 sits inside its window", "r_gate_pd_min <= r_gate_pd <= r_gate_pd_max")
_I("R36 sits inside its window", "r_dout_pu_min <= r_dout_pu <= r_dout_pu_max")
_I("R37 and R38 sit inside their window", "r_dout_min <= r_dout <= r_dout_max")
_I("R39 sits inside its window", "r_ref_min <= r_ref <= r_ref_max")

_I("the hot forward-voltage curve sits under the cold one at 10 mA", "vf75_10ma < vf25_10ma")
_I("and at 50 mA", "vf75_50ma < vf25_50ma")
_I("the QRE1113's hot curve sits under its cold one", "vfq75_10ma < vfq25_10ma and "
   "vfq75_20ma < vfq25_20ma and vfq75_50ma < vfq25_50ma")

# -- what the prose says that the model does not compute ----------------------
MODEL.aside("5 %", "the share of a phase the startup discards, a plain fraction")

# -- wiring: the IR board, pin by pin, and the isolator's board-side nets -----
# The nets at the Teensy come from the schematic. What it cannot hold stays declared here: the
# Teensy's own LED on SCK, and the board-side nets, which reach no Teensy signal.
MODEL.schematic("schematic.py")
_SVG = "ir-board-schematic.svg"
_ISO_S2 = "design.md, U3: VCC2 from the board's rail"

MODEL.net("SCK at the Teensy's LED",
          reads("the Teensy's LED and its series resistor",
                src="PJRC schematic41.png, the LED on the SCK pin's net"),
          teensy="SCK")

# side 2 of U3 drives the converters and Q1
for _sig, _ch, _to in (("SCK", "A", "U1 and U2 CLK"), ("MOSI", "B", "U1 and U2 DIN"),
                       ("CS-A", "C", "U1 CS"), ("CS-B", "D", "U2 CS")):
    MODEL.net(f"{_sig}, board side", drives(f"U3 OUT{_ch}", "push-pull", rail="the board's 3.3 V", src=_ISO_S2),
              reads(_to, src="design.md, the MCP3008 pin table"))
MODEL.net("CLOCK, board side",
          drives("U3 OUTE", "push-pull", rail="the board's 3.3 V", src=_ISO_S2),
          reads("Q1 gate through R33", src="design.md, R33 limits the current into Q1's gate"),
          pull("R35", "gnd", src="design.md, R35 holds the LED bus off while the board's rail comes up"))

# the converters share DOUT, each driving it only while its chip select is low
MODEL.net("ADC-DOUT",
          drives("U1 DOUT through R37", "tri-state", rail="3V3_ADC", select="CS-A",
                 src="design.md, both converters release DOUT whenever neither is selected"),
          drives("U2 DOUT through R38", "tri-state", rail="3V3_ADC", select="CS-B",
                 src="design.md, both converters release DOUT whenever neither is selected"),
          pull("R36", "the board's 3.3 V", src="design.md, R36 pulls ADC-DOUT to the board's rail"),
          reads("U3 INF", src=f"{_SVG}, channel F of the isolator"))

MODEL.owns("SPI", "U3 drives MISO whenever the Teensy is powered, so a second device on the bus "
                  "will not work reliably, design.md")
MODEL.owns("QuadTimer3", "channel 2 counts the phases and drives CLOCK, channel 3 starts the read "
                         "block, and all four channels share one interrupt, docs/firmware/drivers/ir-sensing.md")

# -- the driver's constants, which the firmware holds ------------------------------------------------
_PLAN_H = "firmware/src/drivers/ir-phase-plan.h"
for _key, _name, _unit in (("dwell", "DWELL_MS", "ms"), ("k_confirm", "CONFIRMATIONS", ""),
                           ("k_confirm_drain", "DRAIN_CONFIRMATIONS", ""),
                           ("f_clk", "SPI_HZ", "Hz"), ("clocks_frame", "FRAME_CLOCKS", "clocks"),
                           ("t_ovh", "OVERHEAD_US", "µs"), ("t_half_slowest", "SETTLE_US", "µs"),
                           ("t_jitter", "JITTER_US", "µs"), ("budget_grain", "GRAIN_US", "µs"),
                           ("t_phase_fallback", "STOCK_PHASE_US", "µs")):
    MODEL.in_code(_key, file=_PLAN_H, name=_name, unit=_unit)
MODEL.in_code("n_cal", file="firmware/src/drivers/ir-sensing.h", name="CAL_READINGS", unit="")
MODEL.in_code("qt_prescale", file="firmware/src/drivers/ir-phases.cpp", name="PRESCALE", unit="×")

MODEL.draws("i_iso_s1", pool=TEENSY_RAIL)   # U3's side 1; the board itself runs from the D24V5F3
MODEL.draws(pool="device monitor")   # the sixteen channels, docs/firmware/drivers/ir-sensing.md
