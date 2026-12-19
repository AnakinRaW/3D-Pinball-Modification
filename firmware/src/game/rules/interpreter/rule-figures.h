// Fills the figures in braces of a text of a game's rules, such as the line of a rule card that
// reads "Scores {ramp_points}", so the text a player reads gives the numbers the game plays with.
//
// Design: docs/firmware/game-files.md.
#pragma once
#include "game/rules/interpreter/game-definition.h"
#include <stddef.h>
#include <stdint.h>

/// Writes a text of a game's rules with each figure in braces replaced by its value.
///
/// A variable shows the value it starts at, the one a picked choice gives where one does, and a
/// setting its value, an option by its name. An
/// object shows the figures of its kind, such as {hits.target} or {clock.time}, and a mode its
/// time as {rescue.timeout}. An amount takes commas between its thousands, such as 2,500, and a
/// time takes seconds where it is whole seconds, such as 30s, and milliseconds otherwise.
///
/// @param d         The game's rules.
/// @param settings  The settings' values, one for each of @p d's settings, or nullptr for their
///                  defaults.
/// @param picks     The picked choice of each of @p d's options, or nullptr for their defaults.
/// @param mode      The mode whose objects a name finds first, or GameDefinition::GAME for none.
/// @param text      The text with its figures in braces.
/// @param out       Receives the text, cut at @p size with its end.
/// @param size      The room of @p out, at least 1.
/// @note            A name the rules lack stays as written, braces included. The loader reports
///                  it.
void fillFigures(const GameDefinition& d, const int32_t* settings, const uint8_t* picks,
                 uint8_t mode, const char* text, char* out, size_t size);
