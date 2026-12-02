// Reads the commands a computer sends over the USB cable and passes each one to the part that
// serves it. Every command is a line. Its first word names the part, which registers that word at
// start-up. The parts therefore never read the port and never depend on each other. A file
// arrives as raw bytes behind a line. The input passes those bytes to the part as well. The main
// loop never waits for the computer.
//
// Design: docs/firmware/io/command-input.md.
#pragma once
#include <stddef.h>
#include <stdint.h>

namespace io {

/// The bytes that arrive from the computer and the answers that go back.
class CommandPort {
public:
    /// Takes the bytes that have arrived, up to a count.
    ///
    /// @param to  Takes the bytes.
    /// @param n   The most bytes it takes.
    /// @return    How many bytes it took, 0 where none have arrived.
    /// @note      Never waits.
    virtual size_t read(uint8_t* to, size_t n) = 0;

    /// Sends an answer made of a head and a body, whole or not at all.
    ///
    /// @param head       The answer's line.
    /// @param headBytes  Its length with its line break.
    /// @param body       The bytes behind the line. nullptr for none.
    /// @param bodyBytes  Their count.
    /// @return           False when there is no room for the whole answer yet.
    /// @note             Never waits.
    virtual bool answer(const uint8_t* head, size_t headBytes, const uint8_t* body,
                        size_t bodyBytes) = 0;

protected:
    ~CommandPort() = default;
};

/// A part that serves the lines starting with the word it registered.
class CommandHandler {
public:
    /// Carries out a line from the computer.
    ///
    /// @param line  The whole line with the registered word at its start, without its line break.
    ///              It stays valid until the call returns.
    /// @note        CommandInput::update() calls it from the main loop. It never waits.
    virtual void command(const char* line) = 0;

    /// Gets whether the part takes a line now.
    ///
    /// @return  False holds the line, and every byte behind it, until it returns true. The
    ///          default takes every line.
    virtual bool ready() const { return true; }

    /// Gets how many bytes the part waits for behind its last line, such as the bytes of a chunk
    /// of a file.
    ///
    /// @return  0 while the part takes lines. The default never waits for bytes.
    virtual size_t bytesWanted() const { return 0; }

    /// Takes bytes the part waits for.
    ///
    /// @param bytes  The bytes, valid until the call returns.
    /// @param n      Their count, never more than bytesWanted() gave.
    virtual void takeBytes(const uint8_t* bytes, size_t n) {
        (void)bytes;
        (void)n;
    }

protected:
    ~CommandHandler() = default;
};

class CommandInput {
public:
    static constexpr size_t HANDLERS = 4;   // the most parts that take commands
    /// The longest line with its end. CARD MOVE with two full paths takes it.
    static constexpr size_t LINE_BYTES = 160;
    static constexpr size_t LINE_STEP_BYTES = 64;   // the bytes of lines one update() reads
    static constexpr size_t BYTES_STEP = 256;       // the bytes for a part one read takes
    /// The most bytes for a part one update() passes. The Teensy's USB receive buffers hold 4 KB,
    /// so the cap never leaves bytes waiting that USB has brought.
    static constexpr size_t PASS_BYTES = 8192;
    static constexpr size_t WORD_BYTES = 16;     // the most of a first word an answer repeats
    static constexpr size_t ANSWER_BYTES = 64;   // the longest answer: a word and a reason

    /// Creates the input on a port.
    explicit CommandInput(CommandPort& port) : port(port) {}

    CommandInput(const CommandInput&) = delete;
    CommandInput& operator=(const CommandInput&) = delete;

    /// Registers a part for the lines that start with a word.
    ///
    /// @param prefix   The start of the part's lines with its space, such as "CARD ". It stays in
    ///                 place for the input's life.
    /// @param handler  The part.
    /// @return         False where the prefix is empty, starts another prefix or starts with one,
    ///                 or HANDLERS parts are registered already. The part then gets no line.
    /// @note           The main task calls it before the main loop.
    bool add(const char* prefix, CommandHandler& handler);

    /// Takes what the computer has sent and hands it on.
    ///
    /// A whole line goes to the part whose prefix it starts with, once that part is ready(), and
    /// a carriage return in it is dropped. After the line, the part's bytesWanted() bytes go to
    /// its takeBytes(), line breaks included. When no registered prefix starts a line, the input
    /// answers "<the line's first word> FAIL unknown command". An empty line gets no answer. A
    /// line longer than LINE_BYTES - 1 bytes goes to no part, and the input answers "<the line's
    /// first word> FAIL the line is longer than <LINE_BYTES - 1> bytes". An answer without room
    /// waits. No byte is read before it has left.
    ///
    /// @note  The main loop calls it in every pass, before the parts' own update(). It never
    ///        waits.
    void update();

private:
    struct Entry {
        const char* prefix;
        size_t prefixBytes;
        CommandHandler* handler;
    };

    /// Hands the current part the bytes it waits for, as far as they have arrived.
    void passBytes();

    /// Hands the whole line to its part, or answers why none takes it.
    void dispatch();

    /// Sends an answer that names the line's first word in front of a reason.
    void refuse(const char* reason);

    CommandPort& port;
    Entry entries[HANDLERS] = {};
    size_t count = 0;
    CommandHandler* current = nullptr;   // the part that got the last line
    CommandHandler* held = nullptr;      // the part a whole line waits for, nullptr without one
    char line[LINE_BYTES] = {};
    size_t lineLength = 0;
    bool lineTooLong = false;          // the current line ran past LINE_BYTES
    char pending[ANSWER_BYTES] = {};   // an answer that waits for room
    size_t pendingBytes = 0;
    uint8_t bytes[BYTES_STEP] = {};
};

}   // namespace io
