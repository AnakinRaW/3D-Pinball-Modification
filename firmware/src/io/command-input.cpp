#include "command-input.h"
#include "logging/debug-log.h"
#include <Arduino.h>
#include <stdio.h>
#include <string.h>

namespace io {

constexpr char UNKNOWN[] = "unknown command";
constexpr size_t REASON_BYTES = 48;   // the longest reason with its end

FLASHMEM bool CommandInput::add(const char* prefix, CommandHandler& handler) {
    const size_t n = prefix != nullptr ? strlen(prefix) : 0;
    if (n == 0) {
        DEBUG_LOG("command input: an empty prefix refused\n");
        return false;
    }
    if (count >= HANDLERS) {
        DEBUG_LOG("command input: the prefix %s refused, %u parts take commands already\n", prefix,
                  unsigned(HANDLERS));
        return false;
    }
    // A prefix that starts another would take that one's lines as well.
    for (size_t i = 0; i < count; ++i) {
        const size_t shorter = n < entries[i].prefixBytes ? n : entries[i].prefixBytes;
        if (strncmp(prefix, entries[i].prefix, shorter) == 0) {
            DEBUG_LOG("command input: the prefix %s refused, it overlaps %s\n", prefix,
                      entries[i].prefix);
            return false;
        }
    }
    entries[count] = {prefix, n, &handler};
    count = count + 1;
    return true;
}

void CommandInput::update() {
    if (pendingBytes > 0) {
        if (!port.answer(reinterpret_cast<const uint8_t*>(pending), pendingBytes, nullptr, 0)) {
            return;
        }
        pendingBytes = 0;
    }
    // A held line stays in the buffer, and no byte behind it is read until its part takes it.
    if (held != nullptr) {
        if (!held->ready()) {
            return;
        }
        current = held;
        held = nullptr;
        current->command(line);
        passBytes();
        return;
    }
    if (current != nullptr && current->bytesWanted() > 0) {
        passBytes();
        return;
    }
    // A line is read one byte at a time, so the bytes a part waits for behind it stay in the port
    // until the part has said how many it takes.
    for (size_t i = 0; i < LINE_STEP_BYTES; ++i) {
        uint8_t c = 0;
        if (port.read(&c, 1) == 0) {
            return;
        }
        if (c == '\n') {
            line[lineLength] = '\0';
            dispatch();
            lineLength = 0;
            lineTooLong = false;
            return;
        }
        if (c == '\r') {
            continue;
        }
        if (lineLength + 1 < LINE_BYTES) {
            line[lineLength] = char(c);
            lineLength = lineLength + 1;
        } else {
            lineTooLong = true;
        }
    }
}

void CommandInput::dispatch() {
    if (lineTooLong) {
        DEBUG_LOG("command input: a line longer than %u bytes refused\n", unsigned(LINE_BYTES - 1));
        char reason[REASON_BYTES];
        snprintf(reason, sizeof reason, "the line is longer than %u bytes",
                 unsigned(LINE_BYTES - 1));
        refuse(reason);
        return;
    }
    if (lineLength == 0) {
        return;
    }
    for (size_t i = 0; i < count; ++i) {
        if (strncmp(line, entries[i].prefix, entries[i].prefixBytes) != 0) {
            continue;
        }
        if (!entries[i].handler->ready()) {
            held = entries[i].handler;
            return;
        }
        current = entries[i].handler;
        current->command(line);
        passBytes();
        return;
    }
    DEBUG_LOG("command input: no part takes the line %s\n", line);
    refuse(UNKNOWN);
}

void CommandInput::passBytes() {
    // The count asked for first bounds the loop, whatever the part answers later. PASS_BYTES
    // bounds it as well, so a port that brings a whole chunk at once keeps the pass short.
    const size_t first = current->bytesWanted();
    const size_t limit = first < PASS_BYTES ? first : PASS_BYTES;
    size_t wanted = first;
    for (size_t taken = 0; wanted > 0 && taken < limit;) {
        const size_t room = limit - taken < BYTES_STEP ? limit - taken : BYTES_STEP;
        const size_t k = port.read(bytes, wanted < room ? wanted : room);
        if (k == 0) {
            return;
        }
        current->takeBytes(bytes, k);
        taken += k;
        wanted = current->bytesWanted();
    }
}

void CommandInput::refuse(const char* reason) {
    const size_t word = strcspn(line, " ");
    const int n = snprintf(pending, sizeof pending, "%.*s FAIL %s\n",
                           int(word < WORD_BYTES ? word : WORD_BYTES), line, reason);
    pendingBytes = n <= 0 ? 0 : (size_t(n) < sizeof pending ? size_t(n) : sizeof pending - 1);
    if (port.answer(reinterpret_cast<const uint8_t*>(pending), pendingBytes, nullptr, 0)) {
        pendingBytes = 0;
    }
}

}   // namespace io
