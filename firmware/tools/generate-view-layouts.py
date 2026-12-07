# Embeds the host views' layout files, the built-in games' slides and the host's light shows before PlatformIO collects the
# sources to compile, through view-layouts.py, which writes view-layouts.h and host-shows.h only where a file changed.
import sys
from importlib.util import module_from_spec, spec_from_file_location
from inspect import currentframe, getframeinfo
from os.path import abspath, dirname, join

Import("env")

script = abspath(join(dirname(getframeinfo(currentframe()).filename), "view-layouts.py"))
spec = spec_from_file_location("view_layouts", script)
view_layouts = module_from_spec(spec)
spec.loader.exec_module(view_layouts)

try:
    view_layouts.generate()
    view_layouts.generate_shows()
except (OSError, view_layouts.LayoutError) as e:
    sys.stderr.write(f"generate-view-layouts.py: {e}\n")
    env.Exit(1)
