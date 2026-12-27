# Counts the machine config's lamps and LEDs before PlatformIO collects sources to compile.
import sys
from importlib import invalidate_caches
from importlib.util import find_spec, module_from_spec, spec_from_file_location
from inspect import currentframe, getframeinfo
from os.path import abspath, dirname, join

Import("env")

# The Python of PlatformIO's VS Code extension comes without PyYAML.
if find_spec("yaml") is None:
    env.Execute("$PYTHONEXE -m pip install pyyaml")
    invalidate_caches()

script = abspath(join(dirname(getframeinfo(currentframe()).filename), "lamp-counts.py"))
spec = spec_from_file_location("lamp_counts", script)
lamp_counts = module_from_spec(spec)
spec.loader.exec_module(lamp_counts)

try:
    lamp_counts.generate()
except (ImportError, OSError, lamp_counts.CountError) as e:
    sys.stderr.write(f"generate-lamp-counts.py: {e}\n")
    env.Exit(1)
