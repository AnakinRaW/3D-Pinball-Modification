// Draws Game over with the players' scores or times at a game's end.
//
// Design: docs/firmware/host-screens.md.
#pragma once
#include "components/controls.h"
#include "components/slide.h"
#include "host/views/view.h"

/// Game over: every player's score or time between curtains drawn to the screen's edges, each
/// marked TOP 5 where it made the game's list. A tap anywhere goes on. A setup that keeps no list
/// offers Games and Play again on the page. The layout comes from game-over-view.yml.
class GameOverView : public View {
public:
    static constexpr uint8_t PLAYERS_MAX = 4;   // host-screens.md: a game's players
    /// A player's time where the player did not reach the goal.
    static constexpr uint32_t NO_TIME = UINT32_MAX;

    /// What the player can press. A tap anywhere on the page reports GO_ON.
    enum Action : uint8_t { GO_ON, GAMES, PLAY_AGAIN };
    /// The names on_press takes for the actions, nullptr for an action no press reports.
    static constexpr const char* ACTIONS[] = {nullptr, "games", "play_again"};
    /// The widgets the view needs in its layout file.
    static constexpr const char* WIDGETS[] = {
        "banner",     "list",    "single",     "single_caption", "single_score", "single_top",
        "footer_one", "line",    "winner",     "rank",           "player",       "score",
        "top",        "no_time", "footer_all", "games",          "again"};

    /// A player's result.
    struct Player {
        int64_t score = 0;
        uint8_t place = 0;   // the place in the game's list, 1 to 5, 0 where the result missed it
        uint32_t timeMs = NO_TIME;   // the time to the goal, for a list of times
    };

    /// What the page shows.
    struct Result {
        const Player* players = nullptr;   // the players in their order
        uint8_t count = 0;                 // 1 to PLAYERS_MAX
        bool times = false;                // the list keeps times: each player's time, or NO TIME
        bool kept = true;                  // the setup keeps a list, else Games and Play again show
        const char* list = "";             // the list's name, "" for none
        uint8_t seconds = 0;               // the countdown to Play again, without a list
    };

    /// Builds the results into @p parent.
    ///
    /// The view reads @p result while build() runs.
    ///
    /// @param pressed  Runs with GO_ON on a tap anywhere, with GAMES and PLAY_AGAIN for the
    ///                 buttons of a setup without a list.
    void build(lv_obj_t* parent, const Result& result, Pressed pressed, void* context);

    /// Shows the countdown's seconds on Play again.
    void setCountdown(uint8_t seconds);

    /// Gets the objects of the last build, one for each widget of game-over-view.yml,
    /// those of a line from the last player.
    ///
    /// @note The objects stay valid while the parent of the last build stands.
    const Slide& built() const { return slide; }

private:
    /// Counts the lines of the list players.
    uint16_t items(const char* list) override;

    /// Fills the banner, the single player's result, the footers and the buttons.
    void adjust(SlideWidget& w, uint16_t item) override;

    /// Fills the layout's line for the player at @p item by rank and places it below the line
    /// before.
    void adjustLine(SlideWidget& w, uint16_t item);

    /// Gets whether the player at @p a ranks before the one at @p b.
    bool before(uint8_t a, uint8_t b) const;

    /// Writes a player's result: the time, or the score without a time.
    void writeResult(const Player& p);

    Slide slide;
    const Player* players = nullptr;   // read while build() builds
    uint8_t count = 0;
    bool times = false;
    bool kept = true;
    const char* list = "";
    bool best = false;                 // a player made the game's best
    uint8_t order[PLAYERS_MAX] = {};   // the players by rank, the winner first
    char number[2] = {};               // the rank of the line being built
    char name[3] = {};                 // its player, such as P2
    char digits[SCORE_CHARS] = {};
    lv_obj_t* again = nullptr;
};
