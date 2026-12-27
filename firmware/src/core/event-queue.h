// Carries the events the drivers detect to the main loop, oldest first. Every driver publishes
// into its queue, each event stamped with nowUs() at detection. The main loop reads all queues as
// one stream.
//
// Each queue has one writer, the driver's interrupt, and one reader, the main loop. It therefore
// needs no lock. No interrupt is ever disabled for it. events is the firmware's one queue.
//
// Design: docs/firmware/input-handling.md.
#pragma once
#include <Arduino.h>
#include "core/clock.h"
#include "core/ring.h"
#include <string.h>
#include <limits>
#include <type_traits>

/// The kinds of events the drivers publish. Each keeps its number for good, since the Arcade and a
/// replay name the types in the order of their numbers. A new type takes the next number.
enum class DriverEventType : uint16_t {
    /// A part of a device has failed. The source packs device and part, as faultSource() of
    /// core/device-monitor.h does, and the payload is the driver's error code.
    DEVICE_FAILED = 0,
    /// That part works again. The source as for DEVICE_FAILED, no payload.
    DEVICE_RECOVERED = 1,
    /// A finger touches the screen. The source is 0, and the payload is a TouchPoint.
    TOUCH_DOWN = 2,
    /// The finger has moved far enough from the position last reported. Payload as for TOUCH_DOWN.
    TOUCH_MOVED = 3,
    /// The finger has rested where it touched down for long enough. Payload as for TOUCH_DOWN.
    TOUCH_HELD = 4,
    /// The finger has left the screen. The payload is where it was last.
    TOUCH_UP = 5,
    /// A sound has played to its end, or its file could not be played. The source is the audio
    /// channel, and the payload is a SoundEnd.
    SOUND_ENDED = 6,
    /// A ball has broken the beam across the drain. The source is the gate, always 0 in this
    /// build, and there is no payload.
    BALL_DRAINED = 7,
    /// The toggle switch has moved. The source is the switch, always 0 in this build, and the
    /// payload is the position printed on the switch that it moved to, 1 or 0.
    TOGGLE_SWITCHED = 8,
    /// The sea lion rod has turned at least the rotary sensor's dead band since the position last
    /// published. The source is the sensor, always 0 in this build, and the payload is the
    /// position.
    ROTOR_MOVED = 9,
    /// The rod has come to rest after a movement. Source and payload as for ROTOR_MOVED.
    ROTOR_STOPPED = 10,
    /// A ball has closed the contact of a sensed solenoid, which fired its coil. The source is the
    /// sensed solenoid, 0 to 2, and there is no payload.
    SOLENOID_HIT = 11,
    /// A contact on the port expander has closed after it was open long enough. The source is the
    /// pin, 0 for E-1 up to 15 for E-16, and the payload is how many microseconds the contact was
    /// open before, 0 where that is unknown.
    CONTACT_CLOSED = 12,
    /// A flipper button has been pressed or let go. The source is the button, 0 for the left and 1
    /// for the right, and the payload is 1 for a press and 0 for a release.
    FLIPPER_BUTTON = 13,
    /// A ball has arrived over an IR channel. The source is the channel, and there is no payload.
    BALL_DETECTED = 14,
    /// The ball over an IR channel has gone. The source is the channel, and the payload is the
    /// milliseconds the ball stayed.
    BALL_RELEASED = 15,
};

struct DriverEvent {
    uint32_t time;   // nowUs() at detection
    DriverEventType type;
    uint8_t source;     // channel, switch or target inside its subsystem
    uint32_t payload;   // interpreted according to the type
};
/// The size of an event, with which the device monitor's queue in RAM2 is counted.
constexpr size_t EVENT_BYTES = 12;   // firmware model: b_event
static_assert(sizeof(DriverEvent) == EVENT_BYTES, "the model counts RAM2 with this size");

/// The payload of a type without one.
struct NoPayload {};

/// A position on the screen in the picture's pixels, 0 at the top left. Packed into a payload, x
/// takes the lower 16 bits and y the upper 16.
struct TouchPoint {
    uint16_t x;
    uint16_t y;
};

/// How a sound ended.
enum class SoundEndCode : uint8_t {
    PLAYED,        // the sound played to its end
    NO_FILE,       // the file is missing, empty or has no name
    NOT_WAV,       // the file holds no WAV in the format the channel plays
    CUT_SHORT,     // the file ends ahead of the end of its samples
    READ_FAILED,   // a read of the card failed
};

/// The payload of SOUND_ENDED. Packed into a payload, the number takes the lower 24 bits and the
/// code the upper 8.
struct SoundEnd {
private:
    static constexpr uint8_t NUMBER_BITS = 24;   // the bits that hold a sound's number
    static constexpr uint8_t CODE_BITS =
        std::numeric_limits<uint32_t>::digits - NUMBER_BITS;   // the rest, for the code

public:
    /// The numbers a sound can take, which number holds. 0 names no sound.
    static constexpr uint32_t NUMBERS = 1u << NUMBER_BITS;

    uint32_t number : NUMBER_BITS;   // the number play() gave the sound, 0 for none
    SoundEndCode code : CODE_BITS;   // how the sound ended
};
static_assert(sizeof(SoundEnd) == sizeof(uint32_t), "a SoundEnd fills a payload");

/// Names the payload of each type, one per type.
template <DriverEventType TAG> struct DriverPayloadOf;
template <> struct DriverPayloadOf<DriverEventType::DEVICE_FAILED> {
    using type = uint32_t;   // the driver's error code
};
template <> struct DriverPayloadOf<DriverEventType::DEVICE_RECOVERED> {
    using type = NoPayload;
};
template <> struct DriverPayloadOf<DriverEventType::TOUCH_DOWN> {
    using type = TouchPoint;
};
template <> struct DriverPayloadOf<DriverEventType::TOUCH_MOVED> {
    using type = TouchPoint;
};
template <> struct DriverPayloadOf<DriverEventType::TOUCH_HELD> {
    using type = TouchPoint;
};
template <> struct DriverPayloadOf<DriverEventType::TOUCH_UP> {
    using type = TouchPoint;
};
template <> struct DriverPayloadOf<DriverEventType::CONTACT_CLOSED> {
    using type = uint32_t;   // the microseconds the contact was open before, 0 for unknown
};
template <> struct DriverPayloadOf<DriverEventType::SOUND_ENDED> {
    using type = SoundEnd;
};
template <> struct DriverPayloadOf<DriverEventType::BALL_DRAINED> {
    using type = NoPayload;
};
template <> struct DriverPayloadOf<DriverEventType::BALL_DETECTED> {
    using type = NoPayload;
};
template <> struct DriverPayloadOf<DriverEventType::BALL_RELEASED> {
    using type = uint32_t;   // the milliseconds the ball stayed
};
template <> struct DriverPayloadOf<DriverEventType::TOGGLE_SWITCHED> {
    using type = uint8_t;   // the position printed on the switch, 1 or 0
};
template <> struct DriverPayloadOf<DriverEventType::ROTOR_MOVED> {
    using type = uint32_t;   // the steps since the driver's begin(), wrapping
};
template <> struct DriverPayloadOf<DriverEventType::ROTOR_STOPPED> {
    using type = uint32_t;   // as for ROTOR_MOVED
};
template <> struct DriverPayloadOf<DriverEventType::SOLENOID_HIT> {
    using type = NoPayload;
};
template <> struct DriverPayloadOf<DriverEventType::FLIPPER_BUTTON> {
    using type = uint8_t;   // 1 for a press, 0 for a release
};

/// Gets the payload of an event of type TAG.
///
template <DriverEventType TAG> typename DriverPayloadOf<TAG>::type payload(const DriverEvent& e) {
    typename DriverPayloadOf<TAG>::type value{};
    if constexpr (!std::is_empty_v<decltype(value)>) {
        memcpy(&value, &e.payload, sizeof(value));
    }
    return value;
}

class EventQueue {
public:
    /// The most queues attach() takes.
    static constexpr uint8_t PRODUCERS = 11;   // firmware model: n_producers

    /// One driver's queue. Its interrupt writes it, the main loop reads it.
    class Producer {
    public:
        /// Puts the event at the end of the queue.
        ///
        /// @return   False when the queue is full. The event is then counted in dropped().
        /// @note     Safe in an interrupt.
        bool publish(const DriverEvent& e) {
            if (!ring.append(&e, 1)) {
                droppedCount = droppedCount + 1;
                return false;
            }
            return true;
        }

        /// Publishes an event of type TAG with its payload packed into the 32 bits of the field.
        ///
        /// @param now     The time stamp of the event, nowUs() at detection.
        /// @param source  The event's source.
        /// @param value   The event's payload.
        template <DriverEventType TAG>
        bool publish(uint32_t now, uint8_t source, typename DriverPayloadOf<TAG>::type value) {
            using T = typename DriverPayloadOf<TAG>::type;
            static_assert(sizeof(T) <= sizeof(uint32_t) && std::is_trivially_copyable_v<T>,
                          "a payload fits the 32 bits of the field");
            uint32_t raw = 0;
            // An empty type such as NoPayload still takes a byte, whose value is undefined.
            if constexpr (!std::is_empty_v<T>) {
                memcpy(&raw, &value, sizeof(T));
            }
            return publish(DriverEvent{now, TAG, source, raw});
        }

        /// Gets how many events found the queue full.
        uint32_t dropped() const { return droppedCount; }

    private:
        friend class EventQueue;

        /// Gets the oldest event of the queue, nullptr when it is empty.
        const DriverEvent* front() const {
            size_t n = 0;
            const DriverEvent* e = ring.peek(n);
            return n == 0 ? nullptr : e;
        }

        /// Frees the oldest event's slot once read() has copied it.
        void pop() { ring.consume(1); }

        /// The queue's events. The driver's interrupt adds them and read() takes them. attach()
        /// hands the ring the storage.
        Ring<DriverEvent> ring;
        volatile uint32_t droppedCount = 0;
        uint32_t reportedDrops = 0;   // the drops read() has written into the log, moved by read()
    };

    /// Attaches a queue of @p depth events in @p storage and points @p out at it.
    ///
    /// @param storage  The memory of the queue's events.
    /// @param depth    The number of events the queue holds.
    /// @param out      Points at the queue. After a refusal it points at a queue that drops every
    ///                 event and counts it in dropped(), so an interrupt that publishes needs no
    ///                 check.
    /// @return         False for a queue past the last of PRODUCERS, for no storage and for a
    ///                 depth that is no power of two.
    /// @note           Before the main loop only.
    bool attach(DriverEvent* storage, uint32_t depth, Producer*& out);

    /// Copies up to @p max events into @p out, oldest first across all queues.
    ///
    /// The times are compared with before(), so the order holds across the wrap of nowUs(). A queue
    /// that dropped events since the last read() gets a warning in the log. A debug build notes
    /// every event it copies in the debug trace, with the type above the source and the payload.
    ///
    /// @param out  Receives the events.
    /// @param max  The most events to copy.
    /// @return     How many events were copied.
    /// @note       The main loop calls it.
    uint32_t read(DriverEvent* out, uint32_t max);

private:
    Producer producers[PRODUCERS];
    Producer refused;   // the queue attach() points at when it refuses one
    uint8_t count = 0;
};

extern EventQueue events;
