// The lamps and the machine config in the Arcade's WebAssembly module, which setUp() starts from
// the machine config's text, as the main task starts them on the machine.
#pragma once
#include "components/config.h"
#include "components/lamps.h"
#include "game/rules/loader/machine-shots.h"

/// Gets the machine config setUp() read.
///
/// @note  Before setUp() every setting takes its default.
Config& simulatorConfig();

/// Gets the lamps setUp() started on the lighting driver, whose chains the browser reads.
///
/// @note  Before setUp() the lamps reach no chain.
Lamps& simulatorLamps();

/// Gets the shots and the shot groups of the machine config setUp() read.
///
/// @note  Before setUp() it holds none.
const MachineShots& simulatorShots();
