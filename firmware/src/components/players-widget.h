// The names a template of a strip of players gives its widgets and its values, by which a game
// fills them. A slide's widget of type players takes the widgets of such a template, the
// firmware's templates/players.yml where it names none. A template's top widget is the strip. It
// holds a slot for each player with the player's number and score, or the slot of the player whose
// turn it is alone, and + PLAYER. A widget in a slot of the player whose turn it is takes its look
// of the state turn.
#pragma once
#include <stdint.h>

namespace players {

/// The most players a strip holds.
constexpr uint8_t SLOTS = 4;

/// The strip, which the game skips while nobody but a single player plays.
constexpr char STRIP[] = "players";
/// A slot for each player, from the first.
constexpr const char* SLOT[SLOTS] = {"player_1", "player_2", "player_3", "player_4"};
/// The label of each slot that shows the player's number, such as "P1".
constexpr const char* NUMBER[SLOTS] = {"number_1", "number_2", "number_3", "number_4"};
/// The value of each slot's score, which a label shows in braces, such as "{score_1}".
constexpr const char* SCORE[SLOTS] = {"score_1", "score_2", "score_3", "score_4"};
/// The slot of the player whose turn it is, for a strip that shows that player alone. It is
/// always in the state turn.
constexpr char TURN_SLOT[] = "turn";
/// The label of the turn's slot that shows the player's number.
constexpr char TURN_NUMBER[] = "turn_number";
/// The value of the turn's player number, such as "P2", which a label shows as "{turn}".
constexpr char TURN[] = "turn";
/// The value of the turn's score, which a label shows as "{turn_score}".
constexpr char TURN_SCORE[] = "turn_score";
/// The control that adds a player while one may join.
constexpr char JOIN[] = "join";

}   // namespace players
