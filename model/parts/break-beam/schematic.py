"""The break beam's carrier board above the drain's niches, pin by pin. figures.py loads this
file, and the checks of docs/parts/break-beam/ read it from there.

D3 is the emitter and Q1 the receiver. Both are soldered from below and hang into the niches.
The board is the sensor board of the IR board's channel 16, so J-S16 takes over the sensor
boards' pin order: the IR board's 3.3 V on pin 1, the channel on pin 2 and the LED cathode on
pin 3. The IR board's R16 limits the emitter's current, and its R32 pulls the channel down.
"""
from figcheck import Schematic

SCHEMATIC = Schematic()

CARRIER = SCHEMATIC.board("carrier", "Carrier board")
CARRIER.part("J-S16", "header_male_90", pins=3)
CARRIER.part("D3", "am4457f3c", type="Kingbright AM4457F3C")
CARRIER.part("Q1", "tekt5400s", type="Vishay TEKT5400S")

CARRIER.net("3V3", "J-S16.1", "D3.A", "Q1.C", color="yellow", label="3V3", rail="3V3")
CARRIER.net("CH16", "J-S16.2", "Q1.E", color="green", label="CH16")
CARRIER.net("LED16", "J-S16.3", "D3.K", color="white")
