// A buffer of debug lines and their way out to USB serial. Any task adds a line without waiting,
// and lines from two tasks never mix. The main loop hands USB only as many bytes as it takes
// without waiting. When the buffer is full, the oldest waiting lines give way to the new one.
// Answers to the computer, such as the card service's, wait in a second buffer that never drops
// one, and leave whole between two lines.
#pragma once
#include "core/ring.h"
#include <atomic>
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>

class DebugOutput {
public:
    /// Creates the output with its buffer.
    ///
    /// @param buffer        Holds the waiting lines and stays with the output for its whole life.
    ///                      nullptr holds no line.
    /// @param bytes         The buffer's size, of which the largest power of two is used.
    /// @param answerBuffer  Holds the waiting answers, as @p buffer the lines. nullptr holds no
    ///                      answer.
    /// @param answerBytes   Its size, of which the largest power of two is used.
    DebugOutput(uint8_t* buffer, size_t bytes, uint8_t* answerBuffer = nullptr,
                size_t answerBytes = 0)
        : ring(buffer, bytes), answers(answerBuffer, answerBytes) {}

    /// Formats a line like vprintf with the milliseconds since the start and the letter D in
    /// front, and adds it.
    ///
    /// When the buffer is full, the oldest waiting lines give way to it and are counted in lost().
    ///
    /// @param format  The format of the line, as for vprintf.
    /// @param args    The values the format takes.
    /// @return        False when the line is dropped, which happens in an interrupt alone.
    /// @note          Never waits.
    bool write(const char* format, va_list args) __attribute__((format(printf, 2, 0)));

    /// Adds a line that is formatted already.
    ///
    /// @param line  The line with its line break.
    /// @param n     The length of the line.
    /// @return      False as write() returns it.
    /// @note        Never waits.
    bool writeLine(const char* line, size_t n);

    /// Adds an answer to the computer, made of a head and a body, whole or not at all.
    ///
    /// An answer is never dropped. It leaves before the waiting lines, once the line USB has begun
    /// is out.
    ///
    /// @param head       The answer's first bytes, such as its line.
    /// @param headBytes  Their count.
    /// @param body       The bytes behind the head, such as a chunk of a file. nullptr for none.
    /// @param bodyBytes  Their count.
    /// @return           False when the answer buffer has no room for the whole answer yet, and in
    ///                   an interrupt.
    /// @note             Never waits.
    bool writeAnswer(const uint8_t* head, size_t headBytes, const uint8_t* body, size_t bodyBytes);

    /// Sends as many waiting bytes to USB serial as it takes without waiting.
    ///
    /// Once lines were dropped since the last notice and the buffer has room, it adds a notice
    /// such as "73021 D debug 12 lines lost" behind the waiting lines and sends that as well. A
    /// waiting answer goes before the waiting lines. A line USB has begun is finished first, so a
    /// line and an answer never mix.
    ///
    /// @return  The count of bytes sent.
    /// @note    One task at a time, never an interrupt.
    size_t send();

    /// Gets how many lines were dropped, in an interrupt or to make room.
    uint32_t lost() const { return lostCount.load(std::memory_order_relaxed); }

    DebugOutput(const DebugOutput&) = delete;
    DebugOutput& operator=(const DebugOutput&) = delete;

private:
    /// Drops the oldest waiting line, or the rest of a line send() has begun.
    ///
    /// @return  False when the buffer is empty.
    /// @note    Under the lock.
    bool dropOldestLine();

    /// Adds the notice of the lines dropped since the last one, where the buffer has room for it.
    ///
    /// @note  Under the lock.
    void addLossNotice();

    /// Both the writers and send() hold the lock while they move the ring, since a full ring makes
    /// a writer drop lines from the reader's end.
    Ring<uint8_t> ring;
    Ring<uint8_t> answers;
    bool midLine = false;   // send() has handed USB part of a line, moved by send()
    std::atomic<uint32_t> lostCount{0};
    uint32_t reportedLost = 0;   // the dropped lines the notices have stated, moved by send()
};
