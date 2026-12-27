# General design

The concepts below apply to every subsystem of the firmware.

| Subsystem | File |
|---|---|
| IR ball sensing | [`drivers/ir-sensing.md`](drivers/ir-sensing.md) |
| Break beam | [`drivers/break-beam.md`](drivers/break-beam.md) |
| Solenoids | [`drivers/solenoid.md`](drivers/solenoid.md) |
| Lighting | [`drivers/lighting.md`](drivers/lighting.md) |
| Audio | [`drivers/audio.md`](drivers/audio.md) |
| Storage, the SD card | [`drivers/storage.md`](drivers/storage.md) |
| I²C buses on `Wire` and `Wire2` | [`io/i2c-bus.md`](io/i2c-bus.md) |
| Magnetic rotary sensor | [`drivers/magnetic-rotary.md`](drivers/magnetic-rotary.md) |
| Port expander | [`io/port-expander.md`](io/port-expander.md) |
| Commands from a computer on USB | [`io/command-input.md`](io/command-input.md) |
| Contacts on the port expander | [`drivers/contacts.md`](drivers/contacts.md) |
| Controls | [`drivers/controls.md`](drivers/controls.md) |
| Flipper buttons | [`drivers/flipper-buttons.md`](drivers/flipper-buttons.md) |
| Servo | [`drivers/servo.md`](drivers/servo.md) |
| Display | [`drivers/display.md`](drivers/display.md) |
| Touch | [`drivers/touch.md`](drivers/touch.md) |

## Firmware abstraction layers

The firmware keeps three layers apart.

![Firmware architecture](architecture.svg)

The drivers work the hardware in their interrupts and publish what they detect as driver events. A driver that shares a bus or takes its pins from the port expander goes through the I/O layer beneath the drivers. The I/O layer's code sits in the namespace `io`. The I/O layer publishes no events and reports no faults.

The main loop carries the whole game logic. It lays out the game rules and orchestrates most of the hardware in reaction to what happens on the playfield. Game components represent logical elements of the playfield, such as the top roll-over lanes, and may combine several hardware parts. They run in the main loop as well.

A service a game uses is a component too, such as the [file system](components/file-system.md) on the SD card. The games hold the rules and talk to the components. A game host organizes and runs the games, as [game-abstraction](game-abstraction.md) describes.

## Event queue

Every driver publishes its events, each stamped with the moment of detection, to one shared queue. The main loop drains it at one point. [`input-handling.md`](input-handling.md) describes the queue.

## Drivers

[`driver-design.md`](driver-design.md) describes how every driver works.

## Execution model

The ball moves fast, so nothing may hold up detecting what it does or reacting to it. Every driver therefore works in its interrupts. An interrupt notes an event the moment it happens and publishes it, whatever the main loop is doing. A slow main loop therefore delays only the game's reaction and never the detection.

The SD card driver is the exception, because SdFat waits in every call until the card has finished. The SD specification allows a card up to 500 ms for a write. Such a wait must not happen in a driver interrupt or in the main loop.

The firmware therefore runs [freertos-teensy](https://github.com/tsandmann/freertos-teensy), a small real-time scheduler for microcontrollers. FreeRTOS runs several tasks side by side on the one processor and switches between them with SysTick and PendSV.

The firmware runs two tasks at priority 1, the main task for the main loop and the storage task for the SD card. FreeRTOS switches between them every tick of 1 ms. While SdFat waits for the card, the storage task hands the processor to the main loop. A card that hangs therefore never stops the main loop. The drivers run in neither task. Their interrupts run ahead of both. Starting FreeRTOS sets every interrupt to priority 128, so each driver sets its priorities in its `begin()`.

[Zephyr](../research/zephyr-teensy-4.1.md) lost to FreeRTOS on the Teensy 4.1: its SD card driver aborted reads, its PSRAM driver read back only zeros, and LVGL drew more slowly.

## Interrupts

A lower number is a higher priority. A handler makes every interrupt of the same or a lower priority wait.

| Driver and job | Interrupt | Deadline | Calls FreeRTOS | Priority |
|---|---|---|---|---|
| Watchdog, warning before a restart | WDOG1's warning interrupt | none, the restart follows | no | 32 |
| IR ball sensing, starting a sensor reading | QuadTimer3 compare | microseconds, the read block has to end inside its phase | no | 64 |
| IR ball sensing and the break beam, taking each conversion's result | LPSPI4's receive interrupt, or ADC1's conversion interrupt on a bench with one or two sensors | microseconds | no | 64 |
| Solenoids, controls and port expander, reacting to a contact, the switch or INT | the pin interrupt, one for every pin | milliseconds | no | 96 |
| Rotary sensor, port expander, solenoids, servo, controls, device monitor, display and touch, their periodic work | `IntervalTimer`, the driver tick | its next tick | no | 96 |
| Audio, refilling the half of the output buffer that has played | I²S2 DMA | half an audio block | no | 128 |
| I²C buses, running every transfer on Wire and Wire2 | LPI2C1 and LPI2C4 | none, a late start only delays the next transfer | no | 160 |
| FreeRTOS's limit, from which on an interrupt may call FreeRTOS | | | | 208 |
| Audio, computing the next block of samples | the Audio library's update | the next audio block | yes | 208 |
| Display, sending a rectangle | FlexIO3 | none, a late refill only pauses the bus | no | 224 |
| Storage, SdFat ending a transfer | the SD controller's interrupt | none, the storage task waits for it | no | 240 |
| FreeRTOS, its tick and its task switch | SysTick and PendSV | its next tick, 1 ms | yes | 240 |

FreeRTOS holds back the interrupts that call it for a moment while it changes its task lists. The more urgent interrupts never wait for it.

On the bench, with every load of the firmware running at once, the IR timer's interrupt fired at most 0.35 µs off its time and the driver tick at most 0.30 µs.

## Exclusive peripherals

Each peripheral below belongs to one driver, and no other code or library may use it. [`pin-assignment.md`](../pin-assignment.md#shared-resources) lists their pins.

| Peripheral | Owner | What the driver does with it |
|---|---|---|
| SPI | IR ball sensing | reads the converters |
| QuadTimer3, all four channels | IR ball sensing | counts the sensor phases and starts the read block |
| ADC1 | IR ball sensing, on a bench with one or two sensors | reads them on two pins of the display's bus, so such a bench runs without the display |
| FlexIO2 | Lighting | ws2812-flexio2 clocks the six LED chains out, one shifter a chain |
| I²S2 | Audio | the Audio library hands every block to the amplifier |
| Wire | I²C bus | runs every transfer of the touch driver |
| FlexPWM1.0 | Servo | PWMServoT4, this repository's copy of PWMServo, repeats the servo pulse |
| FlexIO3 | Display | clocks the 8-bit bus out to the display |
| Wire2 | I²C bus | runs every transfer of the rotary sensor and the port expander |
| GPT2 | Time measurement | counts the microseconds that `nowUs()` reads |
| FlexSPI2 | PSRAM | Teensyduino's start-up code connects the PSRAM through it |

The IR driver takes all four channels of QuadTimer3, because they share one interrupt ([i.MX RT1060 reference manual](https://www.pjrc.com/teensy/IMXRT1060RM_rev3.pdf), Rev. 3, interrupt 135).

## Time measurement

The firmware takes its times from GPT2, a hardware counter that counts microseconds from the board's crystal. `setup()` starts it before anything takes a time. `nowUs()` reads it. Time measurement in this firmware goes through `elapsedUs()` or `elapsedMs()`. Every comparison of two times goes through `before()`.

The two `elapsed` functions read the noted time before the current one, so an interrupt in between cannot make the difference negative. `nowUs()` wraps every 71.6 minutes. `before()` keeps two times in order across the wrap.

[`firmware/src/core/clock.h`](../../firmware/src/core/clock.h) holds the four functions and `startClock()`.

## Priority lists

A priority list holds a fixed number of entries ordered by priority, the highest first. Between equal priorities the entry put in later lies higher. An entry stays where it was put until it is removed, so a pointer to it stays valid. The list takes no memory from the heap. [`firmware/src/core/priority-list.h`](../../firmware/src/core/priority-list.h) holds it as `PriorityList`.

Four parts of the firmware order their entries with a priority list. The [lamps component](components/lamps.md#overlapping-effects) orders the effects on each lamp, so the lamp shows the effect on top. The [screen](components/screen.md#slides) orders the game's slides, so the slide on top shows. The [sounds](components/sounds.md#music) order the game's tracks of music, so the track on top plays. A game's [mode stack](game-abstraction.md#modes) orders the running modes, so the mode on top sees an event first.

## Main program

`setup()` starts the [clock](#time-measurement), creates the main task and starts FreeRTOS. The main task then runs, in this order:

1. the lighting's `blank()`, which turns every LED of the chains dark, since an LED may light up in any color at power-on;
2. the storage driver's `begin()`, so later drivers can read their settings from the card. It comes ahead of the watchdog, so a card that holds up its mount only delays the start;
3. the [watchdog](error-handling.md#watchdog), so it guards the coils from their first pull;
4. the solenoids' `begin()`, which pulls every coil once, so the machine shows at once that it starts;
5. the logger's `begin()`, and then the [report of the last restart](error-handling.md#restart-causes);
6. the [config's](components/config.md) `begin()`, which reads the machine's settings, and the solenoids' `configure()`, which hands them their pull times;
7. the `configure()` and `begin()` of every other driver, the lighting's ahead of the IR's and the display's ahead of the touch's;
8. the `begin()` of the screen, which starts LVGL, and of the video player, then the lamps' `configure()` and `begin()`, which size the lamps to the lighting's chains;
9. the [replay recorder's](replays.md) `begin()`, which lists the replays' folder, and the game host's `begin()`, which starts the [boot film](game-abstraction.md#host);
10. the main loop, which hands the queued events to the host, updates the host, the logger, the replay recorder, the screen and the lamps, sends the [debug output](logging.md#debug-output), calls `yield()` and feeds the watchdog. The screen runs the video player through LVGL.
