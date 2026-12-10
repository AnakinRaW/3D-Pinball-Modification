# Writes the commit the firmware is built from before PlatformIO collects sources to compile.
import sys
from importlib.util import module_from_spec, spec_from_file_location
from inspect import currentframe, getframeinfo
from os.path import abspath, dirname, join

Import("env")

script = abspath(join(dirname(getframeinfo(currentframe()).filename), "firmware-commit.py"))
spec = spec_from_file_location("firmware_commit", script)
firmware_commit = module_from_spec(spec)
spec.loader.exec_module(firmware_commit)

try:
    firmware_commit.generate()
except OSError as e:
    sys.stderr.write(f"generate-firmware-commit.py: {e}\n")
    env.Exit(1)
