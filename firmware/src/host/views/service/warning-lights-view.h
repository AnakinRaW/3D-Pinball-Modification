// Draws the warning lights with a tile for each device, the balls in the drain's store and the
// count of the warnings the logger holds.
//
// Design: docs/firmware/host-screens.md.
#pragma once
#include "components/controls.h"
#include "components/slide.h"
#include "host/views/view.h"

/// The warning lights: a tile per device, three across, each with its bulb, a tile with a bulb for
/// each place in the drain's store, and the count of the warnings in amber at the header's right
/// end. The layout comes from warning-lights-view.yml.
class WarningLightsView : public View {
public:
    static constexpr uint8_t TILES_MAX = 11;   // twelve tiles fill the page, one is the store's

    /// What the player can press. TILE comes with the tile's index.
    enum Action : uint8_t { BACK, TILE, WARNINGS };
    /// The names on_press takes for the actions.
    static constexpr const char* ACTIONS[] = {"back", "tile", "warnings"};
    /// The widgets the view needs in its layout file.
    static constexpr const char* WIDGETS[] = {"back",   "warnings",   "tile",     "bulb",
                                              "device", "front_ball", "back_ball"};

    /// A tile: a device and what its bulb shows.
    struct Tile {
        const char* name = "";
        controls::Light light = controls::Light::WORKS;   // WORKS, UNCONFIRMED, FAILED or UNLIT
    };

    /// @param count     The tiles, up to TILES_MAX.
    /// @param warnings  The warnings since the start. 0 leaves the header without their button.
    void build(lv_obj_t* parent, const Tile* tiles, uint8_t count, uint8_t warnings,
               Pressed pressed, void* context);

    /// Lights the bulb of each place in the drain's store where a ball lies. Both are unlit after
    /// build().
    void showStore(bool front, bool back);

    /// Gets the objects of the last build, one for each widget of warning-lights-view.yml, those
    /// of a tile from the last tile.
    ///
    /// @note The objects stay valid while the parent of the last build stands.
    const Slide& built() const { return slide; }

private:
    static constexpr size_t COUNT_CHARS = 4;   // a count of warnings up to 255 and its end

    /// Counts the tiles of the list tiles.
    uint16_t items(const char* list) override;

    /// Fills the header's count of warnings and the layout's tile for each device.
    void adjust(SlideWidget& w, uint16_t item) override;

    Slide slide;
    const Tile* tiles = nullptr;   // read while build() builds
    uint8_t count = 0;
    uint8_t warningTotal = 0;
    bool frontLit = false;   // the store's bulbs as they show
    bool backLit = false;
    char warningCount[COUNT_CHARS] = {};
};
