"""Sets the input buffer of libyaml to RAW_BUFFER_BYTES in its sources, before they compile.

libyaml takes its input buffers from the heap for every parse: INPUT_RAW_BUFFER_SIZE for the text as
read and three times that for the text decoded. Its 16 KB give 64 KB, which RAM2's heap holds in one
piece only right after the start. libyaml reads the text in steps of that size, so a smaller buffer
costs a few more refills and sets no limit on a file or a value. With 1 KB a parse takes about 4 KB
and finds them at any time.

As a PlatformIO pre-script it sets the buffer in the libyaml that the environment installed, and does
nothing in an environment without libyaml. Called with the path of a yaml_private.h, as the Arcade's
CMake build does, it sets the buffer there. A file that holds the buffer already stays as it is.
"""
import glob
import os
import re
import sys

RAW_BUFFER_BYTES = 1024
DEFINE = re.compile(r"^(#define INPUT_RAW_BUFFER_SIZE\s+)(\d+)\s*$", re.MULTILINE)


def set_buffer(path):
    """Writes RAW_BUFFER_BYTES into the define of the file. Fails where the define is missing."""
    with open(path, encoding="utf-8") as f:
        text = f.read()
    found = DEFINE.findall(text)
    if len(found) != 1:
        raise SystemExit(f"libyaml-buffers: {path} holds no single INPUT_RAW_BUFFER_SIZE")
    if int(found[0][1]) == RAW_BUFFER_BYTES:
        return
    text = DEFINE.sub(lambda m: m.group(1) + str(RAW_BUFFER_BYTES), text)
    # Builds that run at the same time read the file, so it is replaced in one step.
    part = f"{path}.{os.getpid()}.part"
    with open(part, "w", encoding="utf-8", newline="") as f:
        f.write(text)
    os.replace(part, path)
    print(f"libyaml-buffers: INPUT_RAW_BUFFER_SIZE set to {RAW_BUFFER_BYTES} in {path}")


try:
    Import("env")  # noqa: F821, SCons gives it to a PlatformIO script
except NameError:
    env = None

if env is not None:
    libdeps = env.subst("$PROJECT_LIBDEPS_DIR/$PIOENV")
    for header in glob.glob(os.path.join(libdeps, "libyaml*", "src", "yaml_private.h")):
        set_buffer(header)
elif __name__ == "__main__":
    if len(sys.argv) != 2:
        raise SystemExit("usage: libyaml-buffers.py <yaml_private.h>")
    set_buffer(sys.argv[1])
