# Writes the Teensy's pins from the pin table before PlatformIO collects sources to compile.
import sys
from importlib.util import module_from_spec, spec_from_file_location
from inspect import currentframe, getframeinfo
from os.path import abspath, dirname, join

Import("env")

script = abspath(join(dirname(getframeinfo(currentframe()).filename), "pins.py"))
spec = spec_from_file_location("pins", script)
pins = module_from_spec(spec)
spec.loader.exec_module(pins)

try:
    pins.generate()
except (OSError, pins.PinError) as e:
    sys.stderr.write(f"generate-pins.py: {e}\n")
    env.Exit(1)
