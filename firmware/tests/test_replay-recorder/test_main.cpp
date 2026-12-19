// Tests on the computer the replay recorder on a fake card in memory. The test plays the host,
// which hands the recorder a game's start, its events, phases and scores, the game, which hands it
// balls and modes, and the storage task, and moves the clock itself.
//
//   name        a title becomes a replay's name in lowercase letters and hyphens, and a title that
//               leaves none takes the game's id
//   number      a replay's number reads from its file name, and every other name is refused
//   file        a game's replay holds the header, every event, phase, score, ball and mode with
//               its time, and the closing lines with the length, as replay.run.json beside this
//               file holds it
//   setup       the header names the picked choices and the settings' values, and a setup that
//               finds no room is refused
//   schema      every field, driver event, record, phase and outcome the recorder writes is one the
//               replay schema names, and the schema names every driver event type
//   time       the time counts from the game's start beyond the clock's wrap, and an event stamped
//               late keeps its place
//   lost        entries that find the buffer full are counted and stand as one lost record
//   limit       a replay that reaches its limit ends with a limit record and its closing lines
//   listing     the next replay's number follows the highest number in the folder, across games
//   prune       a game's start leaves the newest replays in the folder, the new one among them
//   no-card     without a card no game is recorded
//   switch      with replays turned off no game is recorded, and turned on again the next is
//   guard       the card service guards the replay from the game's start to its stop
//   early       a game that starts before the folder is listed is recorded once it is, with the
//               entries before counted as lost, and one that stops before leaves no replay
//   next-game   a game that starts while the last is recorded closes the last replay
//   listener    a listener hears the replay's opening with the size after its header, each entry
//               the file holds after that, a lost record and a limit record among them, and its
//               end with the length, and the recorder tells the game's time and flushes on demand
//
// Run: pio test -e computer, which runs in CI as well.

#include "core/clock.h"
#include "core/event-names.h"
#include "core/event-queue.h"
#include "core/json.h"
#include "drivers/storage-service.h"
#include "game/game.h"
#include "host/replay-recorder.h"
#include <Arduino.h>
#include <algorithm>
#include <cstring>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <unity.h>
#include <vector>

constexpr uint32_t PASSES = 64;               // more passes than any step of a test needs
constexpr uint32_t SECOND_US = 1100000;       // a little more than the appender's write period
constexpr size_t SMALL_BUFFER_BYTES = 1024;   // a buffer that a few entries fill
constexpr uint32_t FILL_STEP = 128;           // entries appended between two passes when filling
constexpr uint32_t FILL_MAX = 1000000;        // more entries than a replay takes to its limit

constexpr char FOLDER[] = "/replays/";

// The fake card keeps its files in memory. Each file is a string. Each slot names the file it
// holds. A directory is every path above a file.
struct FakeCard : CardFiles {
    std::map<std::string, std::string> files;
    std::string slotPath[SLOTS];
    bool present = true;

    bool mount() override { return present; }
    bool remount() override { return present; }
    uint32_t failedTransfers() const override { return 0; }
    uint32_t errorCode() const override { return 0; }
    bool open(uint8_t slot, const char* path, bool writes) override {
        if (files.count(path) == 0) {
            if (!writes) {
                return false;
            }
            files[path] = "";
        }
        slotPath[slot] = path;
        return true;
    }
    void close(uint8_t) override {}
    uint32_t size(uint8_t slot) override { return uint32_t(files[slotPath[slot]].size()); }
    bool read(uint8_t slot, uint32_t at, uint8_t* to, size_t n, size_t& got) override {
        const std::string& f = files[slotPath[slot]];
        got = at >= f.size() ? 0 : std::min(n, f.size() - at);
        f.copy(reinterpret_cast<char*>(to), got, at);
        return true;
    }
    bool write(uint8_t slot, uint32_t at, const uint8_t* data, size_t n) override {
        std::string& f = files[slotPath[slot]];
        if (f.size() < at + n) {
            f.resize(at + n);
        }
        f.replace(at, n, reinterpret_cast<const char*>(data), n);
        return true;
    }
    bool cut(uint8_t slot, uint32_t bytes) override {
        files[slotPath[slot]].resize(bytes);
        return true;
    }
    bool commit(uint8_t) override { return true; }

    bool list(const char* path, uint32_t first, uint8_t* to, size_t n, size_t& got) override {
        std::string dir = path;
        if (dir.back() != '/') {
            dir += '/';
        }
        std::vector<std::string> lines;
        std::set<std::string> dirs;
        for (const auto& [name, content] : files) {
            if (name.rfind(dir, 0) != 0) {
                continue;
            }
            const std::string rest = name.substr(dir.size());
            const size_t slash = rest.find('/');
            if (slash == std::string::npos) {
                lines.push_back("F " + std::to_string(content.size()) + " " + rest + "\n");
            } else if (dirs.insert(rest.substr(0, slash)).second) {
                lines.push_back("D 0 " + rest.substr(0, slash) + "\n");
            }
        }
        got = 0;
        if (lines.empty() && dir != "/") {
            return false;
        }
        for (size_t i = first; i < lines.size(); ++i) {
            if (got + lines[i].size() > n) {
                break;
            }
            lines[i].copy(reinterpret_cast<char*>(to) + got, lines[i].size());
            got += lines[i].size();
        }
        return true;
    }

    bool move(const char* from, const char* to) override {
        if (files.count(from) == 0) {
            return false;
        }
        files[to] = files[from];
        files.erase(from);
        return true;
    }

    bool remove(const char* path) override { return files.erase(path) > 0; }

    // Gets the names of the files in the replays' folder.
    std::set<std::string> replays() const {
        std::set<std::string> names;
        for (const auto& entry : files) {
            if (entry.first.rfind(FOLDER, 0) == 0) {
                names.insert(entry.first.substr(sizeof FOLDER - 1));
            }
        }
        return names;
    }
};

struct TestService : StorageService {
    explicit TestService(FakeCard& card) : StorageService(card) {}
    ~TestService() = default;

    void serveAll() {
        while (serveNext()) {
        }
    }
};

// A game with a title and an id, which the recorder reads and nothing else.
class TestGame : public Game {
public:
    TestGame(const char* id, const char* title) : gameId(id), gameTitle(title) {}

    const char* id() const override { return gameId; }
    const char* title() const override { return gameTitle; }
    uint8_t players() const override { return 1; }
    int64_t score(uint8_t) const override { return 0; }
    void start(Machine&) override {}
    void play() override {}
    void end() override {}
    void stop() override {}
    void event(const PinballEvent&) override {}
    void update(uint32_t) override {}
    bool done() const override { return false; }

private:
    const char* gameId;
    const char* gameTitle;
};

// A game with an option of two choices, a setting with options and a number setting, with the
// second choice picked, the setting at its second option and the number at 5.
class SetupGame : public TestGame {
public:
    SetupGame() : TestGame("race", "Race") {}

    uint8_t optionCount() const override { return 1; }
    bool option(uint8_t i, GameOption& out) const override {
        out = {"play", "PLAY", 2, 0};
        return i == 0;
    }
    bool choice(uint8_t option, uint8_t c, GameChoice& out) const override {
        static constexpr const char* NAMES[] = {"classic", "race"};
        if (option != 0 || c >= 2) {
            return false;
        }
        out = {NAMES[c], NAMES[c], nullptr};
        return true;
    }
    uint8_t pick(uint8_t) const override { return 1; }

    uint8_t settingCount() const override { return 2; }
    bool setting(uint8_t i, GameSetting& out) const override {
        static constexpr const char* LEVELS[] = {"easy", "hard"};
        if (i == 0) {
            out = {"level", "Level", 0, 1, 0, LEVELS};
        } else {
            out = {"balls", "Balls", 1, 5, 3, nullptr};
        }
        return i < 2;
    }
    int32_t settingValue(uint8_t i) const override { return i == 0 ? 1 : 5; }
};

static uint8_t replayBuffer[ReplayRecorder::BUFFER_BYTES];
static uint8_t smallBuffer[SMALL_BUFFER_BYTES];
static char configText[ReplayRecorder::CONFIG_BYTES];

static bool replaysOn = true;
static std::string configYaml;
static std::vector<std::string> guards;   // every path the recorder guarded, "-" for none

static bool enabled() {
    return replaysOn;
}

static bool writeConfig(char* out, size_t room, size_t& bytes) {
    if (configYaml.size() > room) {
        return false;
    }
    configYaml.copy(out, configYaml.size());
    bytes = configYaml.size();
    return true;
}

static void guard(const char* path) {
    guards.push_back(path == nullptr ? "-" : path);
}

static const ReplayRecorder::Links LINKS = {"1.0 debug abc1234", enabled, writeConfig, guard};

// A card with its files, the storage task and the recorder.
struct Rig {
    FakeCard card;
    TestService storage{card};
    ReplayRecorder recorder;

    explicit Rig(uint8_t* buffer = replayBuffer, size_t bytes = sizeof replayBuffer)
        : recorder(storage, buffer, bytes, configText, sizeof configText, LINKS) {
        replaysOn = true;
        configYaml = "";
        guards.clear();
        GPT2_CNT = 0;
    }

    // Ends the requests still waiting, which the recorder's requests would otherwise wait for
    // when they go.
    ~Rig() { storage.serveAll(); }

    // Mounts the card and lists the folder.
    void begin() {
        storage.mount();
        recorder.begin();
        settle();
    }

    // Runs one pass of the main loop and the storage task.
    void step() {
        recorder.update();
        storage.serveAll();
    }

    // Runs passes until the recorder and the card have nothing left to do.
    void settle() {
        for (uint32_t i = 0; i < PASSES; ++i) {
            step();
        }
    }

    // Lets the time run past the appender's write period, so every entry reaches the card.
    void drain() {
        for (uint32_t i = 0; i < 2; ++i) {
            GPT2_CNT = GPT2_CNT + SECOND_US;
            settle();
        }
    }

    // Hands the recorder a driver event stamped now.
    void event(DriverEventType type, uint8_t source, uint32_t payload) {
        recorder.dispatched({GPT2_CNT, type, source, payload});
    }

    // Gets a file's content, empty where the card lacks it.
    std::string file(const std::string& path) const {
        const auto found = card.files.find(path);
        return found == card.files.end() ? std::string() : found->second;
    }
};

// Puts replays with the numbers from first to last into the folder.
static void putReplays(FakeCard& card, const char* name, uint32_t first, uint32_t last) {
    for (uint32_t n = first; n <= last; ++n) {
        char path[64];
        snprintf(path, sizeof path, "%s%s-%06u.run.json", FOLDER, name, unsigned(n));
        card.files[path] = "{}";
    }
}

// Counts the times a text holds a part.
static size_t count(const std::string& text, const std::string& part) {
    size_t n = 0;
    for (size_t at = text.find(part); at != std::string::npos; at = text.find(part, at + 1)) {
        n = n + 1;
    }
    return n;
}

// Gets a file by its path from this test's folder, with the carriage returns a Windows checkout
// puts into the line ends taken out. Gets an empty text where the file is missing.
static std::string besideTest(const std::string& path) {
    std::string name = __FILE__;
    name = name.substr(0, name.find_last_of("/\\") + 1) + path;
    std::ifstream in(name, std::ios::binary);
    std::ostringstream text;
    text << in.rdbuf();
    std::string out = text.str();
    out.erase(std::remove(out.begin(), out.end(), '\r'), out.end());
    return out;
}

// Gets whether a JSON list holds a text.
static bool holds(JsonArrayConst list, const char* text) {
    for (JsonVariantConst item : list) {
        if (item.is<const char*>() && strcmp(item.as<const char*>(), text) == 0) {
            return true;
        }
    }
    return false;
}

void setUp() {}
void tearDown() {}

static void testName() {
    char out[ReplayRecorder::NAME_CHARS + 1];
    TEST_ASSERT_TRUE(ReplayRecorder::name("Star Hunt II", "star-hunt", out, sizeof out));
    TEST_ASSERT_EQUAL_STRING("star-hunt-ii", out);
    TEST_ASSERT_TRUE(ReplayRecorder::name("\xc3\x9c"
                                          "ber-B\xc3\xa4llchen!",
                                          "x", out, sizeof out));
    TEST_ASSERT_EQUAL_STRING("ueber-baellchen", out);
    TEST_ASSERT_TRUE(ReplayRecorder::name("Gro\xc3\x9f \xc3\x96l", "x", out, sizeof out));
    TEST_ASSERT_EQUAL_STRING("gross-oel", out);
    TEST_ASSERT_TRUE(ReplayRecorder::name("  --  ", "free-play", out, sizeof out));
    TEST_ASSERT_EQUAL_STRING("free-play", out);
    // The name keeps its first characters, and the hyphen at the cut goes.
    TEST_ASSERT_TRUE(
        ReplayRecorder::name("abcdefghij abcdefghij abcdefghi xyz", "x", out, sizeof out));
    TEST_ASSERT_EQUAL_STRING("abcdefghij-abcdefghij-abcdefghi", out);
    TEST_ASSERT_TRUE(
        ReplayRecorder::name("abcdefghijklmnopqrstuvwxyz0123456789", "x", out, sizeof out));
    TEST_ASSERT_EQUAL_size_t(ReplayRecorder::NAME_CHARS, strlen(out));

    TEST_ASSERT_FALSE(ReplayRecorder::name("!!", "--", out, sizeof out));
    TEST_ASSERT_FALSE(ReplayRecorder::name("Star Hunt", "star-hunt", out, 8));
}

static void testNumber() {
    uint32_t n = 0;
    TEST_ASSERT_TRUE(ReplayRecorder::number("free-play-000042.run.json", n));
    TEST_ASSERT_EQUAL_UINT32(42, n);
    TEST_ASSERT_TRUE(ReplayRecorder::number("x-999999.run.json", n));
    TEST_ASSERT_EQUAL_UINT32(999999, n);

    n = 7;
    TEST_ASSERT_FALSE(ReplayRecorder::number("free-play-00042.run.json", n));
    TEST_ASSERT_FALSE(ReplayRecorder::number("free-play-000042.json", n));
    TEST_ASSERT_FALSE(ReplayRecorder::number("free-play000042.run.json", n));
    TEST_ASSERT_FALSE(ReplayRecorder::number("-000042.run.json", n));
    TEST_ASSERT_FALSE(ReplayRecorder::number("free-play-00004x.run.json", n));
    TEST_ASSERT_FALSE(ReplayRecorder::number("notes.txt", n));
    TEST_ASSERT_EQUAL_UINT32(7, n);
}

static void testFile() {
    Rig rig;
    rig.begin();
    configYaml = "host:\n  title: \"a\\b\"\t\r\n";
    const TestGame game("free-play", "Free Play");
    GPT2_CNT = 1000;
    rig.recorder.started(game, 1234, GPT2_CNT);
    rig.recorder.entered(GameHost::Phase::INTRO, GPT2_CNT);
    GPT2_CNT = 1500;
    rig.event(DriverEventType::SOLENOID_HIT, 2, 0);
    GPT2_CNT = 1700;
    rig.recorder.scored(0, 100, GPT2_CNT);
    GPT2_CNT = 1800;
    rig.recorder.entered(GameHost::Phase::PLAY, GPT2_CNT);
    rig.recorder.ballStarted(0, 1);
    GPT2_CNT = 1900;
    rig.recorder.modeChanged("lanes", GameJournal::ModeOutcome::STARTED);
    GPT2_CNT = 2000;
    rig.event(DriverEventType::BALL_DRAINED, 0, 7);
    GPT2_CNT = 2100;
    rig.recorder.modeChanged("lanes", GameJournal::ModeOutcome::COMPLETED);
    GPT2_CNT = 2500;
    rig.recorder.entered(GameHost::Phase::STOPPED, GPT2_CNT);
    TEST_ASSERT_FALSE(rig.recorder.recording());
    rig.drain();

    TEST_ASSERT_EQUAL_STRING("/replays/free-play-000001.run.json", rig.recorder.path());
    const std::string expected = besideTest("replay.run.json");
    TEST_ASSERT_FALSE(expected.empty());
    TEST_ASSERT_EQUAL_STRING(expected.c_str(), rig.file(rig.recorder.path()).c_str());
    TEST_ASSERT_EQUAL_UINT32(2, rig.recorder.nextNumber());
}

// setup: the header names the picked choice of each option and the value of each setting, an
// option's name for a setting with options, and setup() refuses a text that finds no room.
static void testSetup() {
    const SetupGame game;
    char text[ReplayRecorder::SETUP_BYTES];
    size_t bytes = 0;
    TEST_ASSERT_TRUE(ReplayRecorder::setup(game, text, sizeof text, bytes));
    const char* expected = R"({"options":{"play":"race"},"settings":{"level":"hard","balls":5}})";
    TEST_ASSERT_EQUAL_STRING(expected, text);
    TEST_ASSERT_EQUAL_UINT32(strlen(expected), bytes);
    TEST_ASSERT_FALSE(ReplayRecorder::setup(game, text, strlen(expected), bytes));

    Rig rig;
    rig.begin();
    GPT2_CNT = 1000;
    rig.recorder.started(game, 7, GPT2_CNT);
    rig.recorder.entered(GameHost::Phase::STOPPED, GPT2_CNT);
    rig.drain();
    JsonDocument run;
    TEST_ASSERT_TRUE(deserializeJson(run, rig.file(rig.recorder.path())) ==
                     DeserializationError::Ok);
    TEST_ASSERT_EQUAL_STRING("race", run["setup"]["options"]["play"].as<const char*>());
    TEST_ASSERT_EQUAL_STRING("hard", run["setup"]["settings"]["level"].as<const char*>());
    TEST_ASSERT_EQUAL_INT32(5, run["setup"]["settings"]["balls"].as<int32_t>());
}

static void testConfigEnd() {
    Rig rig;
    rig.begin();
    // A longer config of an earlier game and bytes no game wrote stand behind the text.
    memset(configText, 'x', sizeof configText);
    configYaml = "host:\n  muted: false\n";
    const TestGame game("free-play", "Free Play");
    GPT2_CNT = 1000;
    rig.recorder.started(game, 1234, GPT2_CNT);
    GPT2_CNT = 1500;
    rig.recorder.entered(GameHost::Phase::STOPPED, GPT2_CNT);
    rig.drain();
    JsonDocument run;
    TEST_ASSERT_TRUE(deserializeJson(run, rig.file(rig.recorder.path())) ==
                     DeserializationError::Ok);
    TEST_ASSERT_EQUAL_STRING(configYaml.c_str(), run["config"].as<const char*>());
}

static void testSchema() {
    JsonDocument schema;
    TEST_ASSERT_TRUE(deserializeJson(schema, besideTest("../../src/host/replay.schema.json")) ==
                     DeserializationError::Ok);
    JsonObjectConst defs = schema["$defs"];
    JsonArrayConst types = defs["driverEvent"]["properties"]["type"]["enum"];
    TEST_ASSERT_EQUAL_UINT32(DRIVER_EVENT_NAME_COUNT, types.size());
    for (size_t i = 0; i < DRIVER_EVENT_NAME_COUNT; ++i) {
        TEST_ASSERT_EQUAL_STRING(DRIVER_EVENT_NAMES[i], types[i].as<const char*>());
    }

    Rig rig;
    rig.begin();
    const TestGame game("free-play", "Free Play");
    rig.recorder.started(game, 1, GPT2_CNT);
    const GameHost::Phase phases[] = {GameHost::Phase::INTRO, GameHost::Phase::PLAY,
                                      GameHost::Phase::POST_GAME};
    for (const GameHost::Phase phase : phases) {
        GPT2_CNT = GPT2_CNT + 100;
        rig.recorder.entered(phase, GPT2_CNT);
        rig.recorder.scored(1, 5, GPT2_CNT);
    }
    rig.recorder.ballStarted(1, 2);
    const GameJournal::ModeOutcome outcomes[] = {GameJournal::ModeOutcome::STARTED,
                                                 GameJournal::ModeOutcome::COMPLETED,
                                                 GameJournal::ModeOutcome::FAILED};
    for (const GameJournal::ModeOutcome outcome : outcomes) {
        rig.recorder.modeChanged("lanes", outcome);
    }
    for (size_t i = 0; i < DRIVER_EVENT_NAME_COUNT; ++i) {
        rig.event(DriverEventType(i), 0, 0);
    }
    rig.recorder.entered(GameHost::Phase::STOPPED, GPT2_CNT);
    rig.drain();
    JsonDocument replay;
    TEST_ASSERT_TRUE(deserializeJson(replay, rig.file(rig.recorder.path())) ==
                     DeserializationError::Ok);

    // The header holds the fields the schema requires, in their order.
    JsonArrayConst required = schema["required"];
    size_t field = 0;
    for (JsonPairConst pair : replay.as<JsonObjectConst>()) {
        TEST_ASSERT_EQUAL_STRING(required[field].as<const char*>(), pair.key().c_str());
        field = field + 1;
    }
    TEST_ASSERT_EQUAL_UINT32(required.size(), field);

    // Each record and each phase the recorder writes is one the schema names.
    size_t records = 0;
    for (JsonObjectConst entry : replay["events"].as<JsonArrayConst>()) {
        if (!entry["record"].is<const char*>()) {
            TEST_ASSERT_TRUE(holds(types, entry["type"]));
            continue;
        }
        bool named = false;
        for (JsonObjectConst kind : defs["record"]["oneOf"].as<JsonArrayConst>()) {
            JsonObjectConst properties = kind["properties"];
            if (strcmp(properties["record"]["const"], entry["record"]) != 0) {
                continue;
            }
            named = true;
            if (entry["phase"].is<const char*>()) {
                TEST_ASSERT_TRUE(holds(properties["phase"]["enum"], entry["phase"]));
            }
            if (entry["outcome"].is<const char*>()) {
                TEST_ASSERT_TRUE(holds(properties["outcome"]["enum"], entry["outcome"]));
            }
        }
        TEST_ASSERT_TRUE(named);
        records = records + 1;
    }
    TEST_ASSERT_EQUAL_UINT32(11, records);
}

static void testTime() {
    Rig rig;
    rig.begin();
    const TestGame game("free-play", "Free Play");
    // The game starts shortly before the clock wraps.
    const uint32_t start = 0xFFFFF000u;
    GPT2_CNT = start;
    rig.recorder.started(game, 1, GPT2_CNT);
    GPT2_CNT = start + 0x1800u;
    rig.event(DriverEventType::SOLENOID_HIT, 0, 0);
    // An event stamped before the last one keeps its place, and one stamped before the start
    // counts at 0.
    rig.recorder.dispatched({start + 0x1000u, DriverEventType::SOLENOID_HIT, 1, 0});
    rig.recorder.dispatched({start - 0x100u, DriverEventType::SOLENOID_HIT, 2, 0});
    rig.recorder.entered(GameHost::Phase::STOPPED, GPT2_CNT);
    rig.drain();
    const std::string first = rig.file(rig.recorder.path());
    TEST_ASSERT_TRUE(first.find("{\"at\":6144,\"type\":\"solenoidHit\",\"source\":0") !=
                     std::string::npos);
    TEST_ASSERT_TRUE(first.find("{\"at\":4096,\"type\":\"solenoidHit\",\"source\":1") !=
                     std::string::npos);
    TEST_ASSERT_TRUE(first.find("{\"at\":0,\"type\":\"solenoidHit\",\"source\":2") !=
                     std::string::npos);

    // A quiet game longer than the clock's wrap counts its whole length.
    GPT2_CNT = 0;
    rig.recorder.started(game, 1, GPT2_CNT);
    constexpr uint32_t QUIET_STEP_US = 1000000000;   // a step the clock takes between passes
    constexpr uint32_t QUIET_STEPS = 5;              // 5000 s, past the wrap at 4295 s
    for (uint32_t i = 0; i < QUIET_STEPS; ++i) {
        GPT2_CNT = GPT2_CNT + QUIET_STEP_US;
        rig.step();
    }
    rig.recorder.entered(GameHost::Phase::STOPPED, GPT2_CNT);
    rig.drain();
    TEST_ASSERT_TRUE(rig.file(rig.recorder.path()).find("\"lengthUs\": 5000000000\n") !=
                     std::string::npos);
}

static void testLost() {
    Rig rig(smallBuffer, sizeof smallBuffer);
    rig.begin();
    const TestGame game("free-play", "Free Play");
    rig.recorder.started(game, 1, GPT2_CNT);
    // No pass runs, so the buffer fills.
    constexpr uint32_t EVENTS = 30;   // more entries than the small buffer holds
    for (uint32_t i = 0; i < EVENTS; ++i) {
        GPT2_CNT = GPT2_CNT + 10;
        rig.event(DriverEventType::SOLENOID_HIT, 0, i);
    }
    const uint32_t lost = rig.recorder.lostEntries();
    TEST_ASSERT_GREATER_THAN_UINT32(0, lost);
    TEST_ASSERT_LESS_THAN_UINT32(EVENTS, lost);
    rig.drain();
    rig.event(DriverEventType::SOLENOID_HIT, 0, EVENTS);
    rig.recorder.entered(GameHost::Phase::STOPPED, GPT2_CNT);
    rig.drain();

    const std::string text = rig.file(rig.recorder.path());
    char record[64];
    snprintf(record, sizeof record, "\"record\":\"lost\",\"count\":%u}", unsigned(lost));
    TEST_ASSERT_EQUAL_size_t(1, count(text, "\"record\":\"lost\""));
    TEST_ASSERT_EQUAL_size_t(1, count(text, record));
    TEST_ASSERT_EQUAL_size_t(EVENTS - lost + 1, count(text, "\"type\":\"solenoidHit\""));
    // The lost record stands right before the event that fit again.
    char again[96];
    snprintf(again, sizeof again, "\"count\":%u},\n    {\"at\":", unsigned(lost));
    const size_t at = text.find(again);
    TEST_ASSERT_TRUE(at != std::string::npos);
    TEST_ASSERT_TRUE(text.find("\"payload\":30},\n", at) != std::string::npos);
    TEST_ASSERT_TRUE(text.find("\"phase\":\"stopped\"}\n  ],\n  \"lengthUs\": ") !=
                     std::string::npos);
}

static void testLimit() {
    Rig rig;
    rig.begin();
    const TestGame game("free-play", "Free Play");
    rig.recorder.started(game, 1, GPT2_CNT);
    uint32_t added = 0;
    while (rig.recorder.recording() && added < FILL_MAX) {
        GPT2_CNT = GPT2_CNT + 10;
        rig.event(DriverEventType::SOLENOID_HIT, 1, added);
        added = added + 1;
        if (added % FILL_STEP == 0) {
            rig.step();
        }
    }
    TEST_ASSERT_FALSE(rig.recorder.recording());
    rig.drain();

    const std::string text = rig.file(rig.recorder.path());
    TEST_ASSERT_LESS_OR_EQUAL_size_t(ReplayRecorder::FILE_LIMIT_BYTES, text.size());
    TEST_ASSERT_EQUAL_UINT32(0, rig.recorder.lostEntries());
    const size_t limit = text.rfind(",\"record\":\"limit\"}\n  ],\n  \"lengthUs\": ");
    TEST_ASSERT_TRUE(limit != std::string::npos);
    TEST_ASSERT_EQUAL_CHAR('\n', text.back());
    TEST_ASSERT_EQUAL_size_t(added - 1, count(text, "\"type\":\"solenoidHit\""));
}

static void testListing() {
    Rig rig;
    putReplays(rig.card, "star-hunt", 40, 41);
    putReplays(rig.card, "free-play", 7, 7);
    rig.card.files["/replays/notes.txt"] = "";
    rig.card.files["/replays/star-hunt-000900.json"] = "";
    rig.begin();
    TEST_ASSERT_TRUE(rig.recorder.ready());
    TEST_ASSERT_EQUAL_UINT32(42, rig.recorder.nextNumber());

    const TestGame game("free-play", "Free Play");
    rig.recorder.started(game, 1, GPT2_CNT);
    rig.recorder.entered(GameHost::Phase::STOPPED, GPT2_CNT);
    rig.drain();
    TEST_ASSERT_EQUAL_STRING("/replays/free-play-000042.run.json", rig.recorder.path());
    TEST_ASSERT_EQUAL_UINT32(43, rig.recorder.nextNumber());

    // A card without the folder starts at 1, and the first replay makes the folder.
    Rig fresh;
    fresh.begin();
    TEST_ASSERT_TRUE(fresh.recorder.ready());
    TEST_ASSERT_EQUAL_UINT32(1, fresh.recorder.nextNumber());
}

static void testPrune() {
    Rig rig;
    putReplays(rig.card, "old", 1, ReplayRecorder::KEEP + 1);
    rig.card.files["/replays/notes.txt"] = "";
    rig.begin();
    TEST_ASSERT_EQUAL_UINT32(ReplayRecorder::KEEP + 2, rig.recorder.nextNumber());
    // The listing removes nothing before a game starts.
    TEST_ASSERT_EQUAL_size_t(ReplayRecorder::KEEP + 2, rig.card.replays().size());

    const TestGame game("free-play", "Free Play");
    rig.recorder.started(game, 1, GPT2_CNT);
    rig.settle();
    rig.recorder.entered(GameHost::Phase::STOPPED, GPT2_CNT);
    rig.drain();

    const std::set<std::string> names = rig.card.replays();
    TEST_ASSERT_EQUAL_size_t(ReplayRecorder::KEEP + 1, names.size());
    TEST_ASSERT_EQUAL_size_t(0, names.count("old-000001.run.json"));
    TEST_ASSERT_EQUAL_size_t(0, names.count("old-000002.run.json"));
    TEST_ASSERT_EQUAL_size_t(1, names.count("old-000003.run.json"));
    TEST_ASSERT_EQUAL_size_t(1, names.count("notes.txt"));
    TEST_ASSERT_EQUAL_size_t(1, names.count("free-play-000102.run.json"));
}

static void testNoCard() {
    Rig rig;
    rig.card.present = false;
    rig.begin();
    TEST_ASSERT_FALSE(rig.recorder.ready());

    const TestGame game("free-play", "Free Play");
    rig.recorder.started(game, 1, GPT2_CNT);
    TEST_ASSERT_FALSE(rig.recorder.recording());
    rig.drain();
    TEST_ASSERT_TRUE(rig.card.files.empty());
    TEST_ASSERT_TRUE(guards.empty());
}

static void testSwitch() {
    Rig rig;
    rig.begin();
    replaysOn = false;
    const TestGame game("free-play", "Free Play");
    rig.recorder.started(game, 1, GPT2_CNT);
    TEST_ASSERT_FALSE(rig.recorder.recording());
    rig.recorder.entered(GameHost::Phase::STOPPED, GPT2_CNT);
    rig.drain();
    TEST_ASSERT_TRUE(rig.card.replays().empty());

    replaysOn = true;
    rig.recorder.started(game, 1, GPT2_CNT);
    TEST_ASSERT_TRUE(rig.recorder.recording());
    rig.recorder.entered(GameHost::Phase::STOPPED, GPT2_CNT);
    rig.drain();
    TEST_ASSERT_EQUAL_size_t(1, rig.card.replays().count("free-play-000001.run.json"));
}

static void testGuard() {
    Rig rig;
    rig.begin();
    const TestGame game("free-play", "Free Play");
    rig.recorder.started(game, 1, GPT2_CNT);
    TEST_ASSERT_EQUAL_size_t(1, guards.size());
    TEST_ASSERT_EQUAL_STRING("/replays/free-play-000001.run.json", guards[0].c_str());
    rig.recorder.entered(GameHost::Phase::PLAY, GPT2_CNT);
    TEST_ASSERT_EQUAL_size_t(1, guards.size());
    rig.recorder.entered(GameHost::Phase::STOPPED, GPT2_CNT);
    TEST_ASSERT_EQUAL_size_t(2, guards.size());
    TEST_ASSERT_EQUAL_STRING("-", guards[1].c_str());
}

static void testEarly() {
    Rig rig;
    putReplays(rig.card, "old", 4, 4);
    rig.storage.mount();
    rig.recorder.begin();
    const TestGame game("free-play", "Free Play");
    rig.recorder.started(game, 9, GPT2_CNT);
    rig.recorder.entered(GameHost::Phase::INTRO, GPT2_CNT);
    TEST_ASSERT_FALSE(rig.recorder.recording());
    GPT2_CNT = GPT2_CNT + 100;
    rig.event(DriverEventType::SOLENOID_HIT, 0, 0);
    rig.recorder.scored(0, 10, GPT2_CNT);
    rig.recorder.ballStarted(0, 1);
    rig.recorder.modeChanged("lanes", GameJournal::ModeOutcome::STARTED);
    GPT2_CNT = GPT2_CNT + 100;
    rig.recorder.entered(GameHost::Phase::PLAY, GPT2_CNT);
    rig.settle();
    TEST_ASSERT_TRUE(rig.recorder.ready());
    TEST_ASSERT_TRUE(rig.recorder.recording());
    rig.event(DriverEventType::BALL_DRAINED, 0, 0);
    rig.recorder.entered(GameHost::Phase::STOPPED, GPT2_CNT);
    rig.drain();
    const std::string text = rig.file("/replays/free-play-000005.run.json");
    TEST_ASSERT_TRUE(text.find("\"seed\": 9,\n") != std::string::npos);
    TEST_ASSERT_TRUE(text.find("\"events\": [\n"
                               "    {\"at\":200,\"record\":\"lost\",\"count\":4},\n"
                               "    {\"at\":200,\"record\":\"phase\",\"phase\":\"play\"},\n"
                               "    {\"at\":200,\"type\":\"ballDrained\"") != std::string::npos);

    // A game that stops before the listing has ended leaves no replay.
    Rig quick;
    quick.storage.mount();
    quick.recorder.begin();
    quick.recorder.started(game, 1, GPT2_CNT);
    quick.recorder.entered(GameHost::Phase::INTRO, GPT2_CNT);
    quick.recorder.entered(GameHost::Phase::STOPPED, GPT2_CNT);
    quick.drain();
    TEST_ASSERT_TRUE(quick.recorder.ready());
    TEST_ASSERT_FALSE(quick.recorder.recording());
    TEST_ASSERT_TRUE(quick.card.replays().empty());
}

static void testNextGame() {
    Rig rig;
    rig.begin();
    const TestGame first("free-play", "Free Play");
    const TestGame second("star-hunt", "Star Hunt");
    rig.recorder.started(first, 1, GPT2_CNT);
    rig.settle();
    GPT2_CNT = GPT2_CNT + 300;
    rig.recorder.started(second, 2, GPT2_CNT);
    TEST_ASSERT_TRUE(rig.recorder.recording());
    GPT2_CNT = GPT2_CNT + 200;
    rig.recorder.entered(GameHost::Phase::STOPPED, GPT2_CNT);
    rig.drain();

    const std::string closed = rig.file("/replays/free-play-000001.run.json");
    TEST_ASSERT_TRUE(closed.size() > 0);
    TEST_ASSERT_TRUE(closed.find("\n  ],\n  \"lengthUs\": 300\n}\n") != std::string::npos);
    TEST_ASSERT_EQUAL_size_t(1, count(closed, "\"lengthUs\""));
    const std::string next = rig.file("/replays/star-hunt-000002.run.json");
    TEST_ASSERT_TRUE(next.find("\"game\": \"star-hunt\"") != std::string::npos);
    TEST_ASSERT_TRUE(next.find("\"lengthUs\": 200\n}\n") != std::string::npos);
}

// Keeps what a listener hears, the file's text rebuilt from it beside.
struct TestListener : ReplayListener {
    std::vector<std::string> paths;
    std::vector<uint32_t> sizes;
    std::vector<std::string> entries;
    std::vector<uint64_t> lengths;

    void opened(const char* path, uint32_t bytes) override {
        paths.emplace_back(path);
        sizes.push_back(bytes);
    }
    void added(const char* entry, size_t n) override {
        TEST_ASSERT_TRUE(memchr(entry, '\n', n) == nullptr);
        entries.emplace_back(entry, n);
    }
    void closed(uint64_t lengthUs) override { lengths.push_back(lengthUs); }

    // Gets the entries as the file holds them behind the header.
    std::string asFile() const {
        std::string out;
        for (size_t i = 0; i < entries.size(); ++i) {
            out += (i > 0 ? ",\n    " : "    ") + entries[i];
        }
        return out;
    }
};

static void testListener() {
    Rig rig(smallBuffer, sizeof smallBuffer);
    TestListener heard;
    rig.recorder.listen(&heard);
    rig.begin();
    const TestGame game("free-play", "Free Play");
    TEST_ASSERT_EQUAL_UINT64(0, rig.recorder.gameUs());
    GPT2_CNT = 1000;
    rig.recorder.started(game, 9, GPT2_CNT);
    TEST_ASSERT_EQUAL_size_t(1, heard.paths.size());
    TEST_ASSERT_EQUAL_STRING(rig.recorder.path(), heard.paths[0].c_str());
    TEST_ASSERT_EQUAL_UINT32(rig.recorder.fileBytes(), heard.sizes[0]);
    GPT2_CNT = 1250;
    TEST_ASSERT_EQUAL_UINT64(250, rig.recorder.gameUs());

    // flush() writes the header within a pass, before a second has passed.
    rig.recorder.flush();
    rig.settle();
    TEST_ASSERT_EQUAL_size_t(heard.sizes[0], rig.file(rig.recorder.path()).size());

    // The buffer fills without a pass, so entries go lost, and the one that fits again brings
    // the lost record along.
    constexpr uint32_t EVENTS = 30;   // more entries than the small buffer holds
    for (uint32_t i = 0; i < EVENTS; ++i) {
        GPT2_CNT = GPT2_CNT + 10;
        rig.event(DriverEventType::SOLENOID_HIT, 0, i);
    }
    TEST_ASSERT_GREATER_THAN_UINT32(0, rig.recorder.lostEntries());
    rig.drain();
    rig.event(DriverEventType::SOLENOID_HIT, 0, EVENTS);
    rig.recorder.scored(0, 40, GPT2_CNT);
    GPT2_CNT = GPT2_CNT + 100;
    rig.recorder.entered(GameHost::Phase::STOPPED, GPT2_CNT);
    const uint64_t lengthUs = GPT2_CNT - 1000;
    rig.drain();

    const std::string text = rig.file(rig.recorder.path());
    TEST_ASSERT_EQUAL_size_t(1, count(heard.asFile(), "\"record\":\"lost\""));
    const std::string closing = "\n  ],\n  \"lengthUs\": " + std::to_string(lengthUs) + "\n}\n";
    TEST_ASSERT_EQUAL_STRING(text.c_str(),
                             (text.substr(0, heard.sizes[0]) + heard.asFile() + closing).c_str());
    TEST_ASSERT_EQUAL_size_t(1, heard.lengths.size());
    TEST_ASSERT_EQUAL_UINT64(lengthUs, heard.lengths[0]);
    TEST_ASSERT_EQUAL_UINT64(0, rig.recorder.gameUs());

    // A replay that reaches its limit ends with the limit record the listener hears as well.
    Rig full;
    TestListener limited;
    full.recorder.listen(&limited);
    full.begin();
    full.recorder.started(game, 1, GPT2_CNT);
    uint32_t added = 0;
    while (full.recorder.recording() && added < FILL_MAX) {
        GPT2_CNT = GPT2_CNT + 10;
        full.event(DriverEventType::SOLENOID_HIT, 1, added);
        added = added + 1;
        if (added % FILL_STEP == 0) {
            full.step();
        }
    }
    TEST_ASSERT_FALSE(full.recorder.recording());
    const std::string last = limited.entries.back();
    const std::string limitRecord = ",\"record\":\"limit\"}";
    TEST_ASSERT_TRUE(
        last.size() > limitRecord.size() &&
        last.compare(last.size() - limitRecord.size(), limitRecord.size(), limitRecord) == 0);
    TEST_ASSERT_EQUAL_size_t(1, limited.lengths.size());

    // Without a listener the recorder records as before.
    rig.recorder.listen(nullptr);
    rig.recorder.started(game, 2, GPT2_CNT);
    rig.event(DriverEventType::SOLENOID_HIT, 0, 0);
    TEST_ASSERT_EQUAL_size_t(1, heard.paths.size());
    TEST_ASSERT_TRUE(rig.recorder.recording());
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(testName);
    RUN_TEST(testNumber);
    RUN_TEST(testFile);
    RUN_TEST(testSetup);
    RUN_TEST(testConfigEnd);
    RUN_TEST(testSchema);
    RUN_TEST(testTime);
    RUN_TEST(testLost);
    RUN_TEST(testLimit);
    RUN_TEST(testListing);
    RUN_TEST(testPrune);
    RUN_TEST(testNoCard);
    RUN_TEST(testSwitch);
    RUN_TEST(testGuard);
    RUN_TEST(testEarly);
    RUN_TEST(testNextGame);
    RUN_TEST(testListener);
    return UNITY_END();
}
