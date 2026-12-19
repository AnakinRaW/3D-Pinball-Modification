// Tells the game when a ball shot turns the sea lion, by how much and in which direction, and
// counts the sea lion's full turns. The component reads the rest positions the magnetic rotary
// sensor driver reports, so the machine's vibration, the rod's play and a nudge short of the set
// angle count for nothing.
//
// Design: docs/firmware/components/rotating-sea-lion.md.
#pragma once
#include "game/component.h"

class RotatingSeaLion : public Component {
public:
    /// The angle a shot needs until setShot() sets one. Rocking within the rod's play moves the
    /// reading far, but leaves the rod resting near where it rested before.
    static constexpr uint16_t SHOT_DEG = 30;   // magnetic-rotary model: a_shot

    /// Sets the rest position the first shot is measured from.
    ///
    /// @param position  The driver's position() at the start, in the driver's steps.
    /// @note            The host calls it after the driver's begin() and before the first event.
    void begin(int32_t position);

    /// Takes the sensor's events and turns each ROTOR_STOPPED whose movement reached the set angle
    /// into SEA_LION_SHOT.
    ///
    /// The shot's angle is the difference between this rest position and the one the last shot
    /// ended at, or the start, rounded to whole degrees. A rest short of the set angle from there
    /// makes no event, adds nothing to the turns and keeps that reference, so movements in pieces
    /// add up. ROTOR_MOVED makes no event either.
    ///
    /// @return  True for ROTOR_MOVED and ROTOR_STOPPED, false for any other event.
    bool translate(const DriverEvent& in, PinballEvents& out) override;

    /// Sets the angle a movement has to turn the sea lion to count as a shot.
    ///
    /// @param degrees  The least angle either way. 0 counts every movement of a whole degree.
    void setShot(uint16_t degrees) { shotDeg = degrees; }

    /// Gets whether the last shot completed a full turn.
    ///
    /// A shot completes a turn when it carries the angle of all shots since reset() past a further
    /// whole turn away from where the sea lion stood at reset(). The turn runs in the shot's
    /// direction.
    ///
    /// @return  False before the first shot and after reset().
    bool completedTurn() const { return completed; }

    /// Gets the full turns of all shots since reset(), positive clockwise seen from above.
    ///
    /// The shots add up with their signs, so a shot back takes away from the turns.
    int32_t turns() const;

    /// Clears the turns, the progress toward the next turn and a movement in progress.
    ///
    /// A movement in progress counts for nothing when it comes to rest, and its rest position
    /// starts the next one.
    void reset();

private:
    uint16_t shotDeg = SHOT_DEG;
    uint32_t rest = 0;           // the rest the last shot ended at, the next shot's reference
    int32_t turnedSteps = 0;     // the angle of all shots since reset(), in the driver's steps
    bool moving = false;         // a ROTOR_MOVED has come since the last rest
    bool dropMovement = false;   // reset() came during the movement in progress
    bool completed = false;
    PinballEvent shot = {};   // the SEA_LION_SHOT that translate() points at
};
