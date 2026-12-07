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


def symbols(elf):
    """Gets the values of the linker script's symbols in NAMES from the image."""
    # OBJCOPY names the toolchain's arm-none-eabi-objcopy, which nm stands beside, on the path
    # PlatformIO gives the build.
    objcopy = env.subst("$OBJCOPY")
    nm = shutil.which(objcopy[: -len("objcopy")] + "nm", path=env["ENV"]["PATH"])
    out = subprocess.run([nm, elf], capture_output=True, text=True, check=True).stdout
    found = {}
    for line in out.splitlines():
        parts = line.split()
        if len(parts) == 3 and parts[2] in NAMES:
            found[parts[2]] = int(parts[0], 16)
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
    if free < RAM1_FREE_MIN_BYTES:
        print(f"ram1-floor: RAM1 keeps {free / KB:.1f} KB free for local variables, below the "
              f"floor of {RAM1_FREE_MIN_BYTES // KB} KB")
        return 1
    print(f"ram1-floor: RAM1 keeps {free / KB:.1f} KB free for local variables, the floor is "
          f"{RAM1_FREE_MIN_BYTES // KB} KB")
    return 0


env.AddPostAction("$BUILD_DIR/${PROGNAME}.elf",
                  env.Action(check, "Checking the room RAM1 keeps for local variables"))
