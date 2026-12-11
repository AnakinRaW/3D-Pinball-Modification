// Tells the game which top bumper a ball fired, and holds the four lamps of the bumper section. The
// component turns each hit of a sensed solenoid that the solenoid driver reports into BUMPER_HIT.
//
// Design: docs/firmware/components/bumpers.md.
#pragma once
#include "components/lamps.h"
#include "game/component.h"
#include "game/layer.h"

class Bumpers : public Component {
public:
    /// The top bumpers, numbered 1 to 3 as the playfield drawing numbers them.
    static constexpr uint8_t BUMPERS = 3;

    /// The lamps of the bumper section, numbered 1 to 4 in the order of their group.
    static constexpr uint8_t LAMPS = 4;

    /// The group of the machine config that lists the bumper section's lamps.
    static constexpr const char* LAMP_GROUP = "bumper_section";

    explicit Bumpers(Lamps& lamps) : lamps(lamps) {}

    /// Takes the solenoid driver's hits and turns each into BUMPER_HIT with the hit's time.
    ///
    /// The event's source is the bumper, 1 to 3. The sensed solenoids 0 to 2 are the bumpers 1 to
    /// 3, and a hit of any other solenoid makes no event.
    ///
    /// @return  True for SOLENOID_HIT, false for any other event.
    bool translate(const DriverEvent& in, PinballEvents& out) override;

    /// Gets the number of hits of a bumper since reset().
    ///
    /// @param bumper  1 to 3. Any other has no hits.
    uint32_t hits(uint8_t bumper) const;

    /// Clears the hits of every bumper.
    void reset();

    /// Gets one lamp of the bumper section on a layer.
    ///
    /// @param lamp  1 to 4. Any other gives a lamp that lights nothing.
    Lamp lamp(uint8_t lamp, Layer layer);

    /// Gets the four lamps of the bumper section on a layer, which an effect covers as a whole.
    LampRange section(Layer layer);

private:
    Lamps& lamps;
    uint32_t hitCount[BUMPERS] = {};
    PinballEvent hit = {};   // the BUMPER_HIT that translate() points at
};
