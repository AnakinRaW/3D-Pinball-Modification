// Draws the page that asks the player to shake the machine.
//
// Design: docs/firmware/host-screens.md.
#pragma once
#include "components/slide.h"
#include "host/views/view.h"

/// The page over a running game while a ball waits for a shake: the trembling word SHAKE! above a
/// ball that rolls to and fro. The layout and its moves come from shake-view.yml.
class ShakeView : public View {
public:
    /// The widgets the view needs in its layout file.
    static constexpr const char* WIDGETS[] = {"word"};

    /// Builds the page into @p parent. It has nothing to press and takes every touch, so none
    /// reaches the game beneath.
    void build(lv_obj_t* parent);

    /// Gets the objects of the last build, one for each widget of shake-view.yml.
    ///
    /// @note The objects stay valid while the parent of the last build stands.
    const Slide& built() const { return slide; }

private:
    Slide slide;
};
