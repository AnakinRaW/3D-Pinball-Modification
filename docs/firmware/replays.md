# Replays

The host records every game into a replay file on the SD card, which the [Arcade](../../tools/arcade/) plays back on the firmware's code. A game's outcome depends only on its setup, its events, their times and its seed, as [game files](game-files.md#time) sets out. [`replay-recorder.h`](../../firmware/src/host/replay-recorder.h) holds the recorder's interface.

## Format

A replay is a run file of the Arcade, `*.run.json`, with one JSON entry to a line in the order of this table. [`replay.schema.json`](../../firmware/src/host/replay.schema.json) defines the format for the firmware and the Arcade.

| Field | Holds |
|---|---|
| `format`, `version` | `"pinball-run"` and the format's version |
| `firmware` | The firmware's version, its kind of build and its commit, such as `0.1.0 release f1ac42a` |
| `config` | The machine config's text at the game's start |
| `game` | The game's id |
| `setup` | The picked choice of each option and the value of each setting, which a playback writes into the game's settings file before the game starts |
| `seed` | The seed the host drew from the processor's random number generator |
| `events` | The driver events and the game's records, in the order the host took them |
| `lengthUs` | The time from the game's start to its stop in µs |

A driver event stands as `{"at":…,"type":"solenoidHit","source":1,"payload":0}`, where `at` counts µs since the game's start. A record names its kind under `record` in place of `type`:

| Record | Fields | Written |
|---|---|---|
| `phase` | `phase`: `intro`, `play`, `post_game` or `stopped` | when the host moves the game into the phase |
| `score` | `player`, `score` | when a player's score changes |
| `lost` | `count` | when entries fit into the buffer again after it was full, or first in a replay whose game started before the recorder had listed its folder |
| `limit` | none | when the file has reached its size limit, as its last entry |
| `mode` | `mode`, `outcome`: `started`, `completed` or `failed` | when a mode other than the base mode starts or ends. Every end without the mode's completion is `failed`, the game's stop included |
| `ball` | `player`, `ball` | when a ball begins, with the ball counted from 1. An extra ball repeats the number |

## Writing during a game

The recorder writes while the game runs, so a power cut loses about the last second. The Arcade reads a cut file up to its last whole line. The entries go through the log's [card appender](logging.md) with a buffer of 64 KB in the PSRAM, at the [storage driver](drivers/storage.md)'s lowest priority. [ArduinoJson](https://arduinojson.org/) writes the JSON from a fixed buffer, so no line reaches the heap.

## Files

The replays lie in `/replays`, such as `/replays/free-play-000042.run.json`. One number runs across all games and gives the order of play, since the machine has no clock.

`/replays` keeps the newest 100 replays. A file stops at 32 MB with a `limit` record while the game goes on.

The [card service](components/card-service.md) lists, fetches and deletes replays. It refuses changes to the replay the running game writes.

## Following a game

The Arcade follows the running game from the moment it joins, through the [replay watch](../../firmware/src/host/replay-watch.h) on USB. The game so far comes from the replay on the card, which the Arcade plays to its end within a fraction of a second for each minute of play. Each further entry then arrives as a line, and the simulated machine plays it a little behind the machine. The replay file carries the game's state, so the firmware keeps no copy of it for the Arcade.

## Setting

`host.replays` turns the recorder off, from the host's Settings page. The replays on the card stay.

## Known limitations

- A replay holds only what the sensors saw.
- A game runs live in the Arcade only while its replay is written, so neither a machine without a card nor `host.replays` turned off offers it.
- The stream test that sized the sounds' ring buffers wrote the log alone. A run with a replay written beside it would confirm the margin for two writes a second.
