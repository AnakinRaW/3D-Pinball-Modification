// The shots the machine offers every game on the card, read from the machine config: each shot's
// name, the event that hits it and the lamp that marks it, and the groups the config suggests. A
// game names them in its rules without declaring them, so a wrongly copied event or lamp cannot
// slip into a game.
//
// Design: docs/firmware/game-files.md.
#pragma once
#include <stddef.h>
#include <stdint.h>

class Config;

struct MachineShots {
    /// The most shots the config offers.
    static constexpr uint8_t SHOTS = 32;   // a decision: every part of the playfield a ball hits
    /// The most groups the config suggests.
    static constexpr uint8_t GROUPS = 16;   // a decision: as GameInterpreter's groups
    /// The shots of all groups together.
    static constexpr uint8_t MEMBERS = 64;   // a decision: sixteen groups of four
    /// The longest name, event or lamp, with its end.
    static constexpr size_t NAME_BYTES = 48;   // a decision: as a lamp's name
    /// The names, events and lamps together.
    static constexpr size_t TEXT_BYTES = 2048;   // a decision: 32 shots of three names each

    struct Shot {
        const char* name = nullptr;
        const char* event = nullptr;
        const char* lamp = nullptr;   // nullptr for none
    };

    struct Group {
        const char* name = nullptr;
        const char* const* shots = nullptr;   // the names of its shots, in the config's order
        uint8_t shotCount = 0;
    };

    /// Holds no shot and no group.
    MachineShots();

    /// Forgets every shot and every group.
    void clear();

    /// Gets the shot of a name, nullptr for none.
    const Shot* shot(const char* name) const;

    /// Gets the group of a name, nullptr for none.
    const Group* group(const char* name) const;

    Shot shots[SHOTS];
    uint8_t shotCount = 0;
    Group groups[GROUPS];
    uint8_t groupCount = 0;
    const char* members[MEMBERS] = {};
    uint8_t memberCount = 0;
    char text[TEXT_BYTES] = {};
    size_t textBytes = 0;
};

/// Fills @p out with the shots and the shot groups of the machine config.
///
/// A shot without an event, a name, an event or a lamp of NAME_BYTES or more, a group's shot the
/// config does not offer, and the shots and groups past the room are left out, each kind with one
/// line in the log.
///
/// @param out  Takes the shots and the groups in place of what it held. They point into it.
/// @note       The main task calls it after the config's begin(), before the first game loads.
void machineShotSettings(const Config& config, MachineShots& out);
