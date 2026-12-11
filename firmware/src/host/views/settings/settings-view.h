// Draws Settings with its four tiles and the way to Service. Settings opens from the gear and from
// the menu.
//
// Design: docs/firmware/host-screens.md.
#pragma once
#include "components/controls.h"
#include "components/slide.h"
#include "host/views/view.h"

/// Settings: tiles for Sound, Lights, Status and Effects, each with its current state, and the row
/// that leads to Service below them. The layout comes from settings-view.yml.
class SettingsView : public View {
public:
    /// What the player can press.
    enum Action : uint8_t { BACK, SOUND, LIGHTS, STATUS, SERVICE, EFFECTS, GAME };
    /// The names on_press takes for the actions.
    static constexpr const char* ACTIONS[] = {"back",    "sound",   "lights", "status",
                                              "service", "effects", "game"};
    /// The widgets the view needs in its layout file.
    static constexpr const char* WIDGETS[] = {
        "back",       "sound",       "lights",      "status",       "effects", "service",
        "sound_line", "lights_line", "status_line", "effects_line", "game"};
    /// The width of the row that leads to Service where the game's row stands beside it.
    static constexpr int32_t HALF_ROW_PX = 148;   // a decision: two rows across the screen

    /// What the tiles show, each in one line.
    struct State {
        const char* sound = "";       // the volumes, each after its icon
        const char* lights = "";      // the brightnesses, each after its icon
        const char* status = "";      // the count of faults and warnings
        bool fault = false;           // a device is failed, so the Status tile glows red
        const char* effects = "";     // what the effects hold
        const char* game = nullptr;   // the shown game's name, nullptr where it has no settings
    };

    void build(lv_obj_t* parent, const State& state, Pressed pressed, void* context);

    /// Gets the objects of the last build, one for each widget of settings-view.yml.
    ///
    /// @note The objects stay valid while the parent of the last build stands.
    const Slide& built() const { return slide; }

private:
    /// Fills each tile's line, and the Status tile with the fault.
    void adjust(SlideWidget& w, uint16_t item) override;

    Slide slide;
    const State* shown = nullptr;   // read while build() builds
};
