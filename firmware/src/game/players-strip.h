// The players of a running game on the game's slide: a slot for each player with the score, the
// player whose turn it is lit, and + PLAYER, which adds a player while one may join. A game that
// shows its players puts a widget of type players into its slide file, which takes its widgets
// from a template, and hands this class the widgets, the states and the values its slide asks for.
#pragma once
#include "components/players-widget.h"
#include "components/score-text.h"
#include "components/slide.h"
#include "game/game.h"
#include <lvgl.h>
#include <stdint.h>

static_assert(players::SLOTS == Game::MAX_PLAYERS, "a slot for each player a game takes");

/// Fills the widgets of a strip of players on a game's slide from the game's players, and adds a
/// player on a press of + PLAYER.
class PlayersStrip {
public:
    /// The names of the values a strip's labels show in braces.
    static constexpr const char* VALUES[] = {"score_1", "score_2", "score_3",
                                             "score_4", "turn",    "turn_score"};

    /// Changes a widget of the strip for one build, as the game's players stand.
    ///
    /// The strip is skipped for a single player while nobody may join. A slot past the players
    /// is skipped, and so is + PLAYER while nobody may join.
    ///
    /// @return  False for a widget outside the strip, which stays as it is.
    bool adjust(SlideWidget& w, const Game& game) const;

    /// Gets whether a widget of the strip is in a state: turn holds for the slot, the number and
    /// the score of the player whose turn it is, and always for the widgets of the turn's slot.
    bool inState(const SlideWidget& w, const char* state, const Game& game) const;

    /// Gets the value of a name in braces: a slot's score written short enough for the slot, such
    /// as "1.28M", the number of the player whose turn it is, such as "P2", or that player's score.
    ///
    /// @return  nullptr for a name outside VALUES, or where LVGL's heap is full.
    lv_subject_t* value(const char* name);

    /// Takes the game's players as they stand, and the values take the new scores.
    ///
    /// @return  True where the slots changed since the last call: a player joined, the turn
    ///          passed, or whether a player may join changed. The game's slide then builds anew.
    bool follow(const Game& game);

    /// Lets a press of the slide's + PLAYER add a player to @p game.
    ///
    /// The player joins once LVGL has handled the press, through Game::addPlayer(). A game that
    /// shows the strip builds its slide anew there, as follow() asks.
    ///
    /// @param slide  The slide just built. Without + PLAYER, nothing happens.
    /// @note Call after each build of the slide. @p game stays for good.
    void attach(const Slide& slide, Game& game);

private:
    /// The values the strip makes, in the order of VALUES.
    static constexpr uint8_t TURN_VALUE = players::SLOTS;
    static constexpr uint8_t TURN_SCORE_VALUE = players::SLOTS + 1;
    static constexpr uint8_t VALUE_COUNT = players::SLOTS + 2;

    /// Writes the text of a value from the players as they stand.
    void show(uint8_t v);

    static void pressed(lv_event_t* e);
    static void join(void* strip);

    lv_subject_t* subjects[VALUE_COUNT] = {};
    char texts[VALUE_COUNT][SCORE_TEXT_CHARS] = {};
    int64_t scores[Game::MAX_PLAYERS] = {};
    uint8_t count = 0;   // the players at the last follow(), 0 before the first
    uint8_t current = 0;
    bool joinable = false;
    Game* game = nullptr;   // the game a press of + PLAYER adds a player to
};
