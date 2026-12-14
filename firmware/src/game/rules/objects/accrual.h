// An accrual of a game file's rules, which collects several events in any order, such as each of
// the three top lanes once. It raises an event at each new one and one once it holds them all.
// There it starts over and, unless it repeats, collects nothing until its mode starts it again.
//
// Design: docs/firmware/game-files.md, Counters.
#pragma once
#include "game/rules/engine/rule.h"

class Accrual : public Rule {
public:
    /// The most events an accrual collects.
    static constexpr uint8_t STEPS_MAX = 16;   // a decision: the bits of a 16-bit word

    /// The events the accrual raises.
    struct Events {
        EventId advanced = NO_EVENT;   // accrual.<name>.advanced, carrying the events collected
        EventId done = NO_EVENT;       // accrual.<name>.done, once it holds every event
    };

    /// Creates an empty accrual for every player.
    ///
    /// @param steps   The events it collects, up to STEPS_MAX. The accrual copies them.
    /// @param repeat  Collects again after it held every event, rather than stopping there.
    Accrual(RuleContext& context, const EventMatch* steps, uint8_t count, bool repeat,
            Events events);

    void event(const RuleEvent& e) override;
    void hears(EventMask& into) const override;

    /// Collects a step's event as though it came, such as a lane a game spots.
    ///
    /// @param step  The step, counted from 0. A step past the last collects the first step not
    ///              yet collected. A step already collected and an accrual that has stopped
    ///              change nothing.
    void collect(uint8_t step);

    /// Gets how many of its events the player up has collected.
    uint8_t collected() const;

    /// Gets whether the player up has collected a step's event.
    bool holds(uint8_t step) const;

    /// Gets whether the accrual of the player up collects.
    bool collecting() const { return !states[player()].stopped; }

protected:
    void resetPlayer(uint8_t p) override;

private:
    struct State {
        uint16_t seen = 0;   // a bit for each step collected
        bool stopped = false;
    };

    /// Collects the steps of @p added, a bit for each, that the player up lacks.
    void add(uint16_t added);

    EventMatch steps[STEPS_MAX];
    const uint8_t stepCount;
    const bool repeat;
    const Events events;
    State states[PLAYERS];
};
