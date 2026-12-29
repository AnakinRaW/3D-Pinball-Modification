// Groups the machine's devices into the tiles of the warning lights, a device or two to a tile, and
// tells what each tile shows. The start report and the warning lights both name the devices by
// their tiles.
//
// Design: docs/firmware/host-screens.md.
#pragma once
#include "components/controls.h"
#include "core/device-monitor.h"
#include <stdint.h>

namespace deviceTiles {

/// The tiles of the warning lights in their order, a device or two each.
constexpr uint8_t SEA_LION = 0;
constexpr uint8_t DRAIN_BEAM = 1;
constexpr uint8_t SOLENOIDS = 2;
constexpr uint8_t BALL_SENSORS = 3;
constexpr uint8_t TARGETS = 4;
constexpr uint8_t SEPARATOR = 5;
constexpr uint8_t LIGHTS = 6;
constexpr uint8_t SPEAKER = 7;
constexpr uint8_t CARD = 8;
constexpr uint8_t TOGGLE = 9;
constexpr uint8_t SCREEN = 10;

/// How many tiles the warning lights hold.
constexpr uint8_t COUNT = SCREEN + 1;

/// Gets a tile's name, such as "Drain beam".
///
/// @param tile  Below COUNT. A tile past the last gets "".
const char* name(uint8_t tile);

/// Gets the devices a tile stands for.
///
/// @param tile  Below COUNT. A tile past the last stands for none.
/// @param out   Takes the devices, the first first.
/// @return      How many devices the tile stands for, 1 or 2.
uint8_t devices(uint8_t tile, Device (&out)[2]);

/// Gets whether a device of a tile has failed.
bool failed(const FailedDevices& f, uint8_t tile);

/// Gets the first device of a tile that has failed, the tile's first device where none has.
Device firstFailed(const FailedDevices& f, uint8_t tile);

/// Gets what a tile shows: red where a device of it failed, green where its driver confirms that
/// the device works, an unlit bulb where the machine lacks its devices, and the green ring
/// otherwise.
///
/// @param tile  Below COUNT. A tile past the last shows the green ring.
controls::Light light(const FailedDevices& f, uint8_t tile);

/// Gets how many tiles show a failed device.
uint8_t failedCount(const FailedDevices& f);

/// Gets whether any device of the machine has failed.
bool anyFailed(const FailedDevices& f);

}   // namespace deviceTiles
