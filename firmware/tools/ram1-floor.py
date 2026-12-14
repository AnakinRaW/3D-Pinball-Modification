# Fails a Teensy 4.1 build whose RAM1 keeps less than RAM1_FREE_MIN_BYTES free for local
# variables, the figure teensy_size prints. That room lies between the static variables and the top
# of RAM1, and the stacks grow into it: the interrupts' stack of configMAIN_STACK_DEPTH, and in the
# firmware the main task's stack below it. An image past the floor still links, and a deep
# nesting of interrupts then runs into the guard behind the variables and faults.
#
# The room is _estack minus _ebss, the two symbols PJRC's linker script sets: _ebss ends the
# static variables, and _estack sits below the 32 KB banks of RAM1 that ITCM takes for code.
#
# The script also prints how much more code ITCM takes before it needs a further bank. Code past
# that edge takes a whole bank of 32 KB from the room for local variables at once.
#
# It names every variable of LARGE_BYTES or more that lies in RAM1, with its size, so a large
# object that lands there shows by name. The host's and the game's static variables lie in RAM2,
# where the linker scripts place them by their folder.
import os
import shutil
import subprocess

Import("env")

# the floor: the interrupts' stack of 8 KB that firmware/include/freertos_config_override.h sets
# as configMAIN_STACK_DEPTH, and as much again for what a branch adds before it merges
RAM1_FREE_MIN_BYTES = 16 * 1024
ITCM_BANK_BYTES = 32 * 1024   # the size of a FlexRAM bank, which PJRC's linker script counts in
KB = 1024
NAMES = ("_ebss", "_estack", "_stext", "_etext", "_itcm_block_count")
# the size from which a variable in RAM1 is named, a quarter of the floor
LARGE_BYTES = 8 * 1024
# pjrc.com/store/teensy41.html, Memory: RAM1's data half, DTCM, where the static variables lie
DTCM_START = 0x20000000
DTCM_BYTES = 512 * 1024
# nm's letters for an initialized and a zero-initialized variable, local or global
VARIABLE_TYPES = "bBdD"


def nm_path():
    """Gets the toolchain's nm."""
    # OBJCOPY names the toolchain's arm-none-eabi-objcopy, which nm stands beside, on the path
    # PlatformIO gives the build.
    objcopy = env.subst("$OBJCOPY")
    return shutil.which(objcopy[: -len("objcopy")] + "nm", path=env["ENV"]["PATH"])


def symbols(elf):
    """Gets the values of the linker script's symbols in NAMES from the image."""
    out = subprocess.run([nm_path(), elf], capture_output=True, text=True, check=True).stdout
    found = {}
    for line in out.splitlines():
        parts = line.split()
        if len(parts) == 3 and parts[2] in NAMES:
            found[parts[2]] = int(parts[0], 16)
    return found


def large_variables(elf):
    """Gets the name and the size of every variable in RAM1 of LARGE_BYTES or more, largest first."""
    out = subprocess.run([nm_path(), "-S", "-C", "--size-sort", "-r", elf],
                         capture_output=True, text=True, check=True).stdout
    found = []
    for line in out.splitlines():
        # address, size, type, then the demangled name, which may hold spaces
        parts = line.split(maxsplit=3)
        if len(parts) < 4 or parts[2] not in VARIABLE_TYPES:
            continue
        address, size = int(parts[0], 16), int(parts[1], 16)
        if size >= LARGE_BYTES and address - DTCM_START < DTCM_BYTES:
            found.append((parts[3], size))
    return found


def check(target, source, env):
    elf = target[0].get_abspath()
    found = symbols(elf)
    missing = [n for n in NAMES if n not in found]
    if missing:
        print(f"ram1-floor: {os.path.basename(elf)} names no {', '.join(missing)}")
        return 1
    free = found["_estack"] - found["_ebss"]
    code = found["_etext"] - found["_stext"]
    banks = found["_itcm_block_count"]
    edge = banks * ITCM_BANK_BYTES - code
    print(f"ram1-floor: ITCM takes {code / KB:.1f} KB of code in {banks} banks of "
          f"{ITCM_BANK_BYTES // KB} KB, {edge / KB:.1f} KB more code takes a further bank")
    for name, size in large_variables(elf):
        print(f"ram1-floor: {size / KB:.1f} KB in RAM1 for {name}")
    if free < RAM1_FREE_MIN_BYTES:
        print(f"ram1-floor: RAM1 keeps {free / KB:.1f} KB free for local variables, below the "
              f"floor of {RAM1_FREE_MIN_BYTES // KB} KB")
        return 1
    print(f"ram1-floor: RAM1 keeps {free / KB:.1f} KB free for local variables, the floor is "
          f"{RAM1_FREE_MIN_BYTES // KB} KB")
    return 0


env.AddPostAction("$BUILD_DIR/${PROGNAME}.elf",
                  env.Action(check, "Checking the room RAM1 keeps for local variables"))
