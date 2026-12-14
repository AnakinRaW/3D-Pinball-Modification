// A sequence of a game file's rules, which follows events in a run, each within a set time of the
// one before. In order, it waits for its events one after the other, such as the left orbit, then
// the ramp, then the scoop. It raises an event once the last has come. In any order, every one of
// its events extends the run, which is how a combo counts lit shots. A run whose time runs out
// raises an event and starts over. A sequence without an event for its end goes round its events
// in order and never completes, which is how a combo counts shots in their order.
//
// Design: docs/firmware/game-files.md, Combos.
#pragma once
#include "game/rules/engine/rule.h"

class Sequence : public Rule {
public:
    /// The most events of a sequence.
    static constexpr uint8_t STEPS_MAX = 8;   // a decision: a run across every shot of the machine
    /// The longest time between two events of a run, as a timer's longest time.
    static constexpr uint32_t WINDOW_MAX_MS = 30UL * 60 * 1000;

    /// The events the sequence raises.
    struct Events {
        EventId advanced = NO_EVENT;   // sequence.<name>.advanced, carrying the run's length
        EventId done = NO_EVENT;       // sequence.<name>.done, once an ordered run is complete
        // advanced and done take as their source the step the event matched, counted from 1.
        EventId broken = NO_EVENT;   // sequence.<name>.broken, carrying the run's length
    };

    /// Creates a sequence without a run for every player.
    ///
    /// @param steps     Its events, up to STEPS_MAX. The sequence copies them.
    /// @param ordered   True waits for the events in their order and completes after the last,
    ///                  or goes round them where @p events has no done. False takes any of them
    ///                  at any time and never completes.
    /// @param windowMs  The time the next event of a run has, up to WINDOW_MAX_MS. 0 gives a run
    ///                  that never breaks.
    /// @param repeat    Follows a new run after a complete one, rather than stopping there.
    Sequence(RuleContext& context, const EventMatch* steps, uint8_t count, bool ordered,
             uint32_t windowMs, bool repeat, Events events);

    void event(const RuleEvent& e) override;

    /// Gets the length of the run of the player up.
    uint16_t length() const { return states[player()].run; }

    /// Gets whether the sequence of the player up follows its events.
    bool following() const { return !states[player()].stopped; }

    void fired(uint8_t tag, uint32_t time) override;
    void leave() override;
    void enter() override;

protected:
    void resetPlayer(uint8_t p) override;

private:
    struct State {
        uint16_t run = 0;
        bool stopped = false;
        uint32_t leftUs = 0;   // the run's time left while the player is not up
    };

    EventMatch steps[STEPS_MAX];
    const uint8_t stepCount;
    const bool ordered;
    const uint32_t windowUs;
    const bool repeat;
    const Events events;
    State states[PLAYERS];
    uint32_t endUs = 0;   // when the run of the player up breaks
};
