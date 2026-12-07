// Reads the settings of each driver and component from the machine config, each key with its
// default and its range, so the main task hands every part its settings in one call.
//
// Design: docs/firmware/components/config.md.
#pragma once
#include "components/config.h"
#include "components/sounds.h"
#include "drivers/backlight.h"
#include "drivers/solenoid-driver.h"
#include "drivers/servo-driver.h"
#include "drivers/touch.h"

/// Gets each coil's pull time from the config.
///
/// A missing key gives the coil's default in SolenoidDriver::Settings. A value outside PULL_MIN_MS
/// to PULL_MAX_MS gives the nearer end, rounded to whole milliseconds.
///
/// @note  The main task calls it after the config's begin().
SolenoidDriver::Settings solenoidSettings(const Config& config);

/// Gets the sounds' starting volumes from the config.
///
/// A missing key gives the sounds' default. A value outside VOLUME_MIN to VOLUME_MAX gives the
/// nearer end.
///
/// @note  The main task calls it after the config's begin().
Sounds::Settings soundSettings(const Config& config);

/// Gets the level of the screen's brightness from the config.
///
/// A missing key gives the backlight driver's default. A value outside LEVEL_MIN to LEVEL_MAX gives
/// the nearer end.
///
/// @note  The main task calls it after the config's begin().
float screenLevel(const Config& config);

/// Gets the touch controller's readings at the picture's edges from the config.
///
/// A missing key gives the touch driver's default. A value above RAW_MAX gives RAW_MAX, rounded to
/// a whole reading.
///
/// @note  The main task calls it after the config's begin().
Touch::Settings touchSettings(const Config& config);

/// Gets the servo's start and end angle and its speed from the config.
///
/// A missing key gives the servo driver's default. An angle outside 0 to ANGLE_LIMIT_DEG and a
/// speed outside SPEED_MIN_DEG_S to SPEED_MAX_DEG_S give the nearer end, rounded to a whole unit.
///
/// @note  The main task calls it after the config's begin().
ServoDriver::Settings servoSettings(const Config& config);
