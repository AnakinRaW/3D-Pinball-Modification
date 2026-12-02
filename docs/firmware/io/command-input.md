# Command input

Several parts of the firmware take commands from a computer on the USB cable. The command input reads the USB port for all of them and passes each command to the right part. The parts therefore never read the port and never depend on each other.

## Lines

Every command is one line of text. Its first word names the part that serves it. The card service serves every line that begins with `CARD `. Each part registers its word at start-up.

The input reads the port in every pass of the main loop. It takes only the bytes that have already arrived, so the main loop never waits for the computer. As soon as a line is complete, the input passes it to the part that registered its first word.

Sometimes no part has registered the first word. This happens when a computer sends a command that an older firmware does not know. The input then answers with the line's first word followed by `FAIL unknown command`. This answer has the format of the parts' own failures, so the computer recognizes it.

A line can be longer than the input's buffer. The input passes such a line to no part. It answers with the line's first word followed by `FAIL the line is longer than` and the buffer's limit in bytes.

A part can still be busy with its previous command when its next line arrives. The input then keeps the line until the part is ready. Meanwhile it reads no further bytes, so they wait in the USB buffer. The computer normally waits for each answer before it sends the next command, so this case is rare.

## Files

A file arrives as raw bytes behind a command line, such as the chunk behind `CARD DATA`. Raw bytes can contain line breaks, so the input must not split them into lines. After each line, the input asks the part how many raw bytes it expects. It passes exactly that many bytes to the part. Afterwards it reads lines again.

One pass of the main loop passes at most twice what the Teensy's USB receive buffers hold. USB never brings more between two passes, so the cap costs no speed. A pass stays short even where a whole chunk waits at once.

## Answers

Every part sends its answers through `serialAnswer()` of the [debug output](../logging.md). An answer therefore always leaves whole and never mixes with a debug line.

## Interface

[`firmware/src/io/command-input.h`](../../../firmware/src/io/command-input.h) holds `CommandInput` and `CommandHandler`, the interface a part implements. [`io/usb-command-port.h`](../../../firmware/src/io/usb-command-port.h) connects the input to USB serial.
