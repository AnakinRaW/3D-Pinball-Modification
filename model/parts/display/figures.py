"""The figures of the display, its bus, its touch controller and its supply, as inputs plus
formulas."""
from figcheck import *

MODEL = Model.at(__file__, "display",
                 drawings=["display-schematic.svg", "display-board.svg",
                           "display-board-mirrored.svg",
                           "../../firmware/components/screen-architecture.svg"],
                 documents=["../../firmware/drivers/display.md", "../../firmware/drivers/touch.md",
                            "../../firmware/components/screen.md",
                            "../../firmware/components/video-player.md", "../../../assets/media.md"])
fig, ds, gr, msr, asm, dec = MODEL.declarers()
MODEL.names("R13", "R14", why="the display module's own pull-ups on the touch lines")
MODEL.names("R12", why="the display module's own pull-down on RD")
MODEL.names("R5", "R7", why="the display module's pull-ups on Lite")
MODEL.names("Q4", why="the display module's transistor at the backlight's cathodes")
MODEL.names("D0", "D1", "D2", "D3", "D4", "D5", "D6", "D7", why="the data lines of the display bus")

PANEL = "ILI9341-Ilitek.pdf"
GLASS = "CH280QV10-CT-ChengHao.pdf"
LDO = "AP2112-Diodes.pdf"
SUPERVISOR = "APX803-Diodes.pdf"
TOUCH_IC = "CST026-Hynitron.pdf"
BUFFER = "SN74LVC245A-TI.pdf"
LVL = "Adafruit 757, Adafruit FET 4-Channel Shifter.sch in github.com/adafruit/4-Channel-Level-Shifter-PCB"
BSS = "BSS138-onsemi.pdf"
MCU = "IMXRT1060CEC.pdf"
RM = "IMXRT1060RM Rev. 3"
SCH = ("Adafruit's EAGLE schematic of the 2090, rev D, "
       "github.com/adafruit/Adafruit-2.8-TFT-with-Capacitive-Touch-PCB")

BUS = "Bus"
FRAME = "Picture"
MOVIE = "Picture"
TOUCH = "Touch bus"
RESET = "Supply"
SUPPLY = "Supply"

# -- the bus: FlexIO3 clocks a byte onto D0 to D7 with every WR strobe --------
with MODEL.block("BUS", section=BUS):
    dec("f_flexio", 120, "MHz", src="the FlexIO3 clock, PLL3's 480 MHz divided by 2 and by 2, the "
        f"highest {RM} allows, Table 14-5")
    ds("f_flexio_max", 120, "MHz", src=f"{RM}, Table 14-5: FLEXIO2_CLK_ROOT, which also clocks "
       "FlexIO3 (p. 1011), at most 120 MHz in Full Speed and Overdrive Run", stated=False)
    ds("f_pll3", 480, "MHz", src=f"{RM}, CCM: PLL3, the USB PLL, at 480 MHz, which FLEXIO2_CLK_SEL "
       "3 selects; PJRC's startup.c runs it there", stated=False)
    dec("n_div", 10, "clocks", src="the FlexIO3 clocks per write, twice TIMCMP[7:0] + 1 of timer "
        "0, which clocks the shifters, chosen for a margin over the ILI9341's write cycle")
    dec("n_wr_delay", 2, "clocks", src="the FlexIO3 clocks from the data change until timer 1 lets "
        "WR fall, TIMCMP[15:8] + 1 of timer 1, chosen so the data lines' edges have ended before "
        "WR moves")
    msr("n_trig", 1, "clocks", src="the clock timer 1 lags timer 0's output through its trigger: a "
        "bench program sampled WR and D0 through FlexIO3's PIN register at a FlexIO3 clock of "
        "7.5 MHz, and each edge of WR came one clock after the setting asked for it")
    ds("t_wc_min", 66, "ns", sheet=PANEL, src="18.3.1, 8080-I write timing, write cycle twc "
       "minimum, p. 238")
    ds("t_strobe_min", 15, "ns", sheet=PANEL, src="18.3.1, write control pulse H duration twrh and "
       "L duration twrl, each at least, p. 238")
    ds("t_sh_min", 10, "ns", sheet=PANEL, src="18.3.1, write data setup time tdst and hold time "
       "tdht, each at least, p. 238")
    ds("t_pd_min", 1.5, "ns", sheet=BUFFER, src="7.6 Switching Characteristics, tpd A to B at VCC "
       "= 3.3 V ± 0.3 V, minimum; the module's two buffers are 74LVC245, TI's figures stand for "
       "them")
    ds("t_pd_max", 6.3, "ns", sheet=BUFFER, src="7.6 Switching Characteristics, tpd A to B at VCC "
       "= 3.3 V ± 0.3 V, maximum from -40 °C to 85 °C")
    fig("t_wr", "ns", "n_div / f_flexio", moves="+n_div -f_flexio")

    # The data change at the start of each write. Timer 1 lets WR fall n_wr_delay later and rise
    # in the middle of the write, each edge a trigger clock late, and the panel latches as WR rises.
    fig("t_wr_fall", "ns", "(n_wr_delay + n_trig) / f_flexio", moves="+n_wr_delay +n_trig -f_flexio")
    fig("t_wr_rise", "ns", "(n_div / 2 + n_trig) / f_flexio", moves="+n_div +n_trig -f_flexio")
    fig("t_wr_low", "ns", "t_wr_rise - t_wr_fall", moves="+n_div -n_wr_delay -f_flexio")
    fig("t_wr_high", "ns", "t_wr - t_wr_low", moves="+n_div +n_wr_delay -f_flexio")

    # WR passes one buffer and the data the other, so either can arrive first
    fig("t_skew", "ns", "t_pd_max - t_pd_min", "up", moves="+t_pd_max -t_pd_min")
    fig("t_setup", "ns", "t_wr_rise - t_skew", "down",
        moves="+n_div +n_trig +t_pd_min -f_flexio -t_pd_max")
    fig("t_dhold", "ns", "t_wr - t_wr_rise - t_skew", "down",
        moves="+n_div -n_trig +t_pd_min -f_flexio -t_pd_max")

with MODEL.block("EDGE", section=BUS):
    # ---------------------------------------------------------------------------
    # the edges: a bus pin at its weakest drive into the cable and a buffer input
    # ---------------------------------------------------------------------------
    ds("r_drv", 157, "Ω", sheet=MCU, src="Table 27, GPIO output buffer average impedance at NVCC "
       "3.3 V, DSE 001, typical; the sheet gives no maximum")
    dec("l_cable", 60, "cm", src="the longest cable from the Teensy to the module in the diorama")
    asm("c_cable", 60, "pF", src="one wire of the cable of at most 60 cm against its neighbors, "
        "about twice what a flat cable of 28 AWG carries over that length; no measurement")
    ds("c_io", 5.5, "pF", sheet=BUFFER, src="7.5 Electrical Characteristics, Cio of the A or B "
       "ports at VCC = 3.3 V, typical")
    asm("edge_low", 10, "%", stated=False, src="the lower mark TI's logic sheets time an edge "
        "between")
    asm("edge_high", 90, "%", stated=False, src="the upper mark, taken as edge_low is")
    ds("dt_dv_max", 10, "ns/V", sheet=BUFFER, src="7.3 Recommended Operating Conditions, input "
       "transition rise or fall rate Δt/Δv, maximum")
with MODEL.block(section=BUS):
    MODEL.uses("v_3v3", of="teensy-4.1", group="LEVELS")
    fig("t_edge", "ns", "ln((1 - edge_low.raw) / (1 - edge_high.raw)) * r_drv * (c_cable + c_io)",
        "up", moves="+r_drv +c_cable +c_io +edge_high -edge_low", group="EDGE")
    fig("dt_dv", "ns/V", "t_edge / ((edge_high - edge_low) * v_3v3_min)", "up",
        moves="+r_drv +c_cable +c_io -v_3v3_min", group="EDGE")

# ---------------------------------------------------------------------------
# the levels: the Teensy's pins into the module's buffers
# ---------------------------------------------------------------------------
MODEL.uses("v_oh_drop", of="teensy-4.1")
with MODEL.block("LEVELS", section=BUS):
    MODEL.uses("v_ol_max", of="teensy-4.1")
    ds("vih_buf", 2, "V", sheet=BUFFER, src="7.3 Recommended Operating Conditions, VIH minimum at "
       "VCC = 2.7 V to 3.6 V")
    ds("vil_buf", 0.8, "V", sheet=BUFFER, src="7.3 Recommended Operating Conditions, VIL maximum "
       "at VCC = 2.7 V to 3.6 V")
    fig("v_oh_min", "V", "v_3v3_min - v_oh_drop", "down", moves="+v_3v3_min -v_oh_drop")
    fig("m_high", "V", "v_oh_min - vih_buf", "down", moves="+v_3v3_min -v_oh_drop -vih_buf")
    fig("m_low", "V", "vil_buf - v_ol_max", "down", moves="+vil_buf -v_ol_max")

# -- the frame: the rectangles LVGL draws in RGB565, sent as they come ------------
with MODEL.block("FRAME", section=FRAME):
    ds("n_cols", 320, "", sheet=PANEL, src="the panel's 320 lines, which the landscape mounting "
       "makes its width; 240RGB x 320 in the title")
    ds("n_rows", 240, "", sheet=PANEL, src="the panel's 240 columns, the height in landscape")
    ds("b_pixel", 2, "bytes", sheet=PANEL, src="8-bit bus, 16 bits per pixel in RGB 5-6-5, two "
       "writes per pixel, p. 65")
    ds("n_shifters", 8, "", src=f"{RM}, 50.6.1.3.3: FlexIO3 has eight shifters, chained into one "
       "buffer of a burst", stated=False)
    ds("b_shifter", 4, "bytes", src=f"{RM}: each shifter buffer holds 32 bits, four writes of "
       "8 bits", stated=False)
    MODEL.uses("f_cpu", of="teensy-4.1")
    msr("n_isr", 255, "clocks", src="the processor clocks one refill costs the main loop: "
        "firmware/tests/teensy, display.refills, the share of a loop's passes that full screens "
        "from RAM2 take, at worst 15.9 % of the 1600 clocks of a burst over 13 starts. The FlexIO3 "
        "handler took 209 clocks in most starts and 240 in the others, where every FlexIO3 access "
        "takes longer")
    fig("b_frame", "KB", "n_cols * n_rows * b_pixel", moves="+n_cols +n_rows +b_pixel")
    fig("t_frame_bus", "ms", "b_frame * t_wr", "up",
        moves="+n_cols +n_rows +b_pixel +n_div -f_flexio")
    fig("f_screen_max", "Hz", "1 / t_frame_bus", "down", moves="+f_flexio -n_cols -n_rows -n_div")
    # The driver sends a screen column by column, the way the panel builds its picture. A screen
    # is on the bus a little longer than one build takes, so the build overtakes the write in that
    # share of the screens, and the panel then shows two frames side by side.
    ds("f_panel", 79, "Hz", sheet=PANEL, src="8.3.2 Frame Rate Control, the frame rate at RTNA "
       "11000, 24 clocks a line, which the driver's setup sends, p. 155")
    fig("t_panel", "ms", "1 / f_panel", moves="-f_panel")
    fig("tear_share", "%", "t_frame_bus / t_panel - 1", "up",
        moves="+n_cols +n_rows +b_pixel +n_div -f_flexio +f_panel")
    fig("n_burst", "bytes", "n_shifters * b_shifter", moves="+n_shifters +b_shifter")
    fig("n_burst_px", "", "n_burst / b_pixel", moves="+n_shifters +b_shifter -b_pixel",
        stated=False)

    # a rectangle's left edge and its width move in whole bursts, so a row is whole bursts
    fig("n_rect_step", "", "n_burst_px", moves="+n_shifters +b_shifter -b_pixel", stated=False)
    fig("t_burst", "µs", "n_burst * t_wr", moves="+n_shifters +b_shifter +n_div -f_flexio")
    dec("t_end_wait", 3, "µs", src="how long the FlexIO3 interrupt waits after the last burst of a "
        "run has started before it ends the run, a decision: one burst and a reserve for the "
        "FlexIO3 clocks between shifter 7's flag and the burst's first write, which the reference "
        "manual does not give", stated=False)
    MODEL.as_written("t_end_wait_ns", of="t_end_wait", unit="ns")
    dec("t_flexio_reset", 1, "µs", src="how long the driver holds FlexIO3's software reset, and "
        f"how long it waits after the reset before it writes a register, a decision: {RM}, "
        "50.6.1.4, has FlexIO take no register write until the reset has cleared in the FlexIO "
        "clock and gives no time. A bench program set FlexIO3 up as the driver does and read its "
        "registers back, 1 720 000 times each way over 43 starts of the Teensy: with the reset "
        "set, cleared and followed by the setup at once, 190 679 setups lost their first write, "
        "in 31 of the starts, and with the two waits none did. Either wait alone lost none",
        stated=False)

    fig("cpu_send", "%", "n_isr / (t_burst * f_cpu)", "up",
        moves="+n_isr +f_flexio -n_div -f_cpu -n_shifters")
    fig("n_isr_budget", "clocks", "t_burst * f_cpu", moves="+f_cpu +n_div +n_shifters -f_flexio",
        stated=False)
    dec("t_dtick", 40, "ms", src="the period the display driver attaches to the driver tick, which "
        "raises its interrupt while a step of a restart waits")
    MODEL.uses("t_tick", of="firmware", stated=False)
    MODEL.as_written("t_dtick_us", of="t_dtick", unit="µs")

# -- LVGL: two buffers of the whole screen, and the screen's picture memory -----
# LVGL draws into one buffer while the driver sends the other; a refresh waits for the driver only
# while the last picture is still on the bus
with MODEL.block("LVGL", section=FRAME):
    dec("n_draw_bufs", 2, "", src="LVGL's buffers in its direct mode, so it draws the next picture "
        "while the driver sends the last", stated=False)
    fig("b_draw", "KB", "n_cols * n_rows * b_pixel * n_draw_bufs",
        moves="+n_cols +n_rows +b_pixel +n_draw_bufs")
    dec("t_refr", 33, "ms", src="LV_DEF_REFR_PERIOD in firmware/include/lv_conf.h, the period of LVGL's "
        "display refresh, LVGL's default kept")

    # the screen's picture memory takes the PSRAM the log's, the debug output's, the sounds' and
    # the replays' buffers and the firmware's other static variables leave; every frame and
    # picture lies in it
    MODEL.uses("psram_size", of="psram", stated=False)
    MODEL.uses("log_buffer", of="firmware", stated=False)
    MODEL.uses("debug_buffer", of="firmware", stated=False)
    MODEL.uses("ram_streams", of="audio", stated=False)
    MODEL.uses("ram_replays", of="firmware", stated=False)
    MODEL.uses("ram_psram_rest", of="firmware", stated=False)
    fig("b_pictures", "MB",
        "psram_size - log_buffer - debug_buffer - ram_streams - ram_replays - ram_psram_rest",
        moves="+psram_size -log_buffer -debug_buffer -ram_streams -ram_replays -ram_psram_rest")
    fig("n_full_pictures", "", "b_pictures / b_frame", "down",
        moves="+psram_size -log_buffer -debug_buffer -ram_streams -ram_replays -ram_psram_rest "
        "-n_cols -n_rows -b_pixel")

# -- the movie: RGB565 frames from the card, each read whole into its room in the picture memory
with MODEL.block("MOVIE", section=MOVIE):
    dec("f_movie", 25, "Hz", src="the frame rate of every movie")
    fig("t_movie", "ms", "1 / f_movie", moves="-f_movie")
    # the frames the card reads ahead, which carry the movie through a stall of the card
    dec("n_video_ahead", 25, "", src="the frames the video player reads ahead, a decision: one "
        "second of movie, more than the longest stall of the card measured", stated=False)
    fig("t_video_ahead", "ms", "n_video_ahead * t_movie", "down", moves="+n_video_ahead -f_movie")
    fig("b_video", "MB", "n_video_ahead * b_frame", "up", moves="+n_video_ahead +n_cols +n_rows +b_pixel")
    # The least picture memory a build may leave: a video's frames, the rooms a stopped video's
    # reads still fill until they land, and a full-screen picture behind the video.
    # firmware/tools/psram-floor.py fails a build of the firmware or of the test image below it.
    dec("n_video_reads", 2, "", src="READS_AT_ONCE in firmware/src/components/video-player.h, the "
        "reads of a video on their way at once", stated=False)
    dec("n_beside_video", 1, "", src="a decision: a full-screen picture behind the video, as a "
        "slide shows a background around its viewport", stated=False)
    fig("b_pictures_floor", "KB", "(n_video_ahead + n_video_reads + n_beside_video) * b_frame", "up",
        moves="+n_video_ahead +n_video_reads +n_beside_video +n_cols +n_rows +b_pixel",
        stated=False)

# ---------------------------------------------------------------------------
# the card: measured on the bench. SdFat's file layer cuts a read at every cluster, and its DMA
# mode costs a command per piece, so the cluster size sets how fast a frame comes
# ---------------------------------------------------------------------------
_CARD_TEST = ("firmware/bench/card-speed on the Teensy 4.1 with its PSRAM and an 8 GB card of speed class 10 with no A1 mark, which reads 1152 random 4 KB blocks a second where A1 asks 1500, formatted "
              "FAT32 with 32 KB clusters by SdFat's format(), reading in SdFat's DMA mode into the "
              "PSRAM:")
_LOAD = "firmware/bench/load on the Teensy 4.1 under FreeRTOS with every load running at once: the IR timer on a PIT, the driver tick on GPT1, a movie read and drawn at 25 frames a second, four audio streams, saves and log lines"
with MODEL.block("CARD", section=MOVIE):
    dec("b_cluster", 32, "KB", src="the cluster every card of the machine is formatted with, which "
        "the SD Association's formatter and SdFat's format() give a FAT32 card of 8 to 32 GB")
    msr("t_card_frame", 18.01, "ms", src="firmware/bench/stack on the same Teensy and card under "
        "FreeRTOS, its storage task sleeping in yield() until the SD controller's interrupt as the "
        "storage driver does: the longest of 180 full-screen frames, each read whole in one "
        "FsFile::read in SdFat's DMA mode into the PSRAM")
    msr("t_audio_read", 3.13, "ms", src=f"{_CARD_TEST} the longest of 1000 reads of one 8 KB audio "
        "chunk at random places of the file")
    MODEL.uses("chunk", of="audio", stated=False)
    MODEL.uses("n_streams", of="audio", stated=False)
    MODEL.uses("f_s", of="audio", stated=False)
    MODEL.uses("b_sample", of="audio", stated=False)
    MODEL.uses("buf", of="audio", stated=False)

    # the four audio streams read their chunks from the same card meanwhile
    fig("n_audio_reads", "", "n_streams * f_s * b_sample * t_movie / chunk", "up",
        moves="+n_streams +f_s +b_sample -f_movie -chunk")
    fig("t_card_audio", "ms", "n_audio_reads * t_audio_read", "up",
        moves="+n_streams +f_s +b_sample -f_movie -chunk +t_audio_read")
    fig("card_load", "%", "(t_card_frame + t_card_audio) / t_movie", "up",
        moves="+f_movie +t_card_frame +t_audio_read")
    # The card reads the next frames into the picture memory while LVGL draws the current one and
    # the bus sends it. Each of the two has a movie frame.
    msr("t_render", 7.09, "ms", src="firmware/bench/stack on the Teensy 4.1 under FreeRTOS, built "
        "with PlatformIO and LVGL's code in the flash: the longest of 30 times LVGL draws the "
        "full-screen frame from the PSRAM into its buffer in RAM2 while the storage task reads "
        "frames")
    fig("t_read_cycle", "ms", "t_card_frame + t_card_audio", "up",
        moves="+t_card_frame +t_audio_read")
    fig("t_draw_cycle", "ms", "t_render + t_frame_bus", "up", moves="+t_render +n_cols +n_rows")
    msr("t_read_cycle_load", 23.09, "ms", src=f"{_LOAD}, 8 KB audio chunks: the longest of 500 "
        "frames from its request to its end, every one in time")

# -- the touch bus: Wire to the touch controller, read on the touch driver's tick
with MODEL.block("TOUCH", section=TOUCH):
    MODEL.uses("f_scl", of="firmware")
    dec("t_ttick", 20, "ms", src="the period the touch driver attaches to the driver tick, one "
        "read of the touch controller each")
    dec("n_touch_bytes", 8, "", src="the bytes on the bus in one read: the address to write, the "
        "register TD_STATUS, the address to read, and TD_STATUS with the four bytes of the first "
        "touch point", stated=False)
    dec("n_touch_data", 5, "bytes", src="the bytes that read brings, TD_STATUS and P1_XH to P1_YL, "
        "registers 0x02 to 0x06 of the FT6x06 map the CST026 keeps", stated=False)
    dec("n_conditions", 3, "clocks", src="START, the repeated START and STOP, about one clock "
        "period each", stated=False)
    MODEL.uses("n_bits_byte", of="magnetic-rotary")
    ds("r_pu_touch", 10, "kΩ", src=f"{LVL}: R1, R4, R5 and R8 from each LV line to LV, R2, R3, R6 "
       "and R7 from each HV line to HV; the Teensy's own 22 kΩ in parallel only speeds the edge")
    asm("c_touch", 100, "pF", src="each bus line: the cable of at most 60 cm, the converter's "
        "BSS138 and the Teensy's pin, with margin; no measurement")
    MODEL.uses("vil_frac", of="teensy-4.1", stated=False)
    MODEL.uses("vih_frac", of="teensy-4.1", stated=False)
    MODEL.uses("t_r_std", of="magnetic-rotary")
ds("f_scl_max", 400, "kHz", sheet=TOUCH_IC, src="I2C slave interface up to 400 kHz, p. 1 and the "
   "AC table, p. 9")
dec("t_fail", 100, "ms", src="how long no touch read may work before the touch controller counts "
    "as failed: five reads in a row, so a single failed read does not count, and short enough that "
    "the silence of a supervisor reset reaches the device monitor, which then has the host restart "
    "the display", group="Device faults", stated="loose")
MODEL.as_written("t_fail_ms", of="t_fail", unit="ms")
with MODEL.block("TOUCH", section=TOUCH):
    fig("t_touch_read", "µs", "(n_touch_bytes * n_bits_byte + n_conditions) / f_scl", "up",
        moves="+n_touch_bytes +n_bits_byte +n_conditions -f_scl")
    fig("touch_share", "%", "t_touch_read / t_ttick", "up", moves="+n_touch_bytes -f_scl -t_ttick")

    # A library read: Adafruit_FT6206 takes the touch registers in one write_then_read(), with the
    # processor waiting in Wire until it has ended.
    dec("n_lib_touch_bytes", 19, "", src="the bytes Adafruit_FT6206 puts on the bus for one read: "
        "the address, register 0x00, the address again and the 16 registers readData() takes, "
        "github.com/adafruit/Adafruit_FT6206_Library, Adafruit_FT6206.cpp", stated=False)
    fig("t_lib_touch_read", "ms", "(n_lib_touch_bytes * n_bits_byte + n_conditions) / f_scl", "up",
        moves="+n_lib_touch_bytes +n_bits_byte +n_conditions -f_scl", stated=False)
    fig("lib_touch_share", "%", "t_lib_touch_read / t_ttick", "up",
        moves="+n_lib_touch_bytes -f_scl -t_ttick", stated=False)

    # the rise between the input thresholds with the module's pull-up alone; the Teensy's
    # own pull-up in parallel only makes it faster
    fig("t_r_touch", "ns", "r_pu_touch * c_touch * ln((1 - vil_frac) / (1 - vih_frac))", "up",
        moves="+r_pu_touch +c_touch +vih_frac -vil_frac")

# ---------------------------------------------------------------------------
# the gestures the touch driver reports
# ---------------------------------------------------------------------------
_CAL = ("on the bench with the Adafruit 2090 of this build: nine crosses at picture x 16, 160 and 303 "
        "and y 16, 120 and 223 touched once each, a least-squares line through the CST026's "
        "readings, taken at the picture's edges")
msr("touch_raw_left", 327, "", src=f"{_CAL}: the panel's y at the picture's left edge, 326.8")
msr("touch_raw_right", 1, "", src=f"{_CAL}: the panel's y at the picture's right edge, 0.7")
msr("touch_raw_top", 3, "", src=f"{_CAL}: the panel's x at the picture's top edge, 3.2")
msr("touch_raw_bottom", 254, "", src=f"{_CAL}: the panel's x at the picture's bottom edge, 253.8")
ds("touch_raw_max", 4095, "", src="the FT6x06 register map the CST026 keeps: a reading has 12 bits, "
   "the upper four in P1_XH or P1_YH")
dec("touch_span_min", 100, "", src="the least difference between the readings at two opposite "
    "edges that the touch driver takes; a smaller one cannot come from a touch layer over the "
    "whole picture, which spans about 250 readings across and 330 along")
dec("n_slop", 10, "", src="the pixels a finger may move and still count as resting, which the "
    "touch driver also takes as the step between two TouchMoved")
dec("t_hold", 1, "s", src="how long a finger has to rest before the touch driver reports TouchHeld")
dec("t_tap", 500, "ms", src="the longest touch the screen component counts as a tap")
dec("n_edge", 24, "", src="the strip at the screen's right edge, in pixels, where a touch may start "
    "the host's swipe")
MODEL.as_written("t_hold_ms", of="t_hold", unit="ms")
MODEL.as_written("t_tap_ms", of="t_tap", unit="ms")
MODEL.uses("prio_display", of="firmware")
fig("n_hold_ticks", "", "t_hold / t_ttick", moves="+t_hold -t_ttick", stated=False)

# -- the supply: the module's own regulator makes VCC from the power board's 5 V
MODEL.uses("v_not_tolerant", of="teensy-4.1")
MODEL.uses("v_3v3_min", of="teensy-4.1")
MODEL.uses("v_3v3_max", of="teensy-4.1")
with MODEL.block("SUPPLY", section=SUPPLY):
    MODEL.uses("v_rail", of="lighting")
    MODEL.uses("v_jack_max", of="power")
    MODEL.uses("v_release_6a", of="power")
    ds("vi_max_buf", 5.5, "V", sheet=BUFFER, src="7.3 Recommended Operating Conditions, VI "
       "maximum; RD enters U2 and the DIR pin of U3 on the module")
    MODEL.uses("t_a", of="ir-reflective")
ds("v_ldo_nom", 3.3, "V", sheet=LDO, src="Electrical Characteristics, the AP2112-3.3's output "
   "voltage, typical")
ds("v_ldo_acc", 1.5, "%", sheet=LDO, src="Electrical Characteristics, output voltage accuracy",
   group="VCC", section=SUPPLY, stated=True)
with MODEL.block("SUPPLY", section=SUPPLY):
    ds("v_in_ldo_max", 6, "V", sheet=LDO, src="Recommended Operating Conditions, supply voltage "
       "maximum", tol_units=0.5)
    ds("rth_ldo", 184, "°C/W", sheet=LDO, src="thermal resistance junction to ambient of the SOT25 "
       "with no heatsink")
    ds("t_j_ldo_max", 150, "°C", sheet=LDO, src="Absolute Maximum Ratings, operating junction "
       "temperature")
ds("v_gs_th_bss", 1.5, "V", sheet=BSS, src="BSS138 Rev C, On Characteristics, VGS(th) maximum at "
   "ID = 1 mA", group="TOUCH", section=TOUCH, stated=True)
ds("v_dss_bss", 50, "V", sheet=BSS, src="BSS138 Rev C, Absolute Maximum Ratings, drain-source "
   "voltage")
with MODEL.block("SUPPLY", section=SUPPLY):
    ds("r_led", 10, "Ω", src=f"{SCH}: R1 to R4, one from VCC to each LED's anode")
    ds("n_led", 4, "", sheet=GLASS, src="8 Backlight Characteristics: 4 white LEDs in parallel, p. "
       "11", stated=False)
    ds("vf_min", 2.9, "V", sheet=GLASS, src="8 Backlight Characteristics, Vf minimum at If = 80 mA "
       "for the four, p. 11")
    asm("i_panel", 10, "mA", src="the ILI9341's own draw, which ILI9341_DS_V1.11 states only for "
        "standby, 100 µA at most; taken as a round ceiling")
    ds("i_touch", 5, "mA", sheet=TOUCH_IC, src="IDD at VDD = 3.3 V, maximum, p. 8")
    ds("r_pull", 10, "kΩ", src=f"{SCH}: R12 from RD to GND, and R13 to R16, the bus pull-ups",
       stated=False)
    dec("n_pulls", 4, "", src="the four pull-ups of the touch bus at VCC, counted as if their "
        "lines were low all the time", stated=False)
    ds("i_buffer", 10, "µA", sheet=BUFFER, src="7.5 Electrical Characteristics, ICC maximum from "
       "-40 °C to 85 °C", stated=False)
    ds("i_sup", 40, "µA", sheet=SUPERVISOR, src="Electrical Characteristics, ICC maximum, p. 4",
       stated=False)
    ds("i_ldo_q", 80, "µA", sheet=LDO, src="Electrical Characteristics, quiescent current IQ "
       "maximum", stated=False)

    # VCC is the module regulator's output, which runs from the 5 V rail; each LED takes the
    # rest over its own resistor, and a forward voltage at its lowest takes the most
    fig("v_vcc_max", "V", "v_ldo_nom * (1 + v_ldo_acc.raw)", "up", moves="+v_ldo_nom +v_ldo_acc")

fig("v_vcc_min", "V", "v_ldo_nom * (1 - v_ldo_acc.raw)", "down", moves="+v_ldo_nom -v_ldo_acc", group="VCC",
    section=SUPPLY)
MODEL.range("v_vcc_min", "v_vcc_max")
with MODEL.block("SUPPLY", section=SUPPLY):
    fig("i_led_max", "mA", "(v_vcc_max - vf_min) / r_led", "up",
        moves="+v_ldo_nom +v_ldo_acc -vf_min -r_led")
    fig("i_backlight", "mA", "n_led * i_led_max", "up", moves="+v_ldo_nom +n_led -vf_min -r_led")
    fig("i_module", "mA", "i_backlight + i_panel + i_touch + n_pulls * v_vcc_max / r_pull + 2 * "
        "i_buffer + i_sup + i_ldo_q", "up",
        moves="+v_ldo_nom +n_led +i_panel +i_touch +n_pulls -vf_min -r_led -r_pull")

# -- the backlight: Q1 on the display board pulls Lite to GND while pin 37 is high
BJT = "BC546-BC550-onsemi.pdf"
LIGHT = "Backlight"
with MODEL.block("LITE", section=LIGHT):
    ds("r_lite_5v", 1, "kΩ", src=f"{SCH}: R7 from Lite to the module's +5V")
    ds("r_lite_vcc", 2.2, "kΩ", src=f"{SCH}: R5 from Lite to VCC")
    asm("r_mod_tol", 5, "%", src="the tolerance of R5 and R7 on the module, which the schematic "
        "does not state; taken as that of a common thick-film resistor")
    ds("i_c_sat", 10, "mA", sheet=BJT, src="BC550/D Rev. 6, Electrical Characteristics: "
       "VCE(sat) at IC = 10 mA, IB = 0.5 mA, the collector current")
    ds("i_b_sat", 0.5, "mA", sheet=BJT, src="BC550/D Rev. 6, Electrical Characteristics: the "
       "base current of the same condition")
    ds("v_ce_sat", 250, "mV", sheet=BJT, src="BC550/D Rev. 6, Electrical Characteristics: "
       "VCE(sat) maximum at IC = 10 mA, IB = 0.5 mA")
    asm("v_be_max", 0.9, "V", src="Q1's base at saturation: BC550/D Rev. 6 states no maximum "
        "for VBE(sat); its typical 900 mV at IC = 100 mA, IB = 5 mA, ten times Q1's current, "
        "is taken as the ceiling")
    ds("v_be_min", 580, "mV", sheet=BJT, src="BC550/D Rev. 6, Electrical Characteristics: "
       "VBE(on) minimum at VCE = 5 V, IC = 2 mA, the lowest base voltage the sheet states; the "
       "saturated base carries more current and sits higher")
    ds("v_gs_th_bss_min", 0.8, "V", sheet=BSS, src="BSS138 Rev C, On Characteristics, VGS(th) "
       "minimum at ID = 1 mA; Q4 on the module switches the backlight's cathodes")
    dec("r_b", 1.2, "kΩ", src="R1 on the motherboard, from pin 37 to the backlight line, which "
        "reaches Q1's base: the 1.2 kΩ of the resistor kit")
    dec("r_pd_b", 100, "kΩ", src="R8 on the motherboard, from the backlight line to GND, which "
        "holds Q1 off while the Teensy's pin floats: the 100 kΩ of the resistor kit")
    ds("kit_tol", 5, "%", src="the justPi resistor kit JUS-19729 every resistor comes from, "
       "Botland product page: tolerance 5 %")
    MODEL.uses("i_pin_max", of="teensy-4.1")
    dec("f_bl_pwm", 4, "kHz", src="the frequency at which FlexPWM2.3 switches the backlight: "
        "above f_noel, and low there, so the switching of Q1 and Q4 takes a small share of each "
        "period and the dimmest settings still light")
    ds("f_noel", 3, "kHz", src="IEEE Std 1789-2015, Recommended Practice 2: above 3 kHz any "
       "modulation of a light counts as no observable effect")

    # What Q1 sinks from Lite: R7 from the adapter's highest no-load voltage and R5 from VCC at
    # its highest, each resistor at its low end.
    fig("i_lite", "mA", "v_jack_max / (r_lite_5v * (1 - r_mod_tol)) + "
        "v_vcc_max / (r_lite_vcc * (1 - r_mod_tol))", "up",
        moves="+v_jack_max +v_ldo_nom +v_ldo_acc +r_mod_tol -r_lite_5v -r_lite_vcc")

    # The base current with the pin high: the Teensy's rail at its lowest, the base at its
    # highest voltage and R1 at its high end, less what R8 takes at its low end.
    fig("i_b", "mA", "(v_3v3_min - v_be_max) / (r_b * (1 + kit_tol)) - "
        "v_be_max / (r_pd_b * (1 - kit_tol))", "down",
        moves="+v_3v3_min +r_pd_b -v_be_max -r_b -kit_tol")

    # What the pin sources: the Teensy's rail at its highest, the base at its lowest voltage and
    # R1 at its low end.
    fig("i_pin_lite", "mA", "(v_3v3_max - v_be_min) / (r_b * (1 - kit_tol))", "up",
        moves="+v_3v3_max +kit_tol -v_be_min -r_b")

# the converter's pull-ups, both lines held low: the LV side out of the Teensy's 3V3, the
# HV side out of Vin
fig("i_conv_lv", "mA", "2 * v_3v3_max / r_pu_touch", "up", moves="+v_3v3_max -r_pu_touch", group="TOUCH",
    section=TOUCH)
with MODEL.block("SUPPLY", section=SUPPLY):
    fig("i_conv_hv", "mA", "2 * v_rail / r_pu_touch", "up", moves="+v_rail -r_pu_touch")

    # RD sits on the rail over its own wire, so R12 draws from J-DISP and not from the regulator
    fig("i_rd", "mA", "v_jack_max / r_pull", "up", moves="+v_jack_max -r_pull")

    # J-DISP carries the module, R12 at RD and the converter's HV pull-ups
    fig("i_disp", "mA", "i_module + i_rd + i_conv_hv", "up",
        moves="+v_ldo_nom +n_led +v_rail +v_jack_max -vf_min -r_led -r_pu_touch -r_pull")

    # the module's regulator drops the rail to VCC; the adapter at its no-load maximum and VCC
    # at the bottom of its tolerance put the most across it
    fig("p_ldo", "W", "(v_jack_max - v_vcc_min) * i_module", "up",
        moves="+v_jack_max +n_led -r_led")
    fig("t_j_ldo", "°C", "t_a + p_ldo * rth_ldo", "up", moves="+t_a +v_jack_max +rth_ldo")

# the Teensy's rail at its lowest is what switches the converter's transistors on
# ---------------------------------------------------------------------------
# VCC: the module's regulator in dropout, between the ILI9341's range and the supervisor
# ---------------------------------------------------------------------------
ds("v_do_max", 200, "mV", sheet=LDO, src="Electrical Characteristics, dropout voltage at IOUT = "
   "300 mA, maximum, 3.3 V version")
ds("i_do", 300, "mA", sheet=LDO, src="the current that dropout figure is given at")
ds("i_ldo_max", 600, "mA", sheet=LDO, src="Electrical Characteristics, output current, minimum "
   "guaranteed")
with MODEL.block("VCC", section=SUPPLY):
    ds("vci_min", 2.5, "V", sheet=PANEL, src="18.2.1, VCI operating voltage, minimum, p. 236")
    ds("vci_max", 3.3, "V", sheet=PANEL, src="18.2.1, VCI and VDDI operating voltage, maximum, p. "
       "236")
    ds("vci_abs", 4.6, "V", sheet=PANEL, src="18.1 Absolute Maximum Ratings, VCI and VDDI, p. 235")
    asm("v_sup_max", 3, "V", src="the supervisor's threshold: Adafruit's schematic names no "
        "variant of the APX803, and Adafruit rates Vin down to 3 V, under which the module's "
        "regulator leaves less than 3 V on VCC, so the fitted threshold lies below 3 V")
    ds("v_sup_hyst", 40, "mV", sheet=SUPERVISOR, src="Electrical Characteristics, reset threshold "
       "hysteresis, typical, p. 4; the sheet gives no maximum", stated=False)

    # the dropout grows with the current through the regulator's pass transistor
    fig("v_dropout", "mV", "v_do_max * i_module / i_do", "up",
        moves="+v_do_max +v_ldo_nom +n_led +i_panel -i_do -vf_min")

    # the least Vin the module's regulator keeps VCC at its top from
    fig("v_in_mod_min", "V", "v_vcc_max + v_dropout", "up",
        moves="+v_ldo_nom +v_ldo_acc +v_do_max +n_led -i_do -vf_min")

    # at the top of the regulator's tolerance VCC passes the ILI9341's operating maximum by this
    fig("v_over_vci", "mV", "v_vcc_max - vci_max", "up", moves="+v_ldo_nom +v_ldo_acc -vci_max")

# ---------------------------------------------------------------------------
# start-up: the supervisor's reset, then the panel and the touch controller
# ---------------------------------------------------------------------------
ds("t_sup_min", 140, "ms", sheet=SUPERVISOR, src="Electrical Characteristics, reset active timeout "
   "period of APX803-XX, minimum, p. 4")
with MODEL.block("START", section=RESET):
    ds("t_sup_max", 280, "ms", sheet=SUPERVISOR, src="Electrical Characteristics, reset active "
       "timeout period of APX803-XX, maximum, p. 4")
    ds("t_reset_wait", 5, "ms", sheet=PANEL, src="15.4 Reset Timing, note 7: 5 ms after RESX rises "
       "before a command, p. 230")
    ds("t_swreset_wait", 120, "ms", sheet=PANEL, src="Software Reset (01h): after a software reset "
       "in Sleep Out mode, 120 ms before the Sleep Out command, p. 90", stated=False)
    MODEL.as_written("t_swreset_wait_ms", of="t_swreset_wait", unit="ms")
    ds("t_sleep_out", 120, "ms", sheet=PANEL, src="Sleep Out (11h): 120 ms until Sleep Out mode is "
       "reached, p. 101")
    ds("t_touch_start", 300, "ms", src="FocalTech FT6x06 datasheet V0.1, Table 3-5, Trsi, the time "
       "from reset to the first I2C answer; the CST026's sheet states none")
    MODEL.as_written("t_reset_wait_ms", of="t_reset_wait", unit="ms")
    MODEL.as_written("t_sleep_out_ms", of="t_sleep_out", unit="ms")

    fig("t_panel_ready", "ms", "t_sup_max + t_reset_wait", "up", moves="+t_sup_max +t_reset_wait")
    fig("t_touch_ready", "ms", "t_sup_max + t_touch_start", "up", moves="+t_sup_max +t_touch_start")

MODEL.as_written("t_panel_ready_ms", of="t_panel_ready", unit="ms")
MODEL.as_written("t_touch_ready_ms", of="t_touch_ready", unit="ms")

# -- LVGL's buffers and heap lie in RAM1, the picture memory in the PSRAM ------
MODEL.uses("ram2", of="teensy-4.1")

# -- requirements -------------------------------------------------------------
_I = MODEL.invariant
_I("a frame read under full load ends inside its movie frame", "t_read_cycle_load < t_movie")
MODEL.uses("t_card_stall", of="audio", stated=False)
_I("the frames read ahead carry the movie through the longest stall of the card measured",
   "t_video_ahead > t_card_stall")
_I("the frames read ahead fit the picture memory", "b_video < b_pictures")
_I("the picture memory holds a video's frames, the rooms of a stopped video's reads and a picture "
   "behind the video", "b_pictures_floor <= b_pictures")
_I("a single failed touch read does not count as a failure", "t_fail > 2 * t_ttick")
_I("the shortest supervisor reset silences the touch controller longer than its failure time",
   "t_fail < t_sup_min")
_I("a run ends only once its last burst has left the bus, however late the interrupt comes",
   "t_end_wait > t_burst")
_I("FlexIO3 runs at a clock the reference manual allows", "f_flexio <= f_flexio_max")
_I("RD, held at the rail, stays inside the buffers' input range at the rail's highest peak",
   "v_release_6a <= vi_max_buf")
_I("FlexIO3's clock is PLL3 divided by whole numbers", "(f_pll3 / f_flexio).raw.is_integer()")
_I("the supervisor's shortest reset ends before its longest", "t_sup_min < t_sup_max")
_I("a write on the bus lasts at least the ILI9341's write cycle", "t_wr >= t_wc_min")
_I("WR stays low for the ILI9341's shortest pulse", "t_wr_low >= t_strobe_min")
_I("WR stays high for the ILI9341's shortest pulse", "t_wr_high >= t_strobe_min")
_I("the data is set up at the panel for at least what the ILI9341 asks", "t_setup >= t_sh_min")
_I("the data is held at the panel for at least what the ILI9341 asks", "t_dhold >= t_sh_min")
_I("the data lines' edges have ended before WR falls", "t_wr_fall >= t_edge")
_I("WR's rising edge has ended before the data lines change again", "t_wr_rise + t_edge <= t_wr")
_I("an edge from a bus pin stays inside the transition rate the module's buffers allow",
   "dt_dv <= dt_dv_max")
_I("the Teensy's high clears the buffers' high input level", "v_oh_min > vih_buf")
_I("the Teensy's low stays under the buffers' low input level", "v_ol_max < vil_buf")
_I("a refill ends inside its burst, so the bus never waits", "n_isr < n_isr_budget")
_I("a full screen leaves the bus before LVGL's next refresh, so a refresh never waits for the "
   "driver", "t_frame_bus < t_refr")
_I("a burst is a whole number of pixels", "n_burst_px.raw.is_integer()")
_I("the full screen is a whole number of rectangle steps wide",
   "(n_cols / n_rect_step).raw.is_integer()")
_I("a row is a whole number of bursts, so a job never ends inside a burst",
   "(n_cols * b_pixel / n_burst).raw.is_integer()")
_I("the display's tick is a whole number of driver ticks, which attach() requires",
   "(t_dtick / t_tick).raw.is_integer()")
_I("the touch driver's tick is a whole number of driver ticks, which attach() requires",
   "(t_ttick / t_tick).raw.is_integer()")
_I("TouchHeld comes after a whole number of the touch driver's ticks",
   "n_hold_ticks.raw.is_integer()")
_I("a full frame on the bus fits inside a movie frame", "t_frame_bus < t_movie")
_I("reading the next full-screen frame, with the audio reads between, fits inside a movie frame",
   "t_read_cycle < t_movie")
_I("drawing the current frame and sending it on the bus fit inside a movie frame",
   "t_draw_cycle < t_movie")
_I("a full-screen frame or picture, read whole at normal priority, ends before an audio stream's "
   "ring runs dry, so a sound never waits for it", "t_card_frame < buf / (f_s * b_sample)")
_I("the card carries a full-screen movie and the four audio streams", "card_load.raw < 1")
_I("a touch read ends well inside the touch driver's tick", "t_touch_read < t_ttick")
_I("a rising edge on the touch bus stays inside the Standard-mode limit", "t_r_touch < t_r_std")
_I("the touch bus runs at a clock the touch controller takes", "f_scl <= f_scl_max")
_I("a tap is shorter than a hold", "t_tap < t_hold")
_I("the module stays inside what its regulator delivers", "i_module < i_ldo_max")
_I("VCC stays above the ILI9341's lowest supply", "v_vcc_min > vci_min")
_I("VCC stays above the supervisor's threshold and its hysteresis, so the panel leaves reset",
   "v_vcc_min > v_sup_max + v_sup_hyst")
_I("VCC stays under the ILI9341's absolute maximum", "v_vcc_max < vci_abs")
_I("the module's regulator stays under its junction rating with no heatsink",
   "t_j_ldo < t_j_ldo_max")
_I("the rail's highest peak stays inside the module regulator's input range",
   "v_release_6a <= v_in_ldo_max")
_I("the Teensy's rail at its lowest switches the converter's transistors on",
   "v_3v3_min > v_gs_th_bss")
_I("the converter's transistors take the rail on their HV side", "v_release_6a < v_dss_bss")
_I("the touch controller answers only after the panel's reset is over",
   "t_touch_ready > t_panel_ready")
_I("Q1 sinks Lite's current inside the condition its saturation voltage is given for",
   "i_lite <= i_c_sat")
_I("R1 gives Q1 at least the base current of that condition, less what R8 takes", "i_b >= i_b_sat")
_I("Q1 saturated holds Q4's gate under its lowest threshold, so the backlight is off",
   "v_ce_sat < v_gs_th_bss_min")
_I("the backlight's pin stays inside its 4 mA", "i_pin_lite <= i_pin_max")
_I("the backlight's PWM runs where switching it fully on and off has no observable effect",
   "f_bl_pwm > f_noel")

for _text, _why in [
    ("25", "the frame rate in FFmpeg's fps filter, the movies' 25 frames a second"),
    ("81.3 mm", "the module's width, Adafruit's product page"),
    ("62.5 mm", "the module's height, Adafruit's product page"),
    ("76.2 mm", "the distance of the module's holes across, Adafruit's product page"),
    ("57.2 mm", "the distance of the module's holes down, Adafruit's product page"),
    ("3 mm", "the module's holes, Adafruit's EAGLE board, MOUNTINGHOLE_3.0"),
]:
    MODEL.aside(_text, _why)

# -- wiring -------------------------------------------------------------------
# schematic.py declares the display board, the module and the cables pin by pin, and the bus
# lines and the Teensy's side of the touch bus enter the wiring from there. A module pin takes
# one role, so the pull-ups on the Teensy's side of the touch bus stay declared here, and the
# wiring merges them into the nets of the same signal.
MODEL.schematic("schematic.py")
_LVC = (f"{SCH}: every bus line from the 8-bit header enters a 74LVC245 input on the module "
        "and drives nothing back while RD is high")
_I2C = (f"{LVL}: each line passes a BSS138 whose gate sits at LV, the Teensy's 3V3, with a "
        "10 kΩ pull-up to LV on the Teensy's side and one to HV, the display's Vin, on the "
        f"module's side; {SCH}: R13 and R14 pull SCL and SDA up to Vin on the module, Q2 and "
        "Q3, BSS138, pass them to the touch controller")
_WIRE = "docs/firmware/drivers/touch.md, Wire.begin() sets up the pins and their pull-ups"
MODEL.net("SDA, the Teensy's pull-up",
          pull("the Teensy's internal pull-up", TEENSY_RAIL, src=_WIRE),
          teensy="SDA to the touch controller")
MODEL.net("SCL, the Teensy's pull-up",
          pull("the Teensy's internal pull-up", TEENSY_RAIL, src=_WIRE),
          teensy="SCL to the touch controller")

# the module's side of the touch bus, between the converter and the module
MODEL.net("SDA at the module",
          drives("the converter's BSS138, which passes the Teensy's low", "open-drain", src=_I2C),
          drives("Q3 on the module, for the touch controller", "open-drain", src=_I2C),
          pull("the converter's HV pull-up", "display Vin", src=_I2C),
          pull("R14 on the module", "display Vin", src=_I2C))
MODEL.net("SCL at the module",
          drives("the converter's BSS138, which passes the Teensy's low", "open-drain", src=_I2C),
          drives("Q2 on the module, for the touch controller", "open-drain", src=_I2C),
          pull("the converter's HV pull-up", "display Vin", src=_I2C),
          pull("R13 on the module", "display Vin", src=_I2C))

# the module's own lines that reach no Teensy pin
MODEL.net("RD",
          drives("the wire from Vin to RD on the header", "push-pull", rail="display Vin",
                 src="design.md, RD is held at 5 V by a wire from Vin on the header"),
          pull("R12 on the module", "gnd", src=f"{SCH}: R12 from RD to GND"),
          reads("the control buffer's input RD, and the data buffer's direction",
                src=f"{SCH}: RD drives U3's DIR"))
MODEL.net("CCS",
          drives("the wire from CCS to 3.3Vout on the header", "push-pull", rail="module 3.3Vout",
                 src="design.md, the card's chip select is tied to the module's 3.3Vout"),
          reads("the control buffer's input for the card's chip select", src=_LVC))
MODEL.net("MOSI",
          drives("the wire from MOSI to GND on the header", "push-pull", rail="gnd",
                 src="design.md, the unused buffer input MOSI is tied to GND at pin 1 of the SPI header"),
          reads("the control buffer's input MOSI", src=_LVC))

MODEL.owns("FlexPWM2.3", "the backlight's PWM on pin 37. The timer's other pin, 36, is a sense "
                         "input, which takes no PWM")
MODEL.in_code("f_bl_pwm", file="firmware/src/drivers/backlight.h", name="PWM_HZ", unit="Hz")
MODEL.owns("FlexIO3", "the driver programs its shifters and two timers to clock the bus, "
                      "docs/firmware/drivers/display.md")
MODEL.draws("i_conv_lv", pool=TEENSY_RAIL)   # the converter's LV pull-ups, fed from the Teensy's 3V3
MODEL.draws("b_pictures", pool="PSRAM")
MODEL.draws("b_draw", pool="RAM2")
MODEL.draws(pool="driver tick")      # the display driver: the steps of a restart, every 40 ms
MODEL.draws(pool="driver tick")      # the touch driver: the touch read, every 20 ms
MODEL.draws(pool="device monitor")   # the touch driver: the touch controller

# -- the drivers' constants ---------------------------------------------------------------------
DISPLAY_H = "firmware/src/drivers/display.h"
DISPLAY_CPP = "firmware/src/drivers/display.cpp"
TOUCH_H = "firmware/src/drivers/touch.h"
SCREEN_H = "firmware/src/components/screen.h"
VIDEO_PLAYER_H = "firmware/src/components/video-player.h"
PSRAM_FLOOR = "firmware/tools/psram-floor.py"
for _key, _file, _name, _unit in (("n_isr", DISPLAY_H, "REFILL_CLOCKS", "clocks"),
                                  ("n_isr_budget", DISPLAY_H, "BURST_CLOCKS", "clocks"),
                                  ("t_frame_bus", DISPLAY_H, "FRAME_BUS_US", "µs"),
                                  ("n_cols", DISPLAY_H, "WIDTH", ""),
                                  ("n_rows", DISPLAY_H, "HEIGHT", ""),
                                  ("n_rect_step", DISPLAY_H, "STEP_PX", ""),
                                  ("n_div", DISPLAY_CPP, "DIVIDER", "clocks"),
                                  ("n_wr_delay", DISPLAY_CPP, "WR_DELAY_CLOCKS", "clocks"),
                                  ("t_dtick", DISPLAY_CPP, "TICK_US", "µs"),
                                  ("t_end_wait", DISPLAY_CPP, "END_WAIT_NS", "ns"),
                                  ("t_flexio_reset", DISPLAY_CPP, "FLEXIO_RESET_NS", "ns"),
                                  ("t_ttick", TOUCH_H, "TICK_US", "µs"),
                                  ("n_slop", TOUCH_H, "SLOP_PX", ""),
                                  ("t_hold", TOUCH_H, "HOLD_MS", "ms"),
                                  ("t_fail", TOUCH_H, "FAIL_MS", "ms"),
                                  ("touch_raw_left", TOUCH_H, "RAW_LEFT", ""),
                                  ("touch_raw_right", TOUCH_H, "RAW_RIGHT", ""),
                                  ("touch_raw_top", TOUCH_H, "RAW_TOP", ""),
                                  ("touch_raw_bottom", TOUCH_H, "RAW_BOTTOM", ""),
                                  ("touch_raw_max", TOUCH_H, "RAW_MAX", ""),
                                  ("touch_span_min", TOUCH_H, "SPAN_MIN", ""),
                                  ("t_tap", SCREEN_H, "TAP_MS", "ms"),
                                  ("n_edge", SCREEN_H, "EDGE_PX", ""),
                                  ("n_video_ahead", VIDEO_PLAYER_H, "FRAMES_AHEAD", ""),
                                  ("n_video_reads", VIDEO_PLAYER_H, "READS_AT_ONCE", ""),
                                  ("b_pictures_floor", PSRAM_FLOOR, "PICTURES_MIN_KB", "KB")):
    MODEL.in_code(_key, file=_file, name=_name, unit=_unit)

# -- what the screen costs the processor, which the Arcade weighs its frames against ---------------
_COST = "firmware/bench/cost on the Teensy 4.1 under FreeRTOS, built with PlatformIO, LVGL's code in the flash and the main loop calling each part as the firmware does"
msr("t_frame_bus_bench", 12.85, "ms", src=f"{_COST}: the mean of ten full black frames sent through "
    "Display::send() as five bands of 48 rows one after the other, 12845 us", stated=False)
msr("cpu_send_bench", 13.5, "%", src=f"{_COST}: the share of the processor the bus's refill "
    "interrupt took while those frames went out, against the main loop's spin rate without them",
    stated=False)
msr("t_render_rays", 21.67, "ms", src=f"{_COST}: the mean time LVGL drew a full frame of the "
    "Settings page with the sunburst turning, ten frames a second for 5 s, the costliest page "
    "measured", stated=False)
