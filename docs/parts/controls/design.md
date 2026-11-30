# Controls

Controls are the inputs the player sets by hand.

## Toggle switch

The stock machine's toggle switch (P26) turned its background music off.

In this build it gets connected to the port expander.

![Toggle switch schematic](toggle-switch-schematic.svg)

A lead with the matching receptacle takes the switch to J-PE-SWITCH on the [port expander](../port-expander/design.md) board. The header carries E-3 and a GND pin, and the switch closes E-3 to that GND. U1's internal pull-up holds E-3 high while the switch is open.

The switch closes its contact in position 1 and opens it in position 0.

Each game decides what the switch does. The firmware reports only its position.

## Part list

| Qty | Part | Where |
|---|---|---|
| 1 | stock toggle switch (P26) | its two wires on J-PE-SWITCH of the port expander board, E-3 and GND |
