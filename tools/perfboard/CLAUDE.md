# Perfboard layouts

A board is laid out as a layout file, a Python module that builds a `Layout` from [`layout.py`](layout.py) and names it `LAYOUT`. [`build.py`](build.py) checks it and draws it:

```
python tools/perfboard/build.py <layout.py>              check only
python tools/perfboard/build.py <layout.py> <out.svg>    check, then draw
```

[`layouts.py`](layouts.py) checks every layout under `model/` and fails when one has an error or its drawing under `docs/` differs from what it draws. CI runs it, so a layout is drawn again after every change to it or to its netlist.

A layout is drawn only once no error is left. Placement and routing are the design work. The checker states whether the result can be built and makes the netlist, and the house-style notes say where it could be tidier.

| File | Holds |
|---|---|
| [`inventory.py`](inventory.py) | Boards and their edge pads, the connection kinds, every part's size and pinout with its datasheet location, the role of each IC's and transistor's pin, the breakout boards' outlines and pin rows, the resistor color code |
| [`draw.py`](draw.py) | Each part and connection drawn from above as it looks, at its inventory size |
| [`layout.py`](layout.py) | The layout format: board, parts on holes, connections, netlist, distance limits |
| [`check.py`](check.py) | The hard rules and the house style |
| [`render.py`](render.py) | Top side, bottom side turned over, and the notes under them |
| [`catalog.py`](catalog.py) | Every inventory part on one sheet: `python tools/perfboard/catalog.py out.svg` |
| [`stock.py`](stock.py) | Every layout's perfboard, screw terminals and XH headers counted against the stock in `inventory.py`: `python tools/perfboard/stock.py`, run after a layout takes or changes a board or a connector |

## Hard rules

The checker reports each as an error.

| Rule | |
|---|---|
| H1 | The grid is 2.54 mm and every hole is plated through, so top and bottom of a hole are one piece of copper |
| H3 | Edge pads sit along both short ends, one per hole row, the two outer rows without; each pad stands alone. An offcut keeps the pads that `EDGE_PADS` in `inventory.py` gives it |
| H4 | A board may be cut, with one straight cut. A second cut along the board or a notch is sawn only where the place it is built into asks for it or where the board would stay empty |
| H5 | A hole carries one net, and one lead or one wire end |
| H6 | Tin joins two neighboring holes only, never diagonally |
| H7 | A bare wire runs straight along a row or column and joins every hole it passes. It runs under no part on its side of the board |
| H8 | Two bare runs never cross, on either side. A crossing takes a part's body or an insulated wire |
| H9 | An insulated wire joins two points, has no branch, is at least 10 mm long, and runs over no part, over no lead's solder joint and over no other wire's end. Each end goes through a hole that holds no lead and that no bare run crosses, tinned to the copper it joins, since a wire end cannot be soldered onto a run. The tin leads away from the wire or sideways, never under the wire's way, since the iron melts the insulation there. The checker misses this case, so every wire end is checked by hand after a layout change. A wire marked `short=True` may be shorter where a straight route is worth the risk to its insulation; the check lists it as a note |
| H10 | A link is bare wire through two holes; every hole it spans is free or on the link's net |
| H13 | Parts sit on the top unless a sensor has to face another way. A 90° header may sit on the bottom of a board whose sensors face up, so it stays clear of the side they look at |
| H14 | No lead sits under another part's body; bodies do not overlap |
| H16 | A part's leads span what its inventory entry allows: a lying resistor 4 to 6 holes in a row or a column, standing 1 to 2. A lying resistor at an angle keeps its leads at least its body length and 1.6 mm apart and at most 6 holes; radial parts 1 to 2; headers and TO-220 in neighboring holes; a screw terminal every second hole |
| H17 | Sizes and pinouts come from the inventory |
| H18 | A breakout board stands as a daughter board on socket headers |
| H19 | A 90° header sits at the board edge, its pins pointing off the board |
| V1 | The copper makes exactly the netlist the layout declares, pin by pin |
| V2 | Every distance limit holds, measured straight from hole to hole |
| S13 | A screw terminal sits in the outermost holes, its pin row parallel to the edge, the wire openings facing off the board |
| H20 | Every XH header has pin 1 on the same side of its latch: seen from above with the latch at the bottom, pin 1 is on the left. One cable then fits every header of a kind the same way round. An XH header that carries GND carries it on pin 1. A screw terminal seen from above with its wire openings at the bottom has pin 1 on the right, so a supply's GND is on the left at every connector. Every housing numbers its pins in order along its row, the pieces of a header one by one. A connector of a board built before this order held names why in `reversed`, and the check lists it as a note |
| H21 | No connector sits under a daughter board, since its plug goes in from above |
| H22 | A side-looking sensor's lens faces the way its leads allow. The inventory's `left` names the lead on the left, seen facing the lens with the leads down |

## House style

The checker reports each as a note where the layout leaves it.

| Rule | |
|---|---|
| S1 | One free hole between holes of different nets, except between the pins of one part |
| S2 | Parts lie along the grid. Only a lying axial part, such as a resistor, may run at an angle, within the span H16 gives it. A QRE1113 is turned where the ball's way asks for it. One lead then reaches a hole farther than its neighbor, and the drawing shows the angle its four holes give |
| S3 | A resistor lies with its leads 4 holes apart; standing only where room or a distance limit asks for it |
| S4 | A ceramic sits on neighboring holes, its legs bent out only where S1 gains by it |
| S5 | Parts of one kind face one way: diode bands, electrolytic plus, MOSFET tabs |
| S6 | Repeated channels are built alike, shifted or mirrored |
| S7 | The signal runs from the input side to the load side |
| S8 | Insulated wire is first choice where it is clearer, in the net's color of `docs/connectors.md`; bare wire for straight runs on the bottom; tin for one step. An insulated wire bends where its way turns and runs to its end, rather than handing over to bare copper on the way. It starts on the side it leaves toward, never running back over the lead it serves. Wires that run the same way lie in parallel rows and do not cross |
| S9 | All copper runs on the bottom, insulated wires included, so the board never switches sides; the top carries only a link where the bottom has no room. A board whose sensors are soldered from below has its copper on the top, straight on the sensors' joints. Only a header there takes a step of tin on the bottom, from each pin to the hole its wire comes through |
| S10 | GND and the supply run as rails along an edge, on free edge pads where there are some |
| S11 | Coil and motor current runs on short paths apart from the signals |
| S12 | A connector sits at the edge where it can; a straight Dupont header may sit inside when the edge costs a much harder layout. Every cable leaves away from the board. The outputs of one connector stay together at one end |
| S14 | Under a daughter board lies nothing taller than its socket header |
| S15 | A cable soldered in for good lands on an edge pad |
| S16 | The smallest board in stock that fits; cut once and straight, only where it saves much and the rest stays usable. All layouts together take no more boards and screw terminals than the stock holds (`stock.py`). Layouts that are alternative builds of one thing name their family and variant in `VARIANT`, and a variant takes no stock from the others |
| S17 | The corner holes stay free |
| S18 | Top and bottom in one drawing. The bottom is drawn as the board looks turned over its long edge: column 1 stays on the left, row A comes to the bottom, and the top's parts show faintly. The top shows the bottom's copper faintly. `--mirror` turns the board over its short edge instead |
| S25 | Every connector carries its pin numbers in its pins, on both sides of the drawing. A Dupont header whose every signal fits inside a pin carries each pin's signal there instead, in its net's color. On the bottom every module carries its pin names in its joints. Every MOSFET, IC, diode, electrolytic and sensor carries its pin names beside its pins, on both sides of the drawing. A resistor's plate names its resistance, a capacitor's plate its capacitance. On the top a DIP IC carries each pin's number and function on its body, and an adapter each pin's number and name. On the bottom a DIP IC's number stands in its pin's solder joint |
| S19 | Under the drawing only what the drawing cannot show: a run of thicker wire with its gauge, a part off the board, a part left out. The side headings stand alone, and every hole a wire or a link ends in shows its solder joint, as does every hole where one bare run crosses another. A connector at the edge names its pins outside the board. A connector inside the board whose pins carry their signals carries its name at its block. On the bottom every connector inside the board does. The name stands beyond the board edge beside a bracket over the pins where the block lies within one hole of that edge, and on a plate beside the block otherwise. Pieces of one header that touch form one block. Any other connector inside the board names its pins on a plate on the top, near its body, where the plate hides no part, no lead, no edge pad, no copper of the top and no text; the bottom's faint copper may lie under it. Where no such spot lies near, its pins are named outside the board as at the edge |
| S20 | Every DIP IC sits in a socket |
| S21 | A layout that fits no board is split over several boards |
| S23 | Parts spread over the board: no empty stretch while another place is crowded. Room goes first where leads, rails and groups meet. A board that is not cut is used to its edges |
| S24 | A net's copper runs as one chain from pin to pin, with corners and no branch. Only a supply rail branches, where a part taps it |
| S22 | No part is added that the design does not list; a new part, a spare capacitor included, is asked for first |
| S27 | Runs of different nets do not share a column or a row over a stretch, and wires do not lie along another run; each crossing takes a separate column. Labels that overlap in the drawing point to a layout that is too tight |
| S26 | The simpler layout wins over one with fewer notes: straight lanes to one end beat a split design, a straight drop onto a rail beats a detour around it |

## Layout format

```python
from layout import Layout

L = Layout("6x28", title="Sense board", netlist=("model/parts/solenoid/figures.py", "sense"))
L.part("J1", "header_male", ["B1", "C1", "D1"], title="J-SENSE-TEENSY", sub="to the Teensy")
L.part("R41", "resistor", ["B2", "B6"], value=10000, fig="r_series")
L.part("C1", "ceramic_k15", ["B28", "A28"])
L.part("Q1", "to220", ["G5", "G4", "G3"], tab=+1)          # holes of pins 1, 2, 3
L.part("U1", "cd74hct125e", pin1="C3", along=(1, 0))       # in a socket unless socket=False
L.part("J5", "box_header_20", pin1="F4", along=(1, 0))     # odd pins along the run, each even pin left of it
L.part("A1", "teensy41", at="B2", rot=0)                   # the hole under the module's first pin
L.part("U3", "adafruit1207", at="C5", carries=True)        # an SOIC chip on its adapter
L.offboard("A2", "on a cable from J3")                     # a netlist part that sits off this board
L.unfitted("Q1", joins=("D", "S"), why="...")             # an optional part left out, a wire in its place
L.part("X1", "terminal_5mm", ["B28", "D28"], entry=(1, 0)) # entry: the way the wires come in from
L.part("J3", "jst_xh", ["A3", "A2"], front=(0, 1))         # front: the way the latch faces
L.part("D3", "am4457f3c", ["D3", "C3"], under=True, facing=-1)  # a sensor soldered from below
L.part("J2", "pads", ["B>", "C>"])                         # edge pads: C< left of column 1, C> right
L.piece("J4", "a", "header_male", ["A3", "A4"], pins=[2, 1])  # one housing of a header in pieces
L.bare("A1", "A5"); L.tin("A5", "A6"); L.link("C3", "C7"); L.wire("J4", "J24", via=["I4"])
L.net("GND", "J1.3", "R41.2", color="black", label="GND", rail=True)  # rail: a supply may branch
L.unconnected("J5.7", why="...")                           # a pin left free, in a layout without a netlist
L.note("...")                                              # a line under the drawing
L.limit("C1.1", "J2.1", 20, fig="place_filter")
L.figure("5 V", "v_5v")                                    # a label that states a model's figure
LAYOUT = L
```

`netlist` names the subsystem's model and the board it declares, as [`tools/CLAUDE.md`](../CLAUDE.md#boards) describes. Its nets stand in for `L.net`, and a resistor or a capacitor takes its value and its `fig` from there. The check reports a part placed here and missing there or the other way round, another inventory part, another value, and a net the layout declares itself. A layout of a board no model declares yet names its nets with `L.net`. A pin is named `REF.PIN`: `1` and `2` for a resistor or a ceramic, `K`/`A` for a diode, `+`/`-` for an electrolytic, `G`/`D`/`S` for a TO-220, `E`/`B`/`C` for a TO-92, the pin number for an IC, a header, a terminal, a module and the pads. A TO-220's metal tab sits to the left of the way from pin 1 to pin 3 on the drawing, since pin 1 is on the left of its printed face, so its `tab` is +1 and the check fails -1, the mirror image. A TO-92's flat face looks to the right of that way, since pin 1 is on the left of the flat face, so its `flat` is -1. A value label that states a figure of a subsystem's model carries that figure's key in `fig`, so figcheck reads the drawing. A part's value comes with its key from the netlist. A net label such as a rail's "5 V" is declared with `L.figure(text, key)`, and every text of the drawing that holds it carries the key.

An adapter placed with `carries=True` holds the chip the netlist declares under the same designator. The adapter's pin n is the chip's pin n, so its pins take the chip's names from the netlist, and the check compares the chip's entry with the netlist's. An inventory entry with `same_part` is the part it names built another way, such as a module with its header soldered to the other face, and stands in a layout for that part of the netlist. `L.offboard(ref, how)` names a part of the netlist that sits off the board, such as a module on a cable. The check then expects it unplaced, and the notes under the drawing list it with `how`. A part soldered onto a module names its inventory key and the two grid points it spans, as in `L.offboard("D2", how, key="diode_do41", at=["J14", "K15"])`, and the drawing shows it there over the module. `L.unfitted(ref, joins, why)` names an optional part of the netlist the build leaves out: the nets on its two `joins` pins become one net that the copper makes in its place, the nets on its other pins go with it, and the notes under the drawing list it as not fitted. A part the build lacks is unfitted in the layout alone: the design, the model, the schematic, the part list and the drawings keep it as optional.

`Layout(..., rows=16)` saws a board to its first rows. `notch=("H1", "P1")` saws a rectangle out of an edge, given by the holes at two of its corners, and its holes and edge pads are gone. A list of such pairs saws several. `turned=True` draws a board by half a turn, with column 1 on the right and row A at the bottom, where it is built in that way round.

`Layout(..., upright=True)` draws a board that is built in standing, its last column at the top. Both sides turn a quarter turn and stand beside each other, every label kept level.

A layout file names its holes by row letter down the short side and column number along the long side, whatever the board prints. A board that prints otherwise has its printed labels in `LABELS` in [`inventory.py`](inventory.py), and its drawing writes those labels at the edges.

`L.piece(ref, name, key, holes, pins)` places one piece of a header the netlist declares as one part, and `pins` names the netlist's pins of that piece in the order of `holes`. The pieces of one designator together hold every pin once, so a header can take its pins from both rows of the Teensy, its cable meeting each piece with a housing. A single piece places a whole header with its numbering running the other way along its holes, as `pins=[3, 2, 1]`. A module joins its pins of one name on the module's board, such as the Teensy's three GND pins, so the copper needs to reach only one of them.
