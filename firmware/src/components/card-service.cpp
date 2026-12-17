#include "card-service.h"
#include "core/clock.h"
#include "core/version.h"
#include "logging/debug-log.h"
#include "logging/logger.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/// CRC-32 of IEEE 802.3 with its bits reversed, the checksum Python's zlib.crc32() and the
/// Arcade compute.
constexpr uint32_t CRC_POLYNOMIAL = 0xEDB88320;
constexpr uint32_t CRC_START = 0xFFFFFFFF;
constexpr uint8_t BITS = 8;
constexpr int RADIX_HEX = 16;
constexpr int RADIX_DECIMAL = 10;
constexpr char HELLO[] = "HELLO ";
constexpr char LIST[] = "LIST ";
constexpr char GET[] = "GET ";
constexpr char PUT[] = "PUT ";
constexpr char DATA[] = "DATA ";
constexpr char MOVE[] = "MOVE ";
constexpr char DELETE[] = "DELETE ";
constexpr char RESTART[] = "RESTART";
constexpr char CHECK[] = "CHECK";
constexpr char WHO[] = "card";   // the writer's name in the log
constexpr char GUARDED[] = "the running game uses the path";

constexpr size_t BYTE_VALUES = 256;
constexpr uint32_t LOW_BYTE = 0xFF;

namespace {

/// The CRC-32 of every byte value, so the checksum takes a byte in one step.
struct CrcTable {
    uint32_t entry[BYTE_VALUES];
};

}   // namespace

/// Computes the table bit by bit, at compile time.
static constexpr CrcTable makeCrcTable() {
    CrcTable t{};
    for (size_t v = 0; v < BYTE_VALUES; ++v) {
        uint32_t crc = uint32_t(v);
        for (uint8_t b = 0; b < BITS; ++b) {
            crc = (crc >> 1) ^ (CRC_POLYNOMIAL & (0u - (crc & 1u)));
        }
        t.entry[v] = crc;
    }
    return t;
}

static constexpr CrcTable CRC_TABLE = makeCrcTable();

/// Carries a CRC-32 on over a run of bytes. A checksum starts at CRC_START and ends inverted.
static uint32_t crcUpdate(uint32_t crc, const uint8_t* data, size_t n) {
    for (size_t i = 0; i < n; ++i) {
        crc = CRC_TABLE.entry[(crc ^ data[i]) & LOW_BYTE] ^ (crc >> BITS);
    }
    return crc;
}

/// Gets the CRC-32 of a run of bytes.
static uint32_t crc32(const uint8_t* data, size_t n) {
    return ~crcUpdate(CRC_START, data, n);
}

/// Reads a number that fills a text up to its end or a space.
///
/// @param text  Where the number starts.
/// @param base  10 or 16.
/// @param end   Set to the character after the number.
/// @return      False where no digit stands at the start or the number exceeds 32 bits.
static bool readNumber(const char* text, int base, uint32_t& value, const char*& end) {
    char* after = nullptr;
    const unsigned long v = strtoul(text, &after, base);
    if (after == text || (*after != '\0' && *after != ' ') || v > UINT32_MAX || text[0] == '-') {
        return false;
    }
    value = uint32_t(v);
    end = after;
    return true;
}

/// Gets whether a command starts with a word, and the text behind it.
static bool startsWith(const char* text, const char* word, size_t wordBytes, const char*& rest) {
    if (strncmp(text, word, wordBytes - 1) != 0) {
        return false;
    }
    rest = text + wordBytes - 1;
    return true;
}

void CardService::update() {
    // The look at the resources runs once, before the first command. A failed card has its own
    // warning, so it is left alone.
    if (!startLooked && state == State::LINE && !inFile) {
        startLooked = true;
        if (resourceCount > 0 && !storage.failedCard()) {
            startCheck(false);
            return;
        }
    }
    switch (state) {
    case State::RESTART:
        // The wait lets the answer leave over USB before the restart cuts it off.
        if (elapsedMs(restartUs, RESTART_MS)) {
            restart();
        }
        return;
    case State::ANSWER:
        if (link.answer(reinterpret_cast<const uint8_t*>(pending), pendingBytes, pendingBody,
                        pendingBodyBytes)) {
            state = afterAnswer;
        }
        return;
    case State::WRITING:
        if (!request.ended()) {
            return;
        }
        if (request.status() != FileStatus::SUCCEEDED) {
            fail("the card did not take the chunk");
            return;
        }
        done += uint32_t(chunkBytes);
        heardUs = nowUs();
        if (done == size) {
            inFile = false;
            reply(State::LINE, nullptr, 0, "CARD DONE %lu\n", static_cast<unsigned long>(done));
        } else {
            reply(State::LINE, nullptr, 0, "CARD OK %lu\n", static_cast<unsigned long>(done));
        }
        return;
    case State::DATA:
        receive();
        return;
    case State::READING:
        if (request.ended()) {
            readEnded();
        }
        return;
    case State::SENDING:
        sendRead();
        return;
    case State::SENT:
        if (sent >= total) {
            reply(State::LINE, nullptr, 0, "CARD DONE %lu\n", static_cast<unsigned long>(sent));
            return;
        }
        source.read(sent, chunk, total - sent < CHUNK_BYTES ? total - sent : CHUNK_BYTES, request);
        state = State::READING;
        return;
    case State::LISTING:
        if (request.ended()) {
            pageEnded();
        }
        return;
    case State::ENTRIES:
        answerEntry();
        return;
    case State::ENTRY_SENT:
        pageAt += entryBytes;
        entries = entries + 1;
        nextEntry = nextEntry + 1;
        if (pageAt < pageBytes) {
            state = State::ENTRIES;
            return;
        }
        directory.list(nextEntry, page, sizeof page, request);
        state = State::LISTING;
        return;
    case State::MOVING:
        if (!request.ended()) {
            return;
        }
        if (request.status() == FileStatus::SUCCEEDED) {
            reply(State::LINE, nullptr, 0, "CARD MOVED\n");
        } else {
            reply(State::LINE, nullptr, 0, "CARD FAIL the file does not move\n");
        }
        return;
    case State::DELETING:
        if (!request.ended()) {
            return;
        }
        if (request.status() == FileStatus::SUCCEEDED) {
            reply(State::LINE, nullptr, 0, "CARD DELETED\n");
        } else {
            reply(State::LINE, nullptr, 0, "CARD FAIL the path does not go\n");
        }
        return;
    case State::CHECKING:
        if (request.ended()) {
            checkRead();
        }
        return;
    case State::CHECKED:
        ++checkAt;
        checkNext();
        return;
    case State::LINE:
        if (inFile && elapsedMs(heardUs, QUIET_MS)) {
            fail("no byte for too long");
        }
        return;
    }
}

void CardService::takeBytes(const uint8_t* bytes, size_t n) {
    if (state != State::DATA || n > chunkBytes - chunkGot) {
        DEBUG_LOG("card service: %u bytes refused outside a chunk\n", unsigned(n));
        return;
    }
    memcpy(chunk + chunkGot, bytes, n);
    chunkGot += n;
    heardUs = nowUs();
}

void CardService::receive() {
    if (chunkGot < chunkBytes) {
        if (elapsedMs(heardUs, QUIET_MS)) {
            fail("no byte for too long");
        }
        return;
    }
    // The chunk's bytes are taken before a refusal, so none of them is read as a command.
    if (inGuarded(file.name())) {
        fail(GUARDED);
        return;
    }
    if (crc32(chunk, chunkBytes) != chunkCrc) {
        reply(State::LINE, nullptr, 0, "CARD FAIL checksum\n");
        return;
    }
    // The first chunk replaces what the file held, so a shorter file leaves nothing behind.
    if (done == 0) {
        file.rewrite(chunk, chunkBytes, request);
    } else {
        file.write(done, chunk, chunkBytes, request);
    }
    state = State::WRITING;
}

void CardService::command(const char* line) {
    heardUs = nowUs();
    if (strncmp(line, PREFIX, sizeof PREFIX - 1) != 0) {
        DEBUG_LOG("card service: the line %s refused, it lacks CARD\n", line);
        reply(State::LINE, nullptr, 0, "CARD FAIL unknown command\n");
        return;
    }
    const char* const text = line + sizeof PREFIX - 1;
    const char* rest = nullptr;
    if (startsWith(text, HELLO, sizeof HELLO, rest)) {
        hello(rest);
    } else if (startsWith(text, LIST, sizeof LIST, rest)) {
        list(rest);
    } else if (startsWith(text, GET, sizeof GET, rest)) {
        get(rest);
    } else if (startsWith(text, PUT, sizeof PUT, rest)) {
        put(rest);
    } else if (startsWith(text, DATA, sizeof DATA, rest)) {
        data(rest);
    } else if (startsWith(text, MOVE, sizeof MOVE, rest)) {
        move(rest);
    } else if (startsWith(text, DELETE, sizeof DELETE, rest)) {
        remove(rest);
    } else if (strcmp(text, CHECK) == 0) {
        startCheck(true);
    } else if (strcmp(text, RESTART) == 0) {
        if (inFile) {
            inFile = false;
            DEBUG_LOG("card service: the restart ends the file being received\n");
        }
        restartUs = nowUs();
        reply(State::RESTART, nullptr, 0, "CARD RESTARTING\n");
    } else {
        DEBUG_LOG("card service: the command %s refused, it is unknown\n", text);
        reply(State::LINE, nullptr, 0, "CARD FAIL unknown command\n");
    }
}

void CardService::hello(const char* word) {
    if (storage.failedCard()) {
        reply(State::LINE, nullptr, 0, "CARD HELLO %s FAIL no card answers\n", word);
        return;
    }
    reply(State::LINE, nullptr, 0, "CARD HELLO %s READY %s %s\n", word, FIRMWARE_VERSION,
          FIRMWARE_BUILD);
}

void CardService::guard(const char* directory) {
    keep(guarded, directory);
}

void CardService::guardReplay(const char* path) {
    keep(replay, path);
}

void CardService::keep(char (&to)[FILE_PATH_BYTES], const char* path) {
    const size_t n = path == nullptr ? 0 : strlen(path);
    if (n >= FILE_PATH_BYTES) {
        DEBUG_LOG("card service: the guard of %s refused, the path is too long\n", path);
        to[0] = '\0';
        return;
    }
    memcpy(to, path == nullptr ? "" : path, n + 1);
}

bool CardService::inGuarded(const char* full) const {
    return inPath(full, guarded) || inPath(full, replay);
}

bool CardService::inPath(const char* full, const char* guardedPath) {
    const size_t g = strlen(guardedPath);
    if (g == 0) {
        return false;
    }
    const size_t n = strlen(full);
    // The path is the directory or lies inside it.
    if (n >= g && strncmp(full, guardedPath, g) == 0 && (full[g] == '\0' || full[g] == '/')) {
        DEBUG_LOG("card service: %s refused, the running game uses it\n", full);
        return true;
    }
    // The path is a directory that holds the guarded one. The root holds every directory.
    if (g > n && strncmp(guardedPath, full, n) == 0 &&
        (guardedPath[n] == '/' || full[n - 1] == '/')) {
        DEBUG_LOG("card service: %s refused, it holds the running game's directory\n", full);
        return true;
    }
    return false;
}

bool CardService::takePath(const char* text, size_t length, char (&to)[FILE_PATH_BYTES]) {
    if (length >= FILE_PATH_BYTES) {
        DEBUG_LOG("card service: a path of %u bytes refused\n", unsigned(length));
        reply(State::LINE, nullptr, 0, "CARD FAIL the path is longer than %u bytes\n",
              unsigned(FILE_PATH_BYTES - 1));
        return false;
    }
    memcpy(to, text, length);
    to[length] = '\0';
    if (length == 0 || to[0] != '/' || strstr(to, "..") != nullptr) {
        DEBUG_LOG("card service: the path %s refused\n", to);
        reply(State::LINE, nullptr, 0, "CARD FAIL the path is no full path on the card\n");
        return false;
    }
    return true;
}

void CardService::list(const char* path) {
    char full[FILE_PATH_BYTES];
    if (!takePath(path, strlen(path), full)) {
        return;
    }
    directory = storage.open(full);
    nextEntry = 0;
    entries = 0;
    directory.list(0, page, sizeof page, request);
    state = State::LISTING;
}

void CardService::pageEnded() {
    if (request.status() != FileStatus::SUCCEEDED) {
        reply(State::LINE, nullptr, 0, "CARD FAIL no such directory\n");
        return;
    }
    pageBytes = request.bytes();
    pageAt = 0;
    if (pageBytes == 0) {
        reply(State::LINE, nullptr, 0, "CARD END %lu\n", static_cast<unsigned long>(entries));
        return;
    }
    state = State::ENTRIES;
}

void CardService::answerEntry() {
    const void* const end = memchr(page + pageAt, '\n', pageBytes - pageAt);
    // The card lists whole lines, so a page without a line break here has run out.
    entryBytes = end != nullptr ? size_t(static_cast<const uint8_t*>(end) - (page + pageAt)) + 1
                                : pageBytes - pageAt;
    reply(State::ENTRY_SENT, page + pageAt, entryBytes, "CARD ENTRY ");
}

void CardService::get(const char* args) {
    // A tab separates the byte to start at, so a path may hold spaces.
    const char* tab = strchr(args, '\t');
    uint32_t from = 0;
    const char* end = nullptr;
    if (tab != nullptr && (!readNumber(tab + 1, RADIX_DECIMAL, from, end) || *end != '\0')) {
        reply(State::LINE, nullptr, 0, "CARD FAIL GET takes a path and the byte to start at\n");
        return;
    }
    char full[FILE_PATH_BYTES];
    if (!takePath(args, tab != nullptr ? size_t(tab - args) : strlen(args), full)) {
        return;
    }
    source = storage.open(full);
    total = 0;
    sent = from;
    sizeSent = false;
    source.read(from, chunk, CHUNK_BYTES, request);
    state = State::READING;
}

void CardService::readEnded() {
    if (request.status() != FileStatus::SUCCEEDED) {
        reply(State::LINE, nullptr, 0, "CARD FAIL the card did not give the file\n");
        return;
    }
    const bool first = !sizeSent;
    if (first) {
        // The size the first read found holds for the whole answer, so a file that grows
        // meanwhile, as the log does, is sent as it stood. A start past the end starts at it.
        total = request.fileSize();
        sizeSent = true;
        sent = sent < total ? sent : total;
    }
    const size_t got = request.bytes();
    chunkBytes = got < total - sent ? got : total - sent;
    readAt = 0;
    readCrcAt = SIZE_MAX;
    if (chunkBytes == 0) {
        // An empty file, a start at the end, or a file that shrank meanwhile ends the answer with
        // what was sent.
        if (first && sent < total) {
            reply(State::LINE, nullptr, 0, "CARD FAIL the card did not give the file\n");
            return;
        }
        total = sent;
        if (first) {
            reply(State::SENT, nullptr, 0, "CARD SIZE %lu\n", static_cast<unsigned long>(total));
        } else {
            state = State::SENT;
        }
        return;
    }
    if (first) {
        reply(State::SENDING, nullptr, 0, "CARD SIZE %lu\n", static_cast<unsigned long>(total));
        if (state != State::SENDING) {
            return;
        }
    }
    state = State::SENDING;
    sendRead();
}

void CardService::sendRead() {
    for (size_t sends = 0; readAt < chunkBytes; ++sends) {
        if (sends == SENDS_PER_PASS) {
            return;
        }
        const size_t n = chunkBytes - readAt < SEND_BYTES ? chunkBytes - readAt : SEND_BYTES;
        // The checksum of a chunk that waits for room is computed once.
        if (readCrcAt != readAt) {
            readCrc = crc32(chunk + readAt, n);
            readCrcAt = readAt;
        }
        char line[DATA_LINE_BYTES];
        const int length =
            snprintf(line, sizeof line, "CARD DATA %u %08lx %lu\n", unsigned(n),
                     static_cast<unsigned long>(readCrc), static_cast<unsigned long>(sent));
        if (!link.answer(reinterpret_cast<const uint8_t*>(line), size_t(length), chunk + readAt,
                         n)) {
            return;
        }
        readAt += n;
        sent += uint32_t(n);
    }
    state = State::SENT;
}

void CardService::put(const char* args) {
    const char* space = strrchr(args, ' ');
    uint32_t bytes = 0;
    const char* end = nullptr;
    if (space == nullptr || !readNumber(space + 1, RADIX_DECIMAL, bytes, end) || *end != '\0') {
        fail("PUT takes a path and a size");
        return;
    }
    char full[FILE_PATH_BYTES];
    inFile = false;
    if (!takePath(args, size_t(space - args), full)) {
        return;
    }
    if (inGuarded(full)) {
        fail(GUARDED);
        return;
    }
    file = storage.openWriter(full);
    inFile = true;
    size = bytes;
    done = 0;
    heardUs = nowUs();
    if (size == 0) {
        // An empty file needs no chunk. The rewrite of nothing empties it.
        chunkBytes = 0;
        file.rewrite(chunk, 0, request);
        state = State::WRITING;
        return;
    }
    reply(State::LINE, nullptr, 0, "CARD OPEN\n");
}

void CardService::data(const char* args) {
    uint32_t bytes = 0;
    uint32_t crc = 0;
    const char* end = nullptr;
    if (!inFile) {
        reply(State::LINE, nullptr, 0, "CARD FAIL no file is being received\n");
        return;
    }
    if (!readNumber(args, RADIX_DECIMAL, bytes, end) || *end != ' ' ||
        !readNumber(end + 1, RADIX_HEX, crc, end) || *end != '\0') {
        fail("DATA takes a size and a checksum");
        return;
    }
    if (bytes == 0 || bytes > CHUNK_BYTES || bytes > size - done) {
        fail("the chunk is empty, too large or runs past the file");
        return;
    }
    chunkBytes = bytes;
    chunkGot = 0;
    chunkCrc = crc;
    state = State::DATA;
}

void CardService::move(const char* args) {
    const char* tab = strchr(args, '\t');
    if (tab == nullptr || strchr(tab + 1, '\t') != nullptr) {
        reply(State::LINE, nullptr, 0, "CARD FAIL MOVE takes two full paths\n");
        return;
    }
    char from[FILE_PATH_BYTES];
    if (!takePath(args, size_t(tab - args), from) ||
        !takePath(tab + 1, strlen(tab + 1), moveTarget)) {
        return;
    }
    if (inGuarded(from) || inGuarded(moveTarget)) {
        reply(State::LINE, nullptr, 0, "CARD FAIL %s\n", GUARDED);
        return;
    }
    file = storage.openWriter(from);
    file.moveTo(moveTarget, request);
    state = State::MOVING;
}

void CardService::remove(const char* path) {
    char full[FILE_PATH_BYTES];
    if (!takePath(path, strlen(path), full)) {
        return;
    }
    if (inGuarded(full)) {
        reply(State::LINE, nullptr, 0, "CARD FAIL %s\n", GUARDED);
        return;
    }
    if (strcmp(full, "/") == 0) {
        reply(State::LINE, nullptr, 0, "CARD FAIL the root stays\n");
        return;
    }
    file = storage.openWriter(full);
    file.remove(request);
    state = State::DELETING;
}

void CardService::fail(const char* reason) {
    inFile = false;
    size = 0;
    done = 0;
    reply(State::LINE, nullptr, 0, "CARD FAIL %s\n", reason);
}

void CardService::reply(State next, const uint8_t* body, size_t bodyBytes, const char* format,
                        ...) {
    va_list args;
    va_start(args, format);
    const int n = vsnprintf(pending, sizeof pending, format, args);
    va_end(args);
    pendingBytes = n <= 0 ? 0 : (size_t(n) < sizeof pending ? size_t(n) : sizeof pending - 1);
    pendingBody = body;
    pendingBodyBytes = bodyBytes;
    if (link.answer(reinterpret_cast<const uint8_t*>(pending), pendingBytes, body, bodyBytes)) {
        state = next;
        return;
    }
    afterAnswer = next;
    state = State::ANSWER;
}

void CardService::startCheck(bool whole) {
    wholeCheck = whole;
    checkAt = 0;
    faulty = 0;
    firstFaulty = nullptr;
    checkNext();
}

void CardService::checkNext() {
    if (checkAt >= resourceCount) {
        if (wholeCheck) {
            reply(State::LINE, nullptr, 0, "CARD END %u\n", unsigned(resourceCount));
            return;
        }
        if (faulty > 0) {
            logWarning(WHO, "%u resources missing or of another size, first %s", unsigned(faulty),
                       firstFaulty);
        }
        state = State::LINE;
        return;
    }
    source = storage.open(resources[checkAt].path);
    hashed = 0;
    runningCrc = CRC_START;
    // The size comes with any read, so the look at the start reads a single byte.
    source.read(0, chunk, wholeCheck ? CHUNK_BYTES : 1, request);
    state = State::CHECKING;
}

void CardService::checkRead() {
    const CardResource& r = resources[checkAt];
    const uint32_t bytes = request.status() == FileStatus::SUCCEEDED ? request.fileSize() : 0;
    // No resource is empty, so a size of 0 is a missing file.
    if (bytes == 0) {
        judge("MISSING");
        return;
    }
    if (r.seed) {
        judge("OK");
        return;
    }
    if (bytes != r.bytes) {
        judge("OUTDATED");
        return;
    }
    if (!wholeCheck) {
        judge("OK");
        return;
    }
    const size_t got = request.bytes();
    if (got == 0) {
        judge("OUTDATED");
        return;
    }
    runningCrc = crcUpdate(runningCrc, chunk, got);
    hashed += uint32_t(got);
    if (hashed < bytes) {
        const uint32_t left = bytes - hashed;
        source.read(hashed, chunk, left < CHUNK_BYTES ? left : CHUNK_BYTES, request);
        return;
    }
    judge(~runningCrc == r.crc ? "OK" : "OUTDATED");
}

void CardService::judge(const char* verdict) {
    const char* path = resources[checkAt].path;
    if (wholeCheck) {
        reply(State::CHECKED, nullptr, 0, "CARD RESOURCE %s %s\n", verdict, path);
        return;
    }
    if (strcmp(verdict, "OK") != 0) {
        if (firstFaulty == nullptr) {
            firstFaulty = path;
        }
        ++faulty;
    }
    ++checkAt;
    checkNext();
}
