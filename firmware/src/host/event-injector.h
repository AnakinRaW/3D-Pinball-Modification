// Fakes the machine's sensors from a computer on the USB port, so a game runs on a Teensy without
// the machine around it. A line names a driver event, which goes into the event queue as though a
// driver had published it, or a watched input, whose pull the line switches so the driver's
// interrupt sees a sensor change. main.cpp takes the lines in a debug build.
#pragma once
#include "core/event-queue.h"
#include "drivers/input-pull.h"
#include "io/command-input.h"
#include <stddef.h>
#include <stdint.h>

class EventInjector final : public io::CommandHandler {
public:
    /// The start of the lines the injector takes from the computer.
    static constexpr const char* PREFIX = "EVENT ";
    /// The events the injector's queue holds, a decision: more than a computer sends between two
    /// passes of the main loop, a power of two.
    static constexpr uint32_t QUEUE_DEPTH = 16;

    /// A watched input a line can pull, by its name.
    struct Input {
        const char* name;          // the input's name in a line, such as "beam"
        bool (*pull)(InputPull);   // sets the pull, false where the driver refuses
    };

    /// Creates the injector over the event queue, the port its answers go to, and the inputs.
    ///
    /// @param inputs  The inputs a line can pull. They stay valid as long as the injector.
    /// @param count   Their count.
    EventInjector(EventQueue& queue, io::CommandPort& port, const Input* inputs, size_t count)
        : queue(queue), port(port), inputs(inputs), count(count) {}

    EventInjector(const EventInjector&) = delete;
    EventInjector& operator=(const EventInjector&) = delete;

    /// Attaches the injector's queue to the event queue.
    ///
    /// @return  False where the event queue takes no further queue. Every event line then answers
    ///          that it found no queue.
    /// @note    The main task calls it before the main loop.
    bool begin();

    /// Takes a command from the computer and answers "EVENT OK" or "EVENT FAIL <reason>":
    ///
    /// - "EVENT <type> <source> <payload>" publishes a driver event at the present time. The type
    ///   is its name in a replay, such as "flipperButton". Source and payload are decimal, the
    ///   payload packed as the type's payload is, such as x + 65536 * y for a touch.
    /// - "EVENT PULL <input> <up|down|off>" sets the pull of a watched input.
    void command(const char* line) override;

private:
    /// Sends "EVENT <text>" as a line. An answer the port has no room for is dropped.
    void answer(const char* text);

    /// Carries out the PULL command on what follows its word.
    void pull(const char* rest);

    EventQueue& queue;
    io::CommandPort& port;
    const Input* inputs;
    size_t count;
    DriverEvent storage[QUEUE_DEPTH] = {};
    EventQueue::Producer* out = nullptr;
    bool attached = false;   // begin() attached the queue
};
