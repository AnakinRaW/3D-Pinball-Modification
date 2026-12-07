// Draws Game over with the players' scores at a game's end.
//
// Design: docs/firmware/host-screens.md.
#pragma once
#include "components/controls.h"
#include "components/slide.h"
#include "host/views/view.h"

/// Game over: every player's score between curtains drawn to the screen's edges, each marked TOP 5
/// where it made the game's list. A tap anywhere goes on. The layout comes from game-over-view.yml.
class GameOverView : public View {
public:
    static constexpr uint8_t PLAYERS_MAX = 4;   // host-screens.md: a game's players

    /// What the player can press. A tap anywhere on the page reports GO_ON.
    enum Action : uint8_t { GO_ON };
    /// The names on_press takes for the actions, nullptr for an action no press reports.
    static constexpr const char* ACTIONS[] = {nullptr};
    /// The widgets the view needs in its layout file.
    static constexpr const char* WIDGETS[] = {"banner",     "single", "single_score", "single_top",
                                              "footer_one", "line",   "winner",       "rank",
                                              "player",     "score",  "top",          "footer_all"};

    /// A player's result.
    struct Player {
        uint32_t score = 0;
        uint8_t place = 0;   // the place in the game's list, 1 to 5, 0 where the score missed it
    };

    /// Builds the scores into @p parent.
    ///
    /// @param players  The players in their order.
    /// @param count    The players, 1 to PLAYERS_MAX.
    /// @param pressed  Runs with GO_ON on a tap anywhere.
    void build(lv_obj_t* parent, const Player* players, uint8_t count, Pressed pressed,
               void* context);

    /// Gets the objects of the last build, one for each widget of game-over-view.yml,
    /// those of a line from the last player.
    ///
    /// @note The objects stay valid while the parent of the last build stands.
    const Slide& built() const { return slide; }

private:
    /// Counts the lines of the list players.
    uint16_t items(const char* list) override;

    /// Fills the banner, the single player's score and the footers.
    void adjust(SlideWidget& w, uint16_t item) override;

    /// Fills the layout's line for the player at @p item by rank and places it below the line
    /// before.
    void adjustLine(SlideWidget& w, uint16_t item);

    Slide slide;
    const Player* players = nullptr;   // read while build() builds
    uint8_t count = 0;
    bool best = false;                 // a player made the game's best score
    uint8_t order[PLAYERS_MAX] = {};   // the players by score, the winner first
    char number[2] = {};               // the rank of the line being built
    char name[3] = {};                 // its player, such as P2
    char digits[SCORE_CHARS] = {};
};
