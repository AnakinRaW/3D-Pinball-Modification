# Card service

The card service lets a computer on the USB cable list, read, write and delete the files of the SD card while the machine runs. The [machine config](config.md), the games and the log reach the Arcade and come back from it without taking the card out of the Teensy and without flashing another program.

## Transfer

Every command and every answer is a line that starts with `CARD`. A file travels in chunks of up to 4 KB. Each chunk carries its CRC-32, the checksum of Python's `zlib.crc32()`, and a chunk whose checksum does not match is sent again.

| Command | Answer |
|---|---|
| `CARD HELLO <word>` | `CARD HELLO <word> READY`, or `CARD HELLO <word> FAIL <reason>` while the card counts as failed |
| `CARD LIST <path>` | `CARD ENTRY <D or F> <bytes> <name>` for each entry of the directory, then `CARD END <entries>` |
| `CARD GET <path>` | `CARD SIZE <bytes>`, then `CARD DATA <bytes> <crc32>` followed by the bytes for each chunk, then `CARD DONE <bytes>` |
| `CARD PUT <path> <bytes>` | `CARD OPEN`, or `CARD DONE 0` for an empty file |
| `CARD DATA <bytes> <crc32>`, followed by the bytes | `CARD OK <bytes so far>`, or `CARD DONE <bytes>` after the last chunk |
| `CARD MOVE <from><tab><to>` | `CARD MOVED` once the file has taken the place of the other |
| `CARD DELETE <path>` | `CARD DELETED` once the file, or the directory that held no entry, is gone |
| `CARD RESTART` | `CARD RESTARTING`, and the restart 100 ms later |

A refused command, a failed write and 2 s without a byte inside a file each answer `CARD FAIL` with the reason.

## Safety

The Arcade writes a file to `<path>.part` and moves it into place once it is whole, so a pulled card or cable leaves the old file standing. A config it writes keeps the one it replaces as `/config.yml.bak`.

A running game refuses every write, so no file of the game changes under it. Reading goes on at the lowest priority of the [storage driver](../drivers/storage.md).

A new config takes effect at the next start, which `CARD RESTART` brings. The service parses no YAML, so libyaml takes its heap at the start alone.

## Rejected alternative

The Teensy's USB type MTP lets the computer write the card's file system while the storage task writes it too, and either can damage what the other wrote.

## Interface

[`components/card-service.h`](../../../firmware/src/components/card-service.h) holds `CardService`. [`io/usb-card-link.h`](../../../firmware/src/io/usb-card-link.h) connects it to USB serial.
