# Fails the firmware's build when a file of firmware/src takes a block from the heap that the sum in
# main.cpp lacks. That sum is a static_assert, which holds the blocks of the start against the heap
# at compile time, so a block it does not know would go unnoticed until the lights find no room.
#
# A file takes a block where its object calls new, malloc() or one of their kin. nm lists those calls.
# Blocks of the libraries stay out of it. checkHeapSpare() measures them at every start.
import shutil
import subprocess
from inspect import currentframe, getframeinfo
from pathlib import Path

Import("env")

MAIN = Path(getframeinfo(currentframe()).filename).resolve().parent.parent / "src" / "main.cpp"
SUM_START = "static_assert(Lighting::roomBytes("
# each file that takes blocks, and the function in main.cpp's sum that gives their bytes
HEAP_USERS = {
    "components/lamps.cpp": "Lamps::roomBytes(",
    "drivers/lighting.cpp": "Lighting::roomBytes(",
    "drivers/ws2812-flexio2.cpp": "Ws2812Flexio2::roomBytes(",
}
# the calls that take a block: C++'s new and new[] in every form, C's functions and Arduino's String
CALLS = ("_Znw", "_Zna", "_ZN6StringC", "_ZN6StringaS")
C_CALLS = {"malloc", "calloc", "realloc", "memalign", "aligned_alloc", "strdup", "strndup",
           "asprintf", "_malloc_r", "_calloc_r", "_realloc_r"}


def nm_path():
    """Gets the toolchain's nm."""
    objcopy = env.subst("$OBJCOPY")
    return shutil.which(objcopy[: -len("objcopy")] + "nm", path=env["ENV"]["PATH"])


def heap_calls(folder):
    """Gets the files below folder whose objects take a block, each with the calls it makes."""
    objects = [str(o.relative_to(folder)) for o in sorted(folder.rglob("*.cpp.o"))]
    out = subprocess.run([nm_path(), "-A", "-u", *objects], cwd=folder, capture_output=True,
                         text=True, check=True).stdout
    found = {}
    for line in out.splitlines():
        # "components\lamps.cpp.o:         U _Znaj"
        where, _, call = line.rpartition(" U ")
        call = call.strip()
        if call in C_CALLS or call.startswith(CALLS):
            name = where.split(".o:")[0].replace("\\", "/")
            found.setdefault(name, set()).add(call)
    return found


def problems(found, text):
    """Gets what keeps the sum in main.cpp from holding every block of the files in found."""
    start = text.find(SUM_START)
    total = text[start: text.find(";", start)] if start >= 0 else ""
    if not total:
        return [f"main.cpp holds no {SUM_START}"]
    wrong = []
    for name, calls in found.items():
        if name not in HEAP_USERS:
            wrong.append(f"{name} takes blocks from the heap ({', '.join(sorted(calls))}). Give it a "
                         f"static buffer, or add its bytes to the sum in main.cpp and the file to "
                         f"HEAP_USERS in heap-users.py")
        elif HEAP_USERS[name] not in total:
            wrong.append(f"the sum in main.cpp lacks {HEAP_USERS[name]}...) for {name}")
    wrong += [f"{name} takes no block, so it leaves HEAP_USERS and the sum in main.cpp"
              for name in HEAP_USERS if name not in found]
    return wrong


def check(target, source, env):
    found = heap_calls(Path(env.subst("$BUILD_DIR")) / "src")
    wrong = problems(found, MAIN.read_text(encoding="utf-8"))
    for w in wrong:
        print(f"heap-users: {w}")
    if not wrong:
        print(f"heap-users: the sum in main.cpp holds the blocks of {', '.join(sorted(found))}")
    return 1 if wrong else 0


env.AddPostAction("$BUILD_DIR/${PROGNAME}.elf",
                  env.Action(check, "Checking which files take blocks from the heap"))
