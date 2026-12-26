// Reads from the machine config what sits on the port expander's pins: the toggle switch, the
// flipper buttons and the hit targets, each target with the event a hit on it raises. The main
// task hands them to the drivers and to the hit targets component.
//
// Design: docs/firmware/components/hit-targets.md.
#pragma once
#include "components/hit-targets.h"
#include "components/config.h"
#include "drivers/switch-pins.h"

/// Gets the pins of the toggle switch and of the flipper buttons from the config.
///
/// A missing key gives the pin of a default SwitchPins, and 0 a switch the machine lacks. When the
/// others are not different pins of E-3 to E-16, all three take their defaults and one warning is
/// written.
///
/// @note  The main task calls it after the config's begin().
SwitchPins switchPins(const Config& config);

/// Gets the hit targets of hit_targets from the config, each with its pin and the event a hit
/// raises.
///
/// A missing or empty list gives the stock targets of HitTargets::Settings whose pins no switch
/// takes. A list of more than
/// HitTargets::TARGETS entries gives its first HitTargets::TARGETS. An entry is left out when its
/// pin is a foil's, a switch's or an earlier entry's or none of E-1 to E-16, and when its event
/// is not bell_hit or target_hit with a number from 1 after a colon, such as "target_hit:3". Each
/// kind of mistake writes one warning.
///
/// @param switches  The switches' pins, as switchPins() gives them.
/// @note            The main task calls it after the config's begin().
HitTargets::Settings hitTargetSettings(const Config& config, const SwitchPins& switches);
