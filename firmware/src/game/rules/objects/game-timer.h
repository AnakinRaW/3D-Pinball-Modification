// A timer of a game file's rules, such as a ball save or a mode's time limit. It counts down from
// its time and raises an event when it runs out. A timer with a tick raises an event at a set
// interval while it runs. Actions start, stop, pause, resume and restart it and give it more
// time. A rule reads the time it has left.
//
// Design: docs/firmware/game-files.md, Timers.
#pragma once
#include "game/rules/engine/rule.h"

class GameTimer : public Rule {
public:
    /// The longest time a timer holds, 30 minutes. A time of the clock compares right with
    /// another within 35 minutes.
    static constexpr uint32_t SPAN_MAX_MS = 30UL * 60 * 1000;
    /// The shortest tick, so a timer's ticks cannot crowd out every other event.
    static constexpr uint32_t TICK_MIN_MS = 10;   // a decision: a hundred ticks a second

    /// The events the timer raises.
    struct Events {
        EventId done = NO_EVENT;   // timer.<name>.done, once it runs out
        EventId tick = NO_EVENT;   // timer.<name>.tick, carrying the milliseconds left
    };

    /// Creates a stopped timer.
    ///
    /// @param durationMs  The time it counts down from, up to SPAN_MAX_MS.
    /// @param tickMs      The interval of its ticks, 0 for none and at least TICK_MIN_MS
    ///                    otherwise. No tick comes at the moment the timer runs out.
    GameTimer(RuleContext& context, uint32_t durationMs, uint32_t tickMs, Events events);

    /// Starts the timer from its whole time. A timer that runs or is paused stays as it is.
    void start();

    /// Starts the timer from its whole time, also where it runs.
    void restart();

    /// Starts the timer as start() does, from @p ms in place of its whole time.
    ///
    /// @param ms  Up to SPAN_MAX_MS. 0 runs out at the next turn of the scheduler.
    void start(uint32_t ms);

    /// Starts the timer as restart() does, from @p ms in place of its whole time.
    void restart(uint32_t ms);

    /// Stops the timer without its event. The next start() counts from its whole time.
    void stop();

    /// Holds a running timer at the time it has left.
    void pause();

    /// Runs a paused timer on from the time it had left.
    void resume();

    /// Gives a running or a paused timer more time, or takes time away.
    ///
    /// The time it has left stays between 0 and SPAN_MAX_MS. A running timer that reaches 0 runs
    /// out at once and raises its event. A stopped timer stays as it is.
    ///
    /// @param ms  The milliseconds added, negative to take time away.
    void add(int32_t ms);

    /// Gets the milliseconds the timer has left, 0 for a stopped timer.
    uint32_t remainingMs() const;

    /// Gets whether the timer counts down, neither stopped nor paused.
    bool running() const;

    /// Gets whether the timer is paused.
    bool paused() const;

    void fired(uint8_t tag, uint32_t time) override;
    void leave() override;
    void enter() override;

protected:
    void resetPlayer(uint8_t p) override;

private:
    static constexpr uint8_t DONE_TAG = 0;   // the timer that runs out
    static constexpr uint8_t TICK_TAG = 1;   // the timer of the next tick

    /// A player's timer, in the times left while its timers stand still.
    struct State {
        bool active = false;     // started and not yet run out or stopped
        bool held = false;       // paused by an action
        uint32_t leftUs = 0;     // the time left while no timer of the scheduler runs
        uint32_t tickInUs = 0;   // the time to the next tick while no timer runs
    };

    /// Gets whether the player up has its timers in the scheduler.
    bool scheduled() const;

    /// Starts the scheduler's timers of the player up from its times left.
    void schedule();

    /// Stops the scheduler's timers of the player up and keeps its times left.
    void freeze();

    const uint32_t durationUs;
    const uint32_t tickUs;
    const Events events;
    State states[PLAYERS];
    uint32_t dueUs = 0;        // when the player up's timer runs out, while scheduled
    uint32_t nextTickUs = 0;   // when its next tick comes, while scheduled
};
