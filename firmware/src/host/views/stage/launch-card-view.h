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
    static constexpr const char* WIDGETS[] = {"name", "modes", "best", "caption", "score"};
    /// The box's top below the name, and below the line of the modes.
    static constexpr int32_t BOX_Y_PX = 136;   // the storyboard's launch card
    static constexpr int32_t BOX_BELOW_MODES_PX = 140;

    /// What the card shows.
    struct Card {
        const char* name = "";      // the game's name, in capitals
        const char* modes = "";     // the modes picked away from the game's start, "" for none
        const char* caption = "";   // such as "HIGH SCORE" or "BEST TIME", "" without a list
        const char* best = "";      // the best of the list, such as "1:05.3"
    };

    /// Builds the card into @p parent. It has nothing to press.
    ///
    /// The view reads @p card while build() runs. A card without a caption shows no box.
    void build(lv_obj_t* parent, const Card& card);

    /// Gets the objects of the last build, one for each widget of launch-card-view.yml.
    ///
    /// @note The objects stay valid while the parent of the last build stands.
    const Slide& built() const { return slide; }

private:
    /// Fills the game's name and its high score.
    void adjust(SlideWidget& w, uint16_t item) override;

    Slide slide;
    const Card* shown = nullptr;   // read while build() builds
};
