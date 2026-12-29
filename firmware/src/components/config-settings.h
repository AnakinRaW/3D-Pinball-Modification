// Reads the settings of each driver and component from the machine config, each key with its
// default and its range, so the main task hands every part its settings in one call.
//
// Design: docs/firmware/components/config.md.
#pragma once
// FastLED takes Arduino's macros, which arduino_freertos.h behind <mutex> in config.h hides, so the
// drain with its lamp comes first.
#include "components/drain.h"
#include "components/config.h"
#include "components/sounds.h"
#include "drivers/backlight.h"
#include "drivers/ir-sensing.h"
#include "drivers/solenoid-driver.h"
#include "drivers/servo-driver.h"
#include "drivers/solenoid-driver.h"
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

/// Gets how a ball's release goes on while the exit sees no ball from the config.
///
/// A missing key gives the drain component's default. A value outside its range in Drain gives the
/// nearer end, rounded to a whole unit.
///
/// @note  The main task calls it after the config's begin().
Drain::Settings drainSettings(const Config& config);

/// Gets the IR channels the build step measured, the entries of ir.channels, from the config.
///
/// A list of more than IrSensing::CHANNELS entries gives its first IrSensing::CHANNELS and writes a
/// warning. An entry without a channel gets the number IrSensing::CHANNELS, which the driver leaves
/// out. An entry without a build value gets 0 there, which registers its channel without figures.
/// An entry without an order gets its place in the list. A build value above
/// IrPhases::FULL_SCALE gives IrPhases::FULL_SCALE.
///
/// @param entries  Takes the entries in the order of the list.
/// @return         How many entries @p entries holds.
/// @note           The main task calls it after the config's begin().
uint8_t irChannels(const Config& config, IrChannelEntry (&entries)[IrSensing::CHANNELS]);
