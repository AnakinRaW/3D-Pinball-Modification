// Draws a game's settings, each with its value, which a tap moves on.
//
// Design: docs/firmware/host-screens.md.
#pragma once
#include "components/controls.h"
#include "components/slide.h"
#include "host/views/view.h"

/// A game's settings in a list that scrolls under the game's name, each with its value. A tap on
/// a setting moves it to its next value. The layout comes from game-settings-view.yml.
class GameSettingsView : public View {
public:
    /// What the player can press. SETTING comes with the setting's index.
    enum Action : uint8_t { BACK, SETTING };
    /// The names on_press takes for the actions.
    static constexpr const char* ACTIONS[] = {"back", "setting"};
    /// The widgets the view needs in its layout file.
    static constexpr const char* WIDGETS[] = {"back", "setting"};
    /// The most settings the page shows.
    static constexpr uint8_t ROWS = 8;   // game-files.md: a game's settings fill one page

    /// A setting's row.
    struct Setting {
        const char* label = "";   // such as "Balls"
        const char* value = "";   // such as "3" or "hard"
    };

    /// Builds the page into @p parent.
    ///
    /// The view keeps @p settings, which stay valid while the view is open.
    ///
    /// @param title  The game's name, in capitals.
    void build(lv_obj_t* parent, const char* title, const Setting* settings, uint8_t count,
               Pressed pressed, void* context);

    /// Shows a setting's value anew.
    ///
    /// @param i  Counted from 0, below the settings of the last build.
    void show(uint8_t i, const char* value);

    /// Gets the objects of the last build, one for each widget of game-settings-view.yml, those
    /// of a row from the last setting.
    ///
    /// @note The objects stay valid while the parent of the last build stands.
    const Slide& built() const { return slide; }

private:
    /// Counts the settings of the list settings.
    uint16_t items(const char* list) override;

    /// Fills the header with the game's name and each row with its setting.
    void adjust(SlideWidget& w, uint16_t item) override;

    /// Keeps each row's object for show().
    void itemBuilt(const char* list, uint16_t item) override;

    Slide slide;
    const char* title = "";
    const Setting* settings = nullptr;   // read while build() builds
    uint8_t count = 0;
    lv_obj_t* rows[ROWS] = {};
};
