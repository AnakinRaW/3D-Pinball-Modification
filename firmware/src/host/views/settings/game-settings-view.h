// Draws a game's page of Game settings with the tabs SETTINGS and STATS. SETTINGS lists the game's
// settings, each with its value, which a tap moves on. STATS lists the game's high scores, its
// champions and the values it keeps across its games, above the button that resets them.
//
// Design: docs/firmware/host-screens.md.
#pragma once
#include "components/controls.h"
#include "components/slide.h"
#include "host/views/view.h"

/// A game's page under the game's name with the tabs SETTINGS and STATS. A game without settings
/// shows STATS alone. The layout comes from game-settings-view.yml.
class GameSettingsView : public View {
public:
    /// What the player can press. SETTING comes with the setting's index.
    /// DEFAULTS returns every setting to its default.
    enum Action : uint8_t { BACK, SETTING, SETTINGS_TAB, STATS_TAB, RESET, DEFAULTS };
    /// The names on_press takes for the actions.
    static constexpr const char* ACTIONS[] = {"back",      "setting", "settings_tab",
                                              "stats_tab", "reset",   "defaults"};
    /// The widgets the view needs in its layout file.
    static constexpr const char* WIDGETS[] = {
        "back",  "header", "tab_settings", "tab_stats", "settings", "setting", "changed",
        "stats", "entry",  "record",       "stat",      "empty",    "reset",   "defaults"};
    /// The most settings the page shows.
    static constexpr uint8_t ROWS = 8;   // game-files.md: a game's settings fill one page
    /// The most places of the high scores the page shows.
    static constexpr uint8_t PLACES = 5;   // host-screens.md: a game's list
    /// The most champion categories the page shows.
    static constexpr uint8_t RECORDS = 4;   // as many as a game's list keeps
    /// The most values the page shows that the game keeps across its games.
    static constexpr uint8_t STATS = 8;   // a decision: one screen of rows

    /// A setting's row.
    struct Setting {
        const char* label = "";   // such as "Balls"
        const char* value = "";   // such as "3" or "hard"
        bool changed = false;     // away from its default, so its bulb is lit
    };

    /// A place of the high scores.
    struct Entry {
        const char* name = "";   // "???" for a skipped name
        int64_t score = 0;
    };

    /// The record of a champion category.
    struct Record {
        const char* title = "";
        const char* name = "";
        int64_t value = 0;
    };

    /// A value the game keeps across its games.
    struct Stat {
        const char* title = "";
        int64_t value = 0;
    };

    /// What STATS shows.
    struct Stats {
        const Entry* entries = nullptr;
        uint8_t entryCount = 0;
        const Record* records = nullptr;
        uint8_t recordCount = 0;
        const Stat* values = nullptr;
        uint8_t valueCount = 0;
        bool times = false;   // the list keeps times, the shortest first
    };

    /// Builds the page into @p parent.
    ///
    /// The view keeps @p settings, which stay valid while the view is open. It reads @p stats
    /// while build() runs.
    ///
    /// @param title  The game's name, in capitals.
    /// @param stats  True opens the page on STATS, as it always does for a game without settings.
    void build(lv_obj_t* parent, const char* title, const Setting* settings, uint8_t count,
               const Stats& statistics, bool stats, Pressed pressed, void* context);

    /// Shows a setting's value anew, with its bulb lit while it stands away from its default.
    ///
    /// SETTINGS shows the button that returns every setting to its default while one of them
    /// stands away from it.
    ///
    /// @param i  Counted from 0, below the settings of the last build.
    void show(uint8_t i, const char* value, bool changed);

    /// Shows STATS or SETTINGS, as the tabs do. A game without settings keeps STATS.
    void showStats(bool stats);

    /// Gets whether the page shows STATS.
    bool statsShown() const { return statsOn; }

    /// Gets the objects of the last build, one for each widget of game-settings-view.yml, those
    /// of a repeated row from its last item.
    ///
    /// @note The objects stay valid while the parent of the last build stands.
    const Slide& built() const { return slide; }

private:
    /// Switches the tabs before it reports them.
    void pressed(uint8_t action, int32_t value) override;

    /// Counts the rows of the lists settings, entries, records and stats.
    uint16_t items(const char* list) override;

    /// Fills the header with the game's name and each row with its setting or its value.
    void adjust(SlideWidget& w, uint16_t item) override;

    /// Keeps each setting's row for show().
    void itemBuilt(const char* list, uint16_t item) override;

    /// Gives a tab the gold plaque where it shows, the stage's coal otherwise.
    void lightTab(const char* face, const char* text, bool lit);

    Slide slide;
    const char* title = "";
    const Setting* settings = nullptr;
    uint8_t count = 0;
    const Stats* shown = nullptr;   // read while build() builds
    bool statsOn = false;
    /// Shows the button of the defaults on SETTINGS while a setting stands away from its default.
    void showDefaults();

    lv_obj_t* rows[ROWS] = {};
    lv_obj_t* bulbs[ROWS] = {};
    bool changed[ROWS] = {};
    char digits[SCORE_CHARS] = {};
    char place[8] = {};   // "1" to "5", with room for any row's number
};
