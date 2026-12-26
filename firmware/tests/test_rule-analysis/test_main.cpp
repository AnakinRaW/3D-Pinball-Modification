// Tests on the computer the rule analysis and the checks by playing, on games planted with one
// finding each, on a card, lamps, a screen and sounds that the computer tests fake.
//
//   clean       a game without a fault gives no warning, and its runs give none either
//   reach       a mode that never starts, a source that never comes, a condition, a done_when and
//               an intro's done_when that never hold, and a done_when that holds at the start
//   unused      a group, a timer, a variable, a setting, a file and a raised event that nothing
//               uses, and a group of modes that holds one mode
//   loops       an event that raises itself without a condition and with one, and a mode that
//               ends as it starts
//   stacking    a mode that takes an event a lower mode needs, two modes of one priority, a lamp
//               a higher mode always covers but no slide of a mode that starts on a picked option,
//               and a shot more modes light than it holds
//   balls       a ball save that never ends and an extra ball every ball
//   shot-marks  a shot more modes light than it holds warns only where that many run together
//   apart       two modes whose starts rule out each other never run together, directly or
//               through the mode whose handler starts one
//   card        a card line whose shot no mode lights, one that explores a mode that never
//               starts and one that names nothing
//   options     an option that changes nothing, unless a line reads it, two choices of one
//               option that play the same game, and a condition on a choice's start value
//   goals       a goal whose condition reads only what nothing changes, and a list of times
//               that no slide shows the time of
//   shared      an option and a setting with scores: shared that change the score, and one
//               that cannot
//   machine-shots  a shot and a group the machine offers raise no warning in a game that
//               leaves them alone, and a shot of the game that takes a machine shot's event does
//   overflow    a run whose events fill the queue reports it once with the first seed
//   ball-limit  a ball that never ends is reported at its time limit with its modes
//   number      a variable that reaches the range of a 64-bit number is reported
//   coverage    the handlers, the modes and the awards that never ran are reported without a seed
//   goal-runs   the runs count the games that reached the goal with the middle of their times,
//               and a goal that no run reached is reported without a seed
//   handler-place  a handler of the interpreter gives the place of its key in the files
//   watch       a watcher of the rules sees the games after a check by playing, not its runs
//   repeat      a run gives the same outcome from its seed, alone or after other runs, and the
//               machine's variables return to their values
//   hit-numbers  the numbers of the bells and the targets that the machine config names decide
//               which of their events come, in the analysis and in the runs
//
// Run: pio test -e computer, which runs in CI as well.

#include "components/file-system.h"
#include "components/lamps.h"
#include "components/rotating-sea-lion.h"
#include "components/screen.h"
#include "components/sounds.h"
#include "components/video-player.h"
#include "game/game-lights.h"
#include "game/machine.h"
#include "analysis/random-play.h"
#include "analysis/rule-analysis.h"
#include "game/rules/interpreter/game-interpreter.h"
#include "game/rules/loader/game-loader.h"
#include "host/file-system-access.h"
#include "host/views/view-files.h"
#include "logging/logger.h"
#include <algorithm>
#include <map>
#include <new>
#include <set>
#include <string>
#include <unity.h>
#include <vector>

constexpr uint32_t US_PER_MS = 1000;
constexpr uint16_t LAMP_LEDS = 1;
constexpr uint16_t RUNS = 20;

// A card in memory. Each file is a string, each slot names its file.
struct FakeCard : CardFiles {
    std::map<std::string, std::string> files;
    std::string slotPath[SLOTS];

    bool mount() override { return true; }
    bool remount() override { return true; }
    uint32_t failedTransfers() const override { return 0; }
    uint32_t errorCode() const override { return 0; }
    bool open(uint8_t slot, const char* path, bool writes) override {
        if (files.count(path) == 0 && !writes) {
            return false;
        }
        slotPath[slot] = path;
        files[path];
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
    bool cut(uint8_t slot, uint32_t size) override {
        files[slotPath[slot]].resize(size);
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
        if (lines.empty()) {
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
};

// The service with the storage task played by the test.
struct TestService : StorageService {
    explicit TestService(FakeCard& card) : StorageService(card) {}
    ~TestService() = default;

    // A request that waits is served at once.
    void pause() override { serveNext(); }

    void serveAll() {
        while (serveNext()) {
        }
    }
};

// A log file whose writes end at once.
struct LogFile : AppendFile {
    std::string content;
    AppendStatus state = AppendStatus::IDLE;

    void write(uint32_t at, const uint8_t* data, size_t n) override {
        content.resize(at);
        content.append(reinterpret_cast<const char*>(data), n);
        state = AppendStatus::SUCCEEDED;
    }
    void rewrite(const uint8_t* data, size_t n) override {
        content.clear();
        write(0, data, n);
    }
    AppendStatus status() const override { return state; }
};

// Writes a problem as "file:line:column: text [entry], also file:line:column", the entry and the
// second place only where it has them.
std::string line(const FileProblem& p) {
    std::string out = std::string(p.file) + ":" + std::to_string(p.line) + ":" +
                      std::to_string(p.column) + ": " + p.text;
    if (p.entry != nullptr) {
        out += std::string(" [") + p.entry + "]";
    }
    if (p.alsoFile != nullptr) {
        out += std::string(", also ") + p.alsoFile + ":" + std::to_string(p.alsoLine) + ":" +
               std::to_string(p.alsoColumn);
    }
    return out;
}

// Keeps every problem as line() writes it.
struct Problems : FileReport {
    std::vector<std::string> seen;

    void found(const FileProblem& p) override { seen.push_back(line(p)); }

    // Gets how many problems hold a text.
    size_t holding(const char* text) const {
        return size_t(std::count_if(seen.begin(), seen.end(), [&](const std::string& s) {
            return s.find(text) != std::string::npos;
        }));
    }

    // Gets the problem that holds a text, or "" for none.
    std::string with(const char* text) const {
        for (const std::string& s : seen) {
            if (s.find(text) != std::string::npos) {
                return s;
            }
        }
        return "";
    }
};

// Keeps every finding of the runs as line() writes it, with its seed, -1 for none.
struct Findings : PlayReport {
    std::vector<std::pair<std::string, int64_t>> seen;

    void found(const FileProblem& p, bool seeded, uint32_t seed) override {
        seen.emplace_back(line(p), seeded ? int64_t(seed) : -1);
    }

    // Gets the finding that holds a text, with its seed, or "" and -2 for none.
    std::pair<std::string, int64_t> with(const char* text) const {
        for (const auto& s : seen) {
            if (s.first.find(text) != std::string::npos) {
                return s;
            }
        }
        return {"", -2};
    }
};

// Moves the clock the games read, with the card serving its requests.
struct TestClock : PlayClock {
    TestService& service;
    explicit TestClock(TestService& service) : service(service) {}
    void pass(uint32_t nowUs) override {
        GPT2_CNT = nowUs;
        fakeMillis = nowUs / US_PER_MS;
        service.serveAll();
    }
};

static FakeCard card;
static TestService service(card);
static FileSystem files(service);
static Display display;
static Screen screen(display);
static AudioDriver audio;
static Sounds sounds(audio, files);
static VideoPlayer player(screen, files, sounds);
static Lighting lighting;
static Lamps lamps(lighting);
static RotatingSeaLion seaLion;
static GameLights lights(lamps);
static Machine machine{screen, sounds, lamps, player, files, seaLion, viewFiles(), &lights};
static LogFile logA;
static LogFile logB;
static uint8_t logBuffer[16384];
static Logger logger(logA, logB, logBuffer, sizeof(logBuffer));
static TestClock testClock(service);

const uint16_t LED_TOP_LANE[] = {0};
const Lamps::LampSettings LAMPS[] = {
    {"top_lane_1", Lamps::Group::PLAYFIELD_LOWER, LED_TOP_LANE, 1},
};

// The loader's rooms, too large for the stack.
static YamlTree::Entry entries[GameLoader::TREE_ENTRIES];
static char treeText[GameLoader::TREE_TEXT_BYTES];
static char fileRoom[GameLoader::FILE_BYTES];
static char textRoom[GameLoader::TEXT_BYTES];
// The machine's shots, which testMachineShots() fills and empties.
static MachineShots machineShots;
static GameLoader loader(files, {entries, treeText, fileRoom, textRoom}, nullptr, &viewFiles(),
                         &lights, &machineShots);
static RuleAnalysis analysis;

using GameFiles = std::map<std::string, std::string>;

// Fills a definition from the game's files on the card.
struct CardSource : GameSource {
    const char* id = "";
    void fill(GameDefinition& d) override {
        Problems report;
        TEST_ASSERT_TRUE_MESSAGE(loader.load(id, d, report),
                                 report.seen.empty() ? id : report.seen[0].c_str());
    }
};

static CardSource source;
alignas(GameInterpreter) static uint8_t gameRoom[sizeof(GameInterpreter)];
static GameInterpreter* game = nullptr;
alignas(RandomPlay) static uint8_t playRoom[sizeof(RandomPlay)];

void setUp() {
    static bool begun = false;
    if (!begun) {
        begun = true;
        logger.begin(LogFileStart{}, LogFileStart{});
        service.mount();
        audio.begin();
        sounds.begin();
        screen.begin();
        player.begin();
        Lamps::Settings groups;
        groups.of(Lamps::Group::PLAYFIELD_LOWER).chain = 0;
        groups.of(Lamps::Group::PLAYFIELD_LOWER).leds = LAMP_LEDS;
        groups.lamps = LAMPS;
        groups.lampCount = sizeof LAMPS / sizeof LAMPS[0];
        Lighting::Settings chains;
        TEST_ASSERT_TRUE(Lamps::chainLeds(groups, chains.leds));
        lighting.configure(chains);
        lamps.configure(groups);
        TEST_ASSERT_TRUE(lighting.begin());
        TEST_ASSERT_TRUE(lamps.begin());
    }
    lamps.clear();
    service.serveAll();
}

void tearDown() {}

// Puts a game onto the card as /games/<id>, checks it and runs the rule analysis over it.
static Problems analyse(const char* id, const GameFiles& gameFiles) {
    if (game != nullptr) {
        game->stop();
        game->~GameInterpreter();
        game = nullptr;
    }
    card.files.clear();
    std::vector<GameFile> list;
    for (const auto& [path, text] : gameFiles) {
        card.files["/games/" + std::string(id) + "/" + path] = text;
        list.push_back(GameFile{path.c_str(), text.c_str()});
    }
    source.id = id;
    game = new (gameRoom) GameInterpreter(id, id, source);
    Problems report;
    TEST_ASSERT_TRUE_MESSAGE(game->check(machine, report),
                             report.seen.empty() ? id : report.seen[0].c_str());
    analysis.analyse(*game, list.data(), list.size(), report);
    FileSystemAccess::use(files, game->id());
    return report;
}

// Plays the game analyse() read last and gives the findings of the runs.
static Findings play(uint16_t runs, uint32_t seed, RandomPlay*& out,
                     const HitNumbers& numbers = HitNumbers{}) {
    out = new (playRoom) RandomPlay(*game, machine, testClock);
    out->hitNumbers(numbers);
    Findings report;
    TEST_ASSERT_EQUAL_UINT16(runs, out->play(runs, seed, report));
    return report;
}

// The planted games, each with the fault its test looks for.
// clean
const GameFiles CLEAN = {
    {"game.yml", "format: 1\ntitle: T\nvariables:\n  score: 0\n"},
    {"modes/base.yml", "priority: 0\nruns: play\non:\n  screen_tapped: score += 10\n"},
};
// never-starts
const GameFiles NEVER_STARTS = {
    {"game.yml", "format: 1\ntitle: T\nvariables:\n  score: 0\n"},
    {"modes/base.yml", "priority: 0\nruns: play\non:\n  screen_tapped: score += 10\n"},
    {"modes/side.yml", "priority: 10\non:\n  screen_held: score += 1\n"},
};
// source
const GameFiles SOURCE = {
    {"game.yml", "format: 1\ntitle: T\nvariables:\n  score: 0\n"},
    {"modes/base.yml", "priority: 0\nruns: play\non:\n  screen_tapped: score += 10\n"},
    {"modes/side.yml",
     "priority: 10\nstart_on: [top_lane_passed:9]\non:\n  screen_held: score += 1\n"},
};
// hit-numbers
const GameFiles THIRD_TARGET = {
    {"game.yml", "format: 1\ntitle: T\nvariables:\n  score: 0\n"},
    {"modes/base.yml", "priority: 0\nruns: play\non:\n  screen_tapped: score += 10\n"},
    {"modes/side.yml", "priority: 10\nstart_on: [target_hit:3]\non:\n  screen_held: score += 1\n"},
};
// condition
const GameFiles CONDITION = {
    {"game.yml", "format: 1\ntitle: T\nvariables:\n  score: 0\n  level: 1\n"},
    {"modes/base.yml", "priority: 0\nruns: play\non:\n  screen_tapped: score += 10\n  "
                       "screen_held{level == 2}: score += 1\n"},
};
// done-never
const GameFiles DONE_NEVER = {
    {"game.yml", "format: 1\ntitle: T\nvariables:\n  score: 0\n  level: 1\n"},
    {"modes/base.yml",
     "priority: 0\nruns: play\non:\n  screen_tapped: score += 10\n  screen_held: score += level\n"},
    {"modes/side.yml", "priority: 10\nstart_on: [play.started]\ndone_when: level == 2\non:\n  "
                       "toggle_switched: score += 1\n"},
};
// done-at-once
const GameFiles DONE_AT_ONCE = {
    {"game.yml", "format: 1\ntitle: T\nvariables:\n  score: 0\n  level: 1\n"},
    {"modes/base.yml",
     "priority: 0\nruns: play\non:\n  screen_tapped: score += 10\n  screen_held: score += level\n"},
    {"modes/side.yml", "priority: 10\nstart_on: [play.started]\ndone_when: level == 1\ntimeout: "
                       "5s\non:\n  toggle_switched: score += 1\n"},
};
// intro
const GameFiles INTRO = {
    {"game.yml",
     "format: 1\ntitle: T\nvariables:\n  score: 0\n  level: 1\nintro:\n  done_when: level == 2\n"},
    {"modes/base.yml",
     "priority: 0\nruns: play\non:\n  screen_tapped: score += 10\n  screen_held: score += level\n"},
};
// unused
const GameFiles UNUSED = {
    {"game.yml", "format: 1\ntitle: T\nvariables:\n  score: 0\n  idle: 5\n  spare: 0\nsettings:\n  "
                 "rounds: {label: Balls, default: 3, min: 1, max: 5}\nshots:\n  lane: {event: "
                 "\"top_lane_passed:1\"}\ngroups:\n  lanes: [lane]\n"},
    {"modes/base.yml", "priority: 0\nruns: play\non:\n  screen_tapped: score += 10\n  screen_held: "
                       "spare += 1\ntimers:\n  clock: 5s\n"},
    {"audio/x.wav", ""},
};
// raised
const GameFiles RAISED = {
    {"game.yml", "format: 1\ntitle: T\nvariables:\n  score: 0\n"},
    {"modes/base.yml",
     "priority: 0\nruns: play\non:\n  screen_tapped: score += 10\n  screen_held: raise lonely\n"},
};
// one-mode-group
const GameFiles ONE_MODE_GROUP = {
    {"game.yml", "format: 1\ntitle: T\nvariables:\n  score: 0\n"},
    {"modes/base.yml", "priority: 0\nruns: play\non:\n  screen_tapped: score += 10\n"},
    {"modes/side.yml", "priority: 10\ngroup: missions\nstart_on: [screen_held]\ntimeout: 5s\non:\n "
                       " toggle_switched: score += 1\n"},
};
// loop
const GameFiles LOOP = {
    {"game.yml", "format: 1\ntitle: T\nvariables:\n  score: 0\n"},
    {"modes/base.yml", "priority: 0\nruns: play\non:\n  screen_tapped: score += 10\n  ping: raise "
                       "ping\n  screen_held: raise ping\n"},
};
// loop-condition
const GameFiles LOOP_CONDITION = {
    {"game.yml", "format: 1\ntitle: T\nvariables:\n  score: 0\n"},
    {"modes/base.yml", "priority: 0\nruns: play\non:\n  screen_tapped: score += 10\n  ping{score < "
                       "100}: [score += 1, raise ping]\n  screen_held: raise ping\n"},
};
// ends-as-starts
const GameFiles ENDS_AS_STARTS = {
    {"game.yml", "format: 1\ntitle: T\nvariables:\n  score: 0\n"},
    {"modes/base.yml", "priority: 0\nruns: play\non:\n  screen_tapped: score += 10\n"},
    {"modes/side.yml", "priority: 10\nstart_on: [screen_held]\non:\n  mode.side.started: stop\n"},
};
// takes
const GameFiles TAKES = {
    {"game.yml", "format: 1\ntitle: T\nvariables:\n  score: 0\n"},
    {"modes/base.yml",
     "priority: 0\nruns: play\non:\n  screen_tapped: score += 10\n  toggle_switched: score += 2\n"},
    {"modes/side.yml", "priority: 10\nstart_on: [screen_held]\ntimeout: 5s\non:\n  "
                       "toggle_switched: {do: score += 1, take: true}\n"},
};
// priority
const GameFiles PRIORITY = {
    {"game.yml", "format: 1\ntitle: T\nvariables:\n  score: 0\n"},
    {"modes/base.yml", "priority: 0\nruns: play\non:\n  screen_tapped: score += 10\n"},
    {"modes/a.yml",
     "priority: 10\nstart_on: [screen_held]\ntimeout: 5s\non:\n  toggle_switched: score += 1\n"},
    {"modes/b.yml",
     "priority: 10\nstart_on: [screen_held]\ntimeout: 5s\non:\n  toggle_switched: score += 2\n"},
};
// lamp
const GameFiles LAMP = {
    {"game.yml", "format: 1\ntitle: T\nvariables:\n  score: 0\n"},
    {"modes/base.yml", "priority: 0\nruns: play\non:\n  screen_tapped: score += 10\n"},
    {"modes/a.yml", "priority: 10\nstart_on: [screen_held]\ntimeout: 5s\nlamps:\n  top_lane_1: "
                    "red\non:\n  toggle_switched: score += 1\n"},
    {"modes/b.yml",
     "priority: 20\nruns: play\nlamps:\n  top_lane_1: blue\non:\n  toggle_switched: score += 2\n"},
};
// picked-slide
const GameFiles PICKED_SLIDE = {
    {"game.yml", "format: 1\ntitle: T\nvariables:\n  score: 0\noptions:\n  play:\n    label: "
                 "GAME\n    choices:\n"
                 "      standard: {label: STANDARD}\n      clock: {label: CLOCK}\n"},
    {"modes/base.yml",
     "priority: 0\nruns: play\nslide: base.yml\non:\n  screen_tapped: score += 10\n"},
    {"modes/clock.yml", "priority: 10\nruns: play\nstart_on:\n  - play.started{option.play.clock}\n"
                        "slide: clock.yml\n"},
    {"slides/base.yml", "page:\n  - label: {text: \"{score}\"}\n"},
    {"slides/clock.yml", "page:\n  - label: {text: \"{score}\"}\n"},
};
// shot-crowded
const GameFiles SHOT_CROWDED = {
    {"game.yml", "format: 1\ntitle: T\nvariables:\n  score: 0\nshots:\n  lane: {event: "
                 "\"top_lane_passed:1\"}\n"},
    {"modes/base.yml", "priority: 0\nruns: play\non:\n  screen_tapped: score += 10\n  "
                       "shot.lane.collected: score += 1\n"},
    {"modes/m0.yml",
     "priority: 10\nstart_on: [screen_held]\ntimeout: 5s\non:\n  mode.m0.started: light lane\n"},
    {"modes/m1.yml",
     "priority: 11\nstart_on: [screen_held]\ntimeout: 5s\non:\n  mode.m1.started: light lane\n"},
    {"modes/m2.yml",
     "priority: 12\nstart_on: [screen_held]\ntimeout: 5s\non:\n  mode.m2.started: light lane\n"},
    {"modes/m3.yml",
     "priority: 13\nstart_on: [screen_held]\ntimeout: 5s\non:\n  mode.m3.started: light lane\n"},
    {"modes/m4.yml",
     "priority: 14\nstart_on: [screen_held]\ntimeout: 5s\non:\n  mode.m4.started: light lane\n"},
    {"modes/m5.yml",
     "priority: 15\nstart_on: [screen_held]\ntimeout: 5s\non:\n  mode.m5.started: light lane\n"},
    {"modes/m6.yml",
     "priority: 16\nstart_on: [screen_held]\ntimeout: 5s\non:\n  mode.m6.started: light lane\n"},
    {"modes/m7.yml",
     "priority: 17\nstart_on: [screen_held]\ntimeout: 5s\non:\n  mode.m7.started: light lane\n"},
    {"modes/m8.yml",
     "priority: 18\nstart_on: [screen_held]\ntimeout: 5s\non:\n  mode.m8.started: light lane\n"},
};
// ball-forever
const GameFiles BALL_FOREVER = {
    {"game.yml", "format: 1\ntitle: T\nvariables:\n  score: 0\n"},
    {"modes/base.yml", "priority: 0\nruns: play\non:\n  screen_tapped: score += 10\n"},
    {"modes/save.yml",
     "priority: 10\nstart_on: [play.started]\non:\n  ball_drained: {do: ball.add, take: true}\n"},
};
// extra-ball
const GameFiles EXTRA_BALL = {
    {"game.yml", "format: 1\ntitle: T\nvariables:\n  score: 0\n"},
    {"modes/base.yml",
     "priority: 0\nruns: play\non:\n  screen_tapped: score += 10\n  ball.ended: extra_ball\n"},
};
// shot-marks: a game whose shot "lane" is lit by modes that run apart from the play, by a group
// of modes and, where asked, by the bonus mode.
static GameFiles shotMarks(int apart, int grouped, bool bonus) {
    GameFiles files = {
        {"game.yml", "format: 1\ntitle: T\nvariables:\n  score: 0\nshots:\n  lane: {event: "
                     "\"top_lane_passed:1\"}\n"},
        {"modes/base.yml", "priority: 0\nruns: play\non:\n  screen_tapped: score += 10\n  "
                           "shot.lane.collected: score += 1\n"},
    };
    for (int i = 0; i < apart + grouped; ++i) {
        const std::string name = (i < apart ? "m" : "g") + std::to_string(i);
        files["modes/" + name + ".yml"] = "priority: " + std::to_string(10 + i) +
                                          (i < apart ? "" : "\ngroup: quests") +
                                          "\nstart_on: [screen_held]\ntimeout: 5s\non:\n  mode." +
                                          name + ".started: light lane\n";
    }
    if (bonus) {
        files["modes/bonus.yml"] =
            "priority: 90\nkind: bonus\ntimeout: 3s\non:\n  mode.bonus.started: light lane\n";
    }
    return files;
}
// apart: a game whose modes a, b and, where given, c take the starts given, b and c at priority
// 10 and a at the priority given with the further handlers given.
static GameFiles apartGame(int aPriority, const std::string& a, const std::string& b,
                           const std::string& c = "", const std::string& aHandlers = "") {
    const std::string tail = "timeout: 5s\non:\n  bumper_hit: score += 1\n";
    GameFiles files = {
        {"game.yml", "format: 1\ntitle: T\nvariables:\n  score: 0\n"},
        {"modes/base.yml", "priority: 0\nruns: play\non:\n  screen_tapped: score += 10\n"},
        {"modes/a.yml", "priority: " + std::to_string(aPriority) + "\n" + a + tail + aHandlers},
        {"modes/b.yml", "priority: 10\n" + b + tail},
    };
    if (!c.empty()) {
        files["modes/c.yml"] = "priority: 10\n" + c + tail;
    }
    return files;
}
// card
const GameFiles CARD = {
    {"game.yml",
     "format: 1\ntitle: T\nvariables:\n  score: 0\nshots:\n  lane: {event: "
     "\"top_lane_passed:1\"}\ncard:\n  - {title: LANE, text: Hit it., shots: [lane]}\n  - {title: "
     "SIDE, text: Play it., explore: side}\n  - {title: NONE, text: Nothing.}\n"},
    {"modes/base.yml",
     "priority: 0\nruns: play\non:\n  screen_tapped: score += 10\n  shot.lane.hit: score += 1\n"},
    {"modes/side.yml", "priority: 10\non:\n  screen_held: score += 1\n"},
};
// option-nothing
const GameFiles OPTION_NOTHING = {
    {"game.yml", "format: 1\ntitle: T\nvariables:\n  score: 0\noptions:\n  look:\n    label: "
                 "LOOK\n    choices:\n      plain: {label: PLAIN}\n      fancy: {label: FANCY}\n"},
    {"modes/base.yml", "priority: 0\nruns: play\non:\n  screen_tapped: score += 10\n"},
};
// option-read
const GameFiles OPTION_READ = {
    *OPTION_NOTHING.begin(),
    {"modes/base.yml", "priority: 0\nruns: play\non:\n  screen_tapped: score += 10\n  "
                       "screen_held{option.look.fancy}: score += 1\n"},
};
// same-choices
const GameFiles SAME_CHOICES = {
    {"game.yml",
     "format: 1\ntitle: T\nvariables:\n  score: 0\n  points: 10\noptions:\n  level:\n    "
     "label: LEVEL\n    choices:\n      easy: {label: EASY, set: {points: 20}}\n      normal: "
     "{label: NORMAL, set: {points: 20}}\n      hard: {label: HARD, set: {points: 5}}\n"},
    {"modes/base.yml", "priority: 0\nruns: play\non:\n  screen_tapped: score += points\n"},
};
// preset-condition
const GameFiles PRESET_CONDITION = {
    {"game.yml", "format: 1\ntitle: T\nvariables:\n  score: 0\n  points: 10\noptions:\n  "
                 "level:\n    label: LEVEL\n    choices:\n      easy: {label: EASY}\n      hard: "
                 "{label: HARD, set: {points: 5}}\n"},
    {"modes/base.yml", "priority: 0\nruns: play\non:\n  screen_tapped{points == 5}: score += 1\n  "
                       "screen_held{points == 7}: score += 2\n"},
};
// goal-still
const GameFiles GOAL_STILL = {
    {"game.yml", "format: 1\ntitle: T\nvariables:\n  score: 0\n  lanes: 0\ngoal:\n  reach: "
                 "lanes >= 3\n"},
    {"modes/base.yml", "priority: 0\nruns: play\non:\n  screen_tapped: score += 10\n"},
};
// time-list
const GameFiles TIME_LIST = {
    {"game.yml", "format: 1\ntitle: T\nvariables:\n  score: 0\ngoal:\n  reach: score >= "
                 "100\noptions:\n  play:\n    label: GAME\n    choices:\n      standard: "
                 "{label: STANDARD}\n      race: {label: RACE, high_scores: time}\n"},
    {"modes/base.yml", "priority: 0\nruns: play\non:\n  screen_tapped: score += 10\n"},
};
// shared
const GameFiles SHARED = {
    {"game.yml",
     "format: 1\ntitle: T\nvariables:\n  score: 0\n  points: 10\nsettings:\n  music: {label: "
     "Music, default: \"on\", options: [\"off\", \"on\"], scores: shared}\n  bonus: {label: "
     "Bonus, default: 1, min: 1, max: 3, scores: shared}\noptions:\n  speed:\n    label: "
     "SPEED\n    scores: shared\n    choices:\n      slow: {label: SLOW, set: {points: 5}}\n"
     "      fast: {label: FAST, set: {points: 20}}\n"},
    {"modes/base.yml", "priority: 0\nruns: play\non:\n  screen_tapped: score += points * "
                       "setting.bonus\n  screen_held{setting.music == 1}: raise tune\n  tune: "
                       "points += 0\n"},
};
// goal-runs
const GameFiles GOAL_RUNS = {
    {"game.yml", "format: 1\ntitle: T\nvariables:\n  score: 0\ngoal:\n  reach: score >= 50\n"},
    {"modes/base.yml", "priority: 0\nruns: play\non:\n  bumper_hit: score += 10\n"},
};
// goal-never
const GameFiles GOAL_NEVER = {
    {"game.yml", "format: 1\ntitle: T\nvariables:\n  score: 0\ngoal:\n  reach: score >= "
                 "1000000000\n"},
    {"modes/base.yml", "priority: 0\nruns: play\non:\n  bumper_hit: score += 10\n"},
};
// overflow
const GameFiles OVERFLOW = {
    {"game.yml", "format: 1\ntitle: T\nvariables:\n  score: 0\n"},
    {"modes/base.yml", "priority: 0\nruns: play\non:\n  screen_tapped: score += 10\n  ping: raise "
                       "ping\n  top_lane_passed: raise ping\n"},
};
// limit
const GameFiles LIMIT = {
    {"game.yml", "format: 1\ntitle: T\nvariables:\n  score: 0\n"},
    {"modes/base.yml",
     "priority: 0\nruns: play\non:\n  bumper_hit: score += 4000000000000000000\n"},
};
// awards
const GameFiles AWARDS = {
    {"game.yml", "format: 1\ntitle: T\nvariables:\n  score: 0\n"},
    {"modes/base.yml",
     "priority: 0\nruns: play\nawards:\n  prizes: {count: 2, when: {1: score < 0}}\non:\n  "
     "screen_tapped: award prizes\n  awards.prizes.given: score += 10\n"},
};
// repeat
const GameFiles REPEAT = {
    {"game.yml", "format: 1\ntitle: T\nplayers: 2\nvariables:\n  score: 0\n  played: {scope: "
                 "machine, title: Games played}\nintro:\n  do: played += 1\n"},
    {"modes/base.yml", "priority: 0\nruns: play\non:\n  bumper_hit: score += 10 * played\n  "
                       "ramp_passed: score += random(1, 100)\n"},
};

// Asserts that a report holds a text, naming the report's problems where it lacks it.
static void expectHolds(const Problems& report, const char* text) {
    std::string all;
    for (const std::string& s : report.seen) {
        all += s + "\n";
    }
    TEST_ASSERT_TRUE_MESSAGE(report.holding(text) > 0, (std::string(text) + " in\n" + all).c_str());
}

static void testClean() {
    const Problems report = analyse("clean", CLEAN);
    TEST_ASSERT_EQUAL(0, report.seen.size());
    RandomPlay* runs = nullptr;
    const Findings found = play(RUNS, 1, runs);
    TEST_ASSERT_EQUAL(0, found.seen.size());
    TEST_ASSERT_EQUAL_UINT16(RUNS, runs->modeRuns(0));
    TEST_ASSERT_TRUE(runs->spread(0).high > 0);
    TEST_ASSERT_FALSE(runs->hasGoal());
    TEST_ASSERT_EQUAL_UINT32(0, runs->goalGames());
}

static void testReach() {
    expectHolds(
        analyse("never", NEVER_STARTS),
        "modes/side.yml:0:0: mode \"side\" never starts: no start_on and no start names it");
    const Problems source = analyse("source", SOURCE);
    expectHolds(source, "mode \"side\" never starts: \"top_lane_passed\" never comes, since its "
                        "source 9 never comes");
    expectHolds(source, "\"top_lane_passed:9\" never comes: \"top_lane_passed\" comes from 1 to 3");
    expectHolds(analyse("condition", CONDITION),
                "modes/base.yml:5:3: handler \"screen_held\" never runs: its condition "
                "\"level == 2\" never holds");
    expectHolds(analyse("never-done", DONE_NEVER),
                "mode \"side\": done_when \"level == 2\" never holds");
    expectHolds(analyse("done", DONE_AT_ONCE),
                "done_when \"level == 1\" holds as the mode starts, so it completes at once");
    expectHolds(analyse("intro", INTRO),
                "game.yml:6:1: intro never ends: its done_when \"level == 2\" never holds");
}

static void testUnused() {
    const Problems report = analyse("unused", UNUSED);
    expectHolds(report, "game.yml:12:3: group \"lanes\": nothing names it");
    expectHolds(report, "modes/base.yml:7:3: timer \"clock\": nothing starts it");
    expectHolds(report, "game.yml:5:3: variable \"idle\": nothing changes it from its start value");
    expectHolds(report, "game.yml:8:3: setting \"rounds\": nothing reads it");
    expectHolds(report, "audio/x.wav:0:0: file \"audio/x.wav\": no entry names it");
    TEST_ASSERT_EQUAL(0, report.holding("\"score\""));
    expectHolds(analyse("raised", RAISED),
                "modes/base.yml:5:3: event \"lonely\": nothing listens to it");
    expectHolds(analyse("group", ONE_MODE_GROUP),
                "group of modes \"missions\" holds the one mode \"side\"");
}

static void testLoops() {
    expectHolds(analyse("loop", LOOP), "modes/base.yml:5:3: \"ping\" raises \"ping\" again, and no "
                                       "step carries a condition, so it repeats until the queue "
                                       "is full [handler base/ping]");
    expectHolds(analyse("loop-when", LOOP_CONDITION),
                "\"ping\" raises \"ping\" again, and it ends only where \"score < 100\" stops it");
    expectHolds(analyse("ends", ENDS_AS_STARTS),
                "modes/side.yml:4:3: mode \"side\" ends as it starts: its handler of "
                "\"mode.side.started\" runs \"stop\"");
}

static void testStacking() {
    expectHolds(analyse("takes", TAKES),
                "modes/side.yml:5:3: \"side\" takes \"toggle_switched\", which a handler of "
                "\"base\" needs while \"side\" runs [handler side/toggle_switched], also "
                "modes/base.yml:5:3");
    expectHolds(analyse("priority", PRIORITY), "modes \"a\", \"b\" share priority 10");
    expectHolds(analyse("lamp", LAMP),
                "modes/a.yml:5:3: lamp \"top_lane_1\" of \"a\" never shows: \"b\" lights it as "
                "well, runs whenever \"a\" runs and stands higher");
    // A mode that starts only on a picked option leaves the slide below it shown.
    TEST_ASSERT_EQUAL(0, analyse("picked", PICKED_SLIDE).holding("never shows"));
    expectHolds(analyse("crowded", SHOT_CROWDED),
                "game.yml:6:3: shot \"lane\": 9 modes light it, and it holds the lights of 8");
}

static void testBalls() {
    expectHolds(analyse("forever", BALL_FOREVER),
                "modes/save.yml:4:3: mode \"save\" adds a ball for every drained ball and never "
                "ends");
    expectHolds(analyse("extra", EXTRA_BALL),
                "\"ball.ended\" gives an extra ball every ball without a condition");
}

static void testShotMarks() {
    // Seven modes, one of a group of three and the bonus mode light the shot, but the bonus mode
    // runs only while no other of them runs, so eight marks at most stand on it at a time.
    TEST_ASSERT_EQUAL(0, analyse("apart", shotMarks(7, 3, true)).holding("shot \"lane\""));
    expectHolds(analyse("stacked", shotMarks(8, 2, true)),
                "game.yml:6:3: shot \"lane\": 9 modes light it, and it holds the lights of 8");
}

static void testApart() {
    const char* both = "modes \"a\", \"b\" share priority 10";
    // Each start rules out the other mode, in either of the two forms.
    TEST_ASSERT_EQUAL(0, analyse("mutual", apartGame(10,
                                                     "start_on: [\"screen_held{not "
                                                     "mode.b.running and score > 0}\"]\n",
                                                     "start_on: [\"toggle_switched{mode.a.running "
                                                     "== 0}\"]\n"))
                             .holding(both));
    expectHolds(
        analyse("one-way", apartGame(10, "start_on: [\"screen_held{not mode.b.running}\"]\n",
                                     "start_on: [toggle_switched]\n")),
        both);
    expectHolds(analyse("either", apartGame(10,
                                            "start_on: [\"screen_held{not mode.b.running or "
                                            "score > 5}\"]\n",
                                            "start_on: [\"toggle_switched{not "
                                            "mode.a.running}\"]\n")),
                both);
    // c starts in a handler of a, which never runs with b, so b and c run apart as well.
    const std::string a = "start_on: [\"screen_held{not mode.b.running}\"]\n";
    const std::string b = "start_on: [\"toggle_switched{not mode.a.running and not "
                          "mode.c.running}\"]\n";
    const char* sides = "modes \"b\", \"c\" share priority 10";
    TEST_ASSERT_EQUAL(
        0,
        analyse("chain", apartGame(20, a, b, "\n", "  mode.a.started: start c\n")).holding(sides));
    expectHolds(analyse("chain-later", apartGame(20, a, b, "\n",
                                                 "  mode.a.started:\n    - after 1s: [start c]\n")),
                sides);
}

static void testCard() {
    const Problems report = analyse("card", CARD);
    expectHolds(report, "game.yml:8:5: card line \"LANE\": no mode lights \"lane\"");
    expectHolds(report, "game.yml:9:5: card line \"SIDE\" explores \"side\", which never starts");
    expectHolds(report, "game.yml:10:5: card line \"NONE\" names no mode and no shot");
}

static void testOptions() {
    expectHolds(analyse("nothing", OPTION_NOTHING),
                "game.yml:6:3: option \"look\" changes nothing: its choices set nothing, name no "
                "goal and no list, and nothing reads it [option look]");
    TEST_ASSERT_EQUAL(0, analyse("read", OPTION_READ).holding("changes nothing"));
    const Problems same = analyse("same", SAME_CHOICES);
    expectHolds(same, "game.yml:11:7: option \"level\": choices \"easy\" and \"normal\" play "
                      "the same game [choice level/normal], also game.yml:10:7");
    TEST_ASSERT_EQUAL(1, same.holding("play the same game"));
    // A variable that a choice gives another start value changes with the setup.
    TEST_ASSERT_EQUAL(0, same.holding("variable \"points\""));
    const Problems preset = analyse("preset", PRESET_CONDITION);
    expectHolds(preset, "\"points == 7\" never holds");
    TEST_ASSERT_EQUAL(1, preset.holding("never holds"));
}

static void testGoals() {
    expectHolds(analyse("still", GOAL_STILL),
                "game.yml:6:1: goal \"lanes >= 3\" reads only \"lanes\", which nothing changes");
    const Problems times = analyse("times", TIME_LIST);
    expectHolds(times, "game.yml:12:7: choice \"race\" keeps a list of times, and no slide shows "
                       "goal.time [choice play/race]");
    TEST_ASSERT_EQUAL(0, times.holding("reads only"));
}

static void testShared() {
    const Problems report = analyse("shared", SHARED);
    expectHolds(report, "option \"speed\" has scores: shared, and its choice \"slow\" sets "
                        "\"points\", which the score depends on [option speed]");
    expectHolds(report, "setting \"bonus\" has scores: shared, and \"score += points * "
                        "setting.bonus\" reads it, which the score depends on [setting bonus]");
    TEST_ASSERT_EQUAL(0, report.holding("setting \"music\" has scores"));
}

// machine-shots
const GameFiles TWIN = {
    {"game.yml", "format: 1\ntitle: T\nvariables:\n  score: 0\nshots:\n  lane: {event: "
                 "\"top_lane_passed:1\"}\n"},
    {"modes/base.yml", "priority: 0\nruns: play\non:\n  screen_tapped: light lane\n  "
                       "shot.lane.collected: score += 1\n"},
};

static void testMachineShots() {
    static const char* const LANES[] = {"lane_1"};
    machineShots.clear();
    machineShots.shots[0] = MachineShots::Shot{"lane_1", "top_lane_passed:1", "top_lane_1"};
    machineShots.shotCount = 1;
    machineShots.groups[0] = MachineShots::Group{"top_lanes", LANES, 1};
    machineShots.groupCount = 1;
    // A game that leaves the machine's shot and group alone gets no warning for them.
    TEST_ASSERT_EQUAL(0, analyse("clean", CLEAN).seen.size());
    expectHolds(analyse("twin", TWIN),
                "game.yml:6:3: shot \"lane\": the machine's shot \"lane_1\" takes its event");
    machineShots.clear();
}

static void testOverflow() {
    analyse("overflow", OVERFLOW);
    RandomPlay* runs = nullptr;
    const Findings found = play(RUNS, 5, runs);
    const auto f = found.with("the queue of events overflowed while \"ping\" was handled");
    TEST_ASSERT_EQUAL_INT64(5, f.second);
    TEST_ASSERT_TRUE(f.first.find("in 20 of 20 runs") != std::string::npos);
}

static void testBallLimit() {
    analyse("forever", BALL_FOREVER);
    RandomPlay* runs = nullptr;
    const Findings found = play(2, 1, runs);
    const auto f = found.with("a ball has not ended after 10 min, in 2 of 2 runs; in the first, "
                              "ball 1 of player 1 ran with save");
    TEST_ASSERT_EQUAL_INT64(1, f.second);
}

static void testNumber() {
    analyse("limit", LIMIT);
    RandomPlay* runs = nullptr;
    const Findings found = play(RUNS, 1, runs);
    const auto f = found.with("game.yml:4:3: variable \"score\" stopped at the range of a 64-bit "
                              "number");
    TEST_ASSERT_TRUE(f.second >= 1);
}

static void testCoverage() {
    analyse("never", NEVER_STARTS);
    RandomPlay* runs = nullptr;
    const Findings found = play(RUNS, 1, runs);
    TEST_ASSERT_EQUAL_INT64(-1, found
                                    .with("modes/side.yml:0:0: mode \"side\" never ran in 20 "
                                          "runs [mode side]")
                                    .second);
    TEST_ASSERT_EQUAL_INT64(
        -1, found.with("modes/side.yml:3:3: handler \"screen_held\" never ran in 20 runs").second);
    TEST_ASSERT_EQUAL_UINT16(0, runs->modeRuns(1));
    TEST_ASSERT_EQUAL_UINT16(RUNS, runs->handlerRuns(0));
    analyse("awards", AWARDS);
    const Findings awards = play(RUNS, 1, runs);
    TEST_ASSERT_EQUAL_INT64(
        -1, awards.with("award 1 of \"prizes\" never went out in 20 runs [awards prizes]").second);
    TEST_ASSERT_EQUAL_UINT16(RUNS, runs->awardRuns(0, 0));
    TEST_ASSERT_EQUAL_UINT16(0, runs->awardRuns(0, 1));
}

static void testGoalRuns() {
    analyse("goal", GOAL_RUNS);
    RandomPlay* runs = nullptr;
    const Findings reached = play(RUNS, 1, runs);
    TEST_ASSERT_TRUE(runs->hasGoal());
    TEST_ASSERT_EQUAL_UINT32(RUNS, runs->goalGames());
    TEST_ASSERT_TRUE(runs->goalReached() > 0);
    TEST_ASSERT_TRUE(runs->goalReached() <= RUNS);
    TEST_ASSERT_TRUE(runs->goalMedianMs() != Game::NO_TIME);
    TEST_ASSERT_EQUAL(-2, reached.with("held in none").second);
    analyse("never", GOAL_NEVER);
    const Findings never = play(RUNS, 1, runs);
    TEST_ASSERT_EQUAL_UINT32(0, runs->goalReached());
    TEST_ASSERT_EQUAL_UINT32(Game::NO_TIME, runs->goalMedianMs());
    const auto none = never.with("the goal \"score >= 1000000000\" held in none of 20 runs [goal]");
    TEST_ASSERT_EQUAL_INT64(-1, none.second);
    TEST_ASSERT_EQUAL_STRING("game.yml:5:1", none.first.substr(0, strlen("game.yml:5:1")).c_str());
}

static void testRepeat() {
    analyse("repeat", REPEAT);
    RandomPlay* runs = nullptr;
    int64_t alone = 0;
    for (uint32_t seed = 1; seed <= 4; ++seed) {
        play(1, seed, runs);
        alone += runs->spread(0).total;
    }
    play(4, 1, runs);
    TEST_ASSERT_EQUAL_INT64(alone, runs->spread(0).total);
    // The machine's variable counts the games of the runs and scales the bumpers, so a second
    // call scores the same only where it found the variable as the first call did.
    play(4, 1, runs);
    TEST_ASSERT_EQUAL_INT64(alone, runs->spread(0).total);
    TEST_ASSERT_TRUE(card.files.count("/games/repeat/machine.yml") == 0);
}

static void testHitNumbers() {
    constexpr char NEVER[] = "\"target_hit:3\" never comes: \"target_hit\" comes from 1 to 2";
    expectHolds(analyse("third", THIRD_TARGET), NEVER);
    RandomPlay* runs = nullptr;
    play(RUNS, 1, runs);
    TEST_ASSERT_EQUAL_UINT16(0, runs->modeRuns(1));
    // A machine with three targets and no bell.
    const HitNumbers three{0, 3};
    analysis.hitNumbers(three);
    const Problems report = analyse("third", THIRD_TARGET);
    analysis.hitNumbers(HitNumbers{});
    TEST_ASSERT_EQUAL(0, report.holding("never comes"));
    play(RUNS, 1, runs, three);
    TEST_ASSERT_TRUE(runs->modeRuns(1) > 0);
}

static void testHandlerPlace() {
    analyse("never", NEVER_STARTS);
    const EntryPlace base = RuleAnalysis::handlerPlace(*game, 0);
    TEST_ASSERT_EQUAL_STRING("modes/base.yml", base.file);
    TEST_ASSERT_EQUAL_UINT16(4, base.line);
    TEST_ASSERT_EQUAL_UINT16(3, base.column);
    const EntryPlace side = RuleAnalysis::handlerPlace(*game, 1);
    TEST_ASSERT_EQUAL_STRING("modes/side.yml", side.file);
    TEST_ASSERT_EQUAL_UINT16(3, side.line);
    TEST_ASSERT_EQUAL_UINT16(0, RuleAnalysis::handlerPlace(*game, 2).line);
}

// Counts what the rules hand a watcher.
struct CountWatch final : RuleWatch {
    uint32_t events = 0;
    uint32_t handlers = 0;
    void took(const RuleEvent&) override { ++events; }
    void ran(uint16_t) override { ++handlers; }
};

static void testWatch() {
    analyse("clean", CLEAN);
    CountWatch watch;
    game->watch(&watch);
    RandomPlay* runs = nullptr;
    play(2, 1, runs);
    TEST_ASSERT_EQUAL_UINT32(0, watch.events);
    game->start(machine);
    game->play();
    game->update(nowUs());
    game->stop();
    game->watch(nullptr);
    TEST_ASSERT_TRUE(watch.events > 0);
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(testClean);
    RUN_TEST(testReach);
    RUN_TEST(testUnused);
    RUN_TEST(testLoops);
    RUN_TEST(testStacking);
    RUN_TEST(testBalls);
    RUN_TEST(testShotMarks);
    RUN_TEST(testApart);
    RUN_TEST(testCard);
    RUN_TEST(testOptions);
    RUN_TEST(testGoals);
    RUN_TEST(testShared);
    RUN_TEST(testMachineShots);
    RUN_TEST(testOverflow);
    RUN_TEST(testBallLimit);
    RUN_TEST(testNumber);
    RUN_TEST(testCoverage);
    RUN_TEST(testGoalRuns);
    RUN_TEST(testHandlerPlace);
    RUN_TEST(testWatch);
    RUN_TEST(testRepeat);
    RUN_TEST(testHitNumbers);
    return UNITY_END();
}
