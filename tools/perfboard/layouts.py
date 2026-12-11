"""Check every perfboard layout of the repository against its netlist and its drawing.

    python tools/perfboard/layouts.py               every layout under model/
    python tools/perfboard/layouts.py --self-test   a broken layout and a stale drawing have to fail

Each model/<path>/<name>.layout.py is checked by build.py and drawn into a temporary file, which
has to equal the committed drawing docs/<path>/<name>.svg. The run exits with 1 when a layout
has an error, when its drawing is missing, or when the committed drawing differs from what the
layout draws. A layout then gets fixed and drawn again with build.py.
"""
import pathlib
import shutil
import subprocess
import sys
import tempfile

ROOT = pathlib.Path(__file__).resolve().parents[2]
BUILD = ROOT / "tools" / "perfboard" / "build.py"


def drawing_of(layout):
    rel = layout.relative_to(ROOT / "model")
    return ROOT / "docs" / rel.parent / (rel.name[:-len(".layout.py")] + ".svg")


def text(path):
    return path.read_bytes().replace(b"\r\n", b"\n")


def shown(path):
    return path.relative_to(ROOT).as_posix() if path.is_relative_to(ROOT) else str(path)


def check(layout, drawing, tmp):
    """The problems of one layout, as lines; an empty list when it passes."""
    out = tmp / (layout.name + ".svg")
    run = subprocess.run([sys.executable, str(BUILD), str(layout), str(out)], cwd=ROOT,
                         capture_output=True, text=True)
    errors = [line.strip() for line in run.stdout.splitlines() if line.strip().startswith("error")]
    if run.returncode or errors:
        return errors or [f"build.py exits with {run.returncode}: {run.stderr.strip()[-300:]}"]
    if not drawing.exists():
        return [f"no drawing at {shown(drawing)}"]
    if text(out) != text(drawing):
        return [f"{shown(drawing)} differs from what the layout draws; draw it again "
                f"with build.py"]
    return []


def run_all():
    layouts = sorted((ROOT / "model").rglob("*.layout.py"))
    failed = 0
    with tempfile.TemporaryDirectory() as tmp:
        for layout in layouts:
            problems = check(layout, drawing_of(layout), pathlib.Path(tmp))
            name = layout.relative_to(ROOT).as_posix()
            if problems:
                failed += 1
                print(f"FAIL  {name}")
                for p in problems:
                    print(f"      {p}")
            else:
                print(f"ok    {name}")
    print(f"{len(layouts) - failed} of {len(layouts)} layouts build and match their drawings")
    return 1 if failed else 0


def self_test():
    """A layout with one bare run taken out has to fail, and so does a drawing with one byte
    changed, while the untouched pair passes."""
    layout = ROOT / "model" / "parts" / "ir-reflective" / "isolator-board.layout.py"
    drawing = drawing_of(layout)
    verdicts = []
    with tempfile.TemporaryDirectory() as tmp:
        tmp = pathlib.Path(tmp)
        verdicts.append(("the committed pair passes", not check(layout, drawing, tmp)))
        broken = layout.parent / "zz-self-test.layout.py"
        lines = layout.read_text(encoding="utf-8").splitlines(keepends=True)
        cut = next(i for i, line in enumerate(lines) if line.startswith("L.bare("))
        broken.write_text("".join(lines[:cut] + lines[cut + 1:]), encoding="utf-8")
        try:
            verdicts.append(("a layout missing a run fails", bool(check(broken, drawing, tmp))))
        finally:
            broken.unlink()
        stale = tmp / "stale.svg"
        shutil.copy(drawing, stale)
        data = bytearray(stale.read_bytes())
        data[-20] = ord("#") if data[-20] != ord("#") else ord("%")
        stale.write_bytes(bytes(data))
        verdicts.append(("a stale drawing fails", bool(check(layout, stale, tmp))))
    for name, ok in verdicts:
        print(f"{'ok  ' if ok else 'FAIL'}  {name}")
    return 0 if all(ok for _, ok in verdicts) else 1


if __name__ == "__main__":
    sys.exit(self_test() if "--self-test" in sys.argv[1:] else run_all())
