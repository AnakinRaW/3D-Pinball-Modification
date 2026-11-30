# Writes the table of the files the firmware takes from the memory card before PlatformIO collects
# sources to compile.
import sys
from importlib.util import module_from_spec, spec_from_file_location
from inspect import currentframe, getframeinfo
from os.path import abspath, dirname, join

Import("env")

script = abspath(join(dirname(getframeinfo(currentframe()).filename), "card-resources.py"))
spec = spec_from_file_location("card_resources", script)
card_resources = module_from_spec(spec)
spec.loader.exec_module(card_resources)

try:
    card_resources.generate()
except (OSError, KeyError, card_resources.ResourceError) as e:
    sys.stderr.write(f"generate-card-resources.py: {e}\n")
    env.Exit(1)
