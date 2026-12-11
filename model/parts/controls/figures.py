"""The figures of the toggle switch, as inputs plus formulas."""
from figcheck import *

MODEL = Model.at(__file__, "controls", drawings=["toggle-switch-schematic.svg", "flipper-buttons-schematic.svg"],
                 documents=["../../firmware/drivers/controls.md"])
fig, ds, gr, msr, asm, dec = MODEL.declarers()
dec("t_bounce", 50, "ms", src="the time after a report in which the driver drops an edge as bounce, docs/firmware/drivers/controls.md")

# -- shared budgets -----------------------------------------------------------
MODEL.draws(pool="driver tick")      # the check that ends the bounce window, on every tick
