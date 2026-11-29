# Generates the firmware's config keys and rules from the shared JSON schema before PlatformIO
# collects sources to compile.
import sys
from importlib.util import module_from_spec, spec_from_file_location
from inspect import currentframe, getframeinfo
from os.path import abspath, dirname, join

Import("env")

script = abspath(join(dirname(getframeinfo(currentframe()).filename), "config-schema.py"))
spec = spec_from_file_location("config_schema", script)
config_schema = module_from_spec(spec)
spec.loader.exec_module(config_schema)

try:
    config_schema.generate()
except (OSError, config_schema.SchemaError) as e:
    sys.stderr.write(f"generate-config-keys.py: {e}\n")
    env.Exit(1)