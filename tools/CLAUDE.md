# figcheck

## Models

A subsystem declares its inputs and its formulas in `figures.py`, which names the documents and the drawings that model governs. The file lies in `model/parts/<subsystem>/`, which mirrors `docs/parts/<subsystem>/`, and names its documents and drawings from that folder under `docs/`. Every subsystem that derives figures has one. Further models hold what several subsystems share: [`model/research/teensy-4.1.py`](../model/research/teensy-4.1.py) the figures of the board and its chip, and [`model/firmware/figures.py`](../model/firmware/figures.py) the firmware's periods, watchdog, interrupt priorities and slots. The checker imports each model, evaluates every figure, and compares the results against those files.

A model file opens with its model and the calls it declares with. Each derived figure is one call to `fig` with its key, its unit and its formula. A bound adds the side the document prints it on. The formula is a Python expression over the keys it rests on. A formula that needs statements is a function whose parameter names are those keys. `moves` names each input the figure rises with as `+key` and each input it falls with as `-key`. A requirement is an expression over the keys as well.

```python
MODEL = Model.at(__file__, "servo", drawings=["servo-schematic.svg"])
fig, ds, gr, msr, asm, dec = MODEL.declarers()

with MODEL.block("LEVELS", section=LEVELS):
    ds("vil_u1", 0.8, "V", src=f"{BUFFER}, 5.3 Recommended Operating Conditions, VIL maximum")
    fig("m_low", "V", "vil_u1 - v_ol_max - v_r_in", "down", moves="+vil_u1 -v_ol_max -ii_u1 -r_in")

MODEL.invariant("R1 sits inside its window", "r_pd_min <= r_pd <= r_pd_max")
```

A count the machine config settles is read from there, so a changed config moves every figure that rests on it. `MODEL.config()` gives [`config.yml`](../firmware/src/resources/config.yml) as a dictionary, and the input's `src` names the key it takes:

```python
LAMPS = MODEL.config()["lamps"]
dec("n_ceiling", LAMPS["ceiling"]["leds"], "", src="firmware/src/resources/config.yml: lamps.ceiling.leds",
    group="Diorama ceiling", section="Light layout", column="LEDs", stated=True)
```

`column` names the heading of a table column. A row that states several figures of one unit needs it, since the row's name alone does not tell them apart.

A quantity that varies declares its extremes, so a bound that rests on it is checked for the side it takes. A bound that takes the other extreme on purpose names it:

```python
MODEL.range("v_3v3_min", "v_3v3_max", nominal="v_3v3")
fig("v_in_abs_max", "V", "v_out_max + v_in_over_vdd", "down", tracks="v_out_max")
```

A designator of a module's or another board's part, a file the model's folder holds that no model reads, and a section of a read document that states nothing of the design, each carries its reason:

```python
MODEL.names("R4", "R5", why="the Grove module's pull-ups on SDA and SCL")
MODEL.ignores("bench-measurement.de.md", "the bench record the measured inputs cite")
MODEL.skips("../../research/Custom/sezo-ws2812b-strip.md", "Test Code",
            "the bench sketch the strip's currents were measured with")
```

A section left out runs from its heading to the next heading of its level or a higher one.

A block gives its group, its section and `stated` to every declaration inside it. A declaration that differs names its group, section or `stated` itself. A declaration the document does not state takes no group and no section from its block.

A relative model path reads from the root of the checkout that holds this `figcheck.py`, so a run from another checkout's directory checks this checkout's model. A model outside this checkout's `docs/` is refused.

A figure is declared in one model, and every other model that needs it takes it by name:

```python
MODEL.uses("v_3v3", of="teensy-4.1", group="V_GATE", section=DRIVE, stated=True)
```

The value, the unit, the kind and the source stay where the figure is declared. The taking model says only how the documents it governs state the figure, so each document is still checked line by line. Two models may take figures from each other, as the firmware takes the solenoids' pull-in while the solenoids take its watchdog. The models are evaluated figure by figure, and only a figure that rests on itself is a cycle.

A constant a listing writes as a bare number follows the figure it encodes:

```python
MODEL.as_written("t_tick_us", of="t_tick", unit="µs")    # kPeriodUs = 5000
```

A figure the firmware holds as a constant is named with the file and the constant, a bare number of the unit given. An index picks one value of a brace initializer:

```python
MODEL.in_code("pm_red", file="firmware/src/drivers/lighting.h", name="RED_MW", unit="mW")
MODEL.in_code("i_budget", file="firmware/src/drivers/lighting.h", name="PROFILE_3A[3]", unit="mA")
```

A test that holds figures of the design adds `write=True`. `--write` then puts a whole number into the constant. A constant of the firmware's source is only checked.

Quantities carry a unit and a dimension, as exponents over volt, ampere, second, kelvin and meter. Adding a current to a time raises rather than computing, and a figure declared in mA cannot be printed as µs.

Every number in the prose is checked too, against every declared quantity and with its unit converted. A figure outside a block or a table has nothing else anchoring it. A prose figure that stands for a bound keeps to the side the bound is printed on, so a floor quoted one digit too high fails. What a document states and the model does not compute is declared as an aside, with the reason:

```python
MODEL.aside("2.54 mm", "the connector pitch")
```

An aside is a quoted datasheet row, a package, a pitch or a plain count. A figure the model holds at another unit is declared with `as_written` instead. An aside whose reason reads "derived in prose" fails the run, since rule 15 wants a derived figure in the model, where its inputs move it. An aside whose number no document states any more fails the run, since the model then names a number that has left the documents.

A number counts as declared only where a quantity prints as it: rounded to the nearest digit, or toward the side a bound declares. One digit off is another number, so a datasheet's 4 mm test distance does not pass on a 3 mm figure of the same model.

A stated figure is located in the document **by the value it computes**, inside a named block group and a section. Rewording a line therefore costs nothing, while a changed number has nowhere to land and gets reported against whatever its group carries. A table cell holding nothing but a bare number, such as an interrupt priority, can be the line a dimensionless figure states. Nothing requires such a cell to be claimed, since a pin or a count fills a table the same way.

A figure that states a bound declares which way the document rounds it: `"down"` for a ceiling, `"up"` for a floor.

A model governs one markdown document plus its drawings, and `documents=[...]` adds further files the same figures have to agree with. `ir-reflective` names [`docs/firmware/drivers/ir-sensing.md`](../docs/firmware/drivers/ir-sensing.md) there. An added file is read whole rather than by section, so its numbers are checked by value and a stale one is reported with its line; the anchoring by group and section covers the primary document only.

An input carries a provenance kind: `datasheet` and `graph` for a sheet reading, from a table and from a plotted curve; `measured` for a bench result; `assumed` and `decision` for what was assumed or chosen. A formula may hold no number beyond 0, 1 and 2, which appear as algebra. Every other constant is a declared input with a source.

## What the run checks

Each check reports on a separate line, and any of them can fail the run:

| The run prints | What it checks |
|---|---|
| figures in the document | Every figure the model marks as stated is found in its group, and the value there agrees to one unit of its last printed digit. A declared input agrees digit for digit, so a resistor left at 1.1 kΩ beside a model at 1.2 kΩ fails. A figure declared `prints` gets a one-sided tolerance, so a bound printed on the wrong side of the computed value fails |
| figures named in prose | A figure the model marks as stated in prose appears somewhere in the section that mentions it |
| every number accounted for | Every value inside a fenced block or a table, anywhere in the document, is a formula's result or a declared input as that quantity prints |
| sections left out | Every section a model leaves out with `MODEL.skips` stands under its heading in a document the model reads |
| figures in the drawings | A figure carried by an SVG `<text data-fig="...">` agrees with the model, and a figure in a text element that no `data-fig` names fails the run. One element may carry several figures, and the attribute then names them space separated. A figure of another model is anchored as `model:key`, such as `display:r_b`, so a drawing that carries several subsystems' parts needs no `uses` in the model that owns it |
| Teensy pins | Every marked pin agrees with [`docs/pin-assignment.md`](../docs/pin-assignment.md), the table gives no pin to two signals and no signal twice, and no number is called a Teensy pin without its marker |
| what the pins can carry | The pin table's port, capability, timer and FlexIO rows are the ones the board's model gives. See [What the pins can carry](#what-the-pins-can-carry) |
| what the allocation costs | Each of the two cost tables names every port, timer and FlexIO its part of the table takes and nothing else, lists every pin a taken port has no alternative for, and states the PWM pins and analog inputs it takes correctly |
| which way a figure moves | Perturbing a declared input moves the figure the way its `moves` claims, and a dependency that never moves the result is an error |
| readings off a plotted curve | A plotted curve keeps its shape, each reading sits between the points around it, and where the sheet's table covers the same condition the reading sits inside it. This is the only check a curve reading can get, since the sheet never prints it |
| what the design requires | The relations the design requires hold, stated over the quantities and independent of the formulas |
| readings found in their sheet | `--sheets`: each `datasheet` reading is looked up in the PDF it cites, as a separate number. A number of one or two digits has to stand alone, since it turns up inside every longer one, and no trailing zero is dropped. A sheet whose text does not come out is reported unread, not passed. A `graph` reading is exempt, since a plotted curve carries no text |
| readings in the notes they cite | A `measured` or `datasheet` reading whose source names a markdown file of this repository stands in that file. A bench result no note records is a reading of nothing |
| the extreme a bound takes | A bound that rests on a quantity declared with `MODEL.range` takes the extreme that keeps it on the side it is printed on: the one that makes a ceiling smallest and a floor largest. The nominal value is never that extreme. A bound that takes the other extreme on purpose, because what it is compared with moves with the same input, names it in `tracks` |
| constants in the code | Every constant a model names with `MODEL.in_code` is assigned the figure's value in its source file, in the unit the declaration gives. Comments are left out of the search |
| parts named by designator | Every designator a design names is one the design's part list holds, one a design the same line links holds, or one the model names with `MODEL.names` as a module's or another board's |
| datasheet files | The datasheets the model cites match the checksums in [`docs/datasheets/SHA256SUMS`](../docs/datasheets/SHA256SUMS) |
| the check would catch a slip | `--mutate`: every token a figure could land on is moved, and the run has to report that figure. A figure that survives is one the check would not have caught. A value printed twice that moves only once lands on its other occurrence and hides the break |
| the boards' netlists | Each board's netlist joins every pin of every part to exactly one net, or says why a pin stays free, and joins no net to a single pin. A part's value names a figure the model declares. The designators of the boards are those of the part list, a span such as R21 to R24 counted in full, and the boards' nets carry the same Teensy signals as the model's wiring. Each row of the part list counts the parts its Where cell names, and those parts share one inventory entry, one type and one value, which the Part cell names. A table headed `J-XYZ pin` and `Signal` names, pin by pin, the net the netlist puts on that pin, and leaves no pin out. See [Boards](#boards) |
| the schematics' wiring | A drawing that annotates its wires is held to the boards' netlists. Each wire draws a declared net, and each pin its ends name sits on that net and touches that part's symbol. Wires that touch carry one net, the drawn pins of a net are joined by wires, and a drawn part other than a connector or a plug-in module shows every pin. A line of stroke width 2 or more with neither annotation fails the run. See [Boards](#boards) |
| one driver at a time | No net carries two outputs at once: an output that always drives shares its net with no other output, and tri-state outputs on one net have a select each. See [Wiring](#wiring) |
| a defined level | A net that no push-pull output drives has a pull-up or a pull-down |
| the Teensy's rail on its pins | Every output, pull and contact on a net that reaches a Teensy pin runs from the Teensy's 3.3 V, or pulls to ground |
| the pins the table gives | A model wires only to pins the pin table gives its subsystem, and wires every pin of the allocation table that it holds. A row whose Subsystem cell links several subsystems gives the pin to each of them, so each of their models wires it |
| pin functions | Every pin's Peripheral entry is a port signal, a timer channel or a FlexIO signal the board's model gives that pin, or a plain digital pin |
| owned peripherals | A peripheral a model owns is used by no other subsystem's pin and owned by no other model. The pins of a port that one bus runs for several subsystems may also belong to the subsystems the bus serves |
| shared budgets, one line each | What every model draws from a pool in the machine adds up under the one figure that supplies it: the current of the Teensy's 3V3 pin, RAM2, and the slots of the driver tick and of the device monitor. On the bench a subsystem runs alone, and its model checks that case |
| every file read or left out | Every document and drawing under `docs/parts` and `docs/firmware` is read by a model or left out by one with `MODEL.ignores(path, why)`, and a model reads the whole of its document |
| every link reaches its target | Every relative link in the documents reaches a file, and every anchor a heading of that file |
| the Arcade's figures | [`arcade/config/figures.json`](arcade/config/figures.json) holds the figures that [`arcade/scripts/figures.py`](arcade/scripts/figures.py) names, as the models compute them. A run over every model checks it, and a run of one model leaves it out |

A number a diff removed from a document is reported under **Worth knowing** wherever it still stands elsewhere in `docs/`, together with what the run covers but cannot gate. A failure names the file, the line and the two values, and the run ends by saying whether anything needs fixing.

## Writing the figures

`--write` writes the model's figures into the document and the drawings, so a figure is typed in one place only. It also records the checksum of each cited datasheet that has none yet in [`docs/datasheets/SHA256SUMS`](../docs/datasheets/SHA256SUMS). A checksum already recorded stays, so a sheet that changed is still reported. It reports every edit, and it reports the figure it could not place instead of guessing. A figure that moved far is found on the line that still reads its value at `--base`. A figure that names its `column` takes the one number in its row and column, whatever it reads. Where figures that print different values could each take the same lines, those lines stay as they are until a `label` in the model tells the figures apart. A label is a phrase that only the figure's line carries. A block in which a figure found no separate line is left unwritten. Those figures go in by hand. A second run then writes the rest. A drawing is written by its `data-fig` keys and needs no such care. A pin that moved in the pin table is carried into every place that marks it. The Qty cells of a part list are written from the boards' netlists. A run over every model writes the Arcade's `figures.json` as well.

## Datasheets

The sheet reader walks a PDF's objects, inflates the content streams, collects the strings the text operators show, and maps two-byte codes through every ToUnicode table in the file, merged into one. Several manufacturer sheets encrypt every stream under the standard security handler with an empty user password, which leaves the file readable in any viewer. Revisions 2 and 3 of that handler are undone here the way a viewer undoes them. Revision 4 and up may use AES, which the reader does not implement, so such a file comes back empty.

A sheet whose text comes back unusable is reported unread, and its readings are not blamed. Fonts the extractor cannot map give noise, which the share of plausible characters catches. A scan of printed pages gives clean text that is only a few repeated navigation labels, which the count of distinct words catches.

Where two subset fonts assign one code to different glyphs, the merged table picks one, so a figure that is found is not proof that the sheet states it. A figure that is not found is worth re-reading by hand, which is what the report says.

## Teensy pins

A Teensy pin is typed once, in [`docs/pin-assignment.md`](../docs/pin-assignment.md). Every other place marks it with the signal it carries, named as the table's Signal column names it up to the first comma, so `CS-A` stands for "CS-A, converter for channels 1 to 8":

| In | The marker |
|---|---|
| Markdown | A link to the table, titled with the signal: `[39](../../pin-assignment.md "Solenoid trigger 2")` |
| A fenced block | The line's comment, naming in order the signals of the numbers right of its `=`: `kSense[kSenses] = {36, 35, 34};  // pin-assignment.md: Solenoid sense 1 to 3` |
| A drawing | `data-pin` on the text element, several signals separated by semicolons: `<text data-pin="Solenoid sense 1">pin 36</text>` |

`Solenoid sense 1 to 3` stands for the three signals it spans. The figure passes skip a marked number, so a pin needs no aside in the model.

A number the text calls a Teensy pin in so many words, as in "Teensy pin 31", fails the run without its marker. A comment in a drawing cannot carry one, so it names no pin number.

When a diff moves a pin in the table, its old number is listed under **Worth knowing** wherever it still stands unmarked. That covers the first column of a table headed Pin under a heading that names the Teensy, and every line that names a pin together with the Teensy, PJRC or one of its peripherals. A timer or a port the table no longer names is listed the same way. The pin table, the research notes and the datasheets are left out, since they describe the board rather than this build's allocation. Any other unmarked pin number is not checked, which is right for a connector pin or an IC's.

## Wiring

Every model declares its subsystem's nets beside its figures. A net names the Teensy signal it reaches, as the pin table names it up to the first comma, and every part on it:

```python
MODEL.net("MISO, Teensy side",
          drives("U3 OUTF through R34", "push-pull", rail=TEENSY_RAIL, src="..."),
          teensy="MISO")
MODEL.net("ADC-DOUT",
          drives("U1 DOUT through R37", "tri-state", rail="3V3_ADC", select="CS-A", src="..."),
          drives("U2 DOUT through R38", "tri-state", rail="3V3_ADC", select="CS-B", src="..."),
          pull("R36", "the board's 3.3 V", src="..."),
          reads("U3 INF", src="..."))
```

| Part | What it does to the net |
|---|---|
| `drives(name, "push-pull", rail=...)` | Drives the net whenever its rail is up |
| `drives(name, "tri-state", rail=..., select=...)` | Drives it only while the signal `select` names is active |
| `drives(name, "open-drain")` | Pulls it low, and lets go otherwise |
| `contact(name, to=...)` | Closes it to ground, or to the rail `to` names |
| `pull(name, rail)` | Holds it at a rail through a resistor, `"gnd"` for a pull-down |
| `reads(name)` | Reads it and drives nothing |

The Teensy pin itself takes the part its Peripheral entry gives it. A port signal drives the net the way the board's model declares that signal, a timer channel and a plain digital output drive it push-pull, and a plain digital input reads it. Nets that reach one Teensy signal merge across the models, so a second subsystem on a pin meets the parts of the first. A pin reaches a second subsystem only where the Subsystem cell of the pin table links both, as it does for SDA and SCL of `Wire`.

`MODEL.owns(peripheral, why)` claims a peripheral the subsystem's driver programs itself. The model that holds a bus run for the drivers of other subsystems claims the bus's port with `serves=(...)`, which names those subsystems. Their pins may then carry the port, as the firmware's model claims `Wire` for the rotary sensor and the port expander. `MODEL.supplies(key, pool=...)` names the figure a pool holds, and exactly one model supplies each pool. `MODEL.draws(key, pool=...)` names what the subsystem takes from it in the machine, and `MODEL.draws(pool=...)` one slot. The Teensy's model supplies its 3V3 pin under the wiring's name for that rail, `TEENSY_RAIL`, and RAM2, and the firmware's model the slots of the driver tick and of the device monitor.

## Boards

A subsystem's boards are declared pin by pin in `schematic.py` beside its model, which loads it with `MODEL.schematic("schematic.py")`:

```python
from figcheck import TEENSY_RAIL, Schematic

SCHEMATIC = Schematic()
COIL = SCHEMATIC.board("coil", "Coil board")
COIL.part("J-COIL-TEENSY", "header_male", pins=4)
COIL.part("Q1", "to220", type="IRL540N")
COIL.part("R11", "resistor", value="r_gate")
COIL.net("TRIGGER1", "J-COIL-TEENSY.1", "R11.1", color="blue", label="TRIGGER 1",
         teensy="Solenoid trigger 1")
COIL.net("GATE1", "R11.2", "R21.1", "Q1.G", color="blue", label="GATE 1")
COIL.net("PGND", "R21.2", "Q1.S", color="black", label="GND", rail="gnd")
COIL.unconnected("U1.7", why="...")
SENSE = SCHEMATIC.board("sense", "Sense board")
SENSE.contact("J-M.1", "J-M.4", what="the ball between the foil and shell 1")
```

| Argument | Holds |
|---|---|
| the second of `part` | The part's entry in [`perfboard/inventory.py`](perfboard/inventory.py), which gives its pins: `1` and `2` for a resistor or a ceramic, `K` and `A` for a diode, `+` and `-` for an electrolytic, `G`, `D` and `S` for a TO-220, `E`, `B` and `C` for a TO-92, the number for an IC's or a module's pin |
| `pins` | How many pins a header, a terminal or a row of edge pads has. A part the inventory does not hold, such as a module bought ready, names its pins in order instead |
| `type` | The part list's name for the part, where the value does not say it |
| `value` | The key of the model's figure that sets the part's value |
| `color`, `label` | The net's wire color from [`docs/connectors.md`](../docs/connectors.md), and how a drawing names it |
| `teensy` | The Teensy signal the net carries, as the pin table names it up to the first comma |
| `rail` | The supply a net is: `"gnd"`, `TEENSY_RAIL` for the Teensy's 3.3 V, or the rail's name |
| `contact` | Something off the board that joins two of its pins at times, such as a ball bridging two wires |
| `role` | What a pin does to a Teensy net where its inventory entry cannot say, as one of the wiring's `drives`, `pull`, `reads` or `contact` |
| `roles` | The role of each pin of a part the inventory does not hold, in the inventory's words: `in`, `out`, `tri:N`, `od`, `odpull:P` for an open drain the part pulls up to the supply on its pin P, `supply`, `gnd`, `nc`, `through` for a line an adapter only passes on, `config`, `other` |
| `listed_in` | The subsystem whose part list holds a part, where the board belongs to another subsystem, as the motherboard carries the display's R1 |

A module's pins go by the names its inventory entry gives them, a repeated name taking `#2`, `#3` and on, so the Teensy's pin 32 is `A1.32` and its second GND `A1.GND#2`. A net that reaches a pin of the Teensy names the signal the pin table gives that pin.

The nets that reach a Teensy signal the pin table gives the subsystem enter the wiring check from the schematic, so such a subsystem declares no `MODEL.net` for them. A signal of another subsystem that runs across the board, as the toggle switch's across the motherboard, stays declared in that subsystem's model. A net reaches across a series resistor into the nets behind it. A resistor from there to a rail is a pull, and a capacitor leaves the level alone. A contact closes the net to the rail behind its far pin, across one resistor at most. Any other pin does what its role says: the one the schematic declares with `role`, or the one the part's entry in [`perfboard/inventory.py`](perfboard/inventory.py) gives in `roles`, read from the datasheet's pin table. An output takes its rail from the part's supply pin, and a 3-state output names the net on its enable pin as its select. A pin the firmware configures, such as a port expander's GP pins, needs its `role` in the schematic, and so does a part whose entry gives no roles. A connector pin with nothing declared on its far end fails the run.

A schematic drawing of the model is held to these netlists once its wires carry annotations:

```xml
<line x1="500" y1="420" x2="700" y2="420" stroke="#1f4fd1" stroke-width="2.5"
      data-net="GATE1" data-ends="R11.2 Q1.G"/>
<rect x="430" y="410" width="70" height="20" data-part="R11" .../>
```

`data-net` is the net a wire draws, outline strokes included, and `data-ends` the part pins its ends land on. `data-part` marks every element of a part's symbol, by designator, or by a plain name for what sits off the boards. A ground or supply symbol carries `data-rail` with its net's name, and every wire of that net that ends on one of its symbols joins the others there. A net declared with a `rail` counts as one node wherever the drawing shows it, at a symbol or at a pin. A wire stops at a part's body and starts again on the far side. A connector's pin is named by the wire on each side of it, which joins the two sides. A drawing checks against every board of its model, or against the boards its root `<svg>` names in `data-boards`, as `ambient` of the drawing's model or `motherboard:main` of another. A designator names a part on its board, so a board built twice, such as the lighting's ambient and playfield boards, carries the same designators twice, and a part list's count spans both. A pin declared unconnected needs no wire. The drawing may show one channel of several, so the check covers what is drawn: it does not require every net to appear.

A perfboard layout takes its nets from here with `Layout(..., netlist=(model, board))`. [`netlist.py`](netlist.py) writes a board out for KiCad and compares a netlist KiCad exported.

## What the pins can carry

The board's model declares what each pin can carry, every declaration with its source:

```python
MODEL.port("SPI", ("MOSI", 11), ("MISO", 12), ("SCK", 13), ("CS", 10, 36, 37), src=CARD_PINS)
MODEL.timer("QuadTimer3", (19, "0"), (18, "1"), (14, "2"), (15, "3"), src=PWM_C)
MODEL.flexio("FlexIO3", (19, 0), (18, 1), (14, 2), (15, 3), ..., src=FLEXIO_RM)
MODEL.analog(*range(14, 28), 38, 39, 40, 41, src=CARD_PINS)
```

A signal lists the pins that can carry it, alternatives in the order the pin card gives them. `port_roles` sets how a pin carrying a signal drives its net, and which signals a port works without, as SPI does without its CS pins. A signal the pin drives and reads in turn, such as a data line of FlexSPI2, is bidirectional and enters the wiring check as a tri-state output. Invariants in the model hold the data to PJRC's counts of pins, PWM pins and analog inputs.

`--write` writes the pin table's port rows, its PWM and analog rows, its timer rows and its FlexIO rows from the model, and the run fails on a row that differs from it. A port, a timer or a FlexIO row also names the subsystem that uses it, which the run takes from the allocation rows that name it. The allocation itself stays typed in the table. The two cost tables are typed by hand as well, since their rows carry the reasons, and the run checks them against what the pins take. A port is taken once a pin carrying a signal it needs is taken, or once a row names one of its signals. A timer is taken once a row names one of its channels, and a FlexIO once a row names one of its signals.

## Layout

`figcheck.py` is the entry point and holds the names a model imports. The checker itself sits in [`figlib/`](figlib/), one module for each part of the run:

| Module | Holds |
|---|---|
| `quantities.py` | Units, dimensions and the quantity type, with the functions a formula may call |
| `model.py` | `Model` and what a model declares: inputs, formulas, requirements, curves, nets and the board's pins |
| `repo.py` | The repository root, each model found and loaded once, and the figures every model had at a git revision |
| `document.py` | A markdown file read as figure tokens, each in its group and section |
| `report.py` | The errors and notes a run collects, and the lines it prints them in |
| `checks.py` | The checks of one model, from the figures in its documents to `--mutate` |
| `pins.py` | The pin table, the marked pins, the cost tables and the pins a diff moved |
| `wiring.py` | The nets, the peripherals and the shared budgets, across every model |
| `circuit.py` | Each board's netlist and its check against the part list and the wiring |
| `write.py` | What `--write` puts into the documents and the drawings |
| `listings.py` | What `--graph`, `--blind`, `--provenance` and `--groups` print |
| `arcade.py` | The Arcade's `figures.json`, written and checked through the Arcade's script |
| `cli.py` | The run itself: a block for each model, then the pins and the wiring |
