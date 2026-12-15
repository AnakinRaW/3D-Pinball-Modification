// A counter of a game file's rules, which counts events toward a target, such as five hits on a
// bumper to light the scoop. It raises an event at each count and one at its target. There it
// starts over at 0 and, unless it repeats, counts nothing until its mode starts it again.
//
// Design: docs/firmware/game-files.md, Counters.
#pragma once
#include "game/rules/engine/rule.h"

class Counter : public Rule {
public:
    /// The most events a counter counts.
    static constexpr uint8_t EVENTS_MAX = 16;   // a decision: every switch kind of the playfield

    /// The events the counter raises.
    struct Events {
        // counter.<name>.counted, carrying the count and, as its source, the place of the event
        // that counted among the counter's events, counted from 1, or 0 for advance().
        EventId counted = NO_EVENT;
        EventId done = NO_EVENT;   // counter.<name>.done, once the count reaches the target
    };

    /// Creates a counter at 0 for every player.
    ///
    /// @param counts  The events that count, up to EVENTS_MAX. The counter copies them.
    /// @param target  The count that completes it, at least 1.
    /// @param repeat  Counts on from 0 after its target, rather than stopping there.
    Counter(RuleContext& context, const EventMatch* counts, uint8_t count, int32_t target,
            bool repeat, Events events);

    void event(const RuleEvent& e) override;
    void hears(EventMask& into) const override;

    /// Counts once, as an event that counts does, such as a letter a game spots.
    ///
    /// A counter that has stopped counts nothing. counted carries the source 0.
    void advance();

    /// Sets the count that completes the counter, as an expression of the game gives it.
    ///
    /// @param target  Below 1 counts as 1. A count already at it completes at the next event.
    void setTarget(int32_t target);

    /// Gets the count that completes the counter.
    int32_t goal() const { return target; }

    /// Gets the count of the player up.
    int32_t value() const { return states[player()].count; }

    /// Gets whether the counter of the player up counts.
    bool counting() const { return !states[player()].stopped; }

protected:
    void resetPlayer(uint8_t p) override;

private:
    /// Counts once and raises counted with @p source, the place of the event that counted.
    void count(uint8_t source);

    struct State {
        int32_t count = 0;
        bool stopped = false;
    };

    EventMatch counts[EVENTS_MAX];
    const uint8_t countCount;
    int32_t target;
    const bool repeat;
    const Events events;
    State states[PLAYERS];
};
