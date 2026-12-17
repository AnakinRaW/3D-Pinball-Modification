// The card-service program of docs/firmware/testing.md. It runs the card service on the card in the
// Teensy's socket, with the test playing the computer through a link in memory and the commands
// coming through the command input.
//
//   card  a file of three chunks lands on the card whole, comes back whole, is listed, moves and
//         goes, and no step of the service takes long, a checksum over the largest chunk
//         included
//
// Wiring: none. The card sits in the Teensy's socket. The test leaves its files in
// /tests/card-service/ on the card.

#include <Arduino.h>
#include <FreeRTOS.h>
#include <stdarg.h>
#include <string.h>
#include <task.h>
#include "components/card-service.h"
#include "core/clock.h"
#include "drivers/storage.h"
#include "io/command-input.h"
#include "test-harness.h"

constexpr uint32_t LIMIT_S = 30;
constexpr uint32_t STEP_LIMIT_MS = 5000;   // far longer than the file takes on the card
constexpr uint32_t STEP_MAX_US = 1000;   // a step of the service, a checksum over a chunk included
/// Three chunks of PUT, the last one short.
constexpr size_t FILE_BYTES = 2 * CardService::CHUNK_BYTES + 1000;
constexpr size_t HEADER_BYTES = 64;   // the longest command line
constexpr size_t TEXT = 96;
/// The answers to GET: the file, and a line for its size, each chunk GET sends and the end.
constexpr size_t ANSWER_BYTES =
    FILE_BYTES + (FILE_BYTES / CardService::SEND_BYTES + 3) * HEADER_BYTES;

constexpr char PATH[] = "/tests/card-service/file.bin";
constexpr char MOVED[] = "/tests/card-service/moved.bin";

/// The bytes the computer sends and the answers it gets, then the file's bytes, one after the
/// other in the PSRAM the programs share.
constexpr size_t COMMAND_BYTES = FILE_BYTES + 8 * HEADER_BYTES;
constexpr size_t COMMANDS_AT = test::scratchRoom(ANSWER_BYTES);
constexpr size_t FILE_AT = COMMANDS_AT + test::scratchRoom(COMMAND_BYTES);
static_assert(FILE_AT + FILE_BYTES <= test::SCRATCH_BYTES, "the buffers fit the scratch");
static uint8_t* const answers = test::scratch();
static uint8_t* const commands = test::scratch() + COMMANDS_AT;

/// The computer's side: the bytes it has sent and the answers it got. The object stays in RAM1,
/// whose start-up copies its virtual table pointer in, which RAM2 and the PSRAM do not.
class MemoryLink final : public io::CommandPort, public CardLink {
public:
    size_t read(uint8_t* to, size_t n) override {
        const size_t k = n < length - taken ? n : length - taken;
        memcpy(to, sent + taken, k);
        taken += k;
        return k;
    }

    bool answer(const uint8_t* head, size_t headBytes, const uint8_t* body,
                size_t bodyBytes) override {
        if (got + headBytes + bodyBytes > ANSWER_BYTES) {
            return false;
        }
        memcpy(received + got, head, headBytes);
        got += headBytes;
        if (bodyBytes > 0) {
            memcpy(received + got, body, bodyBytes);
            got += bodyBytes;
        }
        return true;
    }

    /// Adds bytes for the service to take.
    void send(const void* bytes, size_t n) {
        memcpy(sent + length, bytes, n);
        length += n;
    }

    /// Gets whether the answers end in a line that starts with @p start.
    ///
    /// The line is found by its start from the end, since a chunk's bytes before it may hold line
    /// breaks or none.
    bool endsWith(const char* start) const {
        const size_t n = strlen(start);
        if (got <= n || received[got - 1] != '\n') {
            return false;
        }
        for (size_t at = got - n; at-- > 0;) {
            if (memcmp(received + at, start, n) == 0) {
                return memchr(received + at, '\n', got - at) == received + got - 1;
            }
        }
        return false;
    }

    /// Forgets the answers.
    void clear() { got = 0; }

    uint8_t* const received = answers;
    size_t got = 0;

private:
    uint8_t* const sent = commands;
    size_t length = 0;
    size_t taken = 0;
};

static void noRestart() {}

static MemoryLink link;
static io::CommandInput input(link);
DMAMEM static CardService service(link, storage, noRestart);
static uint8_t* const file = test::scratch() + FILE_AT;
static char seen[TEXT];
static uint32_t longestUs = 0;

// Finds a text in the answers from a place on, or gets nullptr.
static const uint8_t* find(size_t from, const char* text) {
    const size_t n = strlen(text);
    for (size_t at = from; at + n <= link.got; ++at) {
        if (memcmp(link.received + at, text, n) == 0) {
            return link.received + at;
        }
    }
    return nullptr;
}

// Gets the CRC-32 of a run of bytes as zlib.crc32() computes it.
static uint32_t crc(const uint8_t* data, size_t n) {
    uint32_t c = 0xFFFFFFFF;
    for (size_t i = 0; i < n; ++i) {
        c ^= data[i];
        for (int b = 0; b < 8; ++b) {
            c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1u)));
        }
    }
    return ~c;
}

// Sends a command line, formatted like printf.
static void command(const char* format, ...) __attribute__((format(printf, 1, 2)));

static void command(const char* format, ...) {
    char line[HEADER_BYTES * 2];
    va_list args;
    va_start(args, format);
    const int n = vsnprintf(line, sizeof line, format, args);
    va_end(args);
    link.send(line, size_t(n));
}

// Runs the service until its answers end in DONE, END, MOVED, DELETED or FAIL, and keeps its
// longest step.
//
// @return  False when they did not within STEP_LIMIT_MS.
static bool run() {
    const uint32_t startMs = millis();
    while (!link.endsWith("CARD DONE") && !link.endsWith("CARD END") &&
           !link.endsWith("CARD MOVED") && !link.endsWith("CARD DELETED") &&
           !link.endsWith("CARD FAIL") && millis() - startMs < STEP_LIMIT_MS) {
        const uint32_t before = nowUs();
        input.update();
        service.update();
        const uint32_t took = nowUs() - before;
        longestUs = took > longestUs ? took : longestUs;
        vTaskDelay(1);
    }
    return !link.endsWith("CARD FAIL") && millis() - startMs < STEP_LIMIT_MS;
}

static void testCard() {
    if (!storage.begin()) {
        test::skip("no card in the socket");
        return;
    }
    if (!input.add(CardService::PREFIX, service)) {
        test::fail("the input refused CARD", "CARD registered");
        return;
    }
    for (size_t i = 0; i < FILE_BYTES; ++i) {
        file[i] = uint8_t(i * 7 + (i >> 8));
    }
    command("CARD PUT %s %u\n", PATH, unsigned(FILE_BYTES));
    for (size_t at = 0; at < FILE_BYTES; at += CardService::CHUNK_BYTES) {
        const size_t k =
            FILE_BYTES - at < CardService::CHUNK_BYTES ? FILE_BYTES - at : CardService::CHUNK_BYTES;
        command("CARD DATA %u %08lx\n", unsigned(k), static_cast<unsigned long>(crc(file + at, k)));
        link.send(file + at, k);
    }
    snprintf(seen, sizeof seen, "CARD DONE %u", unsigned(FILE_BYTES));
    if (!run() || !link.endsWith(seen)) {
        test::fail("no CARD DONE with the file's size", seen);
        return;
    }
    link.clear();
    command("CARD GET %s\n", PATH);
    if (!run()) {
        test::fail("GET did not end in CARD DONE", "CARD DONE");
        return;
    }
    // The answer holds the size line, the chunks GET sends each behind its line, and the end.
    size_t at = 0;
    size_t matched = 0;
    while (matched < FILE_BYTES) {
        const uint8_t* line = find(at, "CARD DATA ");
        const uint8_t* end =
            line != nullptr ? static_cast<const uint8_t*>(memchr(line, '\n', 48)) : nullptr;
        if (end == nullptr) {
            break;
        }
        // The line ends in the chunk's place in the file.
        const uint8_t* place = end;
        while (place > line && place[-1] != ' ') {
            --place;
        }
        if (strtoul(reinterpret_cast<const char*>(place), nullptr, 10) != matched) {
            break;
        }
        const size_t k = FILE_BYTES - matched < CardService::SEND_BYTES ? FILE_BYTES - matched
                                                                        : CardService::SEND_BYTES;
        if (memcmp(end + 1, file + matched, k) != 0) {
            break;
        }
        matched += k;
        at = size_t(end + 1 + k - link.received);
    }
    if (matched != FILE_BYTES) {
        snprintf(seen, sizeof seen, "%u bytes came back whole", unsigned(matched));
        test::fail(seen, "the file sent");
        return;
    }
    link.clear();
    command("CARD LIST /tests/card-service\n");
    snprintf(seen, sizeof seen, "CARD ENTRY F %u file.bin", unsigned(FILE_BYTES));
    if (!run() || find(0, seen) == nullptr) {
        test::fail("no entry for file.bin", seen);
        return;
    }
    link.clear();
    command("CARD MOVE %s\t%s\n", PATH, MOVED);
    if (!run()) {
        test::fail("MOVE did not end in CARD MOVED", "CARD MOVED");
        return;
    }
    link.clear();
    command("CARD DELETE %s\n", MOVED);
    if (!run() || !link.endsWith("CARD DELETED")) {
        test::fail("DELETE did not end in CARD DELETED", "CARD DELETED");
        return;
    }
    Serial.printf("the longest step took %lu us\n", static_cast<unsigned long>(longestUs));
    if (longestUs > STEP_MAX_US) {
        snprintf(seen, sizeof seen, "a step of %lu us", static_cast<unsigned long>(longestUs));
        test::fail(seen, "every step within 1000 us");
        return;
    }
    test::pass();
}

static const Test TESTS[] = {
    {"card-service.card", RunsOn::TEENSY, LIMIT_S, LIMIT_S, testCard, nullptr},
};

extern const Program CARD_SERVICE = {TESTS, sizeof TESTS / sizeof TESTS[0]};
