# Fails a Teensy 4.1 build whose heap keeps less than HEAP_FLOOR_BYTES of
# firmware/src/core/heap-floor.h. The heap lies in RAM2,
# between the static variables there and the end of RAM2. The start takes the lighting's colors and
# the words of its frame from it, and libyaml takes its buffers from it for each file it parses.
# An image past the floor still links, and the start then finds no room for the LEDs' frame.
#
# The heap is _heap_end minus _heap_start, the two symbols the linker scripts set.
#
# It names every variable of LARGE_BYTES or more among the host's and the game's static variables,
# which the linker scripts place in RAM2 by their folder between _sbss_ram2 and _ebss_ram2, so a
# large object that lands there shows by name.
import os
import re
import shutil
import subprocess
from inspect import currentframe, getframeinfo
from pathlib import Path

Import("env")

TOOLS = Path(getframeinfo(currentframe()).filename).resolve().parent
FLOOR_HEADER = TOOLS.parent / "src" / "core" / "heap-floor.h"
KB = 1024
NAMES = ("_heap_start", "_heap_end", "_sbss_ram2", "_ebss_ram2")
# the size from which a static variable in RAM2 is named, an eighth of the floor
LARGE_BYTES = 8 * 1024
# nm's letters for an initialized and a zero-initialized variable, local or global
VARIABLE_TYPES = "bBdD"


def floor_bytes():
    """Gets HEAP_FLOOR_BYTES from its header."""
    found = re.search(r"HEAP_FLOOR_BYTES = (\d+) \* 1024;", FLOOR_HEADER.read_text(encoding="utf-8"))
    return int(found[1]) * KB if found else None


def nm_path():
    """Gets the toolchain's nm."""
    # OBJCOPY names the toolchain's arm-none-eabi-objcopy, which nm stands beside, on the path
    # PlatformIO gives the build.
    objcopy = env.subst("$OBJCOPY")
    return shutil.which(objcopy[: -len("objcopy")] + "nm", path=env["ENV"]["PATH"])


def symbols(elf):
    """Gets the values of the linker scripts' symbols in NAMES from the image."""
    out = subprocess.run([nm_path(), elf], capture_output=True, text=True, check=True).stdout
    found = {}
    for line in out.splitlines():
        parts = line.split()
        if len(parts) == 3 and parts[2] in NAMES:
            found[parts[2]] = int(parts[0], 16)
    return found


def large_statics(elf, start, end):
    """Gets the name and the size of every variable of LARGE_BYTES or more between start and end,
    largest first."""
    out = subprocess.run([nm_path(), "-S", "-C", "--size-sort", "-r", elf],
                         capture_output=True, text=True, check=True).stdout
    found = []
    for line in out.splitlines():
        # address, size, type, then the demangled name, which may hold spaces
        parts = line.split(maxsplit=3)
        if len(parts) < 4 or parts[2] not in VARIABLE_TYPES:
            continue
        address, size = int(parts[0], 16), int(parts[1], 16)
        if size >= LARGE_BYTES and start <= address < end:
            found.append((parts[3], size))
    return found


def check(target, source, env):
    elf = target[0].get_abspath()
    found = symbols(elf)
    missing = [n for n in NAMES if n not in found]
    if missing:
        print(f"heap-floor: {os.path.basename(elf)} names no {', '.join(missing)}")
        return 1
    floor = floor_bytes()
    if floor is None:
        print(f"heap-floor: {FLOOR_HEADER} gives no HEAP_FLOOR_BYTES in KB")
        return 1
    heap = found["_heap_end"] - found["_heap_start"]
    for name, size in large_statics(elf, found["_sbss_ram2"], found["_ebss_ram2"]):
        print(f"heap-floor: {size / KB:.1f} KB in RAM2 for {name}")
    if heap < floor:
        print(f"heap-floor: the heap keeps {heap / KB:.1f} KB, below the floor of "
              f"{floor // KB} KB")
        return 1
    print(f"heap-floor: the heap keeps {heap / KB:.1f} KB, the floor is {floor // KB} KB")
    return 0


env.AddPostAction("$BUILD_DIR/${PROGNAME}.elf",
                  env.Action(check, "Checking the room RAM2 keeps for the heap"))
