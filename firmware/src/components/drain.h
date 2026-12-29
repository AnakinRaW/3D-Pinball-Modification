// Gives a game the drain: the balls that leave play through it, the ball store behind it and the
// ball separator that releases one ball at a time into the plunger lane. The store's two floor
// foils tell how many balls wait in it, and the IR channel past the separator tells that a released
// ball has gone. The component also holds the drain lamp.
//
// Design: docs/firmware/components/drain.md.
#pragma once
#include "components/lamps.h"
#include "drivers/contacts.h"
#include "drivers/ir-sensing.h"
#include "drivers/servo-driver.h"
#include "game/component.h"
#include "game/game-drain.h"
#include "game/layer.h"

class Drain : public Component, public GameDrain {
public:
    /// The contact driver's source of the back foil on E-1, under a second ball in the store.
    static constexpr uint8_t BACK_SOURCE = 0;   // contacts design: E-1's source
    /// The contact driver's source of the front foil on E-2, under the ball waiting at the front.
    static constexpr uint8_t FRONT_SOURCE = 1;   // contacts design: E-2's source
    /// The time past the servo's travel for a released ball to reach the exit's channel.
    static constexpr uint32_t ROLL_MS = 2000;   // drain.md: the ball's roll to exit
    /// The drain lamp's name in the machine config.
    static constexpr const char* LAMP = "drain";

    /// Creates a component that reads the store through @p contacts and the exit through @p ir,
    /// and moves the ball separator with @p servo.
    Drain(ServoDriver& servo, const ContactDriver& contacts, const IrSensing& ir, Lamps& lamps)
        : servo(servo), contacts(contacts), ir(ir), lamps(lamps) {}

    /// Turns the drain's driver events into pinball events.
    ///
    /// BALL_DRAINED becomes BALL_DRAINED. A closure of the front or the back foil becomes one
    /// BALL_STORED for each ball the store holds beyond those counted, with the balls it then
    /// holds. The exit channel's ball during a release becomes BALL_RELEASED with the balls left,
    /// and the separator returns to its start position. Every other event of the foils and the
    /// exit channel makes no pinball event.
    ///
    /// @return  False for an event of another part, which goes on to the next component.
    /// @note    The host calls it in the main loop.
    bool translate(const DriverEvent& in, PinballEvents& out) override;

    /// Counts the balls in the store in its first call, ends a release once the separator is
    /// back, and makes RELEASE_FAILED once the exit channel has reported no ball for the
    /// separator's travel plus ROLL_MS.
    ///
    /// The balls lying in the store at the first call raise no BALL_STORED. After RELEASE_FAILED
    /// the separator returns to its start position.
    bool update(uint32_t now, PinballEvents& out) override;

    /// Gets how many balls lie on the front and the back foil at this moment.
    uint8_t stored() const override;

    /// Gets whether a ball lies on the foil of a place in the store at this moment.
    bool ballAt(Place place) const override;

    /// Moves the separator to its end position, which lets the front ball into the plunger lane.
    ///
    /// @return  False while a release runs and while the store is empty, which moves nothing.
    bool release() override;

    /// Gets whether a release runs, the separator's return to its start position included.
    bool releasing() const override { return phase != Phase::IDLE; }

    /// Gets the drain lamp on a layer.
    ///
    /// @return  A lamp that lights nothing where the machine config names no lamp LAMP.
    Lamp lamp(Layer layer) { return lamps.lamp(LAMP, layer); }

private:
    /// Two balls that close their foils together, the store's whole room.
    static constexpr uint8_t MAX_EVENTS = 2;

    enum class Phase : uint8_t {
        IDLE,      // the separator rests in its start position
        OPENING,   // the separator moves to its end position, and the ball rolls to the exit
        CLOSING,   // the separator returns to its start position
    };

    /// Sends the separator back to its start position.
    void close(uint32_t now);

    ServoDriver& servo;
    const ContactDriver& contacts;
    const IrSensing& ir;
    Lamps& lamps;
    Phase phase = Phase::IDLE;
    uint32_t sinceUs = 0;    // nowUs() when the separator last set off
    uint8_t counted = 0;     // the balls counted into the store, less those released
    bool counting = false;   // the first update() has counted the store
    PinballEvent events[MAX_EVENTS] = {};
};
