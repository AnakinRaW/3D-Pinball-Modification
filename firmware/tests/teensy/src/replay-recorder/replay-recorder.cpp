// The replay-recorder program of docs/firmware/testing.md. Its tests record games on the card in
// the socket with the storage driver, play the host's calls themselves and run the recorder like
// the main loop.
//
//   card  a game's replay stands in the folder under the number the listing found, and reads as the
//         format gives it: the header, every entry in order with its time, and the length
//   load  a game that adds a driver event in every pass of the main loop loses none, and its replay
//         holds every event and ends with its closing lines
//
// Wiring: none. The card sits in the Teensy's socket. The tests remove the replays they write.

#include <Arduino.h>
#include <FreeRTOS.h>
#include "core/clock.h"
#include "core/event-queue.h"
#include "core/json.h"
#include "drivers/storage.h"
#include "game/game.h"
#include "host/replay-recorder.h"
#include <new>
#include <stdio.h>
#include <string.h>
#include <task.h>
#include "test-harness.h"

constexpr uint32_t CARD_LIMIT_S = 30;
constexpr uint32_t LOAD_QUICK_MS = 5000;
constexpr uint32_t LOAD_SOAK_MS = 300000;   // testing.md: five minutes
constexpr uint32_t LOAD_QUICK_LIMIT_S = 60;
constexpr uint32_t LOAD_SOAK_LIMIT_S = 600;
constexpr uint32_t LIST_MS = 10000;   // far longer than the listing of a full folder takes
constexpr uint32_t DRAIN_MS = 3000;   // more than twice the appender's write period
constexpr uint32_t STEP_MS = 20;      // between two calls of the card test's game
constexpr uint32_t SEED = 1234;
constexpr uint8_t PLAYER = 0;
constexpr int64_t SCORE = 500;
constexpr uint8_t COIL = 2;
constexpr size_t CARD_ENTRIES = 5;     // the card test's phases, event and score
constexpr size_t READ_BYTES = 16384;   // a piece of a replay read back
constexpr size_t TAIL_BYTES = 64;      // the end of a replay, which holds its closing lines
constexpr size_t CARRY_BYTES = 32;     // more than the longest part counted across two pieces
constexpr char FIRMWARE[] = "test";
constexpr char TYPE_FIELD[] = "\"type\":";
constexpr char LOST_RECORD[] = "\"record\":\"lost\"";
constexpr char CLOSING[] = "\n  ],\n  \"lengthUs\": ";

// A game with a title and an id, which the recorder reads and nothing else.
class TestGame : public Game {
public:
    const char* id() const override { return "test"; }
    const char* title() const override { return "Test"; }
    uint8_t players() const override { return 1; }
    int64_t score(uint8_t) const override { return 0; }
    void start(Machine&) override {}
    void play() override {}
    void end() override {}
    void stop() override {}
    void event(const PinballEvent&) override {}
    void update(uint32_t) override {}
    bool done() const override { return false; }
};

EXTMEM static uint8_t replayBuffer[ReplayRecorder::BUFFER_BYTES];
EXTMEM static char configText[ReplayRecorder::CONFIG_BYTES];
EXTMEM static char text[READ_BYTES + 1];
EXTMEM static char joined[CARRY_BYTES + READ_BYTES + 1];
// The recorder of a test, made in place at its start and gone at its end.
alignas(ReplayRecorder) DMAMEM static uint8_t recorderRoom[sizeof(ReplayRecorder)];
static char seen[160];

static const ReplayRecorder::Links LINKS = {FIRMWARE, nullptr, nullptr, nullptr};

// Runs the recorder like the main loop for ms milliseconds.
static void runFor(ReplayRecorder& recorder, uint32_t ms) {
    const uint32_t t0 = millis();
    while (millis() - t0 < ms) {
        recorder.update();
        vTaskDelay(1);
    }
}

// Mounts the card, makes the recorder and lets it list the folder. Gets nullptr where the test
// cannot run, which it has then reported.
static ReplayRecorder* startRecorder() {
    if (!storage.begin()) {
        test::skip("no card in the socket");
        return nullptr;
    }
    ReplayRecorder* recorder = new (recorderRoom) ReplayRecorder(
        storage, replayBuffer, sizeof replayBuffer, configText, sizeof configText, LINKS);
    recorder->begin();
    const uint32_t t0 = millis();
    while (!recorder->ready() && millis() - t0 < LIST_MS) {
        recorder->update();
        vTaskDelay(1);
    }
    if (!recorder->ready()) {
        test::fail("the listing of /replays did not end", "a listing within ten seconds");
        recorder->~ReplayRecorder();
        return nullptr;
    }
    return recorder;
}

// Lets every entry reach the card, removes the replay and the recorder.
static void endRecorder(ReplayRecorder* recorder) {
    runFor(*recorder, DRAIN_MS);
    FileRequest r;
    storage.openWriter(recorder->path()).remove(r);
    r.wait();
    recorder->~ReplayRecorder();
}

// Reads a piece of a file into text. Gets the bytes read and sets size to the file's size.
static size_t readPiece(const char* path, uint32_t at, size_t n, uint32_t& size) {
    FileRequest r;
    storage.open(path).read(at, text, n, r);
    r.wait();
    text[r.bytes()] = '\0';
    size = r.fileSize();
    return r.bytes();
}

static void testCard() {
    ReplayRecorder* recorder = startRecorder();
    if (recorder == nullptr) {
        return;
    }
    const uint32_t number = recorder->nextNumber();
    const TestGame game;
    const uint32_t start = nowUs();
    recorder->started(game, SEED, start);
    recorder->entered(GameHost::Phase::INTRO, nowUs());
    runFor(*recorder, STEP_MS);
    recorder->entered(GameHost::Phase::PLAY, nowUs());
    runFor(*recorder, STEP_MS);
    recorder->dispatched({nowUs(), DriverEventType::SOLENOID_HIT, COIL, 0});
    runFor(*recorder, STEP_MS);
    recorder->scored(PLAYER, SCORE, nowUs());
    runFor(*recorder, STEP_MS);
    const uint32_t stop = nowUs();
    recorder->entered(GameHost::Phase::STOPPED, stop);
    runFor(*recorder, DRAIN_MS);

    char path[FILE_PATH_BYTES];
    snprintf(path, sizeof path, "%s/test-%06lu%s", ReplayRecorder::FOLDER,
             static_cast<unsigned long>(number), ReplayRecorder::EXTENSION);
    uint32_t size = 0;
    const size_t got = readPiece(path, 0, READ_BYTES, size);
    JsonDocument doc;
    const bool reads = got == size && deserializeJson(doc, text, got) == DeserializationError::Ok;
    JsonArrayConst events = doc["events"];
    const uint64_t length = doc["lengthUs"].as<uint64_t>();
    bool ordered = events.size() == CARD_ENTRIES;
    uint64_t last = 0;
    for (JsonObjectConst e : events) {
        ordered = ordered && e["at"].as<uint64_t>() >= last;
        last = e["at"].as<uint64_t>();
    }
    const bool header = doc["format"] == "pinball-run" && doc["firmware"] == FIRMWARE &&
                        doc["game"] == "test" && doc["seed"] == SEED;
    const bool entries = ordered && events[0]["phase"] == "intro" && events[1]["phase"] == "play" &&
                         events[2]["type"] == "solenoidHit" && events[2]["source"] == COIL &&
                         events[3]["score"] == SCORE && events[4]["phase"] == "stopped" &&
                         length == last && length == uint64_t(stop - start);
    const bool named = strcmp(recorder->path(), path) == 0;
    endRecorder(recorder);
    if (!reads || !header || !entries || !named) {
        snprintf(seen, sizeof seen, "%s, %lu bytes, %s, %u entries, %s",
                 named ? path : "another path", static_cast<unsigned long>(size),
                 reads ? "JSON" : "no JSON", unsigned(events.size()),
                 header ? "its header" : "another header");
        test::fail(seen, "the replay under the next number with its header, five entries in "
                         "order and their length");
        return;
    }
    test::pass();
}

// Counts the times part stands in the text, which ends with the first bytes of a part found at
// the start of the next piece. carry holds those bytes from the piece before.
static uint32_t countIn(const char* piece, size_t n, const char* part, char* carry) {
    const size_t partBytes = strlen(part);
    const size_t carried = strlen(carry);
    memcpy(joined, carry, carried);
    memcpy(joined + carried, piece, n);
    joined[carried + n] = '\0';
    uint32_t found = 0;
    for (const char* at = strstr(joined, part); at != nullptr; at = strstr(at + 1, part)) {
        found = found + 1;
    }
    const size_t keep = carried + n < partBytes - 1 ? carried + n : partBytes - 1;
    memcpy(carry, joined + carried + n - keep, keep);
    carry[keep] = '\0';
    return found;
}

static void testLoad() {
    ReplayRecorder* recorder = startRecorder();
    if (recorder == nullptr) {
        return;
    }
    const TestGame game;
    recorder->started(game, SEED, nowUs());
    recorder->entered(GameHost::Phase::PLAY, nowUs());
    const uint32_t durationMs = test::durationMs(LOAD_QUICK_MS, LOAD_SOAK_MS);
    uint32_t added = 0;
    const uint32_t t0 = millis();
    while (millis() - t0 < durationMs) {
        recorder->dispatched({nowUs(), DriverEventType::SOLENOID_HIT, COIL, added});
        added = added + 1;
        recorder->update();
        vTaskDelay(1);
    }
    recorder->entered(GameHost::Phase::STOPPED, nowUs());
    runFor(*recorder, DRAIN_MS);

    char path[FILE_PATH_BYTES];
    strcpy(path, recorder->path());
    uint32_t size = 0;
    uint32_t at = 0;
    uint32_t types = 0;
    uint32_t lostRecords = 0;
    char typeCarry[sizeof TYPE_FIELD] = "";
    char lostCarry[sizeof LOST_RECORD] = "";
    do {
        const size_t got = readPiece(path, at, READ_BYTES, size);
        if (got == 0) {
            break;
        }
        types = types + countIn(text, got, TYPE_FIELD, typeCarry);
        lostRecords = lostRecords + countIn(text, got, LOST_RECORD, lostCarry);
        at = at + got;
    } while (at < size);
    const uint32_t tail = size > TAIL_BYTES ? size - TAIL_BYTES : 0;
    readPiece(path, tail, TAIL_BYTES, size);
    const bool closed = strstr(text, CLOSING) != nullptr;
    const uint32_t lost = recorder->lostEntries();
    endRecorder(recorder);
    if (lost != 0 || lostRecords != 0 || types != added || !closed || at != size) {
        snprintf(seen, sizeof seen, "%lu events added, %lu in the replay, %lu lost, %s",
                 static_cast<unsigned long>(added), static_cast<unsigned long>(types),
                 static_cast<unsigned long>(lost), closed ? "closed" : "not closed");
        test::fail(seen, "every event in the replay, none lost, the closing lines at its end");
        return;
    }
    test::pass();
}

static const Test TESTS[] = {
    {"replay-recorder.card", RunsOn::TEENSY, CARD_LIMIT_S, CARD_LIMIT_S, testCard, nullptr},
    {"replay-recorder.load", RunsOn::TEENSY, LOAD_QUICK_LIMIT_S, LOAD_SOAK_LIMIT_S, testLoad,
     nullptr},
};

extern const Program REPLAY_RECORDER = {TESTS, sizeof TESTS / sizeof TESTS[0]};
