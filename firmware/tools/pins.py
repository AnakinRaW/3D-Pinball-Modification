"""The Teensy's pins as C++ constants, taken from the pin table.

`python firmware/tools/pins.py` writes firmware/src/core/pins.h from docs/pin-assignment.md, so the
code and the allocation cannot disagree. Every build runs it before it compiles, through
generate-pins.py. The header is written only where a pin changed, so a build compiles nothing again.

A constant names the signals it takes as the table's Signal column names them up to the first comma.
A signal of the table without a constant fails the run, and so does a constant without its signal.
"""
import re
import sys
from datetime import datetime
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
TABLE = ROOT / "docs" / "pin-assignment.md"
HEADER = ROOT / "firmware" / "src" / "core" / "pins.h"
# the tables' heads: the allocation and the reserved pins
HEAD = "| Pin | Signal | Peripheral | Subsystem |"
# the pins of the memory chip on the Teensy's underside, which the Teensy core sets up
CORE_SIGNALS = "PSRAM "

# Each group's comment and its constants: the name, then one signal, or a list of them for an array
# and the comment that spans the list
GROUPS = [
    ("the display's bus", [
        ("DISPLAY_DATA", [f"D{bit} to the display" for bit in range(8)], "D0 to D7"),
        ("DISPLAY_WR", "WR to the display"),
        ("DISPLAY_CS", "CS to the display controller"),
        ("DISPLAY_DC", "D/C to the display"),
        ("BACKLIGHT", "Backlight"),
    ]),
    ("the touch controller on Wire", [
        ("TOUCH_SDA", "SDA to the touch controller"),
        ("TOUCH_SCL", "SCL to the touch controller"),
    ]),
    ("the rotary sensor and the port expander on Wire2", [
        ("WIRE2_SDA", "SDA on Wire2"),
        ("WIRE2_SCL", "SCL on Wire2"),
        ("EXPANDER_INT", "Interrupt from the port expander"),
    ]),
    ("the solenoids", [
        ("SOLENOID_TRIGGERS", [f"Solenoid trigger {n}" for n in range(1, 5)],
         "Solenoid trigger 1 to 4"),
        ("SOLENOID_SENSES", [f"Solenoid sense {n}" for n in range(1, 4)],
         "Solenoid sense 1 to 3"),
    ]),
    ("the drain's servo", [("SERVO", "Servo signal")]),
    ("the lighting", [("LED_CHAINS", [f"LED chain {c}" for c in "ABCDEF"], "LED chain A to F")]),
    ("the IR ball sensing. The SPI library takes MOSI, MISO and SCK by itself", [
        ("IR_CLOCK", "CLOCK"),
        ("IR_CS_A", "CS-A"),
        ("IR_CS_B", "CS-B"),
        ("IR_MOSI", "MOSI"),
        ("IR_MISO", "MISO"),
        ("IR_SCK", "SCK"),
    ]),
    ("the amplifier. The Audio library takes these pins by itself", [
        ("AUDIO_DIN", "DIN to the DFR0954"),
        ("AUDIO_LRC", "LRC to the DFR0954"),
        ("AUDIO_BCLK", "BCLK to the DFR0954"),
        ("AUDIO_MCLK", "MCLK"),
    ]),
]
# FlexIO addresses a pin by its signal: the constant, then the pin's signal in the table
FLEXIO = [
    ("DISPLAY_DATA_FLEXIO", "D0 to the display", "FlexIO3's signal of D0. D1 to D7 take the next ones"),
    ("DISPLAY_WR_FLEXIO", "WR to the display", "FlexIO3's signal of WR"),
]


class PinError(Exception):
    """The table and the constants disagree."""


def read_table(text):
    """Gets each signal's pin and peripheral from both tables of the document."""
    found = {}
    pins = {}
    inside = False
    for line in text.splitlines():
        if line.strip() == HEAD:
            inside = True
            continue
        if not line.startswith("|"):
            inside = False
            continue
        cells = [cell.strip() for cell in line.strip("|").split("|")]
        if not inside or not cells[0].isdigit():
            continue
        pin, signal, peripheral = int(cells[0]), cells[1].split(",")[0], cells[2]
        if signal in found:
            raise PinError(f"the table gives the signal {signal} twice")
        if pin in pins:
            raise PinError(f"the table gives pin {pin} to {pins[pin]} and to {signal}")
        found[signal] = (pin, peripheral)
        pins[pin] = signal
    return found


def body(table):
    """Gets the header's text below the two lines that name its source."""
    left = {signal for signal in table if not signal.startswith(CORE_SIGNALS)}

    def pin(signal):
        if signal not in table:
            raise PinError(f"the table holds no signal {signal}")
        left.discard(signal)
        return table[signal][0]

    lines = ["// The Teensy 4.1's pins, each with the signal it carries.",
             "#pragma once",
             "#include <stdint.h>",
             "",
             "namespace pins {",
             ""]
    for comment, constants in GROUPS:
        lines.append(f"// {comment}")
        for name, signals, *span in constants:
            if isinstance(signals, list):
                numbers = ", ".join(str(pin(signal)) for signal in signals)
                lines.append(f"constexpr uint8_t {name}[] = {{{numbers}}};   // {span[0]}")
            else:
                lines.append(f"constexpr uint8_t {name} = {pin(signals)};   // {signals}")
        lines.append("")
    lines.append("// the FlexIO signals of the display's bus")
    for name, signal, comment in FLEXIO:
        pin(signal)
        number = re.fullmatch(r"FlexIO\d pin (\d+)", table[signal][1])
        if number is None:
            raise PinError(f"the table gives {signal} no FlexIO pin")
        lines.append(f"constexpr uint8_t {name} = {number[1]};   // {comment}")
    lines += ["", "}   // namespace pins", ""]
    if left:
        raise PinError(f"no constant takes the signals {', '.join(sorted(left))}")
    return "\n".join(lines)


def generate():
    """Writes the header, and leaves the file alone where every pin is the same."""
    contents = body(read_table(TABLE.read_text(encoding="utf-8")))
    if HEADER.exists() and HEADER.read_text(encoding="utf-8").split("\n", 2)[-1] == contents:
        return
    stamp = ("// Generated by firmware/tools/pins.py from docs/pin-assignment.md\n"
             f"// on {datetime.now():%Y-%m-%d %H:%M}. Edits are lost at the next run.\n")
    HEADER.write_text(stamp + contents, encoding="utf-8", newline="\n")


if __name__ == "__main__":
    try:
        generate()
    except (OSError, PinError) as e:
        sys.exit(f"pins.py: {e}")
