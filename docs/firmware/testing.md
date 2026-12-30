# Testing

Each test runs where the code it checks can run. Code that touches no register runs on the computer. Code that drives hardware runs on the Teensy at the bench. A test that needs the coils and a ball runs on the assembled machine.

A test on the Teensy judges what it can from inside the firmware and prints its result. A person carries out only the steps the firmware cannot, such as moving a ball. A person also answers what only a person can see or hear.

## Test programs

Each section below is one test program. Its tests run in the order of its table. The programs run in the order of the sections, since a test relies on the sections above it. A test is named by its program and its row, such as `solenoid.pull-length`. Where a row links a figure, the test takes the figure from the firmware's constant.

A `computer` test builds from `firmware/tests/test_<program>` in the `computer` environment. Code that touches no register is kept apart from code that does, so that it builds there. Fakes stand in for the hardware and for the drivers below the code under test. A fake has the interface of the part it replaces, records every call it gets and answers as its test sets it up.

Every other test is part of the test image `firmware/tests/teensy`, one firmware that holds the Teensy tests of every program in `src/<program>`. The image adds the counters and hooks its tests read, which the normal build lacks. It runs its tests in a FreeRTOS task, as the firmware runs its main loop.

The runner `firmware/tools/teensy-tests.py` flashes the image once and sends it the tests one at a time over USB serial. The Teensy restarts before each program, so every program starts from power-up. Every check is a condition in the test's code. The runner reads only the result lines. A quick run, the default, shortens every duration a row states to a few seconds. `--soak` takes the durations as stated, with the same checks. `--bench` adds the `bench` tests, which need a person at the bench.

A row counts as covered once the code holds a test of its name that runs where the row says: `test<Row>` in its computer test, such as `testOldestFirst` for `oldest-first`, or `{"<program>.<row>", RunsOn::...}` in its program's folder of the image. `firmware/tools/test-coverage.py` counts the covered rows in CI and fails the run where the code and this document disagree.

A program that has a computer test folder needs a test for each of its `computer` rows. A row that describes code still to be written is marked `computer, planned` in its Runs on column and only counts against the coverage, as do the rows of a program without a computer test folder. The mark comes off with the test, since a planned row that has a test fails the run as well.

## Where a test runs

| Runs on | Setup |
|---|---|
| `computer` | The computer alone |
| `Teensy` | The [bench](#bench). The program carries out every step and judges every check, so nobody needs to be there |
| `bench` | The [bench](#bench), with a person who carries out the `DO` steps and answers the `ASK` questions |
| `machine` | The assembled machine with its coils connected and a ball on the playfield, with a person as on the bench |

## Results

The test image prints its run to the serial port in these lines:

| Line | Meaning |
|---|---|
| `RUN <test>` | The test begins |
| `DO <test> <step>` | A person carries out the step. The test waits until it sees the step done, and fails when it does not see it in time |
| `ASK <test> <question>` | A person answers `y` or `n` over the serial port |
| `CHECK <test> <tag> <count>` | The runner checks the debug lines of the tag that the test sent, numbered from 0, and answers `checked <good> <total> <lost>`: the lines that came whole and in order, every line of the tag, and the lines and notes the debug output's loss notices state |
| `FRAMES <test> <count>` | The runner plays a computer with the live lights: it sends `LIGHTS LIVE`, then the count of numbered frames as fast as it can, then nothing more |
| `PASS <test>` | The test has passed |
| `FAIL <test> <seen> expected <wanted>` | The test has failed, with what it saw and what it expected |
| `SKIP <test> <reason>` | The test could not run, such as for a part that is not connected or a question nobody answered |
| `END <passed> <failed> <skipped>` | The image has run every test the command named |
| `RESTART <test>` | The test restarts the Teensy and goes on after `resume` |
| `TEST <test> <runs on> <quick s> <soak s>` | The image holds the test. It ends within the seconds given for a quick and for a soak run |
| `READY <count>` | The list of tests has ended. The count gives the tests run since the start |
| `BLANK` | The display is set up and black |
| `CRASH <text>` | One line of the crash report that a crash left before the restart |
| `ERROR <text>` | A command or a test broke these rules, such as a test that reported twice |

The image takes these commands, one to a line:

| Command | Effect |
|---|---|
| `list` | A `TEST` line for every test, then `READY` |
| `run <pattern> [soak]` | Runs every test whose name matches the pattern, in the order of this document, then prints `END`. A `*` stands for any text. Several patterns may follow `run` |
| `resume <test> [soak]` | Runs the part of the test that follows its restart, then prints `END` |
| `reset` | Restarts the Teensy |
| `blank` | Sets the display up, which leaves it black, then prints `BLANK`. It counts as a test run, so the runner restarts the Teensy before the next run |

The image keeps no state across a restart, except that a test may keep an expected crash report for its resume half. Other crash reports are printed as `CRASH` lines when the host opens the port. The runner sends `resume` after a `RESTART` line. A restart can leave a stripe of stray bytes on the display, which stays awake through it. The runner therefore restarts the image after its last test and sends `blank`.

The runner fails a test that prints `FAIL` or `ERROR`. It also fails a test that runs past its time from the `TEST` line, and a test during which the serial port goes away without a `RESTART`. A crash report after such a loss marks the failure as a crash. A test past its time stops the run, since the image no longer answers. The time a person takes to answer an `ASK` line does not count toward the test's time. The runner exits with 0 when every test passed or skipped, and with 1 otherwise.

A computer test reports through its test framework, and its run fails when a single check fails.

## Bench

The bench is the Teensy on USB with the boards of the subsystems under test, the boards on a 5 V bench supply, and the [test card](#test-card) in. The coils stay disconnected, so a pull shows only on its trigger pin. These boards are wired differently on the bench:

| Board | On the bench |
|---|---|
| Solenoid coil board | The Teensy's GND is joined with the board's GND, as its [supply](../parts/solenoid/design.md#supply) requires with the Teensy on USB |
| Servo board | The Teensy's GND is joined with the board's GND, as its [supply](../parts/servo/design.md#supply) requires |
| Lighting boards | The Teensy's GND is joined with each board's GND, as their [supply](../parts/lighting/design.md#supply) requires |
| IR board | It runs from its D24V5F3 on the bench supply, or from the Teensy's 3V3 pin while everything that pin feeds stays within the pin's [rating](../research/teensy-4.1.md#power) |

## Test card

The card is of Class A1 or A2. It is formatted FAT32 with 32 KB clusters and holds two games, `/games/a/` and `/games/b/`, and nothing else. The test programs carry two test games with those ids, which print every call the host makes to them. Each game's directory holds these files:

| File | Content |
|---|---|
| `audio/music.wav` | music of at least a minute, in the [audio driver's format](drivers/audio.md#audio-files) |
| `audio/1.wav` to `audio/4.wav` | short effects in the same format, one for each channel |
| `settings` | a small settings file one driver reads in its `begin()` |

The programs `sounds`, `screen` and `video-player` write their sounds, pictures and videos into `/games/tests/` themselves.

## Core

### Clock

The program `clock` checks the [time measurement](general-design.md#time-measurement).

| Test | Runs on | Steps | Passes when |
|---|---|---|---|
| `wrap` | computer | Compare times on both sides of the wrap of `nowUs()` with `before()`, `elapsedUs()` and `elapsedMs()` | Every answer equals the one the same span gives away from the wrap |
| `rate` | Teensy | Read `nowUs()` and the processor's cycle counter side by side for a minute | The two agree to within the time the reads take |

### Task lock

The program `task-lock` checks the lock that keeps the other tasks out of a short piece of code, [`core/task-lock.h`](../../firmware/src/core/task-lock.h).

| Test | Runs on | Steps | Passes when |
|---|---|---|---|
| `exclusive` | Teensy | Let the test task and a task above its priority count one counter up for two seconds each, by reading it, pausing and writing it back. Run once without the lock and once with it | Without the lock some counts get lost. With the lock none get lost |

### Debug output

The program `debug-output` checks the [debug output](logging.md#debug-output) and the form of a [line](logging.md#lines).

| Test | Runs on | Steps | Passes when |
|---|---|---|---|
| `format` | computer | Write lines whose text ends in one line break, in none and in two | Each line starts with the milliseconds since the start and the letter `D` and ends in exactly one line break |
| `cut` | computer | Write a line twice as long as the longest line | It is cut to the longest line and ends in `...` |
| `full` | computer | Write lines until the buffer is full, then one more and one twice as long | Each new line takes the place of as many of the oldest lines as it needs. The lines between come out intact, followed by a notice of how many lines were dropped |
| `half-sent` | computer | Fill the buffer, send part of the oldest line, then write one more | The rest of the begun line goes first, then as many whole lines as the new one needs. The new line comes out whole |
| `interrupt` | computer | Write a line while posing as an interrupt | The line is dropped, and the next send states it in a notice. The lock is never taken |
| `room` | computer | Send with USB serial taking no bytes, then ten, then any number | `sendDebugLog()` hands over no more than USB serial takes. The next call goes on where the last stopped |
| `answers` | computer | Begin a line, add two answers with a body, then send. Add an answer larger than the room left, and one while posing as an interrupt | The begun line ends first, both answers follow whole and in order, then the waiting line. The large answer and the interrupt's are refused, and no line counts as lost |
| `send-time` | Teensy | Write a burst of 300 lines into a debug output and send them while the runner reads | Every line leaves. No call of `send()` takes a millisecond |
| `interrupt-line` | Teensy | Add a line to a debug output from an `IntervalTimer` 100 times | The output drops and counts all 100 lines |
| `round-trip` | Teensy | Write 200 numbered lines through `DEBUG_LOG()` and let the runner check what arrives over USB | The runner counts all 200 lines, each whole and in its order |

### Debug trace

The program `debug-trace` checks the [debug trace](logging.md#debug-output), which notes events from interrupts.

| Test | Runs on | Steps | Passes when |
|---|---|---|---|
| `order` | computer | Note two events with their times, then note and take one at a time past the end of the records | Every note comes out in the order it was noted, with its label, its numbers and its time |
| `full` | computer | Note one event more than the trace holds, take one and note again | The extra note is refused and counted. The note after the take fits |
| `lost` | computer | Note two events more than the trace holds, then take every note | The kept notes come first, then a notice of the two lost notes |
| `format` | computer | Turn a note into a line | The line holds the time, `D trace`, the label, both numbers and the note's time in microseconds |
| `from-interrupts` | Teensy | Note numbered events from two interrupts of different priorities for two seconds while the test task takes them | Every note arrives once and whole, each interrupt's notes in their order. None is lost |
| `round-trip` | Teensy | Note 100 numbered events with `DEBUG_TRACE()` from an `IntervalTimer` and let the runner check the debug lines that arrive over USB | The runner counts all 100 lines, each whole and in its order |
| `lost-notice` | Teensy | Note 300 numbered events with `DEBUG_TRACE()` while nothing sends, then let the runner check the debug lines | The runner counts the first 256 notes, each whole and in its order, and a notice of 44 lost notes |

### Ring

The program `ring` checks the ring that the debug output and the card appender keep their lines in and that each queue of the [event queue](input-handling.md) keeps its events in.

| Test | Runs on | Steps | Passes when |
|---|---|---|---|
| `wrap` | computer | Append records of bytes that run past the end of the buffer and read them back | They come back in order, the piece up to the buffer's end first and the rest after it |
| `whole-or-nothing` | computer | Append a record larger than the free space | It is refused. The ring keeps what it held |
| `power-of-two` | computer | Make rings of 1000 bytes, of 0 bytes and of no buffer | The first holds 512 bytes, the others refuse every record |
| `elements` | computer | Append records of several structs to a ring of 8, the second running past the end, and read them back | `size()`, `used()` and `peek()` count structs. Every struct comes back whole and in order, the second record in two pieces |
| `begin` | computer | Append to a ring made without a buffer, then give it a buffer of 6 with `begin()`, append, and call `begin()` again | The first record is refused. The ring holds 4 elements, and the second `begin()` leaves it empty with both counts at 0 |

### Card appender

The program `card-appender` checks the [card appender](../../firmware/src/io/card-appender.h) on fake files whose writes run until the test ends them, and once on the card through the storage driver.

| Test | Runs on | Steps | Passes when |
|---|---|---|---|
| `period` | computer | Append records and let the time run to a second | Nothing is written before the second, then one write takes every record |
| `half-full` | computer | Fill the buffer to half | The write starts at once |
| `flush` | computer | Append a record and call `flush()` | The next `update()` writes it |
| `retry` | computer | Let a write fail, then fill half the buffer and call `flush()` | The next write waits a second and takes the failed write's records to the same place, with the new ones behind them |
| `start` | computer | Append to one file, `start()` a second, append and `start()` a third at once | The first file gets the records before the start. The second is started anew with the rest. The third start is refused until the second has its records |
| `lost` | computer | Append records past the free space | Each is refused and counted. `takeLost()` gives the count once |
| `no-file` | computer | Append before any file, then `start()` one and append | The first record is refused and counted, the next starts the file anew |
| `wrap` | computer | Append records that run past the end of the buffer and let a second pass | They reach the card in two writes, the second right after the first |
| `card-retry` | Teensy | Give the appender a file on the card that is shorter than it believes, append a record, then lengthen the file | The first write fails and keeps the record. A second later the record reaches the card at the place the failed write would have taken, and none is lost |

### Command input

The program `command-input` checks the [command input](io/command-input.md) on a port in memory, with one part registered for `CARD ` and one for `IR `.

| Test | Runs on | Steps | Passes when |
|---|---|---|---|
| `route` | computer | Send lines for both parts, one with a carriage return before its line break | Each part gets its lines whole and in order, without their line ends, and a pass hands over one line |
| `unknown` | computer | Send a line no prefix starts, `CARD` without its space, empty lines and a line whose first word is longer than `WORD_BYTES` | Each unknown line is answered by its first word and `FAIL unknown command`, the long word cut to `WORD_BYTES`. The empty lines get no answer, and no part gets a line |
| `too-long` | computer | Send the longest line the buffer holds, then a line one byte longer and a line behind it | The longest line reaches its part. The longer one reaches none and is answered by `CARD FAIL the line is longer than` and the limit. The line behind it arrives whole |
| `bytes` | computer | Let a part wait for bytes that hold line breaks, then for bytes that arrive one at a time and over several passes, then for more bytes than one pass passes, all waiting at once | The part gets exactly the bytes it waits for, line breaks included, and the lines behind them reach their parts as lines. One pass passes `PASS_BYTES` at most |
| `hold` | computer | Send a line for a part that is not ready and a line for the other part behind it, then let the first part be ready | Nothing behind the held line is read. Once the part is ready, it gets its line, and the other part gets its line after it |
| `no-room` | computer | Send an unknown line and a line behind it while the port takes no answer, then give it room | No byte behind the unknown line is read while its answer waits. The answer leaves once, and the line behind it reaches its part |
| `table` | computer | Register an empty prefix, a missing one, a prefix twice, one that starts another, one that another starts, and one past `HANDLERS` | Each of them is refused, the parts registered before keep their lines, and a line for the refused prefix is answered as unknown |

### Priority list

The program `priority-list` checks the [priority list](general-design.md#priority-lists).

| Test | Runs on | Steps | Passes when |
|---|---|---|---|
| `order` | computer | Put entries of three priorities into a list, two of them at equal priority | The list holds them highest first, the later of the two equal ones above the earlier |
| `full` | computer | Put one entry more into a list than it has room for | `insert()` refuses the extra entry, and the list keeps the others in their order |
| `remove` | computer | Remove the top entry and one from the middle, then put two new ones in, while holding pointers to the entries that stay | The others keep their order, and each pointer still reaches its entry |

### LED color encoder

The program `ws2812-color-encoder` checks the encoding the [lighting driver](drivers/lighting.md#how-a-frame-goes-out) sends its bits with.

| Test | Runs on | Steps | Passes when |
|---|---|---|---|
| `symbols` | computer | Read the highs, the lows and the length of a 0 and a 1 | Each lies inside the windows of the older WS2812B revision and of the WS2812B-2020 datasheet |
| `order` | computer | Encode one LED and decode its words | The LED goes out green, red, blue, each most significant bit first |
| `lanes` | computer | Encode two LEDs into one lane of three alternating lanes | The words land every third word, and the other lanes' words stay |
| `padding` | computer | Encode fewer LEDs than the lane holds, then more | Zero words follow the last LED, and an LED that does not fit whole stays out |
| `scale` | computer | Encode colors at a brightness under full | Every color is scaled as FastLED's `scale8()` scales it |

### Current ramp

The program `current-ramp` checks the ramp by which the [lighting driver](drivers/lighting.md) spreads a rise of the lights' current over several frames.

| Test | Runs on | Steps | Passes when |
|---|---|---|---|
| `rise` | computer | Ask a ramp of three frames for its limit after a dark frame and after a frame between dark and the cap | Each limit lies a third of the cap, rounded down, above the last frame's draw |
| `fall` | computer | Send a dark frame after a frame at the cap | The dark frame goes out at its draw, and the next limit rises from there |
| `three-frames` | computer | Send frames that ask for the cap, starting from dark | The first two rise by a third of the cap each, and the third reaches the cap |
| `cap` | computer | Ask for the limit after a draw at the cap, above it, at the top of the range and just under it | Each limit is the cap |
| `one-frame` | computer | Make ramps of 0 and 1 frames | Each allows the cap at once |

### Event queue

The program `event-queue` checks the [event queue](input-handling.md).

| Test | Runs on | Steps | Passes when |
|---|---|---|---|
| `oldest-first` | computer | Publish into several queues in turn, each queue in time order | `read()` gives every event once, oldest first across all queues |
| `across-wrap` | computer | Do the same with times on both sides of the wrap of `nowUs()` | The order holds across the wrap |
| `full` | computer | Publish into a queue until it is full, and once more | The last publish returns false and counts in `dropped()`, and the queued events come out unchanged |
| `drop-warning` | computer | Let a queue drop two events, then read twice with a log begun | The log holds one warning that names the queue and the two dropped events |
| `payload` | computer | Publish an event of every type with `publish<Tag>()` | `payload<Tag>()` gives every payload back unchanged |
| `refused` | computer | Attach a depth of three, a depth of zero and no storage, then queues until every one is taken, and one more. Publish through each refused queue | `attach()` returns false for each refusal, and the queue it points at drops the event and counts it in `dropped()` |
| `from-interrupts` | Teensy | Publish numbered events from two interrupts of different priorities for ten minutes while the main loop reads | Every event arrives once and whole, and each queue's events arrive in their order, while `dropped()` stays 0 |

### Driver tick

The program `driver-tick` checks the [driver tick](driver-design.md#driver-intervaltimer). Its `computer` tests step a fake `IntervalTimer` one tick at a time.

| Test | Runs on | Steps | Passes when |
|---|---|---|---|
| `due` | computer | Attach callbacks with periods of one, two and twenty ticks and step forty ticks | Each callback runs on exactly the ticks its period gives |
| `refused` | computer | Attach a period of no ticks, of half a tick and of one and a half ticks, then callbacks until every slot is taken, and one more | `attach()` returns false for each refusal, and the attached callbacks run on the next tick |
| `timer-start` | computer | Attach two callbacks | The first `attach()` starts the timer with the tick's period and priority, and the second leaves it as it is |
| `no-timer` | computer | Let the fake timer refuse to start, then let it start | The first `attach()` returns false and keeps no callback, and the second starts the timer |
| `periods` | Teensy | Attach callbacks with periods of one, two and twenty ticks and let them run for a minute | Each callback runs as often as its period gives, and every run lies a whole number of ticks after the one before |
| `refusals` | Teensy | Attach a period that is no multiple of the tick, then callbacks until every slot is taken, and one more | `attach()` returns false for the odd period and for the extra callback, and the attached callbacks keep running |

### Device monitor

The program `device-monitor` checks the [device monitor](error-handling.md#device-faults) on fake fault sources.

| Test | Runs on | Steps | Passes when |
|---|---|---|---|
| `changes` | computer | Let the fake sources report parts failing and recovering, with error codes | Each change gives one `DEVICE_FAILED` with the device, the part and the code, or one `DEVICE_RECOVERED`, and an unchanged answer gives nothing |
| `full-queue` | computer | Let parts fail while the monitor's queue is full, then empty it | Each part is reported at the first check after the queue has room |
| `source` | computer | Pack the source of every device and part | `faultDevice()` and `faultPart()` give back what `faultSource()` packed |
| `watches` | computer | Ask for a device before and after its source is watched, and for a device without one | Only the watched device counts as watched, and only once its source is |
| `left-out` | computer | Leave two devices out, then ask for them and for another | Only the two count as lacking |
| `log-line` | computer | Hand `logFault()` a `DEVICE_FAILED`, a `DEVICE_RECOVERED` and a touch event with a log begun | The log holds a warning that names the device, the part and the error code, and a line of the level INFO that names the recovered part. The touch event writes nothing |

### PSRAM

The program `psram` checks the [PSRAM](../parts/psram/design.md) on the Teensy's underside.

| Test | Runs on | Steps | Passes when |
|---|---|---|---|
| `found` | Teensy | Read `external_psram_size`, which Teensyduino sets at start-up | It equals the [chip's size](../parts/psram/design.md#chip) in MB |
| `card` | Teensy | Read `background.img` through the [storage driver](drivers/storage.md) into the PSRAM, once straight and once at an address off the 32-byte steps | Both copies equal the file |
| `patterns` | Teensy | Send the waiting debug lines, then write fixed patterns and a pseudo-random sequence into the whole PSRAM and read each back, as [PJRC's memory test](https://github.com/PaulStoffregen/teensy41_psram_memtest) does | Every byte reads back as written |

## Drivers

### Storage

The program `storage` checks the [storage driver](drivers/storage.md) against its [use cases](drivers/storage.md#requirements-and-use-cases).

| Test | Runs on | Steps | Passes when |
|---|---|---|---|
| `service-order` | computer | Queue reads of each priority in mixed order | A higher priority goes before a lower one, each priority in the order its requests came |
| `busy` | computer | Start a second operation on a request that is still pending | Both requests fail, and the request starts afresh once it has ended |
| `long-path` | computer | Open a file whose path is longer than the [driver allows](drivers/storage.md#files), and one of the longest length | Every request on the first fails at once, and the second works |
| `read-ends` | computer | Read across the end of a file, at its end and from a missing file | The read stops at the end. The other two bring 0 bytes and succeed |
| `past-end` | computer | Start a write past the end of a file, then one at its end | The first fails without counting as a card error and leaves the file, the second appends |
| `open-files` | computer | Read one file more than the driver keeps open, then write a file it read | The file used longest ago is closed, and the write opens its file anew for writing |
| `card-errors` | computer | Let transfers fail, one at a time and three in a row, and let the card vanish | One error starts the card anew. Three in a row, or a card that does not come back, make it count as failed, and every request then fails at once |
| `recover` | computer | Let a failed card answer again, first as another card, then as the same | Another card stays unused, the same card works again |
| `refused` | computer | Start requests as a caller that may not start one, and before the mount | Each fails at once, and a pending request stays as it is |
| `wait-ends` | computer | Wait for requests, let one go out of scope while pending, and wait where waiting is refused | `wait()` and the destructor return once the request has ended. The refused `wait()` returns false at once |
| `cache-path` | computer | Ask for reads into RAM1 and into cached memory on and off cache lines | Only RAM1 and whole cache lines at a sector of the file take the bytes straight |
| `card-file` | computer | Let the card appender write through the storage driver's file, once with a failing card | The records reach the file, and the failed write keeps them |
| `list` | computer | List a directory from its first entry, from its second into a buffer for one line, past its last, and list a path that names no directory | Each listing brings whole lines from the entry it starts at, the one past the end brings none and succeeds, and the last fails |
| `move` | computer | Move a file over another while both are open, then move a missing file and move to a path too long | The file takes the other's place after both slots closed and reads at its new path. The last two fail |
| `remove` | computer | Remove a file while it is open, then the same path again, then a directory that holds a file | The file goes after its slot closed. The last two fail, and the directory keeps its file |
| `mount` | Teensy | Start with the card in | `begin()` returns true, and the card is not reported failed |
| `round-trip` | Teensy | Write a file, read it back, rewrite it shorter, read it again and append | Each read brings what was written last, and `fileSize()` follows |
| `missing` | Teensy | Read a file the card does not hold, then write one into a directory the card does not hold | The read brings 0 bytes, and the write creates the directory and the file |
| `order` | Teensy | Start a write, then a read of the same place before the write has ended | The read brings the new data |
| `scope-end` | Teensy | Let a request go out of scope while it is pending | Its destructor returns once the request has ended, and nothing writes into its buffer afterwards |
| `interrupts` | Teensy | Start a request from an interrupt more urgent than the [limit](general-design.md#interrupts), then one from the limit that calls `wait()` | The urgent request fails at once. The other is pending, its `wait()` returns false at once, and it ends normally |
| `loop-runs` | Teensy | Write a file of several megabytes and read it back while the test task polls like the main loop | No pass lasts as long as a driver tick |
| `yield` | Teensy | Call `yield()` from the test task and from an interrupt while a large read runs | Each call returns at once, and the read ends normally |
| `cached-reads` | Teensy | Read into RAM2 and the PSRAM, on cache lines and off them | Each read brings the right bytes, and the bytes around the buffer stay unchanged |
| `list-move` | Teensy | Write two files into a directory, one with a space in its name, list it, then move one over a third | The listing names both files with their sizes, the moved file reads at its new path, and its old path reads empty |
| `remove-dir` | Teensy | Write a file into a new directory, remove the directory, then the file, then the directory again | The first removal fails while the file lies in the directory, the other two work, and the directory is gone |
| `folder-reads` | Teensy | Write more files into a directory than the driver keeps open, list it in two parts and read every file twice. Read one by its name in upper case after a file of another directory, remove one and write it anew, and read a name the directory lacks | Every read brings the text written last, and the missing name reads empty |
| `stack` | Teensy | Read how much of its stack the storage task has used after the tests above | A quarter of the stack stays untouched |
| `no-card` | bench | Pull the card, let the Teensy restart without it, write a log line, then put the card back | `begin()` returns within a tenth of a second, every request fails at once, and the card is reported failed. The log does not begin, and the line is lost at once and counted |
| `readable` | bench | Put the card into the computer after the other tests | The computer's disk check finds no error |

### File channel

The program `file-channel` checks the [file channel](file-channel.md). Its computer tests read from a fake card that ends each read when the test lets it.

| Test | Runs on | Steps | Passes when |
|---|---|---|---|
| `whole-file` | computer | Read files of several sizes through rings of several chunk sizes | `take()` gives every byte once and in order, and `ended()` turns true after the last |
| `from-byte` | computer | Start a file at a byte inside it | The first byte taken is that byte |
| `loop` | computer | Read a file with `loop` set several times past its end | The bytes run on from the file's first byte after its last, with nothing missing or doubled |
| `slow-card` | computer | Hold the reads back while `take()` asks for more | `take()` gives fewer bytes and later the rest, with nothing missing or doubled |
| `restart` | computer | Start a new file while a read of the old one is on its way, then let that read end | No byte of the old file comes out |
| `stop` | computer | Call `stop()` while a read is on its way, then let it end | `take()` gives nothing, and `ended()` is true |
| `failed-read` | computer | Let a read fail partway through a file, then start a file that runs out | The bytes before the failed read come out, `ended()` turns true after them, and `failed()` is true. The file that runs out ends with `failed()` false |
| `skip` | computer | Take bytes with `to` set to `nullptr` | The bytes are skipped, and the next `take()` goes on behind them |
| `nothing` | computer | Start a file the card does not hold, and leave another channel unstarted | `ended()` is true at once for both |
| `high-first` | Teensy | Queue normal reads, then read through a channel of high priority | The channel's read ends before every normal read that had not started |

### Solenoids

The program `solenoid` checks the [solenoid driver](drivers/solenoid.md).

| Test | Runs on | Steps | Passes when |
|---|---|---|---|
| `begin-fails` | computer | Begin with the driver tick full, then with the event queue full | `begin()` returns false, every trigger pin is an output driven low, no coil switches on, and every later call answers with false or empty data |
| `tick-stuck` | computer | Begin with a driver tick that never runs | Coil 0 alone switches on, and `begin()` switches it off once it has been on for the longest pull plus the [overdue margin](drivers/solenoid.md#solenoid-protection). `begin()` returns false, and no coil fires afterwards |
| `at-start` | computer | Begin with one contact closed | Every trigger pin is written low first. Every coil pulls once, in order and never two at once, each pull followed by its cool-down. The sense pins are inputs with hysteresis and an interrupt on both edges, a closing fires nothing, and the closed contact fails one [fault time](drivers/solenoid.md#device-faults) after `begin()` |
| `pull-limit` | computer | Fire every coil at four points of the driver tick's period, with the default pull time, with pull times past both ends of the [range](drivers/solenoid.md#config) and with one inside it | Every pull ends no later than its pull time and at most one tick period earlier. A pull time past an end pulls as that end |
| `rearm` | computer | Call `fire()` during a pull, during its cool-down up to its last microsecond, and right after it | `fire()` returns false during the pull and the cool-down, and true after |
| `overdue` | computer | Hold the driver tick back while a coil pulls, then let it run | `overdue()` names that coil from the longest pull plus the overdue margin on and not before, and is 0 once the tick has ended the pull |
| `contact-hit` | computer | Arm the contacts and close each one | Each closing fires its coil and gives one `SOLENOID_HIT` with its number and the time of the closing. The opening gives none |
| `sense-pull` | computer | Arm the contacts, switch each sense line's pull up, down and off, then ask a line past the last and a driver that has not begun | The pull-up reads as a ball on the contact, which fires its coil and gives one `SOLENOID_HIT`, the pull-down as none, and every line keeps its hysteresis and its interrupt. The line past the last and the driver that has not begun refuse |
| `contact-held` | computer | Let a contact bounce and stay closed, open it for exactly the cool-down, then close a contact whose coil still cools down | The bouncing contact fires once, the closing after the full opening fires again, and the closing during the cool-down fires nothing and gives no hit |
| `contact-disarmed` | computer | Disarm the contacts, close each one, then call `fire()` for every coil | The contacts fire nothing and give no hit, and every `fire()` pulls |
| `contact-fault` | computer | Keep a contact closed for just under the fault time with a bounce in between, then for the fault time, then open it | The solenoid fails only once its contact has stayed closed for the fault time since the bounce, with code 0, and works again once open |
| `wrap` | computer | Run a pull, a cool-down and the fault time across the wrap of `nowUs()` | All three give the answers they give away from the wrap |
| `bad-index` | computer | Call `fire()` and `ballOn()` with a coil and a solenoid past the last | Both return false, and no coil switches on |
| `settings` | computer | Configure pull times below, above and inside the [range](drivers/solenoid.md#config), then arm and disarm the contacts | `pullMs()` gives each pull time held inside the range and 0 for a coil past the last, and `isArmed()` gives what `arm()` set last |
| `pull-count` | computer | Fire a coil, call `fire()` again during its pull, then close an armed contact | `pulls()` counts the start-up pull, one for the fire, none for the refused call and one for the contact's coil, leaves the other coils alone and gives 0 for a coil past the last |
| `second-driver` | computer | Begin a second driver while the first holds the pins | Its `begin()` returns false and writes no pin, every call answers with false or empty data, and the first driver keeps firing |
| `warnings` | computer | Begin a log, then run the rows above | Each reason `begin()` returned false for and each pull time outside its [range](drivers/solenoid.md#config) stands in the log as a warning of the solenoids. A pull time inside its range gives none |
| `pins` | Teensy | Begin the driver | Every trigger pin is an output driven low. Every sense pin's pad has hysteresis without pull-up or keeper, its interrupt is enabled on both edges, and `ballOn()` follows the pin |
| `pull-length` | Teensy | Fire every coil many times | Every pull lasts as long as the [protection rules](drivers/solenoid.md#solenoid-protection) allow, read back from the trigger pin |
| `cool-down` | Teensy | Call `fire()` during a pull, during the cool-down and right after it | `fire()` returns false during the pull and the cool-down, and true after |
| `hit` | bench | Arm the contacts, close each sensed solenoid's contact and answer whether its coil kicked | Each contact fires its coil once, the person sees each kick, and each gives one `SOLENOID_HIT` with its number |
| `held` | bench | Hold a contact closed, open it, and close it again several times | The held contact fires once, and every later pull follows an opening at least as long as the cool-down |
| `disarmed` | bench | Disarm the contacts, close each one, then call `fire()` for the scoop and answer whether it kicked | The contacts fire nothing and publish nothing, and `fire()` still pulls, which the person sees as the scoop's kick |
| `failed` | bench | Hold a contact closed for longer than the [fault time](drivers/solenoid.md#device-faults), then open it | The solenoid is reported failed, and recovered once the contact is open |
| `power-on` | machine | Switch the machine on | Every coil pulls once, one after another |
| `play-only` | machine | Shoot a ball at the bumpers before a game, during its Play phase and after it | The bumpers fire only during Play |

### LED output

The program `ws2812-flexio2` checks the [FlexIO2 output](drivers/lighting.md#how-a-frame-goes-out) the lighting driver sends its frames through. It needs no wiring.

| Test | Runs on | Steps | Passes when |
|---|---|---|---|
| `wave` | Teensy | Send one frame of ten LEDs over six lanes on the lighting's pins, each LED a different color, and read the pins back through FlexIO2's pin register while the frame goes out | Every lane carries exactly its LEDs' bits, each high lies within the reading's tolerance of the encoder's high for a 0 or a 1, and every line is low before and after the frame |
| `two-lanes` | Teensy | Do the same with two lanes, chain F's pin first and chain A's second | The same |
| `busy` | Teensy | Send a frame, send a second one right after it, and send a third after the first has gone out | The output is busy while the first frame goes out and refuses the second at once. Then it is free again and takes the third |
| `refusals` | Teensy | Start outputs with no lane, with one lane more than FlexIO2 has shifters, with a pin that does not reach FlexIO2 and with one pin for two lanes, then send on one of them, and ask for the FlexIO2 signal of that pin | Each start and the send return false, and the pin has no signal |
| `long` | Teensy | Send one frame of the longest chain the lighting allows on chain F, where no LED is wired, and check each bit as it comes back | Every bit of the frame comes back as sent, each high within the reading's tolerance, and the line is low after the frame |
| `load` | Teensy | Do the same frame after frame, at the lamps' frame period, while a second DMA channel copies between two buffers in RAM2 without a pause. A soak run sends ten times as many frames | Every frame comes back whole |
| `flexio3-load` | Teensy | Do as `load`, while the processor writes FlexIO3's eight shifter buffers once every display burst, as a sending [display](drivers/display.md) does, with FlexIO3 disabled | Every frame comes back whole |
| `latch` | Teensy | Send a short frame on chain F and the next one the moment the output is free again | The line stays low between the two frames for longer than the reset time that ends a frame for the LEDs |
| `clock` | Teensy | Move the clock root FlexIO2 and FlexIO3 share to another rate. Start an output with FlexIO3 enabled, then one with FlexIO3 off | The first start is refused and leaves the root alone. The second sets the root back to the rate the bit timing needs and starts, and a frame goes out afterwards |
| `shared` | Teensy | Send a frame through one output, then send through a second output while the frame goes out, and again once it is out | The second output is busy while the first one's frame goes out and refuses its send at once. Afterwards its send goes through |
| `setup` | Teensy | Start an output and read FlexIO2's timer registers back | The registers hold the timer setup the start wrote |
| `blank` | Teensy | Send a black frame of the longest chain the lighting allows on chain F without an output object, and check each bit as it comes back | Every bit comes back as a 0 with the encoder's high for a 0, and the line is low after the frame |
| `blank-refusals` | Teensy | Ask for a black frame on a pin that does not reach FlexIO2, while an output's frame goes out, and once it has gone out | The first two are refused, and the last one goes out |
| `blank-latch` | Teensy | Send a black frame of the longest chain on chain F and time how long the output stays busy | It stays busy for the frame and the reset time that ends a frame for the LEDs |

### Lighting

The program `lighting` checks the [lighting driver](drivers/lighting.md). Its tests up to `layout-6a` need LEDs on chain A alone.

| Test | Runs on | Steps | Passes when |
|---|---|---|---|
| `profiles` | Teensy | Start a driver without chains with `lighting.adapter_a` absent, below, inside and above its range | Each start selects the larger adapter's profile from that adapter's rating on, and the smaller adapter's profile below it |
| `begin` | Teensy | Start the driver without `configure()`, then show | `begin()` returns true with the smaller adapter's profile and no chain, FastLED holds the strip's power model, and `show()` returns false |
| `counts` | Teensy | Configure chain F, where no LED is wired, with more LEDs than a chain may hold and the other chains with none, start a further driver, then configure three LEDs and start it again | Chain F holds the bound's LEDs, all dark, the other chains hold none, the colors may draw the cap less those LEDs' dark draw, and the second start keeps the chains of the first |
| `colors` | bench | Show red, green, blue and white on chain A, then a rainbow | Each LED shows each color, and the cap dims none of them |
| `limits` | bench | Show white at the profile's playfield brightness and at the most the larger adapter's profile allows a white ambient LED, then the perimeter pattern | The LEDs step down, and the pattern lights the LEDs the profile's perimeter step names |
| `cap` | Teensy | Work out the brightness of three LEDs at full white under the profile's cap, then under a cap they exceed | Under the profile's cap the brightness is full. Under the lower one it is the brightness the program's sum gives, and the LEDs' draw at it stays within that cap |
| `layout-3a` | Teensy | Sum the whole light layout in full white with FastLED's power functions, each playfield LED at its share of its lamp's color and the ambient lights at what the smaller adapter's cap leaves them | The sum stays under the profile's cap, so the driver dims nothing |
| `layout-6a` | Teensy | Do the same with the larger adapter's profile | The same |
| `ramp` | Teensy | Start the driver of `counts` with the longest chain on chain F, show full white frame after frame at the lamps' frame period, then a dark frame | Each frame draws at most a third of the cap more than the frame before and stays under the cap, the third reaches the brightness the cap alone gives, and the dark frame goes out undimmed |
| `blank` | Teensy | Send the black frame without `configure()` or `begin()` | It starts at once, every output is busy while it goes out, every chain's pin belongs to FlexIO2, and the outputs are free again afterwards |
| `chains` | bench | Run one lit device along each chain from its start, chain after chain, with the chain's number on the serial monitor | Each chain lights all its devices in order, and no device of another chain lights |
| `current` | bench | Limit the bench supply to just above the [budget](../parts/lighting/design.md#current-ceiling), connect every chain and set every device to full white | The supply never reaches its limit |

### IR ball sensing

The program `ir-sensing` checks the [IR driver](drivers/ir-sensing.md). Its bench tests run on one sensor on channel 0, with the build values that `build` measures. That sensor is read either through a converter or through the Teensy's ADC on the small bench, and `build` asks which.

| Test | Runs on | Steps | Passes when |
|---|---|---|---|
| `phase-plan` | computer | Plan the phase for every channel count from one up | Every plan keeps the bounds of the [phase length](drivers/ir-sensing.md#phase-length), a count that does not fit is refused, and the count worked through there gives its figures |
| `release-margin` | computer | Compute the [release margin](drivers/ir-sensing.md#at-start-up) at every phase the driver runs | Two readings in a row beyond the margin come once among the readings of a year, and a longer phase gives a smaller margin |
| `entries` | computer | Start with `ir.channels` entries that keep the [rules](drivers/ir-sensing.md#config), one whose ball value equals its clear value, two of the same channel and one whose channel lies outside the range | The channels are read in the order of their entries, and `channels()` names them in that order. The channel whose ball value equals its clear value counts as failed with the code of missing build values and reports no ball, the second entry of a channel and the entry outside the range are left out, and the log holds one warning for each of the three mistakes |
| `begin-fails` | computer | Begin a driver on an event queue that takes no further queue, one without a channel, one whose timer and bus are held, and one whose converters send no readings | Each `begin()` returns false with a warning that names the reason, and the driver answers with empty data |
| `calibration` | computer | Calibrate on fake averages near `clear_build`, near `ball_build` and near neither, then on a channel without noise and on a single channel that reads its ball value | Each channel gets the scale, `clear`, `ball`, `threshold` and `release` of the [start-up rules](drivers/ir-sensing.md#at-start-up), and the channels near neither count as failed with the code of that reason and report no ball, whatever they read. The noise comes from the first channel that reads clear, never falls under the rounding of the readings, and comes from the first channel where none reads clear |
| `margin` | computer | Calibrate on fake readings whose noise misses the margin condition at every phase, then on readings that keep it from the next longer phase on | The first driver restarts once with a longer phase, then falls back to the stock phase, and reports the channel that still fails, with the code of thresholds without room. The second restarts once and reports none |
| `hysteresis` | computer | Feed differences that cross `threshold` once, lie on it, cross it twice in a row, and hover between `release` and `threshold`, then room light that rises from phase to phase | Only two readings in a row over `threshold` report a ball, only two in a row under `release` release it with the time it stayed, hovering and the rising room light give nothing, and `getState()` follows the events |
| `settling` | computer | Feed a ball that rocks on the sensor for several readings at a value far under `threshold` and above a quarter of the gap under it, then two readings under `release` | The ball is reported once and released only by the two readings under `release` |
| `emitter-lost` | computer | Feed a channel values under half its clear value for just under the [fault time](drivers/ir-sensing.md#device-faults), with one good value in between, then for the whole fault time, then a clear value | The channel fails only once its value has stayed low for the fault time, with the code of a dark emitter, and works again at the first good value |
| `survey` | computer | Survey two channels while a ball arrives on one | Each channel gets the mean and the noise of its values, a channel without an entry gets zeros, the ball is reported meanwhile, and the thresholds stay as the start set them |
| `survey-start` | computer | Start a survey without waiting while a ball arrives on one of two channels, start a second and a waiting one meanwhile, ask for its results before and after its readings, then start one whose readings stop arriving | The other starts are refused. The survey runs until its readings have arrived, without waiting, then hands over the results of `survey` once. The survey without readings fails once twice its time has passed |
| `latest` | computer | Feed two channels, one of them without figures, then a dark reading that moves between two dark phases | `latest()` gives each channel's value of the last cycle in half steps, and nothing for a channel without an entry |
| `short-block` | computer | Feed phases that end ahead of the last channel, during the calibration and afterwards | No such cycle enters the calibration. Afterwards the channels that were read keep reporting, and the channel left out keeps its state |
| `missed-warning` | computer | Let the phases leave readings out, then more within a minute and after it, then none for minutes | The first readings left out are warned of at once. Later ones come as one warning with their count once a minute has passed, and nothing left out writes nothing |
| `fake` | computer | Fake a ball and then a clear track on a channel that reads its build values and on one that reads no light, hand the first its sensor again, and fake before `begin()` and on channels that are not read | A faked ball and its release come as from a sensor, after two values in a row, also on the channel that counts as failed. Its sensor's ball comes again once the fake is off, and every refused fake returns false |
| `inverted` | computer | Start with an entry whose ball value lies under its clear value, break the beam, hold it past the fault time, hover between the thresholds and clear it, then start a second driver with the beam broken | The channel is no drain. The release lies a quarter of the gap above the threshold. Two readings under the threshold report the ball and reach the listener, the held beam fails nothing, and two readings above the release release it. The beam broken at the start keeps the scale 1 and fails nothing |
| `drain` | computer | Start with a scoop entry and two entries that name the drain, then send a ball through both drain entries' channels. Start further drivers with a drain entry without figures and with entries whose figures lie against their `inverted` | `channelOf()` gives each named sensor the first entry's channel. The drain's channel reports a ball after one reading past its threshold and releases it after two. The second channel that named the drain needs two readings, as an ordinary one does, and the log holds one warning for it. An entry without figures, or with figures against its `inverted`, gives its sensor no channel, and the log holds one warning for the figures against `inverted` |
| `clock` | Teensy | Run the phases with sixteen inputs at every phase the driver runs, then stop them | Every phase gives one read block, the blocks find the emitters dark and lit in turn, no block starts before `t_first` or ends after its phase, no reading is left out, and the CLOCK pin is low once the phases stand |
| `refusals` | Teensy | Start the phases before `begin()`, with no input, with an input past the last, with a first read outside the phase, with a phase longer than the counter holds, and a second time while they run | Each of those starts returns false, a start inside the ranges returns true, and the CLOCK pin is low at the end |
| `read-window` | Teensy | Note when each conversion runs in its phase for ten minutes, while the lights send frames and the display plays a movie | No channel is read before `t_inv` or after its phase, and the driver logs no miss |
| `overhead` | Teensy | Measure `t_ovh` as [reading sensor values](drivers/ir-sensing.md#reading-sensor-values) describes | The constraint stated there holds |
| `small-clock` | Teensy | Run the phases on the Teensy's ADC with inputs 0 and 1 at every phase the driver runs, then stop them, after starts with input 2 and with input 0 twice | Every phase gives one read block inside it, dark and lit in turn, both other starts return false, and the CLOCK pin is low, which leaves the emitter dark, after `begin()`, once the phases stand and after `end()` |
| `small-signal` | bench | Survey the small bench's sensor with the track clear | Its value is at least the [build step's](drivers/ir-sensing.md#build-step) multiple of the noise, and no read block ends past its phase |
| `build` | bench | Survey the channel with the track clear, then with a ball on it, keep the two values in the EEPROM and restart | The clear value is at least the [build step's](drivers/ir-sensing.md#build-step) multiple of the noise, the two values keep the [margin condition](drivers/ir-sensing.md#at-start-up), and they come back from the EEPROM after the restart |
| `pass` | bench | Pass a ball over each channel in turn | Each pass gives one `BALL_DETECTED` and one `BALL_RELEASED` from that channel and no other, and `getState()` follows them |
| `dwell` | bench | Hold the ball over a channel for a few seconds, then lift it | `BALL_RELEASED` carries the milliseconds between its `BALL_DETECTED` and itself |
| `room-light` | bench | With no ball, switch the room light, and hold a flickering LED lamp and a phone's torch near the sensors | No channel reports a ball |
| `ball-at-start` | bench | Start with a ball lying on one channel, then lift it and pass it again | The channel is not reported failed, the resting ball gives one `BALL_DETECTED` at the start, and the pass gives one `BALL_DETECTED` and one `BALL_RELEASED` |
| `unplugged` | bench | Pull the wire off pin 3 of one sensor's connector, its LED cathode, for longer than the [fault time](drivers/ir-sensing.md#device-faults), then plug it back | The channel is reported failed, and recovered once plugged back |
| `unplugged-at-start` | bench | Start with pin 3 of one sensor's connector unplugged, then plug it back | The channel counts as failed until the next start |
| `noise` | machine | Start with the lights running and the room lit by a flickering LED lamp, as the [start-up calibration](drivers/ir-sensing.md#at-start-up) asks for σ | The σ it reports keeps the margin condition for every channel |
| `fast-ball` | machine | Shoot balls through every lane at the plunger's full strength | Each ball a person sees pass gives one `BALL_DETECTED` |

### Break beam

The program `break-beam` checks the [break beam driver](drivers/break-beam.md).

| Test | Runs on | Steps | Passes when |
|---|---|---|---|
| `no-drain` | computer | Begin a driver whose IR driver gives the drain no channel | `begin()` returns false, the log holds a warning that names the missing entry, and the driver answers with empty data |
| `no-queue` | computer | Begin a driver on an event queue that takes no further queue | `begin()` returns false, the log holds a warning that names the queue, and the driver answers with empty data |
| `at-start` | computer | Begin with the beam broken, then let the [fault time](drivers/break-beam.md#device-faults) pass | The driver names the drain's channel in the log and in `irChannel()`, no `BALL_DRAINED` comes, and the beam fails once the fault time has passed since `begin()` |
| `crossing` | computer | Break the beam for one reading after it was clear for a second, then clear it | The break gives one `BALL_DRAINED` from gate 0 with the time of that reading, the clear gives none, and `blocked()` follows the channel's state |
| `flicker` | computer | Clear the beam between two breaks for less than the [flicker window](drivers/break-beam.md#ball-sensing), then for longer | Only the break after the longer clear gives a second `BALL_DRAINED` |
| `stays-broken` | computer | Keep the beam broken with a flicker in between, then for the fault time, then clear it | The beam fails only once it has stayed broken for the fault time since the flicker, with code 0, and works again once clear |
| `wrap` | computer | Run the flicker window and the fault time across the wrap of `nowUs()` | Both give the answers they give away from the wrap |
| `pull` | computer | Pull up, down and off after a clear beam, then ask a driver that has not begun | Up fakes the channel's ball value and gives one `BALL_DRAINED`, down its clear value, and off hands the channel its sensor's values again. The driver that has not begun refuses |
| `second-driver` | computer | Begin a second driver on the same IR driver, and call it before and after | Its `begin()` returns false, the log holds a warning that names the held channel, `blocked()` is false and no part fails, and the first driver keeps its events |
| `pass` | bench | On the small bench, measure the beam clear, with a ball and clear again, then pass a ball through it ten times, slowly and fast | The input that falls with the ball becomes the drain's channel, the ten passes give ten `BALL_DRAINED` and no more, and `blocked()` is false once the ball is out |
| `failed` | bench | Hold a ball in the beam for longer than the [fault time](drivers/break-beam.md#device-faults), then take it out | The beam is reported failed within a second past the fault time, and recovered once it is clear |

### I²C bus

The program `i2c-bus` checks the [I²C bus](io/i2c-bus.md). The rows named `touch-` need the display module's touch controller on `Wire`, and the others need the rotary sensor and the port expander on `Wire2`.

| Test | Runs on | Steps | Passes when |
|---|---|---|---|
| `turns` | Teensy | For a minute, request a read of the rotary sensor every tick and a new read of the port expander each time one ends | Every request is followed by one run and one call of its done function. A read of the rotary sensor never waits for more than one read of the port expander |
| `no-answer` | Teensy | Run a transfer to an address no device answers at, then a read of the rotary sensor | The first ends with the missing answer as its error. The second works |
| `probe` | Teensy | Run a transfer with neither part, once to the rotary sensor's address and once to an address no device answers at | The first ends without an error. The second ends with the missing answer |
| `held-low` | bench | Hold SDA at GND with a wire for a moment while transfers run, then let go | The transfers end with an error or wait while SDA is held. Transfers work again once SDA is free |
| `touch-probe` | Teensy | Run a transfer with neither part on `Wire`, once to the touch controller's address and once to an address no device answers at | The first ends without an error. The second ends with the missing answer |
| `touch-turns` | Teensy | Request a read of the touch controller's five touch bytes every driver tick, and a read of its first register each time the first read ends | Every request is followed by one run and one call of its done function, and no transfer ends with an error |
| `touch-repeat` | Teensy | Request a read three times before the bus starts it, then three times more while it runs | The read runs twice |
| `touch-wait-timeout` | Teensy | Block the bus's interrupt, read the touch controller's first register with `requestAndWait()`, then let the interrupt in and read it again | The first read returns `TIMED_OUT` once `WAIT_US` has passed, within a millisecond of it. The second read works |
| `touch-held-low` | bench | Request a read of the touch controller every driver tick, hold SCL on `Wire` at GND with a wire for about a second, then let go | The reads end with the line held low as their error. Reads work again once SCL is free |

### Magnetic rotary sensor

The program `magnetic-rotary` checks the [rotary sensor driver](drivers/magnetic-rotary.md). Its computer tests read from a fake I²C bus that holds the AS5600's registers for `begin()` and ends each later read with the angle the test sets.

| Test | Runs on | Steps | Passes when |
|---|---|---|---|
| `start` | computer | Begin with a magnet at the right gap, with one too weak and with one too strong, then step the driver tick with the rod at rest | `magnet()` gives each flag and the gain, the first angle is position 0, every tick asks for a read that writes no pointer, and the resting rod gives no event |
| `step` | computer | Feed angles that cross from the top of a turn to 0 and back, in steps of every size up to half a turn | Each step comes out with its size and sign, and the position adds up over many turns without drift, also past the wrap of its 32 bits |
| `events` | computer | Turn the rod by one step less than the [dead band](drivers/magnetic-rotary.md#driver-events), then by the dead band, let it settle, rock it at rest, then turn it back twice with a short rest between | Only the turn of the dead band gives `ROTOR_MOVED`, with the position and the time of its read. The settling gives one `ROTOR_STOPPED` after the rest's reads, the rocking gives nothing, and a turn during the rest starts the count anew |
| `full-queue` | computer | Turn the rod past what the queue holds while nobody reads it, let it rest, then read the queue and let the driver read on | The full queue refuses the later events, and the next reads give `ROTOR_MOVED` and `ROTOR_STOPPED` with the position `position()` gives |
| `no-magnet` | computer | Begin with STATUS saying no magnet, then feed angles of many sizes | `begin()` returns true and every tick asks for a read, while the position stays 0 without an event or a fault |
| `failed-read` | computer | Fail the reads from `begin()` on for just under the [fault time](drivers/magnetic-rotary.md#device-faults), then for the fault time, across the wrap of `nowUs()`, then end one read | The sensor fails only after the fault time, with the last read's error flags as its code, and works again with the working read |
| `missing` | computer | Begin with the AS5600 silent, then step the driver tick past the [fault time](drivers/magnetic-rotary.md#device-faults) | `begin()` and a second one return false, and no read is asked for. The sensor counts as failed from `begin()` on, with the error flags of the failed read as its code |
| `refusals` | computer | Begin with the driver tick full, then with the event queue full | Each `begin()` and a second one return false, no read is asked for, `position()` and `magnet()` answer empty, and the sensor does not count as failed |
| `log-line` | computer | Begin with the AS5600 silent, with the driver tick full, with the event queue full, without a magnet, with one too weak, with one too strong and with one at the right gap | Each of the first six gives a warning that names its cause, and the last gives a line of the level INFO with the gain |
| `watch-magnet` | computer | Read angles unwatched, then watch the magnet, end its reads of STATUS and AGC, end an angle read that was asked for before, let the next tick point the sensor back, fail a read of STATUS, then stop watching | Unwatched, no read of the magnet is asked for. Watched, STATUS and AGC are read after every `MAGNET_READS` angle reads and `magnet()` gives them. The stray angle read moves nothing, the next tick reads the angle with the pointer written, and the angle reads go on after it. A failed read keeps the magnet's last reading |
| `reads` | Teensy | Begin the driver with the sensor and the magnet in place and leave the rod alone for two seconds. The test skips where the sensor does not answer or sees no magnet | `begin()` returns true, the sensor does not fail, and neither an event nor a movement of the dead band comes |
| `magnet` | bench | Set the magnet in front of the sensor. A driver begun without it begins again after a restart | `magnet()` reports a magnet, neither too weak nor too strong |
| `turns` | bench | Turn the rod three whole turns clockwise, seen from above, then three back | `position()` rises by three turns, then falls back to the start, each within an eighth of a turn |
| `rocking` | bench | Once the rod rests, rock the sea lion within the rod's play for ten seconds, then turn it about half a turn, the driver's events going through the [rotating sea lion component](components/rotating-sea-lion.md) | The rocking gives no `SEA_LION_SHOT`, and the turn gives one |
| `unplugged` | bench | Disconnect the sensor while the program runs, then connect it again | The sensor is reported failed with error flags as its code, and recovered once connected, while the program keeps running |
| `missing-at-start` | bench | Begin the driver with the sensor connected, then pull the sensor's cable, restart the Teensy and begin the driver again, then plug the cable back in | `begin()` returns false, and the device monitor's first check reports the sensor failed with error flags as its code |

### Port expander

The program `port-expander` checks the [port expander](io/port-expander.md). Its computer tests run it with both chips on a fake I²C bus and end each read with the bytes they want. On the Teensy, a test listener attached to every pin records every change it gets. A pin is pulled low on the bench with a wire to GND.

| Test | Runs on | Steps | Passes when |
|---|---|---|---|
| `absent` | computer | Attach with neither MCP23008 answering, then attach again | Both `attach()` return false. The set-up stops at each chip's first write, is not tried again, and keeps each chip's error flags in `errors()`. INT gets no interrupt. The log holds an info line with the error flags and no warning |
| `no-tick` | computer | Attach with the MCP23008 answering and the driver tick finding no timer | `attach()` returns false, `levels()` and `lastReadUs()` give what they give before the set-up, INT gets no interrupt, and the log warns that the driver tick refused the reads |
| `no-second-chip` | computer | Attach with only the first MCP23008 answering | The second chip gets one IOCON write and no further transfer, and counts as not fitted. `fittedFor()` holds for E-1 to E-8 only. The log holds an info line and no warning about it |
| `no-first-chip` | computer | Attach with only the second MCP23008 answering | The first chip gets one IOCON write and no further transfer, and counts as not fitted, while the second gets its writes and its read. `fittedFor()` holds for E-9 to E-16 only. The log holds an info line and no warning about it |
| `first-read-fails` | computer | Attach with both MCP23008 answering and the first chip's first read failing | The set-up reads the second chip as well and keeps the first fitted, with the read's flags in `errors()`. The log warns about the failed read |
| `set-up` | computer | Attach with INT left low by a pin of each chip that changed before the start | Each chip gets IOCON with INT open-drain first, then every pin in GPPU and GPINTEN, and one read of INTF, INTCAP and GPIO. `levels()` gives both GPIOs, no listener is called, and INT is an input with its pull-up and an interrupt on the falling edge |
| `snapshot` | computer | Let INT fall and end the reads with a pin changed, with a pin that changed back before the read, and with a pin no listener holds | A fall reads both chips. The listener gets each change of its pins with the moment INT fell, the pin that changed back twice, and the other pin moves only `levels()` |
| `second-chip` | computer | Change E-9 and E-10 on the second chip, then let E-10 go | The listener of E-9 and E-10 gets each change with the moment INT fell, and the first chip's listener gets none |
| `poll` | computer | Step the driver tick, and end its read with a changed pin and without INTF | A read of each chip is requested every [100 ms](io/port-expander.md#reading-the-pins), and the change carries the moment of the read |
| `read-fails` | computer | Let INT fall and fail the first chip's read, then end its next read with the change | That chip's `errors()` gives the flags and its `lastReadUs()` stays, while the other chip reads on. The change arrives with the next read, with the moment INT fell |
| `unnoted-edge` | computer | End a read whose INTF shows a change no fall of INT announced | The change carries the moment of the read |
| `int-held` | computer | End both reads after a fall with INT still low, three rounds in a row, then fall again | The first two rounds each request a read of both chips, the third none, and the next fall allows two rounds again |
| `listeners` | computer | Attach to a held pin, to no pin and with no function, then to free pins, and change pins of both listeners | The first three `attach()` return false, and the log names the held pins and the call without pin or function. Each listener gets the changes of its pins only |
| `pin-masks` | computer | Ask for the mask of E-1, E-11 and E-16 and of the numbers just outside | Each pin gives its bit, and a number outside gives 0 |
| `second-expander` | computer | Attach a second port expander while the first holds INT | `attach()` returns false without a transfer and the log warns that another port expander holds INT. The first keeps its changes |
| `registers` | Teensy | Attach to every pin with no pin pulled low, then wait three reads of the driver tick | IOCON reads back with INT open-drain, and GPPU and GPINTEN with every pin set, at each chip that answers. INT has its pull-up, is high and fires on its falling edge. `levels()` shows every pin high, a working read comes every 100 ms, and no change arrives |
| `changes` | bench | Pull each pin of every chip that answers low in turn, then let it go | Each pull and each release reaches the listener with its pin and its new level. `levels()` keeps the pin low while it is pulled |
| `together` | bench | Pull E-1 and E-2 low at the same moment | The listener gets the change of both pins |
| `restart` | bench | Pull E-1 low, stop the bus's interrupt, let E-1 go and restart the Teensy. Then attach and pull E-1 low again | INT is low after the restart and high once the first `attach()` has returned, with E-1 high in `levels()`. The next change arrives |
| `taken` | Teensy | Attach a second listener to a pin the first one holds | `attach()` returns false. The regular reads go on working |

### Contacts

The program `contacts` checks the [contact driver](drivers/contacts.md). Its computer tests run the port expander with both chips on a fake I²C bus. A contact on the bench is a wire from GND to its pin.

| Test | Runs on | Steps | Passes when |
|---|---|---|---|
| `missing-chip` | computer | Begin a driver twice while no MCP23008 answers | `begin()` returns true both times, no contact counts as fitted or closed, no part fails, and the log holds an info line and no warning |
| `no-first-chip` | computer | Begin a driver while only the second MCP23008 answers and the driver tick refuses the port expander's read | The log notes that no MCP23008 reads E-1 to E-8 and warns only that the port expander refused the pins, and no part fails |
| `no-second-chip` | computer | Begin a driver while only the first MCP23008 answers and the driver tick refuses the port expander's read | The log notes that no MCP23008 reads E-9 to E-16 and warns only that the port expander refused the pins, and no part fails |
| `at-start` | computer | Begin with E-2 closed, then close E-1 right after `begin()` | `closed()` shows E-2 without an event, and E-1 gives one `CONTACT_CLOSED` from source 0 with the moment INT fell |
| `switch-pins` | computer | Move the toggle switch to E-12, put it on a foil's pin, then configure a driver that has begun | The contacts take every pin the switches leave, the foils' pins always, and the driver that has begun keeps its pins |
| `sources` | computer | Close and open each contact with the toggle switch moved to E-12, then the switches' pins | Each contact gives one `CONTACT_CLOSED` with its pin as the source, `closed()` shows it, and `closures()` counts it with its pin in `lastClosed()`. The switches' pins give nothing |
| `quiet-time` | computer | Open a contact for just under the [quiet time](drivers/contacts.md#driver-events) before it closes, then for the quiet time, then close and open one before the read | Only the closure after the full quiet time and the closure the read finds already open again give `CONTACT_CLOSED`, with the time the contact was open, and `closures()` counts these alone |
| `wrap` | computer | Run the quiet time across the wrap of `nowUs()` | It gives the answers it gives away from the wrap |
| `reads-fail` | computer | Fail every read of the first chip for just under the [fault time](drivers/contacts.md#device-faults), then for the fault time, then let one work. Then do the same with the second chip while E-11 closes | Part 0 fails only past the fault time, with the flags of the failing chip's last failed read, and works again with its working read, which brings E-11's closure with the moment INT fell |
| `second-driver` | computer | Begin a second driver while the first holds the pins | Its `begin()` returns false and the log warns that the port expander refused the pins. `closed()` gives 0, no part fails, and the first driver keeps its events |
| `queue-full` | computer | Begin a driver on an event queue that takes no further queue | `begin()` returns false without asking the port expander for the pins, and the log warns that the event queue took no queue |
| `idle` | Teensy | Begin with every contact open and wait two seconds | No `CONTACT_CLOSED` comes, `closed()` gives 0 and no part fails |
| `inputs` | bench | Close the contact on each pin of E-1, E-2, E-4 to E-8 and E-11 to E-16 that a fitted MCP23008 reads for a moment, one after the other | Each closure gives one `CONTACT_CLOSED` with its pin as the source. `closed()` shows the pin while it is closed |
| `bounce` | bench | Tap a contact ten times, slowly and as fast as possible | The ten taps give ten `CONTACT_CLOSED` and no more |
| `bus-lost` | bench | Hold SDA at GND with a wire for longer than the [fault time](drivers/contacts.md#device-faults), then let go | The contacts are reported failed with error flags as their code, and recovered once SDA is free |

### Controls

The program `controls` checks the [controls driver](drivers/controls.md). Its computer tests run the port expander on a fake I²C bus.

| Test | Runs on | Steps | Passes when |
|---|---|---|---|
| `queue-full` | computer | Begin a driver twice while the event queue takes no further queue | `begin()` returns false both times, `position()` gives 0, the port expander is not asked for E-3, and the log holds one warning that names the queue |
| `tick-full` | computer | Begin a driver twice while the driver tick has no free slot | `begin()` returns false both times, `position()` gives 0, the port expander is not asked for E-3, and the log holds one warning that names the driver tick |
| `no-switch` | computer | Begin a driver twice with the pin 0, then one while no MCP23008 answers | Every `begin()` returns true, `fitted()` gives false, `position()` gives 0, INT gets no interrupt, no part fails, and the log holds no warning |
| `at-start` | computer | Begin with the switch in position 1, then let two [bounce windows](drivers/controls.md#driver-events) pass | The port expander is set up once, `position()` gives 1, and no `TOGGLE_SWITCHED` comes |
| `flip` | computer | Flip the switch to 0, change another pin of the port expander after the window, then flip the switch back | Each flip gives one `TOGGLE_SWITCHED` from switch 0 on the next driver tick, with that tick's time and the new position, and the other pin's change gives none |
| `bounce` | computer | Bounce the contact after a flip for just under the window, ending in the flipped position, then flip once the window has closed | The bounce gives no event during the window or after it, and the flip after it gives one |
| `flip-back` | computer | Flip the switch and flip it back inside the window, with no edge after that | The tick that ends the window gives one `TOGGLE_SWITCHED` with the resting position, and the bounce after that report gives none |
| `second-driver` | computer | Begin a second driver twice while the first holds E-3 | Its `begin()` returns false both times with one warning in the log that names the port expander, its `position()` gives 0, and the first driver keeps its events |
| `other-pin` | computer | Configure a driver to a pin past E-16 and one to E-8, begin both, configure the second again, then close E-8 and E-3 | The first `begin()` returns false. The second driver reports E-8 and never E-3 |
| `at-rest` | Teensy | Begin the driver with the port expander connected, leave the switch alone for two seconds, then read the MCP23008's GPIO | No `TOGGLE_SWITCHED` comes, and `position()` gives 1 where E-3 reads low and 0 otherwise |
| `position` | bench | Set the switch to 1, then to 0 | `position()` gives the position printed on the switch each time, and the move to 0 gives a `TOGGLE_SWITCHED` with position 0 |
| `flips` | bench | Flip the switch five times with a second or more between flips, then ten times as fast as possible and leave it | The slow flips give five `TOGGLE_SWITCHED` with alternating positions, and the fast flips give events with alternating positions, the last carrying the position the switch rests in |

### Flipper buttons

The program `flipper-buttons` checks the [flipper button driver](drivers/flipper-buttons.md). Its computer tests run the port expander with both chips on a fake I²C bus.

| Test | Runs on | Steps | Passes when |
|---|---|---|---|
| `queue-full` | computer | Begin a driver twice while the event queue takes no further queue | `begin()` returns false both times, `pressed()` gives false, the port expander is not asked for the pins, and the log holds one warning that names the queue |
| `tick-full` | computer | Begin a driver twice while the driver tick has no free slot | `begin()` returns false both times, `pressed()` gives false, the port expander is not asked for the pins, and the log holds one warning that names the driver tick |
| `no-buttons` | computer | Begin a driver whose right button has the pin 0, then one twice while no MCP23008 answers | Every `begin()` returns true, `fitted()` and `pressed()` give false, INT gets no interrupt, no part fails, and the log holds no warning |
| `no-second-chip` | computer | Begin a driver twice while only the first MCP23008 answers | `begin()` returns true both times, `fitted()` and `pressed()` give false, and no part fails |
| `at-start` | computer | Begin with the left button held, let two [bounce windows](drivers/flipper-buttons.md#driver-events) pass, then let it go | The port expander is set up once, `pressed()` gives the left button held and the right released, and only the release gives a `FLIPPER_BUTTON` |
| `press` | computer | Press the right button, then the left inside the right's window, then let both go | Each press and each release gives one `FLIPPER_BUTTON` from its button on the next driver tick, with that tick's time and its state |
| `bounce` | computer | Bounce a button after a press for just under the window, ending pressed, then let it go once the window has closed | The bounce gives no event during the window or after it, and the release after it gives one |
| `quick-release` | computer | Press a button and let it go inside the window, with no edge after that | The tick that ends the window gives one `FLIPPER_BUTTON` with the release |
| `second-driver` | computer | Begin a second driver twice while the first holds E-9 and E-10 | Its `begin()` returns false both times with one warning in the log that names the port expander, its `pressed()` gives false, and the first driver keeps its events |
| `other-pins` | computer | Configure a driver to one pin twice and one to E-4 and E-12, begin both, configure the second again, then press E-4, E-12 and E-9 | The first `begin()` returns false. The second driver reports the left button on E-4 and the right on E-12, and never E-9 |
| `at-rest` | Teensy | Begin the driver with the port expander connected, leave the buttons alone for two seconds, then read the second MCP23008's GPIO | No `FLIPPER_BUTTON` comes, and `pressed()` gives a button held where its pin reads low. Where the second MCP23008 does not answer, `begin()` returns true and `fitted()` gives false |
| `presses` | bench | Press each button five times with a second or more between presses, then ten times as fast as possible and leave it | The slow presses give a press and a release by turns, and the fast presses give events by turns, the last carrying the state the button rests in |

### Servo

The program `servo` checks the [servo driver](drivers/servo.md) at the bench.

| Test | Runs on | Steps | Passes when |
|---|---|---|---|
| `ends` | bench | Move between the two end positions several times | The seesaw reaches each extreme, and the servo does not strain or hum against it |
| `quick` | bench | Move between the two end positions three times at the fastest speed, each move lasting its travel, then out and back at the config's speed | The seesaw turns quickly between both extremes, then slowly |

### Audio

The program `audio` checks the [audio driver](drivers/audio.md). Its computer tests play the channels and the mixer from a fake card. Its `Teensy` tests write their sounds to the card and listen through a tap. A tap is a recording stage that the program connects behind the master gain, so it can compare the samples bound for the amplifier with the samples in the files. The sounds are a ramp of samples that count up by one, the same ramp behind extra chunks ahead of the data chunk, a falling ramp, a constant level and a full-scale square wave.

| Test | Runs on | Steps | Passes when |
|---|---|---|---|
| `wav-chunks` | computer | Play files of several lengths, with odd-sized and long chunks ahead of the data chunk and behind it | Every sample of the data chunk comes out once and in order, the first block gliding in, and the sound ends with its number |
| `wav-format` | computer | Play a stereo file, a file at another sample rate, a RIFF file that is no WAV, a file without a fmt chunk, a missing file, a file with no name, a file cut short inside its samples, and a file whose read fails partway | Each ends with its number and the code of its end: the first four as no WAV, the missing file and the one with no name as missing, the short file as cut short and the failed read as a failed read. The failed read ends behind the samples before it |
| `wav-ffmpeg` | computer | Play a sound that the command of [`media.md`](../../assets/media.md#sounds) made from a stereo MP3 at another sample rate | Every sample of its data chunk comes out once and in order, the first block gliding in, and the sound ends with its number |
| `wav-loop` | computer | Play a file with chunks around its data chunk in a loop for forty blocks | After the first block the samples run through the file again and again with no gap, and no end comes |
| `card-waits` | computer | Play a file while the card brings one chunk every fifty blocks | The blocks without data are silent, and every sample comes once and in order |
| `position` | computer | Note a sound's position, play another, play on from the position, and do the same in the bytes behind the samples of a sound that loops. Read the position right after each request | The sound goes on at the sample noted, and the loop starts over at its first sample. Right after a request, the position is the one the request starts from, and empty for silence |
| `glides` | computer | Start a sound, set volumes inside and outside 0 to 1, replace the sound and stop it | Each change glides linearly across one block, a volume outside counts as the nearer end, and a replaced or stopped sound reports no end |
| `ends` | computer | Let a sound play out, replace one, stop one, and replace a request before its block | Only the sound that played out reports its number, once |
| `mix-sum` | computer | Add blocks of two channels below full scale | The sum comes out exactly, one block late, also into one of the inputs |
| `mix-limit` | computer | Add four full-scale blocks behind a quiet one, then quiet blocks again | No sample passes full scale. The quiet block glides down ahead of the loud ones without a jump, and the gain climbs back to 1 within 100 ms |
| `samples` | Teensy | Play the ramp and the ramp behind extra chunks at full volume | The tap records every sample of each file once, in order, from the first, scaled by the master gain |
| `mix` | Teensy | Play the square wave on every channel at once | The tap records no sample beyond full scale times the [master gain](../parts/audio/design.md#level) |
| `loop` | Teensy | Play the ramp in a loop a hundred times | Each loop's first sample follows the last sample of the loop before, with no gap |
| `replace` | Teensy | Call `play()` on a channel that plays a sound | The old sound glides out without a jump, and the new one starts from its first sample |
| `glide` | Teensy | Start and stop a sound, and change its volume while it plays | Each change glides over one block, with no jump between neighboring samples |
| `volume` | Teensy | Set volumes inside and outside 0 to 1 | The tap records the samples scaled by the volume, and a value outside counts as the nearer end |
| `resume` | Teensy | Note `position()`, play another sound on the channel, then play on from the position | The first sound goes on from the sample where it stood |
| `ended` | Teensy | Let sounds play out, cut others off with `play()` and `stop()`, and let one loop | `SOUND_ENDED` with the number `play()` returned comes once for every sound that played out, and for no other |
| `missing` | Teensy | Play a file the card does not hold while another channel plays | The sound ends at once with `SOUND_ENDED`, and the other channel plays on |
| `starved` | Teensy | Write several megabytes to the card while a sound plays | The tap records silence while data is missing, then the sound going on from where it stopped, and no stray sample |
| `by-ear` | bench | Play looping tones and a blip on every other channel, restart one blip many times in a row, and let the tones loop for several minutes | No sound drops out or clicks, every effect starts from its beginning, and the music loops |

### Display

The program `display` checks the [display driver](drivers/display.md).

| Test | Runs on | Steps | Passes when |
|---|---|---|---|
| `start` | bench | Start the Teensy from power-up, then restart it while the display is awake | The screen is white until the panel is set up and then turns black both times, with no garbage |
| `restart` | bench | Disconnect the 5 V of J-DISP for half a second while a picture shows, then connect it again | The picture returns within two seconds, and the Teensy keeps running |
| `picture` | bench | Send color bars, a ramp of every level of red, green and blue, and the words TOP LEFT in that corner | The colors are right, the ramps run smoothly, and the words stand upright at the top left |
| `edges` | bench | Send rectangles whose top and bottom rows differ in color, and two strips of different colors row by row in turns | Every rectangle shows its top row at the top and its bottom row at the bottom, and neither strip shows the other's color |
| `rectangles` | Teensy | Send rectangles of several sizes and places, then one off the 16-pixel steps, one beyond the screen and one while another is on its way | The function handed in runs once per rectangle on the steps, after the rectangle's bus time and close behind it, and the three others are refused |
| `refills` | Teensy | Send the screen in bands from RAM2 without a pause for a minute while a loop counts its passes, in turns with the same loop while nothing is sent | The refills take no more of the processor than the [measured share](drivers/display.md#performance--memory-usage), and a screen takes its bus time within 5 % |
| `restart-steps` | Teensy | Send a screen, call `restart()` while it goes out, then send a second screen during the restart | The first screen finishes. `restarting()` is true from the call until the panel shows again, after the panel's waits after its reset and after Sleep Out and at most two of the display's ticks more. The second screen goes out only then |
| `setup` | Teensy | Send two thousand small rectangles, then call `restart()` ten times, and read FlexIO3's registers back after each rectangle and each restart | Every register holds what the driver writes for bursts after a rectangle and for single writes after a restart |
| `wr-timing` | Teensy | Send a rectangle whose bytes switch every data line, and sample WR and D0 through FlexIO3's pin register while its first burst goes out | Each write changes the data, then lets WR fall, then rise, each in a later sample than the one before |
| `repeated-restarts` | bench | Call `restart()` twenty times in a row and send a green screen after each restart | The screen turns green after every restart |
| `with-lighting` | Teensy | Start the [lighting](drivers/lighting.md) with the longest chain on chain F beside the display, and send a dark light frame every frame period of the [lamps](components/lamps.md) while the screen goes out in bands without a pause | No light frame is refused, and a screen takes its bus time within 5 % |

### Backlight

The program `backlight` checks the [backlight driver](drivers/display.md#backlight). Its computer tests run it on the fake pin, which keeps the plain output's level and what `analogWrite()` handed the pin's timer.

| Test | Runs on | Steps | Passes when |
|---|---|---|---|
| `switch-off` | computer | Call `switchOff()` with no driver begun | The pin is an output driven high |
| `before-begin` | computer | Call `set()` on a driver never begun | The pin is left as it was, and `brightness()` gives 0 |
| `at-start` | computer | Begin the driver, set a brightness, then begin it again | The first `begin()` sets the pin's timer to the [PWM frequency](../parts/display/design.md#backlight) and drives the pin high. The second changes neither the pin nor the brightness |
| `levels` | computer | Set full brightness, then none, a quarter, the smallest share above none and the largest below full, then full again | Full brightness drives the pin low and none drives it high, both as a plain output. Every share between them hands the pin to its timer, high for the dark share at the nearest step of the period, and puts `analogWrite()`'s resolution back |
| `range` | computer | Set a brightness above full | The pin and `brightness()` show what full brightness gives |
| `screen-level` | computer | Set the screen's level at both ends of its range, in the middle, past both ends and as no number | The lowest level gives the [floor](host-screens.md#decisions) and never turns the backlight off, the highest gives full brightness, the levels between spread evenly, and a level outside the range gives its nearer end |
| `registers` | Teensy | Begin the driver, set a quarter of full brightness, then full brightness and none | FlexPWM2.3 runs at the PWM frequency and holds channel B high for three quarters of its period, with the pin on the timer. Full brightness and none leave the pin a plain output, low and high |
| `dim` | bench | Fill the screen white while the pin is left alone, then step the backlight from full brightness down to dark in five steps | The screen dims at each step without flicker and is dark at the end |

### Touch

The program `touch` checks the [touch driver](drivers/touch.md).

| Test | Runs on | Steps | Passes when |
|---|---|---|---|
| `touch` | bench | Touch the marks the test draws in the corners and the center, then drag a finger and rest it | Each touch lands inside the mark touched, and `TouchDown`, `TouchMoved`, `TouchHeld` and `TouchUp` come as the [events](drivers/touch.md#driver-events) describe |
| `touch-lost` | bench | Show a picture, then pull the 5 V lead from the module's Vin for about two seconds and plug it back in. On `DEVICE_RECOVERED`, restart the display as the host does and send the picture again | The controller is reported failed with the error flags of its failed reads, then recovered. The picture shows again, and the Teensy keeps running |
| `tick` | computer | Begin with the controller answering, then step the driver tick | A read is requested once every tick of the touch driver |
| `orientation` | computer | Answer reads with the readings measured at the picture's edges, between them and beyond them | Each reading lands where the [mapping](drivers/touch.md#reading) puts it, a reading beyond an edge on that edge, in `finger()` and in the events |
| `events` | computer | Answer reads for a touch that moves by less and by more than 10 pixels, rests and leaves, then for one that rests within 10 pixels of where it came down | `TouchMoved` comes only for a move of 10 pixels from the position last reported, a touch that strayed brings no `TouchHeld`, the resting one brings one `TouchHeld` within a read of 1 s, and `TouchUp` carries the last position |
| `failed-read` | computer | Let reads fail with a finger on the screen, for less and for more than 100 ms, then let one work | Past 100 ms the controller is reported failed with the flags of the last failed read, one `TouchUp` releases the finger, and the working read recovers it |
| `late` | computer | Begin with the controller not answering, step the driver tick past 100 ms, then let a read work | Reads are requested throughout, the controller counts as failed past 100 ms after `begin()`, and the working read makes `present()` true and clears the fault without an event |
| `calibration` | computer | Configure other readings at the picture's edges, readings above 4095 beside a twin at 4095, and two readings of each axis less than 100 apart | The edges map onto the new readings, the first driver behaves as its twin, and the axes that lie too close keep their defaults |
| `reading` | computer | Read a touch, configure other edges while the driver runs, read again, then lift the finger | `reading()` gives the controller's readings in the picture's axes, the second read maps with the new edges, and the lift reads as no finger |
| `reads` | Teensy | Begin with the display module connected and let the driver read for two seconds without a touch | `present()` is true, no fault is reported, no event comes and `finger()` shows no finger |

### Every driver

The program `every-driver` checks the [rules every driver follows](driver-design.md) on every driver in `firmware/src/drivers/`. Each driver stands in the program's register with a case for each row, and a row runs every driver's case. A driver without a case for a row is named in the run's output.

| Test | Runs on | Steps | Passes when |
|---|---|---|---|
| `before-begin` | Teensy | Call each driver's members before its `begin()` | Every call answers at once with false or empty data |
| `out-of-range` | Teensy | Configure each driver with settings past both ends of their ranges, beside a twin configured at the nearer ends | Each driver behaves as its twin |
| `at-once` | Teensy | Make every driver call that starts a long transfer or a move, such as a large read, a full light frame, a full screen or a sound | Each call returns while its transfer still runs, and a second light frame right after the first returns false at once |
| `begin-fails` | Teensy | Take every slot of the driver tick, then call every driver's `begin()` | Each `begin()` that needs a slot returns false, and the contact driver's returns true where no MCP23008 answers. Every later call of a driver answers at once with false or empty data |

## Components

### File system

The program `file-system` checks the [file system component](components/file-system.md).

| Test | Runs on | Steps | Passes when |
|---|---|---|---|
| `paths` | computer | Open a path inside a game's directory, an empty path, one from the root, one with `..`, one too long, one before any game is named, and a full path for the host | The first gives the file in `/games/<id>/`, the last the file at the card's root, and every other a file whose requests fail |
| `switch` | computer | Open a file, name another game with `use()`, and open again | The first file keeps its path, and the second lies in the other game's directory |
| `root` | computer | Name the card's root with `useRoot()`, open a path, an empty path, one from the root, one with `..` and one too long, then name a game and open again | The first gives the file at the card's root, every other a file whose requests fail, and the last lies in the game's directory |

### YAML tree

The program `yaml-tree` checks the [YAML tree](components/config.md#the-file) on texts of files it writes itself, in rooms it sizes itself.

| Test | Runs on | Steps | Passes when |
|---|---|---|---|
| `walk` | computer | Parse a file of sections, lists of values and lists of sections, then walk it entry by entry and reach entries by name, by number and by key | Every entry has its kind, name, text and place among its neighbors as the file gives them, a list's entries are reached by their numbers, and a key that leads nowhere gives no entry |
| `positions` | computer | Parse a file with entries at known lines and columns, in sections, in lists and in brackets, then add an entry | Every entry of a section keeps the line and column of its name, every entry of a list those of itself, and the added entry keeps 0 for both |
| `problems` | computer | Parse a file with a name with a dot, a name twice, a reference to an anchor, more entries than the room holds and a second document, then a broken file, files whose top is a list, a text or a list as a name, and files of a comment alone and of a lone `---` | The report gets each problem once with its line and column, and the rest of the file reads. The name twice is marked as a duplicate. Each broken file returns false with one problem marked broken and leaves the tree empty. The comment and the lone `---` give an empty tree without a problem |
| `event-names` | computer | Parse a file whose names are events, with a section whose names hold dots and a colon | Every name stays with its line and column, and `child()` finds it while `find()` does not |
| `long-text` | computer | Parse long names, an expression in quotes and texts over several lines, write the tree and parse it again | Every text reads whole, the line breaks included, and reads the same after the second parse |
| `text-room` | computer | Parse a file with more names and values than the room for text holds | The entries up to the room read, the rest is left out, and the report gets one problem |
| `change` | computer | Add sections, values and list entries, set texts longer and shorter, add under a value, a name twice and a name with a dot, add a name with a dot as an event's, fill the tree, then remove a list entry, a section and the top | Each change shows in the tree and in `fits()`. Each refusal gives no entry, and the event's name goes in where `child()` finds it. A list's later entries move down by one number, and removing the top leaves an empty tree with all its room |
| `compact` | computer | Set the texts of a few values in a small room again and again, adding and removing an entry between, then fill the room | Every text reads as set last, a text that fills the room is taken, and one past it is refused without a change |
| `write` | computer | Parse a file of every form the tree writes, texts that start with a question mark among them, write it, write it into too small a room and parse the written text again | The written text equals the file, too small a room is refused with the length it needed, and the second parse reads the same entries |
| `numbers` | computer | Read numbers, list numbers and unset values from texts, and texts that only look like them | Each reads as written, and the rest is refused |
| `large-file` | computer | Parse a file sixteen times libyaml's input buffer that opens with a text three times the buffer | Every entry reads, the long text whole and the last entry with its value, and the report stays empty |

### Config

The program `config` checks the [config component](components/config.md). Its computer tests hand the component the text of a file on a fake card and read keys they make up themselves. Its `Teensy` tests write their config file to `/tests/config/` on the card.

| Test | Runs on | Steps | Passes when |
|---|---|---|---|
| `defaults` | computer | Start without a file and read several keys with and without a default, then start with an empty file, a file larger than the component reads, one that does not parse and one whose top is a list | Every read gets its default or no value, and no file is written. Missing or empty files write one line. A broken file writes one line naming where it broke and one rejecting the file. The file stays as it is |
| `values` | computer | Start with a file that holds a value inside its range for every key read, in sections, in a list of values and in a list of entries, with comments | Every read gets the file's value, `count()` gets the length of each section and each list and 0 for a value and a missing key, a malformed key reads as missing, and the log stays empty |
| `clamp` | computer | Read a value above its range and one below | Each gets the nearer end of its range, with one log line each |
| `wrong` | computer | Read a switch and a key that names a section as numbers, each with a default and without one, then keys that hold `~`, `null` and nothing | The reads with a default get the default, the others get no value, and each writes a log line. The unset keys get their default or no value without a line |
| `switches` | computer | Read switches written as true and false in mixed case, then an unset key, an integer as a switch and a missing key | Each switch reads as written. The unset key takes its default without a line. The integer and the missing key take their default with one log line each |
| `numbers` | computer | Start with valid signed, fractional and exponent values beside a hexadecimal value, a unit, an overflowing exponent and malformed numbers | The invalid numbers write one line and take their default. The valid ones read as written |
| `limits` | computer | Start with a file that holds a long name and a long value, a name with a dot, a reference to an anchor and a level too deep, then with one of more entries than the tree holds | Each parser problem names its line and column and leaves out only its entry |
| `schema` | computer | Start with a valid config, then a file with an unknown section and key, a wrong type, a fraction for an integer, an out-of-range value, an invalid switch and a section where a value belongs, beside valid values, and save it; then a schema-valid file with a duplicate name | The valid file writes no warning. The invalid file writes one line for each mistake. Its valid values apply, and the refused ones take their default. The save keeps the unknown keys. The duplicate name rejects the whole file |
| `lenient` | computer | Start with an unknown section at the top, an unknown key deep down and refused values in a list beside valid ones, then with a broken file | The unknown keys write one line. Every valid value applies. The refused entries read as unset and keep the list's numbering. The broken file is rejected. `warnings()` counts the lines each start wrote |
| `free-names` | computer | Start with rules for a section of chosen names whose entries take a number or a list of numbers, a choice of texts and lists of texts under chosen names, read the file's names and texts, then start with a choice outside its texts, a word for a number, a value where a list belongs, a list where a section belongs and a list inside a list | The valid file reads without a line, `name()` and `text()` copy each name and text and refuse a section, a list, a missing key and too small a room, and each invalid file writes one line naming its problem |
| `set` | computer | Set values under new sections and lists and at a list's end, then past a list's end, on a section, on a list, under a value, with too many names and with values past the limit; repeat with the firmware's schema rules, also on the entries of `ir.channels` | Each value set reads back, kept to six decimal places. Each refusal returns false and leaves the tree unchanged. The schema rules refuse unknown keys, switches, wrong numeric types and out-of-range values. A list's entry takes the rule written for every entry, and a name in its place is refused. A tree with one free entry refuses a key that needs two and takes one that needs one |
| `set-switch` | computer | Set a switch of the schema off and on, then set a number key as a switch, an unknown key, and a number on the switch | Each switch reads back with `get()`, and the three others are refused, leaving the switch as it was |
| `remove` | computer | Remove an entry in the middle of a list, a section and two missing keys, then add an entry to the list | The later entries move down by one, the section goes with its entries, the missing keys change nothing, and the new entry follows the last |
| `save` | computer | Start with a valid key no part reads, remove a list, set a new one of entries, save and read the file back | The file holds the unread key, the new list one entry to a line, and no trace of the old list. `saveStatus()` follows the write |
| `round-trip` | computer | Start with a schema-valid file of numbers, an unset value and lists of values, sections and lists, save it, then start a second config on the saved file and save that | Neither start writes a log line, the second file equals the first, and the second config reads the nested values |
| `save-busy` | computer | Save, change a value and save again before the first write has ended | The second save is refused, and the file holds the first |
| `save-full` | computer | Fill the tree with values whose text takes more than the largest file, and save | The save is refused with a log line, and the file stays as it was |
| `write` | computer | Write a read config's text into a buffer large enough and into one too small, then write a rejected config's text | The text equals the saved file, the small buffer is refused with no character written, and the rejected config gives an empty text |
| `source` | computer | Ask before the start, then start without a file, with one that does not parse, with one too large and with a valid one | `source()` gives MISSING before the start and without a file, REJECTED for the broken and the large file, and FILE for the valid one |
| `card` | Teensy | Write a schema-valid config file to the card, start a config on it, set two values, save, then start a second config on the saved file | The saved file holds both changes, and the second config reads every value of the first |
| `heap` | Teensy | Start a config on the file of `card` and compare the heap's use before and after | The heap holds as many bytes after `begin()` as before |

### Config settings

The program `config-settings` checks the functions that read each driver's and component's settings from the [config](components/config.md). Its computer tests hand the config the text of a file on a fake card.

| Test | Runs on | Steps | Passes when |
|---|---|---|---|
| `defaults` | computer | Read every part's settings without a file | Every setting holds its default |
| `values` | computer | Read every part's settings from a file that holds each key inside its range | Every setting holds the file's value |
| `clamp` | computer | Read every part's settings from a file whose values lie past both ends of their ranges or between whole units, without the schema's rules | Each setting holds the nearer end of its range, and a fraction rounds to the nearest whole unit |
| `lamps` | computer | Read the lamps' and the lighting's settings from a file with strips, playfield lamps of one LED and of several, LED shares and LEDs for the smaller adapter for some of them, and named groups | Every group holds its chain, LEDs, hidden stretches and heights, the lamps and the named groups come in the file's order with their names, LEDs, shares, LEDs for the smaller adapter and lamps, a lamp without a share holds the even share, the lighting takes the playfield's load from the lamps' LEDs and shares, and the lighting takes the adapter, each chain's LEDs and those of the perimeters and the ceiling |
| `lamp-mistakes` | computer | Read the lamps' settings from a file with a name past the longest, hidden stretches and heights that are no pairs, LED shares of names no lamp has, and LEDs for the smaller adapter that are none of their lamp's | Each is left out, and each kind gives one warning with its count and the first of them |
| `ir-entries` | computer | Read the IR channels from a list of more entries than there are channels, whose first entries lack a channel, a build value or an order | The first entries up to the channels' count come with one warning. An entry without a channel gets one the driver leaves out, one without build values gets 0 there and one without an order gets its place in the list |
| `hit-targets` | computer | Read the hit targets from a list with a target on E-11, a bell on E-6, entries on E-3, on a foil and on E-11 again, and entries whose event is another type, has the number 0, has no number or is missing, then read them without a file | The target on E-11 and the bell on E-6 come in their order with their events. The pins come with one warning and the events with another, each with its count and its first entry. Without a file the stock targets come |
| `switch-pins` | computer | Read the switches' pins from a file that moves two of them and puts hit targets where they were, then with every switch left out, then with the toggle switch on a button's pin, then with it on a stock target's | The switches and the targets take their pins, those of a switch left out included. The clash gives all three defaults with one warning, and the stock target is left out with another |

### Card service

The program `card-service` checks the [card service](components/card-service.md). Its computer tests play the computer through a link in memory, whose commands reach the service through the [command input](io/command-input.md), and run on a fake card. Its `Teensy` test writes its files to `/tests/card-service/` on the card.

| Test | Runs on | Steps | Passes when |
|---|---|---|---|
| `hello` | computer | Greet the service with a word, then greet one whose card failed | The answer carries the word, READY with the card and the firmware's version and build, and FAIL without |
| `put` | computer | Send a file in three chunks, then a shorter file to the same path, then a file whose path holds a space | Each chunk is answered once it is on the card, the last one with `CARD DONE`, and the card holds each file whole. The shorter file leaves nothing of the longer one |
| `empty` | computer | Send a file of no bytes over a file on the card | `CARD DONE 0` answers, and the file on the card is empty |
| `checksum` | computer | Send a chunk with a wrong checksum, then the same chunk with the checksum `zlib.crc32()` gives | The first is refused with nothing written, and the second lands |
| `refusals` | computer | Send paths that are not full, hold `..` or are too long to `PUT`, `GET`, `LIST` and `MOVE`, a `MOVE` without its tab, a size that is not a number, a chunk without a file, an unknown command, and chunks that are empty, too large, past the file or malformed | Each command is refused with `CARD FAIL` and ends the file it came in |
| `card-fails` | computer | Send a chunk the card refuses to write | `CARD FAIL` answers, and the file ends |
| `quiet` | computer | Start a file and stay silent, then start one and stop inside a chunk | Each ends with `CARD FAIL` once 2 s have passed without a byte, and not before |
| `restart` | computer | Send `CARD RESTART` | The restart comes 100 ms after `CARD RESTARTING`, and not before |
| `slow` | computer | Send a file whose bytes arrive one at a time | The card holds the file whole |
| `get` | computer | Get a file of three chunks, a missing file, and a file that grows after its first chunk | Each chunk comes behind its line with its checksum and its place in the file, then `CARD DONE`. The missing file comes as empty, and the growing one at the size it had |
| `get-from` | computer | Get a file whose path holds a space from a byte inside it, from its end, from past its end, with a start that is no number and with a path that is not full | The chunks start at the byte, behind the size of the whole file. The starts at and past the end send no chunk, and the last two answer `CARD FAIL` |
| `get-large` | computer | Get a file larger than one read of the card, then get it again through a link with room for three answers | The file comes whole from reads of 32 KB. The pass in which a read ends sends three of its chunks and the next pass three more, and with less room the rest leave once room comes, in order |
| `list` | computer | List the root, a directory of more entries than one page holds, and a missing directory | Every entry comes once with its kind and size, then `CARD END` with the count. The missing directory fails |
| `move` | computer | Move a part file over the config, then move a missing file | The config holds the part file's bytes and the part file is gone. The second fails |
| `no-room` | computer | Get a file while the link takes no answer, then give it room | Nothing leaves without room, then every answer leaves once, whole and in order |
| `delete` | computer | Delete a file, an empty directory, a directory that holds a file, a missing path and the root | The file and the empty directory go. The other three answer `CARD FAIL`, and the full directory keeps its file |
| `guarded` | computer | Guard a game's directory inside a file being received into it, then send `PUT`, `MOVE` and `DELETE` into it, onto it and onto a directory that holds it, the same outside it, `CHECK`, get a file of it, and lift the guard. Then guard a replay and send the same commands onto it and its folder, get it, delete another replay, and lift the guard | The chunk and every command on the directory or the replay, inside it or holding it answer that the running game uses the path. The commands outside them, `CHECK` and the gets work, and the move into the directory and the replay's deletion work once each guard is lifted |
| `check` | computer | Check five resources: one in place over several reads, a missing one, one with other bytes of the same size, a shorter one and a seed the machine changed. Remove the seed and check again | The answers read OK, MISSING, OUTDATED, OUTDATED and OK, then MISSING for the removed seed. The largest read asks for the whole buffer of `CHECK` |
| `start-look` | computer | Start the service on the same card, then on a card that holds its only resource | The first start writes one warning with the count of missing resources and those of another size and the first of them, and answers nothing. The second writes none |
| `card` | Teensy | Send a file of three chunks of the largest size through a link in memory and the command input onto the card, get it back, list its directory, move it and delete it | The answers end with `CARD DONE`, the file comes back whole, the listing names it with its size, the move answers `CARD MOVED`, the deletion `CARD DELETED`, and no step of the service takes longer than a millisecond |

### Lamps

The program `lamps` checks the [lamps component](components/lamps.md). Its computer tests run on a fake lighting driver and a stand-in of FastLED's colors, palettes and curves.

| Test | Runs on | Steps | Passes when |
|---|---|---|---|
| `effects` | computer | Start every effect on a fake lighting driver and step the clock through it | Each lamp shows the color its [effect](components/lamps.md#effects) gives at every moment, `run()` moves its pattern one lamp per step in its direction, and a brightness outside 0 to 1 counts as the nearer end |
| `overlap` | computer | Blink a lamp for one mode, lay effects of two modes of higher priority over it, then remove those modes one by one | Each removal shows the effect below, and the blink goes on in its old rhythm |
| `six-modes` | computer | Set one lamp for six modes | The sixth effect is refused and counted, and the five before it stay |
| `separate` | computer | Give two playfield lamps of one mode a blink and a steady color, then clear the steady one | Each lamp shows the effect set on it, and the blink goes on in its rhythm after the other lamp's clear |
| `spans` | computer | Configure the three playfield sections with lamps of one LED and of several, in and out of order, and leave some LEDs to no lamp, then set each lamp to a different color | Each LED shows an even share of its lamp's color, and an LED no lamp takes stays dark |
| `ambient-budget` | computer | On a whole layout, set the ambient lights to white, yellow and single colors beside a white and a dark playfield with both profiles. Then set a brightness above and below what the cap leaves, and pulse the ambient lights to white | Each color gets the brightness the [lighting design](../parts/lighting/design.md#current-ceiling) derives, and the whole stays under the cap. A brightness above what is left changes nothing, one below it holds, and the limit the lamps name is the color's and stays the same through the pulse |
| `ambient-steady` | computer | Light the ambient lights white, let the whole playfield blink, then turn it dark | The ambient lights dim in the frame the playfield lights up and stay so through the blinking. They brighten step by step only once the playfield has stayed dark |
| `led-shares` | computer | Configure lamps of several LEDs at the even share, at a given share and at a share past 1, light them, light the lowest step of red on a lamp of three LEDs, then lower the playfield brightness to a half and to 0 | Each LED shows its lamp's share of the color, at most the whole color. Three LEDs at the even share sum to the color of one LED at the whole color. The lowest step stays lit on every LED. The brightness scales the share, and 0 turns every LED dark |
| `leds-3a` | computer | Light lamps of one to several LEDs with both profiles, some with the LEDs named that the smaller adapter lights, one of them by another lamp's LED | With the smaller adapter a lamp of three LEDs or more lights every second one from its first, a smaller one lights all, and a lamp with named LEDs lights those. The lit LEDs share the color and the others stay dark. A name of another lamp's LED changes nothing. With the larger adapter every LED lights |
| `names` | computer | Read the lamps' and the named groups' names, light a lamp by its name, start effects on a name no lamp and no group has, and run a chase along a named group | Each name reads in the config's order, only the named lamp lights, the unknown name reaches no lamp, and the chase lights the group's lamps in the group's order |
| `parts` | computer | Read each lamp's place in a named group, take a part that reaches past the group's end, and run a chase on the group's last two lamps as a part | Each lamp gives its place, the part stops at the group's end, and the chase on the part lights each lamp at the moment a chase over the whole group would |
| `raise` | computer | Set `ambient`, then the left perimeter, then `ambient` again for one mode, then raise the left perimeter and the ceiling | The later `ambient` covers the perimeter until the raise, the raised perimeter shows over it, and the ceiling stays as it was |
| `chains` | computer | Place the playfield's lower section on chain A, the ceiling on a chain past F and the upper section on chain A as well, then light the lower section's lamps | `chainLeds()` refuses the two misplaced groups, they hold no lamps, and the lower section lights on chain A |
| `gaps` | computer | Configure the right perimeter with two hidden stretches, run a chase along it, then run one after `skipGaps()` | No hidden LED lights. The first chase takes the same time for every LED, hidden or not. The chase after `skipGaps()` lights the visible LEDs one after the other at an even pace. The smaller adapter's profile takes every second visible LED |
| `sync` | computer | Configure both perimeters with 79 LEDs and hidden stretches of different length and place, and start a chase on both in one pass, on both profiles | In every frame where both perimeters light an LED, they light the same LED. Both light their last lamp in the same frame |
| `heights` | computer | Give the perimeters of `sync` heights that make the right one run sideways for a stretch, with one height out of order on the left, and start a chase on both in one pass | In every frame, the LEDs both perimeters light lie less than one LED spacing apart in height. Both light their last LED in the same frame. The height out of order is left out |
| `path-gaps` | computer | Run a chase along `perimeter` over the perimeters of `sync` | The chase lights the visible LEDs up the left and down the right one after the other at an even pace, without a pause at either hidden stretch |
| `groups` | computer | Configure chains of different lengths, read every group's size on both profiles, take parts of the playfield at and past its end, and run a wipe along `ambient` | Each group holds the lamps its chains and the profile's perimeter step give, a part past the end is cut there, and the wipe starts at the left perimeter's first lamp |
| `millis-wrap` | computer | Start a blink, a fade and a color with `lasting()` on three playfield lamps shortly before `millis()` wraps | The blink keeps its rhythm, the fade its pace and the lasting color its end across the wrap |
| `since` | computer | Date a pulse on a lamp and on a strip back by half a period, date a pulse ahead of now, date a fade back by half its time, and date a color back with `lasting()` after it | Each pulse dated back shows the color of half a period at once. The pulse dated ahead starts now. The fade shows half its way from the color the lamp showed when it began. The color ends where `lasting()` set its end |
| `one-warning` | computer | Configure a section with lamps without a name, with a name taken, without LEDs, with LEDs past the section and with LEDs taken, named groups without a name, with a name taken and with unknown lamps, and a perimeter with two heights out of order | Each kind of mistake gives one warning, which names how many lamps, groups or heights it concerns and the first of them, and only the lamps and groups without a mistake are kept |
| `brightness-held` | computer | Set both brightnesses, read them back, set them past both ends, then clear the lamps | Each reads back as set, held inside 0 to 1, and the clear sets both to 1 |
| `no-room` | computer | Begin the lamps on a heap that refuses each of their arrays in turn, make every kind of call, then begin again with room | The first `begin()` returns false, `failed()` reports the lights without room, every group holds no lamps and `update()` shows nothing. The second one lights every lamp. A `begin()` with room takes the bytes `roomBytes()` gives |
| `frames` | Teensy | Run effects on every group for a minute | `update()` hands on one frame per frame period, and no `show()` waits for the frame before |
| `layout` | bench | Light each group and each named part in turn, with its name on the serial monitor | Each lights where the [lighting design](../parts/lighting/design.md#light-layout) places it, and nothing else lights |

### Ambient budget

The program `ambient-budget` checks how bright the [lamps component](components/lamps.md#brightness) lets the ambient lights be under the lighting's cap.

| Test | Runs on | Steps | Passes when |
|---|---|---|---|
| `hues` | computer | Work out what single colors, mixes, dim colors and black count | A color counts as though its strongest channel stood at full value, a mix rounds up, and black counts nothing |
| `design` | computer | Work out the brightness of white, yellow and the single colors for the planned layout, beside a white and a dark playfield, with each adapter | Each is the brightness the [lighting design](../parts/lighting/design.md#current-ceiling) derives |
| `cap` | computer | Work out the brightness for every draw a color can have and for rooms from none to the smaller adapter's cap | The lights stay inside the room, and one step more would pass it |
| `led-most` | computer | Work out one LED's limit for every draw a color can have, with and without a limit on white | No color draws more than white at its limit, and without a limit every color reaches full brightness |
| `reserve` | computer | Let the playfield's draw blink, end it, then raise it again | The reserve holds through the blinking and for its hold time, then falls evenly to what is drawn, and a rise counts at once |
| `wrap` | computer | Let the time wrap while the reserve holds | It holds and falls as without the wrap |

### Show player

The program `show-player` checks the [show player](components/lamps.md#shows), which reads `.lights` files and plays them on the lamps. Its computer tests run on the lamps over a fake lighting driver.

| Test | Runs on | Steps | Passes when |
|---|---|---|---|
| `read` | computer | Read a show with every effect, a lamp, a group, `playfield`, a strip, a palette and a step timed from the step before | The name, the length, the effects and the tracks read as the file gives them, and the step timed from the step before starts that long after it |
| `mistakes` | computer | Read a file with one of each mistake the reader knows | Each mistake is reported once with its line and column, and the player keeps no show |
| `too-many` | computer | Read a show of one effect more than the player holds | The show is refused with one problem |
| `steps` | computer | Play three steps at their times and look again past the last one's time | Each step starts at its time, and the step looked at late shows what its time gives |
| `cover` | computer | Lay track 2 over one lamp of an alternating track 0 for a while, and start a step of track 1 on that lamp meanwhile | Track 2 shows on the lamp and hides track 1. Afterwards the lamp alternates in step with the lamp beside it |
| `restore-run` | computer | Cover one lamp of a chase along a group for 100 ms | Once uncovered, the lamp lights when the chase's head reaches its place in the group |
| `restore-fade` | computer | Cover a fade halfway along its time and uncover it | The fade goes on from the color shown and still reaches its color on time |
| `same-track` | computer | Set a group on track 1, then one lamp of it on track 1 for 100 ms | Once the later step ends, the lamp shows the track below and the rest of the group keeps the earlier step |
| `strips` | computer | Set `ambient` on track 0, the left perimeter on track 1 for 100 ms, then `ambient` again on track 0 | The perimeter stays above the later `ambient` while its effect lasts and shows `ambient` after it, and the ceiling shows the later `ambient` |
| `clear` | computer | Clear a track that covers a lamp of a lower track and a lamp without one | The lower track shows again, and the other lamp goes dark |
| `rounds` | computer | Play a show that loops past its length and stop it, then a show that does not loop past its length | The show that loops starts its steps again, `stop()` removes its effects, and the show that does not loop stops and keeps its last effects |

### Bumpers

The program `bumpers` checks the [bumpers component](components/bumpers.md). Its computer tests hand it driver events made up as the solenoid driver publishes them, on lamps whose frames a fake lighting driver keeps.

| Test | Runs on | Steps | Passes when |
|---|---|---|---|
| `hit` | computer | Feed a `SOLENOID_HIT` of each sensed solenoid and a second of the third, read the hits of every bumper and of numbers outside 1 to 3, then call `reset()` | Each hit gives `BUMPER_HIT` with its bumper from 1 to 3 as its source and the hit's time. The hits count for their bumper, a number outside 1 to 3 has none, and `reset()` clears them |
| `other-events` | computer | Feed a `SOLENOID_HIT` of a solenoid past the bumpers and a `TOGGLE_SWITCHED` | That hit is taken without a pinball event, and the other event is left to the next component |
| `lamps` | computer | Light each lamp of the bumper section alone, then the whole section, then lamps 0 and 5 | Each lamp lights its LED alone, the section lights its four LEDs, and lamps 0 and 5 light nothing |

### Rotating sea lion

The program `rotating-sea-lion` checks the [rotating sea lion component](components/rotating-sea-lion.md). Its computer tests hand it driver events made up as the driver publishes them.

| Test | Runs on | Steps | Passes when |
|---|---|---|---|
| `shot` | computer | Feed `ROTOR_STOPPED` events of movements short of the set angle and beyond it, both ways | Only the movements of at least the set angle give `SEA_LION_SHOT`, each with its whole angle in degrees, positive clockwise seen from above, and the time of the rest |
| `first-rest` | computer | Start the component at a position, then feed a `ROTOR_STOPPED` beyond the set angle from it | The `SEA_LION_SHOT` carries the angle from the start position, and the start position itself is never reported |
| `turns` | computer | Feed shots that complete turns both ways, then call `reset()` | `completedTurn()` and `turns()` follow the shots, and `reset()` clears the turns and the progress toward the next one |
| `reset-moving` | computer | Call `reset()` while the sea lion moves, let it come to rest, then shoot it once more | The movement that `reset()` came into gives no `SEA_LION_SHOT`, and the next shot counts from its rest |
| `other-events` | computer | Feed `ROTOR_MOVED` and events of other drivers | `ROTOR_MOVED` is taken without a pinball event, and every other event is left to the next component |
| `rocking` | computer | Without `setShot()`, feed movements far out and back that rest a few degrees apart, then a rest just short of the default angle, then half a turn | Only the half turn gives `SEA_LION_SHOT` |
| `pieces` | computer | Feed a slow turn that rests three times short of the set angle on the way, then a further short rest and a quarter turn | The third rest gives one `SEA_LION_SHOT` with the angle of all three pieces, and the quarter turn one with the angle from there |
| `vibration` | machine | Nudge the machine while the bumpers fire, and turn the sea lion by less than the set angle | No `SEA_LION_SHOT` comes |
| `ball` | machine | Shoot balls at the sea lion | Each shot that turns the sea lion past the set angle gives one `SEA_LION_SHOT` in the direction it turned |

### Hit targets

The program `hit-targets` checks the [hit targets component](components/hit-targets.md). Its computer tests run the contact driver and the port expander with both chips on a fake I²C bus, and a test runs the main loop's passes. A contact on the bench is a wire from GND to its pin.

| Test | Runs on | Steps | Passes when |
|---|---|---|---|
| `at-start` | computer | Begin the contact driver with E-6 closed, keep it closed for twice the [hold time](components/hit-targets.md#stuck-target) before the first pass, then open it | The bell fails only from the hold time after the first pass, and works again once the contact opens |
| `events` | computer | Close and open each contact on E-4 to E-7, then close E-1 | Each closure gives the stock target's event, `TARGET_HIT` 1 and 2 and `BELL_HIT` 1 and 2, with the moment INT fell. E-1's closure goes on to the next component without an event |
| `repeated` | computer | Close a bell's contact again after it was open for just under the [bell's open time](components/hit-targets.md#repeated-contact-at-a-bell), then after that time, then do the same with a stand-up target, and hand over a bell's closure without an open time | The bell gives no `BELL_HIT` for the early closure and one for the later, however long it was closed before. The stand-up target gives `TARGET_HIT` both times, and the closure without an open time gives `BELL_HIT` |
| `hold` | computer | Close each contact on E-4 to E-7 for longer than the hold time and open it, then hold E-1 and E-2 closed far longer | Each target fails from the hold time after its closure, as its part with code 0, and works again once its contact opens. E-1 and E-2 fail nothing |
| `unnoted` | computer | Ring a bell and let it open, then close it again and ask before a pass notes the closure | The bell works until a pass notes the closure, which counts from the moment INT fell |
| `contacts-failed` | computer | Hold a stand-up target closed past the hold time while every read of the port expander fails, then let one work | No target fails while the contacts have failed, and the target fails with the working read |
| `wrap` | computer | Hold a stand-up target closed from just before the wrap of `nowUs()` for longer than its range | The target fails from the hold time on and stays failed at every pass |
| `configure` | computer | Configure a target on E-11, a bell on E-6 and targets on a foil, on E-3, on E-9, past E-16, on E-11 again, of another type and with the number 0, then close E-11, E-6 and E-4 for longer than the hold time | Only the first two are taken, in their order. E-11 gives `TARGET_HIT` 3 and fails as part 0, E-6 gives `BELL_HIT` 1 and fails as part 1, and E-4 gives no event and fails nothing |
| `fitted` | computer | Ask for the events of the configured targets, for two others, and for a stock target of a contact driver that has not begun | Only the events of the configured targets count as fitted |
| `moved-switch` | computer | Configure targets on E-3 and E-12 with the toggle switch moved to E-12 | Only the target on E-3 is taken |
| `idle` | Teensy | Begin with every contact open and run the main loop's passes for two seconds | No target is reported failed |
| `stuck` | bench | Hold bell 1's contact at GND for longer than the hold time, then let go. It sits on E-6, and on E-11 where the first MCP23008 does not answer | Bell 1 is reported failed as its part with code 0, between the hold time and one check of the monitor after its closure, and recovered once the wire lets go |

### Drain

The program `drain` checks the [drain component](components/drain.md). Its computer tests run the contact driver and the port expander on a fake I²C bus, a configured IR driver that names the drain's and the exit's channels, and the servo's fake, which notes its target. A test runs the main loop's passes.

| Test | Runs on | Steps | Passes when |
|---|---|---|---|
| `at-start` | computer | Begin the contact driver with the front foil closed, hand the component a closure before its first update, then run the first pass | Neither the closure nor the first pass gives an event, and `stored()` gives 1 |
| `stored` | computer | Close the front foil, then the back foil, rock the back ball off its foil and back, then close both foils of an empty store in one read | Each ball gives `BALL_STORED` with the balls stored and the time of its closure, the rocking ball gives nothing, and the two balls in one read give two events, 1 and 2 |
| `foil-flicker` | computer | Open both foils under their resting balls and close them. Then release and let the front foil flicker during the waits and turns | `stored()` stays 2 and no event comes. The release keeps its times, and `BALL_RELEASED` counts one ball left |
| `drain-stored` | computer | Drain a ball the foils do not show, then one they show | The first gives `BALL_STORED` after the [store time](components/drain.md#counting-the-balls), and the foils add none later. The second counts once, as its foil closes |
| `roll-in` | computer | Drain two balls one after the other and release one, with each foil closed, open or flickering in every combination | Each ball gives one `BALL_STORED`, and the release leaves one ball. The second ball rolling forward gives nothing |
| `known` | computer | Release one of two balls, let it drain and wait until it counts as stored, then report a further drain. Then count a store with one ball | `known()` stays 2 all the way and never passes it. The store with one ball gives 1 |
| `confirm` | computer | Confirm a ball the foils do not show just after a drain, then after each of two releases. Confirm more balls than the machine holds, then fewer than the count | The count rises to the confirmed balls without a `BALL_STORED`, and no ball counts twice. A ball outside the store counts as back, and a confirmed ball can be released. The count stays at 2 at most and never falls |
| `reset` | computer | Confirm a ball and end the game, with its foil open all the time and closed once. End the game during a release and after a failed one, with a confirmed and with a counted ball. Let a ball reach the exit as the separator returns | A confirmed ball leaves the count unless its foil has shown it, and so does the ball of a failed release. The separator returns, and no `RELEASE_FAILED` follows. The ball at the exit gives `BALL_RELEASED` |
| `count-holds` | computer | Let the release of a counted ball fail with its foil open, then release it. Then let something else move the separator while a ball leaves | The failed release keeps the ball counted. After the foreign move the count matches the foils |
| `release` | computer | Release from an empty store, then twice in a row from a full one. Let the exit see the ball, then release the last ball and store a new one | The empty store and the second release are refused. The exit's ball gives `BALL_RELEASED` with the balls left and moves the separator back. The release lasts until the separator has arrived, and the new ball counts as the first |
| `release-jiggle` | computer | Release a ball that reaches the exit only during a turn of the second round | Each round starts once the wait has passed and turns the separator at the turns' speed. The exit's ball gives `BALL_RELEASED` at once and ends the turns |
| `release-failed` | computer | Release a ball that never reaches the exit and wait. Let it leave later, once by a shake and once in a further release | `RELEASE_FAILED` comes after the last round. The separator stays out and still, and the ball stays counted. The late ball gives `BALL_RELEASED` and sends the separator back |
| `release-config` | computer | Release with one round of two turns and with no round, with a fast and a slow servo | The wait, the rounds, the turns, their pause and their speed are those set. The wait lasts at least the servo's travel |
| `exit-faults` | computer | Let a second ball pass the exit while the separator returns, then one outside a release with the back foil closed and open | None gives an event, and each writes a warning. Only the ball that left its foil lowers `stored()` |
| `other-events` | computer | Feed `BALL_DRAINED`, the beam's and an idle exit's readings, another sensor's ball, a hit target's closure and a coil's hit, then feed the events of other parts and a drain during a release | `BALL_DRAINED` goes through with source and payload 0, the readings of the beam and the exit give nothing, and the other events go on. Only the exit's ball ends the release |
| `lamp` | computer | Light the drain lamp | Its LED lights alone |

### Scoop

The program `scoop` checks the [scoop component](components/scoop.md). Its computer tests run the IR driver on a fake IrPhases and the solenoid driver on the fake pins and timer, on lamps whose frames a fake lighting driver keeps.

| Test | Runs on | Steps | Passes when |
|---|---|---|---|
| `ball` | computer | Put a ball over the scoop's channel, let it rest, then take it away | The ball gives `BALL_IN_SCOOP`, `holding()` and `heldMs()` follow the IR driver's state, and the release gives `BALL_LEFT_SCOOP` with the milliseconds it rested |
| `other-events` | computer | Put a ball over another sensor's channel, then feed a coil's hit with the scoop channel's number | Both events go on without a pinball event |
| `no-channel` | computer | Start an IR driver whose entry for the channel names no sensor, and put a ball over it | Every event goes on, and no ball rests in the scoop |
| `fire` | computer | Fire before the solenoid driver has begun, then after, twice in a row and once after the cool-down | The driver that has not begun pulls nothing. The scoop's coil pulls once, the second call is refused, and the call after the cool-down pulls again. No other coil pulls |
| `lamp` | computer | Light the scoop lamp | Its LED lights alone |

### Sounds

The program `sounds` checks the [sounds component](components/sounds.md). Its computer tests run it on a fake audio driver, whose channels are the driver's channels and play from a fake card. Its `Teensy` and `bench` tests run it on the audio driver, and its `Teensy` test listens through a tap behind the master gain, as the [audio](#audio) program does.

| Test | Runs on | Steps | Passes when |
|---|---|---|---|
| `channels` | computer | Play effects until every effect channel is busy, then one more | The music keeps its channel, each effect takes a free channel, and the extra one replaces the effect that started first |
| `video-sound` | computer | Play music, then a video's sound, and let it end | The video's sound takes the music's place, the music goes on from where it stood, and no `MUSIC_ENDED` comes for the video's sound |
| `video-sound-top` | computer | Start a mode's track at the highest priority and stop the track below while a video's sound plays, then let the video's sound end, and play a video's sound with no track | The video's sound plays on, the mode's track starts from its beginning once the video's sound has ended, and with no track the music stays off |
| `tracks` | computer | Start tracks for three modes, two of them at equal priority, start a second track for one mode, then stop the track on top and let the next one end | Only the track of the highest priority plays, between the equal ones the later, a covered track is paused and resumes where it was paused, a second track of a mode replaces the mode's first, and a track below that is stopped leaves the track on top playing |
| `same-pass` | computer | Play a track and cover it with a second, then stop the second and start a third on top before the driver plays a block | The first track waits paused at the sample it was to go on from, and goes on there once the third stops |
| `music-ended` | computer | Let a track end, a looping track run, a track end right before another covers it, the end of a replaced track arrive late, and an effect end | Each track that played to its end gives `MUSIC_ENDED` once, with the key of its mode as the source, also when it is covered by then. A covered track that has ended never starts again. The looping track, the replaced track and the effect give none |
| `volume` | computer | Set both volumes across 0 to 1 and outside, their squares adding up to 1 at most | The driver gets the square of each percentage, and a value outside counts as the nearer end |
| `balance` | computer | Set music and effects whose squares add up to more than 1, then lower the effects, then call `reset()` | The driver gets both squares divided by their sum. Once the effects leave room, the music returns to the square of the volume it was set to. `reset()` hands the driver the scaled volumes again |
| `start-volumes` | computer | Start with the default starting volumes, then with the music at 1 and the effects above 1, then with the music below 0 | The defaults reach the driver squared and unscaled, the second start gives both a half, and the third gives the music 0 and the effects 1 |
| `names` | computer | Play names in the game's audio directory, and one too long | Each plays `/games/<id>/audio/<name>`, and the long one finds no file |
| `machine-names` | computer | While a game runs, play an effect and a track of the machine | Each plays `/audio/<name>` from the card's root |
| `failed-files` | computer | With a log begun, play an effect that plays out, an effect the card does not hold, an effect in another format and a mode's track the card does not hold | The log holds one warning for each of the three failed files, naming its path and why it failed. The missing track still ends with `MUSIC_ENDED`, and the effect that plays out writes nothing |
| `reset` | computer | Play on every channel with tracks waiting below, change the volumes, then call `reset()` | Every channel stops and gets the set volumes back, and no track goes on |
| `handover` | Teensy | Play a mode's track, lay a video's sound over it, and let the video's sound end | The tap records the track from its first sample up to where it was paused, the video's sound from its first sample, then the track going on from the sample where it was paused. The track glides out without a jump between neighboring samples, each sound glides in across its first block, and no `MUSIC_ENDED` comes |
| `resume` | bench | Play music, a video's sound in the middle of it, and let the video's sound end | The music goes on where it stopped, without a click |

### Screen

The program `screen` checks the [screen component](components/screen.md). Its computer tests run LVGL with a fake display driver. Its Teensy tests write `background.img`, a full-screen picture, `short.img`, the same picture cut off halfway through its pixels, and `icon.img`, a picture smaller than the screen with transparent pixels.

| Test | Runs on | Steps | Passes when |
|---|---|---|---|
| `widen` | computer | Change objects that start and end at every column, then two objects far apart in one refresh | Every rectangle the driver gets spans whole rows and covers the change, and a refresh hands the driver one rectangle |
| `gestures` | computer | Feed touch events of short and long touches, still and moving, onto a modal object, onto a button, onto no object and from beside a button onto it. Then rest a finger on a button, and delete a button under a resting finger | A tap is a touch inside the [tap limits](components/screen.md#touch), a hold is `TouchHeld`, the button gets the touch that comes down on it and none that slides onto it, each tap and hold reaches the game only when no object took the touch, and `takeGesture()` gives the host every gesture once. The resting finger gives the button a long press. The finger on the deleted button leaves without a press or a gesture, and the next touches land as usual |
| `slides` | computer | Take slides for three modes, two of them at equal priority, ask again for one mode, then remove the slide on top, while a button lies on each slide. Start an animation with `animate()` on two slides and one more on the covered slide | Only the slide of the highest priority shows, between the equal ones the later, the second call gets the same slide, only the button of the slide that shows takes a touch, the animations of covered slides stand still, and the next slide shows once the top one is removed, its animation going on where it stood |
| `hold` | computer | Take slides for two modes with a button at the same place on each, hold the slide on top, hold a mode without a slide, let the held slide go, then hold both | The held slide stays hidden and takes no touch while the one below shows. Letting it go shows it over the other, and with both held none shows. The mode without a slide changes nothing |
| `hide-overlay` | computer | Hide the game overlay layer, change its objects, show it again, then hide it and start a new game. Touch a button on the hidden layer and on the shown one | The changes show once the layer is shown, and the new game starts with its overlay layer shown. The button on the hidden layer takes no touch, which becomes a tap. The button on the shown layer takes it |
| `host-layer` | computer | Lay a button of the host's layer over a button of the game overlay layer and touch it, then hide the host's layer and touch it again. Show it again over a modal message box and touch it, then start a new game | The host's button shows and takes the touch in front of the overlay's button and of the message box. Hidden, the host's layer shows nothing, and the overlay's button takes the touch. A new game deletes the overlay's button and leaves the host's |
| `release-off` | computer | Press a button, slide off it and lift the finger there, then press it, slide off and back and lift the finger on it | The first lift gives no click, the second gives one |
| `swipe` | computer | Lay a button at the right edge. Move a finger from the right edge to the left and lift it, then tap, rest a finger and move a finger along the edge, tap the button there, and swipe over an object of the host's layer at the edge, shown and hidden. Swipe and tap on one that leaves the edge to the swipe | The swipe shows the edge touched, then the finger's x while it moves, then where it was let go, once, and reaches neither the button nor the game. The tap and the hold at the edge reach the game, the move along the edge makes neither, and the button takes its press once the finger leaves. Over the host's object no swipe starts, and the object takes the touch. Hidden, the swipe starts again. The object that leaves the edge lets the swipe start and takes the tap |
| `load` | Teensy | Load `background.img`, `short.img`, `icon.img` and a picture the card does not hold | `loading()` is true until each has loaded, the background and the icon show, and the short and the missing one make `failed()` true |
| `memory` | computer | Load a full-screen picture and smaller ones, release the full-screen one, reserve memory for a full-screen frame, then load until the memory is full | The frame gets the memory the full-screen picture freed, and a picture that finds the memory full makes `failed()` true |
| `show` | Teensy | Show `icon.img` in three images, delete the parent of one, then release the picture | The images show the same pixels, the other two stay when one is deleted, and `release()` deletes them |
| `layers` | bench | Create an object on the host's layer, a message box and an object on the game overlay layer, an object on a slide and an object on the background over `background.img`, then play a video on the slide | The objects lie over one another in the [order of the layers](components/screen.md#layers), the message box between the host's layer and the game overlay layer, the video and the slide's object in front of the background's objects, and the picture behind them |
| `taps` | bench | Tap the screen beside the button the test shows, rest a finger beside it, press the button, then put a finger down beside the button and slide it onto it | The tap and the hold reach the test as `ScreenTapped` and `ScreenHeld`, the button counts one press, and the finger slid onto the button presses nothing and makes no tap |
| `reset` | computer | Switch games while a picture and a frame of the stopped game still load | Every object, slide and image of the stopped game is gone, and the new game starts only once both have loaded and the picture memory is empty |
| `redraw` | Teensy | Change the whole screen in every refresh, once without a video and once beside a full-screen video, while the main loop measures its passes | No pass [waits](components/screen.md#drawing) for the driver, and the longest pass is the time LVGL renders |
| `restart` | computer | Call `restart()`, change an object while the fake display restarts, then let the display come back | The display driver's `restart()` is called once, no rectangle goes out while the display restarts, and the first refresh after it sends the whole screen once, with the change in it |
| `covered` | computer | Lay an object that fills the screen on a slide over an object that fills the background, then change the whole screen | LVGL draws the object on the slide and leaves out the one it covers. Once the slide is removed, the background's object is drawn again |
| `picture-covers` | computer | Show a full-screen picture without opacity on a slide over an object that fills the background, with an object in front of the picture, and change the whole screen. Then do the same with a picture that holds opacity | LVGL draws the picture and the object in front of it and leaves out the background's object, for an image created before the picture has loaded and for one created after. Behind the picture with opacity the background's object is drawn |
| `warnings` | computer | Observe the screen's warning subject, write the same warning twice, then call `render()` twice | No observer call comes before `render()`, the first `render()` calls the observer once with the list's version, and the second calls it no more |
| `bad-pictures` | computer | With a log begun, load a picture the card does not hold, a file that holds no picture and a picture cut off halfway through its pixels | Each load fails, and the log holds a warning for each that names its path and why it failed |
| `flipper-move` | computer | Offer three controls on a page of the host's layer out of order, two in one row and one below, then press the right and the left flipper button one at a time, and hold the right one past the wait for its partner | The first press shows the ring where the focus stands. Each further press moves it to the next control in reading order or to the one before, around from the last to the first. The held press moves the focus once the wait ends, and its release moves it no further |
| `flipper-both` | computer | Press both flipper buttons within the wait, then press them further apart, then press both on a checkable control twice | The press of both clicks the focused control once and moves no focus. Presses further apart move the focus back and on. The checkable control toggles with each press of both |
| `flipper-repeat` | computer | Hold the right flipper button over a row of five controls | The focus moves once the wait ends, again after the repeat delay and then once per repeat period, and the release moves it no further |
| `flipper-ring` | computer | Press a flipper button, touch the screen beside every control, then press it again. Then focus a control that fills its parent | The ring shows in the bulb's color outside the focused control from the press on, the touch hides it, and the next press shows it on the same control. The control that fills its parent carries the ring inside its edge |
| `flipper-reach` | computer | Offer a control right on the host's layer, a control on a page under a dialog that holds a control, a control on a page parked beside the screen, a withdrawn control, hide the host's layer, and offer a game's control under a message box while the game waits for a choice | The control right on the host's layer, the covered controls, the parked one and the withdrawn one take no focus, and the presses of the first and the hidden layer's reach the game. The dialog's control takes the focus, and the page's control takes it once the dialog closes. The game's control takes it once the message box closes |
| `flipper-scroll` | computer | Step the focus through a list of five controls, two of which lie out of its sight | The focus reaches a control out of sight, and the list scrolls it into sight |
| `flipper-game` | computer | Press each flipper button with no control offered, then with a game's control offered, before and while the game waits for a choice, then with a page of the host's layer over it | The presses reach the game as `FlipperPressed` and `FlipperReleased`, the left button as 1 and the right as 2. The game's control takes the focus and the press of both only while the game waits for a choice. A release follows its press to the game. The host's control takes the focus before the game's |
| `flipper-step` | computer | Step the focus from one control to the next and back, once with the focused control keeping the focus | The focused control gets the step before the focus leaves it and the next control gets it as the focus arrives, both with the direction. A control that keeps the focus holds it |
| `flipper-preferred` | computer | Press one flipper button and then both while the ring is hidden, on a page with a preferred control and on a page without one | The first press moves the focus to the preferred control and hands it the step. The press of both clicks it. Without a preferred control the press of both only shows the ring |
| `power-lost` | bench | Show `background.img`, then pull the 5 V lead from the module's Vin for about two seconds and plug it back in. On `DEVICE_RECOVERED` of the touch controller, call `restart()` as the host does | `restarting()` of the display is true from the call until the panel is back, the picture shows again, and the Teensy keeps running |

### Video player

The program `video-player` checks the [video player](components/video-player.md). Its computer tests run LVGL with a fake display driver, a fake card and the sounds on a fake audio driver. Its Teensy tests write `loop.rgb`, a full-screen movie of four seconds whose top left pixel holds the frame's number, with `loop.wav` as long as the movie, `viewport.rgb`, a smaller movie, and `sync.rgb`, which flashes white every second, with `sync.wav`, a click every second.

| Test | Runs on | Steps | Passes when |
|---|---|---|---|
| `play` | computer | Play a name with and without `sound` | The video player reads `video/<name>.rgb` frame by frame into its memory, one second ahead, and with `sound` the sounds get `audio/<name>.wav` as the video's track once the first frames have landed |
| `movie-ends` | computer | Let the video run out while its sound still plays | The sound ends, the music goes on, and `MOVIE_ENDED` with the key of the mode that holds the video's slide reaches the game from the video player's next `update()` |
| `stop` | computer | Stop a video and its sound | Both stop, the music goes on, and the memory of the frame is free again |
| `no-room` | computer | Play a full-screen video while the picture memory is full, then a video in a viewport beyond the screen, both while another video plays | `play()` returns false both times, the sounds get no call, and the video playing goes on. The log holds a warning that names the video the full memory refused |
| `host-layer` | computer | Play a short video in a viewport on the host's layer to its end, then play one, hide the host's layer and play one there | The video's image stays hidden until its first frame and LVGL's refresh goes on beside it. The video ends without `MOVIE_ENDED`, the hidden layer stops the second video, and `play()` returns false on it |
| `owner` | computer | Play a video on the slide that shows, then one in a viewport on a hidden slide and one on no slide, then a second one on the slide that shows | `play()` returns false for the hidden slide and for no slide while the first video goes on, and the second video on the slide that shows replaces the first |
| `hidden` | computer | Show a slide of higher priority over a playing video's slide, then one of equal priority, then remove a playing video's slide, and lay an object over the whole viewport of a playing video | The video and its sound stop each of the first three times, the music goes on, and no `MOVIE_ENDED` comes, while the video under the object plays on |
| `late-card` | computer | Hold a frame's read back past its 40 ms, in a video without sound | The frame on the screen stays, the frame due then follows, and the video keeps pace with its start |
| `played` | computer | Ask how far a video has played before its first frame has landed, on its first frame at once, later within that frame and past its end, after three frames, for another viewport, and after the stop | The time starts at nothing with the first frame, counts on while the frame stands, and holds just short of the next frame's start while that frame has not shown. After three frames the time lies in the frame on the screen. Nothing comes back before the first frame, for the other viewport and after the stop |
| `short-sound` | computer | Play a video whose sound ends before its last frame, and one whose sound file is missing | Each video plays on by the clock from the frame it stands at, the screen keeps refreshing, and each ends with `MOVIE_ENDED` |
| `sound-clock` | computer | Hold the sound back for a while as a video with sound plays, then let it go on | The frame on the screen stays while the sound waits, and the video then goes on with the frame that belongs to the sound |
| `late-end` | computer | Play a video with a sound exactly as long, and hold the sound's `SOUND_ENDED` back after the sound has run out, then let it through | The video stays at the frame its sound reached and ends with `MOVIE_ENDED` within a few frames of the sound's end |
| `covers` | computer | Play a video that fills the screen over an object that fills the background, then stop the video | LVGL draws the object in none of the video's frames and draws it again once the video has stopped |
| `bad-files` | computer | With a log begun, play a video the card does not hold, then one whose file holds three frames and three bytes more | The log holds a warning that names the missing video and one that names the other with its size and its frame size. The second video still plays |
| `frames` | Teensy | Write a file of several megabytes, then play `loop.rgb` with its sound in a loop for ten minutes. Meanwhile play a sound on each of the other audio channels, write to the card every second and run the game's load: a dark light frame at the lamps' frame period on chain F, where no LED is wired, and the touch driver's reads | From the second frame on, every frame follows the one before within its 40 ms, none is skipped, and each is the frame that belongs to how far its sound has played. No channel's sound misses a sample for want of data, and the loops of the sound leave no gap |
| `viewport` | bench | Play `viewport.rgb` in a viewport on a slide over a full-screen picture on the same slide, with a caption created after the viewport | The video fills only its viewport, the picture shows around it, and the caption lies in front of the video |
| `missing-movie` | Teensy | Play a video the card does not hold | It ends at once with `MOVIE_ENDED`, and nothing else changes |
| `sync` | bench | Play `sync` while music runs | Each flash comes with its click, and the music goes on where it stopped once the movie ends |

### Slide

The program `slide` checks the slide reader, which fills a slide's widgets from a game's slide or a host's layout, and the slide, which builds them into LVGL objects. Its computer tests run LVGL on a display that draws nowhere.

| Test | Runs on | Steps | Passes when |
|---|---|---|---|
| `read` | computer | Read a host's layout with every kind of widget, every key and widgets inside widgets | Every key reads as the file gives it, and the widgets keep their nesting |
| `mistakes` | computer | Read a game's slide with one of each mistake the reader knows, a host's widget and a host's key among them, then a header button outside a header, a list and a touch mark in a game's slide and a pager without bulbs | Each mistake is reported once with its line and column, and the widgets keep what was right in them |
| `roots` | computer | Read a page under `page` and a template under `template`, then each format under a root it does not take, the old `widgets` among them, a page that is no list, and widgets of two kinds, of a bare name, of a value and of a list | The page and the template read. Each other root, each widget of the wrong form and a template's list are reported once with their line, and the widgets that are right read |
| `room` | computer | Read three widgets into a layout of two, with a text past its room for text | The text and the third widget are each reported, and the first two widgets read |
| `frame-room` | computer | Read an animation of three pictures into a layout whose room for text holds the names and places of two | The first two frames read in their order, and the third is reported with its file |
| `move-widgets` | computer | Read three widgets into the last three places of five, move them to the first three, then add a widget | The three widgets stand in their order in the first three places, and the added widget finds no room |
| `depth` | computer | Read stacks nested one level deeper than a tree holds | The deepest stack is reported once, and the stacks above it read with their depths |
| `build` | computer | Build a rectangle holding a centered label, a stack of two rectangles with a gap and a margin, and a hidden label | Each object stands in its place and parent with its size, color and font, the stack lines its widgets up with the gap and the margin, the hidden label is hidden, and each object is found by its name |
| `large` | computer | Build a layout of 120 rectangles, then a smaller layout into the same slide | Every rectangle is built, and the slide finds the last by its place and by its name. After the smaller build the slide finds no object at the larger one's places |
| `adjust` | computer | Build with a context that leaves out the rectangle, makes another rectangle taller and changes a label's text, then build with a context that changes nothing | Neither the rectangle nor its label is built. The stack is the first object. The other rectangle stands taller, and the label shows the new text. The layout keeps the values its file gives, and the second build shows them |
| `values` | computer | Build labels showing an integer value, a text value, both in one text, a text with percent signs, a name without a value and a brace left open, then change both values | The labels show the values in place of the braces and follow the changes of each, the percent signs stay, and the name without a value and the open brace stay as written |
| `pictures` | computer | Build an image, an image whose picture is missing, an animation of three pictures and a video, and let one and a half pictures' time pass | Each file is asked for, the missing picture keeps an empty place, the video is handed its viewport, its name and its loop, and the animation shows its second picture |
| `animate` | computer | Build a rectangle that moves from one x to another, and let half its time and then more than its time pass | It stands at the start at once, about halfway after half its time and at the target at the end |
| `ease` | computer | Build a rectangle eased in and one eased out, both moving the same way, and let half their time and then more than their time pass | After half the time the one eased in has moved less than halfway and the one eased out more, and both stand at the target at the end |
| `missed` | computer | Build a rectangle and a label into no parent, then into a parent, then with LVGL's heap taken whole, then forget the build | The build into no parent misses both, the build into the parent none, the build without room at least one, and a forgotten build none |
| `transitions` | computer | Read a rectangle with a transition close from where it stands and one open with a start and a delay, a second rectangle with a close of its opacity, and a third with a list of two animations under one name. Build them, play close, open, close at once and a name without transitions, stop a play with a later one, play the list at once, then stop a play with `stop()` | Each transition reads with its name and its widget, a list gives one for each of its animations, and the length of a name is its longest transition with the delay. Close moves from where the rectangle stood and tells its user once, after both have ended. Open stands at its start through the delay. A play at once and a name without transitions put the targets and tell at once. A play stopped by a later one tells no one. The list's animations reach their targets together. A stopped play leaves the rectangle where it stood and tells no one |
| `transition-mistakes` | computer | Read transitions in a game's slide, transitions that are not a section, a transition without its time, and two transitions into a layout with room for one | Each is reported once with its line, and the transitions that are right read |
| `controls` | computer | Build each of the host's controls inside a backdrop | Each control stands in its place with its size, its text and its color, and the backdrop covers the parent and takes the touch |
| `scroll` | computer | Build a stack of a height with arrows that holds more than it shows, a stack with the bar that fits, and a card holding a stack with the bar that grows past the screen | The first stack scrolls with its fades floating on its box, the fitting stack keeps still, and the card keeps a gap to the screen's top and foot while its stack scrolls with the bar |
| `repeat` | computer | Build a stack holding a rectangle with `repeat` for a list of three items, whose second item leaves out one of the rectangle's labels, then build it with an empty list | The context counts the items once. The rectangle is built with its labels once for each item in order, the second without the label left out. The context sees each item's objects once the item is built. The empty list builds no rectangle |
| `watch` | computer | Build the layout of `repeat` with a watcher, then again after the watcher is taken away | The watcher takes the build's opening with no object, then each object with its widget's place in the order of the build, the rectangle and its labels once for each item. The build without the watcher hands it nothing |
| `steps` | computer | Build the layout of `repeat` in steps with a budget, while each object moves the clock on, once with widgets faster than the budget and once with widgets slower. Then cancel a build, and let the slide of another forget its objects | A step starts a widget only where the slowest widget so far would end inside the budget, and one slower than the budget builds alone. The steps end with the objects and the order of a whole build. The cancelled build and the forgotten one end without a further widget |
| `page` | computer | Build a header with a title at its left, a header button at each end and a label, a tile, a plaque holding a floating bulb and a label, and a scroll list. Then build a layout holding only a header button | The header's widgets stand in its band, each header button shows its symbol and its text in its color, gold where the file gives none, the tile is rimmed in its tone, the bulb keeps its place outside the plaque's column, and the scroll list stands at its place with its size. The header button outside a header is left out |
| `inputs` | computer | Build a row with its detail in amber and one without a color, a switch that stands on, a level, a progress bar, a pager showing its third bulb, a label with a symbol at twice its size and a touch mark | Each stands with its size, its text and its value, a row's detail is muted where the file names no color, only the shown bulb glows, the label's symbol stands before its text in the symbols' font and grows from its top left corner, and the touch mark takes no touch |
| `keys` | computer | Build a lit key with a height and two plain keys in a stack with a row gap, a score line on a page and one on the stage, a label with letter space and dots, a scrolling label, a glowing rect and a button with recolor | The keys stand in their sizes and only the lit one lights, the third key wraps below the second by the row gap, a line on a page takes the velvet and one on the stage does not, the label spaces its letters and cuts its text, the scrolling label stays on one line, the rect glows in its color, and the button's text takes color commands |
| `stage` | computer | Build a curtain with a glow at an opacity, the valance, a lettering, a tag with a different padding on each side and a rect with a gradient | The curtain spans the parent's height and casts its glow in its color at its opacity, the valance spans the width, the lettering fits its text with its outline, the tag takes each padding and its font on gold, and the rect fades down from its fill to its gradient |
| `menu` | computer | Build a header with a colored title holding a header button with a font and a bulb inside and a plain header button, a row with an icon in a color, a row with room for its icon holding a bulb, a plain row and a rect with a rim on its left side | The title takes its color, the header button its font and the bulb, and the plain header button keeps the symbols' font. The icon stands in its color, the room for it moves the texts as far as the icon does, the bulb stands in its row, and the rim runs along the rect's left side only |
| `fonts` | computer | Read labels with a font and a size, a font alone, a size alone, neither, a symbol alone and a symbol with a font, a tag and a lettering, then sizes a font does not come in | Each widget takes the font converted for its font and size, the font's standard size where it names none and the standard font's sizes where it names no font. A symbol alone takes the symbols' font. Each size a font lacks is reported with the sizes it has, and its widget keeps the standard font |
| `layout-mistakes` | computer | Read a margin of three numbers, a padding with a word, columns without a grid, more columns than a grid takes, an alignment inside a stack's flow, a floating widget aligned in a stack and an aligned grid cell | Each mistake is reported once with its line, the floating widget and the grid cell keep their alignment, and a grid whose columns are refused has one column |
| `placement` | computer | Build a padded rectangle holding a widget at its bottom right corner, one centered and two stretched across it, with margins, then a grid of two columns with a gap holding a stretched widget, a floating one and two more | Each widget stands at its edge or its middle with its margins counted from the padding, a stretched widget fills the content between its margins, each grid column is half the width beside the gap, the floating widget takes no cell, and each cell aligns its widget |
| `tables` | computer | Walk the kinds, the keys, the colors and the fonts | Every kind and key has a name and a text for the editor, no name is taken twice, a choice has choices, each color has its value, and each font lists its sizes to their end |
| `content` | computer | Read a host's layout with a contract that builds a file inside a widget: with a fitting content, with the content on another widget and none on the widget, and with a content that does not fit | The fitting content reads and meets the contract. A content on another widget, a widget without its content and a file that does not fit are each reported with their line, and the layout then does not meet the contract |
| `contract` | computer | Read a host's layout with a view's contract, once without a widget it names, once with an `on_press` that names none of its actions, once meeting it, and once without a contract | The missing widget, the unknown action and the action no widget names are each reported with their line. The layout that meets the contract reads without a mistake. Without a contract `on_press` takes any name |
| `pressable` | computer | Build a button, a repeated rectangle holding a label and a plain label, each but the plain label with `on_press`, once with a user for the presses and once without | The user takes the button, then each rectangle and its label with the item of the list they stand in. The plain label and the build without a user hand nothing over |
| `compass` | computer | Read and build a compass with a width and an angle, then read one with an angle of a whole turn | The compass stands as wide as high with its width and points its needle at the angle. The whole turn is a mistake |
| `states` | computer | Read widgets with a look in the state `turn`, build them in and out of it, then read states that are unknown or change a key that cannot change | Each widget takes its look in the state and its keys else. The others are mistakes |
| `templates` | computer | Read a template and a slide whose control takes it, build it, then read controls and templates that break the template rules | The control holds the template's widgets with their states, and the keys set on it go over the top widget. Each broken one is a mistake |

### Host controls

The program `host-controls` checks the [controls](host-screens.md#controls) every host screen is made of. Its computer tests run LVGL on a display that draws nowhere, with a pointer the test presses.

| Test | Runs on | Steps | Passes when |
|---|---|---|---|
| `button` | computer | Create a red, a gold and a violet plaque, press the red one, then disable it and press it again | Each plaque is a touch target high in its kind's colors and font, sinks to the shadow red while pressed, and takes the touch until it is disabled. `buttonLabel()` gives its label |
| `header` | computer | Create a header with a centered title and a button at each end, press both, then a header with its title at the left | The band and its bulbs span the parent, the title stands where it is asked to, and each button takes the touch. `headerBand()` gives the band and `headerTitle()` the title |
| `bulb` | computer | Create a warning light and set it to every light | Each light shows its colors, and an unlit bulb casts no glow |
| `row` | computer | Create a list row, press it and change its detail, then a menu row with an icon and no detail, give it a detail and take it away | The row shows its title in bold and its detail, takes the touch, and shows the new detail in its color. The menu row is a touch target high with its icon in its color, and its title stands in the row's middle while it has no detail and above the detail while it has one |
| `slider` | computer | Press plus twice, minus three times, then plus near the top | Each press moves the value by one [step](host-screens.md#controls), stops at either end and tells the listeners |
| `dialog` | computer | Create a dialog over a button, tap the button, close the dialog and tap the button again | The dialog is a night card centered on its parent, with a gold rim and its title in the red strip. A backdrop in the night color covers the parent at the storyboard's opacity. The button stays still while the dialog shows and takes the second tap |
| `backdrop` | computer | Create a shaded backdrop over a button and tap the button, then a clear one and tap the button, then remove it and tap the button | Each backdrop covers the parent and holds the tap back. The shaded one darkens, the clear one draws nothing. The button takes the tap once the backdrop is gone |
| `card` | computer | Create a card of a note, of a fault with a title, and of a device that works without one | Each rim takes its tone, the fault glows neon red, the strip holds the title, and the card without a title has no strip |
| `tile` | computer | Create a tile of a device that works and one of a fault, and press the first | The tile of a device that works has a thin rim, the fault glows neon red, and the tile takes the touch |
| `pager` | computer | Create a pager of three pages, then show the third | A bulb stands for each page, and only the page shown is lit |
| `touch-mark` | computer | Create the touch mark, hold it and let it go | The mark is 25 px square and takes no touch, and it carries its hold until it is let go |
| `level` | computer | Create a level near its top, press its plus three times, then set its value | The value shows in percent and follows each change, up to the end of the track |
| `toggle` | computer | Create a switch row that is on, press it twice, then turn it off from outside | Each press turns it over and tells the listeners, and the state set from outside holds without telling them |
| `scroll-list` | computer | Fill a list with more rows than it shows, then scroll it to its end | The list scrolls, and the fade shows at the edge more lies beyond, at the foot first and at the top at the end |
| `hidden-list` | computer | Hide a list with more rows than it shows before its layout, show it, then hide it again | No fade shows while the list is hidden, and the fade at the foot shows while it is shown |
| `fit-text` | computer | Fit a short text, a longer one, two words whose longer word fits the smaller font and two words whose longer word does not into buttons | The short text keeps the plaque's font and the longer one takes the smaller font. The two pairs of words break between the words into centered lines inside the rim and the button's height, the second pair in the smallest font |
| `scroll-bar` | computer | Fill a list that shows the bar with more rows than it shows | The list scrolls beside a thin bar that always stands, adds no fades, and its rows end before the bar. Hiding and showing it leaves its neighbors alone |
| `animated` | computer | Run a sunburst for a while, turn the animation off and on, then hold it as a running game does, release it, and build one while held | The sunburst is drawn again as it turns and no more while it stands, whether the choice or a running game stops it, and it turns again once the game ends |
| `stage` | computer | Create the rays, a curtain, the valance, the lettering, a score line, a progress bar, a tag and two keys, and press a key | Each takes its size, the lettering fits its text with its outline, the tag pads its text in the dark red on gold, only the keys take the touch, and a lit key is rimmed in the bulb's yellow |
| `fonts` | computer | Look up every character, sign and icon the screens use in every font | Each font holds its characters and signs, a title size the capitals, and each finds every icon through its fallbacks |
| `steps` | computer | Create a bare object, then set its x, y, width, height and opacity through the steps an animation calls, then create a label and a bare object inside no parent | The object has no theme and does not scroll, and each step sets its property. Inside no parent nothing is created |
| `loading` | computer | Create the loading sign, then let the loading delay pass, the fade after it and one loop of the animation, then create one inside no parent | The sign holds a bumper, a line, a flipper and a ball over the word LOADING and takes no touch. It stays clear through the delay and covers after the fade. Within the loop the ball touches the bumper, the bumper lights and goes dark again, and the ball ends where it started. Inside no parent nothing is created |
| `drag` | computer | Move a finger short of the slop, past it to the left and back, then press again and move it left and right with only a move to the right counting | A finger drags once it has moved the slop and goes on dragging until the next press. Where only a move to the right counts, a move to the left does not drag |
| `score-text` | computer | Write scores in full and shortened, from below 0 to the largest | A full score groups its digits with commas. Shortened, a score from a million to below a thousand billion keeps three digits with M or B. A score below 0 reads 0 |
| `clock-text` | computer | Write times from 0 to the longest, with hundredths and with a minute past ten | A time reads minutes, seconds and tenths, as 0:42.7, with the hundredths cut |
| `compass` | computer | Create a compass, then turn it to a quarter turn, to more than a turn and to a negative angle, and draw it | It takes its size and no touch and shows N, E, S and W. Its needle points at each angle, counted modulo a turn, and it draws |

### Edge menu view

The program `edge-menu-view` checks the view of the [menu at the right edge](host-screens.md#controls). Its computer tests run LVGL on a display that draws nowhere, with a pointer the test presses.

| Test | Runs on | Steps | Passes when |
|---|---|---|---|
| `hint` | computer | Show the hint, then release it. Then show it and release it while it still fades in | The gold tab and the drawer's edge fade in, stand once released and then fade, in the hint's times, with the drawer out of sight again. Released while fading in, the hint still reaches full strength before it fades |
| `follow` | computer | Follow a finger from the right edge to the left, past the open drawer's edge | The drawer's left edge follows the finger and stops at the open drawer's edge, and the hint goes at once |
| `let-go` | computer | Let go before half the drawer's width, then past it, then close the menu | The drawer slides back, then snaps open in the menu's snap time, and `close()` snaps it back |
| `choose` | computer | Press each row, End game, the close and the mute button in the header and the bulbs under it, then set the rows' status and mute the sound | Each press names its item and the bulbs name none. The rows show the status, and the mute button shows the muted sound. The layout's objects name the mute button and hold the Status bulb in its row |
| `while-open` | computer | Show the hint and follow a finger while the menu is open | The menu stays open and no hint shows |
| `drag-back` | computer | Open the menu, drag the drawer to the right by a quarter of its width and let go, then by three quarters | The drawer follows the finger, snaps open again after the short drag and closes after the long one, and neither drag chooses the row it started on |
| `raise` | computer | Place an overlay over the menu's close after the menu, open the menu and press its close, then raise the menu and press again | The overlay takes the first press, and the close takes the second |

### Host views

The program `host-views` checks the [host's screens](host-screens.md), each filled with data as the storyboard shows it. Its computer tests run LVGL on a display that draws nowhere, with a pointer the test presses.

| Test | Runs on | Steps | Passes when |
|---|---|---|---|
| `score` | computer | Write a negative score and scores from zero to the largest a game can count | Each groups its digits in threes with commas, and the negative score reads 0 |
| `place` | computer | Name the places from 0 to one past the list | Each place of the list gets its short name, such as 3RD, and a place outside it gets none |
| `caption` | computer | Write the caption for a player of several in the list, one outside it and a single player | Each shows the score in cyan. Only a player of several is named, and only a score in the list names its place |
| `notice` | computer | Build the report of the faults at start and press both buttons, then a modal card and tap beside it | The card shows its title and lines, each button reports its action, and the modal card dims the page and keeps the tap beside it |
| `notice-objects` | computer | Build a notice with one line, no detail and no secondary button, then ask for the objects of its widgets by name | The card's object has the notice's width, the primary button and the line's title have an object, the body holds the list of one line, which stays still, and the secondary button and the empty detail have none |
| `notice-scrolls` | computer | Build a notice of three lines whose details wrap over several lines | The list of lines scrolls, and the card and both buttons stay on the screen |
| `starved` | computer | Build a notice with LVGL's heap taken whole, then again with room, bind a control with the heap taken whole, delete it, then close the notice | The build without room counts once as starved and the build with room does not. The control stays unbound and takes no binding. The closed notice has no objects left |
| `gone` | computer | Build a notice into a parent, then let the notice go before the parent | The notice's bindings are free again and the parent holds no object of it |
| `layouts` | computer | Read every layout file and every game's slide the firmware carries, each view's file with its view's contract | Each reads without a mistake. A name the firmware carries no file of finds none |
| `contracts` | computer | Walk the layouts the firmware carries and the views' contracts | Every view's layout has a contract. Every contract names a layout the firmware carries |
| `shared-room` | computer | Read every layout the firmware carries over and over in changing orders, until the reads together took more widgets than the layouts' shared room holds | Every read finds room, and every layout holds the widgets of its file |
| `replace` | computer | Read a notice with every widget its view needs into the notice's layout, then one with a key the button lacks, one with an `on_press` that names no action of the view, one without the card and its widgets, and the carried file again | The notice reads. Each mistake is reported with the file and its line. The rest of the text reads. The text without the card names each widget it lacks and leaves the carried layout. A name without a file is refused. The carried file reads again without a mistake |
| `templates` | computer | Read the layouts, then a template of a strip of players with wider slots in place of the carried one, then the carried one again | The game's slide holds the template's slots, and each template read anew gives it the slots' width |
| `card-wait` | computer | Read the layouts from a card with a valid notice, with a wait that serves the card | The wait runs at least once for each request to the card, and the card's notice takes the place of the carried one |
| `card-directories` | computer | Read the layouts from a card that holds a valid notice in `/views/` and no other file | The card is asked once for each directory above the layouts and only for the files right below `/views/`, and the card's notice takes the place of the carried one |
| `card-templates` | computer | Read the layouts from a card with a game's template of a new name, one of the firmware's name, one with a mistake, and a slide naming a template nowhere | The card's templates take their place. The mistake and the missing template are reported, and the firmware's template or slide stands |
| `card-slides` | computer | Read the layouts with a game's template on the card. Then read a card game's slides, one named twice with a template of the game's folder and one the card lacks, then the next game's slide with a mistake, then a game naming one slide more than the room holds | The slide reads once with the game's template, and the missing one finds no layout. The mistake is reported with the file inside the game's folder and its line. The first game's slide is gone while the template of the start stands. The slide past the room is reported and those before it read |
| `card-layouts` | computer | Read the layouts from a card without a file in `/views/`, then with a valid notice, a notice with a key the button lacks, a notice without its primary button and a notice past the size limit | A valid file takes the place of the carried one. A file with a mistake or without a widget is reported with its path on the card and its line. A file past the limit is refused. Each leaves the carried layout |
| `presses` | computer | Build a view from a layout with a button, a label, three repeated rectangles, a switch that stands on and a level, each naming an action with `on_press`. Press each, move the level, close the view, then bind a control until the table is full and delete it | Each press reports its action, a rectangle with its item, the switch with its new state and the level with its value. The bound objects keep their user data empty. Closing the view frees its bindings. A full table refuses the next binding, and the deleted control frees its bindings |
| `launch-card` | computer | Build the launch card | It names the game, the best of its list and the swipe for the menu, with the swipe's line between the curtains, and the layout's lettering names the game's name |
| `launch-card-setup` | computer | Build the launch card with picked modes and a list of times, then without modes and without a list | The modes stand below the name and above the box of the best time. Without a list the card shows no box, and without modes no line |
| `curtain` | computer | Build the curtain, close it on a game's name, then open it | It closes and opens in the times of its transitions, with the plaque naming the game while it is closed, and hides with its valance while it is open. The layout's left half names the curtain's left half |
| `game-over` | computer | Build Game over for three players and tap the screen, then for two players with a new high score, then for one player in the list, one with a new high score and one off the list | Several players stand by score with the winner first, lit on an opaque line, each score that made the game's list marked TOP 5 with no place in the list, and the tap goes on. A new high score shows its banner. A single player sees the score large, marked TOP 5 in the list, under the banner alone with a new high score and unmarked off the list. The layout's line names the last line, and only the page of one player builds the single score and no line |
| `game-over-times` | computer | Build Game over of a list of times for two players, one without a time, then for one player without a time, then for a setup without a list, step its countdown and press both buttons | A time ranks before no time and shows as a time, the player without one shows the score dimmed with NO TIME, and a best time shows its banner. Without the banner the list's name stands. Without a list no names are asked, Games and Play again show with the countdown and report |
| `games` | computer | Build the game choice of three games with a fault, press Play, the info button, the gear, the speaker and the status bulb, mute and unmute the speaker, turn the ring to the game that cannot start and press Play, turn on past the last game and back, drag the ring a little and past its snap both ways, drag a finger across a neighbor, then build it with one game and no fault | Both neighbors peek in, each press reports its action with the game in the middle, the game that cannot start keeps Play off, and the ring leads from the last game to the first. The ring follows a drag, slides back from a short one and turns from one past the snap, and a finger dragged across a neighbor turns it once. A single game has no neighbors, and without a fault no status bulb takes the touch. The speaker shows crossed out while muted. The layout's ring holds five cards, one with a single game, and the cards' objects name the last card built |
| `games-setup` | computer | Build the game choice with a game whose list keeps times, whose modes and a setting differ from its start and which offers options, press its setup button, then build it again on a game without options and without an entry | The card shows the best time, the modes and the gear of a changed setting, and the setup button reports the game in the middle. A card without an entry shows no best and no gear, and a game without options hides the setup button |
| `setup` | computer | Build the setup of two options with three and two choices, press a chip of each, focus a chip, press Reset, Play and back, then build it with the start's picks and a setup that keeps no list | The game, the options, the choices and the best of the list show. The chips of a row share its width, and a long choice fits inside its chip. A chip reports its choice with its option, a focused chip shows its sentence, and each button reports. Without changed picks Reset is gone, and a setup without a list shows its best dimmed |
| `score-lists` | computer | Build a game's list of times with further lists, press both arrows, the statistics and back, then build an empty list without further lists | The game, the list's name and the times show. Each button reports. The empty list shows its line and no arrows |
| `games-lacking` | computer | Build the card of a game that needs a part the machine lacks and of one that does not, tap the warning triangle, press Play, then drag the ring from the triangle | Only the first card shows the triangle, in a touch target's size and beside its best. The tap reports the game, Play still starts it, and the drag turns the ring without a tap |
| `games-preview` | computer | Build the game choice of three games, wait, drag the ring a little and let it go, turn it to the game that cannot start and on, then drag it before the wait ends and let it go | The card in the middle reports `PREVIEW` once after 500 ms with a cover of 220 × 64 pixels, the ring has no cover while dragged or turning, a card that slid back asks no second time, the game that cannot start asks for none, and a drag holds the preview until the ring stands again |
| `settings` | computer | Build the menu with a fault, a tile's detail with icons and the count of the games, press each tile, both rows and back | The header reads MENU. Each tile, Game settings, Service and back report their page, the Status tile glows neon red, and the detail with its icons stands in one line inside its tile. The view's objects name the Status tile |
| `game-settings` | computer | Build Game settings with two games and press the second, then build a game's page with two settings, press one, show a new value and press back | The list shows each game with its detail and reports the row pressed. The page shows the game's name and each setting with its value, reports the setting pressed, shows the new value in place of the old and reports back. The view's objects name the last row of each |
| `game-settings-defaults` | computer | Build a game's page with one setting away from its default, press the button of the defaults, then show the setting at its default | The changed setting's bulb is lit and the header shows the button of the defaults, which reports. Once no setting differs, the bulb and the button are gone |
| `game-stats` | computer | Build a game's page with a setting, two places, a champion and a kept value, press STATS, Reset stats and SETTINGS, then build a page without settings or statistics | SETTINGS shows first. STATS shows the places, the champion and the value and reports Reset stats, and SETTINGS hides them again. A page without settings shows STATS alone, without tabs, with the line of the empty list and Reset stats |
| `rule-card` | computer | Build a rule card with a heading and two lines and press Back, then build one over a game without lines and press the close button | The heading, the titles and the sentences show without numbers, and Back reports. Over a game the card has no Back, closes from the right edge and shows the line of the empty card |
| `rule-card-lists` | computer | Build a rule card that offers the lists and press the trophy, then build it over a game and without the lists | The trophy reports. Over a game and without the lists the card has no trophy |
| `extras` | computer | Build Settings, press each switch twice and back, then build it with a switch off | Each switch reports off and then on, once a press, back reports, and a switch built off shows off. The view's objects name the boot film's switch |
| `levels` | computer | Build Sound, press the music's plus and the plus of the effects near their top, and press back | The values show in percent, the music's plus reports its new value, and the effects reach the end of their track whatever the music holds. The view's objects name the second level |
| `three-levels` | computer | Build Lights with three levels and press each level's plus | Each level stands on the screen below the header and apart from the others, and each plus reports its level's new value |
| `service` | computer | Build Service, press both steps and the test's row, open the adapter's dialog and keep the adapter, then change it to the larger one and back, and press back | Every row is a touch target high, and the firmware and the config share the line below the rows. The firmware and the config show and each step and the test's row report their page. The larger adapter asks with a warning, the smaller one asks without it, keeping changes nothing, and a confirmed change reports the new rating and shows it. The view's objects name the adapter's row, and the dialog's objects name its card while it shows and nothing once it closed |
| `sensors` | computer | Build the list of ten ball sensors, one to record again and one not recorded, press a sensor and back | Each sensor says whether it is recorded, a sensor that needs it in amber, the list scrolls, and each press reports its action with the sensor. The view's objects name the last row |
| `record-sensor` | computer | Build the recording of a sensor, press Start, then show the measuring, the ball and the end with a note, and press Done | The header names the sensor in capitals, the view's objects name Start, and the page asks for every sensor clear and then for the ball, hides Start while it measures, ends with the sensor recorded and the note, and reports each press |
| `calibrate-touch` | computer | Build the calibration, move the mark to the third and the fourth corner, and press Cancel | The view's objects name the mark, which stands in each corner it is sent to, and Cancel reports |
| `warning-lights` | computer | Build four tiles with a failed and an unconfirmed device and three warnings, press the failed device, the warnings' count and back, show a ball in the front and one in the back of the drain's store, then build them without warnings | Each tile reports its index, the count in the header reports the warnings, the failed device glows neon red, and the unconfirmed device's bulb is a green ring. The view's objects name the last tile. Each of the store's bulbs lights while its ball is shown. Without warnings the header holds no count |
| `warnings` | computer | Build more warnings than the screen holds, one of them counted twice, then scroll to the end | The count stands in the header, the repeated warning shows its count, and the list scrolls with a fade at the foot first and at the top at the end. The view's objects name the last entry |
| `status` | computer | Build the status, tap its corner, set a fault and tap again, set the card's writing, and tap the middle | The bulb takes the tap only while a device is failed, the card indicator shows its icon while the card is written, a tap beside them goes through, and the layout's card names the indicator |
| `balls` | computer | Build the page that asks for balls, and count them up to two, then ask for one | A place stands for each ball wanted, and each taken one shows a ball. A single place stands in the middle |
| `balls-confirm` | computer | On the page that asks for balls, tap twice with a long pause, then twice quickly in two places. Press one flipper button twice, then both together the same two ways, with the focus ring shown and hidden | Only the two quick taps and the two quick presses of both confirm the balls, once each |
| `shake` | computer | Build the page that asks for a shake and watch it for a while | It takes every touch. Its word trembles and its ball rolls to and fro, and both stay on the screen |
| `toast` | computer | Show the toast of a failed device, tap it and wait, then the toast of a device that works again | Each drops in and goes after its time, rimmed red for the failed device and green for the one that works. The first reports the tap, and the second takes none and replaces it. The layout's toast names the toast that shows |
| `choose-name` | computer | Build the names for a single player and press each button, then build them for the second of three players who took a champion's record | The box shows the place and the score, the first name is lit, each press reports its action with the name's index, and the layout's key names the last name's key. Only the second player's box names the player, counts the players and carries the tag CHAMPION |
| `name` | computer | Type three letters, delete one, type past the name's length, press OK and Skip | The field holds what was typed up to the name's length, its count follows, each key reports its letter, OK reports the length, and the layout's key names the key of Z |
| `flipper-games` | computer | Build the game choice of three games, press the right flipper button four times, the left one twice, then both | Each press turns the ring one game on or back, from the last game on to the first, the first press included, and the focus stays on Play. The header's buttons take no focus. The press of both reports Play with the game in the middle |
| `flipper-hold` | computer | Build the game choice, hold both flipper buttons, step left twice, press both, then hold both again and press the right button | The hold moves the focus onto the info button and presses nothing. The buttons then step to Play and to the setup button, whose press of both reports it. Each of the three buttons carries the ring outside its rim. The second hold leads back to Play, where the right button turns the ring |
| `flipper-hold-untaken` | computer | Build the keyboard, show the ring and hold both flipper buttons | A control that takes no hold is pressed at the release, as with a press of both |
| `flipper-keys` | computer | Build the keyboard, move the focus with the right flipper button to a letter, then press both | The focus reaches the key, and the press of both types its letter as a tap does |
| `flipper-levels` | computer | Build Sound, move the focus with the right flipper button to the music's plus, then press both | The focus reaches the plus, and the press of both raises the level as a tap does |
| `high-scores` | computer | Build the list with new entries and champions, press both buttons and both tabs, then build it with the players' scores and no champions, and with champions but no new entry | The new entries are lit, the lines stand one step apart and the layout's line names the last, the countdown stands on Play again and each button reports. Each tab shows its table, takes the gold and reports, and a tab with a new entry behind it carries its bulb. The players' scores show below a tighter list without tabs |
| `test-view` | computer | Build the coils' page of the operator test, set its texts and numbers, a name it lacks and a value of the other kind, press a coil's tile and FIRE, write its line, then build the memory card's page and set a value of the coils' page | The labels show the values, an item's label its item's value, and the banner shows while its value is not 0. The unknown name and the wrong kind change nothing. The tile reports its coil. The line names the layout and every value with a tab turned into a space, and a buffer too small gives none. The card's page takes the values from the coils' page, which then gives 0 and passes over the value set |
| `test-items` | computer | Build a test page whose list has a label naming two of its item's values, a value of the page and a name without a value, then set the values | The label shows the item's values and the page's value, and the name without a value stays as written |
| `test-menu` | computer | Build the test's menu of three devices, two with a station, set a bulb, press a tile with a station, one without and back | Each tile names its device. The bulb holds its light. The tile with a station reports its index, the other reports nothing, and back reports |

## Game rules

### Expressions

The program `expressions` checks the compiler of a game file's [conditions, values and actions](game-files.md#conditions-and-values) and the evaluator that runs its bytecode, with names, states and commands the test sets up.

| Test | Runs on | Steps | Passes when |
|---|---|---|---|
| `arithmetic` | computer | Evaluate sums, products, signs, divisions and remainders, results past 32 bits and past the range of 64 bits, divisions by 0 and numbers with the units ms, s and min | Each binds as the grammar sets, a result past 32 bits is exact, a result past the range of 64 bits stops at its end, a division by 0 gives 0, 2s gives 2000 and 2min gives 120000 |
| `logic` | computer | Evaluate comparisons and combinations with and, or and not | A comparison gives 1 or 0, 0 counts as false, and `not 1 == 2` reads as `not (1 == 2)` |
| `names` | computer | Evaluate variables, list entries at constant and computed indices, event fields, states, a state that takes a name, sum, count, find, highest, lowest, min, max, abs and random, then draw again from the same seed | Each reads what it names, a computed index outside the list stops at its first or last entry, find gives -1 where no entry holds the value, and the draws stay in their range and repeat |
| `actions` | computer | Run assignments with =, += and -= on a variable with a multiplier, on list entries and on a whole list, the whole list from another list, from its place and from a draw, then commands with words, values, an optional value and a value in nested parentheses | Each changes what it names, a whole list in every entry with the value computed for that entry. += takes the multiplier, and each command gets its arguments in their order. The value in nested parentheses ends at the parenthesis that closes the first one |
| `players` | computer | Set, add to and take from the variable of another player with of() while a multiplier stands at 3, read it with a computed player, then name a player outside the game | Only that player's value changes, without the multiplier, and a player outside the game reads 0 and changes nothing |
| `word-or-value` | computer | Run a command whose argument takes a word or a value with a word, a value in parentheses, a bare number and without it | The word gives its number, the value and the number their value, and the argument may be left out |
| `mistakes` | computer | Compile conditions and action lines with each kind of mistake the compiler knows, those in a command's arguments included | Each is refused with the reason expected for it and the column it stands at |
| `stack-depth` | computer | Compile an expression that needs the whole stack, one that needs more, one nested past the compiler's room, and a constant into a room one byte short | The first runs and gives its value, and the others are refused |
| `stack-guard` | computer | Run compiled bytecode with its first constant cut off, so an operation and the end find an empty stack, then constants joined to one more than the stack holds | A number taken from the empty stack counts as 0, so the cut subtraction gives −2 and the cut end 0. The joined constants give the last one the stack holds |

### Variables

The program `variables` checks the [store of a game file's variables](game-files.md#variables), with variables the test declares and texts of files it writes.

| Test | Runs on | Steps | Passes when |
|---|---|---|---|
| `scopes` | computer | Set a variable of each scope for four players, start a ball and a game | A player and a ball variable keep a value for each player, a game and a machine variable one for all, a ball returns the ball variables of the player up, and a game returns all but the machine's |
| `declare` | computer | Declare variables and lists, a name twice, sizes of 0 and past the longest list, machine variables past their room, then fill the slots and the table | Each declaration gets its id and its slots, and every one past a limit is refused with its reason |
| `times` | computer | Add to a variable with a multiplier, set it, subtract from it, add past 32 bits and past the range of 64 bits, then add with a multiplier in tenths and with the multipliers off | Only an addition is multiplied, a result past 32 bits is exact, and a result past the range of 64 bits stops at its end. The tenths multiply by 1.5, and the additions with the multipliers off count as they are |
| `other-player` | computer | Set a player variable and a game variable for the second player, then for a player past the four | The player variable changes for that player alone, the game variable for all, and the player past the four changes nothing |
| `starts` | computer | Give an entry of a player list and of a ball list a start value, change both, start a ball and a game, change the player list for two players and restart it, then give a start value to an entry outside a list | Each entry starts at its value for every player. The ball list returns to it at the new ball, the player list at the new game and at the restart for the player up alone. The entry outside the list is refused |
| `random` | computer | Draw many numbers from one seed, again from the same seed and from another, with swapped and equal ends, then from ranges wider than 32 bits | The draws stay in their range, cover it, repeat from the same seed and differ from another seed, and a wide range is reached across its width |
| `subjects` | computer | Watch the subject of a player variable and a game variable, change the values and the player up, set the ends of the 64-bit range, then make one subject more than the store holds | The subject follows each change as decimal digits and shows the value of the player up, the ends of the range show in full, a game variable shows one value for all, and the extra subject is refused |
| `machine-file` | computer | Write the machine's variables with values past 32 bits, read them back, then read a file with unknown names and wrong values, a number past 64 bits, a broken file and a file of a list | The values read back as written, the wrong entries and the number past 64 bits are left out, and the broken and the list file are reported as broken |

### Scheduler

The program `scheduler` checks the [scheduler](game-files.md#time) that orders the events and the timers of a game file's rules, with timers and handlers that note what they get.

| Test | Runs on | Steps | Passes when |
|---|---|---|---|
| `order` | computer | Start timers at different and at equal due times, then hand on a pinball event after some of them | Timers fire in the order of their times, equal times in the order of their start, each at its due time and before the later event |
| `chains` | computer | Let a timer and a pinball event raise events that raise further events | Every raised event goes on before the next timer and the next pinball event, with the time of its cause |
| `timers` | computer | Start a timer again, cancel one twice, cancel all of a client, then clear | A timer moves to its new time, a cancelled timer never fires, and the scheduler ends empty |
| `limits` | computer | Raise one event past the queue, run a chain that never ends, start one timer past the list, and run a timer that starts itself at its due time | The extra event and the end of the chain are dropped and counted, the extra timer is refused, and the endless timer stops at the limit of each call |
| `wrap` | computer | Start two timers that fall before and after the wrap of the clock's microseconds | Each fires at its time in its order |

### Rule classes

The program `game-rules` checks the classes that carry a game file's rules: [timers](game-files.md#timers), the [hurry-up](game-files.md#modes), [counters, accruals](game-files.md#counters), [sequences](game-files.md#combos), [shots and their groups](game-files.md#shots) and [award lists](game-files.md#award-lists). A scheduler hands each event to the rules under test and notes the events they raise.

| Test | Runs on | Steps | Passes when |
|---|---|---|---|
| `timer` | computer | Start a timer with a tick, let it run out, then start it twice and stop it | It ticks at its interval with the time left and runs out at its time without a tick at its end. A second start changes nothing, and a stopped timer raises nothing |
| `timer-changes` | computer | Pause and resume a timer, give it time, restart it, take more time than it has, and give it more than its longest time | The end moves with each change, the timer runs out at once at 0, and its time stops at its longest |
| `hurry-up` | computer | Start a hurry-up, an uneven one, stop it and start it again, let values past 32 bits fall, then start a hurry-up from a value given at its start | The variable falls in steps from its start value, lands on its end value with the event, and holds where it was stopped. Values past 32 bits fall exactly, a fall across the whole positive range included. A value given at the start replaces the start value |
| `counter` | computer | Count events of any and of one source to the target and past it, reset it, count with a repeating counter, then move its target below the count and below 1 | Each count raises its event with the place of the event that counted, the target raises the end and starts over, a counter without repeat stops until its reset, and a repeating one counts on. A target below the count completes the counter at the next count, and a target below 1 counts as 1 |
| `accrual` | computer | Collect the events of an accrual in any order with a repetition, then with a repeating accrual, then the most events an accrual takes | Each new event raises a step, the last raises the end, and only the repeating accrual collects again. The largest accrual holds its last event as well |
| `sequence` | computer | Follow an ordered run with events out of order and one too late, complete it, then a run in any order and an endless repeating run | Only the next event extends a run, a late one breaks it with its length, a complete run raises its end and stops, and a run in any order counts on without an end. Each advance and each end carries the step its event matched as its source |
| `shot` | computer | Hit a shot that is out and one that is lit, a shot that stays, put shots out by their layer, read the time since the last hit, then light one shot from three layers, hit it and put out one layer and then every layer | Each hit raises its event, a lit hit also its collection and puts the shot out unless it stays, only the layer that lit a shot puts it out, and the watchers learn every change. The light of the highest priority shows and a hit collects it, while the other layers stay lit |
| `shot-group` | computer | Light a group, collect its shots, light them one at a time and at random, rove on a call and on a timer, and stop roving | The group completes when all are lit and clears when the last goes out, roving moves the lit states on, and a random light takes each shot that is out over many draws |
| `group-layers` | computer | Light a group for one mode's layer and a shot of it for a higher layer, collect that shot, light at random for the first layer, then put its lights out | Each layer completes and clears the group with its lights alone. The collection carries the layer whose light it took. The random light takes a shot the layer had not lit |
| `award-skip` | computer | Skip two awards of a listed list, then give one | The skips raise nothing, and the award given is the one after them |
| `light-style` | computer | Light a shot to blink with a period and stay, hit it twice, light it again plainly and hit it | Both hits collect the light, which stays lit with its effect and its period. After the plain light, the hit puts it out |
| `award-list` | computer | Give awards from an ordered list, many rounds of a shuffled one and many draws of a weighted one, then deal again from the same seed | The ordered list starts over after its last, each shuffled round gives every award once without opening with the last round's closing award, the weighted list gives an award the more often the more weight it has and never twice in a row, and the seed repeats the rounds and the draws |
| `conditions` | computer | Count events whose condition fails and holds, advance a counter past its target, then collect an accrual's step by an event whose condition fails, by its number and as the first one missing | An event counts only while its condition holds. advance() counts as an event does, and the counter stops at its target. collect() takes the step named or the first one missing and completes the accrual |
| `sequence-runs` | computer | Follow a run in any order without a window with an event twice and a long wait, break it with a break event, then complete it | Each event counts once, the wait breaks nothing, the break event ends the run with its event, and the run completes once it holds every event |
| `award-when` | computer | Give awards from an ordered list with an award shut, open it again, draw from a weighted list with one award shut, then give from a list with every award shut | The shut award is passed over and goes out once it opens, the weighted list never draws it, and the list with every award shut gives nothing and raises nothing |
| `group-events` | computer | Hit a group's shot that is out and one that is lit, then light a shot on two layers and rove one layer | The hit and the collection raise the group's events with the shot's place, and roving moves only that layer's light |
| `times-given` | computer | Start and restart a timer with a time given, then start it without one, and start a hurry-up with its values, its end and its span given, then without them | Each start runs the time given, and a start without one runs the time the timer and the hurry-up were made with |
| `group-new-game` | computer | Light a group while the second player is up, then start a new game with the first player and light the group again | The group completes in both games |
| `players` | computer | Run a timer, a hurry-up, counters and a group for one player, change to another player and back | Each player keeps the states of every rule, the first player's timer and hurry-up stand still and run on from where they stood, and the change raises no group's event |
| `hears` | computer | Ask a shot, a group, a counter, an accrual and a sequence for the events they take, then hand a shot an event whose id shares its event's place in the set | Each rule names its events and no other, and the shared place changes nothing. Every other test hands a rule only the events it names |

### Game interpreter

The program `game-interpreter` checks the [interpreter that runs a game from its definition](game-files.md), with test games the builder declares, on lamps, a screen, sounds and a card that the computer tests fake.

| Test | Runs on | Steps | Passes when |
|---|---|---|---|
| `event-names` | computer | Read the numbers of the pinball and the driver events, and look every pinball event up by its name, with a source, a wrong name and a driver event's name | Each type keeps its number, and each name gives its type. The source is left to the caller, and the other names are refused |
| `typed-names` | computer | Build a game from typed names with pinball events with and without a source, `play.started` and events of a mode, a timer and a shot, then one with a name too long and one with more names than their room | Each event stands as a game file writes it, a pinball event keeps the name the event table holds, and an equal name is joined once. The name too long and the full room each mark the definition full |
| `check` | computer | Check a game with every kind of mistake the check knows, check it again, start it and hand it an event, then check a game without a mistake | Each mistake is reported once with the game's name, and the first stays for the game choice. A second check reports nothing more, the started game is done at once and runs no line, and the other game passes and gives the definition it runs from |
| `phases` | computer | Run a game twice through its intro with lines and a condition, Play with a mode that starts on `play.started`, the end of Play, and Post-game with lines and a condition | The intro's lines run at the start and the intro lasts until its condition holds. Play starts the mode and lasts until its end. Post-game stops every mode but the base, runs its lines and lasts until its condition holds, and the second round starts from the start values |
| `handlers` | computer | Tap with no mode running, start two modes above the base, then tap from several sources and shoot the sea lion | A handler that takes the tap keeps it from the modes below. A handler of one source runs only for it and reads the event's source, x and y. An event nobody takes reaches every mode from the highest priority down |
| `modes` | computer | Start a mode before and in Play, complete it by its condition, fail it by its stop event and by its time limit, start a mode that runs once twice, then end a ball | A mode starts only in Play. Its completion and its failure raise their events, its time limit fails it at its time, and the mode that runs once starts no more. The states count its plays and its completions, completed() counts the group's completed modes, and the ball's end fails every mode but the one that runs through Play |
| `actions` | computer | Start a mode by a line, play a sound and a track, light a lamp and a named group, light the left perimeter in the rainbow, run a timer with ticks and more time, darken the lamp and the perimeter, let a line run later, stop the mode before a second one, and give awards | Each command reaches the sounds, the lamps, the timer or the award list. The rainbow lights the perimeter in several colors. The line set to run later runs at its time and never once its mode has stopped |
| `objects` | computer | Light a group of shots, hit a lit shot, tap toward an accrual and a counter, follow a sequence too late and in time, light a shot from a mode and stop the mode, run a hurry-up to its end, then start a mode whose hurry-up starts from an expression and whose counter's target follows one, and change the target's variable between two counts | Each object raises its events and gives its states. A lit shot's lamp shows its color and goes out with a collection or with the mode that lit it. The hurry-up falls over its time and its end stops its mode. The other hurry-up starts from its expression's value, and the counter completes at the target the expression gives at the count |
| `scopes` | computer | Raise an event with a value, start two modes that each hold a timer of one name and light one shot, let both timers run out, hit the shot, stop the lower mode, then start a group's mode by a place outside the group and by a place inside it. Check a game with a name twice in a mode, a plain name that two modes hold and a raised pinball event | The raised event reaches its handler with its value. Each mode's timer raises an event for that mode, and a dotted name reaches the other mode's. The shot shows the higher mode's color, the hit collects it for that mode alone and the lower mode's color shows until its mode stops. The place outside the group starts no mode, and the place inside it starts the mode with that many names of the group before it. The check reports each mistake |
| `lamp-effects` | computer | Light a base lamp, then start a mode that blinks a lamp, blinks one between two colors, pulses one between two colors and puts the base lamp out, and run it a whole period | In the first half the blinks show their first color, the pulse stands near its first color and the base lamp is dark. In the second half the plain blink shows the layer below, the other its second color and the pulse its second color. The next period starts over |
| `conditions` | computer | Tap under two handlers of one event with different conditions, give three awards to a handler narrowed to the second, start and stop a mode on events with conditions, let its start start a timer, light its lamp by a condition and give its time limit more time by its name. Check a game with a broken condition and a timer named like a timed mode | Only the handler whose condition holds runs, and only the second award reaches the narrowed handler. The mode starts and stops only while the condition holds, its start starts the timer, its lamp lights and goes dark with the condition, and its time limit ends later. The check reports both mistakes |
| `combo` | computer | Hit two shots of an ordered combo in and out of their order and wait past its window, then collect two lit shots of a combo in any order. Check a combo with an unknown shot and no window | The ordered combo counts the hits in their order, round and round, each with its shot's place in the combo, and its run breaks with its length after the window. The other combo counts only the lit shots. The check reports the unknown shot and the window |
| `choice` | computer | Open a choice of three buttons with one held back by its condition, press the held-back button and another, open it again once the condition holds and tap a button, open it a third time over a scoop that holds a ball and let its time run out. Check a choice of a button no slide holds | A button raises its event at every press. The choice picks the first option pressed among those it shows and nothing after, a tap picks as a press does, and its time picks the default. The held-back option is missing from the slide. The scoop keeps its ball until the pick. The check reports the unknown button |
| `flippers` | computer | Hand a game both flipper buttons' presses and releases, with handlers for the left button's press and for every press and release that read `flippers.left` and `flippers.right`. Then press a flipper button before a choice opens and while it is open, and press both on the focused option | The left button's handler runs for the left press alone, and the states give the buttons held after each press and release. Before the choice the presses reach the game. While it is open they move the focus over its buttons, and the press of both picks the focused option, after which the presses reach the game again |
| `slide` | computer | Start a mode with a slide of the game, score, then stop the mode | The slide shows while the mode runs, its label follows the variable, and it is gone after the stop |
| `slide-steps` | computer | Play a game whose base mode shows a slide, then start a mode with a slide by an event while each object moves the clock past a pass's budget for slides. Start it again and stop it while its slide builds | Play builds the base mode's slide at once. The started slide builds one widget a pass after a pass that holds it, so it takes more passes than it has widgets on its top level. It shows once complete with the widgets of a whole build, and the base mode's slide shows until then. The stop ends the build, and the base mode's slide shows |
| `slide-video` | computer | Play a game whose base mode shows a slide with a video, start a mode whose slide holds a video by an event, then stop it | The base mode's video plays at the start of Play. The started mode's video plays once its slide shows, in place of the base mode's, and ends with the stop |
| `strip` | computer | Run a game for two players whose base mode shows the slide with the strip of players, add a player, score, end the ball, move the slides onto a stage, delete the stage and move them back | The strip offers + PLAYER while a player may join, and the slide builds anew with a slot for each player. The slots follow the scores and the turn. The stage takes the slide from the screen's layer, and the layer takes it back |
| `machine-file` | computer | Start a game without its machine file and end it, start it with a file, then with a broken file | The first start keeps the start values and the end writes the file. The intro's lines see the values the file holds, and a broken file leaves the values as they were |
| `players` | computer | Add a player before Play, in Play and past the game's two players, start a mode for the ball and one that runs through Play, score and start a timer for the first player, end each player's two balls, then end one ball more | A player joins only during the first player's first ball in Play, up to the game's players. A ball's end stops the ball's mode, keeps the other and hands the turn to the next player, the first player's second ball follows the last player's first, and Play ends after the last player's last ball. Each player keeps the variables, the first player's timer stands still while the second plays and ends at its time, and the ball's end after Play changes nothing |
| `bonus` | computer | Play a game of two players and two balls with a multiplier and a bonus mode to its end, with an extra ball. Check a game with two bonus modes | A ball's end starts the bonus mode, which counts the ball's bonus without the multiplier. The next ball waits until the bonus mode ends. An extra ball gives the same player the next ball. A ball variable starts again with each ball. The check reports the second bonus mode |
| `settings` | computer | Read a game's settings from a file with a name it lacks, from one with values out of range and without a file, change a setting within and outside its range, write the file, then play the game. Check a game with a default out of range, a setting declared twice and balls from an unknown setting | The values the file holds replace the defaults, and the rest keep theirs. A change outside the range is refused, and the file holds every setting by name. The rules read a setting, the game's balls come from one, and the check reports each mistake |
| `options` | computer | Check a game with two options, a goal, choices that set balls and start values and card lines with conditions, pick past the choices and within them, read the card lines, play with rules and a slide that read the picks and the goal, fill a card line, write the settings' file, read one with an unknown choice and a line at the margin and none at all, play again, then check a game that names an option, a choice and the goal it lacks | The defaults stand until a pick inside the choices, the card shows the lines whose conditions hold, the rules read the picked choices, the slide shows the time as 0:00.0. The picked choices give the start values, the balls, the list and the card's figures, and a choice without them leaves the game's. The file keeps the picks under options, and an unknown choice, a line outside options and a missing file give the defaults. Each unknown name is a mistake with its line |
| `score-keys` | computer | Pick choices and settings' values of a game with a shared option, a shared setting and a setup without a list, get the keys of the picked and the first setup, ask for keys the game keeps and keys that differ in a value, an order, a part or a setup without a list, then check a game whose keys can pass their room | The keys name the choices and the values that split the lists in their order, a setting of options by its option's name. Only the keys of setups with a list fit, and the long keys are a mistake that names their length |
| `balls` | computer | Over a stand-in drain and scoop, start Play, release a ball, hit the sea lion and pass a top lane twice, drain it while a ball save mode runs, add a second ball, drain one during the save and one after it, rest a ball in the scoop, drain the last ball of each of two balls, then start Play with one ball in the store, put the second in by hand, and start Play with an empty store | The balls in play follow the store's count. A drained ball leaves play when the store holds it. Play and each new ball ask the store for a ball. One ball in the store is the only one in play and no multiball, and the ball put in by hand ends no ball and can join it. The empty store gives its first ball once it holds one. The first top lane after a release launches the ball once, and the sea lion launches nothing. The save mode answers each drain with a further ball, so the ball and the multiball go on. A second ball starts a multiball, a third is refused, and a drain down to one ball after the save ends the multiball. The scoop kicks its ball out after its rest. The last drain ends the ball, and the last ball's drain ends Play |
| `ball-stuck` | computer | Over a stand-in drain, let the release of a second ball fail, drain the first ball while a ball save runs, then let the stuck ball come | The store releases no further ball until the stuck one comes, then the one the ball save asked for. The ball does not end meanwhile |
| `balls-needed` | computer | Check a game that adds a ball to one in play, one whose ball save alone adds a ball and one that adds none | The first needs two balls in the store, and the others need one |
| `goal` | computer | Over a stand-in drain, play two players to a goal with a wait before each launch, a drain, a hit of the sea lion that reads the clock and an event while a ball drains after the goal. Play one player with pause: drain and unlimited balls over four balls and reach the goal with events handed on after a later pass. Play one player against a time limit | Each clock starts at the launch, runs through a drain until the ball ends, stands while the other player is up and goes on from where it stood. The goal raises goal.reached and stops the clock at the time of the event that made it hold, also an event handed on late. The player leaves play, the draining ball reaches no rule and ends no ball, and play ends once no player is left. pause: drain stands the clock from each drain to the next launch, and unlimited balls go on past the game's balls. The time limit ends the player's game without a time |
| `rulesheet` | computer | Count a counter by an event with a condition, by `advance` and after `reset`, hit and collect a group's shots, light a shot and a lamp by color values, complete a mode by `complete`, start two modes of a group and one that runs once again, run a time limit from an expression and give it time through the group, read `ball`, `players`, `player` and another player's score, add with a multiplier per 10, give an award with its condition shut, start and stop a hurry-up and a timer from expressions, step a lamp through its entries and rove one mode's light. Check a game whose mode takes the end of that mode | Each counts, lights, ends and starts as game-files.md states, the second mode of the group and the mode that ran once stay out, and the light of the mode below stays when another mode's light roves. The check reports that handler |
| `layers` | computer | Play a game whose modes light one group for different modes, start and end a member of a group of modes, take two events in one handler and two that share a condition, skip an award, read a list with start values per entry, change it and reset it, finish a counter, hit a light that stays twice and count events that share a condition, then check a game whose member takes the group's end and whose mode is named like a group | The group's events carry the member's place, running() sees the member, and each mode counts, collects and clears only its lights. A place lights or puts out one shot. Each event of the handler counts under its condition, and the shared condition holds for both events. The skip passes the first award, each entry starts at its value and the reset returns it there. The counter reads finished, and both hits collect the light that stays. The counter counts its events while their shared condition holds. The check reports both mistakes |
| `seed` | computer | Start a game that draws a number twice with one seed, then without it | The seed repeats the draw, and the start without it draws another |
| `journal` | computer | Play a game of two players and two balls with a journal: complete a mode, start a mode for the ball and one that runs through Play, end the ball, give the second player an extra ball, end every ball, then stop the game | The journal takes each ball as it starts with its player and its number, the extra ball with the same number. It takes each mode's start and its end, completed or failed, the mode that runs through Play at the stop. It takes nothing of the base mode and no ball after the last |

### Game lights

The program `game-lights` checks the players of the light shows of a game's modes, on lamps whose frames a fake lighting driver keeps.

| Test | Runs on | Steps | Passes when |
|---|---|---|---|
| `find` | computer | Add two modes of one game, look them up, then look up another game's mode of the same name, a game whose id begins the same and a part of a mode's name, then add modes past the players | Each mode gets a player and finds it, and no two modes share one. The other lookups find nothing, and the mode past the players gets none |
| `clear` | computer | Play a show that lights a lamp, then clear the players | The lamp lights, then goes dark. The show no longer plays, and its mode finds no player |
| `update` | computer | Play a show whose step starts later and a blinking show on another layer, then run the players on | Each step starts at its time and the blink changes at its time |

### Game loader

The program `game-loader` checks the loader that reads a game's files from the card, and the games of the card on the shared interpreter, with test games on a card that the computer tests fake.

| Test | Runs on | Steps | Passes when |
|---|---|---|---|
| `read` | computer | Read a game whose `game.yml` and two modes use every key the loader reads, the rule card, the words of a shot and steps that name objects of a mode read later included, with a file in `modes/` that is no `.yml` | Every key lands in the definition with its value and its file, line and column, the card's lines among them, the steps' names and figures pass, and the other file is passed over |
| `new-keys` | computer | Read a game with a multiplier's per, a time limit, timers and a hurry-up from expressions, a sequence without a window and with break events, an award's condition and a lamp's list of a section and a color | Each lands in the definition, the expressions as their text and the lamp's entries in their order |
| `mistakes` | computer | Read a game without `game.yml`, a game with a mistake of each kind in `game.yml` and in two modes, broken names in the rule card and in a mode's steps among them, and a `game.yml` past the loader's room for a file | Each mistake is reported once with its file, line and column, a key the firmware cannot read yet as needing a newer firmware, and the large file as too large |
| `keys` | computer | Look up keys of `game.yml`, of a mode's file and of a handler in the tables of the files' keys, the rule card and the steps among them, a name no table holds, and the entry of a key that has none | Each key gives what it holds, its range, its choices, its short form and whether it has to stand. A name no table holds finds nothing, and only a key with names the game chooses or a list has an entry. Every key below a file has a description |
| `lights` | computer | Read a game whose mode names a light show in `lights/`, offer it, play it and stop it. Then offer a game whose mode names a light show the card lacks, then read a game with a light show holding a mistake and more modes with light shows than the players | The light show lights its lamp while the mode runs and leaves it dark once the game stops. The missing light show is unknown to the check, and the first game's light show is gone. The mistake is reported with the file and line, and the light show past the players once |
| `room` | computer | Read a game whose modes hold more names and lines than the loader's room | The loader reports the room once, at the file where it ran full |
| `slides` | computer | Read a game whose two modes name the same slide in `slides/`, then a game with a mistake in its slide and a mode whose slide the card lacks, then offer the first game and one whose mode names a slide the card lacks | The first game's slide reads once with its widget. The second game reports the slide's mistake with its file, line and column, and the first game's slide gives its place back. The first game checks without a mistake, and the other names its mode's unknown slide |
| `card-games` | computer | Offer a good game, a game with a mistake of its rules and a game without its format, offer the good one again, start it after the others, score, start it again, read the good game's settings after another was read, then fill the list | Each game keeps its title, its first mistake, the count of its settings and the parts it needs, a second offer and a second start read nothing, the game scores on the shared interpreter after the others were read, its settings read with their defaults, and an offer past the list gives none |
| `replay` | computer | Write free play again as game files, then hand the C++ game and the files the same events with one seed | Both name the same values for their slides, and both reach the same players, scores and running modes after every event |
| `card-figures` | computer | Read a game whose card lines name a variable, a negative variable, a counter's target, a timer's time, a mode's timeout, a number setting and a setting with options in braces, and one line with a brace left open. Fill each line with the defaults, then with other settings' values, then read a line that names a figure the game lacks | The open brace and the unknown name are each reported with their line. The amounts take commas, a time gives seconds or milliseconds, a setting gives its value or its option's name, and a brace left open or a name the game lacks stays as written |
| `large-game` | computer | Read Polar Circus, the rules of two games in one game, from the test's folder, check it against the lamps of the machine config the firmware carries, start it and pass the green ramp | The game passes its check without a mistake. Both of its base modes run, and the ramp scores and starts the tryouts |
| `options` | computer | Read a game with two options, one choice naming a time list and one a timed goal, choices that set balls and start values, a goal and a list at the top, a shared setting and a card line with a condition, then check it. Read and check a game without options that plays until its goal on unlimited balls | Each option, choice, start value, goal and list lands in the definition with its place, the default choice by its name, and both games pass the check |
| `needs` | computer | Read a game that needs two parts, one in C++ that needs another, and compare the first with machines that have one part and all. Then read a game that needs an unknown part and one whose needs are no list | The definition holds exactly the named parts, the comparison gives what the machine lacks, and each mistake is reported once with its place |
| `option-mistakes` | computer | Read and check games with a mistake of each kind in their options, choices, goals and lists of high scores, and one whose setups keep more than 16 lists | Each mistake is reported once with its file, line and column, a mistake of a whole setup at the entry that causes it |
| `machine-shots` | computer | Read a machine config with two shots, a shot without its event, a group and a group that names a shot the machine lacks. Read a game that names a machine shot, overrides two keys of another, adds a shot and replaces the group, then a game whose shot the machine lacks and names no event | The config keeps the two shots and both groups without the shot and the name the machine lacks. The game holds every machine shot and group, the overridden shot keeps its event and takes the game's lamp and its stay, the group takes the game's shots, and the game passes its check. The shot without its event is reported with its file, line and column |

### Rule analysis

The program `rule-analysis` checks the [game check](game-check.md): the rule analysis and the runs with random events, on small games that each hold one fault, on a card that the computer tests fake.

| Test | Runs on | Steps | Passes when |
|---|---|---|---|
| `clean` | computer | Analyse a game without a fault, then play it 20 times | The analysis and the runs find nothing, the base mode runs in every run and scores |
| `reach` | computer | Analyse games with a mode nothing starts, a start on a source the machine lacks, a handler's condition, a mode's `done_when` and an intro's `done_when` on a value nothing changes, and a `done_when` that holds at the mode's start | Each fault gives its warning at its file, line and column |
| `unused` | computer | Analyse a game with a group, a timer, a variable, a setting and a file nothing names, a game that raises an event nobody hears and a group of modes with one mode | Each part gives its warning at its place, and the score, which the game changes, gives none |
| `loops` | computer | Analyse an event that raises itself, one that raises itself under a condition, and a mode that stops in its own start | The loops name their events and the condition that ends one, without a place in the text, and the mode is reported at its handler |
| `stacking` | computer | Analyse a mode that takes an event a lower mode needs, two modes of one priority, a lamp under a mode that always runs, a slide under a mode that starts only on a picked option and nine modes that light one shot | Each gives its warning naming the modes involved, and the taken event's warning names its handler as the entry and the lower handler as the second place. The slide under the mode of the picked option gives none |
| `balls` | computer | Analyse a ball save without an end and an extra ball at every ball's end | Both are reported at their handlers |
| `shot-marks` | computer | Analyse a shot that seven modes, a group of three and the bonus mode light, then one that eight modes, a group of two and the bonus mode light | The first gives no warning, since at most eight of its modes run together. The second reports nine modes at the shot |
| `apart` | computer | Analyse two modes of one priority whose starts rule out each other, one whose start alone rules out the other, one whose guard stands beside an "or", then a mode that a handler of the first starts at once and one that it starts after a delay | The first pair and the mode started at once give no warning of their shared priority, the others give it |
| `card` | computer | Analyse rule card lines that name a shot no mode lights, a mode that never starts and nothing | Each line gives its warning |
| `options` | computer | Analyse an option whose choices change nothing, the same option read by a line, an option with two choices that set the same, and conditions on the start value a choice gives | The first and the third give their warning at the option and at the later choice, the read option gives none, a variable a choice sets counts as changed, and only the condition no start value meets is reported |
| `goals` | computer | Analyse a goal on a variable nothing changes, and a choice that keeps a list of times in a game whose slides never show the time | Each gives its warning at its place |
| `shared` | computer | Analyse an option and a setting with `scores: shared` that change the score, and a shared setting that cannot | The first two give their warning, the third gives none |
| `machine-shots` | computer | Analyse a game that leaves a machine shot and a machine group alone, then a game whose shot takes the event of a machine shot under another name | The first gives no warning, the second names both shots at the game's shot |
| `overflow` | computer | Play 20 runs of a game whose event raises itself, from seed 5 | One warning names the event, counts 20 of 20 runs and carries seed 5 |
| `ball-limit` | computer | Play a game whose ball save never ends | The ball is reported at its time limit once, with the first run's seed, its ball, its player and the mode that ran |
| `number` | computer | Play a game whose score rises past the range of a 64-bit number | The score is reported at its place with a seed |
| `coverage` | computer | Play a game with a mode nothing starts, then a game whose second award never opens | The mode, its handler and the award are reported without a seed, and the counts give the runs each one ran in |
| `goal-runs` | computer | Play a game whose goal some runs reach, then one whose goal no run reaches, then a game without a goal | The counts give the games and those that reached the goal with a middle time, the unreached goal is reported at its place without a seed, and the game without a goal counts none |
| `handler-place` | computer | Ask for the place of each handler of a game with two modes, and of one past the last | Each handler gives the line and column of its key, the one past the last gives the game's file with line 0 |
| `watch` | computer | Hand the rules a watcher, play the game, then start a game of it | The watcher sees no event of the runs and sees the events of the game after them |
| `repeat` | computer | Play four seeds one at a time, then the four in one call, twice, in a game whose score depends on a machine variable | Each call scores the same as the single runs |
| `hit-numbers` | computer | Analyse and play a game with a mode that starts on `target_hit:3`, with the stock numbers and then with three targets and no bell | With the stock numbers the event never comes, and no run starts the mode. With three targets no warning names it, and the runs start the mode |

## Main program

### Logger

The program `logger` checks the [logger](logging.md).

| Test | Runs on | Steps | Passes when |
|---|---|---|---|
| `format` | computer | Start an empty log, then write lines from two writers at two times | The head line comes first, then the banner with the machine's name, the firmware's version and the kind of build, debug or release. Each line starts with the milliseconds since the start, then the level's letter and the writer's name |
| `buffer-full` | computer | Write more lines than the buffer holds before the next write, then one line after it | Each line that does not fit is lost whole and counted in `lost()`. The others stay intact. A line states the count ahead of the next line |
| `one-write` | computer | Write lines at a high rate for several seconds into a fake card | The lines reach the card in one write a [second](logging.md#buffer) |
| `failed-write` | computer | Let one write fail, then write a line | The failed write's lines reach the card with the next write, at the place the failed one would have taken |
| `head` | computer | Start with both files full and numbered, then with a file that has no head line | The log goes on in the file with the higher number. Without a head line it goes on in the first file |
| `turn` | computer | Write a line that fits into a nearly full file, then one that does not | The second line starts the other file anew, behind a head line one number higher. The full file stays within its limit |
| `no-card` | computer | Write two lines without `begin()`, as the firmware does without a card | Both lines are lost and counted |
| `interrupt` | computer | Write a line while posing as an interrupt | The line is lost and counted. The lock is never taken |
| `free-lines` | computer | Begin a log, then write a line through `logInfo()` and one through `logWarning()` | Both lines stand in that log with their level and writer |
| `early-warnings` | computer | Write a warning and an info line before any log has begun, then begin a log and write a warning | Both warnings stand in the [warning list](logging.md#warnings) with their writer and text, the info line does not, and the second warning stands in the log as well |
| `warning-list` | computer | Write two warnings, each twice, the second with a different number the second time, then one with a text longer than an entry, then one while posing as an interrupt | Equal warnings share an entry whose count is 2, the two numbers make two entries, the long text is cut to the entry's length, every change raises the version, and the interrupt's warning stays out without taking the lock |
| `warnings-full` | computer | Write one warning more than the list holds, then repeat the first | The first warnings keep their entries in their order, the last is counted as dropped, and the repeated one raises its count |
| `two-tasks` | Teensy | Write numbered lines from a task above the test task's priority in bursts while the test task writes its own and runs `update()`, into files in RAM | Every line stands whole in the file, each writer's lines in their order. None is lost |
| `warning-tasks` | Teensy | Write warnings from a task above the test task's priority in bursts while the test task writes its own, into the firmware's warning list. Half of each task's warnings share one text, the rest take ten texts of their writer, more than the list holds | The list is full, every entry holds a writer with its text, no two entries are equal, and the counts of the entries and the dropped warnings add up to every warning written. The longest call of the urgent task, its formatting included, is printed |
| `order` | Teensy | Write numbered lines, restart twice, then read the log back | The lines stand in the order they were written. The lines of each restart follow those before |
| `files` | Teensy | Put a log file at the [size limit](logging.md#files) on the card, then start and write | The other file starts anew with a higher number. The full file stays as it was |

### Watchdog

The program `watchdog` checks the [watchdog](error-handling.md#watchdog) and the [restart causes](error-handling.md#restart-causes) it leaves in the log. Its tests' coils stand in for the solenoid driver and report the coils the test keeps on as overdue.

| Test | Runs on | Steps | Passes when |
|---|---|---|---|
| `no-coils` | computer | Check a guard that watches no coils | Every check lets the watchdog be fed, and nothing is noted |
| `guards-hold` | computer | Check the guards with no coil overdue | Every check lets the watchdog be fed, and nothing is noted |
| `coil-overdue` | computer | Report a coil overdue, then a second one as well, and check the guards several times | No check lets the watchdog be fed, and the first coil is noted once, as cause and coil |
| `first-note` | computer | Note a hang while the note of a coil waits | The coil's note stands |
| `fed-after-note` | computer | Report no coil overdue after the coil's note, check twice, then note a hang | The first check lets the watchdog be fed and voids the note once, the second notes nothing, and the hang is noted afresh |
| `note-seal` | computer | Seal a note of every cause, change one word of a sealed note, and read memory as power-up leaves it | A sealed note reads back as written. A changed note and the empty memory read as no cause |
| `hang` | Teensy | Feed the watchdog for a while, then stop in an endless loop with interrupts on | The Teensy restarts within the watchdog's time, and the note the next start reads names a hang at an address inside that loop |
| `coil` | Teensy | Report a coil overdue and keep it so | The Teensy restarts within the watchdog's time, and the note names that coil |
| `start-up` | Teensy | Begin the watchdog, sleep for longer than the watchdog's time, then restart | The restart is the test's and none of the watchdog's, and no cause is noted |
| `reset-status` | Teensy | Restart, clear the reset status, then begin the watchdog | The reset status shows no watchdog reset |
| `crash` | Teensy | Begin the watchdog, then execute a trap instruction | The watchdog restarts the Teensy, the log holds the crash report with an execution address inside the trap, and no cause is noted, so the log holds no hang. The next start sees the crash and the watchdog's restart |
| `power-up` | bench | Cut the Teensy's power within 20 seconds once LED 13 lights, restore it, then read the log | The reset status shows a power-up, the log holds its control line and no restart report, and the watchdog notes no cause |

### Start-up

The program `start-up` checks the [main program](general-design.md#main-program).

| Test | Runs on | Steps | Passes when |
|---|---|---|---|
| `priorities` | Teensy | Begin the card, the audio, the display and the touch as the main task does and run `checkInterruptPriorities()`. Then set the display's interrupt to another priority and run it again | The first run finds every enabled interrupt at the priority the [interrupt table](general-design.md#interrupts) lists. The second finds the display's interrupt off its row |
| `heap` | Teensy | Take a block with `malloc()` in the constructor of a static object, and a second block in the main task | Both blocks lie in RAM2, and they do not overlap |
| `heap-spare` | Teensy | Run `checkHeapSpare()`, take small blocks until the heap has half of its spare room left, run it again, then give the blocks back and run it a third time | The first and the third run pass. The second gives a warning, `freeHeapBytes()` counts the blocks, and all of the room is free again afterwards |
| `ram2-statics` | Teensy | Fill the host's and the game's static variables in RAM2 with a pattern, read `Presses::starved()` and restart | `starved()` read the pattern, so its counter lies in RAM2. After the restart `starved()` and `Presses::used()` give 0, while a mark in RAM2 outside those variables kept its value |
| `layouts` | Teensy | Read every layout of the host as the start does, from the test card, which holds no layout, and print the time | Every layout reads without a mistake within the start's budget for them |

### Page stack

The program `page-stack` checks the [page stack](../../firmware/src/host/page-stack.h), which opens a page of the host over the page that led to it, with pages that count what the stack asks of them.

| Test | Runs on | Steps | Passes when |
|---|---|---|---|
| `push-pop` | computer | Push three pages, then pop each and pop once more | Each push closes the page beneath and opens the new one. Each pop closes the top and opens the page beneath again. The last pop runs the stack's function once, and a pop on the empty stack does nothing |
| `full` | computer | Push one page more than the stack holds | The last push is refused, and the page on top stays open |
| `clear` | computer | Push two pages, then clear the stack | The top page closes, the stack is empty, and the stack's function does not run |
| `update` | computer | Update an empty stack, then push two pages and update twice | Only the page on top moves on, once for each update |

### High scores

The program `high-scores` checks the lists of a game's [high scores](game-abstraction.md#what-the-host-expects-of-a-game) and the names the players entered, on texts of files it writes itself.

| Test | Runs on | Steps | Passes when |
|---|---|---|---|
| `places` | computer | Enter the scores of three games, with a score of 0, a negative score, a score equal to one in the list and scores that push others off the full list | Each score above 0 takes its place, an equal score stands below the earlier one, and only the last game's entries are marked |
| `name` | computer | Name a fresh entry, an earlier entry, and a fresh entry with texts that are no name | Only the fresh entry takes the name |
| `list-file` | computer | Write a list with a skipped name and a score past 32 bits and read it back, then read an unsorted file with an entry without a score, a broken file and a file of names | The list reads back as written, the unsorted file comes back sorted without the incomplete entry, and the broken and the foreign file leave the list empty |
| `choices` | computer | Let players enter names, some more often than others, then ask for each player's choices | A player sees the name entered last first and lit, then the names entered most often, six at most. A player without a last name sees none lit |
| `full` | computer | Fill the known names, then enter a new one | The new name replaces the name entered least often that is no player's last |
| `names-file` | computer | Write the known names and read them back, then read a broken file | The names, their counts and the players' last names read back, and the broken file leaves no name known |
| `champions` | computer | Enter a game's values in champion categories with ties, values of 0, an equal and a higher value in a later game, a title too long and one category more than the list keeps, and name the records | The best value above 0 takes the record where it beats it, the earlier of two equal players takes it, only the player who took a record names it, and the next game takes the mark. The long title and the extra category change nothing |
| `champions-file` | computer | Write a list with two champions and read it back, then read a file without champions and one with broken champions | The champions read back as written, the file without champions reads, and every broken champion and a repeated title are left out |
| `times` | computer | Enter times into a list of times, a player without a time among them, then an equal time and a time of 0, enter a champion and empty the list | The shortest time stands first, the player without a time takes no place, the equal time stands below the earlier one, a time of 0 takes a place, the list keeps no champion, and the emptied list keeps its key and its order |
| `times-file` | computer | Write a list of times under its key and read it back, then read it in the other order and under another key | The list reads back with its order and its times, and reads empty in the other order and under a key the file lacks |
| `old-file` | computer | Read a file of one list under the first setup's key and under another, write another setup's list into it, then write the first setup's list into it | The file's list is the first setup's alone. The write moves it under the first setup's key beside the new list, and the first setup's list replaces it |
| `stale-keys` | computer | Write a list into a file of lists that holds a key the game no longer keeps and an entry beside the lists, then read a file whose lists are no section | The kept lists stay, the other key and the entry beside the lists are gone, the list read back holds the old and the new entry, and the other file is broken |
| `setting-key` | computer | Write a list under a key with a setting's value and read it back under that key and another, then read and write the list of a game whose setups share one list | The list reads back under its key alone, and the shared list reads empty from the file of lists and writes a file of one list |
| `full-file` | computer | Write every list a game keeps into one file, each under the longest key with five long names, the largest scores and every champion, then read the first and the last back | Every write fits the room the post-game pages give the file, and both lists read back whole |
| `lists-in` | computer | Name the lists of a file of three lists, one under a key the game no longer keeps, with room for all and for one, then of a file of one list and of a broken file | The file's lists come in their order with their kind, without the stale key, and stop at the room. A file of one list names the first setup's key, and a broken file names none |

### Film coils

The program `film-coils` checks the [film's coils](game-abstraction.md#host), which fire the solenoid coils along the boot film, with a fake that notes each coil it is asked to fire.

| Test | Runs on | Steps | Passes when |
|---|---|---|---|
| `cues` | computer | Start three cues and step through the frames | Each coil fires once, in the order of the cues, at its frame |
| `late` | computer | Reach one cue a frame after its own and the next two frames after its own | The first coil fires, the second cue drops, and the cue after it still fires |
| `refused` | computer | Refuse the first cue's coil, then reach the second cue | The refused cue is not tried again, and the second coil fires |
| `start-stop` | computer | Reach a cue before the start, then start, stop and start again | Nothing fires before the start or after the stop, and the second start fires from the first cue |
| `spaced` | computer | Check cues as far apart as the longest pull, one frame further apart, and out of order | Only the cues one frame further apart pass |
| `boot-cues` | computer | Check the boot film's cues against the solenoid driver | They lie in order, fire one coil at a time at the driver's longest pull, and name the driver's coils |

### Game host

The program `game-host` checks the [host](game-abstraction.md#host) with the test games.

| Test | Runs on | Steps | Passes when |
|---|---|---|---|
| `lifecycle` | computer | Run a test game whose `done()` turns true in each phase, then hold its post-game phase | The host calls `start()`, `play()`, `end()` and `stop()` in the order of the [lifecycle](game-abstraction.md#game-lifecycle), and starts the game anew after its post-game phase. Held, the game stays in its post-game phase |
| `stopped` | computer | Dispatch events and update while no game runs | No game gets a call |
| `mode-end` | computer | Start two test modes whose `stop()` is empty, each lighting a lamp, taking a slide with a video and playing a track, then let one end itself and stop the other | Each time, the lamp shows the effect below, the slide below shows, the video stops and the track below goes on |
| `dispatch` | computer | Dispatch driver events to fake components, some of which take them and make several pinball events of one | Each driver event goes to the components in order until one takes it, its pinball events reach the game in order, and an event no component takes reaches the game only when a service sent it. |
| `faults` | computer | Dispatch `DEVICE_FAILED` and `DEVICE_RECOVERED` | Neither reaches a component or the game, the host's list marks the part and clears it again, and a recovered touch controller calls the screen's `restart()` |
| `arming` | computer | Run a test game through its phases | The solenoid contacts are armed exactly while the game is in Play |
| `launch` | computer | Launch game b while a picture of game a still loads | Game a stops, and b starts only once the screen has settled |
| `guard` | computer | Run a test game, then launch the other | The card service guards each game's directory from the game's start until it stops, and no directory between the two |
| `recorder` | computer | Begin with a recorder and a seed that counts up, dispatch an event before the first game, run a game whose score changes once, let it reach Play, then launch the other | The event before the game reaches no recorder. Each game takes the next seed, and its start reaches the recorder with that seed after its settings are read and before its `start()`, which `seed()` gives as well. The event during the game, the score after the pass that changed it and each phase reach the recorder in order, and the stop comes before the next game's start |
| `film-first` | computer | Begin with a boot film of a few frames on the card | No game starts while the film plays, the first game starts after the film's end, and the film's slide is gone. The boot show plays while the film does |
| `film-coils` | computer | Begin with a boot film of twelve frames and three cues, the last past the film's end | The first two coils fire in order while the film plays, before the first game starts, and the third cue never fires |
| `film-show` | computer | On a left perimeter begin with a boot film whose first frame the card holds back past the boot show's bumper step, then let the card go on | The strip stays dark and no show plays while the card holds the frame. The bumper's step lights the strip at its time after the film's first frame |
| `host-lights` | computer | On a left perimeter play the host's show, turn the choice each way, flicker, stop, then play the boot show to its end | The host's show lights red without green. A turn runs a light in gold, which is gone after its time. The flicker lights gold, stop darkens every lamp, and the boot show ends with the film's last frame |
| `host-show` | computer | Begin without a first game, launch a game, then stop it | The host's show plays before the launch and again after the stop, and none plays while the game runs |
| `players-strip` | computer | Follow games of one and two players and a change of a score alone, adjust the strip's widgets, then press + PLAYER | The values give each player's short score and the score of the turn. A join or a passed turn asks for a new build, a score alone does not. Only the turn's widgets are in the state `turn`, and slots past the players and + PLAYER while nobody may join are skipped. The press adds a player |
| `free-play` | computer | Ask the built-in game and a game without values for the values their slides show, run the built-in game, tap the screen, move the toggle switch twice, rest a finger on the screen, add players before Play, in Play and past four, play two turns, then launch it again, then start it on lamps with a left perimeter | The built-in game names its score and the players' scores, the other game none. It reaches Play in its second pass and stays there. Each tap and each move of the switch scores for the player whose turn it is, the score shows on the screen through the game's slide file, and the next start begins at 0. Players join only in Play and up to four, each with a slot. A resting finger hands the turn on, and the last player's ends play. The left perimeter lights in several colors |
| `stop` | computer | Turn the sea lion a full turn, hit a bumper, stop a running test game, then run passes | The game gets `stop()`, the contacts are disarmed, the card guards no directory, the sea lion counts no turn, the bumper counts no hit, and no game starts |
| `test-state` | computer | Run a test game into Play, enter the operator test, launch the game and run passes, hold the lights and let them go, dispatch a driver event and a fault, then leave the test | The game stops, the launch starts nothing and the host's show plays on, but not while the test holds the lights. The watcher takes both events, and the fault marks the list. After the test the host's show plays again and the watcher takes no more events |
| `choice-lights` | computer | On lamps with a left perimeter show the game choice, turn it to the next game, then press Play | The host's show plays on the game choice, the turn runs a light in gold, Play flickers in gold, and the host's show has stopped once the game runs |
| `card-games` | computer | List a card with a game the firmware lacks and a game whose `game.yml` lacks its format, pick the broken one, then the other, end it, pick it again, score and end its ball | The choice shows both by their titles after the firmware's game, the good one marked for the parts the machine lacks and with a dialog that names them, the broken one with its file and its mistake, and it does not start. The other starts, and the choice comes back after it with its card in the middle. Started again, it scores and reaches Game over |
| `choice` | computer | Start with a card holding a firmware's game and a game the firmware lacks, pick the latter and then the built-in game, then start without a card and confirm the warning | With the card, the game choice lists the firmware's games with the built-in game first and the card's other game as one that cannot start, which stays on a pick. The built-in game starts behind the curtain. Without the card, the warning shows and the built-in game starts on its OK |
| `built-in-games` | computer | Read the machine config the firmware carries from the card, configure lamps from it and check every game of the firmware against them | The config names lamps, and every game passes its check without a mistake |
| `broken-game` | computer | Begin with a firmware's game whose check found a mistake, pick it in the game choice, then start the other game and launch the broken one | The broken game's card shows the place and the text of its first mistake and stays on a pick, and the launch leaves the running game |
| `end` | computer | During a game ask to end it, keep playing, then ask again and end it | Keep playing leaves the game running. End game stops it behind the curtain and shows the game choice |
| `missing-balls` | computer | End a game's intro with fewer balls in the store than it needs, then let the balls come in. Repeat it with a ball the drain knows of resting in the scoop, then with an empty store, stopped once and with failed contacts once | Play begins only once the store holds the balls. The page comes once the intro is over and counts them until then. The scoop kicks out its ball while the intro still runs. The stop ends the wait, and the failed contacts let the game begin |
| `confirm-balls` | computer | While a game waits for its balls, tap the page once, then a second time. In a further game press both flipper buttons together once, then a second time | The first tap and the first press leave the game waiting. The second counts the missing balls as stored, and Play begins. The further game asks for the balls again |
| `menu-over-pages` | computer | Over the page that asks for balls and the page that asks for a shake, open the menu with a swipe, tap beside it, open it again, press both flipper buttons twice and end the game | The menu opens over each page. The tap closes it and leaves the page. The presses confirm no ball, and the game ends |
| `shake` | computer | Let a release fail twice while a game runs, then release the ball. Then end the game with a ball that failed to leave and start the next | The page that asks for a shake covers the game until the ball is released, below every other overlay. The next game starts without it |
| `menu-tap` | computer | During a game swipe from the right edge past half the menu's width, then tap the game beside the menu | The swipe opens the menu, and the tap closes it |
| `levels` | computer | From the game choice open Menu, set every level on Sound and on Lights, two past their range, go back to the game choice and start a game | Each level reaches the sounds, the lamps or the backlight at once, held inside 0 to 100, and stands in the config. The effects' level plays `/audio/bumper.wav` once it rests, once for a drag. Back leads to Menu and to the game choice, and the lamps keep their brightness after the game switch |
| `theme` | computer | Show the game choice, then start a game | The game choice plays `/audio/theme.wav` lower than the music's level, and the launch stops it and gives the music its level back |
| `choice-mute` | computer | On the game choice tap the speaker beside the gear twice | The first tap mutes every channel, the second gives the levels back, and the game choice stays |
| `saved-mute` | computer | Mute the sound on the game choice, start the host again, then let the sound sound again | The mute stands in the config. The second start begins muted on every channel with the crossed-out speaker, and the unmute clears the mute in the config |
| `menu-levels` | computer | During a game open Sound from the menu and go back, then mute the sound and let it sound again | Sound stands over the running game and Back returns to it. Mute silences every channel and gives the levels back |
| `extras` | computer | Open Settings from Menu, switch the turning background, the boot film and replays off, then the background and replays on | The boot film and replays read on before the first switch. Each switch stands in the config and the settings read it back, the background stops turning, and Back leads to Menu |
| `game-settings` | computer | Open the menu from the game choice, open Game settings and in it a game with two settings and a saved file, step a number past its largest value and an option to the next, then go back twice | The page reads the saved value, the number wraps to its smallest value, and the game's file holds both new values. Back leads to the list and then to the menu |
| `reset-stats` | computer | Open the page of a game without settings whose card holds its high scores, its machine variables and the players' names, cancel the reset, reset, then reset again | The page opens on STATS with the list and the titled variable. Cancel leaves both files. The reset removes both files, returns the variables to their start values and shows the empty list, while the names stay. The second reset finds no files and succeeds |
| `setup-texts` | computer | Change a game's picks and a setting away from the start and name its list, an empty key and an unknown key | The card's line names the changed choices joined by a dot, a changed setting shows, the list's name gives the choices and the setting with its value in capitals, an empty key gives no name and an unknown part stands in capitals |
| `setup` | computer | Open the setup of a game without options and of one with options, pick a mode that keeps times, one without a list, press Reset, pick the race again, go back, then open the setup and press Play | A game without options opens none. The setup shows the first choice's sentence and an empty list. A pick writes the picks and shows the best time of its list, a setup without a list shows NOT KEPT, and Reset brings the start back and hides itself. The game choice's card and the launch card name the mode and its best time, and Play starts the game |
| `score-lists` | computer | Open a game's rule card whose file holds two kept lists and one stale list, press the trophy, step forward twice, open the statistics and go back three times | The trophy opens the picked setup's list first, the stale list is left out, and the arrow steps to the list of times and around. The statistics open the game's page on STATS, and back leads through the lists and the rule card to the game choice |
| `setting-defaults` | computer | Open the page of a game whose file holds a setting away from its default and press the button of the defaults | The setting returns to its default, the file holds it, and the button hides |
| `rules` | computer | On the game choice open the rule card of a game whose balls come from a setting on the card and whose picked choice shows a further line and gives a start value, go back, open it again with the default choice, then during another game open the card from the menu and go back | The card names the balls the card's setting gives, the players and the lines, a line with a condition only for the choice it names, and the start value of the picked choice in its figure. Back leads to the game choice. Over the running game the card shows that game's, has no Back, and leads back into the game, which runs on |
| `touch-calibration` | computer | Lift a touch before it rests long enough, slide one, then rest on each of the four marks with readings that wander, and calibrate once more with every mark at one place | Neither the short nor the sliding touch takes a mark, each rest takes its mark on the lift, the four marks give the edges the readings came from, and the marks at one place give none |
| `service` | computer | From Menu open Service, set the large adapter, then a rating no adapter has, cancel a calibration, then calibrate on readings shifted from the default edges | The large adapter stands in the config and the other rating is refused. Cancel leads to Service. The calibration ends in Service with the shifted edges in the touch driver and in the config at once |
| `record` | computer | From Service open the ball sensors, record one sensor, then record one whose save the recording refuses and one whose readings stop arriving, and go back | Service's row leads to the list, which names each sensor and whether it is recorded. A recording measures the clear track, then the ball on its sensor, and saves that sensor's pair. DONE leads back to the list, which shows the sensor recorded. The refused save and the missing readings end the page with their reason, and Back leads to Service |
| `restart` | computer | Start after a restart by a coil left on, answer its notice, then start without a restart | The notice shows before the game choice and leads on to it, and the start without a restart shows neither the notice nor the start report |
| `out-of-memory` | computer | Let a build miss its widgets while the game choice shows, then answer the notice | The curtain closes and opens on the game choice with the notice OUT OF MEMORY, which leads on to the game choice |
| `start-report` | computer | Start with a device failed, open Details from the start report, and go back | The start report shows before the game choice, Details lead to the warning lights, and their Back leads on to the game choice |
| `fault-causes` | computer | Name the cause of each device with no error code and with each flag alone, of an I²C device with a line held low and no answer, of the ball sensors with two reasons, then start with the toggle switch failed for no answer | Each cause fits a station's line, a line held low and a sensor far from its build values rank first, and the start report opens the toggle's line with the expander's missing answer |
| `config-report` | computer | Start with a config that holds an unknown key, answer the start report and open Service, then do the same with a broken config | Without a failed device the start report shows the config's warnings with the first of them, and Service names their count. The broken config shows as rejected in both |
| `status` | computer | With the servo and the touch watched, open the warning lights from Menu, then with the touch failed and a warning written, put a ball in the front of the drain's store and then in the back, press a working device, the screen and the warnings, go back twice, then open them from the menu during a game and go back | The store's bulbs follow the balls. Every device has a tile: the screen lights green, the separator and the speaker show the green ring, and the failed screen lights red. A working device opens nothing, the screen opens its dialog over the warning lights, and the warnings open their list. Back leads to the warning lights and to Menu, and from the menu back to the running game |
| `post-game` | computer | End a game of one player, enter a name and play again, end a game of two players and give the first the one known name and the second a name from the keyboard, end a game whose score misses the list and leave Game over and the name alone, let the countdown run out, then end a game, skip the name and press Games | Each end shows Game over and asks every player in turn. The keyboard asks at once while no name is known, and a name an earlier player of the game took is no choice for a later one. The high scores show once the names are in, with the new entries marked, and they and the names stand on the card. Game over and the name entry go on by themselves after their time, a skipped name stands as `???`, the countdown starts the same game again, and Games leads to the game choice, whose card shows the new best score |
| `champions` | computer | With one name known, end a game of two players with two champion categories, the second player's value past 32 bits, name both, then switch between the list and the champions | Only the second player's name entry carries the tag CHAMPION with the first record and the count. The records stand on the card. The list stays until the champions are asked for, and each switch restarts the countdown |
| `scores-files` | computer | Start with a list and names on the card and end a game, start with a broken list and end a game, then start without a card, end the built-in game and play it again | The list and the names come from the card at the start and take the new entry. The broken list stays as it is on the card while the game keeps its new list in memory. Without the card, the built-in game keeps its list in memory and nothing is written |
| `setup-lists` | computer | Start with a list of one setup on the card, end a game of another setup that keeps times with two players, one without a time, then end a game of a setup without a list and play again, end it again, press Games and start the first setup again | The first setup reads the card's list. The second takes the time alone, without champions, and the file keeps both lists. The setup without a list asks for no names, writes nothing and offers Games and Play again on Game over, and the first setup reads its list again |
| `saved-data` | Teensy | Let a test game write a file in `end()`, restart, and let it read the file in `start()` | The game reads what it wrote |
| `boot-film` | bench | Start with `/video/intro.rgb` and `/audio/intro.wav` at the card's root, then start once more without the two files | The film plays once on the whole screen with its sound before the host's first screen, and without the files that screen shows at once |
| `boot-film-coils` | bench | Start the machine with the boot film on the card | Each bumper and the scoop that the film fires pulls on the machine as the screen shows the pull |
| `switch` | bench | Start a game, then switch to the other game while its background loads | Each background shows whole, and no picture of the stopped game stays on the screen |
| `menu` | bench | Open the menu during a game that keeps drawing, then close it | The menu opens over the game, and the game overlay layer reappears with every change drawn meanwhile |
| `menu-switch` | bench | Open the menu during a game, end the game, and pick the other game in the game choice | The picked game starts |
| `setting` | Teensy | Set the music's level, set it again at once while the first save is written, then read the config anew as the next start does | The config read anew holds the level set last |
| `fault-list` | bench | Disconnect the rotary sensor during a game, then connect it again | The menu lists the sensor as failed and later as working, and the game goes on throughout |
| `built-in-game` | Teensy | Check the built-in game, start it without the host, tap twice and hold a finger | It checks without a mistake, scores 2 000 points and ends its only ball |
| `card-game` | Teensy | Write a game's `game.yml` and a mode that scores a tap at once and after 100 ms, read it through the card's games, start it, tap and hold a finger | It reads and checks within 3 s without a mistake and with its title, scores 10 points at once and 15 after the delay, and ends its only ball |
| `card-lights` | Teensy | Send black to every LED a chain can hold. Write a game whose mode names a light show of its folder `lights/` that lights three lamps on chain A one after another in red, green and blue, offer it, run it past its last step, then stop it | At the start only the first lamp lights. Past the last step each lamp shows its color, and all three go dark once the game stops |
| `timing` | Teensy | Write a game with two modes, a slide and a timer, a counter, an accrual, a sequence and a hurry-up, offer it, start it, hand it a tap or a switch far faster than a player plays for a minute while the passes run back to back, and print the times | The game loads within the closed curtain's stand. Each event and each pass of the game takes 1 ms at most, and the events score |
| `card-slide` | Teensy | Write a second game to the card whose mode names a slide of its folder `slides/` with a fixed label and one showing the score, offer it, start it, then tap once | The game checks without a mistake. Its slide stands on the screen with the fixed label, and the score's label shows the tap's points |
| `card-pulled` | bench | Pull the card during a game that plays music and a movie, then put it back | The game goes on, the music and the movie stop, every request fails at once, and the menu lists the card as failed until the same card is back. The card then reads again, and a quarter of the storage task's stack stays untouched |
| `ball-carries-on` | machine | Switch games while a ball is on the playfield | The ball's events reach the new game |

### Replay recorder

The program `replay-recorder` checks the [replay recorder](../../firmware/src/host/replay-recorder.h) with the host's calls made by the test. Its `computer` tests run on a fake card in memory with the clock moved by the test. Its `Teensy` tests write to the card in the socket and remove their replays afterwards.

| Test | Runs on | Steps | Passes when |
|---|---|---|---|
| `name` | computer | Turn titles with spaces, German letters, no letter at all and more characters than a name keeps into names, then ask with a buffer too small | Each name holds lowercase letters and digits joined by single hyphens, the German letters are spelled out, the title without a letter takes the id, the long title keeps its first characters, and the small buffer is refused |
| `number` | computer | Read the numbers of replay names and of names with too few digits, another extension, no hyphen, no name or a letter among the digits | The replay names give their numbers, and every other name is refused |
| `file` | computer | Record a game with a config holding quotes, a backslash, a tab and a carriage return, two driver events, a score, a ball, a mode's start and its completion and three phases, then stop it | The replay reads exactly as the [format](replays.md#format) gives it: the header with the escaped config, the setup and the seed, every entry with its time since the start, and the closing lines with the length |
| `setup` | computer | Write the setup of a game with a picked choice, a setting with options and a number setting, once with room and once without, then record the game | The setup names the picked choice under its option, the setting's option by name and the number as a number. Without room it is refused. The replay's header holds the same setup |
| `config-end` | computer | Fill the buffer of the config's text with letters, then record a game with a shorter config | The replay's header holds the config and nothing of what stood behind it |
| `schema` | computer | Read the [replay schema](../../firmware/src/host/replay.schema.json), then record a game through every phase with a score in each, a ball, a mode with each outcome and one event of every driver event type | The schema names the driver event types in the firmware's order, the replay's fields stand in the order the schema requires, and every record kind, phase and outcome the replay holds is one the schema names |
| `time` | computer | Start a game just before the clock wraps, add an event after the wrap, one stamped earlier and one stamped before the start, then record a quiet game longer than the clock's wrap | The event after the wrap counts from the start, the earlier one keeps its place, the one before the start counts at 0, and the quiet game's length exceeds the clock's range |
| `lost` | computer | Record a game into a small buffer that no pass empties, then let the passes run and add an event | Each entry that found the buffer full is counted, and one lost record with the count stands before the next event |
| `limit` | computer | Record a game until its replay reaches the [file limit](replays.md#files) | The recording ends by itself with a limit record and the closing lines, no entry is lost, and the file stays inside the limit |
| `listing` | computer | Begin on a folder holding replays of two games and other files, record a game, then begin on a card without the folder | The next replay takes the number after the highest of either game, and the card without the folder starts at 1 |
| `prune` | computer | Begin on a folder holding one replay more than it keeps and another file, then record a game | The listing removes nothing, the game's start removes the oldest replays until the new one is the newest of those the folder keeps, and the other file stays |
| `no-card` | computer | Begin without a card and start a game | The folder is never listed, nothing is recorded and nothing is guarded |
| `switch` | computer | Turn replays off and record a game, then turn them on and record another | Only the second game has a replay |
| `guard` | computer | Record a game through its phases | The replay's path is guarded at the start and the guard lifted at the stop, once each |
| `early` | computer | Start a game before the folder's listing has ended, add an event, a score, a ball, a mode and a phase, then let the listing end. Start another game and stop it before its listing ends | The first game records into the number after the folder's highest once the listing has ended. Its replay begins with a lost record that counts the event, the score, the ball and the mode, then the phase it had reached. The second game leaves no replay |
| `next-game` | computer | Start a game while the last is still recorded | The last replay closes with its length at the new start, and the new game records into the next number |
| `listener` | computer | Record a game with a listener through a driver event, a lost record, a score and its stop, then fill a replay to its limit, then record without a listener | The listener hears the path and the size once the header is written, every entry exactly as the file holds it, and the game's length at the stop. The game's time counts from the start and is 0 once the game stopped. The full replay's limit record reaches the listener, and the game without a listener records as before |
| `card` | Teensy | Record a game on the card through its phases with a driver event and a score, then read its replay back | The replay stands in the folder under the number the listing found and reads as the [format](replays.md#format) gives it: the header names the firmware and the game, the entries stand in order with their times, and the length is the time from the start to the stop |
| `load` | Teensy | Record a game that adds a driver event in every pass of the main loop for five minutes, then read its replay back | No entry is lost, the replay holds every event, and it ends with its closing lines |

### Event injector

The program `event-injector` checks the [event injector](../../firmware/src/host/event-injector.h), through which a computer fakes the machine's sensors in a debug build, with the firmware's event queue and a fake USB port, and on the Teensy with the real drivers.

| Test | Runs on | Steps | Passes when |
|---|---|---|---|
| `publish` | computer | Send a flipper press and a sea lion position with the largest payload | Each answers `EVENT OK`, and the queue holds both with the present time, their sources and payloads |
| `refused` | computer | Send an unknown type, a source past 255, a payload past 32 bits, a missing value, a further value, a negative number, a number with a letter and an empty line | Each answers `EVENT FAIL` and the queue stays empty |
| `no-queue` | computer | Begin the injector on an event queue that takes no further queue, then send an event | `begin()` returns false and the event answers that there is no queue |
| `full` | computer | Send one event more than the injector's queue holds | The last answers that the queue is full, and the queue holds the others |
| `pull` | computer | Pull two inputs up, down and off, then name an unknown input, an unknown pull and a missing pull, then let the input refuse | Each pull reaches the named input and answers `EVENT OK`. The others and the refused pull answer `EVENT FAIL` |
| `pulls` | Teensy | On a Teensy with nothing on the first sense line and the coils' trigger pins, send a flipper press, pull the drain beam, the sense line and an IR channel with build values up and down, then each off, then pull an IR channel without an entry | Each line answers `EVENT OK`. The press gives one `FLIPPER_BUTTON`, the beam's pull-up one `BALL_DRAINED` and its pull-down one `BALL_RELEASED`, the sense line's pull-up one `SOLENOID_HIT`, and the IR channel one `BALL_DETECTED` and on its pull-down one `BALL_RELEASED`. The other pulls give no event, and the channel without an entry answers `EVENT FAIL` |

### Live lights

The program `live-lights` checks the [live lights](../../firmware/src/host/live-lights.h), through which a computer plays its colors on the LEDs, over the command input. Its computer tests run on a fake USB port and the fake lighting driver. Its Teensy test runs on both real ones, with the runner as the computer.

| Test | Runs on | Steps | Passes when |
|---|---|---|---|
| `frame` | computer | Send `LIGHTS LIVE`, then frames whose bytes hold a line break | The answer names the cap and the LEDs of each chain, and each chain holds the colors of the last frame |
| `repeat` | computer | Send one frame and let several frame periods pass | The driver gets the frame once each period, and nothing before `LIGHTS LIVE` |
| `taken` | computer | Ask while a game has the lights, then go live and let a game start | The first request answers `LIGHTS FAIL`. The start answers one `LIGHTS END`, and the lights stay with the machine |
| `silence` | computer | Go live, send a frame just before `SILENCE_US` has passed, then none | The frame starts the time anew, `LIGHTS END` comes once `SILENCE_US` has passed without one, and every LED is dark then |
| `stop` | computer | Send `LIGHTS STOP` with a frame behind it | The machine has the lights, every LED is dark, and the late frame changes none |
| `refused` | computer | Send a frame of another size whose bytes read like a command, frames without a usable size and an unknown command | Each answers `LIGHTS FAIL`, no LED changes and the computer keeps the lights |
| `no-room` | computer | Let the port refuse the answer for a while | The answer leaves once, as soon as the port has room |
| `no-leds` | computer | Ask on a machine without LEDs | The answer is `LIGHTS FAIL` |
| `usb` | Teensy | Let the runner send 3000 frames of changing colors over USB as fast as it can, for two of the longest chains the lighting allows on the pins of chains E and F, where no LED is wired. Then let it fall silent | Every frame reaches the chains whole and in order, on average at least one a frame period. Once `SILENCE_US` has passed, the machine has the lights again and every LED is dark |

### Replay watch

The program `replay-watch` checks the [replay watch](../../firmware/src/host/replay-watch.h), through which the Arcade follows the running game, with the replay recorder on a fake card in memory and a fake USB port.

| Test | Runs on | Steps | Passes when |
|---|---|---|---|
| `idle` | computer | Send `REPLAY WATCH` while no game is recorded | The answer is `REPLAY IDLE` |
| `follow` | computer | Record a game, send `REPLAY WATCH` during it, add entries and stop the game | The first line names the replay and its bytes so far. The file's bytes up to there, every `REPLAY ENTRY` and the `REPLAY END` rebuild the replay exactly as the card holds it, with the game's setup in its header |
| `next-game` | computer | Start a new game while one is followed | The last game's entries and its end come before the line that names the new replay |
| `time` | computer | Follow a quiet game across several periods of the game's time | A `REPLAY TIME` line comes once each period with the time since the game's start, and none while no game is recorded |
| `stop` | computer | Send `REPLAY STOP` while a game is followed, then add entries | No line comes after the stop |
| `full-port` | computer | Let the port refuse every answer for a while, then take them again | No line is lost or cut, and the lines arrive whole and in order once the port takes them |
| `overflow` | computer | Add more entries than the queue holds while the port refuses | The watch drops its queue and names the replay again with its bytes by then, so the lines rebuild the replay as the card holds it |
| `unknown` | computer | Send a command the watch does not know | The answer is `REPLAY FAIL` with the reason |

### IR recorder

The program `ir-recorder` checks the IR recorder, which records the ball sensors for the [IR driver](drivers/ir-sensing.md#build-step). Its computer tests run it on the IR driver over the fake phases and on a config read from a fake card.

| Test | Runs on | Steps | Passes when |
|---|---|---|---|
| `sensors` | computer | Begin on a config with a recorded sensor, a sensor whose build values lie far from what it reads and one without values | The sensors come in the read order with their names, a sensor without a name as `Sensor` and its channel. They count as recorded, as to be recorded again and as not recorded |
| `measure` | computer | Ask for a ball before a clear measurement, start a clear measurement and a second one meanwhile, feed half the readings, then the rest, then measure a ball and ask for a ball on a channel the machine lacks | The early ball, the second start and the missing channel are refused. Half the readings show about half the progress, and nothing waits for them. The clear and the ball measurement hand over each sensor's mean |
| `save` | computer | Save before a measurement, then a measured pair, then a ball that reads at the clear value, then one that reads under it, then a channel the machine lacks | The first save is refused. The pair stands in the sensor's entry of `ir.channels` and on the card, and the sensor counts as recorded. The ball at the clear value and the missing channel are refused, and the config keeps the old pair. The ball under the clear value is saved, as a beam's pair |
| `order` | computer | Set the read order before every sensor has a ball, then after, with balls that move the sensors by different amounts, then measure, save and set the order once more | The first order is refused. The second puts the sensor with the largest swing first and the weakest last. The sensor that keeps its place keeps its pair, and the two that move lose theirs and count as to be recorded again. Every measurement, save and order afterwards is refused until a restart |
| `no-readings` | computer | Start a clear measurement whose readings never arrive and let twice its time pass, then start another | The measurement fails, and the next one starts |

### Operator test

The program `operator-test` checks the [operator test](operator-test.md) over the host, with the solenoid driver on the computer tests' pins and its driver tick, the servo driver's fake, the IR driver over the fake phases, and the screen, the sounds and the card on their fakes.

| Test | Runs on | Steps | Passes when |
|---|---|---|---|
| `start` | computer | Open the test's menu while a game runs, then after the game stopped, run passes and go back | The test refuses while the game runs. Afterwards its menu opens, the host stays in the test while the menu stands, and Back ends the test and hands the machine back |
| `stations` | computer | Ask each tile for its station, open the speaker and the coils from the menu, go back, then name the touch calibration and open the screen's tile | The coils and the ball sensors have a station, the speaker and a tile past the last none, and the screen only once the calibration is named. The speaker opens nothing, the coils' page opens over the menu, and Back leads to the menu with the test still running. The screen's tile starts the calibration once and leaves the menu on top |
| `exclusion` | computer | Fire a coil, then at once a second coil and the servo, then after the cool-down the servo and a coil, then arm and try both, disarm and fire, then report a contact's pull and fire | A second pull and the servo wait for the pull and its cool-down. A coil waits for the servo's travel. While armed, neither moves. A contact's pull holds the next pull back like a fired one |
| `together` | computer | Give the coils uneven pull times and press BUMPERS on the coils' page. Choose a second coil, press PLUS and FIRE, then try FIRE with four coils, with none and while armed | BUMPERS and FIRE switch on exactly their coils at the same time, and the page counts a pull for each. The next pull waits for the longest of them and its cool-down. PLUS steps every chosen coil. Four coils, none and armed contacts pull nothing and note the reason |
| `lights` | computer | Open the coils' station, the lights' station and the separator's station, then close the test from the lights' station | The host's show plays on the test's pages, stops while the lights' station shows and plays again after it |
| `arm-timeout` | computer | Arm the contacts and run passes for `ARM_MS` | The contacts stay armed with the time left counting down, and disarm once `ARM_MS` has passed |
| `coils-page` | computer | On the coils' page press plus and save, press plus again and leave the page | Plus lengthens the chosen coil's pull time and the page shows it unsaved. Save writes it into the config and clears the mark. The unsaved step goes back to the saved time when the page is left |
| `finish` | computer | Fire a coil and arm from the coils' page, then leave both pages and run passes | The contacts disarm, the test ends and the host leaves the test. The servo waits for the pull and its cool-down, then goes to its start |
| `cleared` | computer | Arm on the menu, clear the stack and run a pass | The test ends, the host leaves the test and the contacts disarm |
| `value-lines` | computer | Send `TEST WATCH` without a page, open the menu, let a coil report, leave the menu, send `TEST STOP`, open the menu again and send an unknown command | The first line is `TEST END`, an unchanged page sends nothing, the menu's line names its layout and its bulbs, the report sends a line with the coils' bulb lit, and leaving sends `TEST END`. After `TEST STOP` no line comes. The unknown command is refused |
| `commands` | computer | Press a button with no station, open a device without a station, open the coils' station, choose a coil and fire it, press an action the station lacks, open the separator's station, open it twice over an empty stack, open the lights' station and press SINGLE with the second lamp's place and with a place past the last, press STRIP with the ceiling's number and with a number past the last, open the drain beam's station, open the card's station over it and close the test, then open a station during a game | Each command that does nothing answers `TEST FAIL` with its reason. The coils' station opens and starts the test, the press with its item chooses that coil and FIRE pulls it. The separator's station takes the coils' place with the test still running, and opening the station on top again changes nothing. SINGLE, which only the computer presses, lights the lamp at that place, and the place past the last leaves it. STRIP lights the ceiling alone, and the number past the last leaves it. The drain beam's station shows the beam clear. CLOSE leaves every page and ends the test. During a game the station does not open |
| `ball-sensors` | computer | Open the ball sensors' station, press BALL before CLEAR, press CLEAR, then BALL on each sensor, SAVE on the first and on a place past the last, then ORDER, with balls that keep the read order | The station shows each sensor with its name and value and chooses the first. BALL before CLEAR is refused with its reason. Each measurement shows while it runs, and the last BALL chooses its sensor and shows its clear and ball values. SAVE stores the pair and marks it saved, the place past the last is refused, and ORDER saves both pairs and reports that the order stands |
| `status-lines` | computer | Send `STATUS WATCH`, let the time pass, open the drain beam's station, send `STATUS STOP`, close the test and send an unknown command | The first line holds every tile, the beam clear, each ball sensor's state, the separator at its start, every contact open with no closure counted and the test at rest. An unchanged state sends nothing, and the open station sends a line with the test running. After `STATUS STOP` no line comes. The unknown command answers `STATUS FAIL` |
| `targets-tile` | computer | Ask for the devices of the targets' tile, fail the hit targets alone, then leave both devices out one after the other | The tile follows the contacts and the hit targets, and a target that stays closed fails the tile and lights it red. The bulb goes out once both are left out |
| `walk` | bench | Open each station on the bench with the devices connected, press each button and leave the test | Each device does what its page names: the coils pull alone and together, the servo moves, the lights show their pattern, the card test passes, and the toggle, the drain beam and the sea lion report. The screen's tile opens the touch calibration. Leaving brings every device to rest |

## Whole machine

The program `whole-machine` runs the firmware with a game on the assembled machine.

| Test | Runs on | Steps | Passes when |
|---|---|---|---|
| `no-drops` | machine | Play with every subsystem at its busiest, with balls on the sensors, the sea lion turning, a movie, a sound on every channel and an effect on every light | `dropped()` stays 0 for every queue |
| `stacks` | machine | Play for half an hour, then read how deep every stack has been used | The main task's, the storage task's and the interrupts' stacks each stay within their size |
| `soak` | machine | Play for an hour | Nothing restarts, no device is reported failed, no log line is lost, and no event is dropped |
