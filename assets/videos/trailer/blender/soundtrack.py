"""Mixes the trailer's sound track, one WAV in mono at 44.1 kHz, from the moments trailer.py writes.

  python soundtrack.py <sound.json> <out.wav>     (in WSL, with ~/.venvs/audio)

sound.json comes from trailer.py's build in Blender, as blender/out/sound.json. The sources lie in assets/sounds,
which the intro shares, and the intro's soundtrack.py lends its tools and the logo's sound, which the trailer's
logo plays as the intro's does.

The track:
  power-up   the dark machine from outside in the room's quiet air: the plug goes in and a contactor clunks;
             with the flight over the playfield the EDM version fades in from its beginning, then the flippers
             flick and the coils pull one by one
  game       the EDM version's drop on the game's first downbeat, then the track as it runs, on the lights'
             beat and across the cuts; every effect at the frame the picture shows it, the rolls by each ball's
             speed and its distance to the camera; the score chimes the higher, the more a step scores
  multiball  the announcer at the scoop's eject
  game over  the track plays on, muffled under GAME OVER and opening up as a riser climbs to the display's
             flash, where it ends on the hit
  logo       the intro's logo sound, from its tape running up in the black
"""
import importlib.util, json, os, subprocess, sys
import numpy as np
from pedalboard import Pedalboard, Compressor, Limiter

HERE = os.path.dirname(os.path.abspath(__file__))
ASSETS = os.path.dirname(os.path.dirname(os.path.dirname(HERE)))
INTRO = os.path.join(ASSETS, "videos", "intro", "blender")
spec = importlib.util.spec_from_file_location("intro_soundtrack", os.path.join(INTRO, "soundtrack.py"))
base = importlib.util.module_from_spec(spec); spec.loader.exec_module(base)
import roll as rolling                                   # the intro's, on the path the intro's soundtrack set

SR, SOUNDS, db, place, filt = base.SR, base.SOUNDS, base.db, base.place, base.filt
RNG = np.random.default_rng(11)
SERVO_TAKES = ((0.0, 0.64), (1.04, 1.51), (1.91, 2.21))   # s into servo-recording.wav: the three moves of the store's servo
COIL_PULLS = (1.699, 3.053, 3.764, 4.308)  # s into coil-recording.wav where a bumper's coil pulls in, each a take
COIL_TAKE = 0.16        # s of a take: the pull, the drop 50 ms later and its ring
RIDES = ("launch", "tunnel")   # the shots that ride as the ball, where a knock against the wood is heard
BELL_HIT = 2.52       # s into bell-recording.wav where the ball strikes the kit's bell
EDM = "zirkusmarsch-edm.wav"
EDM_BEAT = 0.4776       # s, the EDM version's beat, measured from its kicks: 125.6 a minute
EDM_DROP = 7.64         # s into the EDM version where its groove starts after the intro
DUCK_BALLS = 0.25       # s the bed gives way after the balls knock together
FADE_IN = 3.0           # s the track fades in over from its start, before the power-up's coils pull


def freesound(name):
    """A Freesound source, an MP3 in assets/sounds/freesound, decoded."""
    path = os.path.join(SOUNDS, "freesound", name + ".mp3")
    raw = subprocess.run(["ffmpeg", "-v", "error", "-i", path, "-f", "f32le", "-ac", "1", "-ar", str(SR), "-"],
                         capture_output=True, check=True).stdout
    x = np.frombuffer(raw, np.float32).astype(np.float64)
    return x / np.abs(x).max()

def cut(x, a, b, fade=0.01):
    y = x[int(a * SR):int(b * SR)].copy()
    n = int(fade * SR); y[:n] *= np.linspace(0, 1, n); y[-n:] *= np.linspace(1, 0, n)
    return y / np.abs(y).max()


def tick():
    """A rollover's wire switch: a bright click with a short metallic ring."""
    t = np.arange(int(0.06 * SR)) / SR
    y = filt(RNG.standard_normal(len(t)), "band", 3800.0, 3.0) * np.exp(-t / 0.004)
    y += np.sin(2 * np.pi * 2900 * t) * np.exp(-t / 0.012) * 0.3
    return y / np.abs(y).max()


def ratchet(frames, fps):
    """The spinner's flap running down: a click at each half turn, three turns slowing over frames."""
    span = frames / fps
    track = np.zeros(int((span + 0.1) * SR))
    for k in range(1, 7):
        u = 1 - np.sqrt(1 - k / 6.0)                         # the flap's angle rises as 1 - (1 - u)^2
        place(track, tick() * (1 - 0.1 * k), int(u * span * SR), 0.5)
    return track


def crash(clack):
    """The ball slamming into a wooden wall, heard from inside the ball: a heavy low thump, the steel's hard
    crack and a short splintering crunch of the wood."""
    t = np.arange(int(0.45 * SR)) / SR
    thump = np.sin(2 * np.pi * np.cumsum(55 + 90 * np.exp(-t / 0.02)) / SR) * np.exp(-t / 0.12)
    crack = np.zeros(len(t)); place(crack, filt(clack, "low", 4000.0), 0, 1.0)
    crunch = filt(RNG.standard_normal(len(t)), "band", 1100.0, 0.8) * np.exp(-t / 0.035)
    y = np.tanh(1.8 * (thump * 1.0 + crack * 0.7 + crunch * 0.5))
    return y / np.abs(y).max()


def chime(points):
    """The score's chime, higher and fuller the more a step scores."""
    if points >= 20000:
        notes, g = (830.61, 1046.5, 1244.5, 1661.2), -10
    elif points >= 5000:
        notes, g = (1046.5, 1244.5), -14
    elif points >= 500:
        notes, g = (830.61,), -17
    else:
        return None, None
    y = np.zeros(int((0.09 * len(notes) + 1.8) * SR))
    for k, hz in enumerate(notes):
        place(y, base.glock(hz), int(0.09 * k * SR), 1.0)
    return y / np.abs(y).max(), g


def march(d, n):
    """The EDM version of the march, whole: its intro under the power-up, its drop on the game's first downbeat,
    stretched a little onto the lights' beat, stopping like a tape at the last drain."""
    m = base.load(os.path.join(SOUNDS, EDM))
    beat = d["beat"] / d["fps"]                              # the lights' beat: 12 frames
    k = beat / EDM_BEAT
    m = np.interp(np.arange(int(len(m) * k)) / k, np.arange(len(m)), m)
    start = base.sample(d["game"])
    lead = int(EDM_DROP * k * SR) - start                    # the track's sample at the film's first one
    x = np.zeros(n)
    place(x, m[max(0, lead):], max(0, -lead), 1.0)
    # the track starts from its beginning as the flight over the playfield does, and fades in; it plays on under
    # GAME OVER and ends on the display's flash, opening up from behind a low-pass as it climbs to the hit
    t = np.arange(n) / SR
    hit = base.sample(d["hit"])
    a = max(0, -lead); fi = int(FADE_IN * SR)
    x[a:a + fi] *= np.linspace(0, 1, fi) ** 2
    x[hit:] = 0.0
    tail = int(0.03 * SR); x[hit - tail:hit] *= np.linspace(1, 0, tail)
    over = base.sample(d["over"])
    rise = np.clip((t - over / SR) / max(1e-3, (hit - over) / SR), 0, 1)
    x = base.swept(x, "low", np.where(t > over / SR, 1200 * (16000 / 1200) ** (rise ** 2), 16000.0))
    return base.rms_scale(x, -20.0, slice(start, over))


def rolls(d, n):
    """Each ball's roll by its speed, as loud as it is near the camera, silent where it does not show."""
    rec = rolling.load(os.path.join(SOUNDS, "roll-recording.wav"))
    runs = rolling.pool(rec)
    ref = np.median([np.sqrt((rec[a:b] ** 2).mean()) for a, b in runs])
    cuts = set(d["cuts"])
    out = np.zeros(n)
    for i, rows in enumerate(d["balls"]):
        p = np.array([r[:3] for r in rows])
        v = np.r_[0.0, np.linalg.norm(np.diff(p, axis=0), axis=1)]
        for f in cuts:
            if 1 <= f <= len(v):
                v[f - 1] = 0.0
        v[:d["game"] - 1] = 0.0
        v = np.convolve(v, np.ones(5) / 5, mode="same")
        r = rolling.roll(rec, v, d["fps"], seed=7 + i, normalize=False)
        r = np.r_[r, np.zeros(max(0, n - len(r)))][:n]
        near = np.array([row[3] / (1 + row[4] / 25.0) for row in rows])
        out += r * np.interp(np.arange(n) / SR * d["fps"], np.arange(len(near)), near)
    return out * db(-24.0) / ref


def effects(d, n):
    """Every effect at its frame."""
    fx, fps = np.zeros(n), d["fps"]
    S = lambda f: base.sample(f)
    flipper = base.load(os.path.join(SOUNDS, "flipper-recording.wav"))
    ups = [base.take(flipper, t, 0.13) for t in base.FLIP_UP]
    downs = [base.take(flipper, t, 0.13) for t in base.FLIP_DOWN]
    clack = base.take(base.load(os.path.join(SOUNDS, "clack-recording.wav")), base.BALLS, 0.35)
    sfx = lambda name: base.load(os.path.join(SOUNDS, "sfx", f"sfx-{name}-11.wav"))
    kickout = base.first_hit(sfx("kickout"), 0.3)
    knocker = freesound("kick-bassmosphere-384701")
    # a bumper's small coil pulling in and dropping out, recorded on the kit, the takes in turn
    rec = base.load(os.path.join(SOUNDS, "coil-recording.wav"))
    coils = [base.take(rec, t, COIL_TAKE) for t in COIL_PULLS]
    coil = lambda k: coils[k % len(coils)]
    drain = cut(freesound("drain-bassmosphere-384702"), 2.9, 3.49)
    swish = freesound("whoosh-qvantor-877976")
    spin = freesound("spinner-ironcross32-582896")
    neon = freesound("neon-kyles-637729")
    e = d["fx"]
    for k, (f, side) in enumerate(e["flip-up"]):
        place(fx, ups[k % 2], S(f), db(-7))
    for k, (f, side) in enumerate(e["flip-down"]):
        place(fx, downs[k % 2], S(f), db(-11))
    # a bumper's coil pulls as the kit's does; in the game the glockenspiel's A-flat rings over it, as at the
    # intro's bumper 3, up front of the denser EDM track
    for k, (f, _) in enumerate(sorted(e["bumper"])):
        place(fx, coil(k), S(f), db(-2))
        if f >= d["game"]:
            place(fx, base.glock(base.HZ["Ab5"]), S(f), db(-9))
    for f, _ in e["sling"]:
        place(fx, filt(clack[:int(0.12 * SR)], "low", 2500.0), S(f), db(-10))
    for f, _ in e["sea-lion"]:
        place(fx, filt(clack, "low", 1800.0), S(f), db(-5))
    # a bell rings as the kit's bell does when the ball hits it
    bell = base.take(base.load(os.path.join(SOUNDS, "bell-recording.wav")), BELL_HIT, 2.5)
    for f, _ in e.get("bell", []):
        place(fx, bell, S(f), db(-4))
    # riding as the ball, a knock against the wood is a crash right at the ear
    rides = [(a, z) for name, a, z in d["shots"] if name in RIDES]
    hit = crash(clack)
    for f, _ in e.get("wood", []):
        if any(a <= f <= z for a, z in rides):
            place(fx, hit, S(f), db(-1))
    for f, _ in e["target"]:
        place(fx, filt(clack, "low", 3000.0), S(f), db(-6))
    for f, _ in e["plunger"]:
        place(fx, filt(ups[0], "low", 1500.0), S(f), db(-5))
    for f, _ in e["scoop-in"]:
        place(fx, base.knock(), S(f), db(-9))
    for f, what in e["scoop-kick"]:
        place(fx, knocker, S(f), db(-12 if what == "power" else -3))
        place(fx, kickout, S(f), db(-12))
    for f, _ in e["drain"]:
        place(fx, drain, S(f) - int(0.05 * SR), db(-4))
    for f, _ in e["balls"]:
        place(fx, clack, S(f), db(-2))
    for f, _ in e["rollover"]:
        place(fx, tick(), S(f), db(-14))
    for f, _ in e["spinner"]:
        place(fx, spin, S(f) - int(0.05 * SR), db(-9))
        place(fx, ratchet(30, fps), S(f), db(-12))
    # the store's servo as recorded on the kit: the move out, then the move back
    servo = base.load(os.path.join(SOUNDS, "servo-recording.wav"))
    for k, (f, _) in enumerate(e["seesaw"]):
        a, z = SERVO_TAKES[k % len(SERVO_TAKES)]
        place(fx, servo[int(a * SR):int(z * SR)], S(f), db(-3))
    for f, _ in e["callout"]:
        place(fx, swish, S(f) - int(0.08 * SR), db(-14))
        buzz = cut(neon, 1.0, 1.6, 0.05)
        place(fx, buzz, S(f), db(-26))
    # the multiball's 10000 points stay silent: its start belongs to the servo and the announcer
    quiet = {f for f, m in d["calls"] if m == "MULTIBALL"}
    for f, pts in d["score"]:
        if f in quiet:
            continue
        y, g = chime(pts)
        if y is not None:
            place(fx, y, S(f), db(g))
    # the light show: a heavy kick and the fullest chime, rising
    if d.get("show"):
        place(fx, base.kick(1.6), S(d["show"]), db(-3))
        y, g = chime(25000)
        place(fx, y, S(d["show"]), db(g + 3))
    voice = base.load(os.path.join(SOUNDS, "multiball-am_michael.wav"))
    place(fx, base.rms_scale(voice, -20.0), S(eject(d)), 1.0)
    return fx, ups[0]


def eject(d):
    """The frame the scoop throws the locked ball out, where the multiball starts."""
    return min((f for f, what in d["fx"]["scoop-kick"] if what != "power"), default=d["mb"][0])


def power_up(d, n):
    """The room's air from the first frame, under the music until its drop, and the plug going in while the
    machine stands dark: a contactor closes with a heavy clunk."""
    track = np.zeros(n)
    end = base.sample(d["game"])
    place(track, room(end), 0, 1.0)
    place(track, cut(freesound("contactor-tt_runscript-807384"), 2.40, 2.90, 0.004), base.sample(d["relay"]), db(-4))
    return track


def room(n):
    """A quiet room's air: a low rumble, a soft hiss above it, swelling in from silence and fading out by n."""
    rumble = filt(np.cumsum(RNG.standard_normal(n)) * 0.02, "low", 180.0)
    rumble = filt(rumble, "high", 25.0)
    air = filt(RNG.standard_normal(n), "band", 3000.0, 0.5) * 0.04
    y = base.rms_scale(rumble, -46.0) + base.rms_scale(air, -58.0)
    env = np.interp(np.arange(n), [0, int(2.5 * SR), n - int(2.0 * SR), n], [0, 1, 1, 0])
    return y * env


def finale(d, n, flip):
    """The display under GAME OVER, the riser to its flash, the hit, and the intro's logo sound."""
    track = np.zeros(n)
    neon = freesound("neon-kyles-637729")
    f0, f1 = d["drain"], d["hit"]
    hum = cut(neon, 2.0, 2.0 + (f1 - f0) / d["fps"], 0.2)
    place(track, base.rms_scale(hum, -32.0), base.sample(f0), 1.0)
    riser = base.load(os.path.join(SOUNDS, "sfx", "sfx-riser-11.wav"))
    span = base.sample(f1) - base.sample(f1 - 40)
    r = riser[:span] * np.linspace(0, 1, min(span, len(riser))) ** 2
    place(track, base.rms_scale(r, -26.0), base.sample(f1 - 40), 1.0)
    place(track, base.whoosh(0.4), base.sample(f1) - int(0.35 * SR), db(-16))
    place(track, base.kick(1.6), base.sample(f1), db(-2))
    # the logo plays as the intro's: its sound from the tape running up in the black, which starts SPIN before
    # the logo's first frame
    paths = json.load(open(os.path.join(INTRO, "out", "ball-paths.json")))
    logo = base.logo_sound(flip, base.swing_speed(paths), os.path.join(SOUNDS, base.MARCH))
    lead = int(base.SPIN * SR)
    part = logo[base.sample(base.LOGO) - lead:]
    place(track, part, base.sample(d["logo"]) - lead, 1.0)
    return track


def main():
    src, out = sys.argv[1:3]
    d = json.load(open(src))
    n = int(d["last"] * SR / d["fps"])
    music = march(d, n)
    fx, flip = effects(d, n)
    fx += power_up(d, n)
    roll = rolls(d, n)
    # the bed gives way as the balls knock together, so the hit rings clear
    t = np.arange(n) / SR
    duck = np.ones(n)
    for f, _ in d["fx"]["balls"]:
        dt = t - (f - 1) / d["fps"]
        duck *= 1 - 0.7 * np.exp(-np.abs(dt) / np.where(dt >= 0, DUCK_BALLS, 0.004))
    process = lambda board, x: board(x[np.newaxis, :].astype(np.float32), SR)[0].astype(np.float64)
    bed = process(Pedalboard([Compressor(threshold_db=-16, ratio=2.5, attack_ms=5, release_ms=120)]), (music + roll) * duck)
    mix = process(Pedalboard([Limiter(threshold_db=-1.0)]), bed + fx + finale(d, n, flip))
    mix = mix / max(1e-9, np.abs(mix).max()) * db(-1)
    fade = int(0.6 * SR); mix[-fade:] *= np.linspace(1, 0, fade) ** 2
    from scipy.io import wavfile
    wavfile.write(out, SR, (mix * 32767).astype(np.int16))
    print(out, "%.2f s" % (len(mix) / SR))


if __name__ == "__main__":
    main()
