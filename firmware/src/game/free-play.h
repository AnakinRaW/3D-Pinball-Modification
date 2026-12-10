// The built-in game of this firmware: free play for up to four players without rules. Its intro
// ends at once. During play every tap on the screen and every move of the toggle switch scores
// FREE_PLAY_POINTS for the player whose turn it is. A finger that rests on the screen ends that
// player's turn as a drained ball would, and the last player's turn ends play. Further players
// join while the first player's turn lasts, by a press on + PLAYER in the strip of players along
// the top edge. The game shows the score of the player whose turn it is in the middle of the
// screen, lights the left perimeter in a rainbow and runs without a card. Its slide comes from the
// file free-play/slides/play.yml, which the firmware carries. The game interpreter runs it from
// the definition here.
//
// Design: docs/firmware/game-abstraction.md, Host.
#pragma once
#include "game/rules/interpreter/game-builder.h"
#include <stdint.h>

/// The game's name in its directory and the name the game choice shows.
constexpr const char* FREE_PLAY_ID = "free-play";
constexpr const char* FREE_PLAY_TITLE = "FREE PLAY";

/// The game's one mode, which runs from its start to its stop and shows its slide.
constexpr ModeName FREE_PLAY_MODE{"play"};

/// What a tap or a move of the toggle switch scores, a decision.
constexpr int32_t FREE_PLAY_POINTS = 1000;

/// Declares free play's rules.
void defineFreePlay(GameBuilder& game);
