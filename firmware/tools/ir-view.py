"""Draws the values of one IR sensor live, as the bench program firmware/bench/ir-view sends them.

The window shows the last seconds of the sensor's value in converter steps: the band between the
lowest and the highest value of every line, the clear and ball levels with the two thresholds once
the build values stand, and the time a ball lay on the sensor. The keys c, b and n go to the
Teensy: c surveys the clear track, b the ball on the sensor, n forgets the build values.

    python firmware/tools/ir-view.py [--port COM3] [--seconds 10] [--demo]
"""

import argparse
import collections
import queue
import random
import sys
import threading
import time

import matplotlib.pyplot as plt
import serial
import serial.tools.list_ports
from matplotlib.animation import FuncAnimation
from matplotlib.lines import Line2D
from matplotlib.patches import Patch

TEENSY_VID = 0x16C0   # PJRC's USB vendor id
BAUD = 115200         # ignored by USB serial, needed by pyserial
HUNDREDTHS = 100.0    # the program sends values in hundredths of a step
FRAME_MS = 50         # how often the window redraws
BALL = 1
FAILED = 2
KEYS = "cbn"          # the commands the program takes
LABEL_GAP = 0.08      # the least distance between two level labels, as a share of the y range

# Made-up figures of --demo, in converter steps and seconds.
DEMO_CLEAR = 4.0
DEMO_BALL = 14.0
DEMO_NOISE = 0.6
DEMO_MARGIN = 3.0     # the release lies this many noise widths under the threshold
DEMO_READINGS = 6     # the readings in one line
DEMO_LINE_S = 0.01    # the program's LINE_MS
DEMO_EVERY_S = 3.0
DEMO_STAY_S = 0.6


def find_port():
    for p in serial.tools.list_ports.comports():
        if p.vid == TEENSY_VID:
            return p.device
    return None


class Link:
    """Reads the program's lines on a thread and hands them over through a queue."""

    def __init__(self, port):
        self.port = serial.Serial(port, BAUD, timeout=0.2)
        self.lines = queue.Queue()
        threading.Thread(target=self.read, daemon=True).start()

    def read(self):
        while True:
            try:
                raw = self.port.readline()
            except serial.SerialException:
                self.lines.put("I the Teensy went away")
                return
            if raw:
                self.lines.put(raw.decode(errors="replace").strip())

    def send(self, key):
        self.port.write(key.encode())


class DemoLink:
    """Sends made-up lines in the program's format, so the window shows without a Teensy.

    A ball rolls over the sensor every few seconds. The levels and the noise are invented and
    say nothing about a real sensor.
    """

    def __init__(self):
        self.lines = queue.Queue()
        threading.Thread(target=self.run, daemon=True).start()

    def run(self):
        clear, ball, noise = DEMO_CLEAR, DEMO_BALL, DEMO_NOISE
        threshold = (clear + ball) / 2
        release = threshold - DEMO_MARGIN * noise
        self.put("I demo, made-up values, no Teensy")
        self.put("L " + " ".join(str(round(v * HUNDREDTHS))
                                 for v in (clear, ball, threshold, release, noise)))
        start = time.monotonic()
        on = False
        since = 0.0
        while True:
            s = time.monotonic() - start
            # The ball lies on the sensor for DEMO_STAY_S once every DEMO_EVERY_S.
            lying = (s % DEMO_EVERY_S) > DEMO_EVERY_S - DEMO_STAY_S
            level = ball if lying else clear
            values = [random.gauss(level, noise) for _ in range(DEMO_READINGS)]
            low, high = min(values), max(values)
            middle = (low + high) / 2
            ms = round(s * 1000)
            if not on and middle > threshold:
                on, since = True, s
                self.put(f"E {ms} D")
            elif on and middle < release:
                on = False
                self.put(f"E {ms} R {round((s - since) * 1000)}")
            self.put(f"V {ms} {round(low * HUNDREDTHS)} {round(high * HUNDREDTHS)} {int(on)}")
            time.sleep(DEMO_LINE_S)

    def put(self, line):
        self.lines.put(line)

    def send(self, key):
        self.put(f"I demo, the key {key} reaches no Teensy")


class View:
    def __init__(self, link, seconds, title="IR sensor"):
        self.link = link
        self.seconds = seconds
        self.points = collections.deque()   # (s, lowest, highest, state)
        self.levels = None                  # (clear, ball, threshold, release, noise)
        self.events = collections.deque()   # (s, text)
        self.info = "waiting for the Teensy"
        self.t0 = None

        self.fig, self.ax = plt.subplots(figsize=(12, 5.5))
        self.fig.subplots_adjust(left=0.07, right=0.74, bottom=0.2, top=0.9)
        self.fig.canvas.manager.set_window_title(title)
        self.band = None
        (self.line,) = self.ax.plot([], [], color="tab:blue", linewidth=1.2)
        self.level_lines = []
        self.status = self.fig.text(0.01, 0.01, "", family="monospace", fontsize=9)
        self.ax.set_xlabel("time in s")
        self.ax.set_ylabel("value in converter steps (lit minus dark)")
        self.ax.grid(True, alpha=0.3)
        self.ax.legend(handles=[
            Line2D([], [], color="tab:blue", linewidth=1.2, label="value"),
            Patch(color="tab:blue", alpha=0.25, label="lowest to highest value of 10 ms"),
            Patch(color="tab:orange", alpha=0.2, label="the driver reports a ball"),
        ], loc="upper left", bbox_to_anchor=(0.0, -0.11), borderaxespad=0, fontsize=8,
            ncol=3, frameon=False)
        self.fig.canvas.mpl_connect("key_press_event", self.key)

    def key(self, event):
        if event.key in KEYS:
            self.link.send(event.key)
            self.info = f"sent {event.key}, the survey takes a moment"

    def take(self, line):
        parts = line.split()
        if not parts:
            return
        kind = parts[0]
        try:
            if kind == "V" and len(parts) == 5:
                ms = int(parts[1])
                if self.t0 is None or ms / 1000.0 < self.t0:
                    self.t0 = ms / 1000.0
                    self.points.clear()
                    self.events.clear()
                s = ms / 1000.0 - self.t0
                self.points.append((s, int(parts[2]) / HUNDREDTHS, int(parts[3]) / HUNDREDTHS,
                                    int(parts[4])))
            elif kind == "L" and len(parts) == 6:
                self.levels = tuple(int(p) / HUNDREDTHS for p in parts[1:])
            elif kind == "E" and len(parts) >= 3 and self.t0 is not None:
                s = int(parts[1]) / 1000.0 - self.t0
                text = "ball" if parts[2] == "D" else f"released after {parts[3]} ms"
                self.events.append((s, text))
                self.info = text
            elif kind == "S" and len(parts) == 3:
                self.info = (f"survey: value {int(parts[1]) / HUNDREDTHS:.2f}, "
                             f"noise {int(parts[2]) / HUNDREDTHS:.2f} steps")
            elif kind == "I":
                self.info = line[2:]
                if "restarting" in line:
                    self.levels = None
        except (ValueError, IndexError):
            pass

    def frame(self, _):
        while True:
            try:
                self.take(self.link.lines.get_nowait())
            except queue.Empty:
                break
        if self.points:
            end = self.points[-1][0]
            while self.points and self.points[0][0] < end - self.seconds:
                self.points.popleft()
            while self.events and self.events[0][0] < end - self.seconds:
                self.events.popleft()
            self.draw(end)
        return []

    def draw(self, end):
        s = [p[0] for p in self.points]
        low = [p[1] for p in self.points]
        high = [p[2] for p in self.points]
        if self.band is not None:
            self.band.remove()
        self.band = self.ax.fill_between(s, low, high, color="tab:blue", alpha=0.25, linewidth=0)
        self.line.set_data(s, [(a + b) / 2 for a, b in zip(low, high)])
        for artist in self.level_lines:
            artist.remove()
        self.level_lines = []
        # the time a ball lay on the sensor
        start = None
        for t, _, _, state in self.points:
            if state == BALL and start is None:
                start = t
            elif state != BALL and start is not None:
                self.level_lines.append(self.ax.axvspan(start, t, color="tab:orange", alpha=0.2))
                start = None
        if start is not None:
            self.level_lines.append(self.ax.axvspan(start, end, color="tab:orange", alpha=0.2))
        top = max(high)
        bottom = min(low)
        if self.levels is not None:
            clear, ball, threshold, release, _ = self.levels
            top = max(top, ball)
            bottom = min(bottom, clear)
        margin = max(1.0, (top - bottom) * 0.1)
        self.ax.set_xlim(max(0.0, end - self.seconds), max(self.seconds, end))
        self.ax.set_ylim(bottom - margin, top + margin)
        if self.levels is not None:
            self.draw_levels(top - bottom + 2 * margin)
        state = self.points[-1][3]
        name = "BALL" if state == BALL else "no thresholds" if state == FAILED else "clear"
        value = (low[-1] + high[-1]) / 2
        levels = ""
        if self.levels is not None:
            clear, ball, threshold, release, noise = self.levels
            levels = (f"   clear {clear:.1f}  ball {ball:.1f}  threshold {threshold:.1f}  "
                      f"release {release:.1f}  noise {noise:.2f}")
        self.ax.set_title(f"{name}   value {value:.1f} steps{levels}", loc="left", fontsize=10)
        self.status.set_text(f"{self.info}      keys: c clear, b ball, n forget the values")
        self.fig.canvas.draw_idle()

    def draw_levels(self, span):
        """Draws the four levels, each named at the right edge of the plot."""
        clear, ball, threshold, release, _ = self.levels
        rows = [
            (ball, "tab:red", ":", f"ball level {ball:.1f}\n(survey b, ball on the sensor)"),
            (threshold, "tab:red", "--",
             f"threshold {threshold:.1f}\n(above it the driver reports the ball)"),
            (release, "tab:green", "--",
             f"release {release:.1f}\n(below it the ball has left)"),
            (clear, "tab:green", ":", f"clear level {clear:.1f}\n(survey c, track clear)"),
        ]
        gap = span * LABEL_GAP
        placed = None
        for y, color, style, text in rows:
            self.level_lines.append(self.ax.axhline(y, color=color, linestyle=style,
                                                    linewidth=1))
            # A label keeps its distance to the one above it, so close levels stay readable.
            at = y if placed is None else min(y, placed - gap)
            placed = at
            self.level_lines.append(self.ax.text(1.01, at, text, color=color, fontsize=8,
                                                 va="center",
                                                 transform=self.ax.get_yaxis_transform()))


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("--port", help="the Teensy's serial port; the first Teensy without")
    parser.add_argument("--seconds", type=float, default=10.0, help="the time the window shows")
    parser.add_argument("--demo", action="store_true",
                        help="shows made-up values, for a look at the window without a Teensy")
    args = parser.parse_args()
    if args.demo:
        view = View(DemoLink(), args.seconds, "IR sensor, demo with made-up values")
    else:
        port = args.port or find_port()
        if port is None:
            print("no Teensy found on USB, --demo shows the window with made-up values",
                  file=sys.stderr)
            return 2
        view = View(Link(port), args.seconds)
    animation = FuncAnimation(view.fig, view.frame, interval=FRAME_MS, cache_frame_data=False)
    plt.show()
    del animation
    return 0


if __name__ == "__main__":
    sys.exit(main())
