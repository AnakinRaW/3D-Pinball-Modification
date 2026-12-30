#include "game-interpreter.h"
#include <Arduino.h>
#include "components/file-system.h"
#include "components/lamps.h"
#include "components/screen.h"
#include "components/slide-files.h"
#include "components/sounds.h"
#include "components/video-player.h"
#include "core/clock.h"
#include "game/game-journal.h"
#include "game/game-lights.h"
#include "game/machine.h"
#include "game/game-drain.h"
#include "game/game-scoop.h"
#include "game/rules/loader/game-directory.h"
#include "game/rules/loader/settings-file.h"
#include "logging/debug-log.h"
#include "logging/logger.h"
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

namespace {

/// The name each kind of object takes in an event's or a state's name, in the order of RuleKind.
constexpr const char* KIND_NAMES[RULE_KINDS] = {"timer", "counter", "accrual", "sequence",
                                                "shot",  "group",   "awards",  "hurry",
                                                "combo", "choice"};

/// The events each kind of object raises, in the order of its Events.
constexpr uint8_t EVENTS_MAX = 4;
constexpr const char* KIND_EVENTS[RULE_KINDS][EVENTS_MAX] = {
    {"done", "tick"},
    {"counted", "done"},
    {"advanced", "done"},
    {"advanced", "done", "broken"},
    {"hit", "collected"},
    {"complete", "cleared", "hit", "collected"},
    {"given"},
    {"done"},
    {"advanced", "broken"},
    {"picked"},
};

/// The events a mode raises. Its time limit is a timer named after the mode, whose events follow:
/// its end, then the tick it never raises. ended follows completed or failed at every end.
constexpr uint8_t MODE_COMPLETED = 0;
constexpr uint8_t MODE_FAILED = 1;
constexpr uint8_t MODE_TIMED_OUT = 2;
constexpr uint8_t MODE_STARTED = 4;
constexpr uint8_t MODE_ENDED = 5;
// The events of a group of modes stand at its first member by index, after the member's.
constexpr uint8_t GROUP_STARTED = 6;
constexpr uint8_t GROUP_COMPLETED = 7;
constexpr uint8_t GROUP_FAILED = 8;
constexpr uint8_t GROUP_ENDED = 9;
constexpr uint8_t MODE_EVENTS = 10;

/// The fields of the event in hand, as event.<field> names them.
constexpr const char* FIELD_NAMES[] = {"source", "value", "x", "y"};
constexpr uint32_t TOUCH_X_MASK = 0xFFFF;   // a TouchPoint packs x into the lower 16 bits
constexpr uint8_t TOUCH_Y_SHIFT = 16;       // and y into the upper 16

/// The paint of each color a shot, a lamp and a mode's lamp take, in the order of LampColor. A
/// shot's color 0 is the lamp's default.
const Paint PAINTS[] = {Color::WHITE, Color::RED,   Color::GREEN,
                        Color::BLUE,  Color::AMBER, Paint(RainbowColors_p, By::POSITION)};
constexpr int32_t COLOR_COUNT = sizeof LAMP_COLOR_NAMES / sizeof LAMP_COLOR_NAMES[0];
static_assert(sizeof PAINTS / sizeof PAINTS[0] == COLOR_COUNT, "every lamp color has a paint");
/// The paint of a mode lamp's color, which lights dark for off.
Paint paintOf(LampColor color) {
    return color == LampColor::OFF ? Paint(Color::BLACK) : PAINTS[uint8_t(color)];
}

/// The time of one blink or one pulse of a mode's lamp that names none.
constexpr uint32_t LAMP_PERIOD_MS = 1000;   // a decision: a blink a second

/// The color word that darkens a lamp, which a lamp action takes.
constexpr const char* OFF = "off";
constexpr size_t SETTING_DIGITS = 12;   // an int32_t's digits with its sign and its end
constexpr char LIST_KEY_SPACE = ' ';    // between the parts of a list's key
constexpr char LIST_KEY_CHOICE = '.';   // between an option and its choice in a list's key
constexpr char LIST_KEY_VALUE = '=';    // between a setting and its value in a list's key
constexpr int32_t OFF_COLOR = -1;

/// The commands of the action lines, as their first word names them.
enum Command : uint8_t {
    START,
    STOP,
    COMPLETE,
    SOUND,
    MUSIC,
    LAMP,
    LIGHT,
    UNLIGHT,
    LIGHT_RANDOM,
    ROVE,
    TIMER_START,
    TIMER_STOP,
    TIMER_PAUSE,
    TIMER_RESUME,
    TIMER_RESTART,
    TIMER_ADD,
    AWARD,
    AWARD_SKIP,
    ADVANCE,
    RESET,
    HURRY_START,
    HURRY_STOP,
    PLAYER_ADD,
    BALL_END,
    EXTRA_BALL,
    BALL_ADD,
    SCOOP_EJECT,
    RAISE,
};

struct CommandName {
    const char* name;
    Command id;
    const char* arguments;   // as CommandSpec reads them
};

constexpr CommandName COMMANDS[] = {
    {"start", START, "wV"},
    {"stop", STOP, "W"},
    {"complete", COMPLETE, "W"},
    {"sound", SOUND, "w"},
    {"music", MUSIC, "wV"},
    {"lamp", LAMP, "wc"},
    {"light", LIGHT, "wCCCCC"},
    {"unlight", UNLIGHT, "wV"},
    {"light_random", LIGHT_RANDOM, "wCCCC"},
    {"rove", ROVE, "wV"},
    {"timer.start", TIMER_START, "w"},
    {"timer.stop", TIMER_STOP, "w"},
    {"timer.pause", TIMER_PAUSE, "w"},
    {"timer.resume", TIMER_RESUME, "w"},
    {"timer.restart", TIMER_RESTART, "w"},
    {"timer.add", TIMER_ADD, "wv"},
    {"award", AWARD, "w"},
    {"award.skip", AWARD_SKIP, "w"},
    {"advance", ADVANCE, "wV"},
    {"reset", RESET, "w"},
    {"hurry.start", HURRY_START, "wV"},
    {"hurry.stop", HURRY_STOP, "w"},
    {"player.add", PLAYER_ADD, ""},
    {"ball.end", BALL_END, ""},
    {"extra_ball", EXTRA_BALL, ""},
    {"ball.add", BALL_ADD, ""},
    {"scoop.eject", SCOOP_EJECT, ""},
    {"raise", RAISE, "wV"},
};

/// The word that opens a line raising an event of the game, with the space after it.
constexpr char RAISE_LINE[] = "raise ";

/// The line that releases a further ball.
constexpr char ADD_LINE[] = "ball.add";

/// A start's or a timer command's word that names a group of modes is the place of a member plus
/// this offset, which lies past every mode's place and every object's.
constexpr int32_t GROUP_WORD = 0x100;

/// A reset's word that names a variable is the variable's id plus this offset, which lies past
/// every group's word.
constexpr int32_t VARIABLE_WORD = 0x200;

/// A light's word for its style is the bit of Shot::Style plus this offset, which lies far below
/// any place a value gives, so a place and a style never meet.
constexpr int32_t STYLE_WORD = -0x40000000;
/// The words of a light's style, each with its bit of Shot::Style.
constexpr struct {
    const char* name;
    uint8_t bit;
} STYLE_NAMES[] = {{"blink", Shot::BLINK}, {"pulse", Shot::PULSE}, {"stay", Shot::STAY}};
/// A light's word for its period is the period in milliseconds plus this offset, which lies far
/// below any place a value gives and above every style's word.
constexpr int32_t PERIOD_WORD = -0x20000000;
constexpr uint32_t MS_PER_S = 1000;
constexpr int32_t DECIMAL_BASE = 10;

/// What a lamp's name names, as findLamp() gives it: a lamp, a group of the lamps, or a strip from
/// STRIP_TARGET on, in the order of STRIP_NAMES.
constexpr uint8_t LAMP_TARGET = 0;
constexpr uint8_t GROUP_TARGET = 1;
constexpr uint8_t STRIP_TARGET = 2;
constexpr const char* STRIP_NAMES[] = {"perimeter_left", "perimeter_right", "ceiling", "perimeter",
                                       "ambient"};
constexpr uint8_t STRIP_COUNT = sizeof STRIP_NAMES / sizeof STRIP_NAMES[0];

/// A lamp word carries its target above the word.
constexpr uint32_t TARGET_SHIFT = 8;
constexpr uint32_t WORD_MASK = 0xFF;

/// The longest name of a lamp, a slide's path or a file an action line names, with its end.
constexpr size_t NAME_BYTES = 64;
/// The longest text of a mistake.
constexpr size_t PROBLEM_BYTES = 128;
constexpr uint32_t US_PER_MS = 1000;

/// Gets the first dot of a text of @p length characters, nullptr for none.
const char* firstDotOf(const char* text, size_t length) {
    for (size_t i = 0; i < length; ++i) {
        if (text[i] == '.') {
            return text + i;
        }
    }
    return nullptr;
}

/// Gets whether a text of @p length characters is @p word.
bool same(const char* text, size_t length, const char* word) {
    return word != nullptr && strlen(word) == length && strncmp(text, word, length) == 0;
}

/// Appends a part to the key of a list of high scores, behind a space where the key holds one.
///
/// @return  False where the key takes more than @p room.
bool appendKeyPart(char* out, size_t room, size_t& at, const char* name, char joint,
                   const char* value) {
    const int w = snprintf(out + at, room - at, "%s%s%c%s", at == 0 ? "" : " ", name, joint, value);
    if (w < 0 || size_t(w) >= room - at) {
        return false;
    }
    at += size_t(w);
    return true;
}

/// Gets the events an object of a kind raises.
uint8_t eventsOf(RuleKind kind) {
    uint8_t n = 0;
    while (n < EVENTS_MAX && KIND_EVENTS[uint8_t(kind)][n] != nullptr) {
        ++n;
    }
    return n;
}

/// Gets a color's number by its name, -1 for "off" where @p off allows it.
bool colorOf(const char* text, size_t length, bool off, int32_t& out) {
    for (int32_t i = 0; i < COLOR_COUNT; ++i) {
        if (same(text, length, LAMP_COLOR_NAMES[i])) {
            out = i;
            return true;
        }
    }
    if (off && same(text, length, OFF)) {
        out = OFF_COLOR;
        return true;
    }
    return false;
}

/// Gets whether a command's argument is a word of a light's style.
bool isStyle(int64_t argument) {
    return argument >= STYLE_WORD && argument <= STYLE_WORD + Shot::STAY;
}

/// Gets whether a command's argument is a light's word for its period.
bool isPeriod(int64_t argument) {
    return argument >= PERIOD_WORD && argument <= PERIOD_WORD + UINT16_MAX;
}

/// Gets the style the words of a light give, from the argument at @p from on.
uint8_t styleOf(const int64_t* arguments, uint8_t count, uint8_t from) {
    uint8_t style = Shot::STEADY;
    for (uint8_t i = from; i < count; ++i) {
        if (isStyle(arguments[i])) {
            style = uint8_t(style | uint8_t(arguments[i] - STYLE_WORD));
        }
    }
    return style;
}

/// Gets the period a light's word gives, from the argument at @p from on, or 0 where none does.
uint16_t periodOf(const int64_t* arguments, uint8_t count, uint8_t from) {
    for (uint8_t i = from; i < count; ++i) {
        if (isPeriod(arguments[i])) {
            return uint16_t(arguments[i] - PERIOD_WORD);
        }
    }
    return 0;
}

/// Reads a light's period such as 250ms or 2s, from 1 ms up to UINT16_MAX ms.
bool readPeriod(const char* text, size_t length, uint32_t& ms) {
    uint32_t unit = 1;
    if (length > 2 && text[length - 2] == 'm' && text[length - 1] == 's') {
        length -= 2;
    } else if (length > 1 && text[length - 1] == 's') {
        unit = MS_PER_S;
        length -= 1;
    } else {
        return false;
    }
    uint32_t number = 0;
    for (size_t i = 0; i < length; ++i) {
        if (text[i] < '0' || text[i] > '9' || number > UINT16_MAX) {
            return false;
        }
        number = number * DECIMAL_BASE + uint32_t(text[i] - '0');
    }
    ms = number * unit;
    return ms > 0 && ms <= UINT16_MAX;
}

/// Gets a strip of the lamps by its place in STRIP_NAMES.
Strip& stripOf(LampGroups& groups, uint8_t strip) {
    switch (strip) {
    case 0:
        return groups.perimeterLeft;
    case 1:
        return groups.perimeterRight;
    case 2:
        return groups.ceiling;
    case 3:
        return groups.perimeter;
    default:
        return groups.ambient;
    }
}

/// Takes the mistakes of a check without keeping them.
struct Quiet : FileReport {
    void found(const FileProblem& problem) override { (void)problem; }
};

}   // namespace

// --- InterpretedMode
// ---------------------------------------------------------------------------------

void InterpretedMode::start(Machine& machine) {
    (void)machine;
    game->modeStarted(*this);
}

void InterpretedMode::stop() {
    game->modeStopped(*this);
}

bool InterpretedMode::event(const PinballEvent& e) {
    return game->handleIn(game->modes[index], ruleEvent(e));
}

// --- The game's lifecycle -------------------------------------------------------------------

GameInterpreter::GameInterpreter(const char* id, const char* title, Define define)
    : gameId(id), gameTitle(title) {
    // The definition stands from the start, so the game names its slides' values before its check.
    GameBuilder builder(definition, id);
    define(builder);
    defined();
}

GameInterpreter::GameInterpreter(const char* id, const char* title, GameSource& source)
    : gameId(id), gameTitle(title) {
    definition.clear();
    source.fill(definition);
    defined();
}

void GameInterpreter::defined() {
    for (uint8_t i = 0; i <= GameDefinition::MODES; ++i) {
        modes[i].mode.game = this;
        modes[i].mode.index = i;
    }
    for (uint8_t i = 0; i < definition.variableCount; ++i) {
        valueNames[valueCount++] = definition.variables[i].name;
    }
    // A slide shows the players with the strip's values.
    for (const char* name : PlayersStrip::VALUES) {
        valueNames[valueCount++] = name;
    }
    if (hasGoal()) {
        valueNames[valueCount++] = CLOCK_VALUE;
    }
}

bool GameInterpreter::check(Machine& on) {
    const bool before = checked;
    Quiet quiet;
    const bool ok = check(on, quiet);
    if (!before && !ok) {
        logWarning("game", "%s: %u mistakes, the first %s:%u:%u: %s", id(), unsigned(mistakes),
                   first.file, unsigned(first.line), unsigned(first.column), first.text);
    }
    return ok;
}

bool GameInterpreter::check(Machine& on, FileReport& report) {
    if (!checked) {
        checked = true;
        machine = &on;
        sound = build(on, report);
        followPicks();
    }
    return sound;
}

const FileProblem* GameInterpreter::mistake() const {
    return checked && !sound ? &first : nullptr;
}

void GameInterpreter::start(Machine& on) {
    machine = &on;
    phase = Phase::INTRO;
    if (!check(on)) {
        phaseDone = true;
        return;
    }
    scheduler.clear();
    // The rules' time starts now, so a timer the intro starts runs its full time.
    flush();
    for (Later& l : later) {
        l.used = false;
    }
    applyPicks();
    store.startGame(seeded ? nextSeed : nowUs());
    seeded = false;
    store.setPlayer(0);
    playerCount = 1;
    ball = 1;
    betweenBalls = false;
    for (bool& held : flipperHeld) {
        held = false;
    }
    for (uint8_t& e : extraBalls) {
        e = 0;
    }
    for (uint8_t p = 0; p < VariableStore::PLAYERS; ++p) {
        clockUs[p] = 0;
        goalReached[p] = false;
        finished[p] = false;
    }
    clockRuns = false;
    leaving = false;
    for (uint8_t i = 0; i < objectCount; ++i) {
        objects[i].rule->resetAll();
        objects[i].paintedCount = 0;
    }
    for (uint8_t i = 0; i < modeCount; ++i) {
        for (uint8_t p = 0; p < VariableStore::PLAYERS; ++p) {
            modes[i].played[p] = 0;
            modes[i].completed[p] = 0;
        }
        modes[i].mode.outcome = InterpretedMode::Outcome::NONE;
    }
    playOver = false;
    phaseDone = false;
    inPlay = 0;
    draining = 0;
    wanted = 0;
    underway = 0;
    launchDue = false;
    ejectDue = false;
    multiball = false;
    strip.follow(*this);
    stack.start(modes[baseMode].mode, on);
    // The intro's lines run once the machine's variables are read, so they see the values. A
    // request of the game before that still runs keeps the variables as they are.
    if (machineVariables && file.status() != FileStatus::PENDING) {
        on.files.open(MACHINE_FILE).read(0, machineText, sizeof machineText, file);
        reading = true;
    } else {
        runIntro();
    }
    advance(nowUs());
    buildDueSlides();
}

void GameInterpreter::runIntro() {
    runLines(introFirst, introCount, baseMode);
    flush();
}

void GameInterpreter::seed(uint32_t value) {
    nextSeed = value;
    seeded = true;
}

void GameInterpreter::play() {
    phase = Phase::PLAY;
    phaseDone = !sound;
    if (!sound) {
        return;
    }
    journalBall();
    scheduler.raise(FIRST_RAISED);
    flush();
    // A player may join from now on.
    followPlayers();
    // The game plays with the balls in the store, and the first of them comes at once. A ball that
    // drained during the intro counts as new once the store holds it.
    if (machine->drain != nullptr) {
        const uint8_t stored = machine->drain->stored();
        gameBalls = stored < MACHINE_BALLS ? stored : MACHINE_BALLS;
        inPlay = 0;
        draining = 0;
        launchDue = false;
        wanted = 1;
        driveBalls();
    }
    buildDueSlides();
}

void GameInterpreter::end() {
    phase = Phase::POST_GAME;
    phaseDone = !sound;
    if (!sound) {
        return;
    }
    stack.stopAllBut(modes[baseMode].mode);
    runLines(postFirst, postCount, baseMode);
    flush();
    followPlayers();
    size_t bytes = 0;
    if (machineVariables && file.status() != FileStatus::PENDING &&
        store.writeMachine(machineText, sizeof machineText, bytes)) {
        machine->files.open(MACHINE_FILE).rewrite(machineText, bytes, file);
        writing = true;
    }
    buildDueSlides();
}

void GameInterpreter::stop() {
    stack.stopAll();
    scheduler.clear();
    for (Later& l : later) {
        l.used = false;
    }
    phase = Phase::STOPPED;
    betweenBalls = false;
    reading = false;
    writing = false;
    if (machine != nullptr) {
        machine->screen.choosing(false);
    }
}

FASTRUN void GameInterpreter::event(const PinballEvent& e) {
    if (phase == Phase::STOPPED || !sound) {
        return;
    }
    countBalls(e);
    // The buttons held come from the events alone, so a replay reads the same states.
    if ((e.type == EventType::FLIPPER_PRESSED || e.type == EventType::FLIPPER_RELEASED) &&
        e.source >= 1 && e.source <= FLIPPERS) {
        flipperHeld[e.source - 1] = e.type == EventType::FLIPPER_PRESSED;
    }
    // The ball of a player out of play drains without reaching the rules.
    if (!leaving) {
        scheduler.deliver(ruleEvent(e));
    }
    settleBalls(e);
    advance(scheduler.time());
}

FASTRUN void GameInterpreter::countBalls(const PinballEvent& e) {
    if (machine->drain == nullptr) {
        return;
    }
    switch (e.type) {
    case EventType::BALL_RELEASED:
        // The store's count is the truth: every ball it lacks is in play.
        underway = underway > 0 ? uint8_t(underway - 1) : 0;
        inPlay = outsideStore(e.payload);
        launchDue = true;
        if (inPlay == 2 && !multiball) {
            multiball = true;
            if (!leaving) {
                scheduler.raise(MULTIBALL_STARTED_EVENT);
            }
        }
        break;
    case EventType::BALL_DRAINED:
        // The ball stays in play until the store holds it.
        draining = uint8_t(draining + 1);
        // pause: drain stands the clock once no ball stays on the playfield.
        if (pauseOnDrain && draining >= inPlay) {
            standClock(e.time);
        }
        break;
    case EventType::BALL_STORED:
        // A ball that comes into the store without a drain never was in play, such as one put in
        // by hand. The game plays with it from now on.
        if (draining == 0 && gameBalls < MACHINE_BALLS) {
            ++gameBalls;
        }
        draining = draining > 0 ? uint8_t(draining - 1) : 0;
        inPlay = outsideStore(e.payload);
        break;
    case EventType::TOP_LANE_PASSED:
        // A launched ball runs through a top lane first, so the first top lane after a release
        // launches the ball.
        if (launchDue) {
            launchDue = false;
            if (!leaving) {
                runClock(e.time);
                scheduler.raise(BALL_LAUNCHED_EVENT);
            }
        }
        break;
    default:
        break;
    }
    flush();
}

FASTRUN void GameInterpreter::settleBalls(const PinballEvent& e) {
    if (machine->drain == nullptr) {
        return;
    }
    if (e.type == EventType::BALL_STORED) {
        // A ball that a rule released in answer to the drain keeps the multiball and the ball.
        const uint8_t balls = uint8_t(inPlay + wanted + underway);
        if (multiball && balls < 2) {
            multiball = false;
            if (!leaving) {
                scheduler.raise(MULTIBALL_ENDED_EVENT);
                flush();
            }
        }
        if (phase == Phase::PLAY && balls == 0) {
            endBall();
        }
    }
    driveBalls();
}

FASTRUN void GameInterpreter::driveBalls() {
    if (machine == nullptr) {
        return;
    }
    GameDrain* drain = machine->drain;
    // A failed release leaves the store open for its ball, so the next one waits for that ball.
    if (drain != nullptr && wanted > 0 && underway == 0 && !drain->releasing() &&
        drain->release()) {
        wanted = uint8_t(wanted - 1);
        underway = uint8_t(underway + 1);
    }
    GameScoop* scoop = machine->scoop;
    if (scoop == nullptr || !scoop->holding()) {
        ejectDue = false;
        return;
    }
    const bool rested = phase == Phase::PLAY && scoop->heldMs() >= SCOOP_EJECT_MS && !choosing();
    if ((ejectDue || rested) && scoop->fire()) {
        ejectDue = false;
    }
}

void GameInterpreter::addBall() {
    // A drained ball on its way to the store counts no more, so a rule replaces it at its drain.
    const uint8_t staying = inPlay > draining ? uint8_t(inPlay - draining) : 0;
    if (machine->drain == nullptr || staying + wanted + underway >= gameBalls) {
        DEBUG_LOG("GameInterpreter::addBall: every ball is in play or on its way\n");
        return;
    }
    wanted = uint8_t(wanted + 1);
    driveBalls();
}

FASTRUN void GameInterpreter::update(uint32_t now) {
    advance(now);
    if (slidesDue && phase != Phase::STOPPED && sound) {
        stepSlides();
    }
}

FASTRUN void GameInterpreter::advance(uint32_t now) {
    if (phase == Phase::STOPPED || !sound) {
        return;
    }
    scheduler.advance(now);
    driveBalls();
    if (lampsDue) {
        followLamps();
    }
    if (machine->lights != nullptr) {
        machine->lights->update(millis());
    }
    followFile();
    followPlayers();
    followClock(now);
    switch (phase) {
    case Phase::INTRO:
        phaseDone = !reading && (introDone == UINT16_MAX || holds(introDone, baseMode));
        break;
    case Phase::PLAY:
        followBonus();
        followGoal(now);
        phaseDone = playOver;
        break;
    case Phase::POST_GAME:
        phaseDone = !writing && (postDone == UINT16_MAX || holds(postDone, baseMode));
        break;
    case Phase::STOPPED:
        break;
    }
    // A choice waits for a pick, so the flipper buttons work its options.
    machine->screen.choosing(choosing());
}

void GameInterpreter::followFile() {
    if (reading && file.ended()) {
        reading = false;
        // A game's first start finds no file, which leaves the start values.
        if (file.status() == FileStatus::SUCCEEDED && file.bytes() > 0) {
            const MachineRead r = store.readMachine(machineText, file.bytes());
            if (r != MachineRead::READ) {
                logWarning("game", "%s: %s %s", id(), MACHINE_FILE,
                           r == MachineRead::BROKEN ? "is broken" : "found no heap to read");
            }
        }
        runIntro();
    }
    if (writing && file.ended()) {
        writing = false;
        if (file.status() != FileStatus::SUCCEEDED) {
            logWarning("game", "%s: %s could not be written", id(), MACHINE_FILE);
        }
    }
}

void GameInterpreter::endBall() {
    if (phase != Phase::PLAY || playOver || betweenBalls) {
        return;
    }
    // The ball of a player out of play ends the turn without a bonus and without ball.ended.
    if (leaving) {
        leaving = false;
        handOn();
        return;
    }
    stopBallModes();
    flush();
    // The bonus mode starts before ball.ended, so its handlers take the event. The ball's
    // variables keep their values until the next ball starts.
    if (bonusMode != UINT8_MAX) {
        betweenBalls = true;
        startMode(bonusMode);
    }
    scheduler.raise(BALL_ENDED_EVENT);
    flush();
    if (!betweenBalls) {
        handOn();
    }
}

void GameInterpreter::giveExtraBall() {
    if (phase != Phase::PLAY || playOver) {
        DEBUG_LOG("GameInterpreter::giveExtraBall: no ball to give outside Play\n");
        return;
    }
    uint8_t& extra = extraBalls[store.player()];
    if (extra < UINT8_MAX) {
        ++extra;
    }
}

void GameInterpreter::handOn() {
    // A player out of play gets no further ball, an extra ball included, and the turn passes to the
    // next player who still plays.
    const uint8_t player = store.player();
    const uint8_t later = nextPlaying(uint8_t(player + 1));
    const uint8_t first = nextPlaying(0);
    if (player < VariableStore::PLAYERS && !finished[player] && extraBalls[player] > 0) {
        --extraBalls[player];
        store.startBall();
    } else if (later < playerCount) {
        changePlayer(later);
        store.startBall();
    } else if (first < playerCount && (balls() == GameDefinition::UNLIMITED || ball < balls())) {
        ball = ball < UINT8_MAX ? uint8_t(ball + 1) : ball;
        changePlayer(first);
        store.startBall();
    } else {
        endPlay();
    }
    if (!playOver) {
        journalBall();
    }
    followPlayers();
    // The next ball comes from the store.
    if (!playOver && machine->drain != nullptr) {
        wanted = 1;
        driveBalls();
    }
}

void GameInterpreter::followBonus() {
    if (betweenBalls && !stack.running(modes[bonusMode].mode)) {
        betweenBalls = false;
        handOn();
    }
}

bool GameInterpreter::joinable() const {
    return phase == Phase::PLAY && !playOver && store.player() == 0 && ball == 1 &&
           playerCount < definition.players && playerCount < MAX_PLAYERS;
}

bool GameInterpreter::addPlayer() {
    if (!joinable()) {
        DEBUG_LOG("GameInterpreter::addPlayer: no player may join now\n");
        return false;
    }
    playerCount = uint8_t(playerCount + 1);
    followPlayers();
    return true;
}

void GameInterpreter::followPlayers() {
    if (strip.follow(*this)) {
        // The strip's slots changed, so the running modes' slides build anew with them.
        buildSlides();
    }
}

void GameInterpreter::stage(lv_obj_t* parent) {
    // The slides leave the screen's layers. An earlier stage stays as it is for its caller.
    if (stageParent == nullptr) {
        clearSlides();
    }
    stageParent = parent;
    buildSlides();
}

void GameInterpreter::buildSlides() {
    if (machine == nullptr) {
        return;
    }
    // Every slide goes before any builds, since two slides may share their parent.
    clearSlides();
    for (uint8_t i = 0; i < modeCount; ++i) {
        ModeRun& run = modes[i];
        if (run.slide != nullptr && stack.running(run.mode)) {
            buildSlide(run);
        }
    }
}

void GameInterpreter::buildDueSlides() {
    if (!slidesDue) {
        return;
    }
    if (stepping != GameDefinition::GAME) {
        // The slide half built builds anew at once, in place of what stands of it.
        ModeRun& run = modes[stepping];
        lv_obj_t* parent = steppingParent;
        cancelSlide();
        run.mode.slide.forget();
        lv_obj_clean(parent);
        run.slideDue = true;
    }
    for (uint8_t i = 0; i < modeCount; ++i) {
        ModeRun& run = modes[i];
        if (run.slideDue) {
            run.slideDue = false;
            buildSlide(run);
        }
    }
    slidesDue = false;
}

void GameInterpreter::stepSlides() {
    if (stepping == GameDefinition::GAME) {
        // A build starts in a pass of its own, since a new slide's object takes about as long as a
        // widget.
        for (uint8_t i = 0; i < modeCount; ++i) {
            ModeRun& run = modes[i];
            if (run.slideDue) {
                run.slideDue = false;
                startSlide(run, true);
                return;
            }
        }
        slidesDue = false;
        return;
    }
    building = stepping;
    const bool done = slideBuild.step(SLIDE_STEP_US);
    building = GameDefinition::GAME;
    if (done) {
        finishSlide(modes[stepping]);
    }
}

void GameInterpreter::cancelSlide() {
    if (stepping == GameDefinition::GAME) {
        return;
    }
    slideBuild.cancel();
    if (steppingHidden) {
        machine->screen.hold(modes[stepping].mode.layer(), false);
    }
    stepping = GameDefinition::GAME;
    steppingHidden = false;
    steppingParent = nullptr;
    steppingLayout = nullptr;
    filmViewport = nullptr;
}

void GameInterpreter::clearSlides() {
    if (machine == nullptr) {
        return;
    }
    // The slides that build anew afterwards take the place of those that wait.
    cancelSlide();
    for (uint8_t i = 0; i < modeCount; ++i) {
        modes[i].slideDue = false;
    }
    slidesDue = false;
    for (uint8_t i = 0; i < modeCount; ++i) {
        ModeRun& run = modes[i];
        if (run.slide == nullptr || !stack.running(run.mode)) {
            continue;
        }
        run.mode.slide.forget();
        lv_obj_t* parent = slideParent(run);
        if (parent != nullptr) {
            lv_obj_clean(parent);
        }
    }
}

lv_obj_t* GameInterpreter::slideParent(const ModeRun& run) const {
    return stageParent != nullptr ? stageParent : machine->screen.slide(run.mode.layer());
}

void GameInterpreter::changePlayer(uint8_t player) {
    if (player >= playerCount) {
        DEBUG_LOG("GameInterpreter::changePlayer: player %u does not play\n", unsigned(player));
        return;
    }
    // The timers and the clock of the player before stand still at the time of the change.
    flush();
    standClock(scheduler.time());
    for (uint8_t i = 0; i < objectCount; ++i) {
        objects[i].rule->leave();
    }
    store.setPlayer(player);
    for (uint8_t i = 0; i < objectCount; ++i) {
        objects[i].rule->enter();
    }
}

void GameInterpreter::endPlay() {
    playOver = true;
    if (phase == Phase::PLAY) {
        phaseDone = true;
    }
}

// --- What the host and the slides read --------------------------------------------------------

int64_t GameInterpreter::score(uint8_t player) const {
    return scoreSlot == UINT16_MAX ? 0 : store.get(scoreSlot, player);
}

const char* GameInterpreter::championTitle(uint8_t category) const {
    return category < championCount ? championTitles[category] : "";
}

int64_t GameInterpreter::championValue(uint8_t category, uint8_t player) const {
    return category < championCount ? store.get(championSlot[category], player) : 0;
}

const char* const* GameInterpreter::slideValues(size_t& count) const {
    count = valueCount;
    return valueNames;
}

int64_t GameInterpreter::value(const char* name) const {
    const uint8_t v = store.find(name, strlen(name));
    return v == VariableStore::NONE ? 0 : store.get(store.slot(v));
}

bool GameInterpreter::running(ModeName mode) const {
    const uint8_t m = findMode(mode.name, strlen(mode.name));
    return m != UINT8_MAX && stack.running(modes[m].mode);
}

const Slide* GameInterpreter::slideOf(ModeName mode) const {
    const uint8_t m = findMode(mode.name, strlen(mode.name));
    if (m == UINT8_MAX || modes[m].slide == nullptr || !stack.running(modes[m].mode)) {
        return nullptr;
    }
    return &modes[m].mode.slide;
}

lv_subject_t* GameInterpreter::Values::value(const char* name) {
    if (strcmp(name, CLOCK_VALUE) == 0 && game.hasGoal()) {
        if (game.clockSubject == nullptr) {
            // LVGL makes the subject on first use, since it may not have started when the game is
            // made. The game keeps it for good, and its text lies here.
            game.clockSubject = lv_subject_create(LV_SUBJECT_TYPE_STRING);
            if (game.clockSubject == nullptr) {
                DEBUG_LOG("GameInterpreter::Values::value: LVGL's heap is full\n");
                return nullptr;
            }
            lv_subject_set_string_buffer_static(game.clockSubject, game.clockText, nullptr,
                                                CLOCK_TEXT_CHARS);
            game.clockTenths = UINT32_MAX;
            game.followClock(game.scheduler.time());
        }
        return game.clockSubject;
    }
    const uint8_t v = game.store.find(name, strlen(name));
    return v == VariableStore::NONE ? game.strip.value(name)
                                    : game.store.subject(game.store.slot(v));
}

void GameInterpreter::Values::adjust(SlideWidget& w, uint16_t item) {
    (void)item;
    game.strip.adjust(w, game);
    // An option whose condition fails stays off the mode's slide.
    const uint8_t b = w.kind == WidgetKind::BUTTON && game.building != GameDefinition::GAME
                          ? game.findButton(w.name, strlen(w.name))
                          : UINT8_MAX;
    for (uint8_t i = 0; i < game.objectCount && b != UINT8_MAX; ++i) {
        const Object& o = game.objects[i];
        if (o.kind != RuleKind::CHOICE || o.mode != game.building) {
            continue;
        }
        for (uint8_t k = 0; k < o.optionCount; ++k) {
            const Option& option = game.choiceOptions[o.firstOption + k];
            if (option.button == b && !game.shows(option, o.mode)) {
                w.skip = true;
            }
        }
    }
}

void GameInterpreter::Values::video(lv_obj_t* viewport, const char* name, bool loop) {
    if (strlen(name) >= sizeof game.filmName) {
        DEBUG_LOG("GameInterpreter: the video %s has too long a name\n", name);
        return;
    }
    // A slide's last video widget plays, since the player plays one video at a time.
    game.filmViewport = viewport;
    snprintf(game.filmName, sizeof game.filmName, "%s", name);
    game.filmLoop = loop;
}

bool GameInterpreter::Values::inState(const SlideWidget& w, const char* state, uint16_t item) {
    (void)item;
    return game.strip.inState(w, state, game);
}

// --- The check ------------------------------------------------------------------------------

void GameInterpreter::problem(FileReport& report, const EntryPlace& at, const char* format, ...) {
    char text[PROBLEM_BYTES];
    va_list args;
    va_start(args, format);
    vsnprintf(text, sizeof text, format, args);
    va_end(args);
    const FileProblem p{at.file, at.line, at.column, text};
    if (mistakes == 0) {
        // The game choice shows the start of a longer text.
        const size_t length = strnlen(text, sizeof firstText - 1);
        memcpy(firstText, text, length);
        firstText[length] = '\0';
        first = p;
        first.text = firstText;
    }
    ++mistakes;
    report.found(p);
}

bool GameInterpreter::build(Machine& on, FileReport& report) {
    store.clear();
    scheduler.clear();
    mistakes = 0;
    if (definition.full != nullptr) {
        problem(report, EntryPlace{definition.file, 0, 0}, "more %s than the firmware keeps",
                definition.full);
    }
    declareVariables(report);
    declareModes(report);
    declareObjects(report);
    declareButtons(on, report);
    declareSettings(report);
    declareOptions(report);
    declareRaised(report);
    makeObjects(on, report);
    resolveModes(on, report);
    compileHandlers(report);
    compilePhases(report);
    compileCard(report);
    compileGoals(report);
    indexByMode();
    return mistakes == 0;
}

void GameInterpreter::declareVariables(FileReport& report) {
    for (uint8_t i = 0; i < definition.variableCount; ++i) {
        const GameDefinition::Variable& v = definition.variables[i];
        const char* refused = store.refusal(v.name, v.scope, v.size);
        if (refused != nullptr ||
            store.declare(v.name, v.scope, v.start, v.size) == VariableStore::NONE) {
            problem(report, v.at, "variable \"%s\": %s", v.name,
                    refused != nullptr ? refused : "refused");
            continue;
        }
        const uint8_t id = store.find(v.name, strlen(v.name));
        if (v.starts.count > 0 && v.starts.count != v.size) {
            problem(report, v.at, "variable \"%s\": %u start values for %u entries", v.name,
                    unsigned(v.starts.count), unsigned(v.size));
        }
        for (uint16_t k = 0; k < v.starts.count && k < v.size; ++k) {
            const char* text = definition.texts[v.starts.first + k];
            char* end = nullptr;
            const long long start = strtoll(text, &end, 10);   // NOLINT(readability-magic-numbers)
            if (end == text || *end != '\0') {
                problem(report, v.at, "variable \"%s\": start value \"%s\" is no number", v.name,
                        text);
                continue;
            }
            store.setStart(id, uint8_t(k), start);
        }
        machineVariables = machineVariables || v.scope == Scope::MACHINE;
    }
    if (definition.players < 1 || definition.players > MAX_PLAYERS) {
        problem(report, EntryPlace{definition.file, 0, 0}, "players %u outside 1 to %u",
                unsigned(definition.players), unsigned(MAX_PLAYERS));
    }
    for (uint8_t i = 0; i < definition.variableCount; ++i) {
        const GameDefinition::Variable& v = definition.variables[i];
        const uint8_t id = store.find(v.name, strlen(v.name));
        if (id == VariableStore::NONE) {
            continue;
        }
        if (v.times != nullptr &&
            !store.multiply(id, store.find(v.times, strlen(v.times)), v.per)) {
            problem(report, v.at, "multiplier \"%s\" of \"%s\" is no number variable", v.times,
                    v.name);
        }
        if (v.times == nullptr && v.per != 1) {
            problem(report, v.at, "variable \"%s\": per without times", v.name);
        }
        if (v.champion != nullptr) {
            if (championCount >= Game::MAX_PLAYERS) {
                problem(report, v.at, "more than %u champion categories",
                        unsigned(Game::MAX_PLAYERS));
            } else {
                championSlot[championCount] = store.slot(id);
                championTitles[championCount++] = v.champion;
            }
        }
    }
    const uint8_t score = store.find("score", strlen("score"));
    scoreSlot = score == VariableStore::NONE ? UINT16_MAX : store.slot(score);
}

void GameInterpreter::declareModes(FileReport& report) {
    bool haveBase = false;
    bonusMode = UINT8_MAX;
    for (uint8_t i = 0; i < definition.modeCount; ++i) {
        const GameDefinition::Mode& d = definition.modes[i];
        ModeRun& run = modes[i];
        if (findMode(d.name, strlen(d.name)) != UINT8_MAX) {
            problem(report, d.at, "mode \"%s\" declared twice", d.name);
        }
        // A group's events and states take its name where a mode's take the mode's.
        for (uint8_t k = 0; k < definition.modeCount; ++k) {
            const char* group = definition.modes[k].group;
            if (group != nullptr && strcmp(group, d.name) == 0) {
                problem(report, d.at, "mode \"%s\" takes the name of a group", d.name);
                break;
            }
        }
        run.name = d.name;
        run.group = d.group;
        run.runsPlay = d.runsPlay;
        run.once = d.once;
        run.slide = d.slide;
        run.mode.place = d.priority;
        run.firstEvent = nextEvent;
        nextEvent = EventId(nextEvent + MODE_EVENTS);
        modeCount = uint8_t(i + 1);
        if (d.bonus) {
            if (bonusMode != UINT8_MAX) {
                problem(report, d.at, "mode \"%s\" is a second bonus mode", d.name);
            }
            if (d.priority == 0 || d.startOn.count > 0 || d.runsPlay || d.once) {
                problem(report, d.at,
                        "bonus mode \"%s\" starts at each ball's end, above the base mode, and "
                        "takes no start_on, runs or once",
                        d.name);
            }
            if (d.timeoutMs == 0 && d.timeoutLine == nullptr && d.doneWhen == nullptr) {
                problem(report, d.at, "bonus mode \"%s\" needs a timeout or done_when to end",
                        d.name);
            }
            run.bonus = true;
            bonusMode = i;
        }
        if (d.priority != 0) {
            continue;
        }
        if (haveBase) {
            problem(report, d.at, "mode \"%s\" is a second base mode at priority 0", d.name);
        }
        if (d.startOn.count > 0 || d.stopOn.count > 0 || d.timeoutMs > 0 ||
            d.timeoutLine != nullptr || d.once || d.doneWhen != nullptr) {
            problem(report, d.at,
                    "base mode \"%s\" runs from the game's start to its stop and takes no start, "
                    "stop, timeout, once or done_when",
                    d.name);
        }
        haveBase = true;
        run.base = true;
        baseMode = i;
    }
    if (!haveBase) {
        ModeRun& run = modes[modeCount];
        run.name = "base";
        run.base = true;
        run.mode.place = 0;
        run.firstEvent = nextEvent;
        nextEvent = EventId(nextEvent + MODE_EVENTS);
        baseMode = modeCount++;
    }
}

void GameInterpreter::declareObjects(FileReport& report) {
    for (uint8_t i = 0; i < definition.objectCount; ++i) {
        const GameDefinition::Object& d = definition.objects[i];
        if (d.mode != GameDefinition::GAME && d.mode >= definition.modeCount) {
            problem(report, d.at, "%s \"%s\" belongs to no mode", KIND_NAMES[uint8_t(d.kind)],
                    d.name);
        }
        if (findIn(d.kind, d.name, strlen(d.name), d.mode) != UINT8_MAX) {
            problem(report, d.at, "%s \"%s\" declared twice in a mode", KIND_NAMES[uint8_t(d.kind)],
                    d.name);
        }
        Object& o = objects[objectCount++];
        o.kind = d.kind;
        o.name = d.name;
        o.mode = d.mode;
        o.firstEvent = nextEvent;
        nextEvent = EventId(nextEvent + eventsOf(d.kind));
    }
}

void GameInterpreter::declareSettings(FileReport& report) {
    for (uint8_t i = 0; i < definition.settingCount; ++i) {
        const GameDefinition::Setting& s = definition.settings[i];
        if (findSetting(s.name, strlen(s.name)) != i) {
            problem(report, s.at, "setting \"%s\" declared twice", s.name);
        }
        if (s.min > s.max || s.start < s.min || s.start > s.max) {
            problem(report, s.at, "setting \"%s\": default %ld outside %ld to %ld", s.name,
                    long(s.start), long(s.min), long(s.max));
        }
        settings[i] = s.start;
    }
    ballsSetting = UINT8_MAX;
    if (definition.ballsSetting == nullptr) {
        return;
    }
    ballsSetting = findSetting(definition.ballsSetting, strlen(definition.ballsSetting));
    const EntryPlace at{definition.file, 0, 0};
    if (ballsSetting == UINT8_MAX) {
        problem(report, at, "balls: setting \"%s\" unknown", definition.ballsSetting);
        return;
    }
    const GameDefinition::Setting& s = definition.settings[ballsSetting];
    if (s.options.count > 0 || s.min < 1 || s.max > UINT8_MAX) {
        problem(report, at, "balls: setting \"%s\" holds no count of balls", s.name);
        ballsSetting = UINT8_MAX;
    }
}

void GameInterpreter::declareOptions(FileReport& report) {
    const GameDefinition& d = definition;
    const auto checkGoal = [&](const GameDefinition::Goal& goal) {
        if (goal.named && goal.reach == nullptr && goal.withinMs == 0) {
            problem(report, goal.at, "goal: reach or within missing");
        }
    };
    checkGoal(d.goal);
    for (uint8_t i = 0; i < d.settingCount; ++i) {
        if (i == ballsSetting && d.settings[i].shared) {
            problem(report, d.settings[i].at,
                    "setting \"%s\" gives the balls and takes no scores: shared",
                    d.settings[i].name);
        }
    }
    for (uint8_t i = 0; i < d.optionCount; ++i) {
        const GameDefinition::Option& o = d.options[i];
        picks[i] = o.start < o.choiceCount ? o.start : 0;
        for (uint8_t k = 0; k < i; ++k) {
            if (strcmp(d.options[k].name, o.name) == 0) {
                problem(report, o.at, "option \"%s\" declared twice", o.name);
            }
        }
        if (o.choiceCount < GameDefinition::CHOICES_MIN) {
            problem(report, o.at, "option \"%s\": %u to %u choices expected", o.name,
                    unsigned(GameDefinition::CHOICES_MIN), unsigned(GameDefinition::CHOICES));
        } else if (o.start >= o.choiceCount) {
            problem(report, o.at, "option \"%s\": default %u is no choice", o.name,
                    unsigned(o.start));
        }
        for (uint8_t c = 0; c < o.choiceCount; ++c) {
            const GameDefinition::Choice& choice = o.choices[c];
            for (uint8_t k = 0; k < c; ++k) {
                if (strcmp(o.choices[k].name, choice.name) == 0) {
                    problem(report, choice.at, "option \"%s\": choice \"%s\" declared twice",
                            o.name, choice.name);
                }
            }
            checkGoal(choice.goal);
            if (choice.setsBalls && d.ballsSetting != nullptr) {
                problem(report, choice.at,
                        "choice \"%s\": sets balls, which the setting \"%s\" gives", choice.name,
                        d.ballsSetting);
            }
            if (choice.setsBalls && o.shared) {
                problem(report, choice.at,
                        "choice \"%s\": sets balls in an option with scores: shared", choice.name);
            }
            for (uint8_t p = 0; p < choice.presetCount; ++p) {
                const GameDefinition::Preset& preset = d.presets[choice.firstPreset + p];
                const GameDefinition::Variable* v = nullptr;
                for (uint8_t k = 0; k < d.variableCount && v == nullptr; ++k) {
                    v = strcmp(d.variables[k].name, preset.variable) == 0 ? &d.variables[k]
                                                                          : nullptr;
                }
                if (v == nullptr) {
                    problem(report, preset.at, "choice \"%s\": variable \"%s\" unknown",
                            choice.name, preset.variable);
                } else if (v->scope == Scope::MACHINE) {
                    problem(report, preset.at,
                            "choice \"%s\": \"%s\" is a machine variable, which outlives the game",
                            choice.name, preset.variable);
                } else if (v->size > 1) {
                    problem(report, preset.at, "choice \"%s\": \"%s\" is a list", choice.name,
                            preset.variable);
                }
            }
        }
    }
    // Two choices of one setup must not both decide its goal, its list, its balls or a start
    // value.
    for (uint8_t i = 0; i < d.optionCount; ++i) {
        for (uint8_t k = 0; k < i; ++k) {
            for (uint8_t c = 0; c < d.options[i].choiceCount; ++c) {
                for (uint8_t e = 0; e < d.options[k].choiceCount; ++e) {
                    const GameDefinition::Choice& late = d.options[i].choices[c];
                    const GameDefinition::Choice& early = d.options[k].choices[e];
                    if (late.goal.named && early.goal.named) {
                        problem(report, late.at, "choices \"%s\" and \"%s\" both name a goal",
                                early.name, late.name);
                    }
                    if (late.setsScores && early.setsScores && late.scores != early.scores) {
                        problem(report, late.at,
                                "choices \"%s\" and \"%s\" name different lists of high scores",
                                early.name, late.name);
                    }
                    if (late.setsBalls && early.setsBalls) {
                        problem(report, late.at, "choices \"%s\" and \"%s\" both set balls",
                                early.name, late.name);
                    }
                    for (uint8_t p = 0; p < late.presetCount; ++p) {
                        const GameDefinition::Preset& a = d.presets[late.firstPreset + p];
                        for (uint8_t q = 0; q < early.presetCount; ++q) {
                            if (strcmp(a.variable, d.presets[early.firstPreset + q].variable) ==
                                0) {
                                problem(report, a.at, "choices \"%s\" and \"%s\" both set \"%s\"",
                                        early.name, late.name, a.variable);
                            }
                        }
                    }
                }
            }
        }
    }
    checkSetups(report);
}

void GameInterpreter::checkSetups(FileReport& report) {
    using Scores = GameDefinition::Scores;
    const GameDefinition& d = definition;
    constexpr uint8_t SETUPS = 64;   // CHOICES to the power of OPTIONS
    static_assert(SETUPS >=
                      GameDefinition::CHOICES * GameDefinition::CHOICES * GameDefinition::CHOICES,
                  "every setup has room");
    // A mistake is reported once for the entry that causes it: the game's, 0, or a choice's.
    constexpr uint8_t TOP = 0;
    uint32_t timeReported = 0;
    uint32_t ballsReported = 0;
    uint8_t keys[SETUPS] = {};
    uint8_t lists = 0;
    uint8_t pick[GameDefinition::OPTIONS] = {};
    for (;;) {
        const GameDefinition::Goal* goal = &d.goal;
        Scores scores = d.scores;
        uint8_t scoresFrom = TOP;
        uint8_t balls = d.ballsSetting != nullptr ? GameDefinition::BALLS : d.balls;
        uint8_t ballsFrom = TOP;
        uint8_t key = 0;
        uint8_t weight = 1;
        for (uint8_t i = 0; i < d.optionCount; ++i) {
            const GameDefinition::Option& o = d.options[i];
            if (o.choiceCount == 0) {
                continue;
            }
            const GameDefinition::Choice& c = o.choices[pick[i]];
            const uint8_t from = uint8_t(1 + i * GameDefinition::CHOICES + pick[i]);
            goal = c.goal.named ? &c.goal : goal;
            if (c.setsScores) {
                scores = c.scores;
                scoresFrom = from;
            }
            if (c.setsBalls) {
                balls = c.balls;
                ballsFrom = from;
            }
            if (!o.shared) {
                key = uint8_t(key + pick[i] * weight);
            }
            weight = uint8_t(weight * GameDefinition::CHOICES);
        }
        const auto where = [&](uint8_t from) {
            const uint8_t i = uint8_t((from - 1) / GameDefinition::CHOICES);
            return from == TOP ? EntryPlace{d.file, 0, 0}
                               : d.options[i].choices[(from - 1) % GameDefinition::CHOICES].at;
        };
        if (scores == Scores::TIME && (!goal->named || goal->reach == nullptr) &&
            (timeReported & (1U << scoresFrom)) == 0) {
            timeReported |= 1U << scoresFrom;
            problem(report, where(scoresFrom), "high_scores time without a goal to reach");
        }
        if (balls == GameDefinition::UNLIMITED && !goal->named &&
            (ballsReported & (1U << ballsFrom)) == 0) {
            ballsReported |= 1U << ballsFrom;
            problem(report, where(ballsFrom), "balls unlimited without a goal");
        }
        bool known = false;
        for (uint8_t k = 0; k < lists && !known; ++k) {
            known = keys[k] == key;
        }
        if (scores != Scores::NONE && !known) {
            keys[lists++] = key;
        }
        // The next setup, as an odometer counts.
        uint8_t i = 0;
        for (; i < d.optionCount; ++i) {
            if (++pick[i] < d.options[i].choiceCount) {
                break;
            }
            pick[i] = 0;
        }
        if (i == d.optionCount) {
            break;
        }
    }
    // Each value of a setting that does not share its list splits every list.
    uint32_t count = lists;
    for (uint8_t i = 0; i < d.settingCount && count > 0 && count <= GameDefinition::SCORE_LISTS;
         ++i) {
        const GameDefinition::Setting& s = d.settings[i];
        if (!s.shared) {
            const int64_t values = int64_t(s.max) - int64_t(s.min) + 1;
            count = values > GameDefinition::SCORE_LISTS ? GameDefinition::SCORE_LISTS + 1
                                                         : count * uint32_t(values);
        }
    }
    if (count > GameDefinition::SCORE_LISTS) {
        problem(report, EntryPlace{d.file, 0, 0}, "more than %u lists of high scores",
                unsigned(GameDefinition::SCORE_LISTS));
    }
    // The longest key takes the longest choice of each option and value of each setting that
    // split the lists, with a space between two parts.
    size_t longest = 0;
    for (uint8_t i = 0; i < d.optionCount; ++i) {
        const GameDefinition::Option& o = d.options[i];
        size_t choice = 0;
        for (uint8_t c = 0; c < o.choiceCount; ++c) {
            const size_t n = strlen(o.choices[c].name);
            choice = n > choice ? n : choice;
        }
        if (!o.shared && o.choiceCount > 0) {
            longest += (longest > 0 ? 1 : 0) + strlen(o.name) + 1 + choice;
        }
    }
    for (uint8_t i = 0; i < d.settingCount; ++i) {
        const GameDefinition::Setting& s = d.settings[i];
        if (s.shared) {
            continue;
        }
        char digits[SETTING_DIGITS];
        size_t value = size_t(snprintf(digits, sizeof digits, "%ld", long(s.min)));
        const size_t top = size_t(snprintf(digits, sizeof digits, "%ld", long(s.max)));
        value = top > value ? top : value;
        for (uint16_t k = 0; k < s.options.count; ++k) {
            const size_t n = strlen(d.texts[s.options.first + k]);
            value = n > value ? n : value;
        }
        longest += (longest > 0 ? 1 : 0) + strlen(s.name) + 1 + value;
    }
    if (lists > 0 && longest >= SCORES_KEY_BYTES) {
        problem(report, EntryPlace{d.file, 0, 0},
                "the options and settings name a list of high scores in %u characters, more "
                "than %u",
                unsigned(longest), unsigned(SCORES_KEY_BYTES - 1));
    }
}

uint8_t GameInterpreter::findOption(const char* name, size_t length) const {
    for (uint8_t i = 0; i < definition.optionCount; ++i) {
        if (same(name, length, definition.options[i].name)) {
            return i;
        }
    }
    return UINT8_MAX;
}

bool GameInterpreter::hasGoal() const {
    bool named = definition.goal.named;
    for (uint8_t i = 0; i < definition.optionCount; ++i) {
        for (uint8_t c = 0; c < definition.options[i].choiceCount; ++c) {
            named = named || definition.options[i].choices[c].goal.named;
        }
    }
    return named;
}

bool GameInterpreter::option(uint8_t i, GameOption& out) const {
    if (i >= definition.optionCount) {
        return false;
    }
    const GameDefinition::Option& o = definition.options[i];
    out.name = o.name;
    out.label = o.label;
    out.choices = o.choiceCount;
    out.start = o.start;
    return true;
}

bool GameInterpreter::choice(uint8_t option, uint8_t choice, GameChoice& out) const {
    if (option >= definition.optionCount || choice >= definition.options[option].choiceCount) {
        return false;
    }
    const GameDefinition::Choice& c = definition.options[option].choices[choice];
    out.name = c.name;
    out.label = c.label;
    out.about = c.about;
    return true;
}

uint8_t GameInterpreter::pick(uint8_t option) const {
    return option < definition.optionCount ? picks[option] : 0;
}

bool GameInterpreter::changePick(uint8_t option, uint8_t choice) {
    if (option >= definition.optionCount || choice >= definition.options[option].choiceCount) {
        DEBUG_LOG("GameInterpreter::changePick: %u to %u refused\n", unsigned(option),
                  unsigned(choice));
        return false;
    }
    picks[option] = choice;
    followPicks();
    return true;
}

ScoreKind GameInterpreter::scoreKind() const {
    return scoresFor(picks);
}

ScoreKind GameInterpreter::scoresFor(const uint8_t* setup) const {
    for (uint8_t o = 0; o < definition.optionCount; ++o) {
        const GameDefinition::Choice& c = definition.options[o].choices[setup[o]];
        if (c.setsScores) {
            return c.scores;
        }
    }
    return definition.scores;
}

void GameInterpreter::scoresKey(char (&out)[SCORES_KEY_BYTES], bool defaults) const {
    uint8_t setup[GameDefinition::OPTIONS] = {};
    for (uint8_t o = 0; o < definition.optionCount; ++o) {
        setup[o] = defaults ? definition.options[o].start : picks[o];
    }
    size_t at = 0;
    if (!optionsKey(setup, out, sizeof out, at)) {
        out[0] = '\0';
        return;
    }
    for (uint8_t i = 0; i < definition.settingCount; ++i) {
        const GameDefinition::Setting& s = definition.settings[i];
        if (s.shared) {
            continue;
        }
        const int32_t v = defaults ? s.start : settings[i];
        char digits[SETTING_DIGITS];
        snprintf(digits, sizeof digits, "%ld", long(v));
        const bool named = s.options.count > 0 && v >= s.min && v - s.min < s.options.count;
        const char* text = named ? definition.texts[s.options.first + (v - s.min)] : digits;
        if (!appendKeyPart(out, sizeof out, at, s.name, LIST_KEY_VALUE, text)) {
            // The check refuses a game whose keys take more room.
            DEBUG_LOG("GameInterpreter::scoresKey: %s takes more than its room\n", definition.file);
            out[0] = '\0';
            return;
        }
    }
}

bool GameInterpreter::optionsKey(const uint8_t* setup, char* out, size_t room, size_t& at) const {
    at = 0;
    out[0] = '\0';
    for (uint8_t o = 0; o < definition.optionCount; ++o) {
        const GameDefinition::Option& option = definition.options[o];
        if (option.shared || option.choiceCount == 0) {
            continue;
        }
        if (!appendKeyPart(out, room, at, option.name, LIST_KEY_CHOICE,
                           option.choices[setup[o]].name)) {
            return false;
        }
    }
    return true;
}

bool GameInterpreter::keepsScores(const char* key) const {
    char prefix[SCORES_KEY_BYTES];
    uint8_t setup[GameDefinition::OPTIONS] = {};
    // Every setup is tried, as an odometer counts.
    for (;;) {
        size_t at = 0;
        if (scoresFor(setup) != ScoreKind::NONE && optionsKey(setup, prefix, sizeof prefix, at) &&
            strncmp(key, prefix, at) == 0 && fitsSettings(key, at)) {
            return true;
        }
        uint8_t i = 0;
        for (; i < definition.optionCount; ++i) {
            if (++setup[i] < definition.options[i].choiceCount) {
                break;
            }
            setup[i] = 0;
        }
        if (i == definition.optionCount) {
            return false;
        }
    }
}

bool GameInterpreter::fitsSettings(const char* key, size_t at) const {
    for (uint8_t i = 0; i < definition.settingCount; ++i) {
        const GameDefinition::Setting& s = definition.settings[i];
        if (s.shared) {
            continue;
        }
        if (at > 0) {
            if (key[at] != LIST_KEY_SPACE) {
                return false;
            }
            ++at;
        }
        const size_t name = strlen(s.name);
        if (strncmp(key + at, s.name, name) != 0 || key[at + name] != LIST_KEY_VALUE) {
            return false;
        }
        at += name + 1;
        size_t length = 0;
        while (key[at + length] != '\0' && key[at + length] != LIST_KEY_SPACE) {
            ++length;
        }
        if (!fitsSetting(s, key + at, length)) {
            return false;
        }
        at += length;
    }
    return key[at] == '\0';
}

bool GameInterpreter::fitsSetting(const GameDefinition::Setting& s, const char* text,
                                  size_t length) const {
    if (s.options.count > 0) {
        for (uint16_t k = 0; k < s.options.count; ++k) {
            if (same(text, length, definition.texts[s.options.first + k])) {
                return true;
            }
        }
        return false;
    }
    // A number fits where it is a value of the range written as the key writes it.
    char digits[SETTING_DIGITS];
    if (length == 0 || length >= sizeof digits) {
        return false;
    }
    memcpy(digits, text, length);
    digits[length] = '\0';
    char* end = nullptr;
    const long v = strtol(digits, &end, DECIMAL_BASE);
    char back[SETTING_DIGITS];
    snprintf(back, sizeof back, "%ld", v);
    return *end == '\0' && v >= s.min && v <= s.max && strcmp(back, digits) == 0;
}

uint32_t GameInterpreter::time(uint8_t player) const {
    // The clock of a player who reached the goal stands.
    return player < VariableStore::PLAYERS && goalReached[player] ? clockUs[player] / US_PER_MS
                                                                  : NO_TIME;
}

void GameInterpreter::compileCard(FileReport& report) {
    for (uint8_t i = 0; i < definition.cardCount; ++i) {
        const GameDefinition::CardLine& line = definition.card[i];
        cardWhen[i] = UINT16_MAX;
        if (line.when == nullptr) {
            continue;
        }
        const Names names{*this, GameDefinition::GAME, true};
        const CompileResult r = compileExpression(line.when, strlen(line.when), names,
                                                  code + codeUsed, CODE_BYTES - codeUsed);
        if (!r.ok) {
            problem(report, line.at, "card line \"%s\": \"%s\": %s at column %u",
                    line.title != nullptr ? line.title : "", line.when, r.error,
                    unsigned(r.column));
            continue;
        }
        cardWhen[i] = codeUsed;
        codeUsed = uint16_t(codeUsed + r.bytes);
    }
}

void GameInterpreter::compileGoals(FileReport& report) {
    goalWhen = UINT16_MAX;
    if (definition.goal.reach != nullptr) {
        compile(definition.goal.reach, false, baseMode, definition.goal.at, report, goalWhen);
    }
    for (uint8_t o = 0; o < definition.optionCount; ++o) {
        for (uint8_t c = 0; c < definition.options[o].choiceCount; ++c) {
            const GameDefinition::Goal& g = definition.options[o].choices[c].goal;
            uint16_t& when = choiceGoalWhen[o * GameDefinition::CHOICES + c];
            when = UINT16_MAX;
            if (g.reach != nullptr) {
                compile(g.reach, false, baseMode, g.at, report, when);
            }
        }
    }
}

void GameInterpreter::followPicks() {
    if (!checked || !sound) {
        return;
    }
    for (uint8_t i = 0; i < definition.cardCount; ++i) {
        cardShown[i] = cardWhen[i] == UINT16_MAX || evaluate(cardWhen[i], baseMode) != 0;
    }
}

bool GameInterpreter::showsCardLine(uint8_t line) const {
    return line < definition.cardCount && checked && sound && cardShown[line];
}

const GameDefinition::Goal* GameInterpreter::pickedGoal() const {
    for (uint8_t o = 0; o < definition.optionCount; ++o) {
        const GameDefinition::Goal& g = definition.options[o].choices[picks[o]].goal;
        if (g.named) {
            return &g;
        }
    }
    return definition.goal.named ? &definition.goal : nullptr;
}

void GameInterpreter::applyPicks() {
    // A start value a choice gives holds for the game of that choice alone, so every variable a
    // choice sets returns to the start its declaration gives first.
    for (uint8_t i = 0; i < definition.presetCount; ++i) {
        const GameDefinition::Preset& p = definition.presets[i];
        const uint8_t v = store.find(p.variable, strlen(p.variable));
        for (uint8_t k = 0; k < definition.variableCount && v != VariableStore::NONE; ++k) {
            if (strcmp(definition.variables[k].name, p.variable) == 0) {
                store.setStart(v, 0, definition.variables[k].start);
            }
        }
    }
    for (uint8_t o = 0; o < definition.optionCount; ++o) {
        const GameDefinition::Choice& c = definition.options[o].choices[picks[o]];
        for (uint8_t i = 0; i < c.presetCount; ++i) {
            const GameDefinition::Preset& p = definition.presets[c.firstPreset + i];
            const uint8_t v = store.find(p.variable, strlen(p.variable));
            if (v != VariableStore::NONE) {
                store.setStart(v, 0, p.value);
            }
        }
    }
    const GameDefinition::Goal* g = pickedGoal();
    goalNamed = g != nullptr;
    withinMs = g != nullptr ? g->withinMs : 0;
    pauseOnDrain = g != nullptr && g->pauseOnDrain;
    reachWhen = UINT16_MAX;
    if (g == &definition.goal) {
        reachWhen = goalWhen;
    }
    for (uint8_t o = 0; o < definition.optionCount && g != nullptr; ++o) {
        if (g == &definition.options[o].choices[picks[o]].goal) {
            reachWhen = choiceGoalWhen[o * GameDefinition::CHOICES + picks[o]];
        }
    }
}

uint32_t GameInterpreter::clockMs(uint8_t player, uint32_t at) const {
    uint32_t us = player < VariableStore::PLAYERS ? clockUs[player] : 0;
    if (player == store.player() && clockRuns) {
        const uint32_t ran = at - clockFrom;
        // A time before the start, from an event older than the last, adds nothing.
        if (int32_t(ran) > 0) {
            us = ran > UINT32_MAX - us ? UINT32_MAX : us + ran;
        }
    }
    return us / US_PER_MS;
}

void GameInterpreter::runClock(uint32_t at) {
    const uint8_t player = store.player();
    if (!goalNamed || clockRuns || player >= VariableStore::PLAYERS || finished[player]) {
        return;
    }
    clockRuns = true;
    clockFrom = at;
}

void GameInterpreter::standClock(uint32_t at) {
    const uint8_t player = store.player();
    if (!clockRuns || player >= VariableStore::PLAYERS) {
        return;
    }
    clockRuns = false;
    const uint32_t ran = at - clockFrom;
    if (int32_t(ran) > 0) {
        clockUs[player] = ran > UINT32_MAX - clockUs[player] ? UINT32_MAX : clockUs[player] + ran;
    }
}

void GameInterpreter::followGoal(uint32_t now) {
    const uint8_t player = store.player();
    if (!goalNamed || phase != Phase::PLAY || playOver || player >= VariableStore::PLAYERS ||
        finished[player]) {
        return;
    }
    if (reachWhen != UINT16_MAX && holds(reachWhen, baseMode)) {
        // The clock stops at the time of the event that made the goal hold.
        standClock(scheduler.time());
        finishPlayer(true);
        return;
    }
    if (withinMs > 0 && clockRuns && clockMs(player, now) >= withinMs) {
        clockRuns = false;
        clockUs[player] = withinMs > UINT32_MAX / US_PER_MS ? UINT32_MAX : withinMs * US_PER_MS;
        finishPlayer(false);
    }
}

void GameInterpreter::finishPlayer(bool reached) {
    const uint8_t player = store.player();
    finished[player] = true;
    goalReached[player] = reached;
    if (reached) {
        scheduler.raise(GOAL_REACHED_EVENT);
        flush();
    }
    // The bonus between two balls ends the turn, and the next ball passes the player over.
    if (betweenBalls) {
        return;
    }
    stopBallModes();
    flush();
    // A ball still on the playfield drains outside the rules, and the turn passes on once the
    // store holds it.
    wanted = 0;
    if (machine->drain != nullptr && inPlay + underway > 0) {
        leaving = true;
        return;
    }
    handOn();
}

void GameInterpreter::stopBallModes() {
    for (uint8_t i = 0; i < modeCount; ++i) {
        if (!modes[i].base && !modes[i].runsPlay) {
            stopMode(i, InterpretedMode::Outcome::FAILED);
        }
    }
}

uint8_t GameInterpreter::nextPlaying(uint8_t from) const {
    for (uint8_t p = from; p < playerCount; ++p) {
        if (!finished[p]) {
            return p;
        }
    }
    return playerCount;
}

void GameInterpreter::followClock(uint32_t now) {
    if (clockSubject == nullptr) {
        return;
    }
    constexpr uint32_t MS_PER_TENTH = 100;
    const uint32_t ms = clockMs(store.player(), now);
    if (ms / MS_PER_TENTH != clockTenths) {
        clockTenths = ms / MS_PER_TENTH;
        writeClockTime(ms, clockText);
        lv_subject_set_string(clockSubject, clockText);
    }
}

uint8_t GameInterpreter::findSetting(const char* name, size_t length) const {
    for (uint8_t i = 0; i < definition.settingCount; ++i) {
        if (same(name, length, definition.settings[i].name)) {
            return i;
        }
    }
    return UINT8_MAX;
}

uint8_t GameInterpreter::balls() const {
    for (uint8_t o = 0; o < definition.optionCount; ++o) {
        const GameDefinition::Choice& c = definition.options[o].choices[picks[o]];
        if (c.setsBalls) {
            return c.balls;
        }
    }
    return ballsSetting == UINT8_MAX ? definition.balls : uint8_t(settings[ballsSetting]);
}

bool GameInterpreter::setting(uint8_t i, GameSetting& out) const {
    if (i >= definition.settingCount) {
        return false;
    }
    const GameDefinition::Setting& s = definition.settings[i];
    out.name = s.name;
    out.label = s.label;
    out.min = s.min;
    out.max = s.max;
    out.start = s.start;
    out.options = s.options.count > 0 ? definition.texts + s.options.first : nullptr;
    return true;
}

int32_t GameInterpreter::settingValue(uint8_t i) const {
    return i < definition.settingCount ? settings[i] : 0;
}

bool GameInterpreter::changeSetting(uint8_t i, int32_t value) {
    if (i >= definition.settingCount || value < definition.settings[i].min ||
        value > definition.settings[i].max) {
        DEBUG_LOG("GameInterpreter::changeSetting: %u to %ld refused\n", unsigned(i), long(value));
        return false;
    }
    settings[i] = value;
    return true;
}

bool GameInterpreter::readSettings(const FileSystem& files, CardWait* wait) {
    if (definition.settingCount == 0 && definition.optionCount == 0) {
        return true;
    }
    const bool read = SettingsFile::read(files, id(), definition, settings, picks, wait);
    followPicks();
    return read;
}

bool GameInterpreter::writeSettings(const FileSystem& files, CardWait* wait) {
    return (definition.settingCount == 0 && definition.optionCount == 0) ||
           SettingsFile::write(files, id(), definition, settings, picks, wait);
}

uint8_t GameInterpreter::statCount() const {
    uint8_t n = 0;
    for (uint8_t i = 0; i < definition.variableCount; ++i) {
        const GameDefinition::Variable& v = definition.variables[i];
        n = uint8_t(n + (v.scope == Scope::MACHINE && v.title != nullptr ? 1 : 0));
    }
    return n;
}

bool GameInterpreter::stat(uint8_t i, GameStat& out) const {
    uint8_t n = 0;
    for (uint8_t k = 0; k < definition.variableCount; ++k) {
        const GameDefinition::Variable& v = definition.variables[k];
        if (v.scope != Scope::MACHINE || v.title == nullptr) {
            continue;
        }
        if (n == i) {
            const uint8_t id = store.find(v.name, strlen(v.name));
            out.title = v.title;
            out.value = id == VariableStore::NONE ? v.start : store.get(store.slot(id), 0);
            return true;
        }
        n = uint8_t(n + 1);
    }
    return false;
}

bool GameInterpreter::readStats(const FileSystem& files, CardWait* wait) {
    if (!machineVariables) {
        return true;
    }
    size_t bytes = 0;
    if (!GameDirectory::read(files, id(), MACHINE_FILE, machineText, sizeof machineText, bytes,
                             wait)) {
        return false;
    }
    // A game that never ended has no file, which leaves the start values.
    if (bytes > 0 && store.readMachine(machineText, bytes) != MachineRead::READ) {
        logWarning("game", "%s: %s cannot be read for the statistics", id(), MACHINE_FILE);
        return false;
    }
    return true;
}

bool GameInterpreter::resetStats(const FileSystem& files, CardWait* wait) {
    for (uint8_t i = 0; i < definition.variableCount; ++i) {
        const GameDefinition::Variable& v = definition.variables[i];
        const uint8_t variable = store.find(v.name, strlen(v.name));
        if (v.scope != Scope::MACHINE || variable == VariableStore::NONE) {
            continue;
        }
        for (uint8_t e = 0; e < store.size(variable); ++e) {
            store.set(uint16_t(store.slot(variable) + e), v.start);
        }
    }
    return !machineVariables || GameDirectory::remove(files, id(), MACHINE_FILE, wait);
}

void GameInterpreter::declareButtons(Machine& on, FileReport& report) {
    for (uint8_t m = 0; m < definition.modeCount; ++m) {
        const GameDefinition::Mode& d = definition.modes[m];
        if (d.slide == nullptr) {
            continue;
        }
        char path[NAME_BYTES];
        snprintf(path, sizeof path, "%s/%s", id(), d.slide);
        const SlideLayout* layout = on.slides.find(path);
        for (uint16_t i = 0; layout != nullptr && i < layout->size(); ++i) {
            const SlideWidget& w = (*layout)[i];
            const size_t length = strlen(w.name);
            if (w.kind != WidgetKind::BUTTON || length == 0 ||
                findButton(w.name, length) != UINT8_MAX) {
                continue;
            }
            if (buttonCount >= BUTTONS || length >= BUTTON_NAME_BYTES) {
                problem(report, d.at, "mode \"%s\": button \"%s\" past the %u buttons kept", d.name,
                        w.name, unsigned(BUTTONS));
                continue;
            }
            Button& b = buttons[buttonCount];
            b.game = this;
            b.index = buttonCount++;
            b.pressed = nextEvent++;
            memcpy(b.name, w.name, length + 1);
        }
    }
}

void GameInterpreter::declareRaised(FileReport& report) {
    raisedCount = 0;
    for (uint16_t i = 0; i < definition.handlerCount; ++i) {
        const GameDefinition::Handler& d = definition.handlers[i];
        for (uint16_t k = 0; k < d.actions.count; ++k) {
            noteRaised(definition.texts[d.actions.first + k], d.at, report);
        }
    }
    const GameDefinition::Phase* phases[] = {&definition.intro, &definition.postGame};
    for (const GameDefinition::Phase* p : phases) {
        for (uint16_t k = 0; k < p->actions.count; ++k) {
            noteRaised(definition.texts[p->actions.first + k], p->at, report);
        }
    }
}

void GameInterpreter::noteRaised(const char* line, const EntryPlace& at, FileReport& report) {
    constexpr size_t OPEN = sizeof RAISE_LINE - 1;
    if (strncmp(line, RAISE_LINE, OPEN) != 0) {
        return;
    }
    const char* name = line + OPEN;
    while (*name == ' ') {
        ++name;
    }
    size_t length = 0;
    while (name[length] != '\0' && name[length] != ' ') {
        ++length;
    }
    if (length == 0 || findRaised(name, length) != UINT8_MAX) {
        return;
    }
    // A name of its own kind keeps apart from every other event, which all differ in a dot or
    // name a pinball event.
    bool plain = length < RAISED_NAME_BYTES;
    for (size_t i = 0; i < length && plain; ++i) {
        const char c = name[i];
        plain = (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_';
    }
    EventType type{};
    if (!plain || pinballEventType(name, length, type)) {
        problem(report, at,
                "raise \"%.*s\": a name of letters, digits and _ that names no "
                "pinball event",
                int(length), name);
        return;
    }
    if (raisedCount >= RAISED) {
        problem(report, at, "raise \"%.*s\": past the %u events kept", int(length), name,
                unsigned(RAISED));
        return;
    }
    raised[raisedCount++] = Raised{name, uint8_t(length), nextEvent++};
}

uint8_t GameInterpreter::findRaised(const char* name, size_t length) const {
    for (uint8_t i = 0; i < raisedCount; ++i) {
        if (raised[i].length == length && strncmp(raised[i].name, name, length) == 0) {
            return i;
        }
    }
    return UINT8_MAX;
}

uint8_t GameInterpreter::resolveEvents(GameDefinition::Texts texts, EventMatch* out, uint8_t room,
                                       const EntryPlace& at, const char* what, FileReport& report,
                                       uint16_t* when, uint8_t mode) {
    uint8_t n = 0;
    bool full = false;
    // A mode's start and stop keep their conditions apart, and an object's events carry theirs.
    auto add = [&](const char* text, size_t length) {
        if (n >= room) {
            if (!full) {
                problem(report, at, "%s names more than %u events", what, unsigned(room));
            }
            full = true;
            return;
        }
        uint16_t condition = UINT16_MAX;
        if (!resolveConditional(text, length, out[n], condition, mode, at, report)) {
            problem(report, at, "%s: event \"%.*s\" unknown", what, int(length), text);
            return;
        }
        if (when != nullptr) {
            when[n] = condition;
        } else {
            out[n].when = condition;
        }
        ++n;
    };
    for (uint16_t i = 0; i < texts.count; ++i) {
        const char* text = definition.texts[texts.first + i];
        const char* close = sharedClose(text);
        if (close == nullptr) {
            add(text, strlen(text));
            continue;
        }
        // Events in parentheses each take the condition after them, joined to their own.
        const char* shared = strchr(close, '{');
        const size_t sharedLength = shared == nullptr ? 0 : strlen(shared) - 2;
        const char* last = close;
        for (const char* part = strchr(text, '(') + 1;;) {
            const char* end = alternativeEnd(part, last);
            const char* from = part;
            const char* to = end;
            while (from < to && *from == ' ') {
                ++from;
            }
            while (to > from && to[-1] == ' ') {
                --to;
            }
            const char* own = static_cast<const char*>(memchr(from, '{', size_t(to - from)));
            const size_t name = own == nullptr ? size_t(to - from) : size_t(own - from);
            char joined[GameDefinition::JOINED_NAME_BYTES * 4];
            int length = 0;
            if (shared == nullptr) {
                length = snprintf(joined, sizeof joined, "%.*s", int(to - from), from);
            } else if (own == nullptr) {
                length = snprintf(joined, sizeof joined, "%.*s{%.*s}", int(name), from,
                                  int(sharedLength), shared + 1);
            } else {
                length = snprintf(joined, sizeof joined, "%.*s{(%.*s) and (%.*s)}", int(name), from,
                                  int(to - own - 2), own + 1, int(sharedLength), shared + 1);
            }
            if (length < 0 || size_t(length) >= sizeof joined) {
                problem(report, at, "%s: \"%s\" is too long", what, text);
            } else {
                add(joined, size_t(length));
            }
            if (end >= last || *end != '|') {
                break;
            }
            part = end + 1;
        }
    }
    return n;
}

bool GameInterpreter::resolveConditional(const char* text, size_t length, EventMatch& out,
                                         uint16_t& when, uint8_t mode, const EntryPlace& at,
                                         FileReport& report) {
    when = UINT16_MAX;
    const char* open = static_cast<const char*>(memchr(text, '{', length));
    const size_t eventLength = open == nullptr ? length : size_t(open - text);
    char event[GameDefinition::JOINED_NAME_BYTES];
    if (length == 0 || eventLength >= sizeof event ||
        (open != nullptr && text[length - 1] != '}')) {
        return false;
    }
    memcpy(event, text, eventLength);
    event[eventLength] = '\0';
    if (!resolveEvent(event, out, mode)) {
        return false;
    }
    if (open != nullptr) {
        // The condition runs from after the brace to before the closing one.
        compile(open + 1, length - eventLength - 2, false, mode, at, report, when);
    }
    return true;
}

void GameInterpreter::makeObjects(Machine& on, FileReport& report) {
    (void)on;
    // The events of a counter, an accrual or a sequence, as many as the largest takes.
    constexpr uint8_t LONGER =
        Counter::EVENTS_MAX > Sequence::STEPS_MAX ? Counter::EVENTS_MAX : Sequence::STEPS_MAX;
    constexpr uint8_t MATCHES = LONGER > Accrual::STEPS_MAX ? LONGER : Accrual::STEPS_MAX;
    EventMatch matches[MATCHES] = {};
    // The groups take their shots, so every other object comes first.
    for (uint8_t pass = 0; pass < 2; ++pass) {
        for (uint8_t i = 0; i < definition.objectCount; ++i) {
            const GameDefinition::Object& d = definition.objects[i];
            Object& o = objects[i];
            const EventId e = o.firstEvent;
            if ((d.kind == RuleKind::GROUP) != (pass == 1)) {
                continue;
            }
            switch (d.kind) {
            case RuleKind::TIMER:
                if (d.ms > GameTimer::SPAN_MAX_MS ||
                    (d.tickMs != 0 && d.tickMs < GameTimer::TICK_MIN_MS)) {
                    problem(report, d.at, "timer \"%s\": time or tick out of range", d.name);
                }
                if (d.msLine != nullptr) {
                    compile(d.msLine, false, d.mode, d.at, report, o.msLine);
                }
                o.rule = timers.make(context, d.ms, d.tickMs, GameTimer::Events{e, EventId(e + 1)});
                break;
            case RuleKind::COUNTER: {
                const uint8_t n = resolveEvents(d.texts, matches, Counter::EVENTS_MAX, d.at, d.name,
                                                report, nullptr, d.mode);
                if (d.line != nullptr) {
                    compile(d.line, false, d.mode, d.at, report, o.line);
                } else if (d.target < 1) {
                    problem(report, d.at, "counter \"%s\": target below 1", d.name);
                }
                o.rule = counters.make(context, matches, n, d.target, d.repeat,
                                       Counter::Events{e, EventId(e + 1)});
                break;
            }
            case RuleKind::ACCRUAL: {
                const uint8_t n = resolveEvents(d.texts, matches, Accrual::STEPS_MAX, d.at, d.name,
                                                report, nullptr, d.mode);
                o.rule = accruals.make(context, matches, n, d.repeat,
                                       Accrual::Events{e, EventId(e + 1)});
                break;
            }
            case RuleKind::SEQUENCE: {
                const uint8_t n = resolveEvents(d.texts, matches, Sequence::STEPS_MAX, d.at, d.name,
                                                report, nullptr, d.mode);
                EventMatch breaks[Sequence::STEPS_MAX] = {};
                const uint8_t b = resolveEvents(d.breaks, breaks, Sequence::STEPS_MAX, d.at, d.name,
                                                report, nullptr, d.mode);
                if (d.ms > Sequence::WINDOW_MAX_MS) {
                    problem(report, d.at, "sequence \"%s\": window out of range", d.name);
                }
                o.rule =
                    sequences.make(context, matches, n, d.flag, d.ms, d.repeat,
                                   Sequence::Events{e, EventId(e + 1), EventId(e + 2)}, breaks, b);
                break;
            }
            case RuleKind::SHOT: {
                EventMatch hit;
                if (d.event == nullptr || !resolveEvent(d.event, hit)) {
                    problem(report, d.at, "shot \"%s\": event \"%s\" unknown", d.name,
                            d.event == nullptr ? "" : d.event);
                }
                Shot* shot = shots.make(context, hit, d.flag, Shot::Events{e, EventId(e + 1)});
                o.rule = shot;
                if (d.lamp != nullptr) {
                    if (!findLamp(d.lamp, o.lampTarget)) {
                        problem(report, d.at, "shot \"%s\": lamp \"%s\" unknown", d.name, d.lamp);
                    }
                    o.lamp = d.lamp;
                    if (shot != nullptr) {
                        shot->watch(shotLamps);
                    }
                }
                break;
            }
            case RuleKind::GROUP: {
                Shot* members[ShotGroup::SHOTS_MAX] = {};
                uint8_t n = 0;
                for (uint16_t k = 0; k < d.texts.count; ++k) {
                    const char* name = definition.texts[d.texts.first + k];
                    const uint8_t s = findObject(RuleKind::SHOT, name, strlen(name));
                    if (s == UINT8_MAX || objects[s].rule == nullptr) {
                        problem(report, d.at, "group \"%s\": shot \"%s\" unknown", d.name, name);
                    } else if (n >= ShotGroup::SHOTS_MAX) {
                        problem(report, d.at, "group \"%s\": more than %u shots", d.name,
                                unsigned(ShotGroup::SHOTS_MAX));
                    } else {
                        members[n++] = static_cast<Shot*>(objects[s].rule);
                    }
                }
                o.rule = groups.make(
                    context, members, n,
                    ShotGroup::Events{e, EventId(e + 1), EventId(e + 2), EventId(e + 3)});
                break;
            }
            case RuleKind::AWARDS: {
                if (d.target < 1 || d.target > AwardList::AWARDS_MAX ||
                    (d.weightCount != 0 && d.weightCount != d.target)) {
                    problem(report, d.at, "awards \"%s\": count or weights out of range", d.name);
                }
                uint16_t when[AwardList::AWARDS_MAX] = {};
                for (uint8_t k = 0; k < AwardList::AWARDS_MAX; ++k) {
                    const char* condition =
                        k < d.conditions.count ? definition.texts[d.conditions.first + k] : nullptr;
                    when[k] = EventMatch::ALWAYS;
                    if (condition != nullptr) {
                        compile(condition, false, d.mode, d.at, report, when[k]);
                    }
                }
                o.rule = awardLists.make(
                    context, uint8_t(d.target), d.order, e,
                    d.weightCount == 0 ? nullptr : definition.weights + d.firstWeight, when);
                break;
            }
            case RuleKind::COMBO: {
                // An ordered combo follows the hits of its shots, any other the collections.
                const uint8_t which = d.flag ? 0 : 1;
                uint8_t n = 0;
                for (uint16_t k = 0; k < d.texts.count; ++k) {
                    const char* name = definition.texts[d.texts.first + k];
                    const uint8_t s = findObject(RuleKind::SHOT, name, strlen(name));
                    if (s == UINT8_MAX) {
                        problem(report, d.at, "combo \"%s\": shot \"%s\" unknown", d.name, name);
                    } else if (n >= Sequence::STEPS_MAX) {
                        problem(report, d.at, "combo \"%s\": more than %u shots", d.name,
                                unsigned(Sequence::STEPS_MAX));
                    } else {
                        matches[n++] = EventMatch{EventId(objects[s].firstEvent + which)};
                    }
                }
                if (d.ms == 0 || d.ms > Sequence::WINDOW_MAX_MS) {
                    problem(report, d.at, "combo \"%s\": window out of range", d.name);
                }
                o.rule = combos.make(context, matches, n, d.flag, d.ms, true,
                                     Sequence::Events{e, NO_EVENT, EventId(e + 1)});
                break;
            }
            case RuleKind::CHOICE: {
                o.firstOption = choiceOptionCount;
                uint8_t picked = 0;
                for (uint16_t k = 0; k < d.texts.count; ++k) {
                    const char* name = definition.texts[d.texts.first + k];
                    const uint8_t b = findButton(name, strlen(name));
                    if (b == UINT8_MAX) {
                        problem(report, d.at,
                                "choice \"%s\": option \"%s\" is no button of a slide", d.name,
                                name);
                    } else if (o.optionCount >= Choice::OPTIONS_MAX ||
                               choiceOptionCount >= OPTIONS) {
                        problem(report, d.at, "choice \"%s\": past the options kept", d.name);
                        break;
                    }
                    if (d.event != nullptr && strcmp(d.event, name) == 0) {
                        picked = uint8_t(k);
                    }
                    Option& option = choiceOptions[choiceOptionCount++];
                    option.button = b == UINT8_MAX ? 0 : b;
                    const char* when =
                        k < d.conditions.count ? definition.texts[d.conditions.first + k] : nullptr;
                    if (when != nullptr) {
                        compile(when, false, d.mode, d.at, report, option.when);
                    }
                    ++o.optionCount;
                }
                if (o.optionCount == 0) {
                    problem(report, d.at, "choice \"%s\": no option", d.name);
                }
                if (d.event != nullptr && o.optionCount > 0 &&
                    strcmp(d.event, definition.texts[d.texts.first + picked]) != 0) {
                    problem(report, d.at, "choice \"%s\": default \"%s\" is no option", d.name,
                            d.event);
                }
                if (d.ms > Choice::TIME_MAX_MS) {
                    problem(report, d.at, "choice \"%s\": time out of range", d.name);
                }
                o.rule = choices.make(context, o.optionCount, picked, d.ms, e);
                break;
            }
            case RuleKind::HURRY: {
                const uint8_t v = store.find(d.name, strlen(d.name));
                if (v == VariableStore::NONE) {
                    problem(report, d.at, "hurry \"%s\": variable unknown", d.name);
                }
                if (d.msLine == nullptr && (d.ms == 0 || d.ms > HurryUp::SPAN_MAX_MS)) {
                    problem(report, d.at, "hurry \"%s\": over out of range", d.name);
                }
                if (d.line != nullptr) {
                    compile(d.line, false, d.mode, d.at, report, o.line);
                }
                if (d.toLine != nullptr) {
                    compile(d.toLine, false, d.mode, d.at, report, o.toLine);
                }
                if (d.msLine != nullptr) {
                    compile(d.msLine, false, d.mode, d.at, report, o.msLine);
                }
                o.rule = hurries.make(context, v == VariableStore::NONE ? 0 : store.slot(v), d.from,
                                      d.to, d.ms, e);
                break;
            }
            }
            if (o.rule == nullptr) {
                problem(report, d.at, "more %ss than the firmware keeps",
                        KIND_NAMES[uint8_t(d.kind)]);
                o.rule = timers.make(context, 0, 0, GameTimer::Events{});
            }
        }
    }
    // A mode's time limit is a timer of the mode under the mode's name, which the actions can
    // give more time.
    for (uint8_t m = 0; m < definition.modeCount; ++m) {
        const GameDefinition::Mode& d = definition.modes[m];
        if (d.timeoutMs == 0 && d.timeoutLine == nullptr) {
            continue;
        }
        if (d.timeoutLine != nullptr) {
            compile(d.timeoutLine, false, m, d.at, report, modes[m].timeoutLine);
        }
        if (findIn(RuleKind::TIMER, d.name, strlen(d.name), m) != UINT8_MAX) {
            problem(report, d.at, "mode \"%s\": a timer of the same name stands for its timeout",
                    d.name);
        }
        GameTimer* t =
            timers.make(context, d.timeoutMs, 0,
                        GameTimer::Events{EventId(modes[m].firstEvent + MODE_TIMED_OUT), NO_EVENT});
        if (t == nullptr || d.timeoutMs > GameTimer::SPAN_MAX_MS) {
            problem(report, d.at, "mode \"%s\": no timer left for its timeout, or out of range",
                    d.name);
            continue;
        }
        Object& o = objects[objectCount];
        o.kind = RuleKind::TIMER;
        o.name = d.name;
        o.mode = m;
        o.rule = t;
        o.firstEvent = EventId(modes[m].firstEvent + MODE_TIMED_OUT);
        modes[m].timeout = objectCount++;
    }
}

void GameInterpreter::resolveModes(Machine& on, FileReport& report) {
    for (uint8_t i = 0; i < definition.modeCount; ++i) {
        const GameDefinition::Mode& d = definition.modes[i];
        ModeRun& run = modes[i];
        run.startCount = resolveEvents(d.startOn, run.startOn, START_EVENTS, d.at, d.name, report,
                                       run.startWhen, i);
        run.stopCount = resolveEvents(d.stopOn, run.stopOn, START_EVENTS, d.at, d.name, report,
                                      run.stopWhen, i);
        if (d.doneWhen != nullptr) {
            compile(d.doneWhen, false, i, d.at, report, run.doneWhen);
        }
        if (d.slide != nullptr) {
            char path[NAME_BYTES];
            snprintf(path, sizeof path, "%s/%s", id(), d.slide);
            if (on.slides.find(path) == nullptr) {
                problem(report, d.at, "mode \"%s\": slide \"%s\" unknown", d.name, d.slide);
            }
        }
        if (d.lights != nullptr &&
            (on.lights == nullptr || on.lights->find(id(), d.name) == nullptr)) {
            problem(report, d.at, "mode \"%s\": lights \"%s\" unknown", d.name, d.lights);
        }
    }
    for (uint8_t i = 0; i < definition.lampCount; ++i) {
        const GameDefinition::ModeLamp& l = definition.lamps[i];
        if (l.mode >= definition.modeCount) {
            continue;
        }
        if (!findLamp(l.lamp, lampTarget[i])) {
            problem(report, l.at, "mode \"%s\": lamp \"%s\" unknown", definition.modes[l.mode].name,
                    l.lamp);
        }
        lampWhen[i] = UINT16_MAX;
        if (l.when != nullptr) {
            compile(l.when, false, l.mode, l.at, report, lampWhen[i]);
        }
        // The entries of one lamp in one mode follow each other as a chain, which its first
        // entry stands for.
        lampFirst[i] = true;
        lampNext[i] = UINT8_MAX;
        for (uint8_t k = i; k > 0 && lampFirst[i]; --k) {
            const GameDefinition::ModeLamp& before = definition.lamps[k - 1];
            if (before.mode == l.mode && strcmp(before.lamp, l.lamp) == 0) {
                lampFirst[i] = false;
                lampNext[k - 1] = i;
            }
        }
    }
}

void GameInterpreter::compileHandlers(FileReport& report) {
    for (uint16_t i = 0; i < definition.handlerCount; ++i) {
        const GameDefinition::Handler& d = definition.handlers[i];
        if (d.mode >= definition.modeCount) {
            continue;
        }
        if (d.afterMs > GameTimer::SPAN_MAX_MS) {
            problem(report, d.at, "mode \"%s\": after %lu ms is out of range",
                    definition.modes[d.mode].name, static_cast<unsigned long>(d.afterMs));
        }
        const uint16_t first = lineCount;
        bool addsBall = false;
        for (uint16_t k = 0; k < d.actions.count; ++k) {
            uint16_t at = 0;
            compile(definition.texts[d.actions.first + k], true, d.mode, d.at, report, at);
            lines[lineCount++] = at;
            addsBall = addsBall || strcmp(definition.texts[d.actions.first + k], ADD_LINE) == 0;
        }
        // Each event of a handler, which a bar parts from the next, makes a handler of the same
        // lines. Events in parentheses share the condition in braces after them.
        const char* event = d.event == nullptr ? "" : d.event;
        uint16_t also = UINT16_MAX;
        const char* last = event + strlen(event);
        const char* close = sharedClose(event);
        if (close != nullptr) {
            const char* brace = close + 1;
            while (*brace == ' ') {
                ++brace;
            }
            if (*brace == '{') {
                compile(brace + 1, size_t(last - brace) - 2, false, d.mode, d.at, report, also);
            }
            event = strchr(event, '(') + 1;
            last = close;
        }
        for (const char* part = event;;) {
            const char* end = alternativeEnd(part, last);
            const char* from = part;
            const char* to = end;
            while (from < to && *from == ' ') {
                ++from;
            }
            while (to > from && to[-1] == ' ') {
                --to;
            }
            if (handlerCount >= GameDefinition::HANDLERS) {
                problem(report, d.at, "more than %u handlers", unsigned(GameDefinition::HANDLERS));
                return;
            }
            addHandlerFor(d, from, size_t(to - from), first, report);
            handlers[handlerCount - 1].also = also;
            needsBoth = needsBoth || (addsBall && handlers[handlerCount - 1].match.id !=
                                                      EventId(EventType::BALL_DRAINED));
            if (end >= last || *end != '|') {
                break;
            }
            part = end + 1;
        }
    }
}

void GameInterpreter::indexByMode() {
    // A counting sort, which keeps the order inside each mode.
    memset(slotObjects, 0, sizeof slotObjects);
    memset(slotHandlers, 0, sizeof slotHandlers);
    for (uint8_t i = 0; i < objectCount; ++i) {
        ++slotObjects[slotOf(objects[i].mode) + 1];
    }
    for (uint16_t h = 0; h < handlerCount; ++h) {
        ++slotHandlers[slotOf(handlers[h].mode) + 1];
    }
    for (uint8_t s = 0; s < MODE_SLOTS; ++s) {
        slotObjects[s + 1] = uint8_t(slotObjects[s + 1] + slotObjects[s]);
        slotHandlers[s + 1] = uint16_t(slotHandlers[s + 1] + slotHandlers[s]);
    }
    uint8_t nextObject[MODE_SLOTS];
    uint16_t nextHandler[MODE_SLOTS];
    memcpy(nextObject, slotObjects, sizeof nextObject);
    memcpy(nextHandler, slotHandlers, sizeof nextHandler);
    for (uint8_t i = 0; i < objectCount; ++i) {
        objectOrder[nextObject[slotOf(objects[i].mode)]++] = i;
    }
    for (uint16_t h = 0; h < handlerCount; ++h) {
        handlerOrder[nextHandler[slotOf(handlers[h].mode)]++] = h;
    }
    for (uint8_t i = 0; i < objectCount; ++i) {
        objects[i].heard = EventMask{};
        if (objects[i].rule != nullptr) {
            objects[i].rule->hears(objects[i].heard);
        }
    }
    for (uint8_t s = 0; s < MODE_SLOTS; ++s) {
        slotHeard[s] = EventMask{};
    }
    for (uint16_t h = 0; h < handlerCount; ++h) {
        slotHeard[slotOf(handlers[h].mode)].add(handlers[h].match.id);
    }
    for (uint8_t m = 0; m < modeCount; ++m) {
        startHeard[m] = EventMask{};
        stopHeard[m] = EventMask{};
        for (uint8_t k = 0; k < modes[m].startCount; ++k) {
            startHeard[m].add(modes[m].startOn[k].id);
        }
        for (uint8_t k = 0; k < modes[m].stopCount; ++k) {
            stopHeard[m].add(modes[m].stopOn[k].id);
        }
        timedOut[m] = EventId(modes[m].firstEvent + MODE_TIMED_OUT);
    }
}

const char* GameInterpreter::alternativeEnd(const char* text, const char* last) {
    int depth = 0;
    for (; text < last; ++text) {
        depth += *text == '{' ? 1 : (*text == '}' ? -1 : 0);
        if (*text == '|' && depth == 0) {
            break;
        }
    }
    return text;
}

const char* GameInterpreter::sharedClose(const char* text) {
    while (*text == ' ') {
        ++text;
    }
    if (*text != '(') {
        return nullptr;
    }
    // The parenthesis closes before the shared condition, which ends the text.
    const char* close = strchr(text, ')');
    if (close == nullptr) {
        return nullptr;
    }
    const char* rest = close + 1;
    while (*rest == ' ') {
        ++rest;
    }
    const size_t restLength = strlen(rest);
    if (restLength == 0 || (rest[0] == '{' && rest[restLength - 1] == '}')) {
        return close;
    }
    return nullptr;
}

void GameInterpreter::addHandlerFor(const GameDefinition::Handler& d, const char* event,
                                    size_t length, uint16_t first, FileReport& report) {
    Handler& h = handlers[handlerCount++];
    h.mode = d.mode;
    h.take = d.take;
    h.afterUs = d.afterMs * US_PER_MS;
    h.first = first;
    h.count = uint8_t(d.actions.count);
    const int shown = int(length);
    if (!resolveConditional(event, length, h.match, h.when, d.mode, d.at, report)) {
        problem(report, d.at, "mode \"%s\": event \"%.*s\" unknown", definition.modes[d.mode].name,
                shown, event);
    }
    // A mode leaves the stack before its end's events go out, so the handlers of the mode never
    // take them. Its time limit's end stops it before the handlers as well.
    // The end of the group's member that runs is that of the only member that runs.
    const EventId end = modes[d.mode].firstEvent;
    const uint8_t lead = leaderOf(d.mode);
    const EventId group = lead == UINT8_MAX ? NO_EVENT : modes[lead].firstEvent;
    const bool ownEnd = (end != NO_EVENT && (h.match.id == EventId(end + MODE_COMPLETED) ||
                                             h.match.id == EventId(end + MODE_FAILED) ||
                                             h.match.id == EventId(end + MODE_TIMED_OUT) ||
                                             h.match.id == EventId(end + MODE_ENDED))) ||
                        (group != NO_EVENT && (h.match.id == EventId(group + GROUP_COMPLETED) ||
                                               h.match.id == EventId(group + GROUP_FAILED) ||
                                               h.match.id == EventId(group + GROUP_ENDED)));
    if (ownEnd) {
        problem(report, d.at,
                "mode \"%s\": \"%.*s\" comes after its end and reaches no handler of it",
                definition.modes[d.mode].name, shown, event);
    }
}

void GameInterpreter::compilePhases(FileReport& report) {
    const GameDefinition::Phase* phases[] = {&definition.intro, &definition.postGame};
    uint16_t* firsts[] = {&introFirst, &postFirst};
    uint8_t* counts[] = {&introCount, &postCount};
    uint16_t* dones[] = {&introDone, &postDone};
    for (uint8_t p = 0; p < 2; ++p) {
        const GameDefinition::Phase& d = *phases[p];
        *firsts[p] = lineCount;
        for (uint16_t k = 0; k < d.actions.count; ++k) {
            uint16_t at = 0;
            compile(definition.texts[d.actions.first + k], true, baseMode, d.at, report, at);
            lines[lineCount++] = at;
        }
        *counts[p] = uint8_t(d.actions.count);
        if (d.doneWhen != nullptr) {
            compile(d.doneWhen, false, baseMode, d.at, report, *dones[p]);
        }
    }
}

bool GameInterpreter::compile(const char* text, bool action, uint8_t mode, const EntryPlace& at,
                              FileReport& report, uint16_t& out) {
    return compile(text, strlen(text), action, mode, at, report, out);
}

bool GameInterpreter::compile(const char* text, size_t length, bool action, uint8_t mode,
                              const EntryPlace& at, FileReport& report, uint16_t& out) {
    const Names names{*this, mode};
    const CompileResult r =
        action ? compileAction(text, length, names, code + codeUsed, CODE_BYTES - codeUsed)
               : compileExpression(text, length, names, code + codeUsed, CODE_BYTES - codeUsed);
    out = codeUsed;
    if (!r.ok) {
        problem(report, EntryPlace{at.file, at.line, uint16_t(at.column + r.column)},
                "\"%.*s\": %s at column %u", int(length), text, r.error, unsigned(r.column));
        // A game with a mistake never starts, so the line never runs.
        return false;
    }
    codeUsed = uint16_t(codeUsed + r.bytes);
    return true;
}

// --- Names --------------------------------------------------------------------------------

uint8_t GameInterpreter::findObject(RuleKind kind, const char* name, size_t length,
                                    uint8_t mode) const {
    const char* dot = firstDotOf(name, length);
    if (dot != nullptr) {
        const uint8_t m = findMode(name, size_t(dot - name));
        const char* rest = dot + 1;
        return m == UINT8_MAX ? UINT8_MAX : findIn(kind, rest, length - size_t(rest - name), m);
    }
    const uint8_t own = mode == GameDefinition::GAME ? UINT8_MAX : findIn(kind, name, length, mode);
    if (own != UINT8_MAX) {
        return own;
    }
    uint8_t found = UINT8_MAX;
    for (uint8_t i = 0; i < objectCount; ++i) {
        if (objects[i].kind == kind && same(name, length, objects[i].name)) {
            if (found != UINT8_MAX) {
                return UINT8_MAX;
            }
            found = i;
        }
    }
    return found;
}

uint8_t GameInterpreter::findIn(RuleKind kind, const char* name, size_t length,
                                uint8_t mode) const {
    for (uint8_t i = 0; i < objectCount; ++i) {
        if (objects[i].kind == kind && objects[i].mode == mode &&
            same(name, length, objects[i].name)) {
            return i;
        }
    }
    return UINT8_MAX;
}

uint8_t GameInterpreter::findButton(const char* name, size_t length) const {
    for (uint8_t i = 0; i < buttonCount; ++i) {
        if (same(name, length, buttons[i].name)) {
            return i;
        }
    }
    return UINT8_MAX;
}

uint8_t GameInterpreter::findMode(const char* name, size_t length) const {
    for (uint8_t i = 0; i < modeCount; ++i) {
        if (same(name, length, modes[i].name)) {
            return i;
        }
    }
    return UINT8_MAX;
}

bool GameInterpreter::findLamp(const char* name, uint8_t& target) const {
    for (uint8_t i = 0; i < STRIP_COUNT; ++i) {
        if (strcmp(STRIP_NAMES[i], name) == 0) {
            target = uint8_t(STRIP_TARGET + i);
            return true;
        }
    }
    const ::Lamps& lamps = machine->lamps;
    for (uint16_t i = 0; lamps.lampName(i) != nullptr; ++i) {
        if (strcmp(lamps.lampName(i), name) == 0) {
            target = LAMP_TARGET;
            return true;
        }
    }
    for (uint16_t i = 0; i < lamps.lampGroupCount(); ++i) {
        if (strcmp(lamps.lampGroupName(i), name) == 0) {
            target = GROUP_TARGET;
            return true;
        }
    }
    return false;
}

bool GameInterpreter::resolveEvent(const char* text, EventMatch& out, uint8_t mode) const {
    const char* colon = strchr(text, ':');
    const size_t length = colon == nullptr ? strlen(text) : size_t(colon - text);
    out.source = EventMatch::ANY;
    if (colon != nullptr) {
        char* end = nullptr;
        const long source = strtol(colon + 1, &end, 10);   // NOLINT(readability-magic-numbers)
        if (end == colon + 1 || *end != '\0' || source < 0 || source > UINT8_MAX) {
            return false;
        }
        out.source = int16_t(source);
    }
    EventType type{};
    if (pinballEventType(text, length, type)) {
        out.id = EventId(type);
        return true;
    }
    if (same(text, length, PLAY_STARTED)) {
        out.id = FIRST_RAISED;
        return true;
    }
    const uint8_t r = findRaised(text, length);
    if (r != UINT8_MAX) {
        out.id = raised[r].id;
        return true;
    }
    if (same(text, length, BALL_ENDED)) {
        out.id = BALL_ENDED_EVENT;
        return true;
    }
    if (same(text, length, "goal.reached") && hasGoal()) {
        out.id = GOAL_REACHED_EVENT;
        return true;
    }
    const struct {
        const char* name;
        EventId id;
    } BALL_EVENTS[] = {{"ball.launched", BALL_LAUNCHED_EVENT},
                       {"multiball.started", MULTIBALL_STARTED_EVENT},
                       {"multiball.ended", MULTIBALL_ENDED_EVENT}};
    for (const auto& b : BALL_EVENTS) {
        if (same(text, length, b.name)) {
            out.id = b.id;
            return true;
        }
    }
    // <kind>.<name>.<event>
    const char* firstDot = firstDotOf(text, length);
    const char* lastDot = text + length;
    while (lastDot > text && *(lastDot - 1) != '.') {
        --lastDot;
    }
    if (firstDot == nullptr || lastDot - 1 <= firstDot) {
        return false;
    }
    const size_t kindLength = size_t(firstDot - text);
    const char* name = firstDot + 1;
    const size_t nameLength = size_t(lastDot - 1 - name);
    const char* what = lastDot;
    const size_t whatLength = size_t(text + length - lastDot);
    if (same(text, kindLength, "button")) {
        const uint8_t b = findButton(name, nameLength);
        if (b == UINT8_MAX || !same(what, whatLength, "pressed")) {
            return false;
        }
        out.id = buttons[b].pressed;
        return true;
    }
    if (same(text, kindLength, "mode")) {
        // A group of modes names its events as a mode does, at its first member.
        const uint8_t mode = findMode(name, nameLength);
        const uint8_t group = mode == UINT8_MAX ? findGroup(name, nameLength) : UINT8_MAX;
        const uint8_t m = mode != UINT8_MAX ? mode : group;
        if (m == UINT8_MAX) {
            return false;
        }
        const struct {
            const char* what;
            uint8_t offset;
            uint8_t groupOffset;
        } MODE_EVENT_NAMES[] = {{"completed", MODE_COMPLETED, GROUP_COMPLETED},
                                {"failed", MODE_FAILED, GROUP_FAILED},
                                {"started", MODE_STARTED, GROUP_STARTED},
                                {"ended", MODE_ENDED, GROUP_ENDED}};
        for (const auto& n : MODE_EVENT_NAMES) {
            if (same(what, whatLength, n.what)) {
                out.id =
                    EventId(modes[m].firstEvent + (mode != UINT8_MAX ? n.offset : n.groupOffset));
                return true;
            }
        }
        return false;
    }
    for (uint8_t k = 0; k < RULE_KINDS; ++k) {
        if (!same(text, kindLength, KIND_NAMES[k])) {
            continue;
        }
        const uint8_t o = findObject(RuleKind(k), name, nameLength, mode);
        if (o == UINT8_MAX) {
            return false;
        }
        for (uint8_t n = 0; n < eventsOf(RuleKind(k)); ++n) {
            if (same(what, whatLength, KIND_EVENTS[k][n])) {
                out.id = EventId(objects[o].firstEvent + n);
                return true;
            }
        }
    }
    return false;
}

bool GameInterpreter::addState(StateKind kind, uint8_t of, uint16_t& index) {
    for (uint16_t i = 0; i < stateCount; ++i) {
        if (states[i].kind == kind && states[i].of == of) {
            index = i;
            return true;
        }
    }
    if (stateCount >= STATES) {
        return false;
    }
    states[stateCount] = StateRef{kind, of};
    index = stateCount++;
    return true;
}

bool GameInterpreter::addWord(const char* text, size_t length, int32_t& index) {
    for (uint8_t i = 0; i < wordCount; ++i) {
        if (words[i].length == length && strncmp(words[i].text, text, length) == 0) {
            index = i;
            return true;
        }
    }
    if (wordCount >= WORDS || length >= NAME_BYTES) {
        return false;
    }
    words[wordCount] = Word{text, uint8_t(length)};
    index = wordCount++;
    return true;
}

bool GameInterpreter::wordText(int64_t index, char* out, size_t room) const {
    if (index < 0 || index >= wordCount || words[index].length >= room) {
        return false;
    }
    memcpy(out, words[index].text, words[index].length);
    out[words[index].length] = '\0';
    return true;
}

bool GameInterpreter::Names::option(const char* text, size_t length, NameRef& out) const {
    constexpr size_t OPTION_PREFIX = sizeof "option." - 1;
    if (length <= OPTION_PREFIX || strncmp(text, "option.", OPTION_PREFIX) != 0) {
        return false;
    }
    const char* name = text + OPTION_PREFIX;
    const size_t rest = length - OPTION_PREFIX;
    const char* dot = firstDotOf(name, rest);
    const uint8_t o = game.findOption(name, dot != nullptr ? size_t(dot - name) : rest);
    if (o == UINT8_MAX) {
        return false;
    }
    uint16_t index = 0;
    if (dot == nullptr) {
        // option.<option>: the picked choice's number.
        if (!game.addState(StateKind::OPTION_CHOICE, o, index)) {
            return false;
        }
        out = NameRef{NameRef::Kind::STATE, index, 1};
        return true;
    }
    // option.<option>.<choice>: 1 while the choice is picked.
    const GameDefinition::Option& option = game.definition.options[o];
    const char* choice = dot + 1;
    const size_t choiceLength = rest - size_t(choice - name);
    for (uint8_t c = 0; c < option.choiceCount; ++c) {
        if (same(choice, choiceLength, option.choices[c].name)) {
            if (!game.addState(StateKind::OPTION_PICKED, uint8_t(o * GameDefinition::CHOICES + c),
                               index)) {
                return false;
            }
            out = NameRef{NameRef::Kind::STATE, index, 1};
            return true;
        }
    }
    return false;
}

bool GameInterpreter::Names::name(const char* text, size_t length, NameRef& out) const {
    if (onlyOptions) {
        return option(text, length, out);
    }
    if (option(text, length, out)) {
        return true;
    }
    const uint8_t v = game.store.find(text, length);
    if (v != VariableStore::NONE) {
        out = NameRef{NameRef::Kind::VARIABLE, game.store.slot(v), game.store.size(v)};
        return true;
    }
    constexpr size_t EVENT_PREFIX = sizeof "event." - 1;
    if (length > EVENT_PREFIX && strncmp(text, "event.", EVENT_PREFIX) == 0) {
        for (uint8_t f = 0; f < FIELDS; ++f) {
            if (same(text + EVENT_PREFIX, length - EVENT_PREFIX, FIELD_NAMES[f])) {
                out = NameRef{NameRef::Kind::FIELD, f, 1};
                return true;
            }
        }
        return false;
    }
    uint16_t index = 0;
    constexpr size_t SETTING_PREFIX = sizeof "setting." - 1;
    if (length > SETTING_PREFIX && strncmp(text, "setting.", SETTING_PREFIX) == 0) {
        const uint8_t s = game.findSetting(text + SETTING_PREFIX, length - SETTING_PREFIX);
        if (s == UINT8_MAX || !game.addState(StateKind::SETTING, s, index)) {
            return false;
        }
        out = NameRef{NameRef::Kind::STATE, index, 1};
        return true;
    }
    const struct {
        const char* name;
        StateKind state;
        uint8_t of;
    } BALL_STATES[] = {{"balls.in_play", StateKind::BALLS_IN_PLAY, 0},
                       {"balls.locked", StateKind::BALLS_LOCKED, 0},
                       {"scoop.holding", StateKind::BALLS_LOCKED, 0},
                       {"ball", StateKind::BALL, 0},
                       {"players", StateKind::PLAYERS, 0},
                       {"player", StateKind::PLAYER_UP, 0},
                       {"flippers.left", StateKind::FLIPPER_HELD, 0},
                       {"flippers.right", StateKind::FLIPPER_HELD, 1}};
    // The goal's values stand only in a game that names a goal.
    const bool goalTime = same(text, length, "goal.time");
    if ((goalTime || same(text, length, "goal.reached")) && game.hasGoal()) {
        if (!game.addState(goalTime ? StateKind::GOAL_TIME : StateKind::GOAL_REACHED, 0, index)) {
            return false;
        }
        out = NameRef{NameRef::Kind::STATE, index, 1};
        return true;
    }
    for (const auto& b : BALL_STATES) {
        if (same(text, length, b.name)) {
            if (!game.addState(b.state, b.of, index)) {
                return false;
            }
            out = NameRef{NameRef::Kind::STATE, index, 1};
            return true;
        }
    }
    if (same(text, length, "music.ended")) {
        if (!game.addState(StateKind::MUSIC_ENDED, mode, index)) {
            return false;
        }
        out = NameRef{NameRef::Kind::STATE, index, 1};
        return true;
    }
    // <kind>.<name>.<state>
    const char* firstDot = firstDotOf(text, length);
    const char* lastDot = text + length;
    while (lastDot > text && *(lastDot - 1) != '.') {
        --lastDot;
    }
    if (firstDot == nullptr || lastDot - 1 <= firstDot) {
        return false;
    }
    const size_t kindLength = size_t(firstDot - text);
    const char* objectName = firstDot + 1;
    const size_t nameLength = size_t(lastDot - 1 - objectName);
    const char* what = lastDot;
    const size_t whatLength = size_t(text + length - lastDot);
    struct StateName {
        const char* kind;
        const char* what;
        StateKind state;
    };
    static constexpr StateName STATE_NAMES[] = {
        {"timer", "remaining", StateKind::TIMER_REMAINING},
        {"timer", "running", StateKind::TIMER_RUNNING},
        {"counter", "count", StateKind::COUNTER_COUNT},
        {"counter", "finished", StateKind::COUNTER_FINISHED},
        {"accrual", "collected", StateKind::ACCRUAL_COLLECTED},
        {"accrual", "finished", StateKind::ACCRUAL_FINISHED},
        {"sequence", "length", StateKind::SEQUENCE_LENGTH},
        {"sequence", "finished", StateKind::SEQUENCE_FINISHED},
        {"combo", "count", StateKind::SEQUENCE_LENGTH},
        {"shot", "lit", StateKind::SHOT_LIT},
        {"shot", "ago", StateKind::SHOT_AGO},
        {"group", "lit", StateKind::GROUP_LIT},
        {"awards", "next", StateKind::AWARDS_NEXT},
        {"choice", "open", StateKind::CHOICE_OPEN},
        {"mode", "running", StateKind::MODE_RUNNING},
        {"mode", "played", StateKind::MODE_PLAYED},
        {"mode", "completed", StateKind::MODE_COMPLETED},
    };
    for (const StateName& s : STATE_NAMES) {
        if (!same(text, kindLength, s.kind) || !same(what, whatLength, s.what)) {
            continue;
        }
        uint8_t of = UINT8_MAX;
        if (strcmp(s.kind, "mode") == 0) {
            of = game.findMode(objectName, nameLength);
        } else {
            for (uint8_t k = 0; k < RULE_KINDS; ++k) {
                if (strcmp(s.kind, KIND_NAMES[k]) == 0) {
                    of = game.findObject(RuleKind(k), objectName, nameLength, mode);
                }
            }
        }
        if (of == UINT8_MAX || !game.addState(s.state, of, index)) {
            return false;
        }
        out = NameRef{NameRef::Kind::STATE, index, 1};
        return true;
    }
    return false;
}

bool GameInterpreter::Names::call(const char* function, size_t functionLength, const char* argument,
                                  size_t argumentLength, uint16_t& state) const {
    const bool completed = same(function, functionLength, "completed");
    if (!completed && !same(function, functionLength, "running")) {
        return false;
    }
    const uint8_t m = game.findGroup(argument, argumentLength);
    return m != UINT8_MAX &&
           game.addState(completed ? StateKind::GROUP_COMPLETED : StateKind::GROUP_RUNNING, m,
                         state);
}

bool GameInterpreter::Names::command(const char* text, size_t length, CommandSpec& out) const {
    for (const CommandName& c : COMMANDS) {
        if (same(text, length, c.name)) {
            out = CommandSpec{c.id, c.arguments};
            return true;
        }
    }
    return false;
}

bool GameInterpreter::Names::word(uint8_t command, uint8_t position, const char* text,
                                  size_t length, int32_t& out) const {
    // The object a command names, as the place of a timer, a shot, a group or a list.
    auto object = [&](RuleKind kind) {
        const uint8_t o = game.findObject(kind, text, length, mode);
        out = o;
        return o != UINT8_MAX;
    };
    if (position == 1) {
        return colorOf(text, length, command == LAMP, out);
    }
    // A light takes the words of its style and its period after its color.
    if (position >= 2 && (command == LIGHT || command == LIGHT_RANDOM)) {
        for (const auto& s : STYLE_NAMES) {
            if (same(text, length, s.name)) {
                out = STYLE_WORD + s.bit;
                return true;
            }
        }
        uint32_t ms = 0;
        if (readPeriod(text, length, ms)) {
            out = PERIOD_WORD + int32_t(ms);
            return true;
        }
        return false;
    }
    switch (command) {
    case START:
    case STOP:
    case COMPLETE: {
        const uint8_t m = game.findMode(text, length);
        out = m;
        if (m != UINT8_MAX) {
            return !game.modes[m].base;
        }
        // start also takes a group of modes, of which the value after it picks one.
        for (uint8_t g = 0; command == START && g < game.modeCount; ++g) {
            if (game.modes[g].group != nullptr && same(text, length, game.modes[g].group)) {
                out = GROUP_WORD + g;
                return true;
            }
        }
        return false;
    }
    case SOUND:
    case MUSIC:
        return game.addWord(text, length, out);
    case LAMP: {
        char name[NAME_BYTES];
        if (length >= sizeof name) {
            return false;
        }
        memcpy(name, text, length);
        name[length] = '\0';
        uint8_t target = 0;
        if (!game.findLamp(name, target) || !game.addWord(text, length, out)) {
            return false;
        }
        out = int32_t(uint32_t(out) | (uint32_t(target) << TARGET_SHIFT));
        return true;
    }
    case LIGHT:
    case UNLIGHT:
        return object(RuleKind::SHOT) || object(RuleKind::GROUP);
    case LIGHT_RANDOM:
    case ROVE:
        return object(RuleKind::GROUP);
    case TIMER_START:
    case TIMER_STOP:
    case TIMER_PAUSE:
    case TIMER_RESUME:
    case TIMER_RESTART:
    case TIMER_ADD:
        if (object(RuleKind::TIMER)) {
            return true;
        }
        // A group of modes names the time limit of its member that runs.
        for (uint8_t g = 0; g < game.modeCount; ++g) {
            if (game.modes[g].group != nullptr && same(text, length, game.modes[g].group)) {
                out = GROUP_WORD + g;
                return true;
            }
        }
        return false;
    case AWARD:
    case AWARD_SKIP:
        return object(RuleKind::AWARDS);
    case ADVANCE:
        return object(RuleKind::COUNTER) || object(RuleKind::ACCRUAL);
    case RESET: {
        if (object(RuleKind::COUNTER) || object(RuleKind::ACCRUAL) || object(RuleKind::SEQUENCE)) {
            return true;
        }
        // A variable returns to its start values.
        const uint8_t v = game.store.find(text, length);
        out = VARIABLE_WORD + v;
        return v != VariableStore::NONE;
    }
    case HURRY_START:
    case HURRY_STOP:
        return object(RuleKind::HURRY);
    case RAISE: {
        const uint8_t r = game.findRaised(text, length);
        out = r;
        return r != UINT8_MAX;
    }
    default:
        return false;
    }
}

// --- Running the rules ----------------------------------------------------------------------

FASTRUN void GameInterpreter::Target::handle(const RuleEvent& e) {
    game.handle(e);
}

FASTRUN void GameInterpreter::handle(const RuleEvent& e) {
    if (e.id == NO_EVENT) {
        return;
    }
    if (watcher != nullptr) {
        watcher->took(e);
    }
    fields[0] = e.source;
    fields[1] = e.value;
    fields[2] = int32_t(uint32_t(e.value) & TOUCH_X_MASK);
    fields[3] = int32_t(uint32_t(e.value) >> TOUCH_Y_SHIFT);
    // The shots and groups of the game take every event before the modes.
    const uint8_t game = slotOf(GameDefinition::GAME);
    for (uint8_t k = slotObjects[game]; k < slotObjects[game + 1]; ++k) {
        Object& o = objects[objectOrder[k]];
        if (o.heard.has(e.id)) {
            o.rule->event(e);
        }
    }
    for (uint8_t m = 0; m < modeCount; ++m) {
        if (e.id == timedOut[m]) {
            stopMode(m, InterpretedMode::Outcome::FAILED);
        }
    }
    stack.walk([&](Mode& m) { return handleIn(modes[static_cast<InterpretedMode&>(m).index], e); });
    for (uint8_t m = 0; m < modeCount; ++m) {
        if (!stopHeard[m].has(e.id)) {
            continue;
        }
        for (uint8_t k = 0; k < modes[m].stopCount; ++k) {
            if (modes[m].stopOn[k].matches(e) &&
                (modes[m].stopWhen[k] == UINT16_MAX || holds(modes[m].stopWhen[k], m))) {
                stopMode(m, InterpretedMode::Outcome::FAILED);
            }
        }
    }
    // No mode starts on an event while the bonus mode runs, since no ball is in play.
    if (phase == Phase::PLAY && !betweenBalls) {
        const uint8_t player = store.player();
        for (uint8_t m = 0; m < modeCount; ++m) {
            if (!startHeard[m].has(e.id)) {
                continue;
            }
            ModeRun& run = modes[m];
            if (run.base || stack.running(run.mode) || (run.once && run.played[player] > 0)) {
                continue;
            }
            for (uint8_t k = 0; k < run.startCount; ++k) {
                if (run.startOn[k].matches(e) &&
                    (run.startWhen[k] == UINT16_MAX || holds(run.startWhen[k], m))) {
                    startMode(m);
                    break;
                }
            }
        }
    }
    settle();
}

FASTRUN bool GameInterpreter::handleIn(ModeRun& run, const RuleEvent& e) {
    const uint8_t m = run.mode.index;
    // An event of a mode's light, such as a collection, reaches that mode alone.
    if (e.layer != NO_LAYER && e.layer != m) {
        return false;
    }
    const uint8_t slot = slotOf(m);
    for (uint8_t k = slotObjects[slot]; k < slotObjects[slot + 1]; ++k) {
        const uint8_t i = objectOrder[k];
        if (!objects[i].heard.has(e.id)) {
            continue;
        }
        // A target from an expression follows the variables it reads up to each count.
        if (objects[i].kind == RuleKind::COUNTER && objects[i].line != UINT16_MAX) {
            const int64_t target = evaluate(objects[i].line, m);
            static_cast<Counter*>(objects[i].rule)
                ->setTarget(target > INT32_MAX ? INT32_MAX : int32_t(target));
        }
        objects[i].rule->event(e);
    }
    bool took = false;
    if (!slotHeard[slot].has(e.id)) {
        return false;
    }
    for (uint16_t k = slotHandlers[slot]; k < slotHandlers[slot + 1]; ++k) {
        const uint16_t h = handlerOrder[k];
        if (handlers[h].match.matches(e) &&
            (handlers[h].when == UINT16_MAX || holds(handlers[h].when, m)) &&
            (handlers[h].also == UINT16_MAX || holds(handlers[h].also, m))) {
            runHandler(h);
            took = took || handlers[h].take;
        }
    }
    return took;
}

FASTRUN void GameInterpreter::runHandler(uint16_t handler) {
    const Handler& h = handlers[handler];
    if (watcher != nullptr) {
        watcher->ran(handler);
    }
    if (h.afterUs == 0) {
        runLines(h.first, h.count, h.mode);
        return;
    }
    for (uint8_t slot = 0; slot < PENDING; ++slot) {
        if (later[slot].used) {
            continue;
        }
        if (!scheduler.start(delays, slot, scheduler.time() + h.afterUs)) {
            break;
        }
        later[slot].used = true;
        later[slot].handler = handler;
        memcpy(later[slot].fields, fields, sizeof fields);
        return;
    }
    DEBUG_LOG("GameInterpreter: no room for delayed lines, %u wait\n", unsigned(PENDING));
}

FASTRUN void GameInterpreter::Delays::fired(uint8_t tag, uint32_t time) {
    (void)time;
    Later& l = game.later[tag];
    if (!l.used) {
        return;
    }
    l.used = false;
    memcpy(game.fields, l.fields, sizeof game.fields);
    const Handler& h = game.handlers[l.handler];
    game.runLines(h.first, h.count, h.mode);
    game.settle();
}

FASTRUN void GameInterpreter::runLines(uint16_t firstLine, uint8_t count, uint8_t mode) {
    const uint8_t before = lineMode;
    lineMode = mode;
    // The bonus counts what the ball collected, which its multipliers already multiplied.
    store.multiplying(mode >= modeCount || !modes[mode].bonus);
    ExpressionContext ctx{store, fields, FIELDS, &runner, &runner};
    for (uint8_t i = 0; i < count; ++i) {
        runExpression(code + lines[firstLine + i], ctx);
    }
    store.multiplying(before >= modeCount || !modes[before].bonus);
    lineMode = before;
}

FASTRUN bool GameInterpreter::Conditions::holds(uint16_t condition) {
    return game.holds(condition, game.lineMode);
}

FASTRUN bool GameInterpreter::holds(uint16_t at, uint8_t mode) {
    return evaluate(at, mode) != 0;
}

FASTRUN int64_t GameInterpreter::evaluate(uint16_t at, uint8_t mode) {
    const uint8_t before = lineMode;
    lineMode = mode;
    ExpressionContext ctx{store, fields, FIELDS, &runner, &runner};
    const int64_t result = runExpression(code + at, ctx);
    lineMode = before;
    return result;
}

FASTRUN void GameInterpreter::settle() {
    for (uint8_t m = 0; m < modeCount; ++m) {
        ModeRun& run = modes[m];
        if (run.doneWhen != UINT16_MAX && run.mode.outcome == InterpretedMode::Outcome::NONE &&
            stack.running(run.mode) && holds(run.doneWhen, m)) {
            run.mode.outcome = InterpretedMode::Outcome::COMPLETED;
        }
    }
    stack.sweep();
    lampsDue = true;
}

FASTRUN void GameInterpreter::followLamps() {
    lampsDue = false;
    for (uint8_t i = 0; i < definition.lampCount; ++i) {
        if (lampFirst[i]) {
            followLamp(i);
        }
    }
}

FASTRUN void GameInterpreter::followLamp(uint8_t lamp) {
    if (lamp >= definition.lampCount) {
        return;
    }
    const GameDefinition::ModeLamp& first = definition.lamps[lamp];
    const uint8_t m = first.mode;
    if (m >= modeCount || !stack.running(modes[m].mode)) {
        return;
    }
    // The first entry of the chain whose condition holds lights the lamp.
    uint8_t shown = UINT8_MAX;
    for (uint8_t i = lamp; i != UINT8_MAX && shown == UINT8_MAX; i = lampNext[i]) {
        if (lampWhen[i] == UINT16_MAX || holds(lampWhen[i], m)) {
            shown = i;
        }
    }
    if (shown == lampShown[lamp]) {
        return;
    }
    lampShown[lamp] = shown;
    if (shown != UINT8_MAX) {
        paintModeLamp(shown, modes[m].mode.layer());
    } else {
        paintLamp(first.lamp, lampTarget[lamp], modes[m].mode.layer(), OFF_COLOR);
    }
}

void GameInterpreter::journalBall() {
    if (machine->journal != nullptr) {
        machine->journal->ballStarted(store.player(), ball);
    }
}

void GameInterpreter::flush() {
    scheduler.deliver(RuleEvent{nowUs(), NO_EVENT, 0, 0});
}

void GameInterpreter::startMode(uint8_t mode) {
    if (phase == Phase::STOPPED || mode >= modeCount) {
        return;
    }
    const ModeRun& run = modes[mode];
    if (stack.running(run.mode)) {
        return;
    }
    if (run.once && run.played[store.player()] > 0) {
        DEBUG_LOG("GameInterpreter: mode %s runs once a game and has run\n", run.name);
        return;
    }
    for (uint8_t m = 0; m < modeCount && run.group != nullptr; ++m) {
        if (m != mode && modes[m].group != nullptr && strcmp(modes[m].group, run.group) == 0 &&
            stack.running(modes[m].mode)) {
            DEBUG_LOG("GameInterpreter: mode %s waits, %s of its group runs\n", run.name,
                      modes[m].name);
            return;
        }
    }
    stack.start(modes[mode].mode, *machine);
}

void GameInterpreter::startTimer(uint8_t object, bool restart) {
    if (object >= objectCount) {
        return;
    }
    const Object& o = objects[object];
    GameTimer* timer = static_cast<GameTimer*>(o.rule);
    if (o.msLine == UINT16_MAX) {
        if (restart) {
            timer->restart();
        } else {
            timer->start();
        }
        return;
    }
    const int64_t ms = evaluate(o.msLine, o.mode);
    const uint32_t span =
        ms < 0 ? 0 : (ms > GameTimer::SPAN_MAX_MS ? GameTimer::SPAN_MAX_MS : uint32_t(ms));
    if (restart) {
        timer->restart(span);
    } else {
        timer->start(span);
    }
}

void GameInterpreter::startHurry(uint8_t object, const int64_t* from) {
    // A hurry-up's object stands at the place of its entry of the definition.
    if (object >= definition.objectCount || objects[object].kind != RuleKind::HURRY) {
        return;
    }
    const Object& o = objects[object];
    const GameDefinition::Object& d = definition.objects[object];
    const int64_t start = from != nullptr        ? *from
                          : o.line != UINT16_MAX ? evaluate(o.line, o.mode)
                                                 : d.from;
    const int64_t end = o.toLine != UINT16_MAX ? evaluate(o.toLine, o.mode) : d.to;
    int64_t span = o.msLine != UINT16_MAX ? evaluate(o.msLine, o.mode) : int64_t(d.ms);
    span = span < 0 ? 0 : (span > HurryUp::SPAN_MAX_MS ? HurryUp::SPAN_MAX_MS : span);
    static_cast<HurryUp*>(o.rule)->start(start, end, uint32_t(span));
}

uint8_t GameInterpreter::timerOf(int64_t word) const {
    if (word < GROUP_WORD) {
        return word >= 0 && word < objectCount ? uint8_t(word) : UINT8_MAX;
    }
    const uint8_t member = uint8_t(word - GROUP_WORD);
    for (uint8_t m = 0; m < modeCount; ++m) {
        if (modes[m].group != nullptr && strcmp(modes[m].group, modes[member].group) == 0 &&
            stack.running(modes[m].mode)) {
            return modes[m].timeout;
        }
    }
    return UINT8_MAX;
}

uint8_t GameInterpreter::leaderOf(uint8_t mode) const {
    const char* group = modes[mode].group;
    if (group == nullptr) {
        return UINT8_MAX;
    }
    for (uint8_t m = 0; m < modeCount; ++m) {
        if (modes[m].group != nullptr && strcmp(modes[m].group, group) == 0) {
            return m;
        }
    }
    return UINT8_MAX;
}

uint8_t GameInterpreter::placeInGroup(uint8_t mode) const {
    uint8_t before = 0;
    for (uint8_t k = 0; k < modeCount; ++k) {
        if (modes[k].group != nullptr && strcmp(modes[k].group, modes[mode].group) == 0 &&
            strcmp(modes[k].name, modes[mode].name) < 0) {
            ++before;
        }
    }
    return before;
}

uint8_t GameInterpreter::findGroup(const char* name, size_t length) const {
    for (uint8_t m = 0; m < modeCount; ++m) {
        if (modes[m].group != nullptr && same(name, length, modes[m].group)) {
            return m;
        }
    }
    return UINT8_MAX;
}

void GameInterpreter::startInGroup(uint8_t member, int64_t place) {
    const char* group = modes[member].group;
    // The member at the place is the one with that many names of the group before its own.
    for (uint8_t m = 0; m < modeCount && place >= 0; ++m) {
        if (modes[m].group == nullptr || strcmp(modes[m].group, group) != 0) {
            continue;
        }
        int64_t before = 0;
        for (uint8_t k = 0; k < modeCount; ++k) {
            if (modes[k].group != nullptr && strcmp(modes[k].group, group) == 0 &&
                strcmp(modes[k].name, modes[m].name) < 0) {
                ++before;
            }
        }
        if (before == place) {
            startMode(m);
            return;
        }
    }
}

void GameInterpreter::stopMode(uint8_t mode, InterpretedMode::Outcome outcome) {
    ModeRun& run = modes[mode];
    if (!stack.running(run.mode)) {
        return;
    }
    if (run.mode.outcome == InterpretedMode::Outcome::NONE) {
        run.mode.outcome = outcome;
    }
    stack.stop(run.mode);
}

void GameInterpreter::modeStarted(InterpretedMode& mode) {
    ModeRun& run = modes[mode.index];
    mode.outcome = InterpretedMode::Outcome::NONE;
    ++run.played[store.player()];
    if (machine->journal != nullptr && !run.base) {
        machine->journal->modeChanged(run.name, GameJournal::ModeOutcome::STARTED);
    }
    for (uint8_t i = 0; i < objectCount; ++i) {
        if (objects[i].mode != mode.index) {
            continue;
        }
        objects[i].rule->reset();
        if (objects[i].kind == RuleKind::HURRY) {
            startHurry(i, nullptr);
        }
        if (objects[i].kind == RuleKind::CHOICE) {
            static_cast<Choice*>(objects[i].rule)->open();
        }
    }
    if (run.timeout != UINT8_MAX) {
        GameTimer* limit = static_cast<GameTimer*>(objects[run.timeout].rule);
        if (run.timeoutLine == UINT16_MAX) {
            limit->start();
        } else {
            const int64_t ms = evaluate(run.timeoutLine, mode.index);
            limit->start(
                ms < 0 ? 0 : (ms > GameTimer::SPAN_MAX_MS ? GameTimer::SPAN_MAX_MS : uint32_t(ms)));
        }
    }
    for (uint8_t i = 0; i < definition.lampCount; ++i) {
        if (definition.lamps[i].mode != mode.index || !lampFirst[i]) {
            continue;
        }
        lampShown[i] = UINT8_MAX;
        followLamp(i);
    }
    if (run.slide != nullptr && stageParent == nullptr) {
        // The slide builds over the passes that follow, so the event keeps its budget.
        run.slideDue = true;
        slidesDue = true;
    } else if (run.slide != nullptr) {
        buildSlide(run);
    }
    // The light show plays over the mode's lamps, on the same layer.
    ShowPlayer* show = lightsOf(mode.index);
    if (show != nullptr) {
        show->start(mode.layer(), millis());
    }
    scheduler.raise(EventId(run.firstEvent + MODE_STARTED));
    const uint8_t lead = leaderOf(mode.index);
    if (lead != UINT8_MAX) {
        scheduler.raise(EventId(modes[lead].firstEvent + GROUP_STARTED), 0,
                        placeInGroup(mode.index));
    }
}

ShowPlayer* GameInterpreter::lightsOf(uint8_t mode) const {
    if (definition.modes[mode].lights == nullptr || machine->lights == nullptr) {
        return nullptr;
    }
    return machine->lights->find(id(), definition.modes[mode].name);
}

void GameInterpreter::buildSlide(ModeRun& run) {
    if (!startSlide(run, false)) {
        return;
    }
    building = run.mode.index;
    slideBuild.step(SlideBuild::WHOLE);
    building = GameDefinition::GAME;
    finishSlide(run);
}

bool GameInterpreter::startSlide(ModeRun& run, bool hidden) {
    cancelSlide();
    char path[NAME_BYTES];
    snprintf(path, sizeof path, "%s/%s", id(), run.slide);
    const SlideLayout* layout = machine->slides.find(path);
    lv_obj_t* parent = slideParent(run);
    if (layout == nullptr || parent == nullptr) {
        return false;
    }
    if (hidden) {
        // A slide shows once every widget stands, so a frame drawn between two steps shows none.
        // LVGL skips a hidden object when it marks the area a new widget takes for drawing.
        machine->screen.hold(run.mode.layer(), true);
    }
    building = run.mode.index;
    slideBuild.start(run.mode.slide, parent, *layout, values);
    building = GameDefinition::GAME;
    stepping = run.mode.index;
    steppingHidden = hidden;
    steppingParent = parent;
    steppingLayout = layout;
    return true;
}

void GameInterpreter::finishSlide(ModeRun& run) {
    const SlideLayout* layout = steppingLayout;
    lv_obj_t* film = filmViewport;
    cancelSlide();
    strip.attach(run.mode.slide, *this);
    // The video player plays only on the slide that shows, which a held slide does from here on.
    if (film != nullptr && !machine->videoPlayer.play(film, filmName, filmLoop, false)) {
        DEBUG_LOG("GameInterpreter: the video %s of mode %s does not play\n", filmName,
                  definition.modes[run.mode.index].name);
    }
    for (uint16_t i = 0; layout != nullptr && i < layout->size(); ++i) {
        const SlideWidget& w = (*layout)[i];
        const uint8_t b =
            w.kind == WidgetKind::BUTTON ? findButton(w.name, strlen(w.name)) : UINT8_MAX;
        lv_obj_t* object = run.mode.slide.object(i);
        if (b != UINT8_MAX && object != nullptr) {
            lv_obj_add_event_cb(object, buttonClicked, LV_EVENT_CLICKED, &buttons[b]);
            FlipperFocus::offer(object);
        }
    }
}

void GameInterpreter::buttonClicked(lv_event_t* e) {
    lv_async_call(buttonLater, lv_event_get_user_data(e));
}

void GameInterpreter::buttonLater(void* button) {
    const Button* b = static_cast<const Button*>(button);
    b->game->pressButton(b->index);
}

bool GameInterpreter::press(const char* button) {
    const uint8_t b = findButton(button, strlen(button));
    if (b == UINT8_MAX || phase == Phase::STOPPED || !sound) {
        DEBUG_LOG("GameInterpreter::press: no button \"%s\" of a running game\n", button);
        return false;
    }
    pressButton(b);
    return true;
}

void GameInterpreter::pressButton(uint8_t button) {
    if (phase == Phase::STOPPED || !sound) {
        return;
    }
    scheduler.raise(buttons[button].pressed);
    for (uint8_t i = 0; i < objectCount; ++i) {
        const Object& o = objects[i];
        if (o.kind != RuleKind::CHOICE || o.mode >= modeCount ||
            !stack.running(modes[o.mode].mode)) {
            continue;
        }
        Choice* choice = static_cast<Choice*>(o.rule);
        for (uint8_t k = 0; k < o.optionCount && choice->waiting(); ++k) {
            const Option& option = choiceOptions[o.firstOption + k];
            if (option.button == button && shows(option, o.mode)) {
                choice->pick(k);
            }
        }
    }
    flush();
    advance(nowUs());
}

bool GameInterpreter::shows(const Option& option, uint8_t mode) {
    return option.when == UINT16_MAX || holds(option.when, mode);
}

bool GameInterpreter::choosing() const {
    for (uint8_t i = 0; i < objectCount; ++i) {
        const Object& o = objects[i];
        if (o.kind == RuleKind::CHOICE && o.mode < modeCount && stack.running(modes[o.mode].mode) &&
            static_cast<const Choice*>(o.rule)->waiting()) {
            return true;
        }
    }
    return false;
}

void GameInterpreter::modeStopped(InterpretedMode& mode) {
    ModeRun& run = modes[mode.index];
    for (uint8_t slot = 0; slot < PENDING; ++slot) {
        if (later[slot].used && handlers[later[slot].handler].mode == mode.index) {
            later[slot].used = false;
            scheduler.cancel(delays, slot);
        }
    }
    for (uint8_t i = 0; i < objectCount; ++i) {
        if (objects[i].mode == mode.index) {
            if (objects[i].kind == RuleKind::HURRY) {
                static_cast<HurryUp*>(objects[i].rule)->stop();
            }
            objects[i].rule->reset();
        } else if (objects[i].kind == RuleKind::SHOT) {
            static_cast<Shot*>(objects[i].rule)->release(mode.index);
        }
    }
    ShowPlayer* show = lightsOf(mode.index);
    if (show != nullptr) {
        show->stop();
    }
    // The stack deletes the slide's objects after this call.
    if (stepping == mode.index) {
        cancelSlide();
    }
    run.slideDue = false;
    mode.slide.forget();
    const bool completed = mode.outcome == InterpretedMode::Outcome::COMPLETED;
    mode.outcome = InterpretedMode::Outcome::NONE;
    if (machine->journal != nullptr && !run.base) {
        machine->journal->modeChanged(run.name, completed ? GameJournal::ModeOutcome::COMPLETED
                                                          : GameJournal::ModeOutcome::FAILED);
    }
    if (completed) {
        ++run.completed[store.player()];
    }
    scheduler.raise(EventId(run.firstEvent + (completed ? MODE_COMPLETED : MODE_FAILED)));
    scheduler.raise(EventId(run.firstEvent + MODE_ENDED), completed ? 1 : 0);
    // The group's events carry the member's place, as start <group> <place> names it.
    const uint8_t lead = leaderOf(mode.index);
    if (lead != UINT8_MAX) {
        const EventId group = modes[lead].firstEvent;
        const uint8_t place = placeInGroup(mode.index);
        scheduler.raise(EventId(group + (completed ? GROUP_COMPLETED : GROUP_FAILED)), 0, place);
        scheduler.raise(EventId(group + GROUP_ENDED), completed ? 1 : 0, place);
    }
}

Layer GameInterpreter::layerOfKey(uint8_t key) const {
    if (key < modeCount && stack.running(modes[key].mode)) {
        return modes[key].mode.layer();
    }
    return modes[baseMode].mode.layer();
}

FASTRUN void GameInterpreter::paintLamp(const char* name, uint8_t target, Layer layer,
                                        int32_t color, uint8_t effect, uint32_t periodMs) {
    const uint32_t period =
        periodMs == 0 ? LAMP_PERIOD_MS : (periodMs > UINT16_MAX ? UINT16_MAX : periodMs);
    const auto halfMs = uint16_t(period / 2);
    auto show = [&](auto& lamps) {
        if (color == OFF_COLOR) {
            lamps.clear();
        } else if (effect == Shot::BLINK) {
            lamps.blink(PAINTS[color], halfMs, halfMs, Off::THROUGH);
        } else if ((effect & Shot::PULSE) != 0) {
            lamps.pulse(PAINTS[color], paintOf(LampColor::OFF), uint16_t(period));
        } else {
            lamps.set(PAINTS[color]);
        }
    };
    ::Lamps& all = machine->lamps;
    if (target >= STRIP_TARGET) {
        LampGroups groups = all.groups(layer);
        show(stripOf(groups, uint8_t(target - STRIP_TARGET)));
        return;
    }
    if (target == GROUP_TARGET) {
        LampRange range = all.range(name, layer);
        show(range);
        return;
    }
    Lamp lamp = all.lamp(name, layer);
    show(lamp);
}

FASTRUN void GameInterpreter::paintModeLamp(uint8_t lamp, Layer layer) {
    const GameDefinition::ModeLamp& l = definition.lamps[lamp];
    const uint32_t periodMs =
        l.periodMs == 0 ? LAMP_PERIOD_MS : (l.periodMs > UINT16_MAX ? UINT16_MAX : l.periodMs);
    const uint16_t halfMs = uint16_t(periodMs / 2);
    const Paint first = paintOf(l.color);
    const Paint second = paintOf(l.with);
    auto show = [&](auto& lamps) {
        switch (l.effect) {
        case LampEffect::BLINK:
            if (!l.paired || l.with == LampColor::OFF) {
                lamps.blink(first, halfMs, halfMs, l.paired ? Off::DARK : Off::THROUGH);
            } else {
                lamps.alternate(first, second, halfMs, halfMs);
            }
            break;
        case LampEffect::PULSE:
            lamps.pulse(first, second, uint16_t(periodMs));
            break;
        default:
            lamps.set(first);
            break;
        }
    };
    ::Lamps& all = machine->lamps;
    if (lampTarget[lamp] >= STRIP_TARGET) {
        LampGroups groups = all.groups(layer);
        show(stripOf(groups, uint8_t(lampTarget[lamp] - STRIP_TARGET)));
    } else if (lampTarget[lamp] == GROUP_TARGET) {
        LampRange range = all.range(l.lamp, layer);
        show(range);
    } else {
        Lamp one = all.lamp(l.lamp, layer);
        show(one);
    }
}

FASTRUN void GameInterpreter::ShotLamps::changed(const Shot& shot) {
    for (uint8_t i = 0; i < game.objectCount; ++i) {
        Object& o = game.objects[i];
        if (o.rule != &shot || o.lamp == nullptr) {
            continue;
        }
        for (uint8_t k = 0; k < o.paintedCount; ++k) {
            game.paintLamp(o.lamp, o.lampTarget, o.painted[k], OFF_COLOR);
        }
        // Each layer lights the lamp on its layer, so the lamps show the top one.
        const Shot::Marks& marks = shot.marks();
        o.paintedCount = marks.count;
        for (uint8_t k = 0; k < marks.count; ++k) {
            const Shot::Mark& m = marks.marks[k];
            // A mark names its mode by the mode's index, and the lamps take the mode's layer.
            o.painted[k] = Layer{game.layerOfKey(m.key).key, m.priority};
            game.paintLamp(o.lamp, o.lampTarget, o.painted[k], m.color < COLOR_COUNT ? m.color : 0,
                           uint8_t(m.style & Shot::EFFECTS),
                           m.periodMs != 0 ? m.periodMs : game.definition.objects[i].ms);
        }
        return;
    }
}

FASTRUN int64_t GameInterpreter::Runner::state(uint16_t index) const {
    if (index >= game.stateCount) {
        return 0;
    }
    const StateRef s = game.states[index];
    const uint8_t player = game.store.player();
    // A shot's light counts for the mode whose line asks, the base mode for the game's.
    const uint8_t lightsOf = game.lineMode == GameDefinition::GAME ? game.baseMode : game.lineMode;
    switch (s.kind) {
    case StateKind::MODE_RUNNING:
        return game.stack.running(game.modes[s.of].mode) ? 1 : 0;
    case StateKind::SETTING:
        return game.settings[s.of];
    case StateKind::BALLS_IN_PLAY:
        return game.inPlay;
    case StateKind::BALLS_LOCKED:
        return game.machine->scoop != nullptr && game.machine->scoop->holding() ? 1 : 0;
    case StateKind::BALL:
        return game.ball;
    case StateKind::PLAYERS:
        return game.playerCount;
    case StateKind::PLAYER_UP:
        return player + 1;
    case StateKind::FLIPPER_HELD:
        return game.flipperHeld[s.of] ? 1 : 0;
    case StateKind::OPTION_PICKED:
        return game.picks[s.of / GameDefinition::CHOICES] == s.of % GameDefinition::CHOICES ? 1 : 0;
    case StateKind::OPTION_CHOICE:
        return game.picks[s.of];
    case StateKind::GOAL_TIME:
        // The rules read the clock at the time of the event in hand, as a replay does.
        return game.clockMs(player, game.scheduler.time());
    case StateKind::GOAL_REACHED:
        return player < VariableStore::PLAYERS && game.goalReached[player] ? 1 : 0;
    case StateKind::MODE_PLAYED:
        return game.modes[s.of].played[player];
    case StateKind::MODE_COMPLETED:
        return game.modes[s.of].completed[player];
    case StateKind::MUSIC_ENDED: {
        const uint8_t m = s.of == GameDefinition::GAME ? game.baseMode : s.of;
        return game.machine->sounds.musicEnded(game.modes[m].mode.layer()) ? 1 : 0;
    }
    case StateKind::GROUP_RUNNING: {
        const char* group = game.modes[s.of].group;
        for (uint8_t m = 0; m < game.modeCount; ++m) {
            const ModeRun& run = game.modes[m];
            if (run.group != nullptr && strcmp(run.group, group) == 0 &&
                game.stack.running(run.mode)) {
                return 1;
            }
        }
        return 0;
    }
    case StateKind::GROUP_COMPLETED: {
        int64_t n = 0;
        const char* group = game.modes[s.of].group;
        for (uint8_t m = 0; m < game.modeCount; ++m) {
            const ModeRun& run = game.modes[m];
            if (run.group != nullptr && strcmp(run.group, group) == 0 &&
                run.completed[player] > 0) {
                ++n;
            }
        }
        return n;
    }
    default:
        break;
    }
    // Every other state reads an object of the rules.
    Rule* rule = s.of < game.objectCount ? game.objects[s.of].rule : nullptr;
    if (rule == nullptr) {
        return 0;
    }
    switch (s.kind) {
    case StateKind::TIMER_REMAINING:
        return static_cast<GameTimer*>(rule)->remainingMs();
    case StateKind::TIMER_RUNNING:
        return static_cast<GameTimer*>(rule)->running() ? 1 : 0;
    case StateKind::COUNTER_COUNT:
        return static_cast<Counter*>(rule)->value();
    case StateKind::ACCRUAL_COLLECTED:
        return static_cast<Accrual*>(rule)->collected();
    case StateKind::COUNTER_FINISHED:
        return static_cast<Counter*>(rule)->counting() ? 0 : 1;
    case StateKind::ACCRUAL_FINISHED:
        return static_cast<Accrual*>(rule)->collecting() ? 0 : 1;
    case StateKind::SEQUENCE_FINISHED:
        return static_cast<Sequence*>(rule)->following() ? 0 : 1;
    case StateKind::SEQUENCE_LENGTH:
        return static_cast<Sequence*>(rule)->length();
    case StateKind::SHOT_LIT:
        return static_cast<Shot*>(rule)->litBy(lightsOf) ? 1 : 0;
    case StateKind::SHOT_AGO:
        return static_cast<Shot*>(rule)->agoMs();
    case StateKind::GROUP_LIT:
        return static_cast<ShotGroup*>(rule)->litCount(lightsOf);
    case StateKind::AWARDS_NEXT:
        return static_cast<AwardList*>(rule)->upcoming();
    case StateKind::CHOICE_OPEN:
        return static_cast<Choice*>(rule)->waiting() ? 1 : 0;
    default:
        return 0;
    }
}

FASTRUN void GameInterpreter::Runner::run(uint8_t command, const int64_t* arguments,
                                          uint8_t count) {
    GameInterpreter& g = game;
    const uint8_t mode = g.lineMode == GameDefinition::GAME ? g.baseMode : g.lineMode;
    const Layer layer = g.modes[mode].mode.layer();
    const int64_t a = count > 0 ? arguments[0] : 0;
    // A color word gives its place among the colors, off -1. A value is held to the same range.
    const int64_t colorValue = count > 1 ? arguments[1] : int64_t(Shot::DEFAULT_COLOR);
    const auto color = int32_t(colorValue < OFF_COLOR     ? OFF_COLOR
                               : colorValue > COLOR_COUNT ? COLOR_COUNT
                                                          : colorValue);
    char name[NAME_BYTES];
    switch (Command(command)) {
    case START:
        if (a >= GROUP_WORD) {
            g.startInGroup(uint8_t(a - GROUP_WORD), count > 1 ? arguments[1] : -1);
        } else {
            g.startMode(uint8_t(a));
        }
        return;
    case STOP:
        g.stopMode(count > 0 ? uint8_t(a) : mode, InterpretedMode::Outcome::FAILED);
        return;
    case COMPLETE:
        g.stopMode(count > 0 ? uint8_t(a) : mode, InterpretedMode::Outcome::COMPLETED);
        return;
    case SOUND:
        if (g.wordText(a, name, sizeof name)) {
            g.machine->sounds.play(name);
        }
        return;
    case MUSIC:
        if (g.wordText(a, name, sizeof name)) {
            g.machine->sounds.music(layer, name, count > 1 && arguments[1] != 0);
        }
        return;
    case LAMP: {
        const uint32_t word = uint32_t(a);
        // A color from a value counts from white at 0, and a value below 0 darkens the lamp.
        const int32_t lampColor =
            color < 0 ? OFF_COLOR : (color >= COLOR_COUNT ? COLOR_COUNT - 1 : color);
        if (g.wordText(word & WORD_MASK, name, sizeof name)) {
            g.paintLamp(name, uint8_t(word >> TARGET_SHIFT), layer, lampColor);
        }
        return;
    }
    case PLAYER_ADD:
        g.addPlayer();
        return;
    case BALL_END:
        g.endBall();
        return;
    case EXTRA_BALL:
        g.giveExtraBall();
        return;
    case BALL_ADD:
        g.addBall();
        return;
    case SCOOP_EJECT:
        g.ejectDue = true;
        g.driveBalls();
        return;
    case RAISE:
        if (a >= 0 && a < g.raisedCount) {
            g.scheduler.raise(g.raised[a].id, count > 1 ? int32_t(arguments[1]) : 0);
        }
        return;
    case RESET:
        if (a >= VARIABLE_WORD && a < VARIABLE_WORD + VariableStore::VARIABLES) {
            g.store.restart(uint8_t(a - VARIABLE_WORD));
            return;
        }
        break;
    default:
        break;
    }
    // Every other command names an object of the rules. A timer command may name a group of
    // modes, which stands for the time limit of its member that runs.
    const bool timing = command >= TIMER_START && command <= TIMER_ADD;
    const uint8_t at =
        timing ? g.timerOf(a) : (a >= 0 && a < g.objectCount ? uint8_t(a) : UINT8_MAX);
    const Object* object = count > 0 && at < g.objectCount ? &g.objects[at] : nullptr;
    if (object == nullptr || object->rule == nullptr) {
        return;
    }
    Rule* rule = object->rule;
    const bool shot = object->kind == RuleKind::SHOT;
    // A shot's light belongs to the mode by its index, which no other mode takes, so an event of
    // a light reaches no mode that started after the mode that lit it ended.
    const uint8_t key = mode;
    // A shot's color from a value counts from white at 0.
    const auto shotColor =
        uint8_t(color < 0 ? 0 : (color >= COLOR_COUNT ? COLOR_COUNT - 1 : color));
    switch (Command(command)) {
    case LIGHT:
    case UNLIGHT: {
        // A place names one shot of a group, counted from 0. A shot is a group of one. The words
        // of a light's style may stand before or after it.
        const uint8_t style = styleOf(arguments, count, 2);
        const uint16_t periodMs = periodOf(arguments, count, 2);
        int64_t place = -1;
        bool placed = false;
        for (uint8_t i = command == LIGHT ? 2 : 1; i < count && !placed; ++i) {
            placed = !isStyle(arguments[i]) && !isPeriod(arguments[i]);
            place = arguments[i];
        }
        Shot* one = shot ? static_cast<Shot*>(rule) : nullptr;
        if (placed) {
            const bool inside = place >= 0 && place < ShotGroup::SHOTS_MAX;
            one = shot ? (place == 0 ? one : nullptr)
                       : (inside ? static_cast<ShotGroup*>(rule)->shotAt(uint8_t(place)) : nullptr);
            if (one == nullptr) {
                break;
            }
        }
        // A mode puts out what it lit, and the lights of the other modes stay.
        if (one != nullptr) {
            if (command == LIGHT) {
                one->light(shotColor, key, layer.priority, style, periodMs);
            } else {
                one->release(key);
            }
        } else if (command == LIGHT) {
            static_cast<ShotGroup*>(rule)->lightAll(shotColor, key, layer.priority, style,
                                                    periodMs);
        } else {
            static_cast<ShotGroup*>(rule)->releaseAll(key);
        }
        break;
    }
    case LIGHT_RANDOM:
        static_cast<ShotGroup*>(rule)->lightRandom(shotColor, key, layer.priority,
                                                   styleOf(arguments, count, 2),
                                                   periodOf(arguments, count, 2));
        break;
    case ROVE: {
        // A group roves what the mode lit, and the lights of the other modes stay.
        ShotGroup* group = static_cast<ShotGroup*>(rule);
        if (count > 1) {
            const int64_t ms = arguments[1];
            group->roveEvery(
                ms < 0 ? 0 : (ms > ShotGroup::ROVE_MAX_MS ? ShotGroup::ROVE_MAX_MS : uint32_t(ms)),
                key);
        } else {
            group->rove(key);
        }
        break;
    }
    case TIMER_START:
        g.startTimer(at, false);
        break;
    case TIMER_STOP:
        static_cast<GameTimer*>(rule)->stop();
        break;
    case TIMER_PAUSE:
        static_cast<GameTimer*>(rule)->pause();
        break;
    case TIMER_RESUME:
        static_cast<GameTimer*>(rule)->resume();
        break;
    case TIMER_RESTART:
        g.startTimer(at, true);
        break;
    case TIMER_ADD: {
        const int64_t ms = count > 1 ? arguments[1] : 0;
        const int64_t limit = GameTimer::SPAN_MAX_MS;
        static_cast<GameTimer*>(rule)->add(
            int32_t(ms > limit ? limit : (ms < -limit ? -limit : ms)));
        break;
    }
    case AWARD_SKIP:
        static_cast<AwardList*>(rule)->skip();
        break;
    case AWARD:
        static_cast<AwardList*>(rule)->next();
        break;
    case ADVANCE:
        if (object->kind == RuleKind::COUNTER) {
            static_cast<Counter*>(rule)->advance();
        } else {
            // The value names the step, counted from 0, and none the first not yet collected.
            const int64_t step = count > 1 ? arguments[1] : -1;
            static_cast<Accrual*>(rule)->collect(
                step < 0 || step >= Accrual::STEPS_MAX ? Accrual::STEPS_MAX : uint8_t(step));
        }
        break;
    case RESET:
        rule->reset();
        break;
    case HURRY_START:
        g.startHurry(at, count > 1 ? &arguments[1] : nullptr);
        break;
    case HURRY_STOP:
        static_cast<HurryUp*>(rule)->stop();
        break;
    default:
        break;
    }
}
