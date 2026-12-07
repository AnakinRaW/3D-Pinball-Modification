# Resources

`config.yml` here is the [machine config](../../../docs/firmware/components/config.md) a new memory card starts with. It goes onto the card as `/config.yml` only where the card has none, since the machine's screens and the Arcade write the card's copy.

`views/` holds the layouts of the host's screens, one file for each view of `host/views/`, named after it and in the folder of its group. The build embeds them in the flash through [`firmware/tools/view-layouts.py`](../../tools/view-layouts.py). The Arcade's Screens tab edits them.

[`firmware/card-resources.json`](../../card-resources.json) lists every file the firmware takes from the card, with its source in the repository. `python -m platformio run -t uploadcard` and the Arcade's Machine view copy the ones the firmware reports missing or outdated, through its [card service](../../../docs/firmware/components/card-service.md).
