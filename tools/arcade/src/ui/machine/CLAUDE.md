# The Machine view

The Machine view shows the real machine on the USB cable. Its rail takes the entries of the SETTINGS menu on the machine's display that the Arcade shows more of than the display does, in the display's order: STATUS and SERVICE. SETTINGS holds the machine config, and TOOLS what the display lacks. The link to the Teensy is the pill at the right of the top bar, in every view, and names the firmware's version once the pinball firmware answers. The storyboards behind this layout are the published Artifact "Arcade Storyboards".

## Building a page

A page is one file under `pages/`, registered in [`sections.ts`](sections.ts). Every page of the rail already has its file. A page still to be built shows `Placeholder` from `src/ui/Placeholder.tsx`, and building it replaces that file's body.

- **The Arcade rebuilds nothing the display already offers.** A page earns its place in the rail with what the display cannot show, such as live values, a curve or a log. A setting the display edits as well stays on the display.
- **The file keeps its name and its key.** The key in `sections.ts` is the page's address and its `data-section` in the rail. A page exports its component as the default export, or `sections.ts` maps the named export, as for Files.
- **A page stays inside its file and its folder.** Parts that only one page needs go into `pages/<Page>/` beside it. Code that two pages share goes into `src/model/` or `src/link/`, as the rest of the Arcade keeps it.
- **`works(link)` in `sections.ts` decides when the rail offers the page.** A page that does not work stays in the rail, grayed, and the view opens on the first page that works. A tool that reaches the machine grays out while nothing is connected: Files and Log files need the pinball firmware, the serial monitor any program. Another program on the Teensy grays out every page of the pinball firmware.
- **`badge()` puts a mark beside the page's name**, such as the count of sensors without thresholds. It is read on every draw of the rail, so it reads signals.
- **The pill owns the link.** A page adds no Connect, Restart or Disconnect of its own. It reads the link from [`connection.ts`](connection.ts).
- **A page shows controls and figures.** An explanation belongs in a code comment, not in the app.
- **Styles go into `src/styles.css`** under a comment naming the page, and take their colors from the tokens at its top.
- **Each page gets its tests** in `tests/machine-<key>.test.tsx`, against the fakes in `tests/fake-program.ts` and `tests/fake-port.ts`. `tests/machine.test.tsx` keeps the rail, the link and the pages that existed before the rail. The page's rows join the Arcade's tests in the same change.

## What `connection.ts` gives a page

| Name | Gives |
|---|---|
| `linkState` | The link in one word: `off`, `connecting`, `firmware`, `other`, `away` or `lent` |
| `connection` | The card service of the pinball firmware, once it answered: the files of the card, their copies and the restart, through `CardLink` in `src/link/card-link.ts` |
| `firmware` | The version and build the card service greeted with, such as `0.1.0 debug` |
| `run(text, work)` | One piece of work on the card at a time, with the status line under the rail. `progress(text)` updates that line while the work runs |
| `cardChanged` | Counts up after every finished piece of work, so a page reads the card again |
| `port`, `portLines`, `linesVersion`, `sendLine` | The open port whatever program runs, the lines that crossed it and a line sent back |
| `checker` | The firmware's config check in WebAssembly, where `npm run wasm` built it |
| `irLinesSeen` | Whether the program prints the live lines of ir-view. The Ball sensors page sets the recognizer that turns it on |

**A page that needs a value the firmware does not send yet** proposes the command in chat. The firmware's card service and `card-link.ts` change together, on an instruction, with tests on both sides. A page never parses the log for a value the firmware could answer.

## The pages

| Group | Page | Shows | From |
|---|---|---|---|
| STATUS | Devices | The tiles of the display's STATUS page with live values, and each device's lines from the log of this start. Becomes the page the view opens on once it is built, in `Machine.tsx` and in its test | A status command of the card service, and the log on the card |
| SERVICE | Ball sensors | The twelve IR channels live, with the four levels ir-view plots, and the calibration in place behind "Record all sensors": clear survey, the ball at each sensor, then `ir.channels` written and a restart | The pinball firmware's lines in ir-view's line format. A bench program printing the same lines unlocks the page |
| SERVICE | Calibrate touch | Starts the display's touch calibration and shows its result | A command of the card service |
| SERVICE | Lights adapter | The adapter's rating, which changes at the next start | The config or a command, as the firmware keeps the rating |
| SETTINGS | config.yml | The machine config in the editor, checked by the firmware's YAML tree | Built |
| TOOLS | Files | The raw files of the card | Built |
| TOOLS | Log files | Both log files of the card, split by the firmware's starts | Built |
| TOOLS | Firmware files | Each resource of `firmware/card-resources.json` with its state after the firmware's `CARD CHECK`, and the copy of the missing and outdated ones from the repository | Built |
| TOOLS | Serial monitor | Every line of the program on the Teensy, in and out, and a line sent back. The send field offers the firmware's commands from `src/link/port-commands.ts` while a line is typed, and names the typed command's values and what it does under the field. Works with any program | Built |

Calibrate touch and Lights adapter keep their place in the rail only where their page shows more than the display's row.

## Outside the rail

- **Games installs a game on the machine.** A game of the repository gets "Install on the machine", or "Update on the machine" where its `version` is higher than the one on the card. "Remove from the machine" and a game from the computer are still to be built. Files stays the raw view of every file.
- **The studio** has its own guide in [`../studio/CLAUDE.md`](../studio/CLAUDE.md).
