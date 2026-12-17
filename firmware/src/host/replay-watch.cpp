#include "replay-watch.h"
#include "core/clock.h"
#include "logging/debug-log.h"
#include <stdio.h>
#include <string.h>

namespace {
constexpr char WATCH[] = "REPLAY WATCH";
constexpr char STOP[] = "REPLAY STOP";
constexpr char UNKNOWN[] = "REPLAY FAIL unknown command\n";
constexpr char FILE_WORD[] = "FILE";
constexpr char ENTRY_WORD[] = "ENTRY";
constexpr char TIME_WORD[] = "TIME";
constexpr char END_WORD[] = "END";
constexpr char IDLE_WORD[] = "IDLE";
constexpr uint32_t US_PER_MS = 1000;
constexpr size_t NUMBER_CHARS = 24;   // the digits of a 64-bit number with room to spare
}   // namespace

ReplayWatch::ReplayWatch(ReplayRecorder& recorder, io::CommandPort& port, uint8_t* queue,
                         size_t bytes)
    : recorder(recorder), port(port), lines(queue), room(queue != nullptr ? bytes : 0) {
    recorder.listen(this);
}

void ReplayWatch::command(const char* text) {
    if (strcmp(text, WATCH) == 0) {
        watched = true;
        restart = false;
        used = 0;
        queueStart();
        return;
    }
    if (strcmp(text, STOP) == 0) {
        watched = false;
        used = 0;
        return;
    }
    DEBUG_LOG("ReplayWatch: unknown command %s\n", text);
    if (!port.answer(reinterpret_cast<const uint8_t*>(UNKNOWN), sizeof UNKNOWN - 1, nullptr, 0)) {
        DEBUG_LOG("ReplayWatch: the port has no room for the refusal\n");
    }
}

void ReplayWatch::update() {
    if (!watched) {
        return;
    }
    if (restart) {
        restart = false;
        queueStart();
    }
    if (recorder.recording() && elapsedUs(timeUs, TIME_PERIOD_MS * US_PER_MS)) {
        timeUs = nowUs();
        queueNumber(TIME_WORD, recorder.gameUs());
    }
    // Whole lines leave in answers of up to SEND_BYTES, so no answer splits a line.
    while (used > 0) {
        const size_t piece = used < SEND_BYTES ? used : SEND_BYTES;
        size_t whole = piece;
        while (whole > 0 && lines[whole - 1] != '\n') {
            whole = whole - 1;
        }
        if (whole == 0 || !port.answer(lines, whole, nullptr, 0)) {
            return;
        }
        memmove(lines, lines + whole, used - whole);
        used = used - whole;
    }
}

void ReplayWatch::opened(const char* path, uint32_t bytes) {
    if (watched) {
        queueFile(path, bytes);
    }
}

void ReplayWatch::added(const char* entry, size_t n) {
    if (watched) {
        queue(ENTRY_WORD, entry, n);
    }
}

void ReplayWatch::closed(uint64_t lengthUs) {
    if (watched) {
        queueNumber(END_WORD, lengthUs);
    }
}

void ReplayWatch::queueStart() {
    if (!recorder.recording()) {
        queue(IDLE_WORD, "", 0);
        return;
    }
    queueFile(recorder.path(), recorder.fileBytes());
}

void ReplayWatch::queueFile(const char* path, uint32_t bytes) {
    // The bytes the computer fetches have to reach the card soon.
    recorder.flush();
    char text[FILE_PATH_BYTES + NUMBER_CHARS];
    const int n = snprintf(text, sizeof text, "%s %lu", path, static_cast<unsigned long>(bytes));
    if (n < 0 || size_t(n) >= sizeof text) {
        DEBUG_LOG("ReplayWatch: the replay's path does not fit a line\n");
        return;
    }
    timeUs = nowUs() - TIME_PERIOD_MS * US_PER_MS;
    queue(FILE_WORD, text, size_t(n));
}

void ReplayWatch::queueNumber(const char* word, uint64_t value) {
    char text[NUMBER_CHARS];
    const int n = snprintf(text, sizeof text, "%llu", static_cast<unsigned long long>(value));
    queue(word, text, size_t(n));
}

void ReplayWatch::queue(const char* word, const char* text, size_t n) {
    // After an overflow the next pass starts over, and the file's size by then holds what comes
    // meanwhile.
    if (restart) {
        return;
    }
    char line[LINE_BYTES];
    const int head = snprintf(line, sizeof line, "%s%s%s", PREFIX, word, n > 0 ? " " : "");
    if (head < 0 || size_t(head) + n + 1 > sizeof line) {
        DEBUG_LOG("ReplayWatch: a line of %u bytes does not fit\n", unsigned(n));
        return;
    }
    memcpy(line + head, text, n);
    const size_t length = size_t(head) + n + 1;
    line[length - 1] = '\n';
    if (length > room - used) {
        // A lost line would leave the computer's game apart from the machine's, so it starts
        // over from the file.
        DEBUG_LOG("ReplayWatch: the queue is full, the computer starts over\n");
        used = 0;
        restart = true;
        return;
    }
    memcpy(lines + used, line, length);
    used = used + length;
}
