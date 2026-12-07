// Draws Sound or Lights with their two levels.
//
// Design: docs/firmware/host-screens.md.
#pragma once
#include "components/controls.h"
#include "components/slide.h"
#include "host/views/view.h"

/// Sound or Lights: two levels under a header, each from 0 to 100 %. The layout comes from
/// levels-view.yml.
class LevelsView : public View {
public:
    /// What the player can press or move. FIRST and SECOND come with their level's value.
    enum Action : uint8_t { BACK, FIRST, SECOND };
    /// The names on_press takes for the actions.
    static constexpr const char* ACTIONS[] = {"back", "first", "second"};
    /// The widgets the view needs in its layout file.
    static constexpr const char* WIDGETS[] = {"header", "back", "first", "second"};

    /// What the page shows.
    struct Levels {
        const char* title = "";   // "SOUND" or "LIGHTS"
        controls::Fill fill = controls::Fill::SOUND;
        const char* names[2] = {"", ""};   // such as "MUSIC" and "EFFECTS"
        int32_t values[2] = {0, 0};        // 0 to controls::SLIDER_MAX
    };

    void build(lv_obj_t* parent, const Levels& levels, Pressed pressed, void* context);

    /// Gets a level's value.
    ///
    /// @param which  0 for the first level, 1 for the second.
    int32_t level(uint8_t which) const;

    /// Gets the objects of the last build, one for each widget of levels-view.yml.
    ///
    /// @note The objects stay valid while the parent of the last build stands.
    const Slide& built() const { return slide; }

private:
    /// Fills the header and the two levels.
    void adjust(SlideWidget& w, uint16_t item) override;

    Slide slide;
    const Levels* shown = nullptr;   // read while build() builds
    lv_obj_t* levels[2] = {};
};
