// HostLights runs the machine's lights while no game runs: the boot film's show, the host's show
// between games, a run of light along each turn of the game choice and a golden flicker once a
// game is chosen. The shows are .lights files the firmware carries.
//
// Design: docs/firmware/game-abstraction.md, Host.
#pragma once
#include "components/lamps.h"
#include "components/show-player.h"
#include "game/layer.h"
#include <stdint.h>

class HostLights {
public:
    /// The host's show between games. No game runs while it plays, so no mode holds its key.
    static constexpr Layer SHOW_LAYER = {2, 0};
    /// A turn of the game choice and a chosen game, over the host's show.
    static constexpr Layer ACCENT_LAYER = {3, 1};
    /// The boot film's show, resources/lights/boot.lights.
    static constexpr const char* BOOT_SHOW = "boot";
    /// The host's show between games, resources/lights/host.lights.
    static constexpr const char* HOST_SHOW = "host";

    /// How long a turn's run lasts, a decision: about as long as the choice takes to turn and
    /// settle.
    static constexpr uint16_t TURN_MS = 400;
    /// How fast a turn's run moves, a decision: it crosses about half a meter of strip in TURN_MS.
    static constexpr uint16_t TURN_MM_PER_S = 1200;
    /// The golden flicker's on and off times, a decision.
    static constexpr uint16_t FLICKER_ON_MS = 50;
    static constexpr uint16_t FLICKER_OFF_MS = 70;
    /// The color of a turn's run and of the flicker.
    static constexpr Color GOLD = {255, 176, 0, false};
    /// The flicker's darker phase.
    static constexpr Color DARK_GOLD = {64, 32, 0, false};

    /// Creates the lights of the host on @p lamps. No show plays yet.
    explicit HostLights(Lamps& lamps) : lamps(lamps), player(lamps) {}

    HostLights(const HostLights&) = delete;
    HostLights& operator=(const HostLights&) = delete;

    /// Plays the boot film's show from its start on @p layer, in place of every show before.
    ///
    /// @param layer  The boot film's layer.
    /// @param nowMs  The film's time at the start, on which update() runs the show.
    /// @return       False where the show does not read, so the lights stay as they are.
    bool boot(Layer layer, uint32_t nowMs);

    /// Plays the host's show between games from its start on SHOW_LAYER, unless it plays already.
    ///
    /// @param nowMs  A millis() value.
    /// @return       False where the show does not read, so the lights stay as they are. A show
    ///               that did not read is not tried again.
    bool idle(uint32_t nowMs);

    /// Runs a light in gold along the left perimeter for TURN_MS, over the host's show.
    ///
    /// @param forward  True where the choice turned to the next game, so the light runs up. False
    ///                 runs it down.
    void turn(bool forward);

    /// Flickers the left perimeter in gold over the host's show until stop().
    void flicker();

    /// Stops the show that plays and takes away the turn's run and the flicker.
    void stop();

    /// Starts every step of the show due at @p nowMs and ends every effect whose time is over.
    ///
    /// @param nowMs  The film's time while the boot film's show plays, a millis() value otherwise.
    /// @note         The main loop calls it once per pass.
    void update(uint32_t nowMs) { player.update(nowMs); }

    /// Gets the name of the show that plays, the empty text while none plays.
    const char* playing() const;

private:
    /// Reads the embedded show named @p name and starts it on @p layer.
    bool play(const char* name, Layer layer, uint32_t nowMs);

    Lamps& lamps;
    ShowPlayer player;
    bool idleRefused = false;   // the host's show did not read
};
