"""The figures of the firmware: its periods, its watchdog, its interrupts and its slots."""
import math

from figcheck import *

MODEL = Model.at(__file__, "firmware", "general-design.md",
                 drawings=["architecture.svg"],
                 documents=["driver-design.md", "error-handling.md", "logging.md", "io/i2c-bus.md",
                            "components/file-system.md", "game-abstraction.md",
                            "input-handling.md", "components/config.md", "host-screens.md",
                            "components/card-service.md", "io/command-input.md",
                            "operator-test.md", "replays.md", "components/bumpers.md"])
fig, ds, gr, msr, asm, dec = MODEL.declarers()
MODEL.ignores("README.md", "the index of the firmware documents for a visitor, which states no figure")
MODEL.ignores("game-files.md", "the format of a game file, whose numbers are the values of its example game")
MODEL.ignores("game-check.md", "the game check, whose numbers are the constants of firmware/analysis")
dec("n_balls_example", 3, "", src="the balls the example game in game-abstraction.md starts with")
dec("points_lane_example", 100, "", src="the points the example game gives for a lane it passes")
dec("t_ball_save_example", 10000, "", src="kSaveMs, the milliseconds the example game's ball save holds after a launch")

CORE = "PJRC's cores/teensy4"
IRQ = "Interrupts"

# -- the periods --------------------------------------------------------------
dec("t_tick", 5, "ms", src="the driver tick's period, driver-design.md, on which the rotary "
    "sensor's driver requests one read; model/parts/magnetic-rotary/figures.py requires the read to "
    "fit inside it")
dec("t_monitor", 100, "ms", src="how often the device monitor of error-handling.md asks every "
    "driver which parts of its device have failed")
dec("t_wdt", 2, "s", src="the watchdog timeout, error-handling.md; decided well inside the "
    "five-second limit of the solenoids' requirements, so a coil whose timer never fires is "
    "released by the restart")

MODEL.as_written("t_tick_us", of="t_tick", unit="µs")
MODEL.as_written("t_monitor_us", of="t_monitor", unit="µs")
dec("t_wdt_warn", 0.5, "s", src="how long before its restart the watchdog raises its warning, "
    "error-handling.md; WDOG1 counts it in steps of half a second, and the shortest step leaves "
    "the main loop the longest time to feed")

MODEL.as_written("t_wdt_s", of="t_wdt", unit="s")
ds("t_fault_reboot", 8, "s", src=f"{CORE}/startup.c, unused_interrupt_vector(): after a fault it "
   "waits 80 periods of PIT0 at 100 ms each, then restarts the Teensy")
_WATCHDOG_H = "firmware/src/core/watchdog.h"
MODEL.in_code("t_wdt", file=_WATCHDOG_H, name="TIMEOUT_S", unit="s")
MODEL.in_code("t_wdt_warn", file="firmware/src/core/watchdog.cpp", name="WARNING_MS", unit="ms")
MODEL.in_code("prio_wdt_warn", file="firmware/src/core/watchdog.cpp", name="WARNING_PRIORITY",
              unit="")

# how long nowUs() counts before it wraps, which before() in general-design.md orders across
ds("n_clock_range", 4294967296, "", src="GPT2's counter, 32 bits, i.MX RT1060 reference manual "
   "Rev. 3, General Purpose Timer, GPT_CNT")
dec("t_clock_step", 1, "µs", src="GPT2 counts the 24 MHz crystal divided by 24, its two prescalers "
    "in startClock() of firmware/src/core/clock.cpp")
fig("t_clock_wrap", "minutes", "n_clock_range * t_clock_step", moves="+n_clock_range +t_clock_step",
    stated=False)

MODEL.owns("GPT2", "nowUs() reads its counter, which setup() starts, general-design.md")

# -- the I²C buses on Wire and Wire2, docs/firmware/io/i2c-bus.md -------------
dec("f_scl", 100, "kHz", src="the bus clock on Wire and on Wire2, Standard-mode, the rate a Wire "
    "object's begin() sets with setClock(100000); each I²C bus calls it at its first attach()")

MODEL.owns("Wire", "the I²C bus wireBus runs LPI2C1 and every transfer on the bus, "
           "docs/firmware/io/i2c-bus.md", serves=("magnetic-rotary", "port-expander"))
MODEL.owns("Wire2", "the I²C bus wire2Bus runs LPI2C4 and every transfer of the touch "
           "driver, docs/firmware/io/i2c-bus.md", serves=("display",))

# the one guard the watchdog keeps, as error-handling.md tabulates it
MODEL.uses("t_on_actual", of="solenoid", group="Solenoid Driver", section="Watchdog", stated=True)
MODEL.uses("t_hold_max", of="solenoid", group="Solenoid Driver", section="Watchdog", stated=True)

# -- the slots ----------------------------------------------------------------
dec("n_tick_slots", 12, "", src="the callbacks the driver tick holds, with room beyond the eight the machine's drivers take")
dec("n_monitor_slots", 13, "", src="the fault sources the device monitor can watch, one for each "
    "device of the machine, Device::Count in driver-design.md")
dec("n_queue", 32, "", src="the depth of the device monitor's event queue, error-handling.md; a "
    "converter that stops answering fails eight parts at once")
ds("n_capture", 16, "bytes", src="what a driver tick callback may capture, the size "
   f"teensy::inplace_function takes in {CORE}/IntervalTimer.h")

dec("n_producers", 11, "", src="the queues the event queue takes at most, PRODUCERS in "
    "firmware/src/core/event-queue.h: one for each driver that publishes events, as input-handling.md "
    "estimates them")
dec("b_event", 12, "bytes", src="sizeof(DriverEvent) in firmware/src/core/event-queue.h: its time, "
    "type, source and payload, the payload aligned to four bytes", stated=False)
# the device monitor's queue, DMAMEM in firmware/src/core/device-monitor.cpp
fig("ram_monitor_queue", "bytes", "n_queue.raw * b_event", moves="+n_queue +b_event",
    stated=False)
MODEL.draws("ram_monitor_queue", pool="RAM2")

MODEL.supplies("n_tick_slots", pool="driver tick")
MODEL.in_code("n_tick_slots", file="firmware/src/drivers/driver-base.h", name="SLOTS", unit="")
MODEL.supplies("n_monitor_slots", pool="device monitor")
MODEL.draws(pool="driver tick")   # the device monitor's own check

# -- the interrupts, a lower number preempting a higher one -------------------
with MODEL.block(section=IRQ):
    dec("prio_wdt_warn", 32, "", src="the watchdog's warning interrupt, which notes where the "
        "firmware hung; it fires only on the way to a restart",
        group="Watchdog, warning before a restart")
    ds("prio_default", 128, "", src=f"{CORE}/startup.c, which sets every interrupt to 128 before "
       "setup() runs", stated=False)
    dec("prio_ir", 64, "", src="the IR driver's two interrupts, whose read block has to end inside "
        "its phase", group="IR ball sensing, starting a sensor reading")
    dec("prio_pins", 96, "", src="the one IRQ every pin interrupt shares, which the main task sets "
        "once",
        group="Solenoids, controls and port expander, reacting to a contact, the switch or INT")
    dec("prio_tick", 96, "", src="the driver tick, kPriority in driver-design.md",
        group="Rotary sensor, port expander, solenoids, servo, controls, device monitor, display and touch, their periodic work")
    dec("prio_i2c", 160, "", src="the I²C buses' LPI2C1 and LPI2C4 interrupts, which have no "
        "deadline: below the audio DMA refill, which has one, and above FreeRTOS's limit, since they "
        "never call the kernel; docs/firmware/io/i2c-bus.md",
        group="I²C buses, running every transfer on Wire and Wire2")
    ds("prio_update", 208, "", src=f"{CORE}/AudioStream.cpp, NVIC_SET_PRIORITY(IRQ_SOFTWARE, 208), "
       "the Audio library's update", group="Audio, computing the next block of samples")
    dec("prio_card", 240, "", src="the SD controller's interrupt, in which SdFat ends a transfer, "
        "SD_PRIORITY in firmware/src/drivers/storage.cpp",
        group="Storage, SdFat ending a transfer")
    ds("prio_kernel_irq", 240, "", src="freertos-teensy 11.2.0-4, src/portable/port.c: PendSV and "
       "SysTick at portMIN_INTERRUPT_PRIORITY, 255, of which the Teensy's four priority bits keep "
       "240", group="FreeRTOS, its tick and its task switch")
    ds("stack_irq_port", 4, "KB", src="configMAIN_STACK_DEPTH in freertos-teensy's "
       "FreeRTOSConfig.h, 4096 bytes: the stack the port keeps for the interrupts at the top of "
       "RAM1", stated=False)
    MODEL.as_written("stack_irq_port_bytes", of="stack_irq_port", unit="bytes")
    dec("stack_irq", 8, "KB", src="configMAIN_STACK_DEPTH in the firmware's FreeRTOSConfig.h: the "
        "interrupts' stack at the top of RAM1, doubled from the port's value since six interrupt "
        "levels can nest; a test build measures about 2.1 KB for the deepest nesting, with the IR, "
        "pin and tick handlers estimated; the main task's stack takes the rest of RAM1 below it, "
        "behind 32 bytes the MPU forbids, so an overflowing interrupt stack faults at once",
        stated=False)
    MODEL.as_written("stack_irq_bytes", of="stack_irq", unit="bytes")
    ds("t_kernel_tick", 1, "ms", src="the kernel's tick, configTICK_RATE_HZ 1000 in "
       "freertos-teensy's FreeRTOSConfig.h; its hook counts millis() and micros()", stated=False)
    dec("n_kernel_level", 13, "", src="configLIBRARY_MAX_SYSCALL_INTERRUPT_PRIORITY in the "
        "firmware's copy of freertos-teensy's FreeRTOSConfig.h, raised from the port's 2, so the "
        "kernel's critical sections mask only the interrupts that call it: the audio update, "
        "FlexIO3 and the SD controller", stated=False)
    ds("n_prio_step", 16, "", src="the Teensy 4.1's NVIC keeps the upper four of a priority's "
       "eight bits, so priorities step by 16; freertos-teensy's FreeRTOSConfig.h shifts the "
       "configuration value by 8 minus configPRIO_BITS, 4", stated=False)

    # configMAX_SYSCALL_INTERRUPT_PRIORITY: the most urgent priority whose interrupt may call the
    # kernel, and the one the kernel's critical sections mask from
    fig("prio_kernel", "", "n_kernel_level * n_prio_step", moves="+n_kernel_level +n_prio_step",
        group="FreeRTOS's limit, from which on an interrupt may call FreeRTOS")
    dec("prio_display", 224, "", src="the display driver's FlexIO3 interrupt, which refills the "
        "bus and has no deadline, since a late refill only pauses the write strobe; "
        "docs/firmware/drivers/display.md", group="Display, sending a rectangle")
    fig("prio_ir_spi", "", "prio_ir",
        group="IR ball sensing and the break beam, taking each conversion's result")

    # output_i2s2.cpp attaches its DMA interrupt without a priority, so it keeps the default
    fig("prio_dma", "", "prio_default",
        group="Audio, refilling the half of the output buffer that has played")

# -- the log, docs/firmware/drivers/storage.md and docs/firmware/logging.md ---
dec("log_size", 1, "MB", src="the size a log file reaches before the logger turns to its other "
    "file, Logger::FILE_LIMIT_BYTES in firmware/src/logging/logger.h")
asm("log_line", 64, "bytes", src="an average line with its time, its writer and a short message, "
    "such as 52310 I host game started")
dec("t_log_flush", 1, "s", src="the time from one write of the waiting log lines to the next, "
    "CardAppender::WRITE_PERIOD_MS in firmware/src/io/card-appender.h")
MODEL.as_written("t_log_flush_us", of="t_log_flush", unit="µs")
dec("log_buffer", 64, "KB", src="the lines the logger holds in the PSRAM until they are on the "
    "card, Logger::BUFFER_BYTES in firmware/src/logging/logger.h, a decision: a burst of about a "
    "thousand lines, or a card that stalls for several seconds, loses none")
dec("log_line_max", 160, "bytes", src="the longest line with its line break, LOG_LINE_BYTES in "
    "firmware/src/logging/log-line.h; a longer line is cut")
dec("n_warnings", 16, "", src="the warnings the warning list keeps for the screen, "
    "WarningList::ENTRIES in firmware/src/logging/warning-list.h, a decision: a wrong config "
    "touches a handful of the places that warn, and a loop writes one warning for a mistake it "
    "finds many times")
dec("warning_text", 80, "bytes", src="the text a warning list's entry holds, "
    "WarningEntry::TEXT_BYTES in firmware/src/logging/warning-list.h, a decision: the line of a "
    "list row on the 320 px screen")
dec("n_trace_records", 256, "", src="the notes the debug trace holds in a debug build, "
    "TRACE_RECORDS in firmware/src/logging/debug-trace.cpp, a burst of interrupts while the main "
    "loop is away")
dec("debug_buffer", 16, "KB", src="the debug lines waiting for USB in a debug build, "
    "DEBUG_BUFFER_BYTES in firmware/src/logging/debug-log.cpp, in the PSRAM")
fig("n_buffer_lines", "", "log_buffer / log_line", "down", moves="+log_buffer -log_line",
    stated=False)
MODEL.draws("log_buffer", pool="PSRAM")
MODEL.draws("debug_buffer", pool="PSRAM")
MODEL.uses("f_s", of="audio")
MODEL.uses("t_wr_block", of="audio")
MODEL.uses("t_sdfat", of="audio")
MODEL.uses("i_supply_6a", of="lighting")
# -- the config component, firmware/src/components/config.h ------------------
dec("config_max", 8, "KB", src="the longest /config.yml the config component reads and writes, "
    "Config::FILE_BYTES in firmware/src/components/config.h, a decision: every setting of the "
    "machine with its IR channels and its lamps fits under it")
dec("n_config_entries", 512, "", src="the sections, list entries and values the config's tree "
    "holds together, Config::ENTRIES in firmware/src/components/config.h, a decision: the repository's "
    "machine config with its lamps takes 296, the Arcade's IR channels and pull times 68 more, so "
    "512 leave room")
dec("config_text", 8, "KB", src="the names and the values of the config's tree together, each "
    "with its end, Config::TEXT_BYTES in firmware/src/components/config.h, a decision: they take "
    "less than the file they come from")
dec("n_config_levels", 23, "", src="the levels of a YAML tree, its top included, YamlTree::LEVELS "
    "in firmware/src/components/yaml-tree.h, a decision: the deepest key of the config passes "
    "four names, a game's file nests its rules deeper, and a layout takes three levels for each "
    "widget it nests")
dec("n_config_decimals", 6, "", src="the decimal places of a value set() writes, DECIMALS in "
    "firmware/src/components/config.cpp, a decision: finer than any setting needs")
dec("n_config_digits", 12, "", src="the digits before the point of a value set() takes, "
    "Config::VALUE_LIMIT of 10^12 in firmware/src/components/config.h, a decision: the value with "
    "its decimal places fits a 64-bit integer")
dec("yaml_raw_buffer", 1, "KB", src="the bytes yaml_parser_initialize() takes from the heap for "
    "the input as read, INPUT_RAW_BUFFER_SIZE in libyaml's src/yaml_private.h, which "
    "firmware/tools/libyaml-buffers.py sets in place of libyaml's 16384, a decision: libyaml reads "
    "the text in steps of it, and a parse finds that much heap at any time")
ds("yaml_decode_factor", 3, "", src="libyaml 0.2.7, src/yaml_private.h: INPUT_BUFFER_SIZE is "
   "INPUT_RAW_BUFFER_SIZE times 3, the room for the input decoded")
fig("yaml_buffer", "KB", "yaml_raw_buffer * yaml_decode_factor",
    moves="+yaml_raw_buffer +yaml_decode_factor", stated=False)
fig("config_heap", "KB", "yaml_raw_buffer + yaml_buffer", moves="+yaml_raw_buffer +yaml_buffer")
MODEL.in_code("yaml_raw_buffer", file="firmware/tools/libyaml-buffers.py", name="RAW_BUFFER_BYTES",
              unit="bytes")
dec("b_config_entry", 20, "bytes", src="one entry of a YAML tree, YamlTree::Entry in "
    "firmware/src/components/yaml-tree.h: where its name and its text start, 4 bytes each, its "
    "parent, first entry and next entry, 2 bytes each, its line and column, 2 bytes each, and its "
    "kind of 1, padded to the 4 bytes of the starts", stated=False)
# the config's tree with its top, its text and the file's text, DMAMEM in firmware/src/main.cpp
fig("ram_config", "KB", "(n_config_entries.raw + 1) * b_config_entry + config_text + config_max",
    moves="+n_config_entries +b_config_entry +config_text +config_max", stated=False)
MODEL.draws("ram_config", pool="RAM2")
fig("n_log_lines", "", "log_size / log_line", moves="+log_size -log_line", stated=False)

# -- the card service, firmware/src/components/card-service.h -----------------
dec("card_chunk", 32, "KB", src="the largest chunk of a file the card service takes, and what "
    "CHECK reads at once, CardService::CHUNK_BYTES in firmware/src/components/card-service.h, a "
    "decision: every chunk the card writes costs it a fixed time to close the file, so a larger "
    "chunk copies faster. On the bench 8 MB went onto the card at 418 KB/s in 4 KB chunks, at "
    "1612 to 1926 KB/s in 32 KB chunks and at 2839 KB/s in 64 KB chunks. 64 KB leaves the test "
    "image too little RAM2 for the test task's stack")
dec("card_send", 4, "KB", src="the chunk the card service sends for GET, CardService::SEND_BYTES "
    "in firmware/src/components/card-service.h, a decision: a chunk leaves whole through the "
    "answers waiting for USB, which hold several")
dec("t_card_quiet", 2, "s", src="the longest silence inside a file before the card service ends "
    "it, CardService::QUIET_MS in firmware/src/components/card-service.h, a decision: longer than "
    "a chunk's write on the card")
dec("t_card_restart", 100, "ms", src="the wait between the card service's last answer and the "
    "restart, CardService::RESTART_MS in firmware/src/components/card-service.h, a decision: the "
    "answer leaves over USB within a few main loop passes")
dec("card_page", 1, "KB", src="the entries of a directory the card service lists at once, "
    "CardService::PAGE_BYTES in firmware/src/components/card-service.h, a decision: three of the "
    "longest entries", stated=False)
dec("answer_buffer", 16, "KB", src="the answers to the computer waiting for USB in every build, "
    "ANSWER_BUFFER_BYTES in firmware/src/logging/debug-log.cpp, in RAM2, a decision: the next "
    "chunk of a file waits while the one before leaves")
MODEL.draws("answer_buffer", pool="RAM2")
# the buffer of a chunk and of CHECK, and the page of the card service, DMAMEM in
# firmware/src/main.cpp; its command lines add a few hundred bytes
fig("ram_card_service", "KB", "card_chunk + card_page", moves="+card_chunk +card_page",
    stated=False)
MODEL.invariant("a chunk GET sends fits the answers waiting for USB", "card_send < answer_buffer")
MODEL.invariant("GET reads into the buffer of a chunk", "card_send <= card_chunk")
MODEL.draws("ram_card_service", pool="RAM2")

# -- the replays, replays.md ----------------------------------------------------
dec("replay_buffer", 64, "KB", src="the entries the replay recorder holds in the PSRAM until they are "
    "on the card, a decision: the log's size, which holds the header with the longest config and "
    "several seconds of the busiest play")
dec("replay_file_max", 32, "MB", src="the size at which a replay stops growing, a decision: many "
    "times a long game with the sea lion turning")
dec("n_replays", 100, "", src="the replays /replays keeps, the newest by their number, a decision")
dec("replay_name_max", 32, "", src="the most characters of a replay's name before its "
    "number, a decision that keeps /replays/<name>-<number>.run.json inside the storage driver's "
    "63 characters")
dec("seed_bits", 32, "bits", src="the width of a game's seed, the run format's seed in "
    "tools/arcade/src/sim/recording.ts")
dec("clock_bits", 32, "bits", src="the width of the driver's stamp, nowUs() in firmware/src/core/clock.h")
dec("replay_at_bits", 64, "bits", src="the width in which the recorder counts an entry's time since "
    "the game's start, a decision that outlasts the driver's clock")
dec("replay_watch_queue", 4, "KB", src="the lines the replay watch holds for USB while the Arcade "
    "follows a game, a decision: it bridges a few passes in which USB takes nothing, and a queue that "
    "overflows costs no entry, since the watch then names the replay again")
MODEL.in_code("replay_watch_queue", file="firmware/src/host/replay-watch.h", name="QUEUE_BYTES",
              unit="bytes")
# the buffer and the config's text, which the recorder copies into the header at a game's start,
# and the replay watch's queue
fig("ram_replays", "KB", "replay_buffer + config_max + replay_watch_queue",
    moves="+replay_buffer +config_max +replay_watch_queue", stated=False)
MODEL.draws("ram_replays", pool="PSRAM")
# the rest of the firmware's static variables in the PSRAM: the game loader's buffers, the host's
# views and light shows, the built-in game and the game's lights
msr("ram_psram_rest", 893.4, "KB", src="the release build's static variables in the PSRAM, "
    "_extram_end less _extram_start, 1801.4 KB, which firmware/tools/psram-floor.py prints after "
    "every build, less the sounds' rings, the log's buffer, the replays' buffer and config and the "
    "replay watch's queue",
    stated=False)
MODEL.draws("ram_psram_rest", pool="PSRAM")

# -- RAM2 that the libraries take, beside the buffers the drivers declare -----
ds("ram_usb_tx", 8, "KB", src=f"{CORE}/usb_serial.c: txbuffer, TX_SIZE 2048 times TX_NUM 4 bytes "
   "in DMAMEM, with the USB type Serial")
ds("ram_usb_rx", 4, "KB", src=f"{CORE}/usb_serial.c and usb_desc.h: rx_buffer, RX_NUM 8 times "
   "CDC_RX_SIZE_480 512 bytes in DMAMEM, with the USB type Serial")
dec("n_chain_max", 79, "", src="the longest LED chain, a perimeter segment, in the light layout "
    "table of docs/parts/lighting/design.md; the lighting driver sizes the frame's words by it")
fig("ram_usb", "KB", "ram_usb_tx + ram_usb_rx", moves="+ram_usb_tx +ram_usb_rx", stated=False)
# The lighting driver takes from the heap, which lies in RAM2 by PJRC's Teensy 4.1 page, the
# colors of every LED and the frame's words: each chain's words for the longest chain and the zero
# words after it, firmware/src/drivers/lighting.h and firmware/src/drivers/ws2812-flexio2.h. The budget takes every
# chain at the bound the config allows, so no config can leave the lighting without memory.
MODEL.uses("n_bits_led", of="lighting")
MODEL.uses("n_symbols_word", of="lighting")
MODEL.uses("n_latch_words", of="lighting")
MODEL.uses("n_chain_limit", of="lighting")
dec("n_led_chains", 6, "", src="Lighting::CHAINS in firmware/src/drivers/lighting.h, the chains "
    "whose words alternate in the frame")
dec("b_word", 4, "bytes", src="one word of a FlexIO shifter's 32-bit buffer, RM FlexIO SHIFTBUF")
dec("b_crgb", 3, "bytes", src="FastLED's CRGB, one byte each of red, green and blue")
fig("ram_lighting", "KB", "(n_chain_limit * n_bits_led / n_symbols_word + n_latch_words) * "
    "n_led_chains.raw * b_word + n_led_chains.raw * n_chain_limit.raw * b_crgb",
    moves="+n_chain_limit +n_bits_led -n_symbols_word +n_latch_words +n_led_chains +b_word +b_crgb",
    stated=False)

MODEL.draws("ram_usb", pool="RAM2")
MODEL.draws("ram_lighting", pool="RAM2")

# -- the host's screens, host-screens.md ----------------------------------------
_HOST = "decided with the host screens' storyboard"
dec("t_launch_card", 1.5, "s", src=f"about how long the launch card stays before the game's screen, {_HOST}")
dec("t_menu_idle", 20, "s", src=f"how long the menu stays open without a touch, {_HOST}")
dec("t_game_over", 3, "s", src=f"how long Game over shows before the first name entry, {_HOST}")
dec("t_name_idle", 30, "s", src=f"how long the name entry waits for a touch before it counts as Skip, {_HOST}")
dec("t_play_again", 15, "s", src=f"the countdown on the high scores that starts the same game again, {_HOST}")
dec("step_slider", 5, "%", src=f"the step of the minus and the plus beside a slider, {_HOST}")
dec("p_screen_floor", 10, "%", src="the backlight's brightness at the low end of the screen's "
    "slider, so the screen stays readable and the slider in reach")
MODEL.in_code("p_screen_floor", file="firmware/src/drivers/backlight.h", name="FLOOR_PERCENT",
              unit="%")
for _key, _name, _unit in (("t_game_over", "GAME_OVER_MS", "ms"),
                           ("t_name_idle", "NAME_IDLE_MS", "ms"),
                           ("t_play_again", "PLAY_AGAIN_S", "s")):
    MODEL.in_code(_key, file="firmware/src/host/post-game-pages.h", name=_name, unit=_unit)
MODEL.in_code("step_slider", file="firmware/src/components/controls.h", name="STEP_PERCENT", unit="%")
dec("t_layouts_budget", 200, "ms", src="the start's budget for reading every layout of the host, "
    "decided as a share of the start that the boot film covers")
MODEL.in_code("t_layouts_budget", file="firmware/tests/teensy/src/start-up/start-up.cpp",
              name="LAYOUTS_US", unit="µs")
msr("t_parse_itcm_saving", 23.5, "ms", src="start-up.layouts of the Teensy test image on the "
    "Teensy 4.1: the parsing of every layout with the code of libyaml and of the tree in ITCM, "
    "against the same parsing with that code in the flash")

# -- the operator test, operator-test.md ----------------------------------------
dec("t_test_refresh", 50, "ms", src="how often a station of the operator test refreshes its values, "
    "decided fast enough for a turning rod")
dec("t_test_cycle", 1, "s", src="the pause between two pulls of the operator test's CYCLE, decided "
    "so each pull is heard apart")
dec("t_test_arm", 60, "s", src="how long ARM keeps the bumpers' contacts armed in the operator "
    "test, decided long enough for a few balls")
MODEL.in_code("t_test_refresh", file="firmware/src/host/stations/station.h", name="REFRESH_MS", unit="ms")
MODEL.in_code("t_test_cycle", file="firmware/src/host/stations/stations.h", name="CYCLE_PAUSE_MS", unit="ms")
MODEL.in_code("t_test_arm", file="firmware/src/host/operator-test.h", name="ARM_MS", unit="ms")

# -- the bench, firmware/bench/load and firmware/bench/watchdog ----------------
_LOAD = "firmware/bench/load on the Teensy 4.1 under FreeRTOS with every load running at once: the IR timer on a PIT, the driver tick on GPT1, a movie read and drawn at 25 frames a second, four audio streams, saves and log lines"
msr("t_ir_jitter_bench", 0.35, "µs", src=f"{_LOAD}: the spread of the IR timer's interrupt, the "
    "largest of six runs of about 33000 interrupts each")
msr("t_tick_jitter_bench", 0.30, "µs", src=f"{_LOAD}: the spread of the driver tick's interrupt, "
    "the largest of six runs of about 4000 interrupts each")
MODEL.uses("t_jitter", of="ir-reflective", stated=False)
msr("t_wdt_warn_bench", 1.5, "s", src="firmware/bench/watchdog on the Teensy 4.1 under FreeRTOS, a "
    "hang with interrupts on: the time from the last feed to the warning interrupt, 1500 ms")

# -- what the firmware requires -----------------------------------------------
_I = MODEL.invariant

_I("the IR timer fired on the bench well inside the reserve its phase keeps for a late trigger",
   "t_ir_jitter_bench < t_jitter")
_I("the watchdog warned on the bench no later than it is set to", "t_wdt_warn_bench <= t_wdt - t_wdt_warn")

_I("the IR driver's interrupts preempt the pin interrupts and the driver tick, whose deadlines are "
   "milliseconds", "prio_ir < prio_pins and prio_ir < prio_tick")
_I("the Audio library's two interrupts sit below the IR, pin and driver-tick interrupts",
   "min(prio_dma, prio_update) > max(prio_ir, prio_pins, prio_tick)")
_I("the SD controller's interrupt sits beneath both, the lowest of all",
   "prio_card > max(prio_dma, prio_update, prio_ir, prio_pins, prio_tick, prio_display, prio_i2c)")
_I("the I²C bus's interrupt, which has no deadline, sits below the audio DMA refill, which has one",
   "prio_i2c > prio_dma")
_I("the display's FlexIO3 interrupt sits below the Audio library's two, so a refill never delays a "
   "block", "prio_display > max(prio_dma, prio_update)")
_I("the kernel never masks the IR driver's interrupts",
   "prio_ir < prio_kernel and prio_ir_spi < prio_kernel")
_I("the kernel never masks an interrupt that does not call it: the pins, the driver tick, the DMA "
   "interrupts and the I²C bus",
   "max(prio_pins, prio_tick, prio_dma, prio_i2c) < prio_kernel")
_I("every interrupt that calls the kernel lies at its threshold or below it: the audio update and "
   "FlexIO3 start reads", "prio_kernel <= min(prio_update, prio_display)")
_I("the kernel's tick and task switch wait for every other interrupt", "prio_kernel_irq >= "
   "max(prio_ir, prio_pins, prio_tick, prio_dma, prio_i2c, prio_update, prio_display, "
   "prio_card)")
_I("the device monitor checks on whole driver ticks", "(t_monitor / t_tick).raw.is_integer()")
_I("the device monitor's queue has a depth the event queue accepts, a power of two",
   "math.log2(n_queue.raw).is_integer()")
_I("an average log line fits the logger's buffer", "log_line < log_buffer")
_I("SdFat's longest wait ends before the watchdog restarts the Teensy", "t_sdfat < t_wdt")
_I("SdFat's longest wait ends before the watchdog warns, so a wait the main loop survives leaves "
   "no note", "t_sdfat < t_wdt - t_wdt_warn")
_I("the watchdog's warning preempts every driver interrupt, so a hang in any of them is noted",
   "prio_wdt_warn < min(prio_ir, prio_ir_spi, prio_pins, prio_tick, prio_dma, prio_i2c, "
   "prio_update, prio_display, prio_card)")
_I("the watchdog restarts a crashed Teensy before the core's fault handler does",
   "t_wdt < t_fault_reboot")
_I("FreeRTOS never masks the watchdog's warning, which does not call it",
   "prio_wdt_warn < prio_kernel")

for _text, _why in [
    ("0", "a loop's start, an empty count or mask, and a pure virtual function in the listings"),
    ("73021 W", "the time of an example log line in logging.md, where W is the level, no unit"),
    ("80211 W", "the time of an example log line in logging.md, where W is the level, no unit"),
]:
    MODEL.aside(_text, _why)
