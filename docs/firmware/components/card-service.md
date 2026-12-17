# Card service

The card service lets a computer on the USB cable list, read, write and delete the files of the SD card while the machine runs. The [machine config](config.md), the games and the log reach the Arcade and come back from it without taking the card out of the Teensy and without flashing another program.

## Transfer

Every command and every answer is a line that starts with `CARD`. A file travels to the card in chunks of up to 32 KB and comes back in chunks of 4 KB. The card takes a fixed time to close the file after every chunk it writes, so a larger chunk copies faster. A file going back is read from the card 32 KB at a time. Up to three of its chunks leave in one pass of the main loop, as many as the 16 KB of answers waiting for USB hold. Each chunk carries a CRC-32, the checksum that Python's `zlib.crc32()` computes. A chunk going to the card whose checksum does not match is sent again. A chunk coming back also names its place in the file, so a chunk lost on the way shows. A file coming back is taken up again from its last whole chunk where a chunk arrives damaged or out of place, or where the card fails a read.

| Command | Answer |
|---|---|
| `CARD HELLO <word>` | `CARD HELLO <word> READY <version> <debug or release>`, or `CARD HELLO <word> FAIL <reason>` while the card counts as failed |
| `CARD LIST <path>` | `CARD ENTRY <D or F> <bytes> <name>` for each entry of the directory, then `CARD END <entries>` |
| `CARD GET <path>` | `CARD SIZE <bytes>`, then `CARD DATA <bytes> <crc32> <place>` followed by the bytes for each chunk, then `CARD DONE <bytes>`. The place is the chunk's first byte in the file |
| `CARD GET <path><tab><from>` | The same answer with the chunks from byte `<from>` on |
| `CARD PUT <path> <bytes>` | `CARD OPEN`, or `CARD DONE 0` for an empty file |
| `CARD DATA <bytes> <crc32>`, followed by the bytes | `CARD OK <bytes so far>`, or `CARD DONE <bytes>` after the last chunk |
| `CARD MOVE <from><tab><to>` | `CARD MOVED` once the file has taken the place of the other |
| `CARD DELETE <path>` | `CARD DELETED` once the file, or the directory that held no entry, is gone |
| `CARD CHECK` | `CARD RESOURCE <OK, MISSING or OUTDATED> <path>` for each resource, then `CARD END <resources>` |
| `CARD RESTART` | `CARD RESTARTING`, and the restart 100 ms later |

A refused command, a failed write and 2 s without a byte inside a file each answer `CARD FAIL` with the reason.

## Resources

A resource is a file the firmware takes from the card, such as the boot film. [`firmware/card-resources.json`](../../../firmware/card-resources.json) lists each one with its path on the card and its source in the repository. Before every build, [`card-resources.py`](../../../firmware/tools/card-resources.py) writes the size and the CRC-32 of each source into a table the firmware carries. The build copies nothing onto the card.

At the start the service checks each resource's size before it takes any command. It warns where a resource is missing or has another size. A file of the same size with other bytes passes this check.

`CARD CHECK` reads each resource whole and compares its checksum with the table. It reads 32 KB in each pass of the main loop. The answer for the boot film takes seconds. A resource the card lacks is MISSING. One of another size or checksum is OUTDATED. The [Arcade](../../../tools/arcade/)'s Machine view and `uploadcard` copy exactly the MISSING and OUTDATED ones.

The machine config is a seed. The machine's screens and the Arcade write the card's copy. It therefore counts as OK wherever the card holds it. The repository's file goes only onto a card without one.

## Safety

The Arcade writes a file to `<path>.part` and moves it into place once it is whole, so a pulled card or cable leaves the old file standing. A config it writes keeps the one it replaces as `/config.yml.bak`.

While a game runs, the service refuses `PUT`, `MOVE` and `DELETE` on the game's directory, on anything inside it and on any directory that holds it. It refuses them on the [replay](../replays.md) the game writes in the same way. No file changes under a running game. Every other path, `CARD CHECK` and every read go on at the lowest priority of the [storage driver](../drivers/storage.md). The streams of sound and video come first. The sounds' ring buffers and the frames the video player reads ahead carry them through the card's longest stall.

A new config takes effect at the next start, which `CARD RESTART` brings. The service parses no YAML, so libyaml takes heap only at the start.

## Rejected alternative

The Teensy's USB type MTP lets the computer write the card's file system while the storage task writes it too. Either can then damage what the other wrote.

## Interface

[`components/card-service.h`](../../../firmware/src/components/card-service.h) holds `CardService`. It takes its commands and the bytes of a file from the [command input](../io/command-input.md). [`io/usb-card-link.h`](../../../firmware/src/io/usb-card-link.h) sends its answers over USB serial.
