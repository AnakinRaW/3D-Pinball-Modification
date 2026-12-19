// Draws a game's high scores with the countdown to the next game.
//
// Design: docs/firmware/host-screens.md.
#pragma once
#include "components/controls.h"
#include "components/slide.h"
#include "host/views/view.h"

/// The game's list of high scores, each new entry lit, with Games and Play again. The tabs TOP 5
/// and CHAMPIONS in the header switch between the list and the game's champions, each new record
/// lit, and a tab with a new entry behind it carries a lit bulb. The layout comes from
/// high-scores-view.yml.
class HighScoresView : public View {
public:
    static constexpr uint8_t PLACES = 5;    // host-screens.md: a game's list
    static constexpr uint8_t RECORDS = 4;   // the champion categories of a game's list

    /// What the player can press. LIST and CHAMPIONS switch the view to their tab before they
    /// report.
    enum Action : uint8_t { GAMES, PLAY_AGAIN, LIST, CHAMPIONS };
    /// The names on_press takes for the actions.
    static constexpr const char* ACTIONS[] = {"games", "play_again", "list", "champions"};
    /// The widgets the view needs in its layout file.
    static constexpr const char* WIDGETS[] = {
        "header",         "table",          "line",         "place",    "fresh",
        "holder",         "score",          "records",      "record",   "title",
        "record_holder",  "value",          "others",       "games",    "again",
        "tab_list",       "face_list",      "text_list",    "new_list", "tab_champions",
        "face_champions", "text_champions", "new_champions"};

    /// A place of the list.
    struct Entry {
        const char* name = "";   // "???" for a skipped name
        int64_t score = 0;
        bool fresh = false;   // entered by this game, so it is lit
    };

    /// The record of a champion category.
    struct Record {
        const char* title = "";
        const char* name = "";   // "???" for a skipped name
        int64_t value = 0;
        bool fresh = false;   // taken in this game, so it is lit
    };

    /// @param game     The name the band shows in capitals: the list's name, or the game's name
    ///                 for a game whose setups share one list.
    /// @param entries  The list's places, best first.
    /// @param count    The places in use, up to PLACES.
    /// @param records  The champions' records, shown behind the tab CHAMPIONS. Without records
    ///                 the page shows no tabs.
    /// @param held     The records in use, up to RECORDS.
    /// @param others   A line of the players' scores for a game whose scores all missed the list,
    ///                 nullptr otherwise.
    /// @param times    The list keeps times in milliseconds, the shortest first.
    /// @param seconds  The countdown's seconds to Play again.
    void build(lv_obj_t* parent, const char* game, const Entry* entries, uint8_t count,
               const Record* records, uint8_t held, const char* others, bool times, uint8_t seconds,
               Pressed pressed, void* context);

    /// Shows the countdown's seconds on Play again.
    void setCountdown(uint8_t seconds);

    /// Shows the champions in place of the list and lights their tab, or the list again.
    ///
    /// @note  A build without records keeps the list.
    void showChampions(bool champions);

    /// Gets whether the champions show in place of the list.
    bool championsShown() const { return champions; }

    /// Switches to the tab a press names, then reports every press.
    void pressed(uint8_t action, int32_t value) override;

    /// Gets the objects of the last build, one for each widget of high-scores-view.yml,
    /// those of a line from the last place.
    ///
    /// @note The objects stay valid while the parent of the last build stands.
    const Slide& built() const { return slide; }

private:
    /// The list build() builds.
    struct Shown {
        const char* game = "";
        const Entry* entries = nullptr;
        uint8_t count = 0;
        const Record* records = nullptr;
        uint8_t held = 0;
        const char* others = nullptr;
        bool times = false;
    };

    /// Counts the places of the list entries.
    uint16_t items(const char* list) override;

    /// Fills the header, the line of the players' scores and the layout's line for each place and
    /// each record, below the line before.
    void adjust(SlideWidget& w, uint16_t item) override;

    /// Fills the layout's line for a record.
    void adjustRecord(SlideWidget& w, uint16_t item);

    /// Gives a tab the gold plaque of the tab shown, or the coal of the other.
    void lightTab(const char* face, const char* text, bool lit);

    /// Gets whether the list holds an entry of this game.
    bool freshEntry() const;

    /// Gets whether the champions hold a record of this game.
    bool freshRecord() const;

    Slide slide;
    Shown shown;              // read while build() builds
    bool champions = false;   // the champions show in place of the list
    char digits[SCORE_CHARS] = {};
    lv_obj_t* again = nullptr;
};
