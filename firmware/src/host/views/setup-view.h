// The setup of a game before it starts: a row of chips for each option of the game, the picked
// choice on gold, the sentence on the choice the flipper buttons focus, the best of the list the
// setup plays for, and Play. Reset in the header returns every option to its first choice.
//
// Design: docs/firmware/host-screens.md.
#pragma once
#include "host/views/view.h"

class SetupView : public View {
public:
    /// The most options and the most choices of an option the page shows.
    static constexpr uint8_t OPTIONS = 3;       // game-definition.h: one row of chips each
    static constexpr uint8_t CHOICES = 4;       // game-definition.h: four chips fill a row
    static constexpr int32_t ROW_PX = 304;      // the row of chips, as setup-view.yml sets it
    static constexpr int32_t CHIP_GAP_PX = 8;   // between two chips, as setup-view.yml sets it

    /// What the player can press. A chip reports PICK_0 to PICK_3 by its place in the row, with
    /// the option's index.
    enum Action : uint8_t { BACK, RESET, PLAY, PICK_0, PICK_1, PICK_2, PICK_3 };
    /// The names on_press takes for the actions.
    static constexpr const char* ACTIONS[] = {"back",   "reset",  "play",  "pick_0",
                                              "pick_1", "pick_2", "pick_3"};
    /// The widgets the view needs in its layout file.
    static constexpr const char* WIDGETS[] = {"header", "back",   "reset",  "options",   "option",
                                              "label",  "chip_0", "chip_1", "chip_2",    "chip_3",
                                              "about",  "best",   "play",   "best_label"};
    /// A chip's widget by its place in the row.
    static constexpr const char* CHIPS[CHOICES] = {"chip_0", "chip_1", "chip_2", "chip_3"};

    /// A choice of an option.
    struct Choice {
        const char* label = "";   // in capitals
        const char* about = "";   // one sentence, "" for none
    };

    /// An option with its choices.
    struct Option {
        const char* label = "";   // such as "DIFFICULTY"
        Choice choices[CHOICES];
        uint8_t count = 0;    // 2 to CHOICES
        uint8_t picked = 0;   // counted from 0
    };

    /// What the page shows.
    struct Setup {
        const char* game = "";   // the game's name, in capitals
        const Option* options = nullptr;
        uint8_t count = 0;            // 1 to OPTIONS
        bool changed = false;         // an option stands away from its first choice
        const char* bestLabel = "";   // such as "BEST TIME"
        const char* best = "";        // such as "1:05.3"
        bool kept = true;             // the setup keeps a list, else the best shows dimmed
        const char* about = "";       // the sentence on the choice picked last
        uint8_t focus = UINT8_MAX;    // the option whose picked chip takes the focus, or none
    };

    /// Builds the page into @p parent.
    ///
    /// The view keeps @p setup while build() runs. A chip that the flipper buttons focus writes
    /// the sentence on its choice into the line below the chips.
    ///
    /// @param pressed  Runs with BACK, RESET, PLAY, and PICK_0 to PICK_3 with the option's index.
    void build(lv_obj_t* parent, const Setup& setup, Pressed pressed, void* context);

    /// Gets the objects of the last build, one for each widget of setup-view.yml, those of an
    /// option from the last option.
    ///
    /// @note The objects stay valid while the parent of the last build stands.
    const Slide& built() const { return slide; }

    /// Gets a chip of the last build, nullptr for one it skipped.
    ///
    /// @param option  Counted from 0.
    /// @param choice  Counted from 0.
    lv_obj_t* chip(uint8_t option, uint8_t choice) const;

private:
    /// Counts the options of the list options.
    uint16_t items(const char* list) override;

    /// Fills the header, the chips of each option, the sentence and the best.
    void adjust(SlideWidget& w, uint16_t item) override;

    /// Keeps the objects of an option's chips and lets a focused chip write its sentence.
    void itemBuilt(const char* list, uint16_t item) override;

    static void focused(lv_event_t* e);

    Slide slide;
    const Setup* setup = nullptr;   // read while build() builds
    lv_obj_t* chips[OPTIONS][CHOICES] = {};
    const char* abouts[OPTIONS][CHOICES] = {};
    lv_obj_t* aboutLine = nullptr;
};
