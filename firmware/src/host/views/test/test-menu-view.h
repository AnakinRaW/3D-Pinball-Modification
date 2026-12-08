// Draws the operator test's menu: a tile for each device of the warning lights, which leads to the
// device's station.
//
// Design: docs/firmware/operator-test.md.
#pragma once
#include "host/views/test/test-view.h"

/// The test's menu, a tile for each device, three across. A tile's bulb shows the device's state
/// and flashes while the device reports. A device without a station keeps its tile dim. The layout
/// comes from test-menu-view.yml.
class TestMenuView : public TestView {
public:
    static constexpr uint8_t TILES_MAX = 12;   // as many as the warning lights hold

    /// What the player can press. STATION comes with the tile's index.
    enum Action : uint8_t { BACK, STATION };
    static constexpr const char* ACTIONS[] = {"back", "station"};
    static constexpr const char* WIDGETS[] = {"back", "station", "bulb", "device"};
    /// The bulb of each tile, a controls::Light
    static constexpr Value VALUES[] = {
        {"bulb.0", Kind::NUMBER}, {"bulb.1", Kind::NUMBER},  {"bulb.2", Kind::NUMBER},
        {"bulb.3", Kind::NUMBER}, {"bulb.4", Kind::NUMBER},  {"bulb.5", Kind::NUMBER},
        {"bulb.6", Kind::NUMBER}, {"bulb.7", Kind::NUMBER},  {"bulb.8", Kind::NUMBER},
        {"bulb.9", Kind::NUMBER}, {"bulb.10", Kind::NUMBER}, {"bulb.11", Kind::NUMBER},
    };

    TestMenuView() : TestView("test-menu-view", VALUES, ACTIONS) {}

    /// Names the tiles of the next build.
    ///
    /// @param names    The devices' names, one for each tile. They stay valid while the view lives.
    /// @param count    The tiles, up to TILES_MAX.
    /// @param stations Each tile with a station, bit 0 for tile 0.
    void tiles(const char* const* names, uint8_t count, uint16_t stations);

private:
    uint16_t items(const char* list) override;
    void adjust(SlideWidget& w, uint16_t item) override;

    const char* const* names = nullptr;
    uint8_t tileCount = 0;
    uint16_t withStation = 0;
};
