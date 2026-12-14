// A hurry-up of a game file's rules: a value that falls evenly over a time until a shot collects
// it, such as a jackpot that starts at 50 000 and falls to 10 000 over 20 s. It writes the value
// into a variable in steps, so the value at any event follows from the events' times alone.
//
// Design: docs/firmware/game-files.md, Modes.
#pragma once
#include "game/rules/engine/rule.h"

class HurryUp : public Rule {
public:
    /// The interval of the value's steps.
    static constexpr uint32_t STEP_MS = 100;   // a decision: ten changes a second read as smooth
    /// The longest time a hurry-up falls over, as a timer's longest time.
    static constexpr uint32_t SPAN_MAX_MS = 30UL * 60 * 1000;

    /// Creates a hurry-up that rests until start().
    ///
    /// @param slot    The slot of the variable it writes, a number.
    /// @param from    The value it starts at.
    /// @param to      The value it ends at, above or below @p from.
    /// @param overMs  The time it falls over, up to SPAN_MAX_MS. A time below STEP_MS falls in one
    ///                step.
    /// @param done    hurry.<name>.done, raised once the value has reached @p to.
    HurryUp(RuleContext& context, uint16_t slot, int64_t from, int64_t to, uint32_t overMs,
            EventId done);

    /// Sets the variable to its start value and lets it fall from there, also where it falls.
    void start();

    /// Starts as start() does, from @p value in place of the start value given at its creation.
    void start(int64_t value);

    /// Starts as start() does, with the values and the time of this start in place of those given
    /// at its creation.
    ///
    /// @param spanMs  The time it falls over, as the constructor takes it.
    void start(int64_t value, int64_t end, uint32_t spanMs);

    /// Holds the value where it stands, such as once a shot collected it.
    void stop();

    /// Gets whether the value falls.
    bool running() const;

    void fired(uint8_t tag, uint32_t time) override;
    void leave() override;
    void enter() override;

protected:
    void resetPlayer(uint8_t p) override;

private:
    struct State {
        bool active = false;
        int64_t from = 0;        // the value this start began at
        int64_t to = 0;          // the value this start ends at
        uint16_t steps = 1;      // the steps of this start
        uint16_t step = 0;       // the steps taken
        uint32_t nextInUs = 0;   // the time to the next step while the player is not up
    };

    /// Gets the steps of a fall over @p spanMs.
    static uint16_t stepsOver(uint32_t spanMs);

    const uint16_t slot;
    const int64_t from;
    const int64_t to;
    const uint32_t overMs;
    const EventId done;
    State states[PLAYERS];
    uint32_t nextUs = 0;   // the time of the next step of the player up
};
