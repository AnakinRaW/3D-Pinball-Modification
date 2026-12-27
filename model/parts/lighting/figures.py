"""The figures of the lighting's level shifter, data lines, supply and frames, as inputs plus
formulas."""
from math import ceil, floor, inf

from figcheck import *

MODEL = Model.at(__file__, "lighting",
                 drawings=["lighting-schematic.svg", "lighting-board-1.svg", "lighting-board-2.svg",
                           "../../firmware/components/lamps-architecture.svg"],
                 documents=["../../firmware/components/lamps.md",
                            "../../firmware/drivers/lighting.md",
                            "../../research/Custom/sezo-ws2812b-strip.md",
                            "../../research/Custom/ws2812b-2020-strip.md"])
fig, ds, gr, msr, asm, dec = MODEL.declarers()
MODEL.skips("../../research/Custom/sezo-ws2812b-strip.md", "Test Code",
            "the bench sketch the strip's currents were measured with")

BUFFER = "TI CD74HCT125 datasheet, SCHS415A"

SHIFT = "Level shifting"
BUFFERS = "One CD74HCT125E"
SERIES = "A series resistor sits in each data line"
SUPPLY = "Supply"
CEILING = "Current ceiling"

# -- the strip, the layout and what the lights draw ---------------------------
ds("strip_len", 2, "m", src="the SEZO WS2812B strip's listing, the reel's length")
ds("strip_width", 2.7, "mm", src="the SEZO WS2812B strip's listing, its width")
asm("len_sides_ceiling", 115.5, "cm", src="the strip the side panels and the diorama ceiling take")
asm("len_other_stock", 45, "cm", src="the strip the other stock positions take, a rough length")
dec("hole_min", 6, "mm", src="the narrowest hole a new playfield light gets")
dec("hole_max", 10, "mm", src="the widest hole a new playfield light gets")
# The LEDs of each light, read from the machine config, so a changed layout moves every figure below.
# The thinning with the 3 A adapter is the firmware's: Lighting::PROFILE_3A thins the perimeters, and
# THINNED_LEDS and LED_STEP_3A in firmware/src/components/lamps.cpp thin a playfield light.
_LAMPS = MODEL.config()["lamps"]
_CONFIG = "firmware/src/resources/config.yml"
_STRIPS = (("left", "perimeter_left", "Perimeter left"),
           ("right", "perimeter_right", "Perimeter right"),
           ("ceiling", "ceiling", "Diorama ceiling"))
_SECTIONS = ("playfield_lower", "playfield_middle", "playfield_upper")
_THINNED_LEDS, _LED_STEP_3A = 3, 2
# the playfield's rows of the light layout table: a named group of the config, or one light
_ROWS = (("stars", "Playfield score stars"), ("drain", "Drain"),
         ("inlanes", "Inner and outer lane lights*"),
         ("shooter", "Shooter Lane Lights (stock: P28)"), ("arrows", "Track Arrows"),
         ("targets", "Targets*"), ("scoop", "Scoop*"), ("bumper_section", "Bumper section"),
         ("top_lanes", "Top lane rollovers*"))


def _visible(strip):
    """How many LEDs of a strip lie outside its gaps, each a first LED and a count. A hidden
    one draws its dark current alone, which i_idle and p_fixed charge for every LED."""
    hidden = {led for first, count in strip.get("gaps", ()) for led in range(first, first + count)}
    return sum(led not in hidden for led in range(strip["leds"]))


def _lit(name, leds, rail):
    """How many LEDs of a playfield light an adapter lights."""
    if rail == "6a":
        return len(leds)
    named = [led for led in _listed(_LAMPS.get("leds_3a", {}).get(name, ())) if led in leds]
    return len(named) or len(leds[::_LED_STEP_3A if len(leds) >= _THINNED_LEDS else 1])


def _listed(leds):
    return list(leds) if isinstance(leds, (list, tuple)) else [leds]


_LIGHTS = {name: _listed(leds) for s in _SECTIONS for name, leds in _LAMPS[s]["lamps"].items()}
_COLUMN, _COLUMN_3A = "LEDs", "Lit with 3 A"

dec("n_perimeter_step", 2, "", src="the 3 A adapter lights every second visible perimeter LED, "
    "PROFILE_3A in firmware/src/drivers/lighting.h", stated=False)
for _key, _name, _row in _STRIPS:
    with MODEL.block(_row, section="Light layout"):
        dec(f"n_{_key}", _LAMPS[_name]["leds"], "", src=f"{_CONFIG}: lamps.{_name}.leds",
            column=_COLUMN)
        dec(f"n_{_key}_lit_6a", _visible(_LAMPS[_name]), "", src=f"{_CONFIG}: the LEDs of "
            f"lamps.{_name} outside its gaps", stated=False)
        if _key == "ceiling":
            fig("n_ceiling_lit_3a", "", "n_ceiling_lit_6a", moves="+n_ceiling_lit_6a",
                column=_COLUMN_3A, tol_units=0)
        else:
            fig(f"n_{_key}_lit_3a", "", f"Q.of(ceil(n_{_key}_lit_6a.raw / n_perimeter_step.raw), '')",
                moves=f"+n_{_key}_lit_6a -n_perimeter_step", column=_COLUMN_3A, tol_units=0)
for _key, _row in _ROWS:
    _names = _LAMPS["groups"].get(_key, [_key])
    for _rail, _column in (("6a", _COLUMN), ("3a", _COLUMN_3A)):
        dec(f"n_{_key}_{_rail}", sum(_lit(n, _LIGHTS[n], _rail) for n in _names), "",
            src=f"{_CONFIG}: the LEDs of {_key} the {_rail[0]} A adapter lights",
            group=_row, section="Light layout", column=_column, stated=True)
dec("n_playfield", sum(_LAMPS[s]["leds"] for s in _SECTIONS), "",
    src=f"{_CONFIG}: the leds of lamps.playfield_lower, _middle and _upper", stated=False)

fig("n_ambient", "", "n_left + n_right + n_ceiling", stated=False)
for _rail in ("3a", "6a"):
    fig(f"n_ambient_lit_{_rail}", "", f"n_left_lit_{_rail} + n_right_lit_{_rail} + "
        f"n_ceiling_lit_{_rail}", stated=False)
    fig(f"n_rows_{_rail}", "", " + ".join(f"n_{_key}_{_rail}" for _key, _ in _ROWS), stated=False)
with MODEL.block("Total", section="Light layout"):
    fig("n_leds", "", "n_ambient + n_playfield", column=_COLUMN, tol_units=0)
    fig("n_lit_3a", "", "n_ambient_lit_3a + n_rows_3a", column=_COLUMN_3A, tol_units=0)
# What the strip draws, measured on a piece cut from it. Each reading takes the whole piece, its
# dark controllers included, so the dark reading comes off every other one.
_BENCH = ("bench: a piece of two LEDs cut from the SEZO strip on a bench supply at 5.1 V, the "
          "multimeter's current range in series with the supply, FastLED at brightness 255 setting "
          "both LEDs to")
dec("n_bench", 2, "", src="the LEDs of the piece the strip's currents were measured on", stated=False)
msr("v_bench", 5.1, "V", src="bench: the bench supply's output the strip ran on, read with the "
    "multimeter", stated=False)
msr("i_bench_green_half", 9.8, "mA", src=f"{_BENCH} CRGB(0, 128, 0), which is FastLED's "
    "CRGB::Green", stated=False)
asm("i_color_usual", 20, "mA", src="the per-color current WS2812B strips are usually budgeted "
    "with, which the measurement replaces", stated=False)
msr("i_bench_dark", 3.5, "mA", src=f"{_BENCH} black", stated=False)
msr("i_bench_red", 14.6, "mA", src=f"{_BENCH} CRGB(255, 0, 0)", stated=False)
msr("i_bench_green", 15.8, "mA", src=f"{_BENCH} CRGB(0, 255, 0)", stated=False)
msr("i_bench_blue", 15.7, "mA", src=f"{_BENCH} CRGB(0, 0, 255)", stated=False)
msr("i_bench_white", 37.5, "mA", src=f"{_BENCH} CRGB(255, 255, 255)", stated=False)
# A controller's dark draw comes from the whole strip, where the small piece's reading is too coarse.
dec("n_strip_dark", 308, "", src="the LEDs of the SEZO strip the dark draw was measured on: 2 m at "
    "160 LEDs/m less the 12 LEDs already cut off", stated=False)
msr("i_strip_dark", 130, "mA", src="bench: the SEZO strip, 2 m with 12 of its LEDs cut off, every "
    "LED dark", stated=False)
fig("i_ctrl", "mA", "i_strip_dark / n_strip_dark", moves="+i_strip_dark -n_strip_dark", stated=False)
fig("i_red", "mA", "(i_bench_red - i_bench_dark) / n_bench",
    moves="+i_bench_red -i_bench_dark -n_bench", stated=False)
fig("i_green", "mA", "(i_bench_green - i_bench_dark) / n_bench",
    moves="+i_bench_green -i_bench_dark -n_bench", stated=False)
fig("i_blue", "mA", "(i_bench_blue - i_bench_dark) / n_bench",
    moves="+i_bench_blue -i_bench_dark -n_bench", stated=False)
fig("i_green_half", "mA", "(i_bench_green_half - i_bench_dark) / n_bench",
    moves="+i_bench_green_half -i_bench_dark -n_bench", stated=False)

# The 5 mm strip, an option for the playfield lights in the widest holes, measured on one meter with
# its first LED lit and the rest dark. The meter sat in series in the strip's 5 V line.
_W5 = ("bench: one meter of the 5 mm WS2812B-2020 strip on a bench supply, its current read off the "
       "supply with the meter in series in the strip's 5 V line, FastLED at brightness 255 setting "
       "the first LED to")
dec("n_w5_meter", 160, "", src="the LEDs of the meter the 5 mm strip was measured on, 160 LEDs/m",
    stated=False)
dec("n_w5_lit", 1, "", src="the LEDs lit in each colored reading of the 5 mm strip", stated=False)
dec("w_w5", 5, "mm", src="the 5 mm strip's width, as measured")
msr("i_w5_bench_dark", 66.1, "mA", src=f"{_W5} black, so every LED is dark", stated=False)
msr("i_w5_bench_red", 71.6, "mA", src=f"{_W5} CRGB(255, 0, 0)", stated=False)
msr("i_w5_bench_green", 71.7, "mA", src=f"{_W5} CRGB(0, 255, 0)", stated=False)
msr("i_w5_bench_blue", 71.6, "mA", src=f"{_W5} CRGB(0, 0, 255)", stated=False)
msr("i_w5_bench_white", 82.5, "mA", src=f"{_W5} CRGB(255, 255, 255)", stated=False)
fig("i_w5_ctrl", "mA", "i_w5_bench_dark / n_w5_meter", moves="+i_w5_bench_dark -n_w5_meter",
    stated=False)
fig("i_w5_red", "mA", "(i_w5_bench_red - i_w5_bench_dark) / n_w5_lit",
    moves="+i_w5_bench_red -i_w5_bench_dark -n_w5_lit", stated=False)
fig("i_w5_green", "mA", "(i_w5_bench_green - i_w5_bench_dark) / n_w5_lit",
    moves="+i_w5_bench_green -i_w5_bench_dark -n_w5_lit", stated=False)
fig("i_w5_blue", "mA", "(i_w5_bench_blue - i_w5_bench_dark) / n_w5_lit",
    moves="+i_w5_bench_blue -i_w5_bench_dark -n_w5_lit", stated=False)
fig("i_w5_white_sum", "mA", "i_w5_red + i_w5_green + i_w5_blue",
    moves="+i_w5_bench_red +i_w5_bench_green +i_w5_bench_blue -i_w5_bench_dark", stated=False)
fig("i_w5_white", "mA", "(i_w5_bench_white - i_w5_bench_dark) / n_w5_lit",
    moves="+i_w5_bench_white -i_w5_bench_dark -n_w5_lit", stated=False)
V6 = "WS2812B-2020-V6-Worldsemi.pdf"
ds("i_v6_test", 12, "mA", sheet=V6, src="LED Characteristics, the working current the brightness "
   "of each color is tested at, p. 4", stated=False)
ds("i_v6_static", 1, "µA", sheet=V6, src="Main Features: static power consumption below 1 µA, p. 1",
   stated=False)
# The size of one cut LED.
dec("pitch_strip", 6.25, "mm", src="the length of one cut LED at 160 LEDs/m, 1 m over 160")
fig("d_w5_piece", "mm", "(w_w5 ** 2 + pitch_strip ** 2) ** (1 / 2)", "up",
    moves="+w_w5 +pitch_strip")

# Full white as the three colors summed, which lies above the white reading and so bounds it.
fig("i_led_white", "mA", "i_red + i_green + i_blue", "up",
    moves="+i_bench_red +i_bench_green +i_bench_blue -i_bench_dark", stated=False)
fig("i_led_white_read", "mA", "(i_bench_white - i_bench_dark) / n_bench",
    moves="+i_bench_white -i_bench_dark -n_bench", stated=False)
fig("i_idle", "A", "n_leds.raw * i_ctrl", "up", stated=False)

# FastLED's power model takes whole milliwatts per color at full brightness. The rail's 5 V
# turns the currents into them, rounded up so that the cap never lets more through than it states.
dec("mw_grain", 1, "mW", src="FastLED's PowerModelRGB, which takes each color's draw in whole "
    "milliwatts, FastLED 3.10.4 src/power_mgt.h", stated=False)
MODEL.uses("i_permanent", of="power")
MODEL.uses("v_c_rating", of="power")
fig("i_light_left_3a", "A", "i_supply_3a - i_permanent", "down", stated=False)

# -- the Teensy's pin and the buffer's supply ---------------------------------
MODEL.uses("v_3v3", of="teensy-4.1", group=SHIFT, stated="loose")
MODEL.uses("v_oh_drop", of="teensy-4.1")
MODEL.uses("v_ol_max", of="teensy-4.1")
MODEL.uses("i_pin_max", of="teensy-4.1")
MODEL.uses("v_3v3_max", of="teensy-4.1")
MODEL.uses("v_3v3_min", of="teensy-4.1")
ds("kit_tol", 5, "%", src="the justPi resistor kit JUS-19729 every resistor comes from, Botland "
   "product page: tolerance 5 %")
dec("v_rail", 5, "V", src="the machine's rail, which feeds the buffers and, through J-LA to J-LF, "
    "the segments", group=SHIFT, stated="loose")
ds("vih_led_frac", 70, "%", src="XINGLIGHT XL-0807RGBC-WS2812B datasheet, electrical "
   "characteristics, input signal threshold VIH at least 0.7 × VDD at VDD = 5 V; the older WS2812B "
   "sheets state the same")
ds("vcc_min", 4.5, "V", src=f"{BUFFER}, 5.3 Recommended Operating Conditions, supply voltage VCC "
   "minimum", group="VCC, pin 14", section=BUFFERS, stated=True)
ds("vcc_max", 5.5, "V", src=f"{BUFFER}, 5.3 Recommended Operating Conditions, supply voltage VCC "
   "maximum", group="VCC, pin 14", section=BUFFERS, stated=True)
with MODEL.block("Decoupling", section=BUFFERS):
    ds("c_bypass", 100, "nF", src=f"{BUFFER}, 8.3 Power Supply Recommendations, a 0.1 µF capacitor "
       "at each VCC terminal, as close to it as possible")
    asm("place_bypass", 10, "mm", src="how close each 100 nF sits to its buffer's supply pin, "
        "which keeps the loop through the capacitor short; no datasheet states one")

# The LED reads a high only above a fraction of its supply.
fig("vih_led", "V", "vih_led_frac * v_rail", "up", moves="+vih_led_frac +v_rail", group=SHIFT,
    stated="loose")

# -- the buffer's output ------------------------------------------------------
ds("i_oh_test", 4, "mA", src=f"{BUFFER}, 5.5 Electrical Characteristics, the output current VOH is "
   "specified at for the bus-driver load", group=BUFFERS)
ds("v_oh_out", 3.7, "V", src=f"{BUFFER}, 5.5 Electrical Characteristics, VOH minimum at IOH = "
   "-4 mA and VCC = 4.5 V, -55 °C to 125 °C", group=BUFFERS, stated="loose")
dec("r_out", 330, "Ω", src="R4 to R6, the series resistor at each buffer output, chosen so a data "
    "wire that meets 5 V or ground holds the buffer's output inside its continuous output current "
    "and the resistor inside half its rating: the 330 Ω of the resistor kit, the smallest of its "
    "values that does both", group=SERIES, stated="loose")

# -- the series resistor in each data line ------------------------------------
with MODEL.block(SERIES, stated="loose"):
    ds("i_out_max", 35, "mA", src=f"{BUFFER}, 5.1 Absolute Maximum Ratings, continuous output "
       "current IO; 5.3 states no output current")
    ds("p_kit", 0.25, "W", src="the same kit and page: power rating 0.25 W")
    ds("r_out_best_min", 47, "Ω", src="PJRC, OctoWS2811 page, Signal Quality: values of 47 to "
       "220 Ω are probably best for the series resistor, depending on the wire")
    ds("r_out_best_max", 220, "Ω", src="the same page, the upper end of that range")
    dec("p_derate", 50, "%", src="the derating target for resistor power in the design-review "
        "skill, at most half the rating", stated=False)
    MODEL.uses("i_coil", of="solenoid", stated=False)

    # A data wire that meets ground while the buffer drives high, or 5 V while it drives
    # low, leaves the resistor alone between the rail and the output. The rail is taken
    # at the highest the buffer accepts, the resistor at its low end, and the output's own
    # resistance is not counted.
    fig("i_fault", "mA", "vcc_max / (r_out * (1 - kit_tol))", "up",
        moves="+vcc_max +kit_tol -r_out")

fig("p_fault", "W", "vcc_max * i_fault", "up", moves="+vcc_max +kit_tol -r_out", stated=False)

# The resistor's floor: the least value whose low end holds the fault inside the output's
# rating, and the least whose low end carries it at the share of its rating every
# resistor is held to.
fig("r_out_min", "Ω", "vcc_max / (i_out_max * (1 - kit_tol))", "up",
    moves="+vcc_max +kit_tol -i_out_max", stated=False)
fig("r_out_min_p", "Ω", "vcc_max * vcc_max / (p_kit * p_derate * (1 - kit_tol))", "up",
    moves="+vcc_max +kit_tol -p_kit -p_derate", stated=False)

# -- the input resistor -------------------------------------------------------
with MODEL.block("Used inputs", section=BUFFERS):
    dec("r_in", 2.2, "kΩ", src="the resistor from each Teensy pin to its buffer input, chosen so "
        "the pin's current into the input's clamp diode stays far under its 4 mA while the "
        "machine's 5 V is off, and so the edge it slows leaves the data timing near its own: the "
        "2.2 kΩ of the resistor kit")
    asm("place_in", 10, "mm", src="how close the resistor sits to its buffer input, which keeps "
        "the wiring between them short; no datasheet states one")
    ds("iik", 20, "mA", stated=False, src=f"{BUFFER}, 5.1 Absolute Maximum Ratings, input clamp "
       "current IIK at VI > VCC + 0.5 V; 7.3.3 places a clamp diode from each input to VCC")
    ds("vih", 2, "V", stated=False, src=f"{BUFFER}, 5.3 Recommended Operating Conditions, "
       "high-level input voltage VIH minimum at VCC = 4.5 V to 5.5 V")
    ds("vil", 0.8, "V", stated=False, src=f"{BUFFER}, 5.3 Recommended Operating Conditions, "
       "low-level input voltage VIL maximum at VCC = 4.5 V to 5.5 V")
    ds("c_in", 10, "pF", stated=False, src=f"{BUFFER}, 5.5 Electrical Characteristics, input "
       "capacitance Ci maximum")
    asm("c_stray", 5, "pF", stated=False, src="the wiring from the resistor to its buffer input "
        "inside the 10 mm placement, estimated generously and not measured")
    ds("t_tran_max", 400, "ns", src=f"{BUFFER}, 5.3 Recommended Operating Conditions, input "
       "transition time tt maximum at VCC = 5.5 V, the shorter of its two figures", group=BUFFERS,
       stated=False)
    LED = "WS2812B datasheet, older revision, data transfer time; the strip's own sheet is an open point"
    ds("t0h", 0.4, "µs", src=f"{LED}: T0H, the high of a 0", group=BUFFERS, stated=False)
    ds("t1h", 0.8, "µs", src=f"{LED}: T1H, the high of a 1", group=BUFFERS, stated=False)
    ds("t_bit_tol", 150, "ns", src=f"{LED}: the tolerance on T0H, T1H, T0L and T1L", group=BUFFERS,
       stated=False)
    asm("edge_low", 10, "%", stated=False, src="the lower mark TI's logic sheets time an edge "
        "from; SCHS415A draws its marks in a figure the text search cannot read")
    asm("edge_high", 90, "%", stated=False, src="the upper mark, taken as edge_low is")

    # With the machine's 5 V off, the input's clamp diode holds the input at the
    # dead rail. The pin's high then drives the resistor into that diode, both
    # taken at 0 V.
    fig("i_clamp", "mA", "v_3v3_max / r_in", "up", moves="+v_3v3_max -r_in")

fig("v_oh_min", "V", "v_3v3_min - v_oh_drop", "down", moves="+v_3v3_min -v_oh_drop", stated=False)

# The resistor into the input and the wiring beside it is a single pole.
fig("tau_in", "ns", "r_in * (c_in + c_stray)", moves="+r_in +c_in +c_stray", stated=False)

# A single-pole step crosses the two marks ln((1 - low) / (1 - high)) time
# constants apart.
fig("t_edge", "ns", "ln((1 - edge_low.raw) / (1 - edge_high.raw)) * tau_in", "up",
    moves="+r_in +c_in +c_stray +edge_high -edge_low", group=BUFFERS, stated=False)

# The buffer switches where its input crosses its threshold, somewhere between
# VIL and VIH. A high from the level H after a low at L crosses a threshold T
# tau ln((H - L) / (H - T)) after the rising edge and tau ln((H - L) / (T - L))
# after the falling one, so the buffer's high lasts tau ln((H - T) / (T - L))
# longer than the pin's. It grows most with the highest high, the lowest
# threshold and the highest low.
fig("t_longer", "ns", "tau_in * ln((v_3v3_max - vil) / (vil - v_ol_max))", "up",
    moves="+v_3v3_max +v_ol_max +r_in +c_in +c_stray -vil", group=BUFFERS, stated=False)

# It shrinks most with the lowest high, the highest threshold and a low at
# ground.
fig("t_shorter", "ns", "tau_in * ln(vih / (v_oh_min - vih))", "up",
    moves="+vih +v_oh_drop +r_in +c_in +c_stray -v_3v3_min", group=BUFFERS, stated=False)

# R1 to R3's window. The least value whose low end holds the pin inside its 4 mA with the
# 5 V off, the rail at its high end, and the most whose high end still stretches a high by
# less than the LED's timing tolerance, the edge the window rests on.
fig("r_in_min", "kΩ", "v_3v3_max / (i_pin_max * (1 - kit_tol))", "up",
    moves="+v_3v3_max +kit_tol -i_pin_max", stated=False)
fig("r_in_max", "kΩ",
    "t_bit_tol / ((c_in + c_stray) * ln((v_3v3_max - vil) / (vil - v_ol_max)) * (1 + kit_tol))",
    "down", moves="+t_bit_tol +vil -c_in -c_stray -v_3v3_max -v_ol_max -kit_tol", stated=False)
asm("c_data", 150, "pF", src="the data wire from the board to a chain's first LED together with "
    "that LED's input, estimated generously and not measured", group=SERIES, stated="loose")
ds("vil_led_frac", 30, "%", src="XINGLIGHT XL-0807RGBC-WS2812B datasheet, electrical "
   "characteristics, input signal threshold VIL at most 0.3 × VDD at VDD = 5 V; the older WS2812B "
   "sheets state the same")
fig("vil_led", "V", "vil_led_frac * v_rail", "down", moves="+vil_led_frac +v_rail", stated=False)

# The resistor into the data wire and the first LED's input is a single pole too. The LED
# reads its input against one threshold, which its sheet bounds only by VIH, so a high
# arrives shorter by tau ln(VIH / (VOH - VIH)) at most. The buffer and the first LED share the
# board's rail, so VIH is taken at the supply the buffer's VOH minimum is specified at, with
# the resistor at its high end.
ds("vcc_voh", 4.5, "V", src=f"{BUFFER}, 5.5 Electrical Characteristics, the VCC the VOH minimum "
   "is specified at")
fig("vih_led_voh", "V", "vih_led_frac * vcc_voh", "up", moves="+vih_led_frac +vcc_voh",
    stated=False)
def _t_out_shorter(r_out, kit_tol, c_data, v_oh_out, vih_led_voh):
    if (v_oh_out - vih_led_voh).v <= 0:    # a high that never reaches the LED's high level
        return Q.of(inf, "ns")
    return r_out * (1 + kit_tol) * c_data * ln(vih_led_voh / (v_oh_out - vih_led_voh))
fig("t_out_shorter", "ns", _t_out_shorter, "up",
    moves="+r_out +kit_tol +c_data +vih_led_frac +vcc_voh -v_oh_out", group=SERIES,
    stated="loose")

# The most the resistor may be: at its high end the two edges together still shorten a high
# by less than the LED's timing tolerance.
def _r_out_max(t_bit_tol, t_shorter, c_data, v_oh_out, vih_led_voh, kit_tol):
    if (v_oh_out - vih_led_voh).v <= 0:    # no resistor passes a high the LED cannot read
        return Q.of(0, "Ω")
    return ((t_bit_tol - t_shorter)
            / (c_data * ln(vih_led_voh / (v_oh_out - vih_led_voh)) * (1 + kit_tol)))
fig("r_out_max", "Ω", _r_out_max, "down",
    moves="+t_bit_tol +v_oh_out -c_data -vih_led_frac -vcc_voh -kit_tol -r_in", stated=False)

# -- the supply through the boards' power input -------------------------------------------------
with MODEL.block(SUPPLY, stated="loose"):
    dec("i_supply_3a", 3, "A", src="the smaller supply the machine is designed for; design.md, "
        "Current ceiling")
    dec("i_supply_6a", 6, "A", src="the larger supply the machine is designed for; design.md, "
        "Current ceiling")
    dec("i_budget", 2.0, "A", src="the lighting's cap with the 3 A supply, which the firmware "
        "holds with FastLED's setMaxPowerInVoltsAndMilliamps; design.md, Current ceiling",
        group="Cap", section=CEILING, stated=True)
    # With the 6 A supply the cap leaves room for the permanent consumers and the coil case, two
    # bumpers and the scoop pulling at once.
    MODEL.uses("i_coils_at_once", of="solenoid", stated=False)
    dec("cap_grain", 0.01, "A", src="the step the lighting's cap is set in, 10 mA", stated=False)
    fig("i_budget_6a", "A", "floor_to(i_supply_6a - i_permanent - i_coils_at_once, 'A', "
        "cap_grain.to('A'))", "down", moves="+i_supply_6a -i_coils_at_once -i_permanent",
        group="Cap", section=CEILING, stated=True)
    dec("len_jpwr", 30, "cm", src="the longest the boards' power input cable, the length the feed's inductance is "
        "estimated for")
    MODEL.uses("r_awg18", of="power", stated=False)
    MODEL.uses("i_awg18_max", of="power", stated=False)
    asm("k_strand", 1.03, "", src="how much more a stranded wire resists than a solid one of the "
        "same gauge, taken as 3 % for the lay of its strands; an estimate, not a datasheet figure",
        stated=False)
    ds("r_term", 20, "mΩ", src="TB002-500-SameSky.pdf, page 1, Specifications, contact resistance "
       "of one pole of the screw terminal", stated=False)
    MODEL.uses("l_feed", of="solenoid", stated=False)
    MODEL.uses("c_one", of="power")  # C2 on each board, the power board's bulk part
    dec("n_bulk_light", 2, "", src="C2, one on each of the two lighting boards at the boards' power input",
        stated=False)
    MODEL.uses("z_c", of="power")
    ds("f_z_bulk", 100, "kHz", src="the frequency the listing states C2's impedance at")
    dec("n_ramp", 3, "", src="the frames over which the lighting driver spreads a rise of the "
        "boards' current: from one frame to the next the lights' total rises by at most a third "
        "of the cap, a requirement the lighting design sets on the driver", stated=False)
    asm("place_bulk", 20, "mm", src="how close C2 sits to the boards' power input, where the feed arrives; no "
        "datasheet states one")

    # One wire of the boards' power input, 18 AWG stranded with a ferrule at each end, screwed
    # into a terminal at the power board and at the lighting board: its copper and the two
    # terminals' contacts.
    fig("r_jpwr", "mΩ", "len_jpwr * r_awg18 * k_strand + 2 * r_term",
        moves="+len_jpwr +r_awg18 +k_strand +r_term", stated=False)

    # Both wires of the boards' power input carry the lighting's whole current. The cap holds for all chains
    # together, so either board can draw all of it, and each board's figures take the whole cap.
    fig("v_jpwr", "V", "2 * r_jpwr * i_budget", "up",
        moves="+i_budget +len_jpwr +r_awg18 +k_strand +r_term", stated=False)
    fig("v_jpwr_6a", "V", "2 * r_jpwr * i_budget_6a", "up",
        moves="+i_budget_6a +len_jpwr +r_awg18 +k_strand +r_term", stated=False)

    # When the LED current steps, the feed's inductance holds its current for a moment,
    # and C2 carries the step. The driver spreads a rise over n_ramp frames, so the worst
    # step is the cap divided by n_ramp. The rail then falls by the step across C2's
    # impedance and the feed's characteristic impedance.
    fig("z_step", "mΩ", "z_c + (l_feed / c_one) ** (1 / 2)", moves="+z_c +l_feed -c_one",
        stated=False)
    fig("v_dip", "V", "i_budget / n_ramp * z_step", "up",
        moves="+i_budget +z_c +l_feed -c_one -n_ramp", stated=False)
    fig("v_dip_6a", "V", "i_budget_6a / n_ramp * z_step", "up",
        moves="+i_budget_6a +z_c +l_feed -c_one -n_ramp", stated=False)
    fig("v_buffer_min", "V", "v_rail - v_jpwr - v_dip", "down",
        moves="+v_rail -i_budget -len_jpwr -r_awg18 -k_strand -r_term -z_c -l_feed +n_ramp")
    fig("v_buffer_min_6a", "V", "v_rail - v_jpwr_6a - v_dip_6a", "down",
        moves="+v_rail -i_budget_6a -len_jpwr -r_awg18 -k_strand -r_term -z_c -l_feed +n_ramp")

# -- the two adapters' profiles: how bright each zone may be at full white everywhere --------------
dec("scale_steps", 256, "", src="FastLED's scale8, which multiplies a value by (scale + 1) / 256 while "
    "FASTLED_SCALE8_FIXED is 1, src/platforms/shared/scale8.h of FastLED 3.10.8", stated=False)
dec("playfield_max", 255, "", src="the playfield lights' brightness at most, full, since they stand "
    "for the game", group="Playfield lights, brightness at most", section=CEILING)
dec("ambient_white_3a", 255, "", src="the most brightness of a white ambient LED with the 3 A "
    "adapter, a decision: every second perimeter LED at 255 draws about what every one draws at 128",
    stated=False)
dec("ambient_white_6a", 128, "", src="the most brightness of a white ambient LED with the 6 A "
    "adapter, a decision: no measurement covers how warm a perimeter strip gets in its trench "
    "beyond that", stated=False)
# The playfield's lights at full white, in steps of brightness summed over the lit LEDs. Each lit LED
# shows its share of the playfield brightness, rounded to the nearest step: the even share of its
# light, or the one lamps.led_shares gives. It counts here one step more, as scale8 lights a
# brightness.
def _share(name, lit):
    share = _LAMPS.get("led_shares", {}).get(name, -1)
    return min(share, 1) if share >= 0 else 1 / lit


def _share_steps(n_lit, share, playfield_max):
    return Q.of(n_lit.raw * (floor(playfield_max.raw * share.raw + 1 / 2) + 1), "")


_SHARES = {_rail: {} for _rail in ("3a", "6a")}
for _name, _leds in _LIGHTS.items():
    for _rail, _shares in _SHARES.items():
        _n = _lit(_name, _leds, _rail)
        _s = _share(_name, _n)
        _shares[_s] = _shares.get(_s, 0) + _n
_KEYS = {_s: f"share_{_i}" for _i, _s in enumerate(
    sorted({_s for _shares in _SHARES.values() for _s in _shares if _s > 0}, reverse=True), 1)}
for _s, _key in _KEYS.items():
    dec(_key, _s, "", src=f"{_CONFIG}: a share of the color some playfield lights' LEDs show, even or "
        "from lamps.led_shares", stated=False)
for _rail, _shares in _SHARES.items():
    _parts = [_KEYS[_s] for _s in _KEYS if _s in _shares]
    for _s, _n in _shares.items():
        if _s > 0:
            dec(f"n_lit_{_KEYS[_s]}_{_rail}", _n, "", src=f"{_CONFIG}: the playfield LEDs that show "
                f"{_KEYS[_s]} with the {_rail[0]} A adapter", stated=False)
    fig(f"n_playfield_steps_{_rail}", "", " + ".join(
        f"_share_steps(n_lit_{_k}_{_rail}, {_k}, playfield_max)" for _k in _parts), "up",
        moves="+playfield_max " + " ".join(f"+n_lit_{_k}_{_rail} +{_k}" for _k in _parts),
        stated=False)
    fig(f"load_playfield_{_rail}", "", f"n_playfield_steps_{_rail} / scale_steps", "up",
        moves=f"+n_playfield_steps_{_rail} -scale_steps", stated=False)


# -- FastLED's power model ------------------------------------------------------
fig("pm_red", "mW", "ceil_to(i_red * v_rail, 'mW', mw_grain.to('mW'))", "up",
    moves="+i_bench_red -i_bench_dark +v_rail", stated=False)
fig("pm_green", "mW", "ceil_to(i_green * v_rail, 'mW', mw_grain.to('mW'))", "up",
    moves="+i_bench_green -i_bench_dark +v_rail", stated=False)
fig("pm_blue", "mW", "ceil_to(i_blue * v_rail, 'mW', mw_grain.to('mW'))", "up",
    moves="+i_bench_blue -i_bench_dark +v_rail", stated=False)
fig("pm_dark", "mW", "ceil_to(i_ctrl * v_rail, 'mW', mw_grain.to('mW'))", "up",
    moves="+i_strip_dark +v_rail", stated=False)

# The driver holds the lighting under the cap with FastLED's calculate_max_brightness_for_power_mW(),
# which charges every LED's dark draw at any brightness and scales the colors' draw by the
# brightness, power_mgt.cpp.hpp in FastLED 3.10.10.
fig("pm_white", "mW", "pm_red + pm_green + pm_blue", "up",
    moves="+i_bench_red +i_bench_green +i_bench_blue -i_bench_dark +v_rail", stated=False)
fig("p_fixed", "mW", "n_leds.raw * pm_dark", "up", moves="+n_leds +i_strip_dark +v_rail",
    stated=False)


# In every frame the ambient lights take what is left of the cap in FastLED's sum once the fixed
# part and the playfield are paid, as the FastLED brightness value whose scale stays under it. No
# LED draws more than a white one at the profile's limit. FastLED then dims nothing. The figures
# take every ambient light in one color, which draws hue, beside a playfield drawing playfield.
def _ambient_max(cap_mw, fixed, playfield, hue, n_lit, scale_steps, pm_white, white_most,
                 playfield_max):
    left = (cap_mw - fixed - playfield) / (n_lit.raw * hue)
    one = (white_most.raw + 1) * (pm_white / hue).raw
    return Q.of(min(floor(left.raw * scale_steps.raw) - 1, floor(one) - 1, playfield_max.raw), "")


# the color that draws the most of the three single colors, and of the mixes of two
fig("pm_single", "mW", "max(pm_red, pm_green, pm_blue)", "up", stated=False)
fig("pm_yellow", "mW", "pm_red + pm_green", "up", stated=False)
for _rail in ("3a", "6a"):
    fig(f"p_playfield_{_rail}", "mW", f"load_playfield_{_rail}.raw * pm_white", "up", stated=False)

for _rail, _budget, _lit, _most in (("3a", "i_budget", "n_ambient_lit_3a", "ambient_white_3a"),
                                    ("6a", "i_budget_6a", "n_ambient_lit_6a", "ambient_white_6a")):
    for _key, _hue, _playfield, _row in (
            ("ambient_max", "pm_white", f"p_playfield_{_rail}", "White ambient lights, playfield in full white"),
            ("ambient_yellow", "pm_yellow", f"p_playfield_{_rail}",
             "Yellow ambient lights, playfield in full white"),
            ("ambient_single", "pm_single", f"p_playfield_{_rail}",
             "Red, green or blue ambient lights, playfield in full white"),
            ("ambient_alone", "pm_white", "0 * pm_white", "White ambient lights, playfield dark")):
        fig(f"{_key}_{_rail}", "", f"_ambient_max({_budget} * v_rail, p_fixed, {_playfield}, "
            f"{_hue}, {_lit}, scale_steps, pm_white, {_most}, playfield_max)", "down",
            group=_row, section=CEILING, column=f"{_rail[0]} A adapter")

# FastLED's sum for the whole layout at full white with each profile
fig("p_white_3a", "mW", "p_fixed + pm_white * (load_playfield_3a.raw + "
    "n_ambient_lit_3a.raw * (ambient_max_3a.raw + 1) / scale_steps.raw)", "up", stated=False)
fig("p_white_6a", "mW", "p_fixed + pm_white * (load_playfield_6a.raw + "
    "n_ambient_lit_6a.raw * (ambient_max_6a.raw + 1) / scale_steps.raw)", "up", stated=False)

# what the whole layout draws at full white with each profile
fig("i_white_3a", "A", "i_idle + i_led_white * (load_playfield_3a.raw + "
    "n_ambient_lit_3a.raw * (ambient_max_3a.raw + 1) / scale_steps.raw)", "up", stated=False)
fig("i_white_6a", "A", "i_idle + i_led_white * (load_playfield_6a.raw + "
    "n_ambient_lit_6a.raw * (ambient_max_6a.raw + 1) / scale_steps.raw)", "up", stated=False)

# -- the lighting driver's constants: the power model it hands FastLED and the two profiles ---------
LIGHTING_H = "firmware/src/drivers/lighting.h"
for _key, _name, _unit in (("pm_red", "RED_MW", "mW"), ("pm_green", "GREEN_MW", "mW"),
                           ("pm_blue", "BLUE_MW", "mW"), ("pm_dark", "DARK_MW", "mW"),
                           ("v_rail", "VOLTS", "V"),
                           ("i_supply_3a", "ADAPTER_MIN_A", "A"), ("i_supply_6a", "ADAPTER_MAX_A", "A"),
                           ("ambient_white_3a", "PROFILE_3A[1]", ""), ("playfield_max", "PROFILE_3A[2]", ""),
                           ("i_budget", "PROFILE_3A[3]", "mA"), ("ambient_white_6a", "PROFILE_6A[1]", ""),
                           ("playfield_max", "PROFILE_6A[2]", ""),
                           ("i_budget_6a", "PROFILE_6A[3]", "mA"), ("n_ramp", "RAMP_FRAMES", "")):
    MODEL.in_code(_key, file=LIGHTING_H, name=_name, unit=_unit)
# The lamps component works out the ambient brightness in every frame. The test of its budget holds
# the planned layout to the figures above, which --write puts there.
AMBIENT_TEST = "firmware/tests/test_ambient-budget/test_main.cpp"
for _key, _name in (("n_leds", "DESIGN_LEDS"),
                    ("n_ambient_lit_3a", "DESIGN_AMBIENT_LIT_3A"),
                    ("n_ambient_lit_6a", "DESIGN_AMBIENT_LIT_6A"),
                    ("n_playfield_steps_3a", "DESIGN_PLAYFIELD_STEPS_3A"),
                    ("n_playfield_steps_6a", "DESIGN_PLAYFIELD_STEPS_6A"),
                    ("ambient_max_3a", "WHITE_MAX_3A"), ("ambient_max_6a", "WHITE_MAX_6A"),
                    ("ambient_yellow_3a", "YELLOW_MAX_3A"), ("ambient_yellow_6a", "YELLOW_MAX_6A"),
                    ("ambient_single_3a", "SINGLE_MAX_3A"), ("ambient_single_6a", "SINGLE_MAX_6A"),
                    ("ambient_alone_3a", "ALONE_MAX_3A"), ("ambient_alone_6a", "ALONE_MAX_6A")):
    MODEL.in_code(_key, file=AMBIENT_TEST, name=_name, unit="", write=True)

# -- the frame ----------------------------------------------------------------
DRIVER = "firmware/src/drivers/ws2812-color-encoder.h"
MODEL.uses("n_chain_max", of="firmware")
MODEL.uses("f_flexio_max", of="display")
ds("n_bits_led", 24, "", src="WS2812B datasheet, older revision: composition of 24 bit data, "
   "8 bits each of green, red and blue")
ds("n_bits_color", 8, "", src="WS2812B datasheet, older revision: composition of 24 bit data, G7 "
   "to G0, R7 to R0 and B7 to B0; the lamps component's Color holds them as they are")
MODEL.aside("30 %", "an example of the brightness Color::dim() takes, in lamps.md")
# The lighting driver builds each LED bit from steps of FlexIO2's shift clock: its 120 MHz root
# divided by 2 * 6 in the timer's baud mode, BAUD_DIV in firmware/src/drivers/ws2812-flexio2.cpp.
dec("t_symbol", 100, "ns", src=f"{DRIVER}: SYMBOL_NS, one step of the shift clock")
dec("n_symbol_bits", 13, "", src=f"{DRIVER}: SYMBOL_BITS, the steps of one LED bit")
dec("n_zero_highs", 3, "", src=f"{DRIVER}: ZERO_HIGHS, the high steps of a 0")
dec("n_one_highs", 7, "", src=f"{DRIVER}: ONE_HIGHS, the high steps of a 1")
dec("n_symbols_word", 2, "", src=f"{DRIVER}: SYMBOLS_PER_WORD, the LED bits in one 32-bit word "
    "of a shifter")
fig("t_bit", "µs", "n_symbol_bits * t_symbol", moves="+n_symbol_bits +t_symbol", stated=False)
fig("t0h_out", "ns", "n_zero_highs * t_symbol", moves="+n_zero_highs +t_symbol", stated=False)
fig("t1h_out", "ns", "n_one_highs * t_symbol", moves="+n_one_highs +t_symbol", stated=False)
fig("t0l_out", "ns", "t_bit - t0h_out", moves="+n_symbol_bits -n_zero_highs +t_symbol",
    stated=False)
fig("t1l_out", "ns", "t_bit - t1h_out", moves="+n_symbol_bits -n_one_highs +t_symbol",
    stated=False)
fig("t_word", "µs", "n_symbols_word * t_bit", moves="+n_symbols_word +n_symbol_bits +t_symbol",
    stated=False)
# what the WS2812B datasheet of the older revision gives beside T0H and T1H
ds("t0l", 0.85, "µs", src=f"{LED}: T0L, the low of a 0", stated=False)
ds("t1l", 0.45, "µs", src=f"{LED}: T1L, the low of a 1", stated=False)
ds("t_period", 1.25, "µs", src=f"{LED}: TH+TL, the period of one bit", stated=False)
ds("t_period_tol", 600, "ns", src=f"{LED}: the tolerance on TH+TL", stated=False)
# what the WS2812B-2020 datasheet gives. The chips on both strips are unknown, so the bits keep
# inside the narrowest windows of the WS2812B datasheets at hand, and this one sets T0H's.
ds("t0h_v6_min", 220, "ns", sheet=V6, src="Data Transfer Time: T0H, 220ns~380ns", stated=False)
ds("t0h_v6_max", 380, "ns", sheet=V6, src="Data Transfer Time: T0H, 220ns~380ns", stated=False)
ds("t_v6_min", 580, "ns", sheet=V6, src="Data Transfer Time: T1H, T0L and T1L, each 580ns~1µs",
   stated=False)
ds("t_v6_max", 1, "µs", sheet=V6, src="Data Transfer Time: T1H, T0L and T1L, each 580ns~1µs",
   stated=False)
ds("t_period_v6", 1.25, "µs", sheet=V6, src="Data Transfer Time: T0H+T0L and T1H+T1L, each at "
   "least 1.25µs", stated=False)
# After the longest chain the driver sends zero words, which hold every line low. When the next
# frame starts, it cuts off the words a shifter still holds: the one in its buffer and the one it
# shifts out, RM FlexIO. The rest has to outlast RES.
dec("n_latch_words", 110, "", src="LATCH_WORDS in firmware/src/drivers/ws2812-flexio2.cpp: RES over "
    "one word, rounded down, plus one, plus the queued words")
dec("n_words_queued", 2, "", src="WORDS_QUEUED in firmware/src/drivers/ws2812-flexio2.cpp: the words "
    "a shifter still holds when the DMA has written its last word, RM FlexIO")
# The output waits at FlexIO2's software reset as the display driver does at FlexIO3's.
MODEL.uses("t_flexio_reset", of="display", stated=False)
MODEL.in_code("t_flexio_reset", file="firmware/src/drivers/ws2812-flexio2.cpp",
              name="FLEXIO_RESET_NS", unit="ns")
fig("t_latch", "µs", "(n_latch_words - n_words_queued) * t_word",
    moves="+n_latch_words -n_words_queued +n_symbols_word +n_symbol_bits +t_symbol",
    stated=False)
fig("t_latch_out", "µs", "n_latch_words * t_word",
    moves="+n_latch_words +n_symbols_word +n_symbol_bits +t_symbol", stated=False)
ds("t_reset", 280, "µs", src="WS2812B datasheet Ver. No. V5: RES, the low time that ends a frame, "
   "more than 280 µs; the older revision asks for more than 50 µs, and the strip's own sheet gives "
   "none")
dec("t_frame", 10, "ms", src="the lamps component's frame period, "
    "docs/firmware/components/lamps.md; 100 frames a second, Lamps::FRAME_US in firmware/src/components/lamps.h")
fig("t_chain_out", "ms", "n_chain_max * n_bits_led * t_bit",
    moves="+n_chain_max +n_bits_led +t_bit", stated=False)
fig("t_frame_out", "ms", "t_chain_out + t_latch_out", moves="+t_chain_out +t_latch_out",
    stated=False)
# the most LEDs a chain could hold so that its frame and the zero words after it have gone out
# before the next frame
fig("n_chain_frame_limit", "", "(t_frame - t_latch_out) / (n_bits_led * t_bit)", "down",
    moves="+t_frame -t_latch_out -n_bits_led -t_bit", stated=False)
dec("n_chain_limit", 160, "", src="one meter of the 160 LEDs/m strip, a decision; the bound of "
    "the config's lighting.leds and Lighting::MAX_CHAIN_LEDS in firmware/src/drivers/lighting.h")

# -- requirements -------------------------------------------------------------
_I = MODEL.invariant
_I("the machine's rail sits in the buffer's supply range", "vcc_min <= v_rail <= vcc_max")
_I("the Teensy's pin alone cannot reach the LED's high input level", "v_3v3 < vih_led")
_I("the buffer's lowest high clears the LED's high input level", "v_oh_out >= vih_led")
_I("the Teensy's lowest high clears the buffer's high input level", "v_oh_min > vih")
_I("the Teensy's highest low stays under the buffer's low input level", "v_ol_max < vil")
_I("with the machine's 5 V off, the resistor holds each pin inside its 4 mA", "i_clamp < i_pin_max")
_I("with the machine's 5 V off, the resistor holds the clamp diode inside its rating",
   "i_clamp < iik")
_I("the resistor stretches each high by less than the LED's timing tolerance",
   "t_longer < t_bit_tol")
_I("the resistor shortens each high by less than the LED's timing tolerance",
   "t_shorter < t_bit_tol")
_I("the edge through the resistor stays inside the longest input edge the buffer allows",
   "t_edge < t_tran_max")
_I("a data wire that meets 5 V or ground holds the buffer's output inside its rating",
   "i_fault <= i_out_max")
_I("the series resistor carries that fault at no more than half its rating",
   "p_fault <= p_kit * p_derate")
_I("R1 to R3 sit inside their window", "r_in_min <= r_in <= r_in_max")
_I("the data-line resistor holds a shorted wire inside the buffer's rating, at its low end",
   "r_out_min <= r_out")
_I("and carries it at no more than half its rating", "r_out_min_p <= r_out")
_I("and at its high end leaves the first LED's high inside the timing tolerance",
   "r_out <= r_out_max and t_shorter + t_out_shorter < t_bit_tol")

_I("with the 3 A supply, a step of the whole cap leaves the buffers inside their supply range",
   "v_buffer_min >= vcc_min")
_I("with the 6 A supply, a step of the whole cap leaves the buffers inside their supply range",
   "v_buffer_min_6a >= vcc_min")
_I("an 18 AWG wire of the boards' power input carries the lighting's whole cap",
   "i_budget_6a <= i_awg18_max")
_I("the three colors summed bound what an LED draws at full white",
   "i_led_white >= i_led_white_read")
_I("the rows of the light layout table hold every playfield LED of the config",
   "n_rows_6a.raw == n_playfield.raw")
_I("the controllers alone stay inside the smaller cap, so the colors keep a share of it",
   "i_idle < i_budget")
_I("with the 3 A adapter the whole layout at full white stays inside the cap", "i_white_3a <= i_budget")
_I("with the 6 A adapter the whole layout at full white stays inside the cap",
   "i_white_6a <= i_budget_6a")
_I("with the 3 A adapter FastLED's sum for the whole layout at full white stays inside the cap, so "
   "it dims nothing", "p_white_3a <= i_budget * v_rail")
_I("with the 6 A adapter FastLED's sum for the whole layout at full white stays inside the cap, so "
   "it dims nothing", "p_white_6a <= i_budget_6a * v_rail")
_I("a white ambient LED stays at or under its profile's limit",
   "ambient_alone_3a <= ambient_white_3a and ambient_alone_6a <= ambient_white_6a")
_I("the ambient lights keep some brightness with either adapter", "ambient_max_3a > Q.of(0, '')")
_I("the 6 A adapter carries the lighting at its cap, the permanent consumers and two bumpers with "
   "the scoop", "i_budget_6a + i_coils_at_once + i_permanent <= i_supply_6a")
_I("the 5 mm strip draws no more per color and while dark than the SEZO strip, so the budget, "
   "taken with the SEZO's currents, holds for every light cut from either",
   "i_w5_red <= i_red and i_w5_green <= i_green and i_w5_blue <= i_blue and i_w5_ctrl <= i_ctrl")
_I("the strip draws less per color than the usual budget", "i_red < i_color_usual and "
   "i_green < i_color_usual and i_blue < i_color_usual")
_I("green at half its value draws less than at full and more than nothing",
   "Q.of(0, 'mA') < i_green_half < i_green")
_I("the zero words hold the lines low long enough for the LEDs to take over a frame, even when "
   "the next frame cuts off the queued words", "t_latch > t_reset")
_I("a 0's high lies inside T0H of both datasheets",
   "t0h - t_bit_tol <= t0h_out <= t0h + t_bit_tol and t0h_v6_min <= t0h_out <= t0h_v6_max")
_I("a 1's high lies inside T1H of both datasheets",
   "t1h - t_bit_tol <= t1h_out <= t1h + t_bit_tol and t_v6_min <= t1h_out <= t_v6_max")
_I("a 0's low lies inside T0L of both datasheets",
   "t0l - t_bit_tol <= t0l_out <= t0l + t_bit_tol and t_v6_min <= t0l_out <= t_v6_max")
_I("a 1's low lies inside T1L of both datasheets",
   "t1l - t_bit_tol <= t1l_out <= t1l + t_bit_tol and t_v6_min <= t1l_out <= t_v6_max")
_I("a bit lasts as long as both datasheets ask",
   "t_period - t_period_tol <= t_bit <= t_period + t_period_tol and t_bit >= t_period_v6")
_I("a frame has gone out before the next one is handed on, so show() never waits",
   "t_frame_out < t_frame")
_I("a chain at the config's bound goes out within the frame period as well",
   "n_chain_limit <= n_chain_frame_limit")

# -- wiring -------------------------------------------------------------------
# the two boards, whose chain nets enter the wiring: each chain's pin feeds one buffer input
# through 2.2 kΩ, and the input's clamp diode points to the buffer's VCC, so it can sink the
# pin's current but never raises the pin
MODEL.schematic("schematic.py")

MODEL.owns("FlexIO2", "the lighting driver programs FlexIO2's six shifters and its timer 0, "
                      "through firmware/src/drivers/ws2812-flexio2.h")

# -- what the lamps cost the processor, which the Arcade adds to its budget ------------------------
_COST = "firmware/bench/cost on the Teensy 4.1 under FreeRTOS, built with PlatformIO, LVGL's code in the flash and the main loop calling each part as the firmware does"
msr("t_lamps_bench", 70.9, "µs", src=f"{_COST}: the mean time Lamps::update() took for each frame it "
    "handed the lighting driver, a chase on the left perimeter of n_lamps_bench LEDs on chain A, "
    "the costliest of six effects", stated=False)
dec("n_lamps_bench", 40, "", src="the LEDs the cost bench configures on chain A", stated=False)
fig("t_lamps_led", "µs", "t_lamps_bench / n_lamps_bench", moves="+t_lamps_bench -n_lamps_bench",
    stated=False)
fig("lamps_cpu", "%", "t_lamps_led * n_leds / t_frame", moves="+t_lamps_bench -n_lamps_bench +n_leds -t_frame",
    stated=False)
