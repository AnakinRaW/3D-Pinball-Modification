// Lets a computer on the USB port follow the running game live. The computer that sends
// "REPLAY WATCH" learns which replay the recorder writes and how far, fetches that part from the
// card and plays it to the present. From there it takes every further entry of the replay as a
// line the moment the recorder appends it, so it shows the game as the machine plays it. Without a
// replay being written, as without a card or with replays turned off, there is nothing to follow.
//
// Design: docs/firmware/replays.md.
#pragma once
#include "host/replay-recorder.h"
#include "io/command-input.h"
#include <stddef.h>
#include <stdint.h>

class ReplayWatch final : public io::CommandHandler, public ReplayListener {
public:
    /// The start of the lines the watch takes from the computer and sends to it.
    static constexpr const char* PREFIX = "REPLAY ";
    /// The time between two lines that tell the game's time, a decision: four a second keep the
    /// computer's clock on the machine's while no entry comes.
    static constexpr uint32_t TIME_PERIOD_MS = 250;
    /// The buffer the caller hands over for the lines waiting for the port. It holds the entries
    /// of a busy second while a file's chunk fills the port.
    static constexpr size_t QUEUE_BYTES = 4096;   // firmware model: replay_watch_queue
    /// The most bytes of lines one answer takes.
    static constexpr size_t SEND_BYTES = 1024;

    /// Creates a watch over the recorder, which nobody watches yet.
    ///
    /// @param recorder  The recorder whose replays the computer follows. The watch listens to it
    ///                  from the start.
    /// @param port      The port the lines go out on.
    /// @param queue     Holds the lines until the port takes them, QUEUE_BYTES as the design sizes
    ///                  it. It stays with the watch for its whole life.
    /// @param bytes     The size of @p queue.
    ReplayWatch(ReplayRecorder& recorder, io::CommandPort& port, uint8_t* queue, size_t bytes);

    ReplayWatch(const ReplayWatch&) = delete;
    ReplayWatch& operator=(const ReplayWatch&) = delete;

    /// Takes a command from the computer:
    ///
    /// - "REPLAY WATCH" answers "REPLAY FILE <path> <bytes>" while a replay is written, and
    ///   "REPLAY IDLE" while none is. The file's first <bytes> bytes hold the replay up to this
    ///   moment, which the card holds within a second. Then every entry the recorder appends
    ///   follows as "REPLAY ENTRY <object>", the object as the file holds it, and the game's time
    ///   in µs since its start as "REPLAY TIME <us>" every TIME_PERIOD_MS. At the game's stop
    ///   "REPLAY END <lengthUs>" follows, and each later game starts with its "REPLAY FILE".
    /// - "REPLAY STOP" ends the lines.
    ///
    /// Where the queue had no room for a line, the queue drops what it holds and the next pass
    /// sends "REPLAY FILE" anew with the file's size by then, or "REPLAY IDLE", so the computer
    /// starts over from there. Any other command answers "REPLAY FAIL unknown command".
    void command(const char* line) override;

    /// Sends the waiting lines as far as the port takes them, and the game's time when it is due.
    ///
    /// @note  The main loop calls it once per pass, after the recorder's update(). It never waits.
    void update();

    /// Gets whether a computer watches.
    bool watching() const { return watched; }

    void opened(const char* path, uint32_t bytes) override;
    void added(const char* entry, size_t n) override;
    void closed(uint64_t lengthUs) override;

private:
    /// The longest line: the prefix, a word and an entry of the recorder with its line break.
    static constexpr size_t LINE_BYTES = 256;

    /// Queues a line made of a word and a text, with its line break.
    ///
    /// Where the queue has no room, it drops everything and the watch starts over.
    void queue(const char* word, const char* text, size_t n);

    /// Queues where the computer starts: the replay being written, or that none is.
    void queueStart();

    /// Queues the replay the computer fetches up to a size, and makes the recorder write it soon.
    void queueFile(const char* path, uint32_t bytes);

    /// Queues a number behind a word.
    void queueNumber(const char* word, uint64_t value);

    ReplayRecorder& recorder;
    io::CommandPort& port;
    uint8_t* const lines;
    const size_t room;
    size_t used = 0;        // the bytes of lines waiting in the queue
    bool watched = false;   // a computer watches
    bool restart = false;   // the queue overflowed, so the computer starts over
    uint32_t timeUs = 0;    // nowUs() at the last line of the game's time
};
