// Gives a game the scoop: the ball that comes to rest in it, the coil that kicks the ball back onto
// the playfield and the scoop lamp. The IR channel whose entry of ir.channels names the scoop sees
// the ball.
//
// Design: docs/firmware/components/scoop.md.
#pragma once
#include "components/lamps.h"
#include "drivers/ir-sensing.h"
#include "drivers/solenoid-driver.h"
#include "game/component.h"
#include "game/game-scoop.h"
#include "game/layer.h"

class Scoop : public Component, public GameScoop {
public:
    /// The scoop's coil, the solenoid driver's coil without a sense channel.
    static constexpr uint8_t COIL = 3;   // solenoid design: the fourth channel
    /// The scoop lamp's name in the machine config.
    static constexpr const char* LAMP = "scoop";

    Scoop(SolenoidDriver& solenoids, const IrSensing& ir, Lamps& lamps)
        : solenoids(solenoids), ir(ir), lamps(lamps) {}

    /// Turns the scoop channel's events into pinball events.
    ///
    /// BALL_DETECTED becomes BALL_IN_SCOOP. BALL_RELEASED becomes BALL_LEFT_SCOOP with the
    /// milliseconds the ball rested there.
    ///
    /// @return  False for an event of another part, which goes on to the next component. Without
    ///          an entry of ir.channels that names the scoop, every event goes on.
    /// @note    The host calls it in the main loop.
    bool translate(const DriverEvent& in, PinballEvents& out) override;

    /// Gets whether a ball rests in the scoop.
    ///
    /// @return  False without an entry of ir.channels that names the scoop.
    bool holding() const override;

    /// Gets how long the ball has rested in the scoop, 0 without one.
    uint32_t heldMs() const override;

    /// Pulls the scoop's coil once, whether a ball rests in the scoop or not.
    ///
    /// @return  False while the coil is on or cools down, which fires nothing.
    bool fire() override { return solenoids.fire(COIL); }

    /// Gets the scoop lamp on a layer.
    ///
    /// @return  A lamp that lights nothing where the machine config names no lamp LAMP.
    Lamp lamp(Layer layer) { return lamps.lamp(LAMP, layer); }

private:
    SolenoidDriver& solenoids;
    const IrSensing& ir;
    Lamps& lamps;
    PinballEvent event = {};
};
