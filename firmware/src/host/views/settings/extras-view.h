// Draws Settings with a switch for each choice the host saves.
//
// Design: docs/firmware/host-screens.md.
#pragma once
#include "components/controls.h"
#include "components/slide.h"
#include "host/views/view.h"

/// Settings: a list of switches, one for each choice the host saves. The layout comes from
/// extras-view.yml.
class ExtrasView : public View {
public:
    /// What the player can press. ANIMATED, BOOT_FILM and REPLAYS come with 1 for on and 0 for
    /// off.
    enum Action : uint8_t { BACK, ANIMATED, BOOT_FILM, REPLAYS };
    /// The names on_press takes for the actions.
    static constexpr const char* ACTIONS[] = {"back", "animated", "boot_film", "replays"};
    /// The widgets the view needs in its layout file.
    static constexpr const char* WIDGETS[] = {"back", "animated", "boot_film", "replays"};

    /// What the switches show.
    struct State {
        bool animated = true;   // the background turns
        bool bootFilm = true;   // the boot film plays at the next start
        bool replays = true;    // every game from the next one on is recorded
    };

    void build(lv_obj_t* parent, const State& state, Pressed pressed, void* context);

    /// Gets the objects of the last build, one for each widget of extras-view.yml.
    ///
    /// @note The objects stay valid while the parent of the last build stands.
    const Slide& built() const { return slide; }

private:
    /// Sets each switch as the state holds it.
    void adjust(SlideWidget& w, uint16_t item) override;

    Slide slide;
    State shown;   // read while build() builds
};
