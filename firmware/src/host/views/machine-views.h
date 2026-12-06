// Draws what the machine reports: the warning lights with a tile per device, and the list of the
// warnings the logger holds.
//
// Design: docs/firmware/host-screens.md, Status and service.
#pragma once
#include "components/controls.h"
#include "components/slide.h"
#include "view.h"

/// The warning lights: a tile per device, three across, each with its bulb, and the count of the
/// warnings in amber at the header's right end. The layout comes from warning-lights-view.yml.
class WarningLightsView : public View {
public:
    static constexpr uint8_t TILES_MAX = 12;   // host-screens.md: twelve tiles

    /// What the player can press. TILE comes with the tile's index.
    enum Action : uint8_t { BACK, TILE, WARNINGS };
    /// The names on_press takes for the actions.
    static constexpr const char* ACTIONS[] = {"back", "tile", "warnings"};
    /// The widgets the view needs in its layout file.
    static constexpr const char* WIDGETS[] = {"back", "warnings", "tile", "bulb", "device"};

    /// A tile: a device and what its bulb shows.
    struct Tile {
        const char* name = "";
        controls::Light light = controls::Light::WORKS;   // WORKS, UNCONFIRMED or FAILED
    };

    /// @param count     The tiles, up to TILES_MAX.
    /// @param warnings  The warnings since the start. 0 leaves the header without their button.
    void build(lv_obj_t* parent, const Tile* tiles, uint8_t count, uint8_t warnings,
               Pressed pressed, void* context);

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
    char warningCount[COUNT_CHARS] = {};
};

/// The warnings since start, equal lines counted, in a list that scrolls. The layout comes from
/// warnings-view.yml.
class WarningsView : public View {
public:
    /// What the player can press.
    enum Action : uint8_t { BACK };
    /// The names on_press takes for the actions.
    static constexpr const char* ACTIONS[] = {"back"};
    /// The widgets the view needs in its layout file.
    static constexpr const char* WIDGETS[] = {"back", "count", "source", "times", "text"};

    /// A warning: where it came from, what it says and how often it came.
    struct Warning {
        const char* source = "";   // such as "Config"
        const char* text = "";
        uint16_t count = 1;
    };

    void build(lv_obj_t* parent, const Warning* warnings, uint8_t count, Pressed pressed,
               void* context);

    /// Gets the objects of the last build, one for each widget of warnings-view.yml, those of an
    /// entry from the last entry.
    ///
    /// @note The objects stay valid while the parent of the last build stands.
    const Slide& built() const { return slide; }

private:
    static constexpr size_t TIMES_CHARS = 12;   // "×65535" and its end
    static constexpr size_t COUNT_CHARS = 4;    // a count of warnings up to 255 and its end

    /// Counts the entries of the list warnings.
    uint16_t items(const char* list) override;

    /// Fills the header's count and the layout's entry for each warning.
    void adjust(SlideWidget& w, uint16_t item) override;

    Slide slide;
    const Warning* warnings = nullptr;   // read while build() builds
    uint8_t count = 0;
    char total[COUNT_CHARS] = {};
    char times[TIMES_CHARS] = {};
};
