// Writes what the host's screens tell of a game's setup: the choices picked away from the ones the
// game starts with, whether a setting stands away from its default, and the name of a list of
// high scores, such as "1000 CHALLENGE · HARD".
//
// Design: docs/firmware/host-screens.md.
#pragma once
#include "game/game.h"
#include <stddef.h>

namespace setupTexts {

/// The room for a setup's text with its end, a decision: a line of the host's screens.
constexpr size_t TEXT_BYTES = 64;

/// Writes the labels of the picked choices that differ from the choices the game starts with,
/// in the order of the options and joined by a middle dot, such as "1000 CHALLENGE · HARD".
///
/// @param out  Takes the text, empty where every option stands at its first choice. A label that
///             no longer fits TEXT_BYTES is left out whole.
void changedChoices(const Game& game, char (&out)[TEXT_BYTES]);

/// Gets whether a setting of the game stands away from its default.
bool settingsChanged(const Game& game);

/// Writes the name of a list of high scores from its key: the label of each choice the key names,
/// and each setting the key names with its label and its value in capitals, joined by a middle
/// dot, such as "1000 CHALLENGE · HARD · ROUNDS 5".
///
/// @param key  A key as Game::scoresKey() writes it. A part the game does not know is written as
///             it stands, in capitals.
/// @param out  Takes the name, empty for an empty key. A part that no longer fits TEXT_BYTES is
///             left out whole.
void listName(const Game& game, const char* key, char (&out)[TEXT_BYTES]);

}   // namespace setupTexts
