// The events the rules of a game file take and raise. A pinball event keeps its type's number as
// its id. An event a rule raises, such as timer.<name>.done, gets an id above the pinball events'
// from the loader, so both kinds pass through one queue and one handler.
//
// Design: docs/firmware/game-files.md, Events.
#pragma once
#include "game/pinball-event.h"
#include <stdint.h>

/// The number of an event: a pinball event's type, or a raised event's number from the loader.
using EventId = uint16_t;

/// The id that names no event. A rule given it as an event to raise raises nothing.
constexpr EventId NO_EVENT = UINT16_MAX;

/// An event of the rules, with the time it happened.
struct RuleEvent {
    uint32_t time;    // nowUs() of the pinball event, or of the cause of a raised event
    EventId id;       // the pinball event's type, or a raised event's number
    uint8_t source;   // lane, channel or key inside its component, or what a raised event names
    int32_t value;    // the pinball event's payload, or what the raising rule names
};

/// Turns a pinball event into an event of the rules.
inline RuleEvent ruleEvent(const PinballEvent& e) {
    return RuleEvent{e.time, static_cast<EventId>(e.type), e.source,
                     static_cast<int32_t>(e.payload)};
}

/// Names the events a rule reacts to: one id, from any source or from one.
struct EventMatch {
    /// The source that stands for every source.
    static constexpr int16_t ANY = -1;

    EventId id = NO_EVENT;
    int16_t source = ANY;

    /// Gets whether an event is the one named.
    bool matches(const RuleEvent& e) const {
        return e.id == id && (source == ANY || source == e.source);
    }
};
