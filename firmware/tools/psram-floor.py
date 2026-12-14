# Fails a Teensy 4.1 build whose static variables in the PSRAM leave the screen's picture memory
# less than PICTURES_MIN_KB. The start gives the picture memory every byte of the PSRAM the
# static variables leave, and a video takes its frames from there. An image past the floor still
# links, and the screen then refuses a video beside a picture, or one that starts while a stopped
# video's reads still land.
#
# The static variables take _extram_end minus _extram_start, the two symbols the linker scripts
# set. The script names every variable of LARGE_KB or more among them, so a large buffer that lands
# in the PSRAM shows by name.
import os
import shutil
import subprocess

Import("env")

# the PSRAM chip on the Teensy (psram model: psram_size)
PSRAM_KB = 8192
# the floor: a video's frames read ahead, the rooms of a stopped video's two reads and a
# full-screen picture behind the video (display model: b_pictures_floor)
PICTURES_MIN_KB = 4200
KB = 1024
NAMES = ("_extram_start", "_extram_end")
# the size from which a static variable in the PSRAM is named
LARGE_KB = 64
# nm's letters for an initialized and a zero-initialized variable, local or global
VARIABLE_TYPES = "bBdD"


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
    """Gets the name and the size of every variable of LARGE_KB or more between start and end,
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
        if size >= LARGE_KB * KB and start <= address < end:
            found.append((parts[3], size))
    return found


def check(target, source, env):
    elf = target[0].get_abspath()
    found = symbols(elf)
    missing = [n for n in NAMES if n not in found]
    if missing:
        print(f"psram-floor: {os.path.basename(elf)} names no {', '.join(missing)}")
        return 1
    statics = found["_extram_end"] - found["_extram_start"]
    for name, size in large_statics(elf, found["_extram_start"], found["_extram_end"]):
        print(f"psram-floor: {size / KB:.1f} KB in the PSRAM for {name}")
    pictures = PSRAM_KB * KB - statics
    line = (f"the static variables take {statics / KB:.1f} KB, the picture memory keeps "
            f"{pictures / KB:.1f} KB")
    if pictures < PICTURES_MIN_KB * KB:
        print(f"psram-floor: {line}, below the floor of {PICTURES_MIN_KB} KB")
        return 1
    print(f"psram-floor: {line}, the floor is {PICTURES_MIN_KB} KB")
    return 0


env.AddPostAction("$BUILD_DIR/${PROGNAME}.elf",
                  env.Action(check, "Checking the room the PSRAM keeps for the pictures"))
