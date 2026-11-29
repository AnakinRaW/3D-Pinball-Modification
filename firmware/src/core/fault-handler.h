// Lets the Teensy core's fault handler take the processor's faults, so a crash leaves its place in
// CrashReport and restarts the Teensy. The core's handler writes CrashReport, blocks every
// interrupt and restarts the Teensy after 8 s, or sooner through the watchdog. freertos-teensy puts
// in a handler that prints a stack trace and then waits for good. The stack trace can fault in turn
// and overwrite CrashReport with its own fault.
//
// Design: docs/firmware/error-handling.md, Restart causes.
#pragma once

/// Hands the processor's faults to the Teensy core's handler from here on.
///
/// A fault then writes CrashReport and restarts the Teensy.
///
/// @note  The task that starts the firmware calls it first. FreeRTOS's scheduler puts in
///        freertos-teensy's handler when it starts, so an earlier call would be undone.
void useCoreFaultHandler();
