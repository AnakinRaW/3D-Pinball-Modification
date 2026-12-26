"""Draws the values of two IR sensors live, as the bench program firmware/bench/ir-view sends them.

The window shows one plot for each sensor with the last seconds of its value in converter steps:
the band between the lowest and the highest value of every line, the clear and ball levels with
the two thresholds once the build values stand, and the time a ball lay at the sensor. A sensor
whose ball level lies below its clear level, such as a break beam, reports the ball below its
threshold. Sensor 1 takes the drain's rule, as the machine's beam does: a single reading past its
threshold reports the ball. Every pass of the values past the threshold is marked with a green
triangle where the driver reported the ball and a red cross where it did not, and the title counts
both. The keys c, 1, 2 and n go to the Teensy: c surveys the clear track at both sensors,
1 and 2 the ball at sensor 0 or 1, n forgets the build values.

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
SENSORS = 2           # the program's sensors
NAMES = ("sensor 0, pin 15 or J-IR-GREEN", "sensor 1, pin 16 or J-IR-FREE1, drain rule")
KEYS = "c12n"         # the commands the program takes
LABEL_GAP = 0.08      # the least distance between two level labels, as a share of the y range
PASS_GAP_S = 0.03     # values past the threshold closer than this belong to one pass
EVENT_SLACK_S = 0.05  # a reported ball this close to a pass belongs to it
REOPEN_S = 0.5        # how often the link looks for the port while the Teensy restarts

# Made-up figures of --demo, in converter steps and seconds: a reflective sensor and a break beam.
DEMO_LEVELS = ((4.0, 14.0), (200.0, 18.0))   # (clear, ball) of each sensor
DEMO_NOISE = 0.6
DEMO_MARGIN = 3.0     # the release lies this many noise widths past the threshold
DEMO_READINGS = 6     # the readings in one line
DEMO_LINE_S = 0.01    # the program's LINE_MS
DEMO_EVERY_S = 3.0
DEMO_STAY_S = 0.6
DEMO_FAST_S = 0.002   # every second pass at sensor 1 crosses this fast, as a fast ball does


def find_port():
    for p in serial.tools.list_ports.comports():
        if p.vid == TEENSY_VID:
            return p.device
    return None


class Link:
    """Reads the program's lines on a thread and hands them over through a queue.

    The program restarts after every ball survey, which takes the port away for a moment, so the
    link opens it again once the Teensy is back.
    """

    def __init__(self, port):
        self.name = port
        self.port = serial.Serial(port, BAUD, timeout=0.2)
        self.lines = queue.Queue()
        threading.Thread(target=self.read, daemon=True).start()

    def read(self):
        while True:
            try:
                raw = self.port.readline()
            except serial.SerialException:
                self.lines.put("I the Teensy restarts, waiting for its port")
                self.reopen()
                continue
            if raw:
                self.lines.put(raw.decode(errors="replace").strip())

    def reopen(self):
        try:
            self.port.close()
        except serial.SerialException:
            pass
        while True:
            time.sleep(REOPEN_S)
            name = self.name if self.name in (p.device for p in
                                              serial.tools.list_ports.comports()) else find_port()
            if name is None:
                continue
            try:
                self.port = serial.Serial(name, BAUD, timeout=0.2)
            except serial.SerialException:
                continue
            self.name = name
            self.lines.put("I the Teensy is back")
            return

    def send(self, key):
        try:
            self.port.write(key.encode())
        except serial.SerialException:
            self.lines.put(f"I the key {key} did not reach the Teensy, it restarts")


class DemoLink:
    """Sends made-up lines in the program's format, so the window shows without a Teensy.

    A ball passes each sensor every few seconds. The levels and the noise are invented and say
    nothing about a real sensor.
    """

    def __init__(self):
        self.lines = queue.Queue()
        threading.Thread(target=self.run, daemon=True).start()

    def run(self):
        self.put("I demo, made-up values, no Teensy")
        sensors = []
        for i, (clear, ball) in enumerate(DEMO_LEVELS):
            threshold = (clear + ball) / 2
            back = DEMO_MARGIN * DEMO_NOISE
            release = threshold + back if ball < clear else threshold - back
            self.put(f"L {i} " + " ".join(str(round(v * HUNDREDTHS)) for v in
                                          (clear, ball, threshold, release, DEMO_NOISE)))
            sensors.append([clear, ball, threshold, release, False, 0.0])
        start = time.monotonic()
        while True:
            s = time.monotonic() - start
            ms = round(s * 1000)
            for i, sensor in enumerate(sensors):
                clear, ball, threshold, release, on, since = sensor
                # The ball stays at sensor i for DEMO_STAY_S once every DEMO_EVERY_S, the sensors
                # one after the other.
                phase = (s + i * DEMO_EVERY_S / SENSORS) % DEMO_EVERY_S
                fast = i == 1 and int(s / DEMO_EVERY_S) % 2 == 1
                stay = DEMO_FAST_S if fast else DEMO_STAY_S
                level = ball if phase > DEMO_EVERY_S - stay else clear
                values = [random.gauss(level, DEMO_NOISE) for _ in range(DEMO_READINGS)]
                if fast and DEMO_EVERY_S - DEMO_LINE_S < phase <= DEMO_EVERY_S - stay:
                    # The fast ball lies in one reading of the line.
                    values[0] = random.gauss(ball, DEMO_NOISE)
                low, high = min(values), max(values)
                inverted = ball < clear
                # Sensor 1 reports after one reading, sensor 0 after two, here two in the line.
                hits = sum(1 for v in values if (v < threshold if inverted else v > threshold))
                past = hits >= (1 if i == 1 else 2)
                middle = (low + high) / 2
                back = middle > release if inverted else middle < release
                if not on and past:
                    sensor[4], sensor[5] = True, s
                    self.put(f"E {i} {ms} D")
                elif on and back:
                    sensor[4] = False
                    self.put(f"E {i} {ms} R {round((s - since) * 1000)}")
                self.put(f"V {i} {ms} {round(low * HUNDREDTHS)} {round(high * HUNDREDTHS)} "
                         f"{int(sensor[4])}")
            time.sleep(DEMO_LINE_S)

    def put(self, line):
        self.lines.put(line)

    def send(self, key):
        self.put(f"I demo, the key {key} reaches no Teensy")


class Trace:
    """One sensor's plot: its values, its levels and the time a ball lay at it."""

    def __init__(self, ax, name):
        self.ax = ax
        self.name = name
        self.points = collections.deque()   # (s, lowest, highest, state)
        self.levels = None                  # (clear, ball, threshold, release, noise)
        self.passes = []                    # [start s, end s, reported], values past the threshold
        self.reports = []                   # the times the driver reported a ball
        self.seen = 0                       # passes with a reported ball, since the levels stood
        self.missed = 0                     # passes without one
        self.band = None
        (self.line,) = ax.plot([], [], color="tab:blue", linewidth=1.2)
        self.level_lines = []
        ax.set_ylabel("steps (lit minus dark)")
        ax.grid(True, alpha=0.3)

    def trim(self, end, seconds):
        while self.points and self.points[0][0] < end - seconds:
            self.points.popleft()
        while self.passes and self.passes[0][1] < end - seconds:
            self.close(self.passes.pop(0))
        self.reports = [t for t in self.reports if t > end - seconds - EVENT_SLACK_S]

    def clear(self):
        self.points.clear()
        self.passes = []
        self.reports = []
        self.seen = 0
        self.missed = 0

    def close(self, p):
        """Counts a pass once it leaves the window."""
        if p[2]:
            self.seen += 1
        else:
            self.missed += 1

    def add(self, s, low, high, state):
        self.points.append((s, low, high, state))
        if self.levels is None:
            return
        clear, ball, threshold = self.levels[:3]
        crossed = low < threshold if ball < clear else high > threshold
        if not crossed:
            return
        if self.passes and s - self.passes[-1][1] <= PASS_GAP_S:
            self.passes[-1][1] = s
        else:
            self.passes.append([s, s, False])
        p = self.passes[-1]
        p[2] = p[2] or any(p[0] - EVENT_SLACK_S <= t <= p[1] + EVENT_SLACK_S
                           for t in self.reports)

    def report(self, s):
        """Takes a ball the driver reported at s."""
        self.reports.append(s)
        for p in self.passes:
            if p[0] - EVENT_SLACK_S <= s <= p[1] + EVENT_SLACK_S:
                p[2] = True

    def counts(self):
        seen = self.seen + sum(1 for p in self.passes if p[2])
        return seen, self.missed + sum(1 for p in self.passes if not p[2])

    def draw(self, start, end):
        if self.band is not None:
            self.band.remove()
            self.band = None
        for artist in self.level_lines:
            artist.remove()
        self.level_lines = []
        self.ax.set_xlim(start, end)
        if not self.points:
            self.ax.set_title(f"{self.name}   no values", loc="left", fontsize=10)
            return
        s = [p[0] for p in self.points]
        low = [p[1] for p in self.points]
        high = [p[2] for p in self.points]
        self.band = self.ax.fill_between(s, low, high, color="tab:blue", alpha=0.25,
                                         linewidth=0)
        self.line.set_data(s, [(a + b) / 2 for a, b in zip(low, high)])
        # the time a ball lay at the sensor
        since = None
        for t, _, _, state in self.points:
            if state == BALL and since is None:
                since = t
            elif state != BALL and since is not None:
                self.level_lines.append(self.ax.axvspan(since, t, color="tab:orange", alpha=0.2))
                since = None
        if since is not None:
            self.level_lines.append(self.ax.axvspan(since, s[-1], color="tab:orange", alpha=0.2))
        top = max(high)
        bottom = min(low)
        if self.levels is not None:
            clear, ball = self.levels[0], self.levels[1]
            top = max(top, clear, ball)
            bottom = min(bottom, clear, ball)
        margin = max(1.0, (top - bottom) * 0.1)
        self.ax.set_ylim(bottom - margin, top + margin)
        if self.levels is not None:
            self.draw_levels(top - bottom + 2 * margin)
            # A pass is marked at its start, above the plot's values.
            mark_y = top + margin * 0.5
            for p in self.passes:
                if p[2]:
                    self.level_lines.extend(self.ax.plot([p[0]], [mark_y], marker="v",
                                                         color="tab:green", markersize=9))
                else:
                    self.level_lines.extend(self.ax.plot([p[0]], [mark_y], marker="x",
                                                         color="tab:red", markersize=9,
                                                         markeredgewidth=2))
        state = self.points[-1][3]
        word = "BALL" if state == BALL else "no thresholds" if state == FAILED else "clear"
        value = (low[-1] + high[-1]) / 2
        levels = ""
        if self.levels is not None:
            clear, ball, threshold, release, noise = self.levels
            seen, missed = self.counts()
            levels = (f"   clear {clear:.1f}  ball {ball:.1f}  threshold {threshold:.1f}  "
                      f"release {release:.1f}  noise {noise:.2f}   "
                      f"reported {seen}  missed {missed}")
        self.ax.set_title(f"{self.name}   {word}   value {value:.1f}{levels}", loc="left",
                          fontsize=10)

    def draw_levels(self, span):
        """Draws the four levels, each named at the right edge of the plot."""
        clear, ball, threshold, release, _ = self.levels
        side = "below" if ball < clear else "above"
        rows = [
            (ball, "tab:red", ":", f"ball level {ball:.1f}"),
            (threshold, "tab:red", "--", f"threshold {threshold:.1f}\n(ball {side} it)"),
            (release, "tab:green", "--", f"release {release:.1f}"),
            (clear, "tab:green", ":", f"clear level {clear:.1f}"),
        ]
        rows.sort(key=lambda row: -row[0])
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


class View:
    def __init__(self, link, seconds, title="IR sensors"):
        self.link = link
        self.seconds = seconds
        self.info = "waiting for the Teensy"
        self.t0 = None
        self.last = 0.0

        self.fig, axes = plt.subplots(SENSORS, 1, figsize=(12, 8), sharex=True)
        self.fig.subplots_adjust(left=0.07, right=0.78, bottom=0.13, top=0.95, hspace=0.25)
        self.fig.canvas.manager.set_window_title(title)
        self.traces = [Trace(ax, name) for ax, name in zip(axes, NAMES)]
        axes[-1].set_xlabel("time in s")
        self.status = self.fig.text(0.01, 0.01, "", family="monospace", fontsize=9)
        axes[-1].legend(handles=[
            Line2D([], [], color="tab:blue", linewidth=1.2, label="value"),
            Patch(color="tab:blue", alpha=0.25, label="lowest to highest value of 10 ms"),
            Patch(color="tab:orange", alpha=0.2, label="the driver reports a ball"),
        ], loc="upper left", bbox_to_anchor=(0.0, -0.2), borderaxespad=0, fontsize=8,
            ncol=3, frameon=False)
        self.fig.canvas.mpl_connect("key_press_event", self.key)

    def key(self, event):
        if event.key in KEYS:
            self.link.send(event.key)
            self.info = f"sent {event.key}, the survey takes a moment"

    def seconds_of(self, ms):
        if self.t0 is None or ms / 1000.0 < self.t0:
            # The program restarted, which starts the time anew.
            self.t0 = ms / 1000.0
            self.last = 0.0
            for trace in self.traces:
                trace.clear()
        return ms / 1000.0 - self.t0

    def trace(self, index):
        i = int(index)
        return self.traces[i] if 0 <= i < SENSORS else None

    def take(self, line):
        parts = line.split()
        if not parts:
            return
        kind = parts[0]
        try:
            if kind == "V" and len(parts) == 6:
                trace = self.trace(parts[1])
                s = self.seconds_of(int(parts[2]))
                self.last = max(self.last, s)
                if trace is not None:
                    trace.add(s, int(parts[3]) / HUNDREDTHS, int(parts[4]) / HUNDREDTHS,
                              int(parts[5]))
            elif kind == "L" and len(parts) == 7:
                trace = self.trace(parts[1])
                if trace is not None:
                    trace.levels = tuple(int(p) / HUNDREDTHS for p in parts[2:])
                    trace.clear()
            elif kind == "E" and len(parts) >= 4:
                trace = self.trace(parts[1])
                if trace is not None and parts[3] == "D" and self.t0 is not None:
                    trace.report(int(parts[2]) / 1000.0 - self.t0)
                name = NAMES[int(parts[1])].split(",")[0]
                text = "ball" if parts[3] == "D" else f"released after {parts[4]} ms"
                self.info = f"{name}: {text}"
            elif kind == "S" and len(parts) == 4:
                name = NAMES[int(parts[1])].split(",")[0]
                survey = (f"{name} value {int(parts[2]) / HUNDREDTHS:.2f}, "
                          f"noise {int(parts[3]) / HUNDREDTHS:.2f}")
                self.info = survey if parts[1] == "0" else f"{self.info}; {survey}"
            elif kind == "I":
                self.info = line[2:]
                print(self.info, flush=True)
                if "restarting" in line:
                    for trace in self.traces:
                        trace.levels = None
        except (ValueError, IndexError):
            pass

    def frame(self, _):
        while True:
            try:
                self.take(self.link.lines.get_nowait())
            except queue.Empty:
                break
        if self.t0 is not None:
            end = self.last
            start = max(0.0, end - self.seconds)
            for trace in self.traces:
                trace.trim(end, self.seconds)
                trace.draw(start, max(self.seconds, end))
            self.status.set_text(f"{self.info}      keys: c clear, 1 ball at sensor 0, "
                                 f"2 ball at sensor 1, n forget the values")
            self.fig.canvas.draw_idle()
        return []


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("--port", help="the Teensy's serial port; the first Teensy without")
    parser.add_argument("--seconds", type=float, default=10.0, help="the time the window shows")
    parser.add_argument("--demo", action="store_true",
                        help="shows made-up values, for a look at the window without a Teensy")
    args = parser.parse_args()
    if args.demo:
        view = View(DemoLink(), args.seconds, "IR sensors, demo with made-up values")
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
