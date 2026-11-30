"""Hands the Teensy's USB serial port from the Arcade to a tool and back.

While the Arcade is connected, its page holds the Teensy's only serial port, and a tool that opens
the port finds it taken. The Arcade's dev server releases the port on request, keeps it released
while the Teensy restarts, and opens it again when the tool returns it. Without a running dev server
both requests do nothing, so a tool runs the same with and without the Arcade.

    with arcade_port.released("card upload"):
        ...    # the tool's work on the port

The relay's requests are given in tools/arcade/README.md under Relay. ARCADE_URL in the environment
names a dev server at another address than http://localhost:5173.
"""

import contextlib
import json
import os
import socket
import urllib.error
import urllib.parse
import urllib.request

ARCADE_URL = os.environ.get("ARCADE_URL", "http://localhost:5173")    # npm run dev's address
# A dev server on this computer accepts a connection at once. Windows answers a closed port only
# after it tried for about 2 s, so a short limit keeps a tool without the Arcade from waiting.
PROBE_TIMEOUT_S = 0.25
ANSWER_TIMEOUT_S = 5    # longer than the relay waits for the page


def _base():
    """Gets the address of a running dev server, or None where none listens."""
    url = urllib.parse.urlsplit(ARCADE_URL)
    port = url.port or 80
    hosts = ["127.0.0.1", "::1"] if url.hostname == "localhost" else [url.hostname]
    for host in hosts:
        try:
            with socket.create_connection((host, port), PROBE_TIMEOUT_S):
                name = f"[{host}]" if ":" in host else host
                return f"{url.scheme}://{name}:{port}"
        except OSError:
            continue
    return None


def _post(path, body=""):
    base = _base()
    if base is None:
        return {}
    request = urllib.request.Request(f"{base}/teensy/{path}", data=body.encode(), method="POST",
                                     headers={"content-type": "text/plain; charset=utf-8"})
    try:
        with urllib.request.urlopen(request, timeout=ANSWER_TIMEOUT_S) as answer:
            return json.loads(answer.read())
    except (urllib.error.URLError, OSError, ValueError):
        return {}


def release(by):
    """Asks the Arcade to close the port for the tool `by` names. Gets whether it held the port."""
    return bool(_post("release", by).get("released"))


def give_back():
    """Asks the Arcade to open the port again. Gets whether it had released the port."""
    return bool(_post("return").get("returned"))


@contextlib.contextmanager
def released(by):
    """Keeps the port released for the tool `by` names while the block runs."""
    took = release(by)
    if took:
        print(f"the Arcade released the Teensy's port for {by}")
    try:
        yield took
    finally:
        if took:
            give_back()
