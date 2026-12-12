# Controls

Controls are the inputs the player sets by hand.

## Toggle switch

The stock machine's toggle switch (P26) turned its background music off.

In this build it is wired to the port expander.

![Toggle switch schematic](toggle-switch-schematic.svg)

A lead with the matching receptacle takes the switch to J-PE-SWITCH on the [port expander](../port-expander/design.md) board. The header carries E-3 and a GND pin. The switch closes E-3 to that GND. U1's internal pull-up holds E-3 high while the switch is open.

The switch closes its contact in position 1 and opens it in position 0.

Each game decides what the switch does. The firmware reports only its position.

## Flipper buttons

The left and the right flipper button each press a microswitch with a long lever. Each switch has a changeover contact.

![Flipper buttons schematic](flipper-buttons-schematic.svg)

A lead from each switch takes its common and its normally open terminal to J-PE2-FLIPPER on the [second port expander board](../port-expander/design.md). The left switch closes E-9 to GND, the right switch E-10. U2's internal pull-up holds an input high while its button is up. The normally closed terminal stays free.

## Part list

| Qty | Part | Where |
|---|---|---|
| 1 | stock toggle switch (P26) | its two wires on J-PE-SWITCH of the port expander board, E-3 and GND |
| 2 | microswitch, changeover, long lever, [Amazon B0D4K8N7BN](https://www.amazon.de/dp/B0D4K8N7BN) | the left and the right flipper button, common and normally open on J-PE2-FLIPPER, E-9 or E-10 and GND |
