// The clock root that FlexIO2 and FlexIO3 share. The LED output runs on FlexIO2 and the display's
// bus on FlexIO3, and both compute their timing for a root of 120 MHz.
#pragma once
#include <stdint.h>

/// The FlexIO modules on the shared clock root.
enum class Flexio : uint8_t { TWO, THREE };

/// Brings the shared clock root to 120 MHz for a module, and leaves the module's clock gate open.
///
/// @param flexio  The module that needs the clock.
/// @param who     Names the driver in the log, such as "display".
/// @return        False, with nothing changed, when PLL3 does not run at 480 MHz, or when the root
///                runs at another rate while the other module is enabled, since a change would move
///                that module's rate. The log says which.
/// @note          Callable from a driver's begin() only.
bool flexioClockAt120(Flexio flexio, const char* who);
