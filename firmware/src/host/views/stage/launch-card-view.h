// Draws the launch card that the curtain opens on at a game's start.
//
// Design: docs/firmware/host-screens.md.
#pragma once
#include "components/controls.h"
#include "components/slide.h"
#include "host/views/view.h"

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
