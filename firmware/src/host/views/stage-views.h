// Draws the stage the host shows at a game's start and end: the launch card that the curtain opens
// on, the closed curtain between the host and a game, and Game over with the players' scores.
//
// Design: docs/firmware/host-screens.md, Launch card, Curtain and Game over.
#pragma once
#include "components/controls.h"
#include "components/slide.h"
#include "view.h"

/// The launch card: the game's name in gold lettering and its high score between the open
/// curtains, with the swipe for the menu named below. The layout comes from launch-card-view.yml.
class LaunchCardView : public View {
public:
    /// The widgets the view needs in its layout file.
    static constexpr const char* WIDGETS[] = {"name", "score"};

    /// Builds the card into @p parent. It has nothing to press.
    ///
    /// @param name       The game's name, in capitals.
    /// @param highScore  The game's high score.
    void build(lv_obj_t* parent, const char* name, uint32_t highScore);

    /// Gets the objects of the last build, one for each widget of launch-card-view.yml.
    ///
    /// @note The objects stay valid while the parent of the last build stands.
    const Slide& built() const { return slide; }

private:
    /// Fills the game's name and its high score.
    void adjust(SlideWidget& w, uint16_t item) override;

    Slide slide;
    const char* game = "";   // read while build() builds
    const char* digits = "";
};

/// The curtain between the host and a game, with a gold plaque naming where the machine goes. The
/// layout comes from curtain-view.yml, which moves the halves with its transitions close and open.
class CurtainView : public View {
public:
    /// The widgets the view needs in its layout file.
    static constexpr const char* WIDGETS[] = {"plaque", "where"};

    /// Builds the curtain into @p parent, open and hidden with its valance. It has nothing to
    /// press.
    void build(lv_obj_t* parent);

    /// Shows the curtain with its valance and closes it in closeMs(). The plaque shows at once.
    ///
    /// @param name  What the plaque names, such as the game's name, in capitals.
    /// @param at    True closes it at once, as a picture of the closed curtain.
    void close(const char* name, bool at = false);

    /// Opens the curtain in openMs() and then hides it with its valance. The plaque goes at once.
    void open();

    /// Gets whether the curtain is closed or closing.
    bool isClosed() const { return closed; }

    /// Gets how long the curtain takes to close, as the layout's transition close gives it.
    uint32_t closeMs() const { return slide.length("close"); }

    /// Gets how long the curtain takes to open, as the layout's transition open gives it.
    uint32_t openMs() const { return slide.length("open"); }

    /// Gets the objects of the last build, one for each widget of curtain-view.yml.
    ///
    /// @note The objects stay valid while the parent of the last build stands.
    const Slide& built() const { return slide; }

private:
    /// Hides the whole curtain once it has opened.
    static void opened(void* user);

    Slide slide;
    lv_obj_t* plaque = nullptr;
    lv_obj_t* where = nullptr;
    bool closed = false;
};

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

/// Gets a place's short name, "1ST" to "5TH", or "" for a place outside the list.
const char* placeName(uint8_t place);
