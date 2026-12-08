"""Stops a Teensy build on Windows before it compiles when its library folder lies too deep.

The Teensy's compiler on Windows opens no path longer than 259 characters. LVGL's headers include
each other through chains of "../", which the compiler joins without shortening, so the longest
path it opens lies far below the project's library folder. A worktree's build folder takes its name
from the project's path, so a long worktree name pushes that path past the limit, and the compiler
then reports a header it cannot find. This script names the cause instead.

PlatformIO runs it before the build as an extra script, from teensy41.ini.
"""

import os
import sys

Import("env")  # noqa: F821, SCons hands the build environment to an extra script

# the longest path Windows opens without its long path prefix, 260 characters with the closing NUL
WINDOWS_PATH_MAX = 259
# measured: the path the compiler opened for lv_conf_internal.h through lv_draw_sw_vector.c, below
# the environment's library folder, with LVGL 9.6.0
LONGEST_BELOW_LIBDEPS = 138

if os.name == "nt":
    libdeps = os.path.join(env.subst("$PROJECT_LIBDEPS_DIR"), env.subst("$PIOENV"))  # noqa: F821
    longest = len(libdeps) + 1 + LONGEST_BELOW_LIBDEPS
    if longest > WINDOWS_PATH_MAX:
        sys.stderr.write(
            f"path-length.py: the build folder {libdeps} makes LVGL's longest include path "
            f"{longest} characters long, and Windows opens at most {WINDOWS_PATH_MAX}. Give the "
            f"worktree a name shorter by {longest - WINDOWS_PATH_MAX} characters or more.\n")
        env.Exit(1)  # noqa: F821
