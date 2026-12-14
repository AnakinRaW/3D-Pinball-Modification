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

/// The layer that names no mode's layer: an event every mode takes.
constexpr uint8_t NO_LAYER = UINT8_MAX;

/// An event of the rules, with the time it happened.
struct RuleEvent {
    uint32_t time;    // nowUs() of the pinball event, or of the cause of a raised event
    EventId id;       // the pinball event's type, or a raised event's number
    uint8_t source;   // lane, channel or key inside its component, or what a raised event names
    int32_t value;    // the pinball event's payload, or what the raising rule names
    // The key of the mode's layer whose light the event concerns, such as the light a hit
    // collected. Only that mode takes the event. NO_LAYER reaches every mode.
    uint8_t layer = NO_LAYER;
};

/// Turns a pinball event into an event of the rules.
inline RuleEvent ruleEvent(const PinballEvent& e) {
    return RuleEvent{e.time, static_cast<EventId>(e.type), e.source,
                     static_cast<int32_t>(e.payload)};
}

/// A set of events, kept by the low six bits of their ids. An event outside the set is surely
/// not among those added. An event inside it may be one that shares the bits.
struct EventMask {
    static constexpr EventId BITS = 64;
    uint64_t bits = 0;

    /// Adds an event. NO_EVENT adds nothing.
    void add(EventId id) {
        if (id != NO_EVENT) {
            bits |= uint64_t(1) << (id % BITS);
        }
    }
    /// Gets whether an event may be among those added.
    bool has(EventId id) const { return (bits >> (id % BITS) & 1U) != 0; }
};

/// Names the events a rule reacts to: one id, from any source or from one, and a condition.
struct EventMatch {
    /// The source that stands for every source.
    static constexpr int16_t ANY = -1;
    /// The condition that always holds.
    static constexpr uint16_t ALWAYS = UINT16_MAX;

    EventId id = NO_EVENT;
    int16_t source = ANY;
    /// A condition of the game, which RuleConditions evaluates, ALWAYS for none.
    uint16_t when = ALWAYS;

    /// Gets whether an event is the one named, whatever the condition.
    bool matches(const RuleEvent& e) const {
        return e.id == id && (source == ANY || source == e.source);
    }
};
