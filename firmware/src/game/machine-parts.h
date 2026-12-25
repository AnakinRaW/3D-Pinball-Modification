// Names the parts of the machine that a build may leave out, and holds a set of them. A game names
// the parts it needs in such a set, and the host compares it with the parts the machine has.
//
// Design: docs/firmware/game-files.md, Needed parts.
#pragma once
#include <stdint.h>

/// A part a build may leave out.
enum class MachinePart : uint8_t {
    BELLS,             // both bells
    TARGETS,           // both stand-up targets
    FLIPPER_BUTTONS,   // both flipper buttons
    TOGGLE_SWITCH,
    COUNT,   // the number of parts
};

/// A set of parts.
class MachineParts {
public:
    /// The parts' names in a game's file, in the order of MachinePart.
    static constexpr const char* NAMES[] = {"bells", "targets", "flipper_buttons", "toggle_switch"};
    /// The parts' names for a player, in the order of MachinePart.
    static constexpr const char* LABELS[] = {"bells", "targets", "flipper buttons",
                                             "toggle switch"};

    /// Gets the set of every part.
    static constexpr MachineParts all() {
        MachineParts p;
        p.bits = (1u << unsigned(MachinePart::COUNT)) - 1u;
        return p;
    }

    /// Adds @p part where @p there is true, and leaves the set as it is otherwise.
    void add(MachinePart part, bool there = true) {
        bits = uint8_t(bits | ((there ? 1u : 0u) << unsigned(part)));
    }

    /// Gets whether the set holds @p part.
    bool has(MachinePart part) const { return (bits & (1u << unsigned(part))) != 0; }

    /// Gets whether the set holds no part.
    bool empty() const { return bits == 0; }

    /// Gets the parts of this set that @p other lacks.
    MachineParts without(MachineParts other) const {
        MachineParts p;
        p.bits = uint8_t(bits & ~unsigned(other.bits));
        return p;
    }

private:
    uint8_t bits = 0;   // bit n for the MachinePart n
};

static_assert(sizeof(MachineParts::NAMES) / sizeof(MachineParts::NAMES[0]) ==
                      unsigned(MachinePart::COUNT) &&
                  sizeof(MachineParts::LABELS) / sizeof(MachineParts::LABELS[0]) ==
                      unsigned(MachinePart::COUNT),
              "a name and a label for each part");
