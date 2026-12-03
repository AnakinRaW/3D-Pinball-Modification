# Machine config

The machine config holds the settings that change without building and flashing the firmware again. It is the YAML file `/config.yml` on the memory card. A new card starts with [`firmware/src/resources/config.yml`](../../../firmware/src/resources/config.yml), which goes onto a card only where it holds no config. The card's copy is edited on the machine's screens, or in the Arcade's Machine view, which checks it with the config component's YAML tree and writes it onto the card over USB. Every value the hardware dictates stays in the code.

## Settings

The config is a hierarchical key-value store. A key is a path through the file, such as `servo.start_deg` or `ir.channels.0.order`. The part that uses a setting gives its key, its default and its range in that part's document.

A section may take names that the file chooses, such as the lamps of a playfield section under their names. The schema then holds one rule for every entry of that section, and one for every entry of a list. A key may hold a value or a list of values, as a lamp holds one LED or several.

Every key is defined in [`components/config.schema.json`](../../../firmware/src/components/config.schema.json). The build generates `components/config-keys.h` from the schema with [`firmware/tools/generate-config-keys.py`](../../../firmware/tools/generate-config-keys.py), so the header is not in the repository. The schema validates config files and provides editor completion. The firmware checks its config at start-up, and [`firmware/tools/config-schema.py`](../../../firmware/tools/config-schema.py) checks it before a card upload. Add a new key to the schema when its part is added.

A file that sets the larger adapter and keeps the other settings at their defaults reads:

```yaml
# The machine's settings. A key that is missing takes its default.
lighting:
  adapter_a: 6
audio:
  music_volume: 0.5
  effects_volume: 0.7
servo:
  start_deg: 0
  end_deg: 40
  speed_deg_s: 50
touch:
  left_edge: 327
  right_edge: 1
  top_edge: 3
  bottom_edge: 254
host:
  boot_film: true
```

## The file

The file's top holds sections, such as `servo:`. A section holds named entries. A list holds entries counted from 0. Each entry is a value, a section or a list.

The file takes 8 KB at most. The config keeps 512 entries at most, where every section, every list and every value counts as one. Their names and values take 8 KB at most. A key holds 16 names at most, such as the two of `servo.start_deg`.

An entry the tree cannot hold is left out with everything under it. A line in the [log](../logging.md) names its line and column in the file.

`YamlTree` in [`components/yaml-tree.h`](../../../firmware/src/components/yaml-tree.h) holds the file's tree, with the line and the column of every entry. Its user hands it its memory, so a game's file uses the same tree in the PSRAM.

## Reading

The config component reads the file once, in its `begin()`, with [libyaml](https://github.com/yaml/libyaml). A missing, empty, unreadable or oversized file leaves every setting at its default. In firmware, any YAML problem (including a duplicate name) or any value that violates the schema rejects the entire file: all settings take their defaults, and the log names the problem. libyaml takes 64 KB from the heap during `begin()` and gives them back before it returns.

A part reads a setting with `get(key, fallback, min, max)`. Some settings have no default. Those are read with `get(key, min, max)`, which returns no value until the file holds one. A number outside its range counts as the nearer end. A part walks a section of chosen names with `count()` and `name()`, and reads a text, such as a chain's letter, with `text()`. Reading never changes the tree.

The component writes a line to the log when a key with a default is missing, a value is no number, or a number lies outside its range.

A mutex guards the tree, so any task may read and write it. An interrupt may not, because it cannot wait for a mutex. A value an interrupt needs is therefore read beforehand and kept by its part.

## Writing

`set()` accepts only known numeric keys with values of the right type and within their schema range; an unknown key, a switch key, a fractional integer or an out-of-range value is refused without changing the tree. `remove()` takes a key out with everything under it. `save()` then writes the whole tree as the file. The [IR build step](../drivers/ir-sensing.md#build-step) writes its results this way.

The file `save()` writes holds every key of the tree, the ones no part reads included. A comment added to the file by hand does not survive a save.

`set()` changes a value at once for every later `get()`. A part that reads its settings only at start-up sees the change at its next start. `save()` keeps the change across a restart. A save that comes while the previous one is still being written is refused.

## Interface

[`components/config.h`](../../../firmware/src/components/config.h) holds `Config`.
