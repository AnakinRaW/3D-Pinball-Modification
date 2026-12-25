# Tools

| File | Contents |
|---|---|
| [`figcheck.py`](figcheck.py) | Recomputes a subsystem's figures from its inputs, checks its document and drawings against the result, and writes the figures back into them. Checks every marked Teensy pin against the pin table |
| [`figlib/`](figlib/) | The modules `figcheck.py` runs |
| [`netlist.py`](netlist.py) | Prints the netlist a subsystem's model declares for each board, writes one board as a KiCad netlist, and compares a netlist KiCad exported with it |
| [`svgcheck.py`](svgcheck.py) | Measures every label in a drawing and reports the ones that run off the canvas, out of their box, or onto each other, and the boxes that cross one another |
| [`pdftext.py`](pdftext.py) | Pulls the shown text out of a datasheet PDF, enough to look a cited reading up |
| [`playfield/compose.py`](playfield/compose.py) | Composes the playfield drawing in [`assets/playfield/`](../assets/playfield/) from its part files and `playfield.json`, writes the same drawing with the README's feature bubbles, and checks both against them |
| [`picture.py`](picture.py) | Turns PNGs of at most 320 × 240 pixels into picture files for the screen, in LVGL's image format and dithered to RGB565, as [`media.md`](../assets/media.md) describes |
| [`arcade/`](arcade/) | The Arcade: the drawing of the machine with its features, the games and the Studio that edits them, as [its README](arcade/README.md) gives |
| [`separator/separator.html`](separator/separator.html) | Computes the ball separator in the drain's ball store from the wall distance, the pins' length and their diameter: the pins' stand-out and stroke, the pin spacing, the nudge on the front ball and the depths of the seesaw. It draws the separator from above, across and along the track and prints the drilling pattern for a drilling jig |

The Python tools need Python 3, with no build step. The tools that load the models, such as figcheck, need the package PyYAML as well, since the lighting's model reads the machine config. The others take the standard library only. The Arcade is a Node.js app. The separator page opens in a browser straight from the file.

## figcheck

Each subsystem that derives figures holds its inputs and formulas in `model/parts/<subsystem>/figures.py`. figcheck evaluates every model and compares the documents and drawings each one names against the result. It then checks the Teensy pins and the wiring across all models, and the figures the Arcade reads from them in `arcade/config/figures.json`.

```
python tools/figcheck.py --sheets                                  every model, then the pins
python tools/figcheck.py model/parts/ir-reflective/figures.py      one model, and the pins its files mark
```

Each check reports on one line. Any of them can fail the run. A failure names the file, the line and the two values, and the run ends by saying whether anything needs fixing.

| Flag | |
|---|---|
| `--sheets` | Looks every datasheet reading up in the PDF it cites |
| `--mutate` | Moves every figure the documents state and requires the run to report it |
| `--write` | Writes the model's figures into the documents and the drawings, records the checksum of each cited datasheet that has none yet, and writes the Arcade's `figures.json` in a run over every model |
| `--graph <key>` | One quantity in full: its value, its source, its formula, everything it rests on and everything it feeds |
| `--provenance` | Every input with its kind, its value and its source |
| `--groups` | The block groups and value tokens the markdown parser found |
| `--blind` | Each quantity, its unit and its inputs, with no formula and no value |
| `--base <ref>` | The git ref the stale pass diffs against, `HEAD` by default. `--mutate` and `--provenance` run no stale pass |

## netlist

```
python tools/netlist.py model/parts/solenoid/figures.py                        every board
python tools/netlist.py model/parts/solenoid/figures.py coil --kicad coil.net  a KiCad netlist
python tools/netlist.py model/parts/solenoid/figures.py coil --diff kicad.net  differences
```

KiCad numbers a part's pins by its footprint's pads, and a part whose pins carry names, such as G, D and S of a TO-220, takes the pads in the order the perfboard inventory lists them. The footprints written out are names from KiCad's standard library and are not checked against an installed KiCad. The diff compares which pins each net joins and ignores the net names.

## svgcheck

figcheck compares the values in a drawing. Whether the drawing can be read is a different question, and a label that runs off the board still renders, still diffs cleanly and still carries the right number.

```
python tools/svgcheck.py                       every SVG under docs/
python tools/svgcheck.py path/to/one.svg ...   only those
python tools/svgcheck.py --slack 4             a wider tolerance
python tools/svgcheck.py --margin 8            clearance a label is owed from a shape
python tools/svgcheck.py --margin 0            report only what actually touches
```

An element that overlaps on purpose carries `data-svgcheck` with the reason, such as `data-svgcheck="the band the gap may span, which the magnet's face sits inside"`. The findings on that element and against it are then left out. A `data-svgcheck` without a reason is reported.

The margin is clearance rather than tolerance. A label is grown by it before the
overlap with a wire or a symbol is measured, so one that merely comes close is
reported the same way one sitting on it is. It defaults to 4 and applies to the
label-against-shape check alone: two lines of one caption sit close on purpose,
so `overlap` keeps the tolerance and gets no margin.

What it reports:

| | |
|---|---|
| `clipped` | the label leaves the viewBox, so part of it is cut off |
| `overruns` | the label starts inside a rectangle and ends outside it, which is what a board outline or a module block does to a caption |
| `overlap` | two labels sit on the same spot |
| `on a <shape>` | the label sits on a wire, a symbol or a pad instead of beside it |
| `clips` | two boxes cross and neither holds the other, with one of them an outline. A filled box over a filled box passes, since a mechanical sketch stacks parts on purpose |

Widths are estimated from character classes for a sans-serif face, not measured from a font, so the boxes are approximate and the tolerance is two units by default. A report is a place to look, not a verdict, and that is why this one stays out of CI where figcheck runs. Rotated labels are skipped, because an upright rectangle does not describe them.
