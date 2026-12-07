# Makes PlatformIO's upload fail where the firmware did not reach a Teensy. Teensy Loader takes the
# file and PlatformIO reports success whether a Teensy took it or not. Before the upload this
# script requires a Teensy on USB, with its serial port or in its bootloader. During the upload it
# watches the Teensy's serial port, which goes while the bootloader writes the flash and comes back
# once the new firmware runs. The upload fails where the port does not come back within
# RETURN_TIMEOUT_S.
import os
import subprocess
import sys
import threading
import time

Import("env")

import serial.tools.list_ports  # noqa: E402

TEENSY_VID = 0x16C0          # PJRC's USB vendor id, for the serial port and the bootloader
POLL_S = 0.1                 # how often the watcher looks at the ports
RETURN_TIMEOUT_S = 20        # the longest the port may stay away after the upload has started
PNP_TIMEOUT_S = 15           # the longest the query of Windows' USB devices may take

watch = {"stop": threading.Event(), "gone": False, "back": False, "thread": None}


def serial_port():
    """Gets the Teensy's serial port, None while it shows none."""
    for port in serial.tools.list_ports.comports():
        if port.vid == TEENSY_VID:
            return port.device
    return None


def bootloader_on_usb():
    """Gets whether a device of PJRC is on USB without a serial port, such as the bootloader."""
    if sys.platform == "win32":
        query = ("Get-PnpDevice -PresentOnly | Where-Object { $_.InstanceId -like 'USB\\VID_16C0*' }"
                 " | Select-Object -First 1 -ExpandProperty InstanceId")
        try:
            out = subprocess.run(["powershell", "-NoProfile", "-Command", query],
                                 capture_output=True, text=True, timeout=PNP_TIMEOUT_S).stdout
        except (OSError, subprocess.TimeoutExpired):
            return True
        return out.strip() != ""
    if sys.platform.startswith("linux"):
        root = "/sys/bus/usb/devices"
        for device in os.listdir(root) if os.path.isdir(root) else []:
            try:
                with open(os.path.join(root, device, "idVendor")) as f:
                    if int(f.read().strip(), 16) == TEENSY_VID:
                        return True
            except (OSError, ValueError):
                continue
        return False
    # Elsewhere the check cannot look, and the upload goes ahead.
    return True


def follow_port():
    """Notes when the serial port goes and when it comes back."""
    while not watch["stop"].is_set():
        present = serial_port() is not None
        if not present:
            watch["gone"] = True
        elif watch["gone"]:
            watch["back"] = True
            return
        time.sleep(POLL_S)


def before_upload(*_args, **_kwargs):
    port = serial_port()
    if port is None and not bootloader_on_usb():
        sys.stderr.write("no Teensy on USB, so nothing is uploaded\n")
        env.Exit(1)
    # A Teensy in its bootloader shows no port, and the port's first appearance counts as its return.
    watch["gone"] = port is None
    watch["thread"] = threading.Thread(target=follow_port, daemon=True)
    watch["thread"].start()


def after_upload(*_args, **_kwargs):
    watch["thread"].join(RETURN_TIMEOUT_S)
    watch["stop"].set()
    if watch["back"]:
        print("the Teensy runs the new firmware, its port is %s" % serial_port())
        return 0
    if not watch["gone"]:
        sys.stderr.write("the Teensy's port never went, so Teensy Loader wrote nothing\n")
    else:
        sys.stderr.write("the Teensy's port did not come back within %d s, so the new firmware "
                         "does not run or does not open USB serial\n" % RETURN_TIMEOUT_S)
    return 1


env.AddPreAction("upload", before_upload)
env.AddPostAction("upload", after_upload)
