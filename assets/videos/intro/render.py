"""Builds and renders the intro on this computer, and picks a stopped render up where it ended.

  python assets/videos/intro/render.py                      asks for every setting
  python assets/videos/intro/render.py --quality final -y   takes the defaults for the rest

The steps it runs, each only when it is asked for or its output is missing:
  1  the machine's shapes and textures, extract.py and frame_body.py of cgi/, into cgi/blender/out/
  2  the display's frames, display.py, into display/
  3  the frames: Blender in the background builds the machine and the film, writes the balls' paths for the
     sound and the film's coils for the firmware, and renders every frame not yet on disk, into frames/ at final
     quality, else renders/<quality>/;
     running the script again resumes a stopped render
  4  at final quality: intro.rgb and preview.gif, convert.py
  5  the sound, soundtrack.py, into intro.wav, where this Python has its packages; else the step to run is
     printed
  6  the video, ffmpeg with intro.wav where both are there, into renders/intro-<quality>.mp4

Blender is found on the PATH, in the usual install folders, or given with --blender.
"""
import argparse, glob, os, shutil, subprocess, sys, time

HERE = os.path.dirname(os.path.abspath(__file__))
BLENDER_DIR = os.path.join(HERE, "blender")
CGI = os.path.join(os.path.dirname(os.path.dirname(HERE)), "cgi", "blender")

# engine, resolution percentage of film.py's 640 x 480, samples; final keeps film.py's own settings
QUALITY = {
    "fast": ("BLENDER_EEVEE", 50, 4),
    "preview": ("BLENDER_EEVEE", 100, 16),
    "final": (None, None, None),
}

# what Blender runs: the machine, the film, the balls' paths, the film's coils, then every frame not yet on disk, one
# line a frame
RENDER = r'''
import bpy, os, sys, time
args = sys.argv[sys.argv.index("--") + 1:]
cgi, film, out, engine, pct, samples, first, last = args[0], args[1], args[2], args[3], args[4], args[5], args[6], args[7]
def run(path, build):
    exec(compile(open(path, encoding="utf-8").read(), path, "exec"), {"BUILD": build, "__name__": os.path.basename(path)[:-3]})
run(os.path.join(cgi, "scene.py"), cgi)
run(os.path.join(film, "film.py"), film)
run(os.path.join(film, "paths.py"), film)
run(os.path.join(film, "coils.py"), film)
sc = bpy.context.scene
if engine != "None":
    sc.render.engine = engine
    sc.render.resolution_percentage = int(pct)
    sc.eevee.taa_render_samples = int(samples)
elif sc.render.engine == "CYCLES":
    prefs = bpy.context.preferences.addons["cycles"].preferences
    for kind in ("OPTIX", "CUDA", "HIP", "METAL", "ONEAPI"):
        try:
            prefs.compute_device_type = kind; prefs.get_devices()
            if any(d.type == kind for d in prefs.devices):
                for d in prefs.devices:
                    d.use = d.type == kind
                sc.cycles.device = "GPU"; print("GPU", kind, flush=True); break
        except Exception:
            pass
sc.render.image_settings.file_format = "PNG"
first = int(first) if first != "None" else sc.frame_start
last = int(last) if last != "None" else sc.frame_end
os.makedirs(out, exist_ok=True)
todo = [f for f in range(first, last + 1) if not os.path.exists(os.path.join(out, "f%04d.png" % f))]
print("TODO", len(todo), flush=True)
for k, f in enumerate(todo):
    t0 = time.time()
    sc.frame_set(f)
    sc.render.filepath = os.path.join(out, "f%04d.png" % f)
    bpy.ops.render.render(write_still=True)
    print("FRAME %d %d %d %.1f" % (f, k + 1, len(todo), time.time() - t0), flush=True)
'''


def find_blender(given):
    """Blender's executable: the one given, one on the PATH, or the newest in the usual install folders; asks
    until it gets a file that exists."""
    candidates = [given] if given else []
    candidates.append(shutil.which("blender"))
    patterns = {"win32": [r"C:\Program Files\Blender Foundation\Blender*\blender.exe",
                          r"C:\Program Files (x86)\Steam\steamapps\common\Blender\blender.exe",
                          os.path.expandvars(r"%LOCALAPPDATA%\Programs\Blender Foundation\Blender*\blender.exe")],
                "darwin": ["/Applications/Blender*.app/Contents/MacOS/Blender"]}.get(sys.platform, ["/opt/blender*/blender",
                                                                                                    "/usr/bin/blender"])
    for pattern in patterns:
        candidates += sorted(glob.glob(pattern), reverse=True)
    for c in candidates:
        if c and os.path.isfile(c):
            return c
    while True:
        path = input("Blender was not found. Path to blender.exe: ").strip().strip('"')
        if os.path.isfile(path):
            return path
        print("No file at", path)


def ask(prompt, default, yes):
    if yes:
        return default
    answer = input(f"{prompt} [{default}]: ").strip()
    return answer or default


def run(cmd, **kw):
    print(">", " ".join(f'"{c}"' if " " in c else c for c in cmd), flush=True)
    for part in cmd[:3]:
        if part.endswith((".py", ".exe")) and not os.path.isfile(part):
            sys.exit(f"missing: {part}")
    subprocess.run(cmd, check=True, **kw)


def has_sound_packages():
    test = "import numpy, scipy, pedalboard"
    return subprocess.run([sys.executable, "-c", test], capture_output=True).returncode == 0


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--quality", choices=QUALITY)
    ap.add_argument("--first", type=int)
    ap.add_argument("--last", type=int)
    ap.add_argument("--build", choices=("auto", "yes", "no"), help="rebuild the inputs first; auto builds what is missing")
    ap.add_argument("--blender")
    ap.add_argument("-y", "--yes", action="store_true", help="take the default for every setting not given")
    a = ap.parse_args()

    blender = find_blender(a.blender)
    print("Blender:", blender)
    quality = a.quality or ask("Quality (" + ", ".join(QUALITY) + ")", "final", a.yes)
    if quality not in QUALITY:
        sys.exit(f"unknown quality {quality}")
    build = a.build or ask("Rebuild the inputs first (auto, yes, no)", "auto", a.yes)

    # 1 and 2: the inputs
    if build == "yes" or (build == "auto" and not os.path.isdir(os.path.join(CGI, "out"))):
        out = os.path.join(CGI, "out")
        run([sys.executable, os.path.join(CGI, "extract.py"), out])
        run([sys.executable, os.path.join(CGI, "frame_body.py"), out])
    display = os.path.join(HERE, "display")
    if build == "yes" or (build == "auto" and not os.path.isdir(display)):
        run([sys.executable, os.path.join(BLENDER_DIR, "display.py"), display])

    # 3: the frames
    first = a.first if a.first is not None else (None if a.yes else ask("First frame (empty for the film's first)", "", False) or None)
    last = a.last if a.last is not None else (None if a.yes else ask("Last frame (empty for the film's last)", "", False) or None)
    frames = os.path.join(HERE, "frames") if quality == "final" else os.path.join(HERE, "renders", quality)
    engine, pct, samples = QUALITY[quality]
    print(f"Rendering at {quality} into {frames}; frames already there are skipped.")
    script = os.path.join(HERE, "renders", "_render.py")
    os.makedirs(os.path.dirname(script), exist_ok=True)
    open(script, "w").write(RENDER)
    t0 = time.time()
    proc = subprocess.Popen([blender, "-b", "--factory-startup", "--python", script, "--", CGI, BLENDER_DIR, frames,
                             str(engine), str(pct), str(samples), str(first), str(last)], stdout=subprocess.PIPE, text=True)
    try:
        for line in proc.stdout:
            if line.startswith("FRAME"):
                _, f, k, n, s = line.split()
                left = (time.time() - t0) / int(k) * (int(n) - int(k))
                print(f"\rframe {f}  {k}/{n}  {float(s):.1f} s  about {left / 60:.0f} min left   ", end="", flush=True)
            elif line.startswith(("TODO", "GPU")):
                print(line.strip())
        proc.wait()
    except KeyboardInterrupt:
        proc.terminate()
        sys.exit("\nstopped; run the script again to go on where it ended")
    print()
    if proc.returncode:
        sys.exit(f"Blender ended with {proc.returncode}")

    # 4: the screen's video
    if quality == "final":
        run([sys.executable, os.path.join(BLENDER_DIR, "convert.py"), frames, HERE])

    # 5: the sound, mixed again with every render
    wav = os.path.join(HERE, "intro.wav")
    paths = os.path.join(BLENDER_DIR, "out", "ball-paths.json")
    if has_sound_packages():
        run([sys.executable, os.path.join(BLENDER_DIR, "soundtrack.py"), paths, wav])
    else:
        print("This Python lacks numpy, scipy or pedalboard; mix the sound where it has them:")
        print(f"  python {os.path.join(BLENDER_DIR, 'soundtrack.py')} {paths} {wav}")

    # 6: the video to look at
    ffmpeg = shutil.which("ffmpeg")
    if ffmpeg:
        video = os.path.join(HERE, "renders", f"intro-{quality}.mp4")
        cmd = [ffmpeg, "-y", "-loglevel", "error", "-framerate", "25", "-i", os.path.join(frames, "f%04d.png")]
        if os.path.exists(wav):
            cmd += ["-i", wav, "-c:a", "aac", "-b:a", "192k", "-shortest"]
        run(cmd + ["-c:v", "libx264", "-pix_fmt", "yuv420p", "-crf", "16", video])
        print("Video:", video)
    else:
        print("ffmpeg is not on the PATH; the frames are in", frames)


if __name__ == "__main__":
    main()
