// Tests the game interpreter on the computer, with test games that the builder declares. The lamps,
// the screen, the sounds and the video player run on the computer tests' fakes and a fake card in
// memory, which holds the lamps left, right, jackpot and kicker and the named group lanes of left
// and right.
//
//   event-names  each pinball event keeps its number and is found by its name
//   typed-names  the builder writes typed events as game.yml writes them, joins an equal name
//                once and notes a name past its length or past the room
//   check        every mistake of a game is reported with its place, a game with one never
//                starts, and a sound game gives the definition it runs from
//   phases       the intro's lines and condition, play.started, the end of Play and the post-game
//                phase
//   handlers     the modes get an event from the highest priority down, take stops it, and a
//                source and the event's fields reach the lines
//   modes        start_on, stop_on, done_when, a time limit, once, the events and states of a
//                mode, completed() of a group and the end of a ball
//   actions      the commands of the action lines, and a line that runs later or never once its
//                mode stops
//   objects      the counters, accruals, sequences, shots, groups and hurry-ups raise their events
//                and give their states, a shot's lamp follows its state and its mode, and a
//                counter's target and a hurry-up's start follow their expressions
//   scopes       a raised event reaches the handlers with its value, the modes' objects of one
//                name stay apart, a shot shows the light of the highest mode, and a start of a
//                group picks its mode by the place of its name
//   lamp-effects a mode's lamp blinks, alternates, pulses and hides the lamps of the modes below
//   conditions   an event's condition decides its handler, a mode's start and its stop, a mode's
//                start runs its handlers, its time limit takes more time under its name, a
//                list's award narrows its event by its number, and a lamp follows its condition
//   combo        an ordered combo counts its shots' hits round and round, any other the lit shots
//                collected, and a run that waits too long breaks
//   choice       a slide's button raises its event, an open choice picks the option pressed or
//                tapped, holds back an option whose condition fails and picks its default once
//                its time runs out
//   flippers     a flipper button's press reaches its handlers, the states give the buttons held,
//                and the buttons pick an option while a choice is open
//   slide        a mode's slide shows the variables while the mode runs
//   slide-steps  the slide of a mode an event started builds over the passes and shows once
//                complete, while the slide below shows, and a stop ends its build
//   slide-video  a slide's video plays once its slide shows, built at once or over the passes
//   strip        a slide's strip of players follows the players and their scores, and a stage
//                takes the slides in place of the screen
//   machine-file the machine's variables come from the game's file before the intro's lines and
//                go back at the end
//   players      players join in the first ball, a ball's end hands the turn on and ends Play
//                after the last ball, and each player keeps the variables and timers
//   bonus        the bonus mode runs between a ball's end and the next ball, which waits for it,
//                an extra ball gives the same player the next ball, and a ball's variables start
//                again with each ball
//   settings     the settings start at their defaults, read their values from the game's file and
//                write them back, the rules read them, and the balls come from one
//   options      the options start at their default choices, a pick changes inside the
//                choices, the rules read the picked choice and the goal's values, the rule card
//                shows a line whose condition holds, and a slide shows the time to the goal. The
//                picked choices give the start values, the balls, the list and the card's figures,
//                and the settings' file keeps them. A name of an option, a choice or a goal the
//                game lacks is a mistake
//   score-keys   the key of a setup's list names the choices and the settings' values that split
//                the lists, a key fits only where a setup keeps a list under it, and keys past
//                their room are a mistake
//   balls        the store releases each ball, the first top lane launches it, a drain ends the
//                ball unless a rule releases a further one, a second ball starts a multiball,
//                and the scoop kicks its ball out after a rest unless a choice is open. A game with
//                one ball in the store plays with it, and a ball put in by hand ends nothing
//   ball-stuck   after a failed release the store releases no further ball until its ball comes
//   balls-needed a game whose rules add a ball to one in play needs both balls, and a game with a
//                ball save alone or without ball.add needs one
//   goal         each player's clock starts at the launch, runs through a drain or stands from
//                it with pause: drain, and stands while another player is up. The goal stops it at
//                the event that made it hold, also an event handed on late, and the player leaves
//                play while the ball drains outside the rules. A time limit ends a player's game,
//                unlimited balls go on until the goal, and play ends once no player is left
//   rulesheet    a counter's event with a condition, advance and reset, a group's hit and
//                collection, ended and complete, once and a group of modes that runs one mode,
//                time limits, timers and hurry-ups from expressions, timer commands on a group,
//                hurry.start and hurry.stop, ball, players, player and of(), a multiplier per
//                tenths, colors from values, a lamp's chain of entries, an award's condition and
//                roving one mode's lights. A handler of a mode that takes the end of that mode is a
//                mistake
//   layers       a group of modes raises its start and its end with the member's place,
//                running() sees a member, a mode counts and collects only the lights it lit, light
//                and unlight take a place in the group, a handler takes several events with a
//                condition each or one they share, award.skip passes an award over, a list starts
//                each entry at its value and reset returns it there, a counter at its target reads
//                finished, a light that stays is collected at every hit and blinks over its period,
//                and a counter's events share a condition. A member that takes the end of its group
//                and a mode named like a group are mistakes
//   seed         a seed repeats the draws of a game
//   journal      the journal takes each ball and each mode but the base with its outcome
//
// Run: pio test -e computer, which runs in CI as well.

#include "components/file-system.h"
#include "components/lamps.h"
#include "components/rotating-sea-lion.h"
#include "components/screen.h"
#include "components/sounds.h"
#include "components/video-player.h"
#include "game/game-drain.h"
#include "game/game-journal.h"
#include "game/game-scoop.h"
#include "game/machine.h"
#include "game/rules/interpreter/game-interpreter.h"
#include "game/rules/interpreter/rule-figures.h"
#include "host/file-system-access.h"
#include "host/screen-access.h"
#include "host/sounds-access.h"
#include "host/video-player-access.h"
#include "host/views/view-files.h"
#include "logging/logger.h"
#include <algorithm>
#include <map>
#include <stdio.h>
#include <string>
#include <unity.h>
#include <vector>

constexpr uint32_t US_PER_MS = 1000;
constexpr uint16_t LAMP_LEDS = 4;   // left, right, jackpot and kicker on chain A
constexpr uint16_t LEFT = 0;
constexpr uint16_t RIGHT = 1;
constexpr uint16_t JACKPOT = 2;
constexpr uint16_t STRIP_LEDS = 10;   // the left perimeter on chain B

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
    bool list(const char*, uint32_t, uint8_t*, size_t, size_t& got) override {
        got = 0;
        return false;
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
static Machine machine{screen, sounds, lamps, player, files, seaLion, viewFiles()};
static LogFile logA;
static LogFile logB;
static uint8_t logBuffer[16384];
static Logger logger(logA, logB, logBuffer, sizeof(logBuffer));

const uint16_t LED_LEFT[] = {LEFT};
const uint16_t LED_RIGHT[] = {RIGHT};
const uint16_t LED_JACKPOT[] = {JACKPOT};
const uint16_t LED_KICKER[] = {3};
const Lamps::LampSettings LAMPS[] = {
    {"left", Lamps::Group::PLAYFIELD_LOWER, LED_LEFT, 1},
    {"right", Lamps::Group::PLAYFIELD_LOWER, LED_RIGHT, 1},
    {"jackpot", Lamps::Group::PLAYFIELD_LOWER, LED_JACKPOT, 1},
    {"kicker", Lamps::Group::PLAYFIELD_LOWER, LED_KICKER, 1},
};
const char* const LANES[] = {"left", "right"};
const Lamps::LampGroupSettings LAMP_GROUPS[] = {{"lanes", LANES, 2}};

// Keeps every mistake a check reports as "file:line:column: text".
struct Mistakes : FileReport {
    std::vector<std::string> seen;

    void found(const FileProblem& p) override {
        seen.push_back(std::string(p.file) + ":" + std::to_string(p.line) + ":" +
                       std::to_string(p.column) + ": " + p.text);
    }

    // Gets whether a mistake holds a text.
    bool holds(const char* text) const {
        return std::any_of(seen.begin(), seen.end(),
                           [&](const std::string& s) { return s.find(text) != std::string::npos; });
    }
};

// Moves the clock on and runs the game's timed work, with the card serving its requests.
static void later(GameInterpreter& game, uint32_t ms) {
    GPT2_CNT = GPT2_CNT + ms * US_PER_MS;
    fakeMillis = GPT2_CNT / US_PER_MS;
    service.serveAll();
    game.update(GPT2_CNT);
}

// Hands the game a pinball event at the time on the clock.
static void hand(GameInterpreter& game, EventType type, uint8_t source = 0, uint32_t payload = 0) {
    game.event({GPT2_CNT, type, source, payload});
}

// Runs the two passes that build the slide of a mode an event started: the first holds its slide,
// and the second builds its widgets on a clock that stands still.
static void buildSlides(GameInterpreter& game) {
    later(game, 0);
    later(game, 0);
}

// Checks the game and starts it in its directory.
static void begin(GameInterpreter& game) {
    Mistakes report;
    TEST_ASSERT_TRUE_MESSAGE(game.check(machine, report),
                             report.seen.empty() ? "" : report.seen[0].c_str());
    FileSystemAccess::use(files, game.id());
    game.start(machine);
    service.serveAll();
    game.update(GPT2_CNT);
}

// Gets the color of a lamp in the next frame.
static CRGB shown(GameInterpreter& game, uint16_t led) {
    later(game, Lamps::FRAME_US / US_PER_MS);
    TEST_ASSERT_TRUE(lamps.update(GPT2_CNT));
    return lighting.chain(0)[led];
}

static bool dark(const CRGB& c) {
    return c.r == 0 && c.g == 0 && c.b == 0;
}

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
        groups.lampGroups = LAMP_GROUPS;
        groups.lampGroupCount = 1;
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

static void testEventNames() {
    // The numbers stand for good, since the Arcade and a replay name the types in their order.
    TEST_ASSERT_EQUAL_UINT16(0, uint16_t(EventType::MUSIC_ENDED));
    TEST_ASSERT_EQUAL_UINT16(2, uint16_t(EventType::SCREEN_TAPPED));
    TEST_ASSERT_EQUAL_UINT16(5, uint16_t(EventType::SEA_LION_SHOT));
    TEST_ASSERT_EQUAL_UINT16(6, uint16_t(EventType::BALL_DRAINED));
    TEST_ASSERT_EQUAL_UINT16(11, uint16_t(EventType::BALL_LEFT_SCOOP));
    TEST_ASSERT_EQUAL_UINT16(12, uint16_t(EventType::TOP_LANE_PASSED));
    TEST_ASSERT_EQUAL_UINT16(13, uint16_t(EventType::RAMP_PASSED));
    TEST_ASSERT_EQUAL_UINT16(14, uint16_t(EventType::BUMPER_HIT));
    TEST_ASSERT_EQUAL_UINT16(18, uint16_t(EventType::ORBIT_PASSED));
    TEST_ASSERT_EQUAL_UINT16(19, uint16_t(EventType::FLIPPER_PRESSED));
    TEST_ASSERT_EQUAL_UINT16(20, uint16_t(EventType::FLIPPER_RELEASED));
    TEST_ASSERT_EQUAL_UINT16(21, PINBALL_EVENT_TYPES);
    TEST_ASSERT_EQUAL_UINT16(0, uint16_t(DriverEventType::DEVICE_FAILED));
    TEST_ASSERT_EQUAL_UINT16(11, uint16_t(DriverEventType::SOLENOID_HIT));
    for (uint16_t i = 0; i < PINBALL_EVENT_TYPES; ++i) {
        EventType type{};
        const char* name = PINBALL_EVENT_NAMES[i];
        TEST_ASSERT_TRUE(pinballEventType(name, strlen(name), type));
        TEST_ASSERT_EQUAL_UINT16(i, uint16_t(type));
    }
    EventType type{};
    TEST_ASSERT_TRUE(pinballEventType("screen_tapped:1", strlen("screen_tapped"), type));
    TEST_ASSERT_TRUE(type == EventType::SCREEN_TAPPED);
    TEST_ASSERT_FALSE(pinballEventType("screen_tap", strlen("screen_tap"), type));
    TEST_ASSERT_FALSE(pinballEventType("solenoid_hit", strlen("solenoid_hit"), type));
}

static void defineBroken(GameBuilder& g) {
    constexpr ModeName BASE{"base"};
    constexpr ModeName BASE_2{"base2"};
    constexpr ModeName A{"a"};
    constexpr ModeName B{"b"};
    constexpr ModeName GHOST{"ghost"};
    constexpr ShotName LANE{"lane"};
    g.players(5).balls(0);
    g.variable("score").variable("score");
    g.shot(LANE, GameEvent::named("screen_taped"), "nowhere");
    g.group(GroupName{"lanes"}, {LANE, ShotName{"ghost"}});
    g.mode(BASE).priority(0).startOn({EventType::SCREEN_TAPPED});
    g.mode(BASE_2).priority(0);
    g.mode(A)
        .startOn({GHOST.completed()})
        .slide("missing")
        .counter(CounterName{"hits"}, {EventType::SCREEN_TAPPED}, 0)
        .on(EventType::SCREEN_TAPPED, {"score += ", "start ghost", "lamp nowhere red", "sound"});
    g.mode(A);
    g.mode(B)
        .hurry(HurryName{"ghost"}, 100, 0, 1000)
        .awards(AwardsName{"prizes"}, 0)
        .timer(TimerName{"t"}, 100, 1);
}

static void defineSound(GameBuilder& g) {
    g.variable("score");
    g.mode(ModeName{"base"}).priority(0).on(EventType::SCREEN_TAPPED, {"score += 10"});
}

// The definition the names' test fills, too large for the stack.
static GameDefinition named;

static void testTypedNames() {
    constexpr ModeName BASE{"base"};
    constexpr TimerName CLOCK{"clock"};
    constexpr ShotName LANE{"lane"};
    {
        GameBuilder g(named, "named");
        g.shot(LANE, {EventType::SCREEN_TAPPED, 3});
        g.mode(BASE)
            .startOn({GameEvent::playStarted(), {EventType::TOGGLE_SWITCHED, 1}})
            .lamp("jackpot", LampColor::AMBER)
            .on(EventType::SCREEN_TAPPED, {})
            .on(CLOCK.done(), {})
            .on(BASE.completed(), {})
            .on(LANE.collected(), {})
            .on(CLOCK.done(), {})
            .on(GameEvent::named("timer.clock.tick"), {});
    }
    // Each event stands as game.yml writes it.
    TEST_ASSERT_EQUAL_STRING("screen_tapped:3", named.objects[0].event);
    TEST_ASSERT_EQUAL_STRING("play.started", named.texts[named.modes[0].startOn.first]);
    TEST_ASSERT_EQUAL_STRING("toggle_switched:1", named.texts[named.modes[0].startOn.first + 1]);
    const char* const expected[] = {"screen_tapped",       "timer.clock.done",
                                    "mode.base.completed", "shot.lane.collected",
                                    "timer.clock.done",    "timer.clock.tick"};
    TEST_ASSERT_EQUAL_UINT8(6, named.handlerCount);
    for (uint16_t i = 0; i < named.handlerCount; ++i) {
        TEST_ASSERT_EQUAL_STRING(expected[i], named.handlers[i].event);
    }
    // A pinball event keeps its name in the table, and an equal name is joined once.
    TEST_ASSERT_EQUAL_PTR(PINBALL_EVENT_NAMES[uint16_t(EventType::SCREEN_TAPPED)],
                          named.handlers[0].event);
    TEST_ASSERT_EQUAL_PTR(named.handlers[1].event, named.handlers[4].event);
    TEST_ASSERT_TRUE(named.lamps[0].color == LampColor::AMBER);
    TEST_ASSERT_NULL(named.full);

    // A name past its length and names past their room are noted for the check.
    static char tooLong[GameDefinition::JOINED_NAME_BYTES];
    memset(tooLong, 'x', sizeof tooLong - 1);
    {
        GameBuilder g(named, "named");
        g.mode(BASE).on(TimerName{tooLong}.done(), {});
    }
    TEST_ASSERT_EQUAL_STRING("name length", named.full);
    // Each name fills 62 of the names' bytes with its end, so the room runs out on the way.
    constexpr uint8_t NAME_CHARS = 50;
    constexpr uint8_t NAMES = GameDefinition::JOINED_BYTES / (NAME_CHARS + 12) + 2;
    static char names[NAMES][NAME_CHARS + 1];
    {
        GameBuilder g(named, "named");
        ModeBuilder m = g.mode(BASE);
        for (uint8_t i = 0; i < NAMES; ++i) {
            snprintf(names[i], sizeof names[i], "%0*u", int(NAME_CHARS), unsigned(i));
            m.on(TimerName{names[i]}.done(), {});
        }
    }
    TEST_ASSERT_EQUAL_STRING("names", named.full);
    TEST_ASSERT_TRUE(named.nameBytes <= GameDefinition::JOINED_BYTES);
}

static void testCheck() {
    static GameInterpreter broken("broken", "broken", defineBroken);
    Mistakes report;
    TEST_ASSERT_FALSE(broken.check(machine, report));
    const char* const expected[] = {
        "variable \"score\": declared twice",
        "base mode \"base\" runs from the game's start",
        "mode \"base2\" is a second base mode",
        "mode \"a\" declared twice",
        "shot \"lane\": event \"screen_taped\" unknown",
        "shot \"lane\": lamp \"nowhere\" unknown",
        "counter \"hits\": target below 1",
        "hurry \"ghost\": variable unknown",
        "awards \"prizes\": count or weights out of range",
        "timer \"t\": time or tick out of range",
        "group \"lanes\": shot \"ghost\" unknown",
        "a: event \"mode.ghost.completed\" unknown",
        "mode \"a\": slide \"missing\" unknown",
        "\"score += \": value expected",
        "\"start ghost\": word unknown to the command",
        "\"lamp nowhere red\": word unknown to the command",
        "\"sound\": argument missing",
        "players 5 outside 1 to 4",
        "balls unlimited without a goal",
    };
    for (const char* text : expected) {
        TEST_ASSERT_TRUE_MESSAGE(report.holds(text), text);
    }
    TEST_ASSERT_EQUAL_size_t(sizeof expected / sizeof expected[0], report.seen.size());
    // Each mistake names the game, and the first one stays for the game choice.
    TEST_ASSERT_EQUAL_STRING("broken:0:0: variable \"score\": declared twice",
                             report.seen[0].c_str());
    const FileProblem* first = broken.mistake();
    TEST_ASSERT_NOT_NULL(first);
    TEST_ASSERT_EQUAL_STRING("broken", first->file);
    TEST_ASSERT_NOT_NULL(strstr(first->text, "declared twice"));
    // A second check reports nothing more, and the game never starts.
    Mistakes again;
    TEST_ASSERT_FALSE(broken.check(machine, again));
    TEST_ASSERT_TRUE(again.seen.empty());
    TEST_ASSERT_FALSE(broken.check(machine));
    broken.start(machine);
    TEST_ASSERT_TRUE(broken.done());
    hand(broken, EventType::SCREEN_TAPPED);
    TEST_ASSERT_EQUAL_INT64(0, broken.score(0));
    broken.stop();
    // A game without a mistake passes.
    static GameInterpreter sound("sound", "sound", defineSound);
    TEST_ASSERT_TRUE(sound.check(machine));
    TEST_ASSERT_NULL(sound.mistake());
    // Its rules are the definition it runs from.
    const GameDefinition* rules = sound.rules();
    TEST_ASSERT_NOT_NULL(rules);
    TEST_ASSERT_EQUAL_UINT8(1, rules->modeCount);
    TEST_ASSERT_EQUAL_STRING("base", rules->modes[0].name);
}

static void definePhases(GameBuilder& g) {
    g.variable("score")
        .variable("ready", 0, Scope::GAME)
        .variable("plays", 0, Scope::GAME)
        .variable("over", 0, Scope::GAME);
    g.intro({"score = 5", "plays += 1"}, "ready == 1");
    g.postGame({"over = 1"}, "ready == 2");
    g.mode(ModeName{"base"}).priority(0).on(EventType::TOGGLE_SWITCHED, {"ready += 1"});
    g.mode(ModeName{"play"})
        .startOn({GameEvent::playStarted()})
        .on(EventType::SCREEN_TAPPED, {"score += 10"});
}

static void testPhases() {
    static GameInterpreter game("phases", "phases", definePhases);
    for (int round = 0; round < 2; ++round) {
        begin(game);
        // The intro's lines ran, and the intro lasts until its condition holds.
        TEST_ASSERT_EQUAL_INT64(5, game.score(0));
        TEST_ASSERT_EQUAL_INT64(1, game.value("plays"));
        TEST_ASSERT_FALSE(game.done());
        hand(game, EventType::TOGGLE_SWITCHED);
        TEST_ASSERT_TRUE(game.done());
        // Play raises play.started, which starts a mode, and lasts until endPlay().
        game.play();
        TEST_ASSERT_FALSE(game.done());
        TEST_ASSERT_TRUE(game.running({"play"}));
        hand(game, EventType::SCREEN_TAPPED);
        TEST_ASSERT_EQUAL_INT64(15, game.score(0));
        later(game, 1);
        TEST_ASSERT_FALSE(game.done());
        game.endPlay();
        TEST_ASSERT_TRUE(game.done());
        // Post-game stops every mode but the base, runs its lines and lasts until its condition.
        game.end();
        TEST_ASSERT_FALSE(game.running({"play"}));
        TEST_ASSERT_EQUAL_INT64(1, game.value("over"));
        TEST_ASSERT_FALSE(game.done());
        hand(game, EventType::TOGGLE_SWITCHED);
        TEST_ASSERT_TRUE(game.done());
        game.stop();
    }
}

static void defineHandlers(GameBuilder& g) {
    g.variable("low", 0, Scope::GAME)
        .variable("high", 0, Scope::GAME)
        .variable("place", 0, Scope::GAME)
        .variable("order", 0, Scope::GAME);
    g.mode(ModeName{"base"})
        .priority(0)
        .on(EventType::SCREEN_TAPPED, {"low += 1"})
        .on(EventType::SEA_LION_SHOT, {"order = order * 10 + 1"});
    g.mode(ModeName{"cover"})
        .priority(20)
        .startOn({EventType::TOGGLE_SWITCHED})
        .on(EventType::SCREEN_TAPPED, {"high += 1"}, true)
        .on({EventType::SCREEN_TAPPED, 2},
            {"place = event.source * 1000 + event.x * 10 + event.y"});
    g.mode(ModeName{"middle"})
        .priority(10)
        .startOn({EventType::TOGGLE_SWITCHED})
        .on(EventType::SCREEN_TAPPED, {"high += 100"})
        .on(EventType::SEA_LION_SHOT, {"order = order * 10 + 2"});
}

static void testHandlers() {
    static GameInterpreter game("handlers", "handlers", defineHandlers);
    begin(game);
    game.play();
    hand(game, EventType::SCREEN_TAPPED);
    TEST_ASSERT_EQUAL_INT64(1, game.value("low"));
    hand(game, EventType::TOGGLE_SWITCHED);
    TEST_ASSERT_TRUE(game.running({"cover"}));
    TEST_ASSERT_TRUE(game.running({"middle"}));
    // The mode on top takes the tap, so the modes below never see it.
    hand(game, EventType::SCREEN_TAPPED, 1);
    TEST_ASSERT_EQUAL_INT64(1, game.value("high"));
    TEST_ASSERT_EQUAL_INT64(1, game.value("low"));
    // A handler of one source runs only for that source and reads the event's fields.
    TEST_ASSERT_EQUAL_INT64(0, game.value("place"));
    hand(game, EventType::SCREEN_TAPPED, 2, 7 | (3u << 16));
    TEST_ASSERT_EQUAL_INT64(2, game.value("high"));
    TEST_ASSERT_EQUAL_INT64(2073, game.value("place"));
    // An event nobody takes reaches every mode from the highest priority down.
    hand(game, EventType::SEA_LION_SHOT);
    TEST_ASSERT_EQUAL_INT64(21, game.value("order"));
    game.stop();
}

static void defineModes(GameBuilder& g) {
    constexpr ModeName LANES{"lanes"};
    constexpr ModeName TIMED{"timed"};
    g.variable("lanes", 0, Scope::GAME)
        .variable("wins", 0, Scope::GAME)
        .variable("losses", 0, Scope::GAME)
        .variable("count", 0, Scope::GAME);
    g.mode(ModeName{"base"})
        .priority(0)
        .on(LANES.completed(), {"wins += 1", "lanes = 0"})
        .on(LANES.failed(), {"losses += 1"})
        .on(TIMED.failed(), {"losses += 10"})
        .on(EventType::SEA_LION_SHOT,
            {"count = completed(missions) * 100 + mode.lanes.played * 10 + "
             "mode.lanes.completed + mode.keeps.running * 1000"});
    g.mode(LANES)
        .group("missions")
        .startOn({{EventType::SCREEN_TAPPED, 0}})
        .stopOn({EventType::SCREEN_HELD})
        .doneWhen("lanes >= 2")
        .on(EventType::TOGGLE_SWITCHED, {"lanes += 1"});
    g.mode(TIMED).group("missions").once().startOn({{EventType::SCREEN_TAPPED, 1}}).timeout(1000);
    g.mode(ModeName{"keeps"}).runsPlay().startOn({{EventType::SCREEN_TAPPED, 2}});
}

static void testModes() {
    static GameInterpreter game("modes", "modes", defineModes);
    begin(game);
    // A mode starts on its events only in Play.
    hand(game, EventType::SCREEN_TAPPED, 0);
    TEST_ASSERT_FALSE(game.running({"lanes"}));
    game.play();
    hand(game, EventType::SCREEN_TAPPED, 0);
    TEST_ASSERT_TRUE(game.running({"lanes"}));
    // Its condition completes it.
    hand(game, EventType::TOGGLE_SWITCHED);
    TEST_ASSERT_TRUE(game.running({"lanes"}));
    hand(game, EventType::TOGGLE_SWITCHED);
    TEST_ASSERT_FALSE(game.running({"lanes"}));
    TEST_ASSERT_EQUAL_INT64(1, game.value("wins"));
    // A stop event fails it.
    hand(game, EventType::SCREEN_TAPPED, 0);
    TEST_ASSERT_TRUE(game.running({"lanes"}));
    hand(game, EventType::SCREEN_HELD);
    TEST_ASSERT_FALSE(game.running({"lanes"}));
    TEST_ASSERT_EQUAL_INT64(1, game.value("losses"));
    hand(game, EventType::SEA_LION_SHOT);
    TEST_ASSERT_EQUAL_INT64(121, game.value("count"));
    // A time limit fails a mode, and a mode that runs once starts no more.
    hand(game, EventType::SCREEN_TAPPED, 1);
    TEST_ASSERT_TRUE(game.running({"timed"}));
    later(game, 999);
    TEST_ASSERT_TRUE(game.running({"timed"}));
    later(game, 1);
    TEST_ASSERT_FALSE(game.running({"timed"}));
    TEST_ASSERT_EQUAL_INT64(11, game.value("losses"));
    hand(game, EventType::SCREEN_TAPPED, 1);
    TEST_ASSERT_FALSE(game.running({"timed"}));
    // A ball's end fails every mode but those that run through Play.
    hand(game, EventType::SCREEN_TAPPED, 0);
    hand(game, EventType::SCREEN_TAPPED, 2);
    game.endBall();
    TEST_ASSERT_FALSE(game.running({"lanes"}));
    TEST_ASSERT_TRUE(game.running({"keeps"}));
    TEST_ASSERT_EQUAL_INT64(12, game.value("losses"));
    hand(game, EventType::SEA_LION_SHOT);
    TEST_ASSERT_EQUAL_INT64(1131, game.value("count"));
    game.stop();
}

static void defineActions(GameBuilder& g) {
    constexpr AwardsName PRIZES{"prizes"};
    constexpr TimerName CLOCK{"clock"};
    g.variable("given", -1, Scope::GAME)
        .variable("ticks", 0, Scope::GAME)
        .variable("late", 0, Scope::GAME)
        .variable("remaining", 0, Scope::GAME);
    g.mode(ModeName{"base"})
        .priority(0)
        .awards(PRIZES, 3)
        .on({EventType::SCREEN_TAPPED, 0}, {"start show"})
        .on({EventType::SCREEN_TAPPED, 1}, {"stop show"})
        .on(EventType::SCREEN_HELD, {"award prizes"})
        .on(PRIZES.given(), {"given = event.value"});
    g.mode(ModeName{"show"})
        .priority(10)
        .timer(CLOCK, 5000, 1000)
        .on(EventType::TOGGLE_SWITCHED,
            {"sound hit.wav", "music theme.wav 1", "lamp jackpot red", "lamp lanes blue",
             "lamp perimeter_left rainbow", "timer.start clock"})
        .on(CLOCK.tick(), {"ticks += 1"})
        .on(EventType::SEA_LION_SHOT, {"timer.add clock 2000", "remaining = timer.clock.remaining",
                                       "lamp jackpot off", "lamp perimeter_left off"})
        .after(500, {"late += 1"});
}

static void testActions() {
    static GameInterpreter game("actions", "actions", defineActions);
    begin(game);
    game.play();
    // start and stop take a mode by its name.
    hand(game, EventType::SCREEN_TAPPED, 0);
    TEST_ASSERT_TRUE(game.running({"show"}));
    hand(game, EventType::TOGGLE_SWITCHED);
    TEST_ASSERT_EQUAL_STRING("/games/actions/audio/theme.wav", audio.files[Sounds::MUSIC].c_str());
    bool effect = false;
    for (uint8_t c = 1; c < 4; ++c) {
        effect = effect || audio.files[c] == "/games/actions/audio/hit.wav";
    }
    TEST_ASSERT_TRUE(effect);
    // A lamp and a named group light in their colors.
    CRGB c = shown(game, JACKPOT);
    TEST_ASSERT_TRUE(c.r > 0 && c.g == 0 && c.b == 0);
    c = lighting.chain(0)[LEFT];
    TEST_ASSERT_TRUE(c.b > 0 && c.r == 0 && c.g == 0);
    c = lighting.chain(0)[RIGHT];
    TEST_ASSERT_TRUE(c.b > 0 && c.r == 0 && c.g == 0);
    // A strip takes the rainbow, which spreads its colors along the strip.
    const CRGB* strip = lighting.chain(1);
    TEST_ASSERT_FALSE(dark(strip[0]));
    TEST_ASSERT_TRUE(strip[0] != strip[STRIP_LEDS - 2]);
    // The timer ticks, takes more time, and the lamp goes dark.
    later(game, 1000);
    TEST_ASSERT_EQUAL_INT64(1, game.value("ticks"));
    hand(game, EventType::SEA_LION_SHOT);
    TEST_ASSERT_TRUE(game.value("remaining") > 5000);
    TEST_ASSERT_TRUE(game.value("remaining") <= 6000);
    TEST_ASSERT_TRUE(dark(shown(game, JACKPOT)));
    TEST_ASSERT_TRUE(dark(lighting.chain(1)[0]));
    // The lines after the event run later, and not at all once the mode has stopped.
    later(game, 500);
    TEST_ASSERT_EQUAL_INT64(1, game.value("late"));
    hand(game, EventType::SEA_LION_SHOT);
    later(game, 100);
    hand(game, EventType::SCREEN_TAPPED, 1);
    TEST_ASSERT_FALSE(game.running({"show"}));
    later(game, 1000);
    TEST_ASSERT_EQUAL_INT64(1, game.value("late"));
    TEST_ASSERT_TRUE(dark(shown(game, LEFT)));
    // The awards come in their order.
    hand(game, EventType::SCREEN_HELD);
    TEST_ASSERT_EQUAL_INT64(0, game.value("given"));
    hand(game, EventType::SCREEN_HELD);
    TEST_ASSERT_EQUAL_INT64(1, game.value("given"));
    game.stop();
}

static void defineConditions(GameBuilder& g) {
    constexpr ModeName RACE{"race"};
    constexpr AwardsName PRIZES{"prizes"};
    constexpr TimerName CLOCK{"clock"};
    g.variable("level", 0, Scope::GAME)
        .variable("low", 0, Scope::GAME)
        .variable("high", 0, Scope::GAME)
        .variable("second", 0, Scope::GAME)
        .variable("ticks", 0, Scope::GAME)
        .variable("left", 0, Scope::GAME);
    g.mode(ModeName{"base"})
        .priority(0)
        .awards(PRIZES, 3)
        .on(GameEvent(EventType::SCREEN_TAPPED).when("level < 2"), {"low += 1"})
        .on(GameEvent(EventType::SCREEN_TAPPED).when("level >= 2"), {"high += 1"})
        .on(EventType::TOGGLE_SWITCHED, {"level += 1"})
        .on(EventType::SCREEN_HELD, {"award prizes"})
        .on(GameEvent::named("awards.prizes.given:1"), {"second += 1"});
    g.mode(RACE)
        .priority(10)
        .startOn({GameEvent(EventType::SEA_LION_SHOT).when("level >= 3")})
        .stopOn({GameEvent(EventType::SEA_LION_SHOT).when("level >= 9")})
        .timeout(1000)
        .timer(CLOCK, 5000, 100)
        .lamp("jackpot", LampColor::RED, "level == 4")
        .on(RACE.started(), {"timer.start clock"})
        .on(CLOCK.tick(), {"ticks += 1"})
        .on(EventType::RAMP_PASSED, {"timer.add race 2000", "left = timer.race.remaining"});
}

static void defineBrokenConditions(GameBuilder& g) {
    g.variable("level");
    g.mode(ModeName{"base"})
        .priority(0)
        .on(GameEvent(EventType::SCREEN_TAPPED).when("level >"), {"level += 1"});
    g.mode(ModeName{"dup"}).timeout(1000).timer(TimerName{"dup"}, 500);
}

static void testConditions() {
    static GameInterpreter broken("broken-conditions", "broken", defineBrokenConditions);
    Mistakes report;
    TEST_ASSERT_FALSE(broken.check(machine, report));
    TEST_ASSERT_TRUE(report.holds("\"level >\""));
    TEST_ASSERT_TRUE(report.holds("mode \"dup\": a timer of the same name stands for its timeout"));

    static GameInterpreter game("conditions", "conditions", defineConditions);
    begin(game);
    game.play();
    // Of two handlers of one event, the one whose condition holds runs.
    hand(game, EventType::SCREEN_TAPPED);
    TEST_ASSERT_EQUAL_INT64(1, game.value("low"));
    TEST_ASSERT_EQUAL_INT64(0, game.value("high"));
    hand(game, EventType::TOGGLE_SWITCHED);
    hand(game, EventType::TOGGLE_SWITCHED);
    hand(game, EventType::SCREEN_TAPPED);
    TEST_ASSERT_EQUAL_INT64(1, game.value("low"));
    TEST_ASSERT_EQUAL_INT64(1, game.value("high"));
    // An award's number is its source, so the second award alone reaches the narrowed handler.
    for (uint8_t i = 0; i < 3; ++i) {
        hand(game, EventType::SCREEN_HELD);
        TEST_ASSERT_EQUAL_INT64(i == 0 ? 0 : 1, game.value("second"));
    }
    // A mode starts on its event only while the condition holds.
    hand(game, EventType::SEA_LION_SHOT);
    TEST_ASSERT_FALSE(game.running({"race"}));
    hand(game, EventType::TOGGLE_SWITCHED);
    hand(game, EventType::SEA_LION_SHOT);
    TEST_ASSERT_TRUE(game.running({"race"}));
    // A stop event whose condition fails leaves it running.
    hand(game, EventType::SEA_LION_SHOT);
    TEST_ASSERT_TRUE(game.running({"race"}));
    // The mode's start starts its timer, which ticks.
    later(game, 100);
    TEST_ASSERT_EQUAL_INT64(1, game.value("ticks"));
    // The lamp lights while its condition holds and goes dark once it fails.
    TEST_ASSERT_TRUE(dark(shown(game, JACKPOT)));
    hand(game, EventType::TOGGLE_SWITCHED);
    const CRGB c = shown(game, JACKPOT);
    TEST_ASSERT_TRUE(c.r > 0 && c.g == 0 && c.b == 0);
    hand(game, EventType::TOGGLE_SWITCHED);
    TEST_ASSERT_TRUE(dark(shown(game, JACKPOT)));
    // The time limit takes more time under the mode's name.
    hand(game, EventType::RAMP_PASSED, 1);
    TEST_ASSERT_TRUE(game.value("left") > 2000);
    TEST_ASSERT_TRUE(game.value("left") <= 3000);
    later(game, 1500);
    TEST_ASSERT_TRUE(game.running({"race"}));
    later(game, 1500);
    TEST_ASSERT_FALSE(game.running({"race"}));
    game.stop();
}

static void defineObjects(GameBuilder& g) {
    constexpr ShotName LEFT_SHOT{"left"};
    constexpr ShotName RIGHT_SHOT{"right"};
    constexpr GroupName LANES{"lanes"};
    constexpr CounterName TAPS{"taps"};
    constexpr AccrualName BOTH{"both"};
    constexpr SequenceName COMBO{"combo"};
    constexpr HurryName JACKPOT_HURRY{"jackpot"};
    g.variable("jackpot", 0, Scope::GAME)
        .variable("counted", 0, Scope::GAME)
        .variable("collected", 0, Scope::GAME)
        .variable("combos", 0, Scope::GAME)
        .variable("complete", 0, Scope::GAME)
        .variable("collects", 0, Scope::GAME)
        .variable("lit", 0, Scope::GAME)
        .variable("need", 1, Scope::GAME)
        .variable("climbed", 0, Scope::GAME)
        .variable("prize", 0, Scope::GAME);
    g.shot(LEFT_SHOT, {EventType::SCREEN_TAPPED, 0}, "left")
        .shot(RIGHT_SHOT, {EventType::SCREEN_TAPPED, 1}, "right");
    g.group(LANES, {LEFT_SHOT, RIGHT_SHOT});
    g.mode(ModeName{"base"})
        .priority(0)
        .counter(TAPS, {EventType::SCREEN_TAPPED}, 3)
        .accrual(BOTH, {{EventType::SCREEN_TAPPED, 0}, {EventType::SCREEN_TAPPED, 1}})
        .sequence(COMBO, {{EventType::TOGGLE_SWITCHED, 0}, EventType::SEA_LION_SHOT}, 1000)
        .on(TAPS.done(), {"counted = event.value"})
        .on(BOTH.done(), {"collected = event.value"})
        .on(COMBO.done(), {"combos += 1"})
        .on(LANES.complete(), {"complete += 1"})
        .on(LEFT_SHOT.collected(), {"collects += 1"})
        .on({EventType::SCREEN_HELD, 0},
            {"light lanes green", "lit = group.lanes.lit + shot.left.lit * 10"});
    g.mode(ModeName{"glow"})
        .priority(5)
        .startOn({{EventType::SCREEN_HELD, 1}})
        .stopOn({{EventType::TOGGLE_SWITCHED, 2}})
        .on({EventType::TOGGLE_SWITCHED, 1}, {"light right amber"});
    g.mode(ModeName{"hurry"})
        .priority(5)
        .startOn({{EventType::SCREEN_HELD, 2}})
        .hurry(JACKPOT_HURRY, 1000, 100, 900)
        .on(JACKPOT_HURRY.done(), {"stop"});
    constexpr CounterName CLIMBS{"climbs"};
    g.mode(ModeName{"climb"})
        .priority(5)
        .startOn({{EventType::SCREEN_HELD, 3}})
        .counter(CLIMBS, {EventType::RAMP_PASSED}, "need + 1")
        .hurry(HurryName{"prize"}, "need * 1000", 0, 1000)
        .on({EventType::TOGGLE_SWITCHED, 5}, {"need = 0"})
        .on(CLIMBS.done(), {"climbed = event.value"});
}

static void testObjects() {
    static GameInterpreter game("objects", "objects", defineObjects);
    begin(game);
    game.play();
    // A light on the group lights both shots with their lamps and completes the group.
    hand(game, EventType::SCREEN_HELD, 0);
    TEST_ASSERT_EQUAL_INT64(12, game.value("lit"));
    TEST_ASSERT_EQUAL_INT64(1, game.value("complete"));
    CRGB c = shown(game, LEFT);
    TEST_ASSERT_TRUE(c.g > 0 && c.r == 0 && c.b == 0);
    // A hit on a lit shot collects it and puts its lamp out. The accrual collects both lanes, and
    // the counter counts to its target.
    hand(game, EventType::SCREEN_TAPPED, 0);
    TEST_ASSERT_EQUAL_INT64(1, game.value("collects"));
    TEST_ASSERT_TRUE(dark(shown(game, LEFT)));
    hand(game, EventType::SCREEN_TAPPED, 1);
    TEST_ASSERT_EQUAL_INT64(2, game.value("collected"));
    TEST_ASSERT_EQUAL_INT64(0, game.value("counted"));
    hand(game, EventType::SCREEN_TAPPED, 3);
    TEST_ASSERT_EQUAL_INT64(3, game.value("counted"));
    // The sequence follows its events within its window.
    hand(game, EventType::TOGGLE_SWITCHED, 0);
    later(game, 1001);
    hand(game, EventType::SEA_LION_SHOT);
    TEST_ASSERT_EQUAL_INT64(0, game.value("combos"));
    hand(game, EventType::TOGGLE_SWITCHED, 0);
    later(game, 500);
    hand(game, EventType::SEA_LION_SHOT);
    TEST_ASSERT_EQUAL_INT64(1, game.value("combos"));
    // A shot a mode lights goes out with the mode.
    hand(game, EventType::SCREEN_HELD, 1);
    TEST_ASSERT_TRUE(game.running({"glow"}));
    hand(game, EventType::TOGGLE_SWITCHED, 1);
    c = shown(game, RIGHT);
    TEST_ASSERT_TRUE(c.r > 0 && c.b == 0);
    hand(game, EventType::TOGGLE_SWITCHED, 2);
    TEST_ASSERT_FALSE(game.running({"glow"}));
    TEST_ASSERT_TRUE(dark(shown(game, RIGHT)));
    // The hurry-up falls while its mode runs, and its end stops the mode.
    hand(game, EventType::SCREEN_HELD, 2);
    TEST_ASSERT_EQUAL_INT64(1000, game.value("jackpot"));
    later(game, 450);
    TEST_ASSERT_TRUE(game.value("jackpot") < 1000);
    TEST_ASSERT_TRUE(game.value("jackpot") > 100);
    later(game, 450);
    TEST_ASSERT_EQUAL_INT64(100, game.value("jackpot"));
    TEST_ASSERT_FALSE(game.running({"hurry"}));
    // A hurry-up starts from the value of its expression, and a counter's target follows its
    // expression up to each count.
    hand(game, EventType::SCREEN_HELD, 3);
    TEST_ASSERT_EQUAL_INT64(1000, game.value("prize"));
    hand(game, EventType::RAMP_PASSED);
    TEST_ASSERT_EQUAL_INT64(0, game.value("climbed"));
    hand(game, EventType::TOGGLE_SWITCHED, 5);
    hand(game, EventType::RAMP_PASSED);
    TEST_ASSERT_EQUAL_INT64(1, game.value("climbed"));
    game.stop();
}

static void defineScopes(GameBuilder& g) {
    constexpr ShotName LEFT_SHOT{"left"};
    constexpr TimerName CHECK{"check"};
    constexpr ModeName LOWER{"low"};
    constexpr ModeName UPPER{"high"};
    g.variable("raised", 0, Scope::GAME)
        .variable("low", 0, Scope::GAME)
        .variable("high", 0, Scope::GAME)
        .variable("seen", 0, Scope::GAME)
        .variable("collected", -1, Scope::GAME);
    g.shot(LEFT_SHOT, {EventType::SCREEN_TAPPED, 0}, "left");
    g.mode(ModeName{"base"})
        .priority(0)
        .on({EventType::SCREEN_HELD, 0}, {"raise lit_up 7"})
        .on(GameEvent::named("lit_up"), {"raised = event.value"})
        .on({EventType::SCREEN_HELD, 1}, {"start wave 1"})
        .on({EventType::SCREEN_HELD, 2}, {"start wave 5"})
        .on(GameEvent::named("timer.high.check.done"), {"seen += 1"})
        .on(LEFT_SHOT.collected(), {"collected = 99"});
    g.mode(LOWER)
        .priority(10)
        .startOn({{EventType::TOGGLE_SWITCHED, 0}})
        .stopOn({{EventType::TOGGLE_SWITCHED, 2}})
        .timer(CHECK, 100)
        .on(LOWER.started(), {"timer.start check", "light left red"})
        .on(CHECK.done(), {"low += 1"});
    g.mode(UPPER)
        .priority(20)
        .startOn({{EventType::TOGGLE_SWITCHED, 1}})
        .stopOn({{EventType::TOGGLE_SWITCHED, 3}})
        .timer(CHECK, 300)
        .on(UPPER.started(), {"timer.start check", "light left blue"})
        .on(CHECK.done(), {"high += 1"})
        .on(LEFT_SHOT.collected(), {"collected = event.value"});
    // Out of their order of names, so that a place counts by the name.
    g.mode(ModeName{"wave_b"}).group("wave");
    g.mode(ModeName{"wave_c"}).group("wave");
    g.mode(ModeName{"wave_a"}).group("wave");
}

static void defineBrokenScopes(GameBuilder& g) {
    g.variable("seen");
    g.mode(ModeName{"base"})
        .priority(0)
        .on(GameEvent::named("timer.check.done"), {"seen += 1", "raise screen_tapped"});
    g.mode(ModeName{"one"}).timer(TimerName{"check"}, 100).timer(TimerName{"check"}, 200);
    g.mode(ModeName{"two"}).timer(TimerName{"check"}, 100);
}

static void testScopes() {
    static GameInterpreter broken("broken-scopes", "broken", defineBrokenScopes);
    Mistakes report;
    TEST_ASSERT_FALSE(broken.check(machine, report));
    TEST_ASSERT_TRUE(report.holds("timer \"check\" declared twice in a mode"));
    TEST_ASSERT_TRUE(report.holds("timer.check.done"));
    TEST_ASSERT_TRUE(report.holds("raise \"screen_tapped\""));

    static GameInterpreter game("scopes", "scopes", defineScopes);
    begin(game);
    game.play();
    // A raised event reaches the handlers with its value.
    hand(game, EventType::SCREEN_HELD, 0);
    TEST_ASSERT_EQUAL_INT64(7, game.value("raised"));
    // Each mode's timer of one name is its own, and a dotted name reaches the other mode's.
    hand(game, EventType::TOGGLE_SWITCHED, 0);
    hand(game, EventType::TOGGLE_SWITCHED, 1);
    later(game, 150);
    TEST_ASSERT_EQUAL_INT64(1, game.value("low"));
    TEST_ASSERT_EQUAL_INT64(0, game.value("high"));
    later(game, 200);
    TEST_ASSERT_EQUAL_INT64(1, game.value("high"));
    TEST_ASSERT_EQUAL_INT64(1, game.value("seen"));
    // The shot shows the light of the higher mode, which a hit collects first. The collection
    // reaches that mode alone. The light of the lower mode stays and goes out with its mode.
    CRGB c = shown(game, LEFT);
    TEST_ASSERT_TRUE(c.b > 0 && c.r == 0);
    hand(game, EventType::SCREEN_TAPPED, 0);
    TEST_ASSERT_EQUAL_INT64(3, game.value("collected"));
    c = shown(game, LEFT);
    TEST_ASSERT_TRUE(c.r > 0 && c.b == 0);
    hand(game, EventType::TOGGLE_SWITCHED, 2);
    TEST_ASSERT_TRUE(dark(shown(game, LEFT)));
    // A start of a group picks its mode by the place of its name.
    hand(game, EventType::SCREEN_HELD, 2);
    TEST_ASSERT_FALSE(game.running({"wave_a"}) || game.running({"wave_b"}) ||
                      game.running({"wave_c"}));
    hand(game, EventType::SCREEN_HELD, 1);
    TEST_ASSERT_TRUE(game.running({"wave_b"}));
    TEST_ASSERT_FALSE(game.running({"wave_a"}) || game.running({"wave_c"}));
    game.stop();
}

static void defineLampEffects(GameBuilder& g) {
    g.mode(ModeName{"base"}).priority(0).lamp("jackpot", LampColor::WHITE);
    g.mode(ModeName{"show"})
        .priority(10)
        .startOn({EventType::SCREEN_HELD})
        .lamp("left", LampColor::RED, LampEffect::BLINK, 1000)
        .lamp("right", LampColor::GREEN, LampEffect::BLINK, 1000, {LampColor::BLUE})
        .lamp("kicker", LampColor::RED, LampEffect::PULSE, 1000, {LampColor::BLUE})
        .lamp("jackpot", LampColor::OFF);
}

static void testLampEffects() {
    static GameInterpreter game("lamp-effects", "effects", defineLampEffects);
    begin(game);
    game.play();
    TEST_ASSERT_FALSE(dark(shown(game, JACKPOT)));
    hand(game, EventType::SCREEN_HELD);
    // The first half of each period shows the first color.
    CRGB c = shown(game, LEFT);
    TEST_ASSERT_TRUE(c.r > 0 && c.g == 0 && c.b == 0);
    c = lighting.chain(0)[RIGHT];
    TEST_ASSERT_TRUE(c.g > 0 && c.b == 0);
    c = lighting.chain(0)[3];
    TEST_ASSERT_TRUE(c.r > c.b);
    // Off hides the base's lamp.
    TEST_ASSERT_TRUE(dark(lighting.chain(0)[JACKPOT]));
    // The second half shows the layer below, the second color, and the pulse at its other end.
    later(game, 500);
    TEST_ASSERT_TRUE(dark(shown(game, LEFT)));
    c = lighting.chain(0)[RIGHT];
    TEST_ASSERT_TRUE(c.b > 0 && c.g == 0);
    c = lighting.chain(0)[3];
    TEST_ASSERT_TRUE(c.b > c.r);
    later(game, 500);
    c = shown(game, LEFT);
    TEST_ASSERT_TRUE(c.r > 0);
    game.stop();
}

static void defineCombo(GameBuilder& g) {
    constexpr ShotName LEFT_SHOT{"left"};
    constexpr ShotName RIGHT_SHOT{"right"};
    constexpr ComboName ORBIT{"orbit"};
    constexpr ComboName LIT{"lit"};
    g.variable("run", 0, Scope::GAME)
        .variable("broken", 0, Scope::GAME)
        .variable("count", -1, Scope::GAME)
        .variable("lit", 0, Scope::GAME)
        .variable("which", 0, Scope::GAME);
    g.shot(LEFT_SHOT, {EventType::SCREEN_TAPPED, 0})
        .shot(RIGHT_SHOT, {EventType::SCREEN_TAPPED, 1});
    g.combo(ORBIT, {LEFT_SHOT, RIGHT_SHOT}, 1000).combo(LIT, {LEFT_SHOT, RIGHT_SHOT}, 1000, false);
    g.mode(ModeName{"base"})
        .priority(0)
        .on(ORBIT.advanced(), {"run = event.value", "which = event.source"})
        .on(ORBIT.broken(), {"broken = event.value", "count = combo.orbit.count"})
        .on(LIT.advanced(), {"lit = combo.lit.count"})
        .on(EventType::SCREEN_HELD, {"light left", "light right"});
}

static void defineBadCombo(GameBuilder& g) {
    g.shot(ShotName{"left"}, {EventType::SCREEN_TAPPED, 0});
    g.combo(ComboName{"bad"}, {ShotName{"left"}, ShotName{"nowhere"}}, 0);
}

static void testCombo() {
    static GameInterpreter game("combo", "combo", defineCombo);
    begin(game);
    game.play();
    // The ordered combo takes its shots in their order and goes round them.
    hand(game, EventType::SCREEN_TAPPED, 0);
    TEST_ASSERT_EQUAL_INT64(1, game.value("run"));
    later(game, 500);
    hand(game, EventType::SCREEN_TAPPED, 0);
    TEST_ASSERT_EQUAL_INT64(1, game.value("run"));
    hand(game, EventType::SCREEN_TAPPED, 1);
    TEST_ASSERT_EQUAL_INT64(2, game.value("run"));
    TEST_ASSERT_EQUAL_INT64(2, game.value("which"));
    later(game, 900);
    hand(game, EventType::SCREEN_TAPPED, 0);
    TEST_ASSERT_EQUAL_INT64(3, game.value("run"));
    // The run breaks once the next shot waits past its window, and the count starts over.
    later(game, 1001);
    TEST_ASSERT_EQUAL_INT64(3, game.value("broken"));
    TEST_ASSERT_EQUAL_INT64(0, game.value("count"));
    // The other combo counts only the shots collected while lit.
    TEST_ASSERT_EQUAL_INT64(0, game.value("lit"));
    hand(game, EventType::SCREEN_HELD);
    hand(game, EventType::SCREEN_TAPPED, 1);
    hand(game, EventType::SCREEN_TAPPED, 0);
    TEST_ASSERT_EQUAL_INT64(2, game.value("lit"));
    game.stop();
    // A combo names only shots of the game and needs a window.
    static GameInterpreter bad("bad-combo", "bad", defineBadCombo);
    Mistakes report;
    TEST_ASSERT_FALSE(bad.check(machine, report));
    TEST_ASSERT_TRUE(report.holds("combo \"bad\": shot \"nowhere\" unknown"));
    TEST_ASSERT_TRUE(report.holds("combo \"bad\": window out of range"));
}

static void defineChoice(GameBuilder& g) {
    constexpr ChoiceName MISSION{"mission"};
    g.variable("score", 0, Scope::GAME)
        .variable("chosen", 0, Scope::GAME)
        .variable("presses", 0, Scope::GAME);
    g.mode(ModeName{"base"})
        .priority(0)
        .on(EventType::SCREEN_TAPPED, {"score += 10"})
        .on(ButtonName{"ramp"}.pressed(), {"presses += 1"});
    g.mode(ModeName{"pick"})
        .priority(10)
        .slide("pick")
        .startOn({EventType::SCREEN_HELD})
        .stopOn({EventType::TOGGLE_SWITCHED})
        .choice(MISSION, {"ramp", "orbit", "scoop"}, 1, 2000, {nullptr, nullptr, "score > 5"})
        .on(MISSION.picked(), {"chosen = event.value + 1"});
}

static void defineBadChoice(GameBuilder& g) {
    g.mode(ModeName{"base"}).priority(0).choice(ChoiceName{"bad"}, {"nowhere"}, 3);
}

// Reads the slide of the game pick from the card, with three buttons.
static void putPickSlide() {
    card.files["/games/pick/slides/pick.yml"] = "page:\n"
                                                "  - button: {name: ramp, text: RAMP}\n"
                                                "  - button: {name: orbit, text: ORBIT}\n"
                                                "  - button: {name: scoop, text: SCOOP}\n";
    const char* const names[] = {"pick"};
    Mistakes report;
    TEST_ASSERT_TRUE_MESSAGE(machine.slides.readGame(files, "pick", names, 1, report),
                             report.seen.empty() ? "" : report.seen[0].c_str());
}

static void testChoice() {
    putPickSlide();
    static GameInterpreter game("pick", "pick", defineChoice);
    begin(game);
    game.play();
    TEST_ASSERT_FALSE(game.choosing());
    TEST_ASSERT_FALSE(game.press("nowhere"));
    // The choice opens with its mode, and the option whose condition fails stays off the slide.
    hand(game, EventType::SCREEN_HELD);
    TEST_ASSERT_TRUE(game.choosing());
    buildSlides(game);
    lv_obj_t* slide = ScreenAccess::top(screen);
    TEST_ASSERT_NOT_NULL(slide);
    TEST_ASSERT_EQUAL_UINT32(2, lv_obj_get_child_count(slide));
    // A press on the held-back option picks nothing. A press on an option picks it once.
    TEST_ASSERT_TRUE(game.press("scoop"));
    TEST_ASSERT_TRUE(game.choosing());
    TEST_ASSERT_TRUE(game.press("ramp"));
    TEST_ASSERT_FALSE(game.choosing());
    TEST_ASSERT_EQUAL_INT64(1, game.value("chosen"));
    TEST_ASSERT_EQUAL_INT64(1, game.value("presses"));
    TEST_ASSERT_TRUE(game.press("ramp"));
    TEST_ASSERT_EQUAL_INT64(2, game.value("presses"));
    TEST_ASSERT_EQUAL_INT64(1, game.value("chosen"));
    // Once its condition holds, the option shows, and a tap on its button picks it.
    hand(game, EventType::TOGGLE_SWITCHED);
    hand(game, EventType::SCREEN_TAPPED);
    hand(game, EventType::SCREEN_HELD);
    buildSlides(game);
    slide = ScreenAccess::top(screen);
    TEST_ASSERT_EQUAL_UINT32(3, lv_obj_get_child_count(slide));
    lv_obj_send_event(lv_obj_get_child(slide, 2), LV_EVENT_CLICKED, nullptr);
    screen.render();
    TEST_ASSERT_EQUAL_INT64(3, game.value("chosen"));
    // The time picks the default option. The scoop holds its ball while the choice is open.
    struct HeldScoop : GameScoop {
        uint8_t fired = 0;
        bool holding() const override { return true; }
        uint32_t heldMs() const override { return 60000; }
        bool fire() override {
            fired = uint8_t(fired + 1);
            return true;
        }
    } scoop;
    hand(game, EventType::TOGGLE_SWITCHED);
    hand(game, EventType::SCREEN_HELD);
    machine.scoop = &scoop;
    later(game, 1999);
    TEST_ASSERT_TRUE(game.choosing());
    TEST_ASSERT_EQUAL_UINT8(0, scoop.fired);
    later(game, 2);
    TEST_ASSERT_FALSE(game.choosing());
    machine.scoop = nullptr;
    TEST_ASSERT_EQUAL_INT64(2, game.value("chosen"));
    TEST_ASSERT_EQUAL_UINT8(1, scoop.fired);
    game.stop();
    // A choice names buttons of the mode's slide and picks one of its options.
    static GameInterpreter bad("bad-choice", "bad", defineBadChoice);
    Mistakes report;
    TEST_ASSERT_FALSE(bad.check(machine, report));
    TEST_ASSERT_TRUE(report.holds("choice \"bad\": option \"nowhere\" is no button of a slide"));
}

static void defineFlippers(GameBuilder& g) {
    g.variable("left", 0, Scope::GAME)
        .variable("any", 0, Scope::GAME)
        .variable("held", 0, Scope::GAME);
    g.mode(ModeName{"base"})
        .priority(0)
        .on(GameEvent::named("flipper_pressed:1"), {"left += 1"})
        .on(EventType::FLIPPER_PRESSED, {"any += 1", "held = flippers.left + flippers.right * 2"})
        .on(EventType::FLIPPER_RELEASED, {"held = flippers.left + flippers.right * 2"});
}

// Hands the screen a flipper button's press or release, and gets how many events it gave the game.
static uint8_t flip(GameInterpreter& game, uint8_t button, bool down, uint32_t ms) {
    later(game, ms);
    PinballEvents out;
    TEST_ASSERT_TRUE(
        screen.translate({GPT2_CNT, DriverEventType::FLIPPER_BUTTON, button, down ? 1U : 0U}, out));
    for (uint8_t i = 0; i < out.count; ++i) {
        game.event(out.events[i]);
    }
    return out.count;
}

static void testFlippers() {
    static GameInterpreter game("flippers", "flippers", defineFlippers);
    begin(game);
    game.play();
    // A press reaches the handlers of its button, and the states give the buttons held.
    hand(game, EventType::FLIPPER_PRESSED, 1);
    TEST_ASSERT_EQUAL_INT64(1, game.value("left"));
    TEST_ASSERT_EQUAL_INT64(1, game.value("held"));
    hand(game, EventType::FLIPPER_PRESSED, 2);
    TEST_ASSERT_EQUAL_INT64(1, game.value("left"));
    TEST_ASSERT_EQUAL_INT64(2, game.value("any"));
    TEST_ASSERT_EQUAL_INT64(3, game.value("held"));
    hand(game, EventType::FLIPPER_RELEASED, 1);
    TEST_ASSERT_EQUAL_INT64(2, game.value("held"));
    hand(game, EventType::FLIPPER_RELEASED, 2);
    TEST_ASSERT_EQUAL_INT64(0, game.value("held"));
    game.stop();

    // The flipper buttons reach the game while no choice is open, and they pick an option while
    // one is.
    putPickSlide();
    static GameInterpreter pick("pick", "pick", defineChoice);
    begin(pick);
    pick.play();
    TEST_ASSERT_EQUAL_UINT8(1, flip(pick, FlipperFocus::RIGHT, true, 10));
    TEST_ASSERT_EQUAL_UINT8(1, flip(pick, FlipperFocus::RIGHT, false, 30));
    hand(pick, EventType::SCREEN_HELD);
    buildSlides(pick);
    // The main loop draws the slide before the next flipper press.
    screen.render();
    TEST_ASSERT_TRUE(pick.choosing());
    lv_obj_t* slide = ScreenAccess::top(screen);
    TEST_ASSERT_NOT_NULL(slide);
    TEST_ASSERT_EQUAL_UINT8(0, flip(pick, FlipperFocus::RIGHT, true, 10));
    TEST_ASSERT_EQUAL_UINT8(0, flip(pick, FlipperFocus::RIGHT, false, 30));
    lv_obj_t* focused = lv_group_get_focused(lv_obj_get_group(lv_obj_get_child(slide, 0)));
    TEST_ASSERT_TRUE(focused != nullptr && lv_obj_get_parent(focused) == slide);
    const int64_t option = lv_obj_get_index(focused);
    TEST_ASSERT_EQUAL_UINT8(0, flip(pick, FlipperFocus::RIGHT, true, 10));
    TEST_ASSERT_EQUAL_UINT8(0, flip(pick, FlipperFocus::LEFT, true, FlipperFocus::BOTH_MS / 2));
    TEST_ASSERT_EQUAL_UINT8(0, flip(pick, FlipperFocus::RIGHT, false, 30));
    TEST_ASSERT_EQUAL_UINT8(0, flip(pick, FlipperFocus::LEFT, false, 10));
    screen.render();
    later(pick, 0);
    TEST_ASSERT_FALSE(pick.choosing());
    TEST_ASSERT_EQUAL_INT64(option + 1, pick.value("chosen"));
    TEST_ASSERT_EQUAL_UINT8(1, flip(pick, FlipperFocus::LEFT, true, 10));
    TEST_ASSERT_EQUAL_UINT8(1, flip(pick, FlipperFocus::LEFT, false, 30));
    pick.stop();
}

static void defineSlide(GameBuilder& g) {
    g.variable("score");
    g.mode(ModeName{"base"}).priority(0).on(EventType::SCREEN_TAPPED, {"score += 10"});
    g.mode(ModeName{"show"})
        .slide("play")
        .startOn({EventType::TOGGLE_SWITCHED})
        .stopOn({EventType::SCREEN_HELD});
}

static void testSlide() {
    // The firmware's built-in game carries the slide play.
    static GameInterpreter game("free-play", "free-play", defineSlide);
    begin(game);
    game.play();
    TEST_ASSERT_NULL(ScreenAccess::top(screen));
    hand(game, EventType::TOGGLE_SWITCHED);
    buildSlides(game);
    lv_obj_t* slide = ScreenAccess::top(screen);
    TEST_ASSERT_NOT_NULL(slide);
    TEST_ASSERT_TRUE(lv_obj_get_child_count(slide) > 0);
    hand(game, EventType::SCREEN_TAPPED);
    lv_obj_t* score = lv_obj_get_child(slide, 0);
    TEST_ASSERT_EQUAL_STRING("10", lv_label_get_text(score));
    hand(game, EventType::SCREEN_HELD);
    TEST_ASSERT_NULL(ScreenAccess::top(screen));
    game.stop();
}

static void defineSlideSteps(GameBuilder& g) {
    g.variable("score");
    g.mode(ModeName{"base"}).priority(0).slide("play");
    g.mode(ModeName{"show"})
        .priority(10)
        .slide("play")
        .startOn({EventType::TOGGLE_SWITCHED})
        .stopOn({EventType::SCREEN_HELD});
}

// Moves the clock on by more than a pass's budget for slides with every object a slide builds.
static void slowWidget(const Slide&, uint16_t, lv_obj_t*) {
    GPT2_CNT = GPT2_CNT + GameInterpreter::SLIDE_STEP_US + 100;
}

static void testSlideSteps() {
    // The firmware's built-in game carries the slide play.
    static GameInterpreter game("free-play", "free-play", defineSlideSteps);
    begin(game);
    game.play();
    // Play builds the base mode's slide at once.
    lv_obj_t* base = ScreenAccess::top(screen);
    TEST_ASSERT_NOT_NULL(base);
    const uint32_t children = lv_obj_get_child_count(base);
    TEST_ASSERT_TRUE(children > 1);
    Slide::watch(slowWidget);
    // The slide of a mode an event started shows once its last widget stands, and the base mode's
    // slide shows until then.
    hand(game, EventType::TOGGLE_SWITCHED);
    TEST_ASSERT_EQUAL_PTR(base, ScreenAccess::top(screen));
    uint8_t passes = 0;
    while (ScreenAccess::top(screen) == base && passes < 100) {
        later(game, 0);
        ++passes;
    }
    lv_obj_t* shown = ScreenAccess::top(screen);
    TEST_ASSERT_TRUE(shown != base);
    TEST_ASSERT_NOT_NULL(shown);
    TEST_ASSERT_TRUE(passes > children);
    TEST_ASSERT_EQUAL_UINT32(children, lv_obj_get_child_count(shown));
    // A stop of the mode while its slide builds ends the build, and the base mode's slide shows.
    hand(game, EventType::SCREEN_HELD);
    TEST_ASSERT_EQUAL_PTR(base, ScreenAccess::top(screen));
    hand(game, EventType::TOGGLE_SWITCHED);
    later(game, 0);
    later(game, 0);
    hand(game, EventType::SCREEN_HELD);
    for (uint8_t i = 0; i < 10; ++i) {
        later(game, 0);
    }
    TEST_ASSERT_EQUAL_PTR(base, ScreenAccess::top(screen));
    TEST_ASSERT_EQUAL_UINT32(children, lv_obj_get_child_count(base));
    Slide::watch(nullptr);
    game.stop();
}

static void defineSlideVideo(GameBuilder& g) {
    g.mode(ModeName{"base"}).priority(0).slide("clip");
    g.mode(ModeName{"show"})
        .priority(10)
        .slide("clip")
        .startOn({EventType::TOGGLE_SWITCHED})
        .stopOn({EventType::SCREEN_HELD});
}

static void testSlideVideo() {
    card.files["/games/clip/slides/clip.yml"] = "page:\n  - video: {name: film, file: "
                                                "clip, loop: true, width: 160, height: 120}\n";
    const char* const names[] = {"clip"};
    Mistakes report;
    TEST_ASSERT_TRUE(machine.slides.readGame(files, "clip", names, 1, report));
    static GameInterpreter game("clip", "clip", defineSlideVideo);
    begin(game);
    // Play builds the base mode's slide at once, and its video plays.
    game.play();
    lv_obj_t* baseFilm = game.slideOf({"base"})->object("film");
    TEST_ASSERT_NOT_NULL(baseFilm);
    TEST_ASSERT_TRUE(player.playing(baseFilm));
    // The video of a slide that builds over the passes plays once the slide shows, in place of
    // the base mode's.
    hand(game, EventType::TOGGLE_SWITCHED);
    later(game, 0);
    TEST_ASSERT_TRUE(player.playing(baseFilm));
    later(game, 0);
    lv_obj_t* showFilm = game.slideOf({"show"})->object("film");
    TEST_ASSERT_NOT_NULL(showFilm);
    TEST_ASSERT_TRUE(player.playing(showFilm));
    TEST_ASSERT_FALSE(player.playing(baseFilm));
    // The stop of the mode ends its video with its slide.
    hand(game, EventType::SCREEN_HELD);
    TEST_ASSERT_FALSE(player.playing(showFilm));
    game.stop();
}

static void defineStrip(GameBuilder& g) {
    g.players(2);
    g.variable("score");
    g.mode(ModeName{"base"})
        .priority(0)
        .slide("play")
        .on(EventType::SCREEN_TAPPED, {"score += 1000"})
        .on(EventType::TOGGLE_SWITCHED, {"player.add"})
        .on(EventType::SCREEN_HELD, {"ball.end"});
}

static void testStrip() {
    // The firmware's built-in game carries the slide play, whose strip shows the players.
    static GameInterpreter game("free-play", "free-play", defineStrip);
    begin(game);
    game.play();
    TEST_ASSERT_NOT_NULL(game.slideOf({"base"}));
    TEST_ASSERT_NULL(game.slideOf({"ghost"}));
    TEST_ASSERT_NOT_NULL(game.slideOf({"base"})->object("join"));
    TEST_ASSERT_NULL(game.slideOf({"base"})->object("player_2"));
    // A further player builds the slide anew with a slot for each player.
    hand(game, EventType::TOGGLE_SWITCHED);
    TEST_ASSERT_NOT_NULL(game.slideOf({"base"})->object("player_2"));
    TEST_ASSERT_NULL(game.slideOf({"base"})->object("join"));
    // The strip follows the scores and the turn.
    hand(game, EventType::SCREEN_TAPPED);
    TEST_ASSERT_EQUAL_STRING("1,000", lv_label_get_text(game.slideOf({"base"})->object("score_1")));
    hand(game, EventType::SCREEN_HELD);
    TEST_ASSERT_EQUAL_STRING("0", lv_label_get_text(game.slideOf({"base"})->object("score")));
    // A stage takes the slide from the screen, and the screen's layers take it back.
    lv_obj_t* stage = lv_obj_create(lv_screen_active());
    lv_obj_t* layer = ScreenAccess::top(screen);
    TEST_ASSERT_NOT_NULL(layer);
    game.stage(stage);
    TEST_ASSERT_TRUE(lv_obj_get_child_count(stage) > 0);
    TEST_ASSERT_EQUAL_UINT32(0, lv_obj_get_child_count(layer));
    TEST_ASSERT_EQUAL_STRING("0", lv_label_get_text(game.slideOf({"base"})->object("score")));
    lv_obj_delete(stage);
    game.stage(nullptr);
    TEST_ASSERT_TRUE(lv_obj_get_child_count(layer) > 0);
    game.stop();
}

static void defineMachineFile(GameBuilder& g) {
    g.variable("plays", 0, Scope::MACHINE).variable("best", 7, Scope::MACHINE);
    g.variable("seen", 0, Scope::GAME);
    g.intro({"plays += 1", "seen = best"});
}

static void testMachineFile() {
    static GameInterpreter game("machine", "machine", defineMachineFile);
    const std::string path = "/games/machine/machine.yml";
    card.files.erase(path);
    // A first start finds no file and keeps the start values.
    begin(game);
    TEST_ASSERT_EQUAL_INT64(1, game.value("plays"));
    TEST_ASSERT_EQUAL_INT64(7, game.value("seen"));
    game.play();
    game.endPlay();
    game.end();
    service.serveAll();
    later(game, 1);
    TEST_ASSERT_TRUE(game.done());
    game.stop();
    TEST_ASSERT_NOT_EQUAL(std::string::npos, card.files[path].find("plays: 1"));
    // The next start reads the file before the intro's lines run.
    card.files[path] = "plays: 4\nbest: 9\n";
    begin(game);
    TEST_ASSERT_EQUAL_INT64(5, game.value("plays"));
    TEST_ASSERT_EQUAL_INT64(9, game.value("seen"));
    game.stop();
    // A broken file leaves the values as they were.
    card.files[path] = "plays: [";
    begin(game);
    TEST_ASSERT_EQUAL_INT64(6, game.value("plays"));
    game.stop();
    card.files.erase(path);
}

static void definePlayers(GameBuilder& g) {
    constexpr TimerName CLOCK{"clock"};
    g.players(2).balls(2);
    g.variable("score").variable("ends");
    g.mode(ModeName{"base"})
        .priority(0)
        .timer(CLOCK, 3000)
        .on(EventType::SCREEN_TAPPED, {"score += 10", "timer.start clock"})
        .on(CLOCK.done(), {"ends += 1"})
        .on(EventType::TOGGLE_SWITCHED, {"player.add"})
        .on(EventType::SCREEN_HELD, {"ball.end"});
    g.mode(ModeName{"ball"}).priority(5).startOn({EventType::SEA_LION_SHOT});
    g.mode(ModeName{"kept"}).priority(6).runsPlay().startOn({EventType::SEA_LION_SHOT});
}

static void testPlayers() {
    static GameInterpreter game("players", "players", definePlayers);
    begin(game);
    // A player joins only in Play, and up to the players the game takes.
    TEST_ASSERT_FALSE(game.joinable());
    hand(game, EventType::TOGGLE_SWITCHED);
    TEST_ASSERT_EQUAL_UINT8(1, game.players());
    game.play();
    TEST_ASSERT_TRUE(game.joinable());
    hand(game, EventType::TOGGLE_SWITCHED);
    TEST_ASSERT_EQUAL_UINT8(2, game.players());
    TEST_ASSERT_FALSE(game.joinable());
    TEST_ASSERT_FALSE(game.addPlayer());
    hand(game, EventType::SEA_LION_SHOT);
    hand(game, EventType::SCREEN_TAPPED);
    TEST_ASSERT_EQUAL_INT64(10, game.score(0));
    later(game, 1000);
    // The ball's end stops the modes that do not run through Play and hands the turn on. The
    // second player starts at 0, and the first player's timer stands still meanwhile.
    hand(game, EventType::SCREEN_HELD);
    TEST_ASSERT_EQUAL_UINT8(1, game.currentPlayer());
    TEST_ASSERT_FALSE(game.running({"ball"}));
    TEST_ASSERT_TRUE(game.running({"kept"}));
    TEST_ASSERT_EQUAL_INT64(0, game.value("score"));
    later(game, 5000);
    TEST_ASSERT_EQUAL_INT64(0, game.value("ends"));
    // The first player's second ball follows the last player's first, and nobody joins then.
    hand(game, EventType::SCREEN_HELD);
    TEST_ASSERT_EQUAL_UINT8(0, game.currentPlayer());
    TEST_ASSERT_FALSE(game.joinable());
    TEST_ASSERT_EQUAL_INT64(10, game.value("score"));
    later(game, 1999);
    TEST_ASSERT_EQUAL_INT64(0, game.value("ends"));
    later(game, 1);
    TEST_ASSERT_EQUAL_INT64(1, game.value("ends"));
    TEST_ASSERT_EQUAL_INT64(0, game.score(1));
    // Play ends after the last player's last ball, and a ball's end after it changes nothing.
    hand(game, EventType::SCREEN_HELD);
    TEST_ASSERT_FALSE(game.done());
    hand(game, EventType::SCREEN_HELD);
    TEST_ASSERT_TRUE(game.done());
    hand(game, EventType::SCREEN_HELD);
    TEST_ASSERT_EQUAL_UINT8(1, game.currentPlayer());
    game.stop();
}

static void defineSettings(GameBuilder& g) {
    g.setting("rounds", "Balls", 3, 1, 5)
        .setting("level", "Difficulty", {"easy", "normal", "hard"}, 1)
        .ballsFrom("rounds");
    g.variable("level", -1, Scope::GAME);
    g.mode(ModeName{"base"})
        .priority(0)
        .on(EventType::SCREEN_TAPPED, {"level = setting.level"})
        .on(EventType::SCREEN_HELD, {"ball.end"});
}

static void defineBadSettings(GameBuilder& g) {
    g.setting("rounds", "Balls", 9, 1, 5).setting("rounds", "Again", 1, 1, 5).ballsFrom("gone");
}

static void testSettings() {
    static GameInterpreter game("settings", "settings", defineSettings);
    Mistakes report;
    TEST_ASSERT_TRUE(game.check(machine, report));
    // The defaults stand until the file is read.
    TEST_ASSERT_EQUAL_UINT8(2, game.settingCount());
    TEST_ASSERT_EQUAL_INT32(3, game.settingValue(0));
    TEST_ASSERT_EQUAL_INT32(1, game.settingValue(1));
    GameSetting level;
    TEST_ASSERT_TRUE(game.setting(1, level));
    TEST_ASSERT_EQUAL_STRING("Difficulty", level.label);
    TEST_ASSERT_EQUAL_INT32(2, level.max);
    TEST_ASSERT_EQUAL_INT32(1, level.start);
    TEST_ASSERT_EQUAL_STRING("hard", level.options[2]);
    TEST_ASSERT_FALSE(game.setting(2, level));
    // The file gives the values it holds. A name the game lacks and a value outside its range
    // change nothing.
    card.files["/games/settings/settings.yml"] = "# saved by the host\n"
                                                 "rounds: 1\n"
                                                 "level: hard\n"
                                                 "speed: 4\n";
    TEST_ASSERT_TRUE(game.readSettings(files, nullptr));
    TEST_ASSERT_EQUAL_INT32(1, game.settingValue(0));
    TEST_ASSERT_EQUAL_INT32(2, game.settingValue(1));
    card.files["/games/settings/settings.yml"] = "rounds: 7\nlevel: wild\n";
    TEST_ASSERT_TRUE(game.readSettings(files, nullptr));
    TEST_ASSERT_EQUAL_INT32(3, game.settingValue(0));
    TEST_ASSERT_EQUAL_INT32(1, game.settingValue(1));
    card.files.erase("/games/settings/settings.yml");
    TEST_ASSERT_TRUE(game.readSettings(files, nullptr));
    TEST_ASSERT_EQUAL_INT32(3, game.settingValue(0));
    // A change stays inside the range and is written as the file.
    TEST_ASSERT_FALSE(game.changeSetting(0, 6));
    TEST_ASSERT_TRUE(game.changeSetting(0, 1));
    TEST_ASSERT_TRUE(game.changeSetting(1, 2));
    TEST_ASSERT_TRUE(game.writeSettings(files, nullptr));
    TEST_ASSERT_EQUAL_STRING("rounds: 1\nlevel: hard\n",
                             card.files["/games/settings/settings.yml"].c_str());
    // The rules read a setting, and the balls come from one.
    begin(game);
    game.play();
    hand(game, EventType::SCREEN_TAPPED);
    TEST_ASSERT_EQUAL_INT64(2, game.value("level"));
    TEST_ASSERT_FALSE(game.done());
    hand(game, EventType::SCREEN_HELD);
    TEST_ASSERT_TRUE(game.done());
    game.stop();
    // A default outside its range, a setting declared twice and balls from no setting are
    // mistakes.
    static GameInterpreter bad("bad-settings", "bad", defineBadSettings);
    Mistakes mistakes;
    TEST_ASSERT_FALSE(bad.check(machine, mistakes));
    TEST_ASSERT_TRUE(mistakes.holds("setting \"rounds\": default 9 outside 1 to 5"));
    TEST_ASSERT_TRUE(mistakes.holds("setting \"rounds\" declared twice"));
    TEST_ASSERT_TRUE(mistakes.holds("balls: setting \"gone\" unknown"));
}

static void defineOptions(GameBuilder& g) {
    g.variable("score").variable("level", -1).variable("won", -1).variable("time", -1);
    g.variable("save_s", 6);
    g.goal("score >= 1000");
    g.option("play", "GAME")
        .choice("standard", "STANDARD")
        .choice("challenge", "1000 CHALLENGE", "The clock counts.")
        .choiceHighScores(GameDefinition::Scores::TIME);
    g.option("difficulty", "DIFFICULTY", 1)
        .choice("easy", "EASY")
        .choiceSets("save_s", 10)
        .choiceBalls(5)
        .choice("normal", "NORMAL")
        .choice("hard", "HARD")
        .choiceSets("save_s", 0)
        .choiceBalls(2);
    g.card("RAMPS", "Ball save {save_s}s.")
        .card("CHALLENGE", "Reach 1000 against the clock.", "option.play.challenge")
        .card("HARD", "No ball save.", "option.difficulty == 2");
    g.mode(ModeName{"base"})
        .priority(0)
        .slide("clock")
        .on(EventType::SCREEN_TAPPED,
            {"level = option.difficulty", "score += option.play.challenge"})
        .on(EventType::TOGGLE_SWITCHED, {"won = goal.reached", "time = goal.time"});
}

static void defineBadOptions(GameBuilder& g) {
    g.variable("score");
    g.option("play", "GAME").choice("standard", "STANDARD").choice("challenge", "CHALLENGE");
    g.card("RAMPS", "Every ramp scores.", "score > 0");
    g.mode(ModeName{"base"})
        .priority(0)
        .on(EventType::SCREEN_TAPPED, {"score += option.play.timed"})
        .on(EventType::TOGGLE_SWITCHED, {"score += option.speed"})
        .on(EventType::SCREEN_HELD, {"score += goal.time"});
}

static void testOptions() {
    card.files["/games/options/slides/clock.yml"] =
        "page:\n  - label: {name: clock, text: \"{goal.time:time}\"}\n";
    const char* const names[] = {"clock"};
    Mistakes slides;
    TEST_ASSERT_TRUE(machine.slides.readGame(files, "options", names, 1, slides));
    static GameInterpreter game("options", "options", defineOptions);
    Mistakes report;
    TEST_ASSERT_TRUE_MESSAGE(game.check(machine, report),
                             report.seen.empty() ? "" : report.seen[0].c_str());
    // The slides may show the time to the goal.
    size_t count = 0;
    const char* const* values = game.slideValues(count);
    TEST_ASSERT_EQUAL_STRING(GameInterpreter::CLOCK_VALUE, values[count - 1]);
    // The default choices stand until a pick, which stays inside the choices.
    TEST_ASSERT_EQUAL_UINT8(0, game.pick(0));
    TEST_ASSERT_EQUAL_UINT8(1, game.pick(1));
    TEST_ASSERT_EQUAL_UINT8(0, game.pick(2));
    GameOption difficulty;
    TEST_ASSERT_TRUE(game.option(1, difficulty));
    TEST_ASSERT_EQUAL_UINT8(1, difficulty.start);
    TEST_ASSERT_FALSE(game.changePick(1, 3));
    TEST_ASSERT_FALSE(game.changePick(2, 0));
    TEST_ASSERT_EQUAL_UINT8(1, game.pick(1));
    // The rule card shows a line whose condition holds for the picks.
    TEST_ASSERT_TRUE(game.showsCardLine(0));
    TEST_ASSERT_FALSE(game.showsCardLine(1));
    TEST_ASSERT_FALSE(game.showsCardLine(2));
    TEST_ASSERT_FALSE(game.showsCardLine(3));
    TEST_ASSERT_TRUE(game.changePick(0, 1));
    TEST_ASSERT_TRUE(game.changePick(1, 2));
    TEST_ASSERT_TRUE(game.showsCardLine(1));
    TEST_ASSERT_TRUE(game.showsCardLine(2));
    // The rules read the picked choices, and the goal's values before the goal.
    begin(game);
    game.play();
    hand(game, EventType::SCREEN_TAPPED);
    TEST_ASSERT_EQUAL_INT64(2, game.value("level"));
    TEST_ASSERT_EQUAL_INT64(1, game.value("score"));
    hand(game, EventType::TOGGLE_SWITCHED);
    TEST_ASSERT_EQUAL_INT64(0, game.value("won"));
    TEST_ASSERT_EQUAL_INT64(0, game.value("time"));
    // The slide shows the time in minutes, seconds and tenths.
    TEST_ASSERT_EQUAL_STRING("0:00.0", lv_label_get_text(game.slideOf({"base"})->object("clock")));
    // The picked choices give the start values, the balls and the list of high scores, and the
    // rule card's figures.
    TEST_ASSERT_EQUAL_INT64(0, game.value("save_s"));
    game.stop();
    TEST_ASSERT_EQUAL_UINT8(2, game.ballsEach());
    TEST_ASSERT_TRUE(game.scoreKind() == ScoreKind::TIME);
    const uint8_t picks[] = {game.pick(0), game.pick(1)};
    char text[64];
    fillFigures(*game.rules(), nullptr, picks, GameDefinition::GAME, game.rules()->card[0].text,
                text, sizeof text);
    TEST_ASSERT_EQUAL_STRING("Ball save 0s.", text);
    // The settings' file keeps the picks under options. A choice the game lacks leaves the
    // default, and a line at the margin ends the options.
    TEST_ASSERT_TRUE(game.writeSettings(files, nullptr));
    TEST_ASSERT_EQUAL_STRING("options:\n  play: challenge\n  difficulty: hard\n",
                             card.files["/games/options/settings.yml"].c_str());
    card.files["/games/options/settings.yml"] =
        "options:\n  difficulty: easy\n  play: timed\nspeed: 4\n  play: challenge\n";
    TEST_ASSERT_TRUE(game.readSettings(files, nullptr));
    TEST_ASSERT_EQUAL_UINT8(0, game.pick(0));
    TEST_ASSERT_EQUAL_UINT8(0, game.pick(1));
    TEST_ASSERT_FALSE(game.showsCardLine(1));
    card.files.erase("/games/options/settings.yml");
    TEST_ASSERT_TRUE(game.readSettings(files, nullptr));
    TEST_ASSERT_EQUAL_UINT8(1, game.pick(1));
    // A choice without a start value leaves the variable's, and the balls and the list come from
    // the game.
    TEST_ASSERT_EQUAL_UINT8(3, game.ballsEach());
    TEST_ASSERT_TRUE(game.scoreKind() == ScoreKind::SCORE);
    begin(game);
    game.play();
    TEST_ASSERT_EQUAL_INT64(6, game.value("save_s"));
    game.stop();
    // A choice, an option and the goal's values the game lacks are mistakes, and so is a card
    // line's condition that reads more than the options.
    static GameInterpreter bad("bad-options", "bad", defineBadOptions);
    Mistakes mistakes;
    TEST_ASSERT_FALSE(bad.check(machine, mistakes));
    TEST_ASSERT_TRUE(mistakes.holds("\"score += option.play.timed\": name unknown"));
    TEST_ASSERT_TRUE(mistakes.holds("\"score += option.speed\": name unknown"));
    TEST_ASSERT_TRUE(mistakes.holds("\"score += goal.time\": name unknown"));
    TEST_ASSERT_TRUE(mistakes.holds("card line \"RAMPS\": \"score > 0\": name unknown"));
    TEST_ASSERT_FALSE(bad.showsCardLine(0));
}

static void defineScoreKeys(GameBuilder& g) {
    g.variable("score");
    g.goal("score >= 1000");
    g.highScores(GameDefinition::Scores::NONE);
    g.setting("rounds", "ROUNDS", 3, 1, 5);
    g.setting("music", "MUSIC", {"calm", "loud"}).sharedScores();
    g.setting("tilt", "TILT", {"soft", "strict"}, 1);
    g.ballsFrom("rounds");
    g.option("play", "GAME")
        .choice("standard", "STANDARD")
        .choice("challenge", "CHALLENGE")
        .choiceHighScores(GameDefinition::Scores::TIME);
    g.option("look", "LOOK", 0, true).choice("day", "DAY").choice("night", "NIGHT");
    g.mode(ModeName{"base"}).priority(0).on(EventType::SCREEN_TAPPED, {"score += 1"});
}

static void defineLongKeys(GameBuilder& g) {
    g.variable("score");
    g.setting("a_setting_whose_name_runs_long", "LONG", 1, 1, 100000);
    g.option("an_option_whose_name_runs_long_on_purpose", "LONG")
        .choice("a_choice_whose_name_runs_long_as_well", "LONG")
        .choice("short", "SHORT");
    g.mode(ModeName{"base"}).priority(0).on(EventType::SCREEN_TAPPED, {"score += 1"});
}

static void testScoreKeys() {
    static GameInterpreter game("score-keys", "keys", defineScoreKeys);
    Mistakes report;
    TEST_ASSERT_TRUE_MESSAGE(game.check(machine, report),
                             report.seen.empty() ? "" : report.seen[0].c_str());
    // The key names the picked choices of the options that split the lists, then the values of
    // the settings that split them, an option's name for a setting of options.
    char key[Game::SCORES_KEY_BYTES];
    TEST_ASSERT_TRUE(game.changePick(0, 1));
    TEST_ASSERT_TRUE(game.changePick(1, 1));
    TEST_ASSERT_TRUE(game.changeSetting(0, 5));
    TEST_ASSERT_TRUE(game.changeSetting(1, 1));
    game.scoresKey(key, false);
    TEST_ASSERT_EQUAL_STRING("play.challenge rounds=5 tilt=strict", key);
    game.scoresKey(key, true);
    TEST_ASSERT_EQUAL_STRING("play.standard rounds=3 tilt=strict", key);
    // A key the game keeps a list under fits, each other key not.
    TEST_ASSERT_TRUE(game.keepsScores("play.challenge rounds=5 tilt=strict"));
    TEST_ASSERT_TRUE(game.keepsScores("play.challenge rounds=1 tilt=soft"));
    const char* const others[] = {
        "play.standard rounds=3 tilt=strict",   // the standard game keeps no list
        "play.challenge rounds=6 tilt=strict",
        "play.challenge rounds=05 tilt=strict",
        "play.challenge rounds= tilt=strict",
        "play.challenge rounds=5 tilt=loose",
        "play.challenge rounds=5",
        "play.challenge rounds=5 tilt=strict music=calm",
        "play.challenge tilt=strict rounds=5",
        "play.challenge look.day rounds=5 tilt=strict",
        "",
    };
    for (const char* other : others) {
        TEST_ASSERT_FALSE_MESSAGE(game.keepsScores(other), other);
    }
    // A game whose keys can take more than their room is a mistake.
    static GameInterpreter longKeys("long-keys", "long", defineLongKeys);
    Mistakes mistakes;
    TEST_ASSERT_FALSE(longKeys.check(machine, mistakes));
    TEST_ASSERT_TRUE(mistakes.holds(
        "the options and settings name a list of high scores in 117 characters, more than 95"));
}

// A drain whose store holds both balls at first and releases one whenever no release runs, until
// the test ends the release.
struct StandInDrain : GameDrain {
    uint8_t held = GameInterpreter::MACHINE_BALLS;
    bool busy = false;
    uint8_t releases = 0;

    uint8_t stored() const override { return held; }
    bool ballAt(Place place) const override { return held > (place == Place::FRONT ? 0 : 1); }
    uint8_t known() const override { return held; }
    bool release() override {
        if (busy || held == 0) {
            return false;
        }
        busy = true;
        ++releases;
        return true;
    }
    bool releasing() const override { return busy; }
    void confirm(uint8_t balls) override { held = balls; }
    void reset() override {}
};

// A scoop that holds a ball while the test says so.
struct StandInScoop : GameScoop {
    bool ball = false;
    uint32_t sinceMs = 0;
    uint8_t fired = 0;

    bool holding() const override { return ball; }
    uint32_t heldMs() const override { return ball ? fakeMillis - sinceMs : 0; }
    bool fire() override {
        fired = uint8_t(fired + 1);
        return true;
    }
};

static StandInDrain standInDrain;
static StandInScoop standInScoop;

// Ends the release the game started, as the store's event does.
static void released(GameInterpreter& game) {
    standInDrain.busy = false;
    --standInDrain.held;
    hand(game, EventType::BALL_RELEASED, 0, standInDrain.held);
}

// Brings a drained ball into the store, as the store's event does.
static void stored(GameInterpreter& game) {
    ++standInDrain.held;
    hand(game, EventType::BALL_STORED, 0, standInDrain.held);
}

static void defineBalls(GameBuilder& g) {
    g.balls(2);
    const char* const names[] = {"launched", "saved",   "started", "ended",
                                 "ends",     "playing", "locked"};
    for (const char* name : names) {
        g.variable(name, 0, Scope::GAME);
    }
    g.mode(ModeName{"base"})
        .priority(0)
        .on(GameEvent::ballLaunched(), {"launched += 1"})
        .on(GameEvent::multiballStarted(), {"started += 1"})
        .on(GameEvent::multiballEnded(), {"ended += 1"})
        .on(GameEvent::ballEnded(), {"ends += 1"})
        .on(EventType::SCREEN_HELD, {"ball.add"})
        .on(EventType::TOGGLE_SWITCHED, {"playing = balls.in_play"})
        .on(EventType::BALL_IN_SCOOP, {"locked = scoop.holding"});
    // A ball save is a mode that answers a drain with a further ball while it runs.
    g.mode(ModeName{"save"})
        .priority(10)
        .startOn({EventType::SCREEN_TAPPED})
        .timeout(5000)
        .on(EventType::BALL_DRAINED, {"ball.add", "saved += 1"});
}

static void testBalls() {
    machine.drain = &standInDrain;
    machine.scoop = &standInScoop;
    standInDrain = StandInDrain{};
    standInScoop = StandInScoop{};
    static GameInterpreter game("balls", "balls", defineBalls);
    begin(game);
    // Play asks the store for the first ball, and the first top lane after it launches the ball.
    // Another contact launches nothing.
    game.play();
    TEST_ASSERT_EQUAL_UINT8(1, standInDrain.releases);
    released(game);
    hand(game, EventType::SEA_LION_SHOT);
    TEST_ASSERT_EQUAL_INT64(0, game.value("launched"));
    hand(game, EventType::TOP_LANE_PASSED);
    hand(game, EventType::TOP_LANE_PASSED);
    TEST_ASSERT_EQUAL_INT64(1, game.value("launched"));
    hand(game, EventType::TOGGLE_SWITCHED);
    TEST_ASSERT_EQUAL_INT64(1, game.value("playing"));
    // A drain while the ball save runs releases a further ball, and the ball goes on once the
    // drained one reaches the store.
    hand(game, EventType::SCREEN_TAPPED);
    hand(game, EventType::BALL_DRAINED);
    TEST_ASSERT_EQUAL_INT64(1, game.value("saved"));
    TEST_ASSERT_EQUAL_UINT8(2, standInDrain.releases);
    stored(game);
    TEST_ASSERT_EQUAL_INT64(0, game.value("ends"));
    released(game);
    hand(game, EventType::TOP_LANE_PASSED);
    TEST_ASSERT_EQUAL_INT64(2, game.value("launched"));
    // A second ball starts a multiball, and a third is refused.
    hand(game, EventType::SCREEN_HELD);
    TEST_ASSERT_EQUAL_UINT8(3, standInDrain.releases);
    released(game);
    TEST_ASSERT_EQUAL_INT64(1, game.value("started"));
    hand(game, EventType::SCREEN_HELD);
    TEST_ASSERT_EQUAL_UINT8(3, standInDrain.releases);
    // The ball save replaces a drained ball of the multiball, which goes on. The store releases
    // the ball once it holds it.
    hand(game, EventType::BALL_DRAINED);
    TEST_ASSERT_EQUAL_INT64(2, game.value("saved"));
    TEST_ASSERT_EQUAL_UINT8(3, standInDrain.releases);
    stored(game);
    TEST_ASSERT_EQUAL_INT64(0, game.value("ended"));
    TEST_ASSERT_EQUAL_UINT8(4, standInDrain.releases);
    released(game);
    TEST_ASSERT_EQUAL_INT64(1, game.value("started"));
    // Once the save is over, a drain down to one ball ends the multiball when the store holds it.
    later(game, 5001);
    hand(game, EventType::BALL_DRAINED);
    TEST_ASSERT_EQUAL_INT64(0, game.value("ended"));
    stored(game);
    TEST_ASSERT_EQUAL_INT64(1, game.value("ended"));
    TEST_ASSERT_EQUAL_INT64(0, game.value("ends"));
    // The scoop kicks its ball out once it has rested, which an open choice would hold back.
    standInScoop.ball = true;
    standInScoop.sinceMs = fakeMillis;
    hand(game, EventType::BALL_IN_SCOOP);
    TEST_ASSERT_EQUAL_INT64(1, game.value("locked"));
    later(game, GameInterpreter::SCOOP_EJECT_MS - 1);
    TEST_ASSERT_EQUAL_UINT8(0, standInScoop.fired);
    later(game, 2);
    TEST_ASSERT_EQUAL_UINT8(1, standInScoop.fired);
    standInScoop.ball = false;
    hand(game, EventType::BALL_LEFT_SCOOP);
    // The last ball ends the ball once the store holds it, and the next ball comes from the store.
    hand(game, EventType::BALL_DRAINED);
    TEST_ASSERT_EQUAL_INT64(0, game.value("ends"));
    stored(game);
    TEST_ASSERT_EQUAL_INT64(1, game.value("ends"));
    TEST_ASSERT_EQUAL_INT64(2, game.value("saved"));
    TEST_ASSERT_EQUAL_UINT8(5, standInDrain.releases);
    released(game);
    TEST_ASSERT_FALSE(game.done());
    hand(game, EventType::BALL_DRAINED);
    stored(game);
    TEST_ASSERT_TRUE(game.done());
    game.stop();
    // With one ball in the store, Play asks for it, and it is the only ball in play. A further
    // ball is refused.
    standInDrain = StandInDrain{};
    standInDrain.held = 1;
    begin(game);
    game.play();
    TEST_ASSERT_EQUAL_UINT8(1, standInDrain.releases);
    released(game);
    hand(game, EventType::TOGGLE_SWITCHED);
    TEST_ASSERT_EQUAL_INT64(1, game.value("playing"));
    TEST_ASSERT_EQUAL_INT64(0, game.value("started"));
    hand(game, EventType::SCREEN_HELD);
    TEST_ASSERT_EQUAL_UINT8(1, standInDrain.releases);
    // A ball put into the store by hand ends nothing, and a further ball now comes.
    stored(game);
    TEST_ASSERT_EQUAL_INT64(0, game.value("ends"));
    hand(game, EventType::TOGGLE_SWITCHED);
    TEST_ASSERT_EQUAL_INT64(1, game.value("playing"));
    hand(game, EventType::SCREEN_HELD);
    TEST_ASSERT_EQUAL_UINT8(2, standInDrain.releases);
    released(game);
    TEST_ASSERT_EQUAL_INT64(1, game.value("started"));
    game.stop();
    // An empty store gives its first ball once it holds one.
    standInDrain = StandInDrain{};
    standInDrain.held = 0;
    begin(game);
    game.play();
    TEST_ASSERT_EQUAL_UINT8(0, standInDrain.releases);
    stored(game);
    TEST_ASSERT_EQUAL_UINT8(1, standInDrain.releases);
    TEST_ASSERT_EQUAL_INT64(0, game.value("ends"));
    game.stop();
    machine.drain = nullptr;
    machine.scoop = nullptr;
}

static void testBallStuck() {
    machine.drain = &standInDrain;
    standInDrain = StandInDrain{};
    static GameInterpreter game("stuck", "stuck", defineBalls);
    begin(game);
    game.play();
    released(game);
    // The second ball of a multiball stays in the store.
    hand(game, EventType::SCREEN_HELD);
    TEST_ASSERT_EQUAL_UINT8(2, standInDrain.releases);
    standInDrain.busy = false;
    hand(game, EventType::RELEASE_FAILED);
    later(game, 5001);
    TEST_ASSERT_EQUAL_UINT8(2, standInDrain.releases);
    // The first ball drains meanwhile, and the ball save asks for one more.
    hand(game, EventType::SCREEN_TAPPED);
    hand(game, EventType::BALL_DRAINED);
    TEST_ASSERT_EQUAL_INT64(1, game.value("saved"));
    stored(game);
    TEST_ASSERT_EQUAL_UINT8(2, standInDrain.releases);
    TEST_ASSERT_EQUAL_INT64(0, game.value("ends"));
    // A shake frees the ball, and the store releases the one the ball save asked for.
    released(game);
    TEST_ASSERT_EQUAL_UINT8(3, standInDrain.releases);
    hand(game, EventType::TOGGLE_SWITCHED);
    TEST_ASSERT_EQUAL_INT64(1, game.value("playing"));
    released(game);
    hand(game, EventType::TOGGLE_SWITCHED);
    TEST_ASSERT_EQUAL_INT64(2, game.value("playing"));
    game.stop();
    machine.drain = nullptr;
}

static void defineSaveAlone(GameBuilder& g) {
    g.balls(1);
    g.mode(ModeName{"base"}).priority(0).on(EventType::BALL_DRAINED, {"ball.add"});
}

static void defineNoAdd(GameBuilder& g) {
    g.balls(1);
    g.variable("hits", 0, Scope::GAME);
    g.mode(ModeName{"base"}).priority(0).on(EventType::BUMPER_HIT, {"hits += 1"});
}

static void testBallsNeeded() {
    static GameInterpreter both("both", "both", defineBalls);
    static GameInterpreter save("save", "save", defineSaveAlone);
    static GameInterpreter none("none", "none", defineNoAdd);
    for (GameInterpreter* game : {&both, &save, &none}) {
        begin(*game);
        game->stop();
    }
    TEST_ASSERT_EQUAL_UINT8(2, both.ballsNeeded());
    TEST_ASSERT_EQUAL_UINT8(1, save.ballsNeeded());
    TEST_ASSERT_EQUAL_UINT8(1, none.ballsNeeded());
}

static void defineGoal(GameBuilder& g) {
    g.players(2).balls(2);
    g.variable("score").variable("points", 500);
    const char* const counts[] = {"reached", "ends", "late", "at"};
    for (const char* name : counts) {
        g.variable(name, 0, Scope::GAME);
    }
    g.goal("score >= 1000");
    g.option("clock", "CLOCK")
        .choice("runs", "RUNS")
        .choice("pauses", "PAUSES")
        .choiceGoal("score >= 1000", 0, true)
        .choiceBalls(GameDefinition::UNLIMITED)
        .choice("timed", "TIMED")
        .choiceGoal(nullptr, 3000);
    g.mode(ModeName{"base"})
        .priority(0)
        .on(EventType::SCREEN_TAPPED, {"score += points"})
        .on(EventType::SEA_LION_SHOT, {"at = goal.time"})
        .on(EventType::TOGGLE_SWITCHED, {"late += 1"})
        .on(GameEvent::goalReached(), {"reached += 1"})
        .on(GameEvent::ballEnded(), {"ends += 1"});
}

// Plays a ball from the store's release to its drain, with the time of each step on the clock.
static void playBall(GameInterpreter& game, uint32_t waitMs, uint32_t playMs, uint32_t restMs) {
    released(game);
    later(game, waitMs);
    hand(game, EventType::TOP_LANE_PASSED);
    later(game, playMs);
    hand(game, EventType::BALL_DRAINED);
    later(game, restMs);
    stored(game);
}

static void testGoal() {
    machine.drain = &standInDrain;
    standInDrain = StandInDrain{};
    static GameInterpreter game("goal", "goal", defineGoal);
    begin(game);
    game.play();
    TEST_ASSERT_TRUE(game.addPlayer());
    // The clock starts at the launch, so the wait in the plunger lane costs nothing.
    released(game);
    later(game, 1000);
    hand(game, EventType::TOP_LANE_PASSED);
    later(game, 2000);
    hand(game, EventType::SEA_LION_SHOT);
    TEST_ASSERT_EQUAL_INT64(2000, game.value("at"));
    // It runs through the drain until the ball ends, and stands while the second player is up.
    hand(game, EventType::BALL_DRAINED);
    later(game, 500);
    stored(game);
    TEST_ASSERT_EQUAL_UINT8(1, game.currentPlayer());
    released(game);
    later(game, 700);
    hand(game, EventType::TOP_LANE_PASSED);
    later(game, 400);
    hand(game, EventType::SEA_LION_SHOT);
    TEST_ASSERT_EQUAL_INT64(400, game.value("at"));
    // The goal stops the clock at the event that made it hold, and the player leaves play. The
    // ball drains without reaching the rules and ends no ball.
    hand(game, EventType::SCREEN_TAPPED);
    later(game, 100);
    hand(game, EventType::SCREEN_TAPPED);
    TEST_ASSERT_EQUAL_INT64(1, game.value("reached"));
    TEST_ASSERT_EQUAL_UINT32(500, game.time(1));
    TEST_ASSERT_EQUAL_UINT32(Game::NO_TIME, game.time(0));
    later(game, 900);
    hand(game, EventType::TOGGLE_SWITCHED);
    TEST_ASSERT_EQUAL_INT64(0, game.value("late"));
    hand(game, EventType::BALL_DRAINED);
    stored(game);
    // The first player's clock goes on from where it stood, and play ends once no player is left.
    TEST_ASSERT_EQUAL_UINT8(0, game.currentPlayer());
    released(game);
    later(game, 300);
    hand(game, EventType::TOP_LANE_PASSED);
    later(game, 1000);
    hand(game, EventType::SCREEN_TAPPED);
    hand(game, EventType::SCREEN_TAPPED);
    TEST_ASSERT_EQUAL_UINT32(3500, game.time(0));
    TEST_ASSERT_EQUAL_INT64(2, game.value("reached"));
    TEST_ASSERT_FALSE(game.done());
    hand(game, EventType::BALL_DRAINED);
    stored(game);
    TEST_ASSERT_TRUE(game.done());
    TEST_ASSERT_EQUAL_INT64(1, game.value("ends"));
    game.stop();
    // pause: drain stands the clock from a drain to the next launch, and unlimited balls go on
    // past the game's balls until the goal.
    TEST_ASSERT_TRUE(game.changePick(0, 1));
    standInDrain = StandInDrain{};
    begin(game);
    game.play();
    playBall(game, 700, 1000, 3000);
    for (uint8_t b = 0; b < 3; ++b) {
        playBall(game, 2000, 500, 1000);
    }
    TEST_ASSERT_FALSE(game.done());
    released(game);
    hand(game, EventType::TOP_LANE_PASSED);
    later(game, 250);
    hand(game, EventType::SEA_LION_SHOT);
    TEST_ASSERT_EQUAL_INT64(2750, game.value("at"));
    // An event handed on after a later pass stops the clock at the time it carries.
    const uint32_t tapped = GPT2_CNT;
    later(game, 5000);
    game.event({tapped, EventType::SCREEN_TAPPED, 0, 0});
    game.event({tapped, EventType::SCREEN_TAPPED, 0, 0});
    TEST_ASSERT_EQUAL_UINT32(2750, game.time(0));
    hand(game, EventType::BALL_DRAINED);
    stored(game);
    TEST_ASSERT_TRUE(game.done());
    game.stop();
    // A time limit ends the player's game without the goal, and the ball drains outside the
    // rules.
    TEST_ASSERT_TRUE(game.changePick(0, 2));
    standInDrain = StandInDrain{};
    begin(game);
    game.play();
    released(game);
    later(game, 500);
    hand(game, EventType::TOP_LANE_PASSED);
    later(game, 2999);
    hand(game, EventType::TOGGLE_SWITCHED);
    TEST_ASSERT_EQUAL_INT64(1, game.value("late"));
    later(game, 1);
    hand(game, EventType::TOGGLE_SWITCHED);
    TEST_ASSERT_EQUAL_INT64(1, game.value("late"));
    TEST_ASSERT_EQUAL_INT64(0, game.value("reached"));
    TEST_ASSERT_EQUAL_UINT32(Game::NO_TIME, game.time(0));
    TEST_ASSERT_FALSE(game.done());
    hand(game, EventType::BALL_DRAINED);
    stored(game);
    TEST_ASSERT_TRUE(game.done());
    game.stop();
    TEST_ASSERT_TRUE(game.changePick(0, 0));
    machine.drain = nullptr;
}

static void defineBonus(GameBuilder& g) {
    g.players(2).balls(2);
    g.variable("mult", 2)
        .variable("score")
        .times("mult")
        .variable("bonus", 0, Scope::BALL)
        .variable("counted", 0, Scope::GAME);
    g.mode(ModeName{"base"})
        .priority(0)
        .on({EventType::SCREEN_TAPPED, 0}, {"score += 10", "bonus += 1"})
        .on({EventType::SCREEN_TAPPED, 1}, {"extra_ball"})
        .on(EventType::TOGGLE_SWITCHED, {"player.add"})
        .on(EventType::SCREEN_HELD, {"ball.end"});
    g.mode(ModeName{"ball"}).priority(5).startOn({EventType::SEA_LION_SHOT});
    g.mode(ModeName{"count"})
        .priority(50)
        .bonus()
        .timeout(3000)
        .on(GameEvent::ballEnded(), {"score += bonus * 100", "counted += 1"})
        .on(EventType::SCREEN_TAPPED, {"stop"}, true);
}

static void defineBadBonus(GameBuilder& g) {
    g.mode(ModeName{"first"}).priority(10).bonus().timeout(1000);
    g.mode(ModeName{"second"}).priority(20).bonus().runsPlay();
}

static void testBonus() {
    static GameInterpreter game("bonus", "bonus", defineBonus);
    begin(game);
    game.play();
    hand(game, EventType::TOGGLE_SWITCHED);
    hand(game, EventType::SCREEN_TAPPED, 0);
    hand(game, EventType::SCREEN_TAPPED, 0);
    TEST_ASSERT_EQUAL_INT64(2, game.value("bonus"));
    // The ball's end starts the bonus mode, which counts the ball's bonus on ball.ended, and the
    // turn waits for it.
    hand(game, EventType::SEA_LION_SHOT);
    TEST_ASSERT_TRUE(game.running({"ball"}));
    hand(game, EventType::SCREEN_HELD);
    TEST_ASSERT_FALSE(game.running({"ball"}));
    TEST_ASSERT_TRUE(game.running({"count"}));
    TEST_ASSERT_EQUAL_UINT8(0, game.currentPlayer());
    // The bonus counts what the ball collected without the multiplier, which doubled each tap.
    TEST_ASSERT_EQUAL_INT64(240, game.value("score"));
    TEST_ASSERT_EQUAL_INT64(1, game.value("counted"));
    // While it runs, a further ball's end changes nothing and no mode starts.
    hand(game, EventType::SCREEN_HELD);
    hand(game, EventType::SEA_LION_SHOT);
    TEST_ASSERT_FALSE(game.running({"ball"}));
    TEST_ASSERT_EQUAL_INT64(1, game.value("counted"));
    // Its end hands the turn on, and the next player's ball variables start at their start.
    later(game, 3000);
    TEST_ASSERT_FALSE(game.running({"count"}));
    TEST_ASSERT_EQUAL_UINT8(1, game.currentPlayer());
    TEST_ASSERT_EQUAL_INT64(0, game.value("bonus"));
    // An extra ball gives the same player the next ball, once, and a bonus mode that stops early
    // hands the turn on at once.
    hand(game, EventType::SCREEN_TAPPED, 1);
    hand(game, EventType::SCREEN_HELD);
    hand(game, EventType::SCREEN_TAPPED, 0);
    TEST_ASSERT_FALSE(game.running({"count"}));
    TEST_ASSERT_EQUAL_UINT8(1, game.currentPlayer());
    hand(game, EventType::SCREEN_TAPPED, 0);
    TEST_ASSERT_EQUAL_INT64(1, game.value("bonus"));
    hand(game, EventType::SCREEN_HELD);
    later(game, 3000);
    TEST_ASSERT_EQUAL_UINT8(0, game.currentPlayer());
    TEST_ASSERT_EQUAL_INT64(0, game.value("bonus"));
    TEST_ASSERT_EQUAL_INT64(120, game.score(1));
    // The first player's ball variables start again at the second ball as well.
    hand(game, EventType::SCREEN_TAPPED, 0);
    TEST_ASSERT_EQUAL_INT64(1, game.value("bonus"));
    TEST_ASSERT_EQUAL_INT64(260, game.score(0));
    // Play ends after the last ball's bonus.
    hand(game, EventType::SCREEN_HELD);
    TEST_ASSERT_FALSE(game.done());
    later(game, 3000);
    hand(game, EventType::SCREEN_HELD);
    TEST_ASSERT_FALSE(game.done());
    later(game, 3000);
    TEST_ASSERT_TRUE(game.done());
    TEST_ASSERT_EQUAL_INT64(5, game.value("counted"));
    game.stop();
    // A second bonus mode, and one that never ends, are mistakes.
    static GameInterpreter bad("bad-bonus", "bad-bonus", defineBadBonus);
    Mistakes report;
    TEST_ASSERT_FALSE(bad.check(machine, report));
    TEST_ASSERT_TRUE(report.holds("mode \"second\" is a second bonus mode"));
    TEST_ASSERT_TRUE(report.holds("bonus mode \"second\" starts at each ball's end"));
    TEST_ASSERT_TRUE(report.holds("bonus mode \"second\" needs a timeout or done_when"));
    TEST_ASSERT_EQUAL_size_t(3, report.seen.size());
}

static void defineSeed(GameBuilder& g) {
    g.variable("draw", 0, Scope::GAME);
    g.intro({"draw = random(1, 1000000)"});
}

static void defineRulesheet(GameBuilder& g) {
    constexpr ShotName LEFT_SHOT{"left"};
    constexpr ShotName RIGHT_SHOT{"right"};
    constexpr GroupName LANES{"lanes"};
    constexpr CounterName HITS{"hits"};
    constexpr ModeName QUEST{"quest"};
    constexpr AwardsName PRIZES{"prizes"};
    constexpr TimerName CLOCK{"clock"};
    constexpr HurryName JACKPOT_HURRY{"jackpot"};
    constexpr ModeName GLOW{"glow"};
    g.players(2);
    g.variable("armed", 0, Scope::GAME)
        .variable("hits_done", 0, Scope::GAME)
        .variable("group_hit", 0, Scope::GAME)
        .variable("group_collected", 0, Scope::GAME)
        .variable("ended", 0, Scope::GAME)
        .variable("outcome", -1, Scope::GAME)
        .variable("limit", 2, Scope::GAME)
        .variable("left_ms", 0, Scope::GAME)
        .variable("seen", 0, Scope::GAME)
        .variable("other", 0, Scope::GAME)
        .variable("mult", 15)
        .variable("score")
        .times("mult", 10)
        .variable("prize", 0, Scope::GAME)
        .variable("base_value", 1000, Scope::GAME)
        .variable("span", 1000, Scope::GAME)
        .variable("jackpot", 0, Scope::GAME)
        .variable("clock_done", 0, Scope::GAME)
        .variable("stage", 0, Scope::GAME);
    g.shot(LEFT_SHOT, {EventType::SCREEN_TAPPED, 0}, "left")
        .shot(RIGHT_SHOT, {EventType::SCREEN_TAPPED, 1}, "right");
    g.group(LANES, {LEFT_SHOT, RIGHT_SHOT});
    g.mode(ModeName{"base"})
        .priority(0)
        .counter(HITS, {GameEvent(EventType::RAMP_PASSED).when("armed == 1")}, 3)
        .awards(PRIZES, 2, AwardList::Order::LISTED, {}, {"armed == 0", nullptr})
        .hurry(JACKPOT_HURRY, "base_value", "base_value / 10", "span")
        .timerFrom(CLOCK, "span * 2")
        .lamp("kicker", LampColor::RED, "stage == 1")
        .lamp("kicker", LampColor::BLUE, "stage >= 1")
        .on({EventType::TOGGLE_SWITCHED, 0}, {"armed = 1"})
        .on({EventType::TOGGLE_SWITCHED, 1}, {"advance hits"})
        .on({EventType::TOGGLE_SWITCHED, 2}, {"reset hits"})
        .on(HITS.done(), {"hits_done += 1"})
        .on(LANES.hit(), {"group_hit = event.source + 1"})
        .on(LANES.collected(), {"group_collected += 1"})
        .on({EventType::SCREEN_HELD, 0}, {"start quest"})
        .on(QUEST.ended(), {"ended += 1", "outcome = event.value"})
        .on({EventType::SCREEN_HELD, 1}, {"start m_a"})
        .on({EventType::SCREEN_HELD, 2}, {"start m_b"})
        .on({EventType::SCREEN_HELD, 3}, {"stop m_a"})
        .on(EventType::SEA_LION_SHOT, {"timer.add missions 1000", "left_ms = timer.m_b.remaining"})
        .on({EventType::TOGGLE_SWITCHED, 4}, {"seen = ball * 100 + players * 10 + player",
                                              "of(score, 2) += 5", "other = of(score, 2)"})
        .on({EventType::TOGGLE_SWITCHED, 5}, {"score += 100"})
        .on({EventType::TOGGLE_SWITCHED, 6}, {"light left (2)", "lamp jackpot (1)"})
        .on({EventType::TOGGLE_SWITCHED, 7}, {"lamp jackpot (-1)", "unlight left"})
        .on({EventType::TOGGLE_SWITCHED, 8}, {"stage += 1"})
        .on({EventType::SCREEN_HELD, 4}, {"award prizes"})
        .on(PRIZES.given(), {"prize = event.value + 1"})
        .on({EventType::SCREEN_HELD, 5}, {"hurry.start jackpot (5000)"})
        .on({EventType::SCREEN_HELD, 6}, {"hurry.stop jackpot"})
        .on({EventType::SCREEN_HELD, 7}, {"timer.start clock"})
        .on(CLOCK.done(), {"clock_done += 1"})
        .on({EventType::SCREEN_HELD, 8}, {"light left red"});
    g.mode(QUEST).priority(10).on({EventType::TOGGLE_SWITCHED, 3}, {"complete"});
    g.mode(ModeName{"m_a"}).priority(10).group("missions").once();
    g.mode(ModeName{"m_b"}).priority(10).group("missions").timeoutFrom("limit * 1s");
    g.mode(GLOW)
        .priority(5)
        .startOn({{EventType::SCREEN_HELD, 9}})
        .stopOn({{EventType::SCREEN_HELD, 10}})
        .on(GLOW.started(), {"light right blue", "rove lanes"});
}

static void defineOwnEnd(GameBuilder& g) {
    constexpr ModeName QUEST{"quest"};
    g.mode(ModeName{"base"}).priority(0).on(QUEST.ended(), {"stop quest"});
    g.mode(QUEST).priority(10).timeout(1000).on(QUEST.completed(), {"stop"});
}

static void defineBrokenGroups(GameBuilder& g) {
    g.mode(ModeName{"base"}).priority(0);
    g.mode(ModeName{"m_a"})
        .priority(10)
        .group("missions")
        .on(GameEvent::named("mode.missions.ended"), {"stop"});
    g.mode(ModeName{"m_b"}).priority(10).group("solo");
    g.mode(ModeName{"solo"}).priority(10);
}

static void defineLayers(GameBuilder& g) {
    constexpr ShotName LEFT_SHOT{"left"};
    constexpr ShotName RIGHT_SHOT{"right"};
    constexpr GroupName LANES{"lanes"};
    constexpr AwardsName PRIZES{"prizes"};
    constexpr ShotName KICK_SHOT{"kick"};
    constexpr CounterName BELLS{"bells"};
    constexpr CounterName SHOTS{"shots"};
    g.variable("hits", 0, Scope::GAME)
        .variable("low_collected", 0, Scope::GAME)
        .variable("seen_lit", 0, Scope::GAME)
        .variable("after_unlight", 0, Scope::GAME)
        .variable("place_started", 0, Scope::GAME)
        .variable("place_ended", 0, Scope::GAME)
        .variable("ended_value", 0, Scope::GAME)
        .variable("any_running", -1, Scope::GAME)
        .variable("multi", 0, Scope::GAME)
        .variable("prize", 0, Scope::GAME)
        .variable("seen_price", 0, Scope::GAME)
        .variable("prices", 0, Scope::GAME, 3)
        .starts({"5", "10", "15"})
        .variable("shared", 0, Scope::GAME)
        .variable("done_seen", 0, Scope::GAME)
        .variable("kicks", 0, Scope::GAME)
        .variable("kick_lit", 0, Scope::GAME)
        .variable("shots_seen", 0, Scope::GAME);
    g.shot(LEFT_SHOT, {EventType::SCREEN_TAPPED, 0}, "left")
        .shot(RIGHT_SHOT, {EventType::SCREEN_TAPPED, 1}, "right")
        .shot(KICK_SHOT, {EventType::SCREEN_TAPPED, 2}, "kicker");
    g.group(LANES, {LEFT_SHOT, RIGHT_SHOT});
    g.mode(ModeName{"base"})
        .priority(0)
        .awards(PRIZES, 3, AwardList::Order::LISTED)
        .on({EventType::TOGGLE_SWITCHED, 0}, {"light lanes red"})
        .on(LANES.collected(), {"low_collected += 1"})
        .on({EventType::SCREEN_HELD, 0}, {"start missions 1"})
        .on(GameEvent::named("mode.missions.started"), {"place_started = event.source + 1"})
        .on(GameEvent::named("mode.missions.ended"),
            {"place_ended = event.source + 1", "ended_value = event.value + 1"})
        .on({EventType::SCREEN_HELD, 1}, {"any_running = running(missions)"})
        .on(GameEvent::named("ramp_passed | bumper_hit{multi < 5}"), {"multi += 1"})
        .on({EventType::SCREEN_HELD, 2}, {"award.skip prizes", "award prizes"})
        .on(PRIZES.given(), {"prize = event.value + 1"})
        .on({EventType::SCREEN_HELD, 3}, {"seen_price = prices[1] + prices[2]"})
        .counter(BELLS, {GameEvent(EventType::BELL_HIT)}, 1)
        .on(GameEvent::named("(orbit_passed | inlane_passed){shared < 1}"), {"shared += 1"})
        .on({EventType::SCREEN_HELD, 4},
            {"prices = 0", "reset prices", "done_seen = counter.bells.finished"})
        .on({EventType::SCREEN_HELD, 5}, {"light kick green blink stay 250ms"})
        .on(KICK_SHOT.collected(), {"kicks += 1", "kick_lit = shot.kick.lit"})
        .counter(SHOTS, {GameEvent::named("(sea_lion_shot | ramp_passed{kicks < 9}){kicks < 3}")},
                 9)
        .on({EventType::SCREEN_HELD, 6}, {"shots_seen = counter.shots.count"});
    g.mode(ModeName{"m_a"}).priority(10).group("missions");
    g.mode(ModeName{"m_b"})
        .priority(10)
        .group("missions")
        .on(ModeName{"m_b"}.started(), {"light lanes blue (1)"})
        .on({EventType::TOGGLE_SWITCHED, 1}, {"complete"})
        .on({EventType::TOGGLE_SWITCHED, 2}, {"seen_lit = group.lanes.lit * 10 + shot.left.lit"})
        .on({EventType::TOGGLE_SWITCHED, 3},
            {"light lanes green", "unlight lanes (0)",
             "after_unlight = group.lanes.lit * 10 + shot.right.lit"})
        .on(LANES.collected(), {"hits += 1"})
        .on(LANES.cleared(), {"hits += 10"});
}

static void testLayers() {
    // A member that takes the end of its group and a mode that takes a group's name are mistakes.
    {
        static GameInterpreter broken("broken-groups", "broken", defineBrokenGroups);
        Mistakes report;
        TEST_ASSERT_FALSE(broken.check(machine, report));
        TEST_ASSERT_TRUE(report.holds("comes after its end and reaches no handler"));
        TEST_ASSERT_TRUE(report.holds("mode \"solo\" takes the name of a group"));
    }
    static GameInterpreter game("layers", "layers", defineLayers);
    begin(game);
    game.play();
    // A group's start carries the member's place, and running() sees the member.
    hand(game, EventType::TOGGLE_SWITCHED, 0);
    hand(game, EventType::SCREEN_HELD, 0);
    TEST_ASSERT_EQUAL_INT64(2, game.value("place_started"));
    hand(game, EventType::SCREEN_HELD, 1);
    TEST_ASSERT_EQUAL_INT64(1, game.value("any_running"));
    // The mode counts the lights it lit, the one at the place it named.
    hand(game, EventType::TOGGLE_SWITCHED, 2);
    TEST_ASSERT_EQUAL_INT64(10, game.value("seen_lit"));
    // A hit collects the top light for its mode alone, which clears the group for that mode.
    hand(game, EventType::SCREEN_TAPPED, 1);
    TEST_ASSERT_EQUAL_INT64(11, game.value("hits"));
    TEST_ASSERT_EQUAL_INT64(0, game.value("low_collected"));
    hand(game, EventType::SCREEN_TAPPED, 0);
    TEST_ASSERT_EQUAL_INT64(1, game.value("low_collected"));
    TEST_ASSERT_EQUAL_INT64(11, game.value("hits"));
    // An unlight at a place puts out that shot alone.
    hand(game, EventType::TOGGLE_SWITCHED, 3);
    TEST_ASSERT_EQUAL_INT64(11, game.value("after_unlight"));
    // The group's end carries the member's place and the outcome.
    hand(game, EventType::TOGGLE_SWITCHED, 1);
    TEST_ASSERT_EQUAL_INT64(2, game.value("place_ended"));
    TEST_ASSERT_EQUAL_INT64(2, game.value("ended_value"));
    hand(game, EventType::SCREEN_HELD, 1);
    TEST_ASSERT_EQUAL_INT64(0, game.value("any_running"));
    // A handler takes each of its events, each with its condition.
    hand(game, EventType::RAMP_PASSED, 1);
    hand(game, EventType::BUMPER_HIT, 1);
    TEST_ASSERT_EQUAL_INT64(2, game.value("multi"));
    // A skip passes over the first award.
    hand(game, EventType::SCREEN_HELD, 2);
    TEST_ASSERT_EQUAL_INT64(2, game.value("prize"));
    // Each entry of a list starts at its value.
    hand(game, EventType::SCREEN_HELD, 3);
    TEST_ASSERT_EQUAL_INT64(25, game.value("seen_price"));
    // Events in parentheses share their condition.
    hand(game, EventType::ORBIT_PASSED, 1);
    hand(game, EventType::INLANE_PASSED, 1);
    TEST_ASSERT_EQUAL_INT64(1, game.value("shared"));
    // A reset returns a list to its start values, and a counter at its target reads finished.
    hand(game, EventType::BELL_HIT, 1);
    hand(game, EventType::SCREEN_HELD, 4);
    hand(game, EventType::SCREEN_HELD, 3);
    TEST_ASSERT_EQUAL_INT64(25, game.value("seen_price"));
    TEST_ASSERT_EQUAL_INT64(1, game.value("done_seen"));
    // A light that stays is collected at every hit. It blinks over its period.
    hand(game, EventType::SCREEN_HELD, 5);
    TEST_ASSERT_FALSE(dark(shown(game, LED_KICKER[0])));
    later(game, 125);
    TEST_ASSERT_TRUE(dark(shown(game, LED_KICKER[0])));
    hand(game, EventType::SCREEN_TAPPED, 2);
    hand(game, EventType::SCREEN_TAPPED, 2);
    TEST_ASSERT_EQUAL_INT64(2, game.value("kicks"));
    TEST_ASSERT_EQUAL_INT64(1, game.value("kick_lit"));
    // A counter's events in parentheses share their condition. The ramp counted once before.
    hand(game, EventType::SEA_LION_SHOT);
    hand(game, EventType::RAMP_PASSED, 1);
    hand(game, EventType::SCREEN_TAPPED, 2);
    hand(game, EventType::SEA_LION_SHOT);
    hand(game, EventType::SCREEN_HELD, 6);
    TEST_ASSERT_EQUAL_INT64(3, game.value("shots_seen"));
}

static void testRulesheet() {
    // A handler of a mode that takes the end of that mode never runs. The check says so.
    {
        static GameInterpreter ownEnd("own-end", "own-end", defineOwnEnd);
        Mistakes report;
        TEST_ASSERT_FALSE(ownEnd.check(machine, report));
        TEST_ASSERT_EQUAL_size_t(1, report.seen.size());
        TEST_ASSERT_TRUE(report.holds(
            "mode \"quest\": \"mode.quest.completed\" comes after its end and reaches no handler"));
    }
    static GameInterpreter game("rulesheet", "rulesheet", defineRulesheet);
    begin(game);
    game.play();
    game.addPlayer();
    // A counter's event counts only while its condition holds. advance counts, reset starts over.
    hand(game, EventType::RAMP_PASSED);
    hand(game, EventType::TOGGLE_SWITCHED, 0);
    hand(game, EventType::RAMP_PASSED);
    hand(game, EventType::TOGGLE_SWITCHED, 2);
    hand(game, EventType::RAMP_PASSED);
    hand(game, EventType::TOGGLE_SWITCHED, 1);
    TEST_ASSERT_EQUAL_INT64(0, game.value("hits_done"));
    hand(game, EventType::TOGGLE_SWITCHED, 1);
    TEST_ASSERT_EQUAL_INT64(1, game.value("hits_done"));
    // A group raises a member's hit and collection with the member's place.
    hand(game, EventType::SCREEN_TAPPED, 1);
    TEST_ASSERT_EQUAL_INT64(2, game.value("group_hit"));
    TEST_ASSERT_EQUAL_INT64(0, game.value("group_collected"));
    // A color from a value lights a shot and a lamp, and a value below 0 darkens the lamp.
    hand(game, EventType::TOGGLE_SWITCHED, 6);
    CRGB c = shown(game, LEFT);
    TEST_ASSERT_TRUE(c.g > 0 && c.r == 0 && c.b == 0);
    c = lighting.chain(0)[JACKPOT];
    TEST_ASSERT_TRUE(c.r > 0 && c.g == 0 && c.b == 0);
    hand(game, EventType::SCREEN_TAPPED, 0);
    TEST_ASSERT_EQUAL_INT64(1, game.value("group_collected"));
    hand(game, EventType::TOGGLE_SWITCHED, 7);
    TEST_ASSERT_TRUE(dark(shown(game, JACKPOT)));
    // complete ends a mode as completed, and ended follows with 1.
    hand(game, EventType::SCREEN_HELD, 0);
    hand(game, EventType::TOGGLE_SWITCHED, 3);
    TEST_ASSERT_FALSE(game.running({"quest"}));
    TEST_ASSERT_EQUAL_INT64(1, game.value("ended"));
    TEST_ASSERT_EQUAL_INT64(1, game.value("outcome"));
    // One mode of a group runs at a time, and a mode that runs once starts no more.
    hand(game, EventType::SCREEN_HELD, 1);
    hand(game, EventType::SCREEN_HELD, 2);
    TEST_ASSERT_TRUE(game.running({"m_a"}));
    TEST_ASSERT_FALSE(game.running({"m_b"}));
    hand(game, EventType::SCREEN_HELD, 3);
    hand(game, EventType::SCREEN_HELD, 1);
    TEST_ASSERT_FALSE(game.running({"m_a"}));
    // A time limit comes from its expression, and a timer command on the group reaches it.
    hand(game, EventType::SCREEN_HELD, 2);
    TEST_ASSERT_TRUE(game.running({"m_b"}));
    hand(game, EventType::SEA_LION_SHOT);
    TEST_ASSERT_EQUAL_INT64(3000, game.value("left_ms"));
    later(game, 2999);
    TEST_ASSERT_TRUE(game.running({"m_b"}));
    later(game, 1);
    TEST_ASSERT_FALSE(game.running({"m_b"}));
    // ball, players and player read the game, and of() reaches another player's variable.
    hand(game, EventType::TOGGLE_SWITCHED, 4);
    TEST_ASSERT_EQUAL_INT64(121, game.value("seen"));
    TEST_ASSERT_EQUAL_INT64(5, game.value("other"));
    TEST_ASSERT_EQUAL_INT64(0, game.score(0));
    TEST_ASSERT_EQUAL_INT64(5, game.score(1));
    // A multiplier per 10 multiplies by 1.5 at 15.
    hand(game, EventType::TOGGLE_SWITCHED, 5);
    TEST_ASSERT_EQUAL_INT64(150, game.score(0));
    // An award whose condition fails is passed over.
    hand(game, EventType::SCREEN_HELD, 4);
    TEST_ASSERT_EQUAL_INT64(2, game.value("prize"));
    // A hurry-up starts from its expressions, from a value hurry.start gives, and holds on stop.
    TEST_ASSERT_TRUE(game.value("jackpot") <= 1000);
    later(game, 1000);
    TEST_ASSERT_EQUAL_INT64(100, game.value("jackpot"));
    hand(game, EventType::SCREEN_HELD, 5);
    TEST_ASSERT_EQUAL_INT64(5000, game.value("jackpot"));
    later(game, 500);
    hand(game, EventType::SCREEN_HELD, 6);
    const int64_t held = game.value("jackpot");
    TEST_ASSERT_TRUE(held < 5000 && held > 100);
    later(game, 1000);
    TEST_ASSERT_EQUAL_INT64(held, game.value("jackpot"));
    // A timer runs the time its expression gives at its start.
    hand(game, EventType::SCREEN_HELD, 7);
    later(game, 1999);
    TEST_ASSERT_EQUAL_INT64(0, game.value("clock_done"));
    later(game, 1);
    TEST_ASSERT_EQUAL_INT64(1, game.value("clock_done"));
    // The first entry of a lamp whose condition holds lights it.
    TEST_ASSERT_TRUE(dark(shown(game, 3)));
    hand(game, EventType::TOGGLE_SWITCHED, 8);
    c = shown(game, 3);
    TEST_ASSERT_TRUE(c.r > 0 && c.b == 0);
    hand(game, EventType::TOGGLE_SWITCHED, 8);
    c = shown(game, 3);
    TEST_ASSERT_TRUE(c.b > 0 && c.r == 0);
    // Roving moves what the mode lit and leaves the light of the mode below.
    hand(game, EventType::SCREEN_HELD, 8);
    hand(game, EventType::SCREEN_HELD, 9);
    c = shown(game, LEFT);
    TEST_ASSERT_TRUE(c.b > 0 && c.r == 0);
    TEST_ASSERT_TRUE(dark(lighting.chain(0)[RIGHT]));
    hand(game, EventType::SCREEN_HELD, 10);
    c = shown(game, LEFT);
    TEST_ASSERT_TRUE(c.r > 0 && c.b == 0);
    game.stop();
}

static void testSeed() {
    static GameInterpreter game("seed", "seed", defineSeed);
    int64_t draws[2] = {};
    for (int64_t& draw : draws) {
        game.seed(42);
        begin(game);
        draw = game.value("draw");
        game.stop();
        later(game, 7);
    }
    TEST_ASSERT_EQUAL_INT64(draws[0], draws[1]);
    begin(game);
    TEST_ASSERT_TRUE(game.value("draw") != draws[0]);
    game.stop();
}

// Keeps every ball and mode a game hands its journal as a line, such as "ball 0 1".
struct Journal : GameJournal {
    std::vector<std::string> lines;

    void ballStarted(uint8_t player, uint8_t ball) override {
        lines.push_back("ball " + std::to_string(player) + " " + std::to_string(ball));
    }

    void modeChanged(const char* mode, ModeOutcome outcome) override {
        static const char* const OUTCOMES[] = {"started", "completed", "failed"};
        lines.push_back(std::string(mode) + " " + OUTCOMES[size_t(outcome)]);
    }
};

static void defineJournal(GameBuilder& g) {
    constexpr ModeName LANES{"lanes"};
    g.players(2).balls(2);
    g.variable("lanes", 0, Scope::BALL);
    g.mode(ModeName{"base"})
        .priority(0)
        .on(LANES.completed(), {"lanes = 0"})
        .on(EventType::TOGGLE_SWITCHED, {"player.add"})
        .on({EventType::SCREEN_TAPPED, 1}, {"extra_ball"})
        .on(EventType::SCREEN_HELD, {"ball.end"});
    g.mode(LANES)
        .startOn({{EventType::SCREEN_TAPPED, 0}})
        .doneWhen("lanes >= 1")
        .on(EventType::SEA_LION_SHOT, {"lanes += 1"});
    g.mode(ModeName{"keeps"}).runsPlay().startOn({{EventType::SCREEN_TAPPED, 2}});
}

static void testJournal() {
    static GameInterpreter game("journal", "journal", defineJournal);
    Journal journal;
    machine.journal = &journal;
    begin(game);
    TEST_ASSERT_TRUE(journal.lines.empty());
    game.play();
    hand(game, EventType::TOGGLE_SWITCHED);
    // A mode completed, then one failed by the ball's end beside one that runs through Play.
    hand(game, EventType::SCREEN_TAPPED, 0);
    hand(game, EventType::SEA_LION_SHOT);
    hand(game, EventType::SCREEN_TAPPED, 0);
    hand(game, EventType::SCREEN_TAPPED, 2);
    hand(game, EventType::SCREEN_HELD);
    // The second player's extra ball repeats the ball.
    hand(game, EventType::SCREEN_TAPPED, 1);
    hand(game, EventType::SCREEN_HELD);
    hand(game, EventType::SCREEN_HELD);
    hand(game, EventType::SCREEN_HELD);
    // The last ball's end starts no ball.
    hand(game, EventType::SCREEN_HELD);
    TEST_ASSERT_TRUE(game.done());
    game.stop();
    machine.journal = nullptr;
    const std::vector<std::string> wanted = {"ball 0 1",      "lanes started", "lanes completed",
                                             "lanes started", "keeps started", "lanes failed",
                                             "ball 1 1",      "ball 1 1",      "ball 0 2",
                                             "ball 1 2",      "keeps failed"};
    TEST_ASSERT_EQUAL_size_t(wanted.size(), journal.lines.size());
    for (size_t i = 0; i < wanted.size(); ++i) {
        TEST_ASSERT_EQUAL_STRING(wanted[i].c_str(), journal.lines[i].c_str());
    }
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(testEventNames);
    RUN_TEST(testTypedNames);
    RUN_TEST(testCheck);
    RUN_TEST(testPhases);
    RUN_TEST(testHandlers);
    RUN_TEST(testModes);
    RUN_TEST(testActions);
    RUN_TEST(testObjects);
    RUN_TEST(testScopes);
    RUN_TEST(testLampEffects);
    RUN_TEST(testConditions);
    RUN_TEST(testCombo);
    RUN_TEST(testChoice);
    RUN_TEST(testFlippers);
    RUN_TEST(testSlide);
    RUN_TEST(testSlideSteps);
    RUN_TEST(testSlideVideo);
    RUN_TEST(testStrip);
    RUN_TEST(testMachineFile);
    RUN_TEST(testPlayers);
    RUN_TEST(testBonus);
    RUN_TEST(testSettings);
    RUN_TEST(testOptions);
    RUN_TEST(testScoreKeys);
    RUN_TEST(testBalls);
    RUN_TEST(testBallStuck);
    RUN_TEST(testBallsNeeded);
    RUN_TEST(testGoal);
    RUN_TEST(testRulesheet);
    RUN_TEST(testLayers);
    RUN_TEST(testSeed);
    RUN_TEST(testJournal);
    VideoPlayerAccess::reset(player);
    ScreenAccess::reset(screen);
    SoundsAccess::reset(sounds);
    service.serveAll();
    screen.render();
    return UNITY_END();
}
