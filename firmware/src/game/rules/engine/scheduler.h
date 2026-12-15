// Puts the events of a game's rules in the order of their times. The rules raise events into a
// queue and set timers. The scheduler hands both to the game merged with the pinball events.
// Before a pinball event goes on, every timer due by its time fires at its due time. Every event
// a timer or an event raised goes on before the next. A game therefore reaches the same
// outcome from the same pinball events, however late the main loop passes them on.
//
// Design: docs/firmware/game-files.md, Time.
#pragma once
#include "game/rules/engine/rule-event.h"
#include <stdint.h>

/// Takes the timers that fire.
class TimerClient {
public:
    /// Takes a timer that has come due.
    ///
    /// @param tag   The tag the timer was started with.
    /// @param time  Its due time, which the scheduler's time() gives as well.
    virtual void fired(uint8_t tag, uint32_t time) = 0;

protected:
    ~TimerClient() = default;
};

/// Takes the events the scheduler hands on, as the game's modes do.
class EventTarget {
public:
    /// Takes an event. It may raise events and start timers.
    virtual void handle(const RuleEvent& e) = 0;

protected:
    ~EventTarget() = default;
};

class Scheduler {
public:
    /// The events raised and waiting at once.
    ///
    /// One pinball event sets off a chain of a few raised events, such as a shot's hit, its
    /// collection, its group's completion and a counter's step. 64 hold several such chains.
    /// An entry takes 12 bytes.
    static constexpr uint8_t QUEUE = 64;
    /// The timers waiting at once.
    ///
    /// A rule holds at most one timer for the player up. A game file runs a few timers, a
    /// hurry-up, a sequence's window and a group's roving at once, besides the actions a mode runs
    /// later. An entry takes 12 bytes.
    static constexpr uint8_t TIMERS = 64;
    /// The events one cause hands on, a pinball event or a timer together with every event the
    /// chain it sets off raises.
    ///
    /// Two rules that raise each other's events would run forever. The limit ends such a chain
    /// after twice the queue's length and drops the rest.
    static constexpr uint16_t EVENTS_PER_CAUSE = 2 * QUEUE;
    /// The timers one call fires. A timer that keeps starting itself at once ends there. The rest
    /// fire on the next call.
    static constexpr uint16_t FIRES_PER_CALL = 8 * TIMERS;

    /// Creates a scheduler that hands the events on to a target.
    explicit Scheduler(EventTarget& target) : target(target) {}
    Scheduler(const Scheduler&) = delete;
    Scheduler& operator=(const Scheduler&) = delete;

    /// Forgets every raised event and every timer, as at a game's start.
    void clear();

    /// Raises an event at the time in hand, which goes on once the event or the timer in hand is
    /// done.
    ///
    /// @param id     The event's id. NO_EVENT raises nothing and succeeds.
    /// @param value   What the event carries, such as a count.
    /// @param source  The event's source, such as the number of an award, which a game file's
    ///                event narrows with a colon.
    /// @param layer   The key of the mode's layer the event concerns, NO_LAYER for every mode.
    /// @return        False where the queue holds QUEUE events, which drops the event.
    bool raise(EventId id, int32_t value = 0, uint8_t source = 0, uint8_t layer = NO_LAYER);

    /// Starts a timer, or moves it where the client has one of the tag.
    ///
    /// @param due  The time it fires, a nowUs() time within 35 minutes of time(). A due time
    ///             before time() fires on the next call.
    /// @return     False where TIMERS run, which starts nothing.
    bool start(TimerClient& client, uint8_t tag, uint32_t due);

    /// Stops a client's timer of a tag. A timer not running changes nothing.
    void cancel(const TimerClient& client, uint8_t tag);

    /// Stops every timer of a client.
    void cancelAll(const TimerClient& client);

    /// Gets when a client's timer of a tag fires.
    ///
    /// @return  False where no such timer runs.
    bool due(const TimerClient& client, uint8_t tag, uint32_t& at) const;

    /// Hands a pinball event on: first every timer due at or before its time, each with the
    /// events it raises, then the event with the events it raises.
    ///
    /// @note  The main loop only. An event older than the last time handed on goes on at the time
    ///        it carries, after the timers that fired.
    void deliver(const RuleEvent& e);

    /// Fires every timer due at or before @p now, each with the events it raises.
    ///
    /// @param now  A nowUs() time, such as the start of a pass of the main loop.
    void advance(uint32_t now);

    /// Gets the time of the event or the timer in hand, or of the last one handed on.
    uint32_t time() const { return current; }

    /// Gets how many raised events were dropped since clear(), for a full queue or for a chain
    /// past EVENTS_PER_CAUSE.
    uint32_t dropped() const { return lost; }

    /// Gets how many timers run.
    uint8_t timers() const { return timerCount; }

private:
    struct Timer {
        uint32_t due;
        TimerClient* client;
        uint8_t tag;
    };

    /// Hands on every raised event until the queue is empty or the chain reaches its limit.
    void drain();

    EventTarget& target;
    RuleEvent queue[QUEUE] = {};
    uint8_t head = 0;
    uint8_t queued = 0;
    Timer timerList[TIMERS] = {};   // sorted by due time, the earliest first
    uint8_t timerCount = 0;
    uint32_t current = 0;
    uint32_t lost = 0;
};
