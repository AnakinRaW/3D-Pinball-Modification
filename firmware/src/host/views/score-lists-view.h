// The high scores of a game outside its post-game, one list at a time: a bar that names the list
// with arrows to the list before and after it, the places of the list below, and a button that
// opens the game's statistics.
//
// Design: docs/firmware/host-screens.md.
#pragma once
#include "host/views/view.h"

class ScoreListsView : public View {
public:
    static constexpr uint8_t PLACES = 5;   // host-screens.md: a game's list

    /// What the player can press.
    enum Action : uint8_t { BACK, STATS, PREVIOUS, NEXT };
    /// The names on_press takes for the actions.
    static constexpr const char* ACTIONS[] = {"back", "stats", "previous", "next"};
    /// The widgets the view needs in its layout file.
    static constexpr const char* WIDGETS[] = {"header",   "back",   "stats", "bar",   "list",
                                              "previous", "next",   "empty", "table", "line",
                                              "place",    "holder", "score"};

    /// A place of the list.
    struct Entry {
        const char* name = "";   // "???" for a skipped name
        int64_t value = 0;       // a score, or a time in milliseconds
    };

    /// What the page shows.
    struct List {
        const char* game = "";   // the game's name, in capitals
        const char* name = "";   // the list's name, such as "1000 CHALLENGE · HARD"
        const Entry* entries = nullptr;
        uint8_t count = 0;       // the places in use, up to PLACES
        bool times = false;      // the list keeps times, the shortest first
        bool stepping = false;   // the game keeps further lists, so the arrows show
    };

    /// Builds the page into @p parent.
    ///
    /// The view reads @p list while build() runs.
    ///
    /// @param pressed  Runs with BACK, STATS, PREVIOUS and NEXT.
    void build(lv_obj_t* parent, const List& list, Pressed pressed, void* context);

    /// Gets the objects of the last build, one for each widget of score-lists-view.yml, those of
    /// a line from the last place.
    ///
    /// @note The objects stay valid while the parent of the last build stands.
    const Slide& built() const { return slide; }

private:
    /// Counts the places of the list entries.
    uint16_t items(const char* list) override;

    /// Fills the header, the bar and each place.
    void adjust(SlideWidget& w, uint16_t item) override;

    Slide slide;
    const List* shown = nullptr;   // read while build() builds
    char digits[SCORE_CHARS] = {};
};
