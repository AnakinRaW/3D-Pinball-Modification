// Draws Sound with its two levels or Lights with its three.
//
// Design: docs/firmware/host-screens.md.
#pragma once
#include "components/controls.h"
#include "components/slide.h"
#include "host/views/view.h"

/// Sound or Lights: two or three levels under a header, each from 0 to 100 %. The layout comes
/// from levels-view.yml, which spreads two levels over the page and stacks three closer.
class LevelsView : public View {
public:
    static constexpr uint8_t MOST = 3;   // the levels a page holds at most

    /// What the player can press or move. FIRST, SECOND and THIRD come with their level's value.
    enum Action : uint8_t { BACK, FIRST, SECOND, THIRD };
    /// The names on_press takes for the actions.
    static constexpr const char* ACTIONS[] = {"back", "first", "second", "third"};
    /// The widgets the view needs in its layout file: two levels spread, then three stacked.
    static constexpr const char* WIDGETS[] = {"header", "back",   "first", "second",
                                              "top",    "middle", "bottom"};

    /// What the page shows.
    struct Levels {
        const char* title = "";   // "SOUND" or "LIGHTS"
        controls::Fill fill = controls::Fill::SOUND;
        uint8_t count = 2;                        // the levels shown, 2 or MOST
        const char* names[MOST] = {"", "", ""};   // such as "MUSIC" and "EFFECTS"
        int32_t values[MOST] = {0, 0, 0};         // 0 to controls::SLIDER_MAX
    };

    /// Builds the page with the levels of @p levels.
    ///
    /// A count below 2 counts as 2 and one above MOST as MOST.
    void build(lv_obj_t* parent, const Levels& levels, Pressed pressed, void* context);

    /// Gets a level's value.
    ///
    /// @param which  0 for the first level, 1 for the second, 2 for the third.
    /// @return       0 for a level the page does not show.
    int32_t level(uint8_t which) const;

    /// Gets the objects of the last build, one for each widget of levels-view.yml.
    ///
    /// @note The objects stay valid while the parent of the last build stands.
    const Slide& built() const { return slide; }

private:
    /// Fills the header and the levels, and leaves out the arrangement the count does not take.
    void adjust(SlideWidget& w, uint16_t item) override;

    Slide slide;
    const Levels* shown = nullptr;   // read while build() builds
    uint8_t count = 0;               // the levels of the last build
    lv_obj_t* levels[MOST] = {};
};
