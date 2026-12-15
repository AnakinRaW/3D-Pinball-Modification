// The events a game gets from the components, with the fields of a driver event: the moment of
// detection, a type, a source inside the component and a payload. A component hands the events it
// made of one driver event as a PinballEvents, which points into the component's list. Each type
// keeps its number for good, since a game's rules count the events they raise on from the types'
// numbers and the Arcade names the types by them. A new type takes the next number.
//
// Design: docs/firmware/game-abstraction.md, Playfield components.
#pragma once
#include "core/event-queue.h"
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <type_traits>

enum class EventType : uint16_t {
    /// A mode's track of music has played to its end. The source is the key of the track's mode,
    /// and the payload is the number the audio driver gave the track.
    MUSIC_ENDED = 0,
    /// A video has played to its end. The source is the key of the mode that holds the video's
    /// slide, and the payload is 0.
    MOVIE_ENDED = 1,
    /// A short touch that no control of the screen took. The source is 0, and the payload is the
    /// TouchPoint where the finger came down.
    SCREEN_TAPPED = 2,
    /// A finger that rests on the screen where no control took it. Source and payload as for
    /// SCREEN_TAPPED.
    SCREEN_HELD = 3,
    /// The toggle switch has moved, which the host copies from the driver's event of the same
    /// name. The source is 0, and the payload is the position printed on the switch, 1 or 0.
    TOGGLE_SWITCHED = 4,
    /// The sea lion has come to rest after a shot that turned it at least the set angle. The source
    /// is 0, and the payload is the shot's angle in whole degrees, positive clockwise seen from
    /// above.
    SEA_LION_SHOT = 5,
    /// A ball has run into the drain. The source and the payload are 0.
    BALL_DRAINED = 6,
    /// A drained ball has come to rest in the drain's store. The source is 0, and the payload is
    /// the balls the store holds.
    BALL_STORED = 7,
    /// A ball has left the store for the plunger lane. The source is 0, and the payload is the
    /// balls the store still holds.
    BALL_RELEASED = 8,
    /// A release brought no ball into the plunger lane. The source and the payload are 0.
    RELEASE_FAILED = 9,
    /// A ball has come to rest in the scoop. The source and the payload are 0.
    BALL_IN_SCOOP = 10,
    /// The scoop's ball has left it. The source is 0, and the payload is how long it rested there
    /// in milliseconds.
    BALL_LEFT_SCOOP = 11,
    /// A ball has rolled through a top lane. The source is the lane, 1 to 3 from the left, as the
    /// config names the lanes' lamps, and the payload is 0.
    TOP_LANE_PASSED = 12,
    /// A ball has run through a ramp. The source is the ramp, 1 to 3 from the left: green, blue and
    /// red. The payload is 0.
    RAMP_PASSED = 13,
    /// A ball has fired a bumper. The source is the bumper, 1 to 3, as the config numbers its
    /// coil. The payload is 0.
    BUMPER_HIT = 14,
    /// A ball has hit a bell. The source is the bell, 1 or 2, as the contacts number the bells.
    /// The payload is 0.
    BELL_HIT = 15,
    /// A ball has hit a stand-up target. The source is the target, 1 on the left and 2 on the
    /// right, as the config names the targets' lamps. The payload is 0.
    TARGET_HIT = 16,
    /// A ball has rolled through an inlane. The source is the inlane, 1 to 4 from the left, as the
    /// config names the inlanes' lamps. The payload is 0.
    INLANE_PASSED = 17,
    /// A ball has run through the orbit. The source and the payload are 0.
    ORBIT_PASSED = 18,
    /// A flipper button has been pressed that no control of the screen took. The source is the
    /// button, 1 for the left and 2 for the right, and the payload is 0.
    FLIPPER_PRESSED = 19,
    /// A flipper button whose press reached the game has been let go. Source and payload as for
    /// FLIPPER_PRESSED.
    FLIPPER_RELEASED = 20,
};

/// How many pinball event types there are: one past the highest number.
constexpr uint16_t PINBALL_EVENT_TYPES = uint16_t(EventType::FLIPPER_RELEASED) + 1;

/// The names a game file gives the pinball event types, in the order of their numbers, such as
/// "sea_lion_shot" for SEA_LION_SHOT.
inline constexpr const char* PINBALL_EVENT_NAMES[] = {
    "music_ended",      "movie_ended",     "screen_tapped",   "screen_held",   "toggle_switched",
    "sea_lion_shot",    "ball_drained",    "ball_stored",     "ball_released", "release_failed",
    "ball_in_scoop",    "ball_left_scoop", "top_lane_passed", "ramp_passed",   "bumper_hit",
    "bell_hit",         "target_hit",      "inlane_passed",   "orbit_passed",  "flipper_pressed",
    "flipper_released",
};
static_assert(sizeof PINBALL_EVENT_NAMES / sizeof PINBALL_EVENT_NAMES[0] == PINBALL_EVENT_TYPES,
              "every pinball event type has a name");

/// Gets a pinball event type by the name a game file gives it.
///
/// @param name    The name, @p length characters long, such as "screen_tapped".
/// @param type    Set to the type where the name is known.
/// @return        False for a name no type has.
inline bool pinballEventType(const char* name, size_t length, EventType& type) {
    for (uint16_t i = 0; i < PINBALL_EVENT_TYPES; ++i) {
        if (strlen(PINBALL_EVENT_NAMES[i]) == length &&
            strncmp(PINBALL_EVENT_NAMES[i], name, length) == 0) {
            type = EventType(i);
            return true;
        }
    }
    return false;
}

struct PinballEvent {
    uint32_t time;   // nowUs() at detection, taken over from the driver event
    EventType type;
    uint8_t source;     // lane, channel or key inside its component
    uint32_t payload;   // interpreted according to the type
};

/// The pinball events a component made of one driver event, valid until its next translate().
struct PinballEvents {
    const PinballEvent* events = nullptr;   // points into the component's list
    uint8_t count = 0;
};

/// Names the payload of each type, one per type.
template <EventType TAG> struct PayloadOf;
template <> struct PayloadOf<EventType::MUSIC_ENDED> {
    using type = uint32_t;   // the number the audio driver gave the track
};
template <> struct PayloadOf<EventType::MOVIE_ENDED> {
    using type = uint32_t;   // always 0
};
template <> struct PayloadOf<EventType::SCREEN_TAPPED> {
    using type = TouchPoint;
};
template <> struct PayloadOf<EventType::SCREEN_HELD> {
    using type = TouchPoint;
};
template <> struct PayloadOf<EventType::TOGGLE_SWITCHED> {
    using type = uint8_t;   // the position printed on the switch, 1 or 0
};
template <> struct PayloadOf<EventType::SEA_LION_SHOT> {
    using type = int32_t;   // degrees, positive clockwise
};

/// Gets the payload of an event of type TAG.
template <EventType TAG> typename PayloadOf<TAG>::type payload(const PinballEvent& e) {
    typename PayloadOf<TAG>::type value{};
    static_assert(sizeof(value) <= sizeof(e.payload) &&
                      std::is_trivially_copyable_v<decltype(value)>,
                  "a payload fits the 32 bits of the field");
    memcpy(&value, &e.payload, sizeof(value));
    return value;
}
