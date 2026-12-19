// Draws a game's rule card: the game's title with its balls and its players, and a line behind a
// dot for each feature the game names, in a list that scrolls. The back button leads to the game
// choice, and over a running game the close button leads back into the game.
//
// Design: docs/firmware/host-screens.md.
#pragma once
#include "components/controls.h"
#include "components/slide.h"
#include "host/views/view.h"

/// A game's rule card in a list that scrolls. The layout comes from rule-card-view.yml.
class RuleCardView : public View {
public:
    /// What the player can press.
    enum Action : uint8_t { BACK, LISTS };
    /// The names on_press takes for the actions.
    static constexpr const char* ACTIONS[] = {"back", "lists"};
    /// The widgets the view needs in its layout file.
    static constexpr const char* WIDGETS[] = {"back",  "close", "lists", "heading",
                                              "empty", "line",  "title", "text"};
    /// The most lines the card shows.
    static constexpr uint8_t LINES = 8;   // a decision: as many as a game's card holds

    /// A line of the card.
    struct Line {
        const char* title = "";   // such as "TOP LANES"
        const char* text = "";    // such as "Roll over all three lanes to light the next star."
    };

    /// What the card shows.
    struct Card {
        const char* heading = "";   // such as "STAR HUNT · 3 BALLS · 1 TO 4 PLAYERS"
        const Line* lines = nullptr;
        uint8_t count = 0;
        bool inGame = false;   // the card stands over a running game and closes at the right edge
        bool lists = false;    // the trophy opens the game's high scores
    };

    /// Builds the card into @p parent.
    ///
    /// The view keeps @p card while build() runs. The trophy stands only outside a game.
    ///
    /// @param pressed  Runs with BACK, and with LISTS for the trophy.
    void build(lv_obj_t* parent, const Card& card, Pressed pressed, void* context);

    /// Gets the objects of the last build, one for each widget of rule-card-view.yml, those of a
    /// line from the last line.
    ///
    /// @note The objects stay valid while the parent of the last build stands.
    const Slide& built() const { return slide; }

private:
    /// Counts the lines of the list lines.
    uint16_t items(const char* list) override;

    /// Fills each line, the heading and the buttons.
    void adjust(SlideWidget& w, uint16_t item) override;

    Slide slide;
    const Card* card = nullptr;   // read while build() builds
    uint8_t count = 0;
};
