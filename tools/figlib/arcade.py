"""The figures the Arcade reads from the models, in tools/arcade/config/figures.json."""
from __future__ import annotations

import importlib.util

from .repo import ROOT, rel
from .report import listing, status

SCRIPT = ROOT / "tools" / "arcade" / "scripts" / "figures.py"


def _script():
    """The Arcade's script, which names the figures and the units the app reads them in."""
    spec = importlib.util.spec_from_file_location("arcade_figures", SCRIPT)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def run_arcade(write: bool) -> int:
    """Writes figures.json from the models with write, and otherwise fails where it differs."""
    script = _script()
    text = script.render()
    out = script.OUT
    same = out.is_file() and out.read_text(encoding="utf-8") == text
    if write:
        if not same:
            out.write_text(text, encoding="utf-8", newline="\n")
        print(f"{rel(out)} " + ("already agreed." if same else "written from the models."))
        return 0
    print("Checking the Arcade's figures")
    status(same, "the Arcade's figures",
           f"{rel(out)} {'holds' if same else 'differs from'} what the models compute")
    if not same:
        listing("To fix", [f"{rel(out)}: run figcheck --write, which writes it from the models"])
        return 1
    return 0
