// The kind of list of high scores a game's setup keeps.
#pragma once
#include <stdint.h>

/// The list of high scores a setup keeps.
enum class ScoreKind : uint8_t {
    SCORE,   // the higher score wins
    TIME,    // the shorter time to the goal wins
    NONE,    // no list
};
