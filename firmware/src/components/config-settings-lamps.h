// Reads the lamps' and the lighting's settings from the machine config: each group's chain and
// LEDs, every playfield lamp with its name, LEDs and share, the named groups and the adapter's
// rating.
//
// Design: docs/firmware/components/lamps.md.
#pragma once
// FastLED takes Arduino's macros, which arduino_freertos.h behind <mutex> in config.h hides, so the
// lamps come first.
#include "components/lamps.h"
#include "drivers/lighting.h"
#include "components/config.h"

/// The room lampSettings() fills. The lamps' settings point into it until the lamps' begin().
///
/// Every lamp, group, name in a group and number takes at least one entry of the config's tree,
/// and every name a part of its file, so the config's limits bound the room.
struct LampConfig {
    /// A decision: the longest name of a lamp or a named group, with its end
    static constexpr size_t NAME_BYTES = 48;

    Lamps::Settings settings;
    Lamps::LampSettings lamps[Config::ENTRIES];
    Lamps::LampGroupSettings groups[Config::ENTRIES];
    const char* members[Config::ENTRIES];
    uint16_t numbers[Config::ENTRIES];   // the LEDs, the hidden stretches and the heights
    char text[Config::FILE_BYTES];       // the names
};

/// Fills @p out with the lamps' settings from the config: each group's chain and LEDs, the
/// strips' hidden stretches and the perimeters' heights, every playfield lamp with its name, LEDs,
/// the share lamps.led_shares gives it and the LEDs lamps.leds_3a names, and the named groups.
///
/// A group the config leaves out holds no chain, and a lamp lamps.led_shares leaves out holds
/// Lamps::LampSettings::EVEN_SHARE. An empty name, a name of NAME_BYTES or more, a hidden stretch
/// or a height that is no pair of numbers, a share that names no lamp or holds no number, and an
/// entry of lamps.leds_3a that names no lamp or an LED the lamp does not take are left out, each
/// kind with one line in the log.
///
/// @param out  Takes the settings, which point into it.
/// @note       The main task calls it after the config's begin(). @p out is large, so it comes
///             from the heap at the start.
void lampSettings(const Config& config, LampConfig& out);

/// Gets the lighting's settings: the adapter's rating from the config and each chain's LEDs from
/// the lamps' groups.
///
/// A missing key gives the 3 A adapter. A group on a chain past F or on a taken chain adds no LEDs.
///
/// @param lamps  The lamps' settings, which lampSettings() filled.
/// @note         The main task calls it after lampSettings().
Lighting::Settings lightingSettings(const Config& config, const Lamps::Settings& lamps);
