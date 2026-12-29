// Tests on the computer the loader of game.yml and the games on the card, on lamps, a screen,
// sounds and a card in memory that the computer tests fake.
//
//   read          every key of game.yml and of a mode's file lands in the definition with its
//                 place, and a file in modes/ that is no .yml is passed over
//   new-keys      a multiplier's per, times given by expressions, a hurry-up's end and span by
//                 expressions, a sequence without a window and with break events, an award's
//                 condition and a lamp's list of entries land in the definition
//   mistakes      each mistake of the files is reported with the file, the line and the column,
//                 and a game without game.yml reports it
//   keys          the tables of the files' keys find each key with what it holds and its range,
//                 and every section and every entry describes its keys
//   room          names and lines past the loader's room are reported once
//   lights        the light show a mode names comes from the game's folder lights/ and plays on
//                 the mode's layer while the mode runs, a missing light show is unknown to the
//                 check, a light show with a mistake and the light shows past the players are
//                 reported, and the next game's light shows take the place of the first game's
//   slides        the slides the modes name come from the game's folder slides/, once each, a
//                 slide with a mistake reports it, and the next game's slides take their place
//   card-games    the games of the card are read and checked once, a broken one keeps its first
//                 mistake, and each game runs on the shared interpreter, read anew after another
//   replay        free play written as game files plays as free play built in C++
//   card-figures  a card line's figures in braces are checked like a step's and filled with the
//                 values the game plays with, the settings' values given or their defaults
//   large-game    Polar Circus, the rules of two games in one, passes its check against the
//                 machine config the firmware carries, runs both of its base modes and scores
//   options       a game's options with their choices, its goal, its list of high scores, a
//                 shared setting and a card line's condition land in the definition, and pass
//                 the check
//   option-mistakes  each mistake of the options, the goals and the lists of high scores is
//                 reported with the file, the line and the column
//   needs         the parts a game needs land in the definition, from its file and from C++, and
//                 an unknown part is reported with its place
//   machine-shots the machine config's shots and shot groups are read without the entries they
//                 cannot keep, every game holds them, a game's shot overrides the keys it names,
//                 a game's group takes the place of the machine's, and a shot the machine lacks
//                 needs its event
//
// Run: pio test -e computer, which runs in CI as well.

#include "components/config-settings-lamps.h"
#include "components/config.h"
#include "components/file-system.h"
#include "components/lamps.h"
#include "components/rotating-sea-lion.h"
#include "components/screen.h"
#include "components/sounds.h"
#include "components/video-player.h"
#include "game/card-games.h"
#include "game/free-play.h"
#include "game/game-lights.h"
#include "game/machine.h"
#include "game/rules/interpreter/game-interpreter.h"
#include "game/rules/interpreter/rule-figures.h"
#include "game/rules/loader/game-loader.h"
#include "game/rules/loader/machine-shots.h"
#include "host/file-system-access.h"
#include "host/screen-access.h"
#include "host/sounds-access.h"
#include "host/video-player-access.h"
#include "host/views/view-files.h"
#include "logging/logger.h"
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <unity.h>
#include <vector>

constexpr uint32_t US_PER_MS = 1000;
constexpr uint16_t LAMP_LEDS = 2;     // left and right on chain A
constexpr uint16_t STRIP_LEDS = 10;   // the left perimeter on chain B

// A card in memory. Each file is a string, each slot names its file.
struct FakeCard : CardFiles {
    std::map<std::string, std::string> files;
    std::string slotPath[SLOTS];
    uint32_t reads = 0;   // the reads the card served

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
        reads = reads + 1;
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

// Keeps every mistake a report gets as "file:line:column: text".
struct Mistakes : FileReport {
    std::vector<std::string> seen;

    void found(const FileProblem& p) override {
        seen.push_back(std::string(p.file) + ":" + std::to_string(p.line) + ":" +
                       std::to_string(p.column) + ": " + p.text);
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

const uint16_t LED_LEFT[] = {0};
const uint16_t LED_RIGHT[] = {1};
const Lamps::LampSettings LAMPS[] = {
    {"left", Lamps::Group::PLAYFIELD_LOWER, LED_LEFT, 1},
    {"right", Lamps::Group::PLAYFIELD_LOWER, LED_RIGHT, 1},
};

// The loader's rooms and the definition it fills, too large for the stack.
static YamlTree::Entry entries[GameLoader::TREE_ENTRIES];
static char treeText[GameLoader::TREE_TEXT_BYTES];
static char fileRoom[GameLoader::FILE_BYTES];
static char textRoom[GameLoader::TEXT_BYTES];
// The machine's shots, which a test fills and empties again.
static MachineShots machineShots;
static GameLoader loader(files, {entries, treeText, fileRoom, textRoom}, nullptr, &viewFiles(),
                         &lights, &machineShots);
static GameDefinition definition;
static CardGames::Engine engine;
static CardGames cardGames(machine, loader, engine);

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
        groups.of(Lamps::Group::PERIMETER_LEFT).chain = 1;
        groups.of(Lamps::Group::PERIMETER_LEFT).leds = STRIP_LEDS;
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
    VideoPlayerAccess::reset(player);
    ScreenAccess::reset(screen);
    SoundsAccess::reset(sounds);
    service.serveAll();
    screen.render();
}

void tearDown() {}

// Moves the clock on and runs the game's timed work, with the card serving its requests.
static void later(Game& game, uint32_t ms) {
    GPT2_CNT = GPT2_CNT + ms * US_PER_MS;
    fakeMillis = GPT2_CNT / US_PER_MS;
    service.serveAll();
    game.update(GPT2_CNT);
}

// Hands the game a pinball event at the time on the clock.
static void hand(Game& game, EventType type, uint8_t source = 0) {
    game.event({GPT2_CNT, type, source, 0});
}

// Puts a game's files onto the card under /games/<id>/.
static void put(const char* id, const std::map<std::string, std::string>& gameFiles) {
    for (const auto& [path, text] : gameFiles) {
        card.files["/games/" + std::string(id) + "/" + path] = text;
    }
}

// Reads a game into the definition and gives its mistakes.
static std::vector<std::string> load(const char* id, bool expected) {
    Mistakes report;
    TEST_ASSERT_EQUAL_MESSAGE(expected, loader.load(id, definition, report),
                              report.seen.empty() ? id : report.seen[0].c_str());
    return report.seen;
}

static void testRead() {
    put("full",
        {
            {"game.yml",
             "format: 1\n"
             "version: 1.2.0\n"
             "title: Full House\n"
             "players: 2\n"
             "balls: rounds\n"
             "settings:\n"
             "  rounds: {label: Balls, default: 3, min: 1, max: 5}\n"
             "  level: {label: Difficulty, default: hard, options: [easy, hard]}\n"
             "variables:\n"
             "  score: 0\n"
             "  bonus: {value: 5, scope: ball, times: multiplier}\n"
             "  heroes: {value: [1, 2, 3, 4], scope: game}\n"
             "  multiplier: 1\n"
             "champions:\n"
             "  bonus: Bonus Hunter\n"
             "intro:\n"
             "  do: [score = 5, bonus += 1]\n"
             "  done_when: score == 5\n"
             "post_game:\n"
             "  do: music outro.wav\n"
             "shots:\n"
             "  lane: {event: \"top_lane_passed:1\", lamp: left, stay: true, title: Lane,"
             " period: 400ms, place: lane-1, from: left, path: [spinner, orbit]}\n"
             "groups:\n"
             "  lanes: [lane]\n"
             "combos:\n"
             "  orbit: {shots: [lane], within: 3s, ordered: false}\n"
             "card:\n"
             "  - {title: LANES, text: \"Roll over the lane.\", shots: [lane, lanes],"
             " explore: jackpot}\n"},
            {"modes/base.yml", "priority: 0\n"
                               "runs: play\n"
                               "slide: play.yml\n"
                               "lamps:\n"
                               "  right: amber\n"
                               "  left: {color: red, when: score > 100, effect: pulse, with: off,"
                               " period: 500ms}\n"
                               "timers:\n"
                               "  clock: 1min\n"
                               "  save: {time: 1500ms, tick: 500}\n"
                               "counters:\n"
                               "  taps: {events: screen_tapped, target: 3, repeat: true}\n"
                               "accruals:\n"
                               "  both: {events: [\"top_lane_passed:1\", \"screen_tapped:1\"]}\n"
                               "sequences:\n"
                               "  combo: {events: [toggle_switched, sea_lion_shot], "
                               "within: 2s, ordered: false}\n"
                               "awards:\n"
                               "  prizes: {count: 3, order: weighted, weights: [1, 2, 3]}\n"
                               "on:\n"
                               "  screen_tapped: score += 10\n"
                               "  timer.clock.done:\n"
                               "    - score += 1\n"
                               "    - after 1500ms: [score += 2, score += 3]\n"
                               "  \"screen_held:2\": {do: [stop], take: true}\n"
                               "  screen_tapped{score > 5}: score += 1\n"
                               "steps:\n"
                               "  - {text: \"The jackpot mode, read later, starts at"
                               " {bonus.from}.\", object: bonus}\n"},
            {"modes/jackpot.yml", "priority: 30\n"
                                  "title: Jackpot\n"
                                  "about: Collect the bonus before it falls.\n"
                                  "steps:\n"
                                  "  - {text: \"Shoot the lane for {bonus.from}, falling to"
                                  " {bonus.to} within {jackpot.timeout}.\", shots: lane,"
                                  " object: bonus}\n"
                                  "  - {text: \"Every {score} counts, {taps.target} taps"
                                  " of the base mode as well.\"}\n"
                                  "start_on: [sea_lion_shot, play.started]\n"
                                  "stop_on: screen_held\n"
                                  "timeout: 20s\n"
                                  "once: game\n"
                                  "group: missions\n"
                                  "done_when: score > 100\n"
                                  "kind: bonus\n"
                                  "hurry:\n"
                                  "  bonus: {from: bonus * 10000, to: 10000, over: 20s}\n"
                                  "choices:\n"
                                  "  mission: {options: [ramp, orbit], default: orbit, time: 10s,"
                                  " when: {orbit: score > 5}}\n"},
            {"modes/notes.txt", "not a mode"},
        });
    load("full", true);
    TEST_ASSERT_EQUAL_STRING("Full House", loader.title());
    const GameDefinition& d = definition;
    TEST_ASSERT_EQUAL_STRING("game.yml", d.file);
    TEST_ASSERT_EQUAL_UINT8(2, d.players);
    TEST_ASSERT_EQUAL_STRING("rounds", d.ballsSetting);
    TEST_ASSERT_EQUAL_UINT8(2, d.settingCount);
    TEST_ASSERT_EQUAL_STRING("Balls", d.settings[0].label);
    TEST_ASSERT_EQUAL_INT32(3, d.settings[0].start);
    TEST_ASSERT_EQUAL_INT32(5, d.settings[0].max);
    TEST_ASSERT_EQUAL_INT32(1, d.settings[1].start);
    TEST_ASSERT_EQUAL_INT32(1, d.settings[1].max);
    TEST_ASSERT_EQUAL_STRING("easy", d.texts[d.settings[1].options.first]);
    // The variables, with their places.
    TEST_ASSERT_EQUAL_UINT8(4, d.variableCount);
    TEST_ASSERT_EQUAL_STRING("bonus", d.variables[1].name);
    TEST_ASSERT_EQUAL_INT64(5, d.variables[1].start);
    TEST_ASSERT_TRUE(d.variables[1].scope == Scope::BALL);
    TEST_ASSERT_EQUAL_STRING("multiplier", d.variables[1].times);
    TEST_ASSERT_EQUAL_STRING("Bonus Hunter", d.variables[1].champion);
    TEST_ASSERT_EQUAL_STRING("game.yml", d.variables[1].at.file);
    TEST_ASSERT_EQUAL_UINT16(11, d.variables[1].at.line);
    TEST_ASSERT_EQUAL_UINT16(3, d.variables[1].at.column);
    // A list of start values gives the list its size.
    TEST_ASSERT_EQUAL_UINT8(4, d.variables[2].size);
    TEST_ASSERT_EQUAL_UINT16(4, d.variables[2].starts.count);
    TEST_ASSERT_EQUAL_STRING("3", d.texts[d.variables[2].starts.first + 2]);
    TEST_ASSERT_TRUE(d.variables[2].scope == Scope::GAME);
    // The phases.
    TEST_ASSERT_EQUAL_UINT16(2, d.intro.actions.count);
    TEST_ASSERT_EQUAL_STRING("bonus += 1", d.texts[d.intro.actions.first + 1]);
    TEST_ASSERT_EQUAL_STRING("score == 5", d.intro.doneWhen);
    TEST_ASSERT_EQUAL_UINT16(1, d.postGame.actions.count);
    TEST_ASSERT_NULL(d.postGame.doneWhen);
    // The modes, by their files in the card's order.
    TEST_ASSERT_EQUAL_UINT8(2, d.modeCount);
    const GameDefinition::Mode& base = d.modes[0];
    const GameDefinition::Mode& jackpot = d.modes[1];
    TEST_ASSERT_EQUAL_STRING("base", base.name);
    TEST_ASSERT_EQUAL_STRING("modes/base.yml", base.at.file);
    TEST_ASSERT_EQUAL_UINT8(0, base.priority);
    TEST_ASSERT_TRUE(base.runsPlay);
    TEST_ASSERT_FALSE(base.bonus);
    TEST_ASSERT_EQUAL_STRING("play", base.slide);
    TEST_ASSERT_EQUAL_STRING("jackpot", jackpot.name);
    TEST_ASSERT_EQUAL_UINT8(30, jackpot.priority);
    TEST_ASSERT_EQUAL_UINT16(2, jackpot.startOn.count);
    TEST_ASSERT_EQUAL_STRING("play.started", d.texts[jackpot.startOn.first + 1]);
    TEST_ASSERT_EQUAL_UINT16(1, jackpot.stopOn.count);
    TEST_ASSERT_EQUAL_UINT32(20000, jackpot.timeoutMs);
    TEST_ASSERT_TRUE(jackpot.once);
    TEST_ASSERT_EQUAL_STRING("missions", jackpot.group);
    TEST_ASSERT_EQUAL_STRING("score > 100", jackpot.doneWhen);
    TEST_ASSERT_TRUE(jackpot.bonus);
    // The lamps.
    TEST_ASSERT_EQUAL_UINT8(2, d.lampCount);
    TEST_ASSERT_EQUAL_STRING("right", d.lamps[0].lamp);
    TEST_ASSERT_TRUE(d.lamps[0].color == LampColor::AMBER);
    TEST_ASSERT_EQUAL_UINT8(0, d.lamps[0].mode);
    TEST_ASSERT_NULL(d.lamps[0].when);
    TEST_ASSERT_EQUAL_STRING("left", d.lamps[1].lamp);
    TEST_ASSERT_TRUE(d.lamps[1].color == LampColor::RED);
    TEST_ASSERT_EQUAL_STRING("score > 100", d.lamps[1].when);
    TEST_ASSERT_TRUE(d.lamps[1].effect == LampEffect::PULSE);
    TEST_ASSERT_TRUE(d.lamps[1].paired);
    TEST_ASSERT_TRUE(d.lamps[1].with == LampColor::OFF);
    TEST_ASSERT_EQUAL_UINT32(500, d.lamps[1].periodMs);
    TEST_ASSERT_TRUE(d.lamps[0].effect == LampEffect::STEADY);
    TEST_ASSERT_FALSE(d.lamps[0].paired);
    // The objects: the shot, the group and the combo of game.yml, then the mode's in their order.
    TEST_ASSERT_EQUAL_UINT8(11, d.objectCount);
    const GameDefinition::Object* o = d.objects;
    TEST_ASSERT_TRUE(o[0].kind == RuleKind::SHOT);
    TEST_ASSERT_EQUAL_STRING("top_lane_passed:1", o[0].event);
    TEST_ASSERT_EQUAL_STRING("left", o[0].lamp);
    TEST_ASSERT_TRUE(o[0].flag);
    TEST_ASSERT_EQUAL_UINT32(400, o[0].ms);
    TEST_ASSERT_TRUE(o[1].kind == RuleKind::GROUP);
    TEST_ASSERT_EQUAL_STRING("lane", d.texts[o[1].texts.first]);
    TEST_ASSERT_TRUE(o[2].kind == RuleKind::COMBO);
    TEST_ASSERT_EQUAL_UINT32(3000, o[2].ms);
    TEST_ASSERT_FALSE(o[2].flag);
    TEST_ASSERT_EQUAL_STRING("lane", d.texts[o[2].texts.first]);
    TEST_ASSERT_EQUAL_UINT32(60000, o[3].ms);
    TEST_ASSERT_EQUAL_UINT32(1500, o[4].ms);
    TEST_ASSERT_EQUAL_UINT32(500, o[4].tickMs);
    TEST_ASSERT_TRUE(o[5].kind == RuleKind::COUNTER);
    TEST_ASSERT_EQUAL_INT32(3, o[5].target);
    TEST_ASSERT_NULL(o[5].line);
    TEST_ASSERT_TRUE(o[5].repeat);
    TEST_ASSERT_EQUAL_UINT16(1, o[5].texts.count);
    TEST_ASSERT_TRUE(o[6].kind == RuleKind::ACCRUAL);
    TEST_ASSERT_EQUAL_UINT16(2, o[6].texts.count);
    TEST_ASSERT_TRUE(o[7].kind == RuleKind::SEQUENCE);
    TEST_ASSERT_EQUAL_UINT32(2000, o[7].ms);
    TEST_ASSERT_FALSE(o[7].flag);
    TEST_ASSERT_TRUE(o[8].kind == RuleKind::AWARDS);
    TEST_ASSERT_TRUE(o[8].order == AwardList::Order::WEIGHTED);
    TEST_ASSERT_EQUAL_UINT8(3, o[8].weightCount);
    TEST_ASSERT_EQUAL_UINT8(2, d.weights[o[8].firstWeight + 1]);
    TEST_ASSERT_TRUE(o[9].kind == RuleKind::HURRY);
    TEST_ASSERT_EQUAL_STRING("bonus", o[9].name);
    TEST_ASSERT_EQUAL_STRING("bonus * 10000", o[9].line);
    TEST_ASSERT_EQUAL_INT64(10000, o[9].to);
    TEST_ASSERT_EQUAL_UINT32(20000, o[9].ms);
    TEST_ASSERT_EQUAL_UINT8(1, o[9].mode);
    TEST_ASSERT_TRUE(o[10].kind == RuleKind::CHOICE);
    TEST_ASSERT_EQUAL_UINT16(2, o[10].texts.count);
    TEST_ASSERT_EQUAL_STRING("orbit", o[10].event);
    TEST_ASSERT_EQUAL_UINT32(10000, o[10].ms);
    TEST_ASSERT_EQUAL_UINT16(2, o[10].conditions.count);
    TEST_ASSERT_NULL(d.texts[o[10].conditions.first]);
    TEST_ASSERT_EQUAL_STRING("score > 5", d.texts[o[10].conditions.first + 1]);
    // The handlers: a line, a list with lines for later, a section that takes its event, and an
    // event with its condition.
    TEST_ASSERT_EQUAL_UINT16(5, d.handlerCount);
    const GameDefinition::Handler* h = d.handlers;
    TEST_ASSERT_EQUAL_STRING("screen_tapped", h[0].event);
    TEST_ASSERT_EQUAL_UINT16(1, h[0].actions.count);
    TEST_ASSERT_EQUAL_STRING("timer.clock.done", h[1].event);
    TEST_ASSERT_EQUAL_UINT16(1, h[1].actions.count);
    TEST_ASSERT_EQUAL_UINT32(0, h[1].afterMs);
    TEST_ASSERT_EQUAL_STRING("timer.clock.done", h[2].event);
    TEST_ASSERT_EQUAL_UINT32(1500, h[2].afterMs);
    TEST_ASSERT_EQUAL_UINT16(2, h[2].actions.count);
    TEST_ASSERT_EQUAL_STRING("score += 3", d.texts[h[2].actions.first + 1]);
    TEST_ASSERT_EQUAL_STRING("screen_held:2", h[3].event);
    TEST_ASSERT_TRUE(h[3].take);
    TEST_ASSERT_EQUAL_STRING("modes/base.yml", h[3].at.file);
    TEST_ASSERT_EQUAL_UINT16(23, h[3].at.line);
    TEST_ASSERT_EQUAL_UINT16(3, h[3].at.column);
    TEST_ASSERT_EQUAL_STRING("screen_tapped{score > 5}", h[4].event);
    // The rule card.
    TEST_ASSERT_EQUAL_UINT8(1, d.cardCount);
    TEST_ASSERT_EQUAL_STRING("LANES", d.card[0].title);
    TEST_ASSERT_EQUAL_STRING("Roll over the lane.", d.card[0].text);
    TEST_ASSERT_EQUAL_UINT16(2, d.card[0].shots.count);
    TEST_ASSERT_EQUAL_STRING("lanes", d.texts[d.card[0].shots.first + 1]);
    TEST_ASSERT_EQUAL_STRING("jackpot", d.card[0].explore);
    TEST_ASSERT_EQUAL_STRING("game.yml", d.card[0].at.file);
    TEST_ASSERT_EQUAL_UINT16(28, d.card[0].at.line);
    TEST_ASSERT_NULL(d.full);
}

static void testNewKeys() {
    put("keys",
        {
            {"game.yml", "format: 1\n"
                         "title: Keys\n"
                         "variables:\n"
                         "  tenths: 10\n"
                         "  score: {times: tenths, per: 10}\n"
                         "  limit: 30\n"},
            {"modes/base.yml", "priority: 0\n"
                               "timeout: limit * 1s\n"
                               "lamps:\n"
                               "  left:\n"
                               "    - {color: red, when: score > 100}\n"
                               "    - blue\n"
                               "timers:\n"
                               "  clock: limit * 2s\n"
                               "  save: {time: 1500ms + limit}\n"
                               "sequences:\n"
                               "  any: {events: [toggle_switched, sea_lion_shot], ordered: false,"
                               " break_on: [screen_held, \"screen_tapped{score > 5}\"]}\n"
                               "awards:\n"
                               "  prizes: {count: 3, when: {2: score > 10}}\n"
                               "hurry:\n"
                               "  score: {from: 1000, to: limit * 10, over: limit * 1s}\n"},
        });
    load("keys", true);
    const GameDefinition& d = definition;
    TEST_ASSERT_EQUAL_STRING("tenths", d.variables[1].times);
    TEST_ASSERT_EQUAL_INT64(10, d.variables[1].per);
    TEST_ASSERT_EQUAL_STRING("limit * 1s", d.modes[0].timeoutLine);
    TEST_ASSERT_EQUAL_UINT32(0, d.modes[0].timeoutMs);
    // A lamp's list keeps its entries in their order.
    TEST_ASSERT_EQUAL_UINT8(2, d.lampCount);
    TEST_ASSERT_TRUE(d.lamps[0].color == LampColor::RED);
    TEST_ASSERT_EQUAL_STRING("score > 100", d.lamps[0].when);
    TEST_ASSERT_EQUAL_STRING("left", d.lamps[1].lamp);
    TEST_ASSERT_TRUE(d.lamps[1].color == LampColor::BLUE);
    TEST_ASSERT_NULL(d.lamps[1].when);
    const GameDefinition::Object* o = d.objects;
    TEST_ASSERT_EQUAL_STRING("limit * 2s", o[0].msLine);
    TEST_ASSERT_EQUAL_STRING("1500ms + limit", o[1].msLine);
    TEST_ASSERT_TRUE(o[2].kind == RuleKind::SEQUENCE);
    TEST_ASSERT_EQUAL_UINT32(0, o[2].ms);
    TEST_ASSERT_EQUAL_UINT16(2, o[2].breaks.count);
    TEST_ASSERT_EQUAL_STRING("screen_tapped{score > 5}", d.texts[o[2].breaks.first + 1]);
    TEST_ASSERT_TRUE(o[3].kind == RuleKind::AWARDS);
    TEST_ASSERT_EQUAL_UINT16(3, o[3].conditions.count);
    // An award's number counts from 0, as the source of its event does.
    TEST_ASSERT_NULL(d.texts[o[3].conditions.first + 1]);
    TEST_ASSERT_EQUAL_STRING("score > 10", d.texts[o[3].conditions.first + 2]);
    TEST_ASSERT_TRUE(o[4].kind == RuleKind::HURRY);
    TEST_ASSERT_EQUAL_INT64(1000, o[4].from);
    TEST_ASSERT_EQUAL_STRING("limit * 10", o[4].toLine);
    TEST_ASSERT_EQUAL_STRING("limit * 1s", o[4].msLine);
}

static void testMistakes() {
    // A game without game.yml.
    std::vector<std::string> seen = load("nowhere", false);
    TEST_ASSERT_EQUAL_size_t(1, seen.size());
    TEST_ASSERT_EQUAL_STRING("game.yml:0:0: missing", seen[0].c_str());
    put("wrong",
        {
            {"game.yml", "format: 2\n"
                         "players: many\n"
                         "settings: {level: {label: Level}}\n"
                         "colors: 3\n"
                         "variables:\n"
                         "  score: {scope: team, value: [1, 2], size: 3}\n"
                         "intro: [score = 1]\n"
                         "combos: {spin: {within: 1s}}\n"
                         "shots: {lane: {event: screen_tapped, from: middle}}\n"
                         "card:\n"
                         "  - {title: A, shots: [nowhere], explore: nomode}\n"},
            {"modes/a.yml", "priority: 300\n"
                            "awards: {p: {count: 2, when: {3: score > 1}}}\n"
                            "runs: ball\n"
                            "slide: play\n"
                            "lights: a\n"
                            "lamps: {left: pink, right: {when: score > 1},"
                            " top: {color: off, effect: glow}}\n"
                            "counters: {hits: {target: 2}}\n"
                            "on:\n"
                            "  screen_tapped:\n"
                            "    - after soon: [stop]\n"
                            "  screen_held: {take: maybe}\n"
                            "loud: true\n"
                            "kind: tally\n"
                            "choices: {pick: {time: 1s}}\n"
                            "steps:\n"
                            "  - {text: \"Hit {hits.count} and {ghost}.\", shots: [nowhere],"
                            " object: ghost}\n"
                            "  - {shots: lane}\n"},
            {"modes/b.yml", "priority: [1\n"},
        });
    seen = load("wrong", false);
    const char* const expected[] = {
        "game.yml:1:1: format 2 needs a newer firmware",
        "game.yml:2:1: \"many\": a whole number from 1 to 4 expected",
        "game.yml:3:12: setting \"level\": default missing",
        "game.yml:4:1: key \"colors\" unknown",
        "game.yml:6:11: scope \"team\" unknown",
        "game.yml:6:3: \"score\": 2 start values for 3 entries",
        "game.yml:7:1: \"intro\": a section expected",
        "game.yml:8:10: combo \"spin\": shots missing",
        "game.yml:9:38: from \"middle\" unknown, left or right expected",
        "game.yml:11:5: card line: text missing",
        "game.yml:11:5: card line \"A\": shot \"nowhere\" unknown",
        "game.yml:11:5: card line \"A\": mode \"nomode\" unknown",
        "game.yml:0:0: title missing",
        "modes/a.yml:1:1: \"300\": a whole number from 0 to 255 expected",
        "modes/a.yml:2:31: awards \"p\": \"3\" is no award's number",
        "modes/a.yml:3:1: runs \"ball\" unknown, play expected",
        "modes/a.yml:4:1: slide \"play\" names no .yml file",
        "modes/a.yml:5:1: lights \"a\" names no .lights file",
        "modes/a.yml:6:9: color \"pink\" unknown",
        "modes/a.yml:6:21: lamp \"right\": color missing",
        "modes/a.yml:6:65: effect \"glow\" unknown",
        "modes/a.yml:7:12: \"hits\": events missing",
        "modes/a.yml:10:7: \"after soon\": a time such as after 1500ms expected",
        "modes/a.yml:11:17: \"maybe\": true or false expected",
        "modes/a.yml:11:3: \"screen_held\": do missing",
        "modes/a.yml:12:1: key \"loud\" unknown",
        "modes/a.yml:13:1: kind \"tally\" unknown, bonus expected",
        "modes/a.yml:14:11: choice \"pick\": options missing",
        "modes/a.yml:16:6: figure \"hits.count\" unknown",
        "modes/a.yml:16:6: figure \"ghost\" unknown",
        "modes/a.yml:16:53: step 1: shot \"nowhere\" unknown",
        "modes/a.yml:16:63: step 1: object \"ghost\" unknown",
        "modes/a.yml:17:5: step 2: text missing",
    };
    for (const char* text : expected) {
        TEST_ASSERT_TRUE_MESSAGE(std::find(seen.begin(), seen.end(), text) != seen.end(), text);
    }
    // The broken file b.yml adds the one problem the tree finds in it.
    TEST_ASSERT_EQUAL_size_t(sizeof expected / sizeof expected[0] + 1, seen.size());
    TEST_ASSERT_TRUE(std::any_of(seen.begin(), seen.end(), [](const std::string& t) {
        return t.rfind("modes/b.yml", 0) == 0;
    }));
    // A file past the loader's room.
    put("large", {{"game.yml",
                   "format: 1\ntitle: L\n# " + std::string(GameLoader::FILE_BYTES, 'x') + "\n"}});
    seen = load("large", false);
    TEST_ASSERT_EQUAL_size_t(1, seen.size());
    TEST_ASSERT_EQUAL_STRING("game.yml:0:0: larger than 16384 bytes", seen[0].c_str());
}

// Walks a key and the keys below it, and counts each that has no description.
static uint32_t undescribed(const GameKeys::Key& key, uint8_t depth) {
    uint32_t missing = key.about == nullptr || key.about[0] == '\0' ? 1 : 0;
    // The tables nest six deep at most: a file, the options, an option, its choices, a choice and
    // its start values.
    if (depth == 0) {
        return missing;
    }
    for (uint8_t i = 0; i < key.keyCount; ++i) {
        missing += undescribed(key.keys[i], uint8_t(depth - 1));
    }
    return missing;
}

static void testKeys() {
    using Value = GameKeys::Value;
    const GameKeys::Key& game = GameKeys::gameFile();
    const GameKeys::Key* players = GameKeys::find(game, "players");
    TEST_ASSERT_NOT_NULL(players);
    TEST_ASSERT_EQUAL(Value::WHOLE, players->value);
    TEST_ASSERT_EQUAL_INT64(1, players->min);
    TEST_ASSERT_EQUAL_INT64(Game::MAX_PLAYERS, players->max);
    TEST_ASSERT_TRUE(GameKeys::find(game, "format")->required);
    TEST_ASSERT_EQUAL(Value::WHOLE_OR_NAME, GameKeys::find(game, "balls")->value);
    TEST_ASSERT_NULL(GameKeys::find(game, "colour"));
    // A variable is a section whose short form is its starting value.
    const GameKeys::Key* variable = GameKeys::entry(game, "variables");
    TEST_ASSERT_NOT_NULL(variable);
    TEST_ASSERT_EQUAL(Value::WHOLE, variable->shortForm);
    TEST_ASSERT_EQUAL(Value::CHOICE, GameKeys::find(*variable, "scope")->value);
    TEST_ASSERT_EQUAL_UINT8(4, GameKeys::find(*variable, "scope")->choiceCount);
    // An entry exists only for a named key or a list, and find() reads only a section.
    TEST_ASSERT_NULL(GameKeys::entry(game, "title"));
    TEST_ASSERT_NULL(GameKeys::find(*players, "min"));
    const GameKeys::Key& mode = GameKeys::modeFile();
    const GameKeys::Key* timer = GameKeys::entry(mode, "timers");
    TEST_ASSERT_EQUAL(Value::DURATION_OR_LINE, timer->shortForm);
    TEST_ASSERT_TRUE(GameKeys::find(*timer, "time")->required);
    TEST_ASSERT_NULL(GameKeys::find(*GameKeys::entry(mode, "accruals"), "target"));
    TEST_ASSERT_EQUAL(Value::HANDLERS, GameKeys::find(mode, "on")->value);
    TEST_ASSERT_EQUAL(Value::LIGHTS, GameKeys::find(mode, "lights")->value);
    TEST_ASSERT_EQUAL(Value::CHOICE, GameKeys::find(mode, "kind")->value);
    TEST_ASSERT_EQUAL(Value::TIMED_LINES, GameKeys::find(GameKeys::handler(), "do")->value);
    // The rule card and a mode's steps are lists, each item a section with a required text.
    TEST_ASSERT_EQUAL(Value::LIST, GameKeys::find(game, "card")->value);
    TEST_ASSERT_TRUE(GameKeys::find(*GameKeys::entry(game, "card"), "text")->required);
    TEST_ASSERT_EQUAL(Value::LIST, GameKeys::find(mode, "steps")->value);
    TEST_ASSERT_TRUE(GameKeys::find(*GameKeys::entry(mode, "steps"), "text")->required);
    TEST_ASSERT_EQUAL(Value::CHOICE,
                      GameKeys::find(*GameKeys::entry(game, "shots"), "from")->value);
    // An option's choices name their goal and their start values.
    const GameKeys::Key* option = GameKeys::entry(game, "options");
    TEST_ASSERT_NOT_NULL(option);
    TEST_ASSERT_TRUE(GameKeys::find(*option, "label")->required);
    const GameKeys::Key* choice = GameKeys::entry(*option, "choices");
    TEST_ASSERT_NOT_NULL(choice);
    TEST_ASSERT_EQUAL(Value::SECTION, GameKeys::find(*choice, "goal")->value);
    TEST_ASSERT_EQUAL(Value::WHOLE_OR_NAME, GameKeys::entry(*choice, "set")->value);
    TEST_ASSERT_EQUAL(Value::CHOICE, GameKeys::find(game, "high_scores")->value);
    TEST_ASSERT_EQUAL_UINT8(3, GameKeys::find(game, "high_scores")->choiceCount);
    TEST_ASSERT_EQUAL(Value::DURATION,
                      GameKeys::find(*GameKeys::find(game, "goal"), "within")->value);
    TEST_ASSERT_EQUAL(Value::CHOICE,
                      GameKeys::find(*GameKeys::entry(game, "settings"), "scores")->value);
    TEST_ASSERT_EQUAL(Value::TEXT, GameKeys::find(*GameKeys::entry(game, "card"), "when")->value);
    // The options nest deepest: an option's choice's start value.
    TEST_ASSERT_EQUAL_UINT32(0, undescribed(game, 6));
    TEST_ASSERT_EQUAL_UINT32(0, undescribed(mode, 3));
    TEST_ASSERT_EQUAL_UINT32(0, undescribed(GameKeys::handler(), 1));
}

static void testRoom() {
    // Twelve modes of 100 lines of 45 characters each hold more than the loader's room.
    constexpr int MODES = 12;
    constexpr int LINES = 100;
    std::map<std::string, std::string> files = {{"game.yml", "format: 1\ntitle: Room\n"}};
    for (int m = 0; m < MODES; ++m) {
        std::string text = "on:\n  screen_tapped:\n";
        for (int i = 0; i < LINES; ++i) {
            text += "    - score += " + std::string(36, char('a' + m)) + "\n";
        }
        files["modes/m" + std::string(m < 10 ? "0" : "") + std::to_string(m) + ".yml"] = text;
    }
    put("room", files);
    const std::vector<std::string> seen = load("room", false);
    TEST_ASSERT_EQUAL_size_t(1, seen.size());
    TEST_ASSERT_EQUAL_STRING("modes/m10.yml:0:0: more than 49152 bytes of names and lines",
                             seen[0].c_str());
}

static void testSlides() {
    const std::string slide = "page:\n"
                              "  - label: {name: score, text: \"{score}\"}\n";
    put("shown", {
                     {"game.yml", "format: 1\ntitle: Shown\nvariables: {score: 0}\n"},
                     {"modes/base.yml", "priority: 0\nslide: board.yml\n"},
                     {"modes/bonus.yml", "priority: 10\nslide: board.yml\n"},
                     {"slides/board.yml", slide},
                 });
    load("shown", true);
    const SlideLayout* board = viewFiles().find("shown/board");
    TEST_ASSERT_NOT_NULL(board);
    TEST_ASSERT_EQUAL_UINT16(1, board->size());
    // A game whose slide holds a mistake, and one whose mode names a slide the card lacks.
    put("unshown", {
                       {"game.yml", "format: 1\ntitle: Unshown\nvariables: {score: 0}\n"},
                       {"modes/base.yml", "priority: 0\nslide: board.yml\n"},
                       {"modes/gone.yml", "priority: 10\nslide: gone.yml\n"},
                       {"slides/board.yml", "page:\n  - label: {colour: red}\n"},
                   });
    const std::vector<std::string> seen = load("unshown", false);
    TEST_ASSERT_EQUAL_size_t(1, seen.size());
    TEST_ASSERT_EQUAL_STRING("slides/board.yml:2:13", seen[0].substr(0, 21).c_str());
    // The earlier game's slide gave its place back.
    TEST_ASSERT_NULL(viewFiles().find("shown/board"));
    TEST_ASSERT_NULL(viewFiles().find("unshown/gone"));
    // The card's games check a slide against the slides read with the game.
    Game* shown = cardGames.offer("shown");
    TEST_ASSERT_NULL(shown->mistake());
    put("lacking", {
                       {"game.yml", "format: 1\ntitle: Lacking\n"},
                       {"modes/base.yml", "priority: 0\nslide: gone.yml\n"},
                   });
    Game* lacking = cardGames.offer("lacking");
    TEST_ASSERT_NOT_NULL(lacking->mistake());
    TEST_ASSERT_EQUAL_STRING("mode \"base\": slide \"gone\" unknown", lacking->mistake()->text);
}

// Plays the lamps to the clock and gets the color of the lamp left, LED 0 of chain A.
static CRGB leftLamp() {
    lamps.update(GPT2_CNT);
    return lighting.chain(0)[0];
}

static void testLights() {
    const std::string glow = "name: glow\n"
                             "length: 1000\n"
                             "steps:\n"
                             "  - {at: 0, lamps: left, effect: set, a: red}\n";
    put("lit", {
                   {"game.yml", "format: 1\ntitle: Lit\nvariables: {score: 0}\n"},
                   {"modes/base.yml", "priority: 0\nlights: glow.lights\n"},
                   {"lights/glow.lights", glow},
               });
    load("lit", true);
    TEST_ASSERT_EQUAL_UINT8(1, lights.count());
    TEST_ASSERT_NOT_NULL(lights.find("lit", "base"));
    // The light show plays while the mode runs and leaves the lamp with it.
    Game* lit = cardGames.offer("lit");
    TEST_ASSERT_NULL(lit->mistake());
    FileSystemAccess::use(files, lit->id());
    lit->start(machine);
    later(*lit, 1);
    lit->play();
    later(*lit, 100);
    const CRGB shown = leftLamp();
    TEST_ASSERT_TRUE(shown.r > 0 && shown.g == 0 && shown.b == 0);
    lit->stop();
    later(*lit, 100);
    TEST_ASSERT_TRUE(leftLamp() == CRGB(0, 0, 0));
    // A light show the card lacks is unknown to the check, and the first game's light show gave
    // its place back.
    put("dark", {
                    {"game.yml", "format: 1\ntitle: Dark\n"},
                    {"modes/base.yml", "priority: 0\nlights: gone.lights\n"},
                });
    Game* dark = cardGames.offer("dark");
    TEST_ASSERT_NOT_NULL(dark->mistake());
    TEST_ASSERT_EQUAL_STRING("mode \"base\": lights \"gone\" unknown", dark->mistake()->text);
    TEST_ASSERT_NULL(lights.find("lit", "base"));
    // A light show with a mistake is reported with its file, and the light shows past the
    // players are reported once.
    std::map<std::string, std::string> many = {
        {"game.yml", "format: 1\ntitle: Many\n"},
        {"lights/glow.lights", glow},
        {"lights/bad.lights", "name: bad\nsteps:\n  - {at: 0, lamps: left, effect: wobble}\n"},
    };
    for (uint8_t m = 0; m <= GameLights::SHOWS; ++m) {
        many["modes/m" + std::to_string(m) + ".yml"] = "priority: " + std::to_string(m) +
                                                       "\nlights: " + (m == 0 ? "bad" : "glow") +
                                                       ".lights\n";
    }
    put("many", many);
    const std::vector<std::string> seen = load("many", false);
    TEST_ASSERT_EQUAL_size_t(2, seen.size());
    TEST_ASSERT_EQUAL_STRING("lights/bad.lights:3", seen[0].substr(0, 19).c_str());
    TEST_ASSERT_EQUAL_STRING("lights/glow.lights:0:0: more than 4 light shows", seen[1].c_str());
    TEST_ASSERT_EQUAL_UINT8(GameLights::SHOWS, lights.count());
}

static void testCardGames() {
    put("good",
        {
            {"game.yml", "format: 1\ntitle: Good Game\nneeds: [bells]\nvariables: {score: 0}\n"
                         "settings: {level: {label: Level, default: 2, min: 1, max: 3}}\n"},
            {"modes/base.yml", "priority: 0\non: {screen_tapped: score += 10}\n"},
        });
    put("bad", {
                   {"game.yml", "format: 1\ntitle: Bad Game\nvariables: {score: 0}\n"},
                   {"modes/base.yml", "priority: 0\nlamps: {nowhere: red}\n"},
               });
    put("unread", {{"game.yml", "title: Unread\n"}});
    Game* good = cardGames.offer("good");
    TEST_ASSERT_NOT_NULL(good);
    TEST_ASSERT_EQUAL_STRING("good", good->id());
    TEST_ASSERT_EQUAL_STRING("Good Game", good->title());
    TEST_ASSERT_NULL(good->mistake());
    // A mistake of the check and a mistake of the files stay with their game.
    Game* bad = cardGames.offer("bad");
    TEST_ASSERT_NOT_NULL(bad->mistake());
    TEST_ASSERT_EQUAL_STRING("modes/base.yml", bad->mistake()->file);
    TEST_ASSERT_EQUAL_UINT16(2, bad->mistake()->line);
    TEST_ASSERT_EQUAL_STRING("mode \"base\": lamp \"nowhere\" unknown", bad->mistake()->text);
    Game* unread = cardGames.offer("unread");
    TEST_ASSERT_EQUAL_STRING("Unread", unread->title());
    TEST_ASSERT_EQUAL_STRING("game.yml:0:0", (std::string(unread->mistake()->file) + ":" +
                                              std::to_string(unread->mistake()->line) + ":" +
                                              std::to_string(unread->mistake()->column))
                                                 .c_str());
    TEST_ASSERT_EQUAL_STRING("format missing", unread->mistake()->text);
    // A game keeps the count of its settings and its needs while another game is bound.
    TEST_ASSERT_EQUAL_UINT8(1, good->settingCount());
    TEST_ASSERT_EQUAL_UINT8(0, bad->settingCount());
    TEST_ASSERT_TRUE(good->needs().has(MachinePart::BELLS));
    TEST_ASSERT_TRUE(bad->needs().empty());
    // A second offer reads nothing.
    const uint32_t opened = card.reads;
    TEST_ASSERT_EQUAL_PTR(good, cardGames.offer("good"));
    TEST_ASSERT_EQUAL_UINT32(opened, card.reads);
    // The good game runs after another was read, so its files are read anew.
    FileSystemAccess::use(files, good->id());
    good->start(machine);
    TEST_ASSERT_TRUE(card.reads > opened);
    service.serveAll();
    later(*good, 1);
    good->play();
    hand(*good, EventType::SCREEN_TAPPED);
    later(*good, 1);
    TEST_ASSERT_EQUAL_INT64(10, good->score(0));
    // Another game of the card has no values while the good one runs.
    size_t count = 1;
    TEST_ASSERT_NULL(bad->slideValues(count));
    TEST_ASSERT_EQUAL_size_t(0, count);
    good->stop();
    // A start of the same game again reads nothing.
    const uint32_t before = card.reads;
    good->start(machine);
    TEST_ASSERT_EQUAL_UINT32(before, card.reads);
    good->stop();
    // Reading the settings of a game binds it, so its values follow.
    put("other", {{"game.yml", "format: 1\ntitle: Other\n"}, {"modes/base.yml", "priority: 0\n"}});
    TEST_ASSERT_NULL(cardGames.offer("other")->mistake());
    TEST_ASSERT_EQUAL_UINT8(1, good->settingCount());
    TEST_ASSERT_TRUE(good->readSettings(files, nullptr));
    TEST_ASSERT_EQUAL_INT32(2, good->settingValue(0));
    // The list holds GAMES games.
    for (uint8_t i = cardGames.count(); i < CardGames::GAMES; ++i) {
        TEST_ASSERT_NOT_NULL(cardGames.offer(("more" + std::to_string(i)).c_str()));
    }
    TEST_ASSERT_NULL(cardGames.offer("past"));
}

// Free play as the C++ game and as the game files, too large for the stack.
static GameInterpreter builtIn(FREE_PLAY_ID, FREE_PLAY_TITLE, defineFreePlay);

// Reads free play's files from the repository onto the card.
static void putFreePlay() {
    const std::string here = __FILE__;
    const std::string folder = here.substr(0, here.find_last_of("/\\") + 1) + "free-play/";
    for (const char* path : {"game.yml", "modes/play.yml"}) {
        std::ifstream in(folder + path, std::ios::binary);
        TEST_ASSERT_TRUE_MESSAGE(in.good(), path);
        card.files[std::string("/games/free-play/") + path] =
            std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    }
}

// Fills a definition from free play's files.
struct FreePlayFiles : GameSource {
    void fill(GameDefinition& d) override {
        Mistakes report;
        TEST_ASSERT_TRUE_MESSAGE(loader.load(FREE_PLAY_ID, d, report),
                                 report.seen.empty() ? "" : report.seen[0].c_str());
    }
};

static void testReplay() {
    putFreePlay();
    static FreePlayFiles source;
    static GameInterpreter fromFiles(FREE_PLAY_ID, FREE_PLAY_TITLE, source);
    GameInterpreter* const games[] = {&builtIn, &fromFiles};
    for (GameInterpreter* g : games) {
        Mistakes report;
        TEST_ASSERT_TRUE_MESSAGE(g->check(machine, report),
                                 report.seen.empty() ? "" : report.seen[0].c_str());
    }
    // Both games name the same values for their slides.
    size_t builtCount = 0;
    size_t fileCount = 0;
    const char* const* builtNames = builtIn.slideValues(builtCount);
    const char* const* fileNames = fromFiles.slideValues(fileCount);
    TEST_ASSERT_EQUAL_size_t(builtCount, fileCount);
    for (size_t i = 0; i < builtCount; ++i) {
        TEST_ASSERT_EQUAL_STRING(builtNames[i], fileNames[i]);
    }
    // The same events at the same times reach the same scores, players and modes.
    struct Step {
        EventType type;
        bool join;
    };
    const Step steps[] = {
        {EventType::SCREEN_TAPPED, false}, {EventType::TOGGLE_SWITCHED, false},
        {EventType::SCREEN_TAPPED, true},  {EventType::SCREEN_TAPPED, false},
        {EventType::SCREEN_HELD, false},   {EventType::TOGGLE_SWITCHED, false},
        {EventType::SCREEN_HELD, false},
    };
    constexpr size_t STEPS = sizeof steps / sizeof steps[0];
    int64_t scores[2][Game::MAX_PLAYERS] = {};
    uint8_t players[2] = {};
    bool done[2] = {};
    bool running[2][STEPS] = {};
    for (size_t g = 0; g < 2; ++g) {
        GameInterpreter& game = *games[g];
        FileSystemAccess::use(files, game.id());
        game.seed(1);
        game.start(machine);
        service.serveAll();
        later(game, 1);
        game.play();
        for (size_t i = 0; i < STEPS; ++i) {
            if (steps[i].join) {
                game.addPlayer();
            }
            hand(game, steps[i].type);
            later(game, 1);
            running[g][i] = game.running(FREE_PLAY_MODE);
        }
        players[g] = game.players();
        for (uint8_t p = 0; p < game.players(); ++p) {
            scores[g][p] = game.score(p);
        }
        done[g] = game.done();
        game.stop();
    }
    TEST_ASSERT_EQUAL_UINT8(2, players[0]);
    TEST_ASSERT_EQUAL_UINT8(players[0], players[1]);
    TEST_ASSERT_TRUE(done[0]);
    TEST_ASSERT_EQUAL(done[0], done[1]);
    TEST_ASSERT_TRUE(running[0][0]);
    for (size_t i = 0; i < STEPS; ++i) {
        TEST_ASSERT_EQUAL(running[0][i], running[1][i]);
    }
    TEST_ASSERT_EQUAL_INT64(4 * FREE_PLAY_POINTS, scores[0][0]);
    TEST_ASSERT_EQUAL_INT64(FREE_PLAY_POINTS, scores[0][1]);
    TEST_ASSERT_EQUAL_INT64_ARRAY(scores[0], scores[1], Game::MAX_PLAYERS);
}

// Fills a card line's text of the definition read last.
static std::string filled(uint8_t line, const int32_t* settings) {
    char out[160];
    uint8_t mode = GameDefinition::GAME;
    for (uint8_t m = 0; m < definition.modeCount; ++m) {
        if (definition.card[line].explore != nullptr &&
            strcmp(definition.modes[m].name, definition.card[line].explore) == 0) {
            mode = m;
        }
    }
    fillFigures(definition, settings, nullptr, mode, definition.card[line].text, out, sizeof out);
    return out;
}

static void testCardFigures() {
    put("figures",
        {
            {"game.yml", "format: 1\n"
                         "title: Figures\n"
                         "balls: rounds\n"
                         "settings:\n"
                         "  rounds: {label: Balls, default: 3, min: 1, max: 5}\n"
                         "  level: {label: Difficulty, default: hard, options: [easy, hard]}\n"
                         "variables:\n"
                         "  score: 0\n"
                         "  ramp_points: 1234567\n"
                         "  penalty: -2500\n"
                         "shots:\n"
                         "  lane: {event: \"top_lane_passed:1\", lamp: left}\n"
                         "card:\n"
                         "  - {title: RAMP, text: \"Scores {ramp_points}, loses {penalty}.\","
                         " shots: [lane]}\n"
                         "  - {title: HUNT, text: \"{hits.target} hits in {hunt.timeout} or "
                         "{clock.time}, {rounds} balls, {level}.\", shots: [lane], explore: hunt}\n"
                         "  - {title: OPEN, text: \"Stays {open\", shots: [lane]}\n"},
            {"modes/base.yml", "priority: 0\n"
                               "runs: play\n"
                               "on:\n"
                               "  shot.lane.hit: score += ramp_points\n"},
            {"modes/hunt.yml", "priority: 10\n"
                               "start_on: [shot.lane.hit]\n"
                               "timeout: 1500ms\n"
                               "steps:\n"
                               "  - {text: \"Hit it.\", shots: [lane]}\n"
                               "timers:\n"
                               "  clock: {time: 20s}\n"
                               "counters:\n"
                               "  hits: {events: shot.lane.hit, target: 3}\n"},
        });
    // The unclosed brace is the one mistake.
    const std::vector<std::string> seen = load("figures", false);
    TEST_ASSERT_EQUAL_size_t(1, seen.size());
    TEST_ASSERT_EQUAL_STRING("game.yml:16:5: \"Stays {open\": a figure without its }",
                             seen[0].c_str());
    TEST_ASSERT_EQUAL_STRING("Scores 1,234,567, loses -2,500.", filled(0, nullptr).c_str());
    TEST_ASSERT_EQUAL_STRING("3 hits in 1500ms or 20s, 3 balls, hard.", filled(1, nullptr).c_str());
    const int32_t settings[] = {5, 0};
    TEST_ASSERT_EQUAL_STRING("3 hits in 1500ms or 20s, 5 balls, easy.",
                             filled(1, settings).c_str());
    TEST_ASSERT_EQUAL_STRING("Stays {open", filled(2, nullptr).c_str());
    // A name the game lacks is reported and stays as written.
    put("figures", {{"game.yml", "format: 1\n"
                                 "title: Figures\n"
                                 "variables: {score: 0}\n"
                                 "card:\n"
                                 "  - {title: RAMP, text: \"Scores {nothing}.\"}\n"},
                    {"modes/base.yml", "priority: 0\nruns: play\n"},
                    {"modes/hunt.yml", "priority: 10\n"}});
    const std::vector<std::string> unknown = load("figures", false);
    TEST_ASSERT_EQUAL_size_t(1, unknown.size());
    TEST_ASSERT_EQUAL_STRING("game.yml:5:5: figure \"nothing\" unknown", unknown[0].c_str());
    TEST_ASSERT_EQUAL_STRING("Scores {nothing}.", filled(0, nullptr).c_str());
}

// Polar Circus, a game of the test's folder
constexpr char LARGE_ID[] = "polar-circus";
constexpr char LARGE_TITLE[] = "Polar Circus";
constexpr ModeName LARGE_BASE{"base"};
constexpr ModeName LARGE_ACADEMY{"academy"};
constexpr ModeName LARGE_TRYOUTS{"tryouts"};   // the first green ramp of a game starts it
constexpr uint8_t GREEN_RAMP = 1;              // the ramp_passed source of the green ramp

// Reads a game's folder beside this file onto the card under /games/<id>/, every file of it.
static void putFolder(const char* id) {
    const std::string here = __FILE__;
    const std::filesystem::path folder =
        std::filesystem::path(here.substr(0, here.find_last_of("/\\") + 1)) / id;
    TEST_ASSERT_TRUE_MESSAGE(std::filesystem::is_directory(folder), id);
    for (const auto& entry : std::filesystem::recursive_directory_iterator(folder)) {
        if (!entry.is_regular_file()) {
            continue;
        }
        std::ifstream in(entry.path(), std::ios::binary);
        const std::string path = entry.path().lexically_relative(folder).generic_string();
        card.files["/games/" + std::string(id) + "/" + path] =
            std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    }
}

// Fills a definition from Polar Circus's files.
struct LargeFiles : GameSource {
    void fill(GameDefinition& d) override {
        Mistakes report;
        TEST_ASSERT_TRUE_MESSAGE(loader.load(LARGE_ID, d, report),
                                 report.seen.empty() ? "" : report.seen[0].c_str());
    }
};

static void testLargeGame() {
    // The machine config the firmware carries, as it lands on a card, and lamps from it.
    const std::string here = __FILE__;
    const std::string path =
        here.substr(0, here.find_last_of("/\\") + 1) + "../../src/resources/config.yml";
    std::ifstream in(path, std::ios::binary);
    TEST_ASSERT_TRUE_MESSAGE(in.good(), path.c_str());
    card.files[Config::PATH] =
        std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    static Config machineConfig(files);
    machineConfig.begin();
    static LampConfig lampConfig;
    lampSettings(machineConfig, lampConfig);
    static Lighting configLighting;
    static Lamps configLamps(configLighting);
    Lighting::Settings chains;
    TEST_ASSERT_TRUE(Lamps::chainLeds(lampConfig.settings, chains.leds));
    configLighting.configure(chains);
    configLamps.configure(lampConfig.settings);
    TEST_ASSERT_TRUE(configLighting.begin());
    TEST_ASSERT_TRUE(configLamps.begin());
    static Machine onConfig{screen, sounds, configLamps, player, files, seaLion, viewFiles()};
    machineShotSettings(machineConfig, machineShots);
    // The game passes its check against those lamps.
    putFolder(LARGE_ID);
    static LargeFiles source;
    static GameInterpreter game(LARGE_ID, LARGE_TITLE, source);
    Mistakes report;
    TEST_ASSERT_TRUE_MESSAGE(game.check(onConfig, report),
                             report.seen.empty() ? "" : report.seen[0].c_str());
    TEST_ASSERT_TRUE(report.seen.empty());
    // Both base modes run, and the green ramp scores and starts the tryouts.
    FileSystemAccess::use(files, game.id());
    game.seed(1);
    game.start(onConfig);
    service.serveAll();
    later(game, 1);
    game.play();
    later(game, 1);
    TEST_ASSERT_TRUE(game.running(LARGE_BASE));
    TEST_ASSERT_TRUE(game.running(LARGE_ACADEMY));
    TEST_ASSERT_FALSE(game.running(LARGE_TRYOUTS));
    hand(game, EventType::RAMP_PASSED, GREEN_RAMP);
    later(game, 1);
    TEST_ASSERT_TRUE(game.running(LARGE_TRYOUTS));
    TEST_ASSERT_TRUE(game.score(0) > 0);
    game.stop();
    machineShots.clear();
    card.files.erase(Config::PATH);
}

// Reads a game from the card for the interpreter, and keeps the loader's mistakes.
struct CardSource : GameSource {
    const char* id = "";
    std::vector<std::string> seen;

    void fill(GameDefinition& d) override {
        Mistakes report;
        loader.load(id, d, report);
        seen = report.seen;
    }
};

// Reads a game from the card and checks it, and gives the mistakes of the loader and the check.
static std::vector<std::string> checked(const char* id) {
    CardSource source;
    source.id = id;
    const auto game = std::make_unique<GameInterpreter>(id, id, source);
    Mistakes report;
    game->check(machine, report);
    std::vector<std::string> seen = source.seen;
    seen.insert(seen.end(), report.seen.begin(), report.seen.end());
    return seen;
}

// The concept's CLASSIC, with a timed choice besides the challenge.
static const char CLASSIC[] =
    "format: 1\n"
    "title: CLASSIC\n"
    "players: 4\n"
    "balls: 3\n"
    "high_scores: none\n"
    "settings:\n"
    "  music: {label: Music, default: \"on\", options: [\"off\", \"on\"], scores: shared}\n"
    "goal:\n"
    "  reach: score >= 1000\n"
    "variables:\n"
    "  score: 0\n"
    "  ramp_points: 100\n"
    "  save_s: 6\n"
    "options:\n"
    "  play:\n"
    "    label: GAME\n"
    "    choices:\n"
    "      standard: {label: STANDARD, about: \"Reach 1000 points.\"}\n"
    "      challenge: {label: 1000 CHALLENGE, about: \"The clock counts.\", high_scores: time}\n"
    "      timed: {label: 3 MINUTES, goal: {within: 3min, pause: drain}}\n"
    "  difficulty:\n"
    "    label: DIFFICULTY\n"
    "    default: normal\n"
    "    choices:\n"
    "      easy: {label: EASY, set: {balls: 5, save_s: 10}}\n"
    "      normal: {label: NORMAL, set: {balls: 3, save_s: 6}}\n"
    "      hard: {label: HARD, set: {balls: 2, save_s: 0, ramp_points: 50}}\n"
    "card:\n"
    "  - {title: CHALLENGE, text: \"Reach 1000 against the clock.\","
    " when: option.play.challenge}\n";

static void testOptions() {
    using Scores = GameDefinition::Scores;
    put("classic", {{"game.yml", CLASSIC}, {"modes/base.yml", "priority: 0\nruns: play\n"}});
    TEST_ASSERT_TRUE(load("classic", true).empty());
    const GameDefinition& d = definition;
    TEST_ASSERT_TRUE(d.goal.named);
    TEST_ASSERT_EQUAL_STRING("score >= 1000", d.goal.reach);
    TEST_ASSERT_EQUAL_UINT32(0, d.goal.withinMs);
    TEST_ASSERT_EQUAL(Scores::NONE, d.scores);
    TEST_ASSERT_TRUE(d.settings[0].shared);
    TEST_ASSERT_EQUAL_STRING("option.play.challenge", d.card[0].when);
    TEST_ASSERT_EQUAL_UINT8(2, d.optionCount);
    const GameDefinition::Option& play = d.options[0];
    TEST_ASSERT_EQUAL_STRING("play", play.name);
    TEST_ASSERT_EQUAL_STRING("GAME", play.label);
    TEST_ASSERT_EQUAL_UINT8(0, play.start);
    TEST_ASSERT_FALSE(play.shared);
    TEST_ASSERT_EQUAL_UINT8(3, play.choiceCount);
    TEST_ASSERT_EQUAL_STRING("standard", play.choices[0].name);
    TEST_ASSERT_EQUAL_STRING("Reach 1000 points.", play.choices[0].about);
    TEST_ASSERT_FALSE(play.choices[0].setsScores);
    TEST_ASSERT_FALSE(play.choices[0].goal.named);
    TEST_ASSERT_EQUAL_STRING("1000 CHALLENGE", play.choices[1].label);
    TEST_ASSERT_TRUE(play.choices[1].setsScores);
    TEST_ASSERT_EQUAL(Scores::TIME, play.choices[1].scores);
    const GameDefinition::Goal& timed = play.choices[2].goal;
    TEST_ASSERT_TRUE(timed.named);
    TEST_ASSERT_NULL(timed.reach);
    TEST_ASSERT_EQUAL_UINT32(180000, timed.withinMs);
    TEST_ASSERT_TRUE(timed.pauseOnDrain);
    TEST_ASSERT_NULL(play.choices[2].about);
    const GameDefinition::Option& difficulty = d.options[1];
    TEST_ASSERT_EQUAL_UINT8(1, difficulty.start);
    const GameDefinition::Choice& hard = difficulty.choices[2];
    TEST_ASSERT_TRUE(hard.setsBalls);
    TEST_ASSERT_EQUAL_UINT8(2, hard.balls);
    TEST_ASSERT_EQUAL_UINT8(2, hard.presetCount);
    TEST_ASSERT_EQUAL_STRING("save_s", d.presets[hard.firstPreset].variable);
    TEST_ASSERT_EQUAL_INT64(0, d.presets[hard.firstPreset].value);
    TEST_ASSERT_EQUAL_STRING("ramp_points", d.presets[hard.firstPreset + 1].variable);
    TEST_ASSERT_EQUAL_INT64(50, d.presets[hard.firstPreset + 1].value);
    TEST_ASSERT_EQUAL_STRING("game.yml", d.presets[hard.firstPreset + 1].at.file);
    TEST_ASSERT_EQUAL_UINT16(27, d.presets[hard.firstPreset + 1].at.line);
    TEST_ASSERT_EQUAL_UINT8(1, difficulty.choices[0].presetCount);
    TEST_ASSERT_EQUAL_INT64(10, d.presets[difficulty.choices[0].firstPreset].value);
    TEST_ASSERT_EQUAL_UINT8(4, d.presetCount);
    // The setups pass the check: the challenge keeps a time list at each difficulty.
    std::vector<std::string> seen = checked("classic");
    TEST_ASSERT_TRUE_MESSAGE(seen.empty(), seen.empty() ? "" : seen[0].c_str());
    // A game without options plays until its goal on unlimited balls.
    put("marathon", {{"game.yml", "format: 1\n"
                                  "title: Marathon\n"
                                  "balls: unlimited\n"
                                  "goal: {within: 10min}\n"
                                  "variables: {score: 0}\n"},
                     {"modes/base.yml", "priority: 0\nruns: play\n"}});
    seen = checked("marathon");
    TEST_ASSERT_TRUE_MESSAGE(seen.empty(), seen.empty() ? "" : seen[0].c_str());
    TEST_ASSERT_TRUE(load("marathon", true).empty());
    TEST_ASSERT_EQUAL_UINT8(GameDefinition::UNLIMITED, definition.balls);
    TEST_ASSERT_EQUAL(Scores::SCORE, definition.scores);
    TEST_ASSERT_EQUAL_UINT8(0, definition.optionCount);
}

static void defineNeedy(GameBuilder& game) {
    game.needs(MachinePart::TOGGLE_SWITCH);
}

static void testNeeds() {
    put("needy", {{"game.yml", "format: 1\ntitle: Needy\nneeds: [bells, flipper_buttons]\n"},
                  {"modes/base.yml", "priority: 0\nruns: play\n"}});
    TEST_ASSERT_TRUE(load("needy", true).empty());
    TEST_ASSERT_TRUE(definition.needs.has(MachinePart::BELLS));
    TEST_ASSERT_TRUE(definition.needs.has(MachinePart::FLIPPER_BUTTONS));
    TEST_ASSERT_FALSE(definition.needs.has(MachinePart::TARGETS));
    TEST_ASSERT_FALSE(definition.needs.has(MachinePart::TOGGLE_SWITCH));
    // A machine with bells alone lacks the buttons, and one with every part lacks nothing.
    MachineParts bells;
    bells.add(MachinePart::BELLS);
    bells.add(MachinePart::TARGETS, false);
    const MachineParts lacking = definition.needs.without(bells);
    TEST_ASSERT_TRUE(lacking.has(MachinePart::FLIPPER_BUTTONS));
    TEST_ASSERT_FALSE(lacking.has(MachinePart::BELLS));
    TEST_ASSERT_FALSE(lacking.empty());
    TEST_ASSERT_TRUE(definition.needs.without(MachineParts::all()).empty());
    static GameInterpreter needy("needy-c", "NEEDY", defineNeedy);
    TEST_ASSERT_TRUE(needy.needs().has(MachinePart::TOGGLE_SWITCH));
    TEST_ASSERT_FALSE(needy.needs().has(MachinePart::BELLS));

    put("needs-wrong", {{"game.yml", "format: 1\ntitle: Wrong\nneeds: [bells, magnet]\n"},
                        {"modes/base.yml", "priority: 0\nruns: play\n"}});
    std::vector<std::string> seen = load("needs-wrong", false);
    TEST_ASSERT_EQUAL_size_t(1, seen.size());
    TEST_ASSERT_EQUAL_STRING("game.yml:3:16: needs \"magnet\" unknown, bells, targets, "
                             "flipper_buttons or toggle_switch expected",
                             seen[0].c_str());
    put("needs-text", {{"game.yml", "format: 1\ntitle: Wrong\nneeds: bells\n"},
                       {"modes/base.yml", "priority: 0\nruns: play\n"}});
    seen = load("needs-text", false);
    TEST_ASSERT_EQUAL_size_t(1, seen.size());
    TEST_ASSERT_EQUAL_STRING("game.yml:3:1: needs: a list of parts expected", seen[0].c_str());
}

static void testOptionMistakes() {
    put("options-wrong",
        {{"game.yml", "format: 1\n"
                      "title: Wrong\n"
                      "high_scores: best\n"
                      "goal: {pause: always}\n"
                      "settings:\n"
                      "  music: {label: Music, default: \"on\", options: [\"off\", \"on\"],"
                      " scores: mine}\n"
                      "variables: {score: 0}\n"
                      "options:\n"
                      "  play:\n"
                      "    default: fast\n"
                      "    choices:\n"
                      "      slow: {about: Slow.}\n"
                      "      odd: {label: ODD, set: {balls: many, score: x}, tone: high,"
                      " high_scores: best}\n"
                      "  lone: {label: LONE, choices: {one: {label: ONE}}}\n"
                      "  wide:\n"
                      "    label: WIDE\n"
                      "    choices: {a: {label: A}, b: {label: B}, c: {label: C}, d: {label: D},"
                      " e: {label: E}}\n"
                      "  more: {label: MORE, choices: {a: {label: A}, b: {label: B}}}\n"},
         {"modes/base.yml", "priority: 0\nruns: play\n"}});
    // Each mistake is reported once, the loader's first, then those of the check.
    const char* const wrong[] = {
        "game.yml:3:1: high_scores \"best\" unknown, score, time or none expected",
        "game.yml:4:8: pause \"always\" unknown, drain expected",
        "game.yml:6:64: scores \"mine\" unknown, shared expected",
        "game.yml:12:7: choice \"slow\": label missing",
        "game.yml:13:31: \"many\": a whole number from 1 to 255 expected",
        "game.yml:13:44: \"x\": a whole number from -9223372036854775807 to 9223372036854775807 "
        "expected",
        "game.yml:13:55: key \"tone\" unknown",
        "game.yml:13:67: high_scores \"best\" unknown, score, time or none expected",
        "game.yml:9:3: option \"play\": label missing",
        "game.yml:10:5: option \"play\": default \"fast\" is no choice",
        "game.yml:17:75: option \"wide\": more than 4 choices",
        "game.yml:18:3: options: more than 3",
        "game.yml:4:1: goal: reach or within missing",
        "game.yml:14:3: option \"lone\": 2 to 4 choices expected",
    };
    std::vector<std::string> seen = checked("options-wrong");
    TEST_ASSERT_EQUAL_size_t(sizeof wrong / sizeof wrong[0], seen.size());
    for (size_t i = 0; i < seen.size(); ++i) {
        TEST_ASSERT_EQUAL_STRING(wrong[i], seen[i].c_str());
    }
    put("setups-wrong",
        {{"game.yml", "format: 1\n"
                      "title: Setups\n"
                      "balls: rounds\n"
                      "settings:\n"
                      "  rounds: {label: Balls, default: 3, min: 1, max: 5, scores: shared}\n"
                      "variables:\n"
                      "  score: 0\n"
                      "  plays: {value: 0, scope: machine}\n"
                      "  heroes: {value: [1, 2]}\n"
                      "options:\n"
                      "  play:\n"
                      "    label: GAME\n"
                      "    choices:\n"
                      "      race: {label: RACE, high_scores: time, goal: {within: 2min}}\n"
                      "      endless: {label: ENDLESS, set: {balls: unlimited}}\n"
                      "  level:\n"
                      "    label: LEVEL\n"
                      "    scores: shared\n"
                      "    choices:\n"
                      "      easy: {label: EASY, set: {ghost: 1, plays: 2, heroes: 3, balls: 4}}\n"
                      "      hard: {label: HARD, goal: {reach: score > 5}, high_scores: score,"
                      " set: {score: 1}}\n"
                      "  speed:\n"
                      "    label: SPEED\n"
                      "    choices:\n"
                      "      slow: {label: SLOW, set: {score: 2}}\n"
                      "      fast: {label: FAST}\n"},
         {"modes/base.yml", "priority: 0\nruns: play\n"}});
    // A mistake of a whole setup is reported at the entry that causes it.
    const char* const setups[] = {
        "game.yml:5:3: setting \"rounds\" gives the balls and takes no scores: shared",
        "game.yml:15:7: choice \"endless\": sets balls, which the setting \"rounds\" gives",
        "game.yml:20:7: choice \"easy\": sets balls, which the setting \"rounds\" gives",
        "game.yml:20:7: choice \"easy\": sets balls in an option with scores: shared",
        "game.yml:20:33: choice \"easy\": variable \"ghost\" unknown",
        "game.yml:20:43: choice \"easy\": \"plays\" is a machine variable, which outlives the game",
        "game.yml:20:53: choice \"easy\": \"heroes\" is a list",
        "game.yml:20:7: choices \"endless\" and \"easy\" both set balls",
        "game.yml:21:7: choices \"race\" and \"hard\" both name a goal",
        "game.yml:21:7: choices \"race\" and \"hard\" name different lists of high scores",
        "game.yml:25:33: choices \"hard\" and \"slow\" both set \"score\"",
        "game.yml:14:7: high_scores time without a goal to reach",
    };
    seen = checked("setups-wrong");
    TEST_ASSERT_EQUAL_size_t(sizeof setups / sizeof setups[0], seen.size());
    for (size_t i = 0; i < seen.size(); ++i) {
        TEST_ASSERT_EQUAL_STRING(setups[i], seen[i].c_str());
    }
    put("lists-wrong",
        {{"game.yml", "format: 1\n"
                      "title: Lists\n"
                      "settings:\n"
                      "  laps: {label: Laps, default: 3, min: 1, max: 5}\n"
                      "  music: {label: Music, default: 1, min: 0, max: 99, scores: shared}\n"
                      "variables: {score: 0}\n"
                      "options:\n"
                      "  level:\n"
                      "    label: LEVEL\n"
                      "    choices: {a: {label: A}, b: {label: B}, c: {label: C},"
                      " d: {label: D, set: {balls: unlimited}}}\n"},
         {"modes/base.yml", "priority: 0\nruns: play\n"}});
    // Four levels at five laps keep 20 lists. The music shares its list.
    seen = checked("lists-wrong");
    TEST_ASSERT_EQUAL_size_t(2, seen.size());
    TEST_ASSERT_EQUAL_STRING("game.yml:10:60: balls unlimited without a goal", seen[0].c_str());
    TEST_ASSERT_EQUAL_STRING("game.yml:0:0: more than 16 lists of high scores", seen[1].c_str());
}

// Gets the object of a name in the definition, failing the test where it holds none.
static const GameDefinition::Object& objectOf(const char* name) {
    for (uint8_t i = 0; i < definition.objectCount; ++i) {
        if (strcmp(definition.objects[i].name, name) == 0) {
            return definition.objects[i];
        }
    }
    TEST_FAIL_MESSAGE(name);
    return definition.objects[0];
}

static void testMachineShots() {
    // The config's shots and groups, without a shot that lacks its event and a group's shot the
    // machine lacks.
    card.files[Config::PATH] = "shots:\n"
                               "  lane: {event: \"top_lane_passed:1\", lamp: left, title: Lane}\n"
                               "  b: {event: \"top_lane_passed:2\"}\n"
                               "  bad: {lamp: left}\n"
                               "shot_groups:\n"
                               "  pair: [lane, b]\n"
                               "  odd: [lane, ghost]\n";
    static Config shotsConfig(files);
    shotsConfig.begin();
    machineShotSettings(shotsConfig, machineShots);
    card.files.erase(Config::PATH);
    TEST_ASSERT_EQUAL_UINT8(2, machineShots.shotCount);
    TEST_ASSERT_EQUAL_STRING("top_lane_passed:1", machineShots.shot("lane")->event);
    TEST_ASSERT_EQUAL_STRING("left", machineShots.shot("lane")->lamp);
    TEST_ASSERT_NULL(machineShots.shot("b")->lamp);
    TEST_ASSERT_NULL(machineShots.shot("bad"));
    TEST_ASSERT_EQUAL_UINT8(2, machineShots.groupCount);
    TEST_ASSERT_EQUAL_UINT8(2, machineShots.group("pair")->shotCount);
    TEST_ASSERT_EQUAL_UINT8(1, machineShots.group("odd")->shotCount);
    // A game names the machine's shots and overrides what it changes.
    put("uses", {
                    {"game.yml", "format: 1\n"
                                 "title: Uses\n"
                                 "variables:\n"
                                 "  score: 0\n"
                                 "shots:\n"
                                 "  b: {lamp: right, stay: true}\n"
                                 "  own: {event: \"top_lane_passed:3\"}\n"
                                 "groups:\n"
                                 "  pair: [lane]\n"},
                    {"modes/base.yml", "priority: 0\n"
                                       "runs: play\n"
                                       "on:\n"
                                       "  shot.lane.hit: score += 1\n"
                                       "  shot.b.hit: score += 2\n"
                                       "  shot.own.hit: light pair\n"},
                });
    TEST_ASSERT_TRUE(load("uses", true).empty());
    const GameDefinition::Object& lane = objectOf("lane");
    TEST_ASSERT_TRUE(lane.machine);
    TEST_ASSERT_EQUAL_STRING("top_lane_passed:1", lane.event);
    TEST_ASSERT_EQUAL_STRING("left", lane.lamp);
    const GameDefinition::Object& b = objectOf("b");
    TEST_ASSERT_EQUAL_STRING("top_lane_passed:2", b.event);
    TEST_ASSERT_EQUAL_STRING("right", b.lamp);
    TEST_ASSERT_TRUE(b.flag);
    TEST_ASSERT_EQUAL_STRING("game.yml", b.at.file);
    TEST_ASSERT_FALSE(objectOf("own").machine);
    TEST_ASSERT_EQUAL_UINT16(1, objectOf("pair").texts.count);
    TEST_ASSERT_TRUE(objectOf("odd").machine);
    TEST_ASSERT_EQUAL_UINT16(1, objectOf("odd").texts.count);
    TEST_ASSERT_TRUE(checked("uses").empty());
    // A shot the machine lacks needs its event.
    put("stray", {{"game.yml", "format: 1\ntitle: Stray\nshots:\n  stray: {lamp: left}\n"}});
    const std::vector<std::string> seen = load("stray", false);
    TEST_ASSERT_EQUAL_size_t(1, seen.size());
    TEST_ASSERT_EQUAL_STRING("game.yml:4:3: shot \"stray\": event missing", seen[0].c_str());
    machineShots.clear();
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(testRead);
    RUN_TEST(testNewKeys);
    RUN_TEST(testMistakes);
    RUN_TEST(testKeys);
    RUN_TEST(testRoom);
    RUN_TEST(testSlides);
    RUN_TEST(testLights);
    RUN_TEST(testCardGames);
    RUN_TEST(testReplay);
    RUN_TEST(testCardFigures);
    RUN_TEST(testLargeGame);
    RUN_TEST(testOptions);
    RUN_TEST(testOptionMistakes);
    RUN_TEST(testNeeds);
    RUN_TEST(testMachineShots);
    return UNITY_END();
}
