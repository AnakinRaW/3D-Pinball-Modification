// Reports a hit target whose contact stays closed, such as a bell a ball is stuck at or a stand-up
// target that does not spring back. The contact driver publishes a closure once, so every later
// hit on such a target is lost. The component watches the stand-up targets on E-4 and E-5 and the
// bells on E-6 and E-7, and the device monitor reports a target failed once its contact has stayed
// closed for longer than HOLD_MS. A target whose contact opens again works again.
//
// Design: docs/firmware/components/hit-targets.md.
#pragma once
#include <Arduino.h>
#include "drivers/contacts.h"
#include "drivers/driver-base.h"
#include "game/component.h"

class HitTargets : public Component, public FaultSource {
public:
    /// The targets, part 0 to 3: the stand-up targets on E-4 and E-5, then the bells on E-6 and
    /// E-7.
    static constexpr uint8_t TARGETS = 4;
    /// The contact driver's source of part 0. Part n has the source FIRST_SOURCE + n.
    static constexpr uint8_t FIRST_SOURCE = 3;   // contacts design: E-4's source
    /// A target whose contact has stayed closed for this long has failed.
    static constexpr uint32_t HOLD_MS = 3000;   // contacts model: t_hold_target

    /// Creates a component that watches the targets' contacts through @p contacts.
    ///
    /// @param contacts  The contact driver whose pins E-4 to E-7 the targets close.
    explicit HitTargets(const ContactDriver& contacts) : contacts(contacts) {}

    /// Notes the moment of a CONTACT_CLOSED from a target's pin as the moment the target closed.
    ///
    /// @param in   The driver event. One of another type or another pin is left as it is.
    /// @param out  Points at no event.
    /// @return     False for every event, so a closure goes on to the next component.
    /// @note       The host calls it in the main loop.
    bool translate(const DriverEvent& in, PinballEvents& out) override;

    /// Forgets the closure of every target whose contact is open, and notes @p now as the closure
    /// of a closed target that has none, such as one closed at the start.
    ///
    /// @param now  The time of this pass, as nowUs() gives it.
    /// @param out  Points at no event.
    /// @return     False, since it makes no pinball event.
    /// @note       The host calls it once per pass of the main loop.
    bool update(uint32_t now, PinballEvents& out) override;

    /// Gets as failed every target whose contact is closed and closed at least HOLD_MS ago.
    ///
    /// Part n is the target with the source FIRST_SOURCE + n, and the code is 0. A target whose
    /// closure the main loop has not noted yet counts as working. While the contact driver reports
    /// the contacts failed, every target counts as working, since the port expander's levels are
    /// out of date then.
    ///
    /// @note  Any task or interrupt may call it.
    Fault failed() const override;

private:
    const ContactDriver& contacts;
    /// Bit n is set while closedUs[n] holds the moment part n's contact closed.
    volatile uint8_t noted = 0;
    volatile uint32_t closedUs[TARGETS] = {};
};
