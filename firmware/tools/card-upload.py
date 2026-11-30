"""Copies the repository's files for the memory card onto the card in the Teensy, over USB.

The script checks the machine config against its schema first. The firmware's card service then
takes the files while the machine runs, as the Arcade's Card view does. Each file goes in chunks with a checksum to a part file, which takes the file's place once it
is whole, so a pulled cable leaves the old file standing. Every file under firmware/src/resources/
but its README goes to the card's root with its path below that folder, so config.yml becomes
/config.yml. Every file under games/ goes to /games/ with its path. A file on the card that the copy
writes is replaced. Every other file on the card stays. The Teensy restarts at the end and starts
with the new files.

    python firmware/tools/card-upload.py                   firmware/src/resources/ and games/
    python firmware/tools/card-upload.py <file>            the named files of the repository
    python firmware/tools/card-upload.py --port COM3       a given port instead of the first Teensy
    python firmware/tools/card-upload.py --no-restart      leaves the machine running

python -m platformio run -t uploadcard runs it with no arguments.

Exit code 0 when every file is on the card, 1 when the config breaks its schema or a file is not
on the card, 2 when no Teensy answers.
docs/firmware/components/card-service.md gives the commands and the answers.
"""

import argparse
import os
import secrets
import subprocess
import sys
import time
import zlib

import serial
import serial.tools.list_ports

import arcade_port

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
RESOURCES = os.path.join(ROOT, "firmware", "src", "resources")    # the card's root
GAMES = os.path.join(ROOT, "games")                               # the card's /games/
SKIPPED = {"README.md"}    # the folder's description, which stays in the repository
TEENSY_VID = 0x16C0        # PJRC's USB vendor id
BAUD = 115200              # ignored by USB serial, needed by pyserial
CHUNK_BYTES = 4096         # CardService::CHUNK_BYTES
ANSWER_TIMEOUT_S = 10      # longer than any write of a chunk takes on the card
OPEN_TIMEOUT_S = 20        # the Teensy's start after a flash
RETRIES = 3                # the times a chunk whose checksum failed is sent again
PREFIX = "CARD "


class Failure(Exception):
    pass


def find_port():
    for port in serial.tools.list_ports.comports():
        if port.vid == TEENSY_VID:
            return port.device
    return None


def open_port(name):
    deadline = time.monotonic() + OPEN_TIMEOUT_S
    while time.monotonic() < deadline:
        found = name or find_port()
        if found is not None:
            try:
                return serial.Serial(found, BAUD, timeout=0.2)
            except (serial.SerialException, OSError):
                pass
        time.sleep(0.2)
    return None


class Link:
    """The serial port to the card service, read as answers."""

    def __init__(self, port):
        self.port = port
        self.buffer = b""

    def send(self, data):
        self.port.write(data)

    def answer(self):
        """Gets the next line that starts with CARD, without the prefix."""
        deadline = time.monotonic() + ANSWER_TIMEOUT_S
        while True:
            while b"\n" not in self.buffer:
                if time.monotonic() > deadline:
                    raise Failure("the Teensy did not answer in time")
                self.buffer += self.port.read(self.port.in_waiting or 1)
            line, self.buffer = self.buffer.split(b"\n", 1)
            text = line.decode(errors="replace").rstrip("\r")
            if text.startswith(PREFIX):
                return text[len(PREFIX):]

    def hello(self):
        """Greets the card service and passes over every line the port held before."""
        word = secrets.token_hex(4)
        self.send(f"{PREFIX}HELLO {word}\n".encode())
        while True:
            answer = self.answer()
            if answer.startswith(f"HELLO {word} "):
                result = answer[len(f"HELLO {word} "):]
                if result != "READY":
                    raise Failure(result)
                return


def put(link, card_path, data):
    """Writes one file onto the card."""
    link.send(f"{PREFIX}PUT {card_path} {len(data)}\n".encode())
    answer = link.answer()
    if len(data) == 0:
        if answer != "DONE 0":
            raise Failure(f"{card_path}: {answer}")
        return
    if answer != "OPEN":
        raise Failure(f"{card_path}: {answer}")
    at = 0
    while at < len(data):
        chunk = data[at:at + CHUNK_BYTES]
        for _ in range(RETRIES):
            link.send(f"{PREFIX}DATA {len(chunk)} {zlib.crc32(chunk):08x}\n".encode() + chunk)
            answer = link.answer()
            if answer != "FAIL checksum":
                break
        at += len(chunk)
        wanted = f"DONE {at}" if at == len(data) else f"OK {at}"
        if answer != wanted:
            raise Failure(f"{card_path}: {answer}")


def upload(link, card_path, data):
    """Writes one file onto the card through a part file that takes its place once whole."""
    part = card_path + ".part"
    put(link, part, data)
    link.send(f"{PREFIX}MOVE {part}\t{card_path}\n".encode())
    answer = link.answer()
    if answer != "MOVED":
        raise Failure(f"{card_path}: {answer}")


def card_path(path):
    """Gets a repository file's path on the card."""
    for folder, prefix in ((RESOURCES, "/"), (GAMES, "/games/")):
        relative = os.path.relpath(path, folder).replace("\\", "/")
        if not relative.startswith("..") and os.path.basename(path) not in SKIPPED:
            return prefix + relative
    raise Failure(f"{path} lies outside firmware/src/resources/ and games/")


def card_files(named):
    """Gets each repository file with its path on the card."""
    if named:
        paths = [os.path.abspath(p) for p in named]
    else:
        paths = []
        for top in (RESOURCES, GAMES):
            for folder, _, names in os.walk(top):
                paths += [os.path.join(folder, n) for n in sorted(names) if n not in SKIPPED]
    return [(path, card_path(path)) for path in paths]


def check_config():
    """Checks the firmware config before the copy; refuses when validation is unavailable."""
    try:
        import jsonschema  # noqa: F401
        import yaml  # noqa: F401
    except ImportError as e:
        print(f"cannot validate config: install pyyaml and jsonschema ({e})", file=sys.stderr)
        return False
    result = subprocess.run(
        [sys.executable, os.path.join(os.path.dirname(__file__), "config-schema.py")],
        cwd=ROOT, text=True, capture_output=True)
    if result.stdout:
        print(result.stdout, end="")
    if result.stderr:
        print(result.stderr, end="", file=sys.stderr)
    return result.returncode == 0


def copy(port_name, files, restart):
    """Sends the files to the card service and gets how many failed, None where none went."""
    port = open_port(port_name)
    if port is None:
        print("no Teensy on USB serial")
        return None
    link = Link(port)
    failed = 0
    with port:
        try:
            link.hello()
        except Failure as e:
            print(e)
            return None
        for path, card in files:
            with open(path, "rb") as f:
                data = f.read()
            try:
                upload(link, card, data)
                print(f"{card}: {len(data)} bytes")
            except Failure as e:
                print(e)
                failed += 1
        if restart:
            link.send(f"{PREFIX}RESTART\n".encode())
            try:
                link.answer()
            except Failure as e:
                print(e)
    return failed


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("files", nargs="*", help="files under firmware/src/resources/ or games/, "
                        "by default all of them")
    parser.add_argument("--port", help="the Teensy's serial port, by default the first one found")
    parser.add_argument("--no-restart", action="store_true",
                        help="leaves the machine running with the files it read at its start")
    args = parser.parse_args()

    try:
        files = card_files(args.files)
    except Failure as e:
        print(e)
        return 1
    if not check_config():
        print("the machine config does not match its schema")
        return 1
    # the Arcade's page holds the port while it is connected
    with arcade_port.released("the card upload"):
        failed = copy(args.port, files, not args.no_restart)
    if failed is None:
        return 2
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
