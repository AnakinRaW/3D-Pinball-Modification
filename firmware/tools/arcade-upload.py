# Has the Arcade release the Teensy's serial port before PlatformIO uploads, and return it when the
# run ends, whether the upload worked or not. Without a running Arcade it does nothing.
import atexit
import inspect
import os
import sys

Import("env")

# SCons runs this file without __file__, so its folder comes from the frame
sys.path.insert(0, os.path.dirname(os.path.abspath(inspect.getframeinfo(inspect.currentframe()).filename)))
import arcade_port    # noqa: E402


def release(*_args, **_kwargs):
    if arcade_port.release("the PlatformIO upload"):
        print("the Arcade released the Teensy's port for the upload")
        atexit.register(arcade_port.give_back)


env.AddPreAction("upload", release)
