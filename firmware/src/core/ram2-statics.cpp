// Clears the static variables of host/ and game/ before the constructors run. Both linker scripts
// place those variables in RAM2, past the DMA buffers, between _sbss_ram2 and _ebss_ram2. The
// Teensy core clears only the static variables in RAM1, so without this a variable there that C++
// promises to start at zero would start with whatever RAM2 held.

#include <Arduino.h>
#include <cstring>

extern "C" {

// the bounds that teensy41.ld and teensy41-tests.ld set around the moved variables
extern char _sbss_ram2[];
extern char _ebss_ram2[];

/// Sets every byte between _sbss_ram2 and _ebss_ram2 to zero.
///
/// @note  The linker scripts refuse an image whose host or game keeps static variables in RAM2
///        without this function.
FLASHMEM void clear_ram2_statics() {
    // The two bounds belong to no common array, so their distance is taken between addresses.
    const uintptr_t start = reinterpret_cast<uintptr_t>(_sbss_ram2);
    const uintptr_t end = reinterpret_cast<uintptr_t>(_ebss_ram2);
    memset(_sbss_ram2, 0, end - start);
}

/// Runs once the static variables in RAM2 are cleared, for a part of the firmware that has to act
/// before the Teensy core waits for USB and before the constructors run.
///
/// The default does nothing. A file that defines the function with C linkage replaces it.
FLASHMEM __attribute__((weak)) void firmware_startup_hook() {}

/// Clears the static variables of host/ and game/ in RAM2, then runs firmware_startup_hook().
///
/// @note  The Teensy core calls it once at the start, after the cache is set up and before USB
///        and the constructors. It replaces the core's empty default.
FLASHMEM void startup_middle_hook() {
    clear_ram2_statics();
    firmware_startup_hook();
}
}
