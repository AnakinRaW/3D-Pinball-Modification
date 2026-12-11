// Draws the menu of the machine's settings with its four tiles and the rows to Game settings and
// Service. The menu opens from the gear of the game choice.
//
// Design: docs/firmware/host-screens.md.
#pragma once
#include "components/controls.h"
#include "components/slide.h"
#include "host/views/view.h"

/// The menu: tiles for Sound, Lights, Status and Machine settings, each with its current state, and
/// the rows that lead to Game settings and to Service below them. The layout comes from
/// settings-view.yml.
class SettingsView : public View {
public:
    /// What the player can press.
    enum Action : uint8_t { BACK, SOUND, LIGHTS, STATUS, SERVICE, MACHINE, GAMES };
    /// The names on_press takes for the actions.
    static constexpr const char* ACTIONS[] = {"back",    "sound",   "lights", "status",
                                              "service", "machine", "games"};
    /// The widgets the view needs in its layout file.
    static constexpr const char* WIDGETS[] = {
        "back",       "sound",       "lights",      "status",       "machine", "service",
        "sound_line", "lights_line", "status_line", "machine_line", "games"};

    /// What the tiles show, each in one line.
    struct State {
        const char* sound = "";     // the volumes, each after its icon
        const char* lights = "";    // the brightnesses, each after its icon
        const char* status = "";    // the count of faults and warnings
        bool fault = false;         // a device is failed, so the Status tile glows red
        const char* machine = "";   // what the machine settings hold, such as the background
        const char* games = "";     // the games Game settings lists, such as "3 games"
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
