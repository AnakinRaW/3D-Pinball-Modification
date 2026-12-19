# Error handling

The firmware handles errors on two levels. A device is the hardware a driver works, such as a sensor, the solenoids or the SD card. When a device stops working, its driver notices it, the fault is reported, and the machine goes on running without that device. When the firmware hangs or would harm the hardware by keeping a coil on, the watchdog restarts the Teensy.

## Device faults

The device monitor is a firmware component that attaches to the [driver tick](driver-design.md#driver-intervaltimer) with a period of 100 ms and reports every fault. Each driver notes when its device parts last worked and counts the errors it notices. A part counts as failed once it has been out of order for longer than the driver allows, or has failed as often as the driver allows. A driver that counts time uses [`elapsedMs()`](general-design.md#time-measurement) to measure for how long the device part is inoperative.

The main task registers each watched driver with the monitor right after the driver's `begin()`. The monitor takes any `FaultSource`, so a component such as the [hit targets](components/hit-targets.md) registers the same way. On every tick the device monitor calls `Fault failed()` of every registered source. The source returns a `Fault`. It holds a bitmask with one bit per failed part, and an error code. The bits count from the LSB. The error code is 0 for a source without error codes.

For every part whose bit changed, the monitor publishes `DEVICE_FAILED` or `DEVICE_RECOVERED` into its queue in the event queue. The event's source packs the device and the part. The device is an entry of [`Device`](driver-design.md#devices). The payload of `DEVICE_FAILED` is the driver's error code, and `DEVICE_RECOVERED` has no payload. When the queue is full, the part keeps the state it was last reported in. The next check tries again. The monitor's queue lies in RAM2.

The screens name a failed device's cause in plain words, which [`firmware/src/host/fault-causes.h`](../../firmware/src/host/fault-causes.h) reads from the driver's error code. Only the list of failed devices shows the code, after the cause.

[`firmware/src/core/device-monitor.h`](../../firmware/src/core/device-monitor.h) holds the monitor.

## Watchdog

The watchdog is a hardware timer in the i.MX RT that resets the Teensy unless the firmware feeds it within a specified time. It keeps counting when the firmware has crashed, so it also catches a failure that stops every line of code. The watchdog guards against major malfunctions that cannot be recovered, that are critical to the system or that would harm hardware.

The watchdog time can be no longer than the shortest shut-off time among its guards.

The main loop feeds it once per pass, and only while every guarded condition holds. Interrupts keep running while the loop hangs, so a watchdog fed from an interrupt would never fire.

The watchdog starts once the host's views have read their layouts from the card, ahead of the solenoids. Until the main loop runs, FreeRTOS's idle task feeds it under the same conditions. The idle task runs only while every other task waits. SdFat waits for a slow card by polling, so the storage task can keep the idle task from running for seconds over the layouts' files. The start therefore reads them before the watchdog begins, while no coil can pull. The screen shows a loading sign meanwhile.

The following components are guarded by the watchdog:

| Component | Condition for feeding | Shut-off Time Constraint |
|---|---|---|
| Solenoid Driver | no coil has been on for longer than 201 ms, which `overdue()` checks, see [`solenoid.md`](drivers/solenoid.md) | ≤ 5 s |

A component joins the guards through `watch()`, which the main task calls before the watchdog's `begin()`. The solenoid driver joins as `WatchdogCondition`. The guard asks its `overdue()` before every feed. Without it, the watchdog guards against a hang alone.

[`firmware/src/core/watchdog.h`](../../firmware/src/core/watchdog.h) holds the watchdog, and [`firmware/src/core/watchdog-guard.h`](../../firmware/src/core/watchdog-guard.h) the guards that decide each feed.

### Restart causes

After every restart other than a power-up, the log on the card states its cause. PJRC's `CrashReport` tells whether the watchdog or a crash reset the Teensy, and where a crash happened. Before the watchdog restarts the Teensy, the firmware notes in `CrashReport` why it went unfed. It writes the same note into RAM2, which a restart leaves as it is. The next start writes the cause into the log in words.

| Cause | Note |
|---|---|
| A coil stays on too long | the coils |
| The firmware hangs | the address of the running code |

A crash leaves the note empty. The Teensy core's fault handler writes `CrashReport` and blocks every interrupt. It restarts the Teensy after 8 s, so the running watchdog restarts it first. The blocked interrupts keep the watchdog's warning from running, so a crash notes no hang.

freertos-teensy replaces the core's fault handler with one that prints a stack trace and then waits for good. On the bench the stack trace faulted in turn, depending on where the code lay. That second fault overwrote `CrashReport`. The task that starts the firmware therefore hands the faults back to the core's handler first, through [`useCoreFaultHandler()`](../../firmware/src/core/fault-handler.h).

Right after the logger's `begin()`, the main task writes the report into the log.

On the bench a hang with interrupts on raised the warning 1.5 s after the last feed. The report named the hang and its address. A hang with interrupts off restarted the Teensy without the warning, so its report names only the watchdog.
