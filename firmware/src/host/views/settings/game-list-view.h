// Draws the games of Game settings, each with its title and what its page holds, in a list that
// scrolls. A tap on a game opens its page of settings and statistics.
//
// Design: docs/firmware/host-screens.md.
#pragma once
#include "components/controls.h"
#include "components/slide.h"
#include "host/views/view.h"

/// The games of Game settings in a list that scrolls, each with its title and a line of detail. The
/// layout comes from game-list-view.yml.
class GameListView : public View {
public:
    /// What the player can press. GAME comes with the game's index.
    enum Action : uint8_t { BACK, GAME };
    /// The names on_press takes for the actions.
    static constexpr const char* ACTIONS[] = {"back", "game"};
    /// The widgets the view needs in its layout file.
    static constexpr const char* WIDGETS[] = {"back", "game"};
    /// The most games the list shows.
    static constexpr uint8_t ROWS = 8;   // a decision: as many games as the game choice keeps

    /// A game's row.
    struct Game {
        const char* title = "";    // such as "Star Hunt"
        const char* detail = "";   // such as "4 settings"
    };

    /// Builds the list into @p parent.
    ///
    /// The view keeps @p games while build() runs.
    void build(lv_obj_t* parent, const Game* games, uint8_t count, Pressed pressed, void* context);

    /// Gets the objects of the last build, one for each widget of game-list-view.yml, those of a
    /// row from the last game.
    ///
    /// @note The objects stay valid while the parent of the last build stands.
    const Slide& built() const { return slide; }

private:
    /// Counts the games of the list games.
    uint16_t items(const char* list) override;

    /// Fills each row with its game.
    void adjust(SlideWidget& w, uint16_t item) override;

    Slide slide;
    const Game* games = nullptr;   // read while build() builds
    uint8_t count = 0;
};
