// Tells the game which hit target a ball hit, and watches the targets for a contact that stays
// closed. A hit target is a contact on a pin of the port expander, which the machine config lists
// with the event a hit raises: BELL_HIT or TARGET_HIT with the target's number. The stock machine
// has the stand-up targets on E-4 and E-5 and the bells on E-6 and E-7.
//
// A bell's closure is a hit only after its contact was open for BELL_OPEN_US. A ball that lies at a
// bell and trembles, or touches it twice in a moment, therefore scores once.
//
// The device monitor reports a target failed once its contact has stayed closed for longer than
// HOLD_MS, as a ball stuck at a bell or a stand-up target that does not spring back leaves it. A
// target whose contact opens again works again.
//
// Design: docs/firmware/components/hit-targets.md.
#pragma once
#include <Arduino.h>
#include "drivers/contacts.h"
#include "drivers/driver-base.h"
#include "game/component.h"
#include "game/pinball-event.h"

class HitTargets : public Component, public FaultSource {
public:
    /// The most targets, one for each pin the foils and the switches leave free.
    static constexpr uint8_t TARGETS = 11;
    /// A target whose contact has stayed closed for this long has failed.
    static constexpr uint32_t HOLD_MS = 3000;   // contacts model: t_hold_target
    /// A bell's contact open for less than this before it closes gives no hit.
    static constexpr uint32_t BELL_OPEN_US = 100000;   // contacts model: t_open_bell

    /// One target: its contact's pin and the event a hit raises.
    struct Target {
        uint8_t source;   // the contact driver's source of its pin, 0 for E-1
        EventType type;   // BELL_HIT or TARGET_HIT
        uint8_t number;   // the event's source, from 1
    };

    /// The targets, part n the target n. The default holds the stock machine's four.
    struct Settings {
        Target targets[TARGETS] = {{3, EventType::TARGET_HIT, 1},
                                   {4, EventType::TARGET_HIT, 2},
                                   {5, EventType::BELL_HIT, 1},
                                   {6, EventType::BELL_HIT, 2}};
        uint8_t count = 4;
    };

    /// Creates a component that watches the stock targets' contacts through @p contacts.
    ///
    /// @param contacts  The contact driver whose pins the targets close.
    explicit HitTargets(const ContactDriver& contacts) : contacts(contacts) {
        configure(Settings{});
    }

    /// Takes the targets of @p settings in place of the ones it watched.
    ///
    /// A target is left out when its pin lies outside the contact driver's targetPins() or belongs
    /// to an earlier target, when its type is neither BELL_HIT nor TARGET_HIT, and when its number
    /// is 0. Every closure noted so far is forgotten.
    ///
    /// @return  How many targets it took.
    /// @note    The main task calls it after the contact driver's configure(), before the first
    /// event and before the device monitor
    ///          watches the component.
    uint8_t configure(const Settings& settings);

    /// Gets how many targets the component watches.
    uint8_t count() const { return targetCount; }

    /// Gets target @p part, which the device monitor names by its part.
    ///
    /// @param part  0 to count() - 1. Any other gives the first.
    const Target& target(uint8_t part) const { return targets[part < targetCount ? part : 0]; }

    /// Gets whether a hit can raise the event @p type with @p number, since a target raises it
    /// whose contact an MCP23008 reads.
    ///
    /// @return  False before the contact driver's begin().
    bool fitted(EventType type, uint8_t number) const;

    /// Turns a CONTACT_CLOSED from a target's pin into the target's event with the closure's time,
    /// and notes the moment as the moment the target closed.
    ///
    /// A bell's closure gives no event when the contact was open for less than BELL_OPEN_US before
    /// it. A closure whose open time is unknown gives its event.
    ///
    /// @param in   The driver event. One of another type or another pin is left as it is.
    /// @param out  Points at the target's event, or at no event.
    /// @return     True for a closure of a target, false for any other event.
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
    /// Part n is target n of the settings, and the code is 0. A target whose closure the main loop
    /// has not noted yet counts as working. While the contact driver reports the contacts failed,
    /// every target counts as working, since the port expander's levels are out of date then.
    ///
    /// @note  Any task or interrupt may call it.
    Fault failed() const override;

private:
    /// Gets the part whose pin has the contact driver's source @p source, count() for none.
    uint8_t partOf(uint8_t source) const;

    const ContactDriver& contacts;
    Target targets[TARGETS] = {};
    uint8_t targetCount = 0;
    /// Bit n is set while closedUs[n] holds the moment part n's contact closed.
    volatile uint16_t noted = 0;
    volatile uint32_t closedUs[TARGETS] = {};
    PinballEvent hit = {};   // the event that translate() points at
};
