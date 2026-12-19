// Tests on the computer the replay watch, which lets a computer follow the running game, over the
// replay recorder on a fake card in memory and a fake USB port that keeps every line. The test
// plays the host, which hands the recorder a game's start, its events and phases, and the computer,
// which sends the commands and fetches the replay's first bytes from the card.
//
//   idle        "REPLAY WATCH" while no replay is written answers "REPLAY IDLE"
//   follow      the file's first bytes that "REPLAY FILE" names and the entries that follow as
//               lines make up the replay the card holds at the game's end, which "REPLAY END" ends
//               with its length
//   next-game   a game that starts while the computer watches begins with its "REPLAY FILE"
//   time        "REPLAY TIME" tells the game's time four times a second while a game is recorded
//   stop        "REPLAY STOP" ends the lines, and a game recorded after it sends none
//   full-port   lines that wait for a full port leave in their order once it takes them again
//   overflow    a queue that overflows drops its lines and starts the computer over with a fresh
//               "REPLAY FILE", from which the replay again adds up
//   unknown     any other command answers "REPLAY FAIL unknown command"
//
// Run: pio test -e computer, which runs in CI as well.

#include "core/clock.h"
#include "drivers/storage-service.h"
#include "game/game.h"
#include "host/replay-recorder.h"
#include "host/replay-watch.h"
#include "io/command-input.h"
#include <Arduino.h>
#include <algorithm>
#include <cstring>
#include <map>
#include <set>
#include <string>
#include <unity.h>
#include <vector>

constexpr uint32_t PASSES = 64;             // more passes than any step of a test needs
constexpr uint32_t SECOND_US = 1100000;     // a little more than the appender's write period
constexpr uint32_t QUARTER_US = 250000;     // the watch's period of the game's time
constexpr size_t SMALL_QUEUE_BYTES = 256;   // a queue that a few lines fill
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

// The USB port as the computer sees it: every answer is kept, split into its lines. A full port
// refuses every answer.
struct FakePort : io::CommandPort {
    std::vector<std::string> lines;
    bool full = false;

    size_t read(uint8_t*, size_t) override { return 0; }
    bool answer(const uint8_t* head, size_t headBytes, const uint8_t*, size_t) override {
        if (full) {
            return false;
        }
        const std::string text(reinterpret_cast<const char*>(head), headBytes);
        TEST_ASSERT_EQUAL_CHAR('\n', text.back());
        size_t at = 0;
        for (size_t end = text.find('\n'); end != std::string::npos; end = text.find('\n', at)) {
            lines.push_back(text.substr(at, end - at));
            at = end + 1;
        }
        return true;
    }

    // Gets the lines sent since the last call and forgets them.
    std::vector<std::string> take() {
        std::vector<std::string> out;
        out.swap(lines);
        return out;
    }
};

static uint8_t replayBuffer[ReplayRecorder::BUFFER_BYTES];
static char configText[ReplayRecorder::CONFIG_BYTES];
static uint8_t queueBuffer[ReplayWatch::QUEUE_BYTES];

static const ReplayRecorder::Links LINKS = {"1.0 debug abc1234", nullptr, nullptr, nullptr};

// A card with its files, the storage task, the recorder and the watch on the port.
struct Rig {
    FakeCard card;
    TestService storage{card};
    ReplayRecorder recorder;
    FakePort port;
    ReplayWatch watch;
    TestGame game{"free-play", "Free Play"};

    explicit Rig(size_t queueBytes = sizeof queueBuffer)
        : recorder(storage, replayBuffer, sizeof replayBuffer, configText, sizeof configText,
                   LINKS),
          watch(recorder, port, queueBuffer, queueBytes) {
        GPT2_CNT = 0;
        storage.mount();
        recorder.begin();
        settle();
    }

    ~Rig() { storage.serveAll(); }

    // Runs one pass of the main loop and the storage task.
    void step() {
        recorder.update();
        watch.update();
        storage.serveAll();
    }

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

    // Hands the recorder a driver event stamped now, a little later than the one before.
    void event(uint32_t payload) {
        GPT2_CNT = GPT2_CNT + 10;
        recorder.dispatched({GPT2_CNT, DriverEventType::SOLENOID_HIT, 1, payload});
    }

    std::string file(const std::string& path) const {
        const auto found = card.files.find(path);
        return found == card.files.end() ? std::string() : found->second;
    }
};

// Gets whether a text starts with a part.
static bool startsWith(const std::string& text, const std::string& part) {
    return text.compare(0, part.size(), part) == 0;
}

// The replay as the computer puts it together: the file's first bytes, then each entry.
struct Followed {
    std::string path;
    std::string text;
    bool entries = false;   // an entry stands behind the file's bytes
    bool ended = false;
    uint64_t lengthUs = 0;

    // Takes a line from the watch. "REPLAY FILE" fetches the named bytes from the card.
    void take(const std::string& line, const Rig& rig) {
        if (startsWith(line, "REPLAY FILE ")) {
            const std::string rest = line.substr(sizeof "REPLAY FILE " - 1);
            const size_t space = rest.rfind(' ');
            path = rest.substr(0, space);
            const size_t bytes = std::stoul(rest.substr(space + 1));
            const std::string file = rig.file(path);
            TEST_ASSERT_TRUE(file.size() >= bytes);
            text = file.substr(0, bytes);
            // The bytes end with the header or with an entry.
            entries = text.back() == '}';
            ended = false;
        } else if (startsWith(line, "REPLAY ENTRY ")) {
            text += (entries ? ",\n    " : "    ") + line.substr(sizeof "REPLAY ENTRY " - 1);
            entries = true;
        } else if (startsWith(line, "REPLAY END ")) {
            lengthUs = std::stoull(line.substr(sizeof "REPLAY END " - 1));
            text += "\n  ],\n  \"lengthUs\": " + std::to_string(lengthUs) + "\n}\n";
            ended = true;
        }
    }
};

// Counts the lines that start with a part.
static size_t starting(const std::vector<std::string>& lines, const std::string& part) {
    return size_t(std::count_if(lines.begin(), lines.end(),
                                [&](const std::string& l) { return startsWith(l, part); }));
}

void setUp() {}
void tearDown() {}

static void testIdle() {
    Rig rig;
    rig.watch.command("REPLAY WATCH");
    rig.step();
    const std::vector<std::string> lines = rig.port.take();
    TEST_ASSERT_EQUAL_size_t(1, lines.size());
    TEST_ASSERT_EQUAL_STRING("REPLAY IDLE", lines[0].c_str());
    TEST_ASSERT_TRUE(rig.watch.watching());
}

static void testFollow() {
    Rig rig;
    rig.recorder.started(rig.game, 5, GPT2_CNT);
    rig.recorder.entered(GameHost::Phase::INTRO, GPT2_CNT);
    for (uint32_t i = 0; i < 20; ++i) {
        rig.event(i);
    }
    rig.settle();
    // The computer joins in the middle of the game, before the entries are on the card.
    rig.watch.command("REPLAY WATCH");
    rig.step();
    std::vector<std::string> lines = rig.port.take();
    TEST_ASSERT_EQUAL_size_t(1, starting(lines, "REPLAY FILE /replays/free-play-000001.run.json "));
    // The file holds the named bytes within a pass, without waiting for a second.
    rig.settle();
    Followed followed;
    for (const std::string& l : lines) {
        followed.take(l, rig);
    }
    for (uint32_t i = 20; i < 40; ++i) {
        rig.event(i);
        if (i % 7 == 0) {
            rig.step();
        }
    }
    rig.recorder.entered(GameHost::Phase::PLAY, GPT2_CNT);
    rig.recorder.scored(0, 1200, GPT2_CNT);
    rig.recorder.modeChanged("lanes", GameJournal::ModeOutcome::STARTED);
    GPT2_CNT = GPT2_CNT + 500;
    rig.recorder.entered(GameHost::Phase::STOPPED, GPT2_CNT);
    rig.drain();
    lines = rig.port.take();
    for (const std::string& l : lines) {
        followed.take(l, rig);
    }
    TEST_ASSERT_EQUAL_size_t(24, starting(lines, "REPLAY ENTRY {\"at\":"));
    TEST_ASSERT_EQUAL_STRING("REPLAY END ",
                             lines.back().substr(0, sizeof "REPLAY END " - 1).c_str());
    TEST_ASSERT_TRUE(followed.ended);
    TEST_ASSERT_EQUAL_STRING(rig.file(rig.recorder.path()).c_str(), followed.text.c_str());
    // The first bytes hold the header with the game's setup.
    TEST_ASSERT_TRUE(followed.text.find("\"setup\": {\"options\":{},\"settings\":{}}") !=
                     std::string::npos);
}

static void testNextGame() {
    Rig rig;
    rig.watch.command("REPLAY WATCH");
    rig.step();
    rig.port.take();
    Followed followed;
    rig.recorder.started(rig.game, 1, GPT2_CNT);
    rig.step();
    rig.settle();
    std::vector<std::string> lines = rig.port.take();
    TEST_ASSERT_TRUE(startsWith(lines.at(0), "REPLAY FILE /replays/free-play-000001.run.json "));
    for (const std::string& l : lines) {
        followed.take(l, rig);
    }
    rig.event(1);
    const TestGame second("star-hunt", "Star Hunt");
    GPT2_CNT = GPT2_CNT + 100;
    // The second game closes the first one's replay.
    rig.recorder.started(second, 2, GPT2_CNT);
    rig.step();
    lines = rig.port.take();
    const std::vector<std::string> words = {"REPLAY ENTRY ", "REPLAY END ", "REPLAY FILE "};
    size_t word = 0;
    for (const std::string& l : lines) {
        if (word < words.size() && startsWith(l, words[word])) {
            word = word + 1;
        }
    }
    TEST_ASSERT_EQUAL_size_t(words.size(), word);
    TEST_ASSERT_EQUAL_size_t(1, starting(lines, "REPLAY FILE /replays/star-hunt-000002.run.json "));
}

static void testTime() {
    Rig rig;
    rig.recorder.started(rig.game, 1, GPT2_CNT);
    const uint32_t startUs = GPT2_CNT;
    rig.watch.command("REPLAY WATCH");
    rig.step();
    std::vector<std::string> lines = rig.port.take();
    TEST_ASSERT_EQUAL_size_t(1, starting(lines, "REPLAY TIME "));
    // No second time line comes within the period.
    GPT2_CNT = GPT2_CNT + QUARTER_US - 1000;
    rig.step();
    TEST_ASSERT_EQUAL_size_t(0, starting(rig.port.take(), "REPLAY TIME "));
    GPT2_CNT = GPT2_CNT + 2000;
    rig.step();
    lines = rig.port.take();
    TEST_ASSERT_EQUAL_size_t(1, lines.size());
    TEST_ASSERT_EQUAL_STRING(("REPLAY TIME " + std::to_string(GPT2_CNT - startUs)).c_str(),
                             lines[0].c_str());
    // A stopped game tells no time.
    rig.recorder.entered(GameHost::Phase::STOPPED, GPT2_CNT);
    rig.step();
    rig.port.take();
    GPT2_CNT = GPT2_CNT + SECOND_US;
    rig.step();
    TEST_ASSERT_EQUAL_size_t(0, rig.port.take().size());
}

static void testStop() {
    Rig rig;
    rig.recorder.started(rig.game, 1, GPT2_CNT);
    rig.watch.command("REPLAY WATCH");
    rig.step();
    rig.port.take();
    rig.watch.command("REPLAY STOP");
    TEST_ASSERT_FALSE(rig.watch.watching());
    rig.event(1);
    rig.recorder.entered(GameHost::Phase::STOPPED, GPT2_CNT);
    rig.recorder.started(rig.game, 2, GPT2_CNT);
    rig.drain();
    TEST_ASSERT_EQUAL_size_t(0, rig.port.take().size());
}

static void testFullPort() {
    Rig rig;
    rig.recorder.started(rig.game, 1, GPT2_CNT);
    rig.watch.command("REPLAY WATCH");
    rig.step();
    rig.settle();
    Followed followed;
    for (const std::string& l : rig.port.take()) {
        followed.take(l, rig);
    }
    rig.port.full = true;
    for (uint32_t i = 0; i < 10; ++i) {
        rig.event(i);
        rig.step();
    }
    TEST_ASSERT_EQUAL_size_t(0, rig.port.lines.size());
    rig.port.full = false;
    rig.recorder.entered(GameHost::Phase::STOPPED, GPT2_CNT);
    rig.drain();
    const std::vector<std::string> lines = rig.port.take();
    TEST_ASSERT_EQUAL_size_t(0, starting(lines, "REPLAY FILE "));
    for (const std::string& l : lines) {
        followed.take(l, rig);
    }
    TEST_ASSERT_EQUAL_STRING(rig.file(rig.recorder.path()).c_str(), followed.text.c_str());
}

static void testOverflow() {
    Rig rig(SMALL_QUEUE_BYTES);
    rig.recorder.started(rig.game, 1, GPT2_CNT);
    rig.watch.command("REPLAY WATCH");
    rig.step();
    rig.port.take();
    rig.port.full = true;
    for (uint32_t i = 0; i < 20; ++i) {
        rig.event(i);
    }
    rig.port.full = false;
    rig.step();
    std::vector<std::string> lines = rig.port.take();
    TEST_ASSERT_TRUE(startsWith(lines.at(0), "REPLAY FILE "));
    rig.settle();
    Followed followed;
    for (const std::string& l : lines) {
        followed.take(l, rig);
    }
    rig.event(20);
    rig.recorder.entered(GameHost::Phase::STOPPED, GPT2_CNT);
    rig.drain();
    for (const std::string& l : rig.port.take()) {
        followed.take(l, rig);
    }
    TEST_ASSERT_TRUE(followed.ended);
    TEST_ASSERT_EQUAL_STRING(rig.file(rig.recorder.path()).c_str(), followed.text.c_str());
}

static void testUnknown() {
    Rig rig;
    rig.watch.command("REPLAY PLAY");
    const std::vector<std::string> lines = rig.port.take();
    TEST_ASSERT_EQUAL_size_t(1, lines.size());
    TEST_ASSERT_EQUAL_STRING("REPLAY FAIL unknown command", lines[0].c_str());
    TEST_ASSERT_FALSE(rig.watch.watching());
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(testIdle);
    RUN_TEST(testFollow);
    RUN_TEST(testNextGame);
    RUN_TEST(testTime);
    RUN_TEST(testStop);
    RUN_TEST(testFullPort);
    RUN_TEST(testOverflow);
    RUN_TEST(testUnknown);
    return UNITY_END();
}
