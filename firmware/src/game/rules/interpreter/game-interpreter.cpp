#include "game-interpreter.h"
#include <Arduino.h>
#include "components/file-system.h"
#include "components/lamps.h"
#include "components/screen.h"
#include "components/slide-files.h"
#include "components/sounds.h"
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
constexpr uint8_t EVENTS_MAX = 3;
constexpr const char* KIND_EVENTS[RULE_KINDS][EVENTS_MAX] = {
    {"done", "tick", nullptr},      {"counted", "done", nullptr},  {"advanced", "done", nullptr},
    {"advanced", "done", "broken"}, {"hit", "collected", nullptr}, {"complete", "cleared", nullptr},
    {"given", nullptr, nullptr},    {"done", nullptr, nullptr},    {"advanced", "broken", nullptr},
    {"picked", nullptr, nullptr},
};

/// The events a mode raises. Its time limit is a timer named after the mode, whose events follow:
/// its end, then the tick it never raises.
constexpr uint8_t MODE_COMPLETED = 0;
constexpr uint8_t MODE_FAILED = 1;
constexpr uint8_t MODE_TIMED_OUT = 2;
constexpr uint8_t MODE_STARTED = 4;
constexpr uint8_t MODE_EVENTS = 5;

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
constexpr int32_t OFF_COLOR = -1;

/// The commands of the action lines, as their first word names them.
enum Command : uint8_t {
    START,
    STOP,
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
    {"sound", SOUND, "w"},
    {"music", MUSIC, "wV"},
    {"lamp", LAMP, "ww"},
    {"light", LIGHT, "wW"},
    {"unlight", UNLIGHT, "w"},
    {"light_random", LIGHT_RANDOM, "wW"},
    {"rove", ROVE, "wV"},
    {"timer.start", TIMER_START, "w"},
    {"timer.stop", TIMER_STOP, "w"},
    {"timer.pause", TIMER_PAUSE, "w"},
    {"timer.resume", TIMER_RESUME, "w"},
    {"timer.restart", TIMER_RESTART, "w"},
    {"timer.add", TIMER_ADD, "wv"},
    {"award", AWARD, "w"},
    {"player.add", PLAYER_ADD, ""},
    {"ball.end", BALL_END, ""},
    {"extra_ball", EXTRA_BALL, ""},
    {"ball.add", BALL_ADD, ""},
    {"scoop.eject", SCOOP_EJECT, ""},
    {"raise", RAISE, "wV"},
};

/// The word that opens a line raising an event of the game, with the space after it.
constexpr char RAISE_LINE[] = "raise ";

/// A start's word that names a group of modes is the place of a member plus this offset, which lies
/// past every mode's place.
constexpr int32_t GROUP_WORD = 0x100;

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
    store.startGame(seeded ? nextSeed : nowUs());
    seeded = false;
    store.setPlayer(0);
    playerCount = 1;
    ball = 1;
    betweenBalls = false;
    for (uint8_t& e : extraBalls) {
        e = 0;
    }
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
    update(nowUs());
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
    // Every ball the store lacks is in play, also one left in the plunger lane. The first ball
    // comes from the store only where none is.
    if (machine->drain != nullptr) {
        inPlay = outsideStore(machine->drain->stored());
        launchDue = inPlay > 0;
        wanted = inPlay == 0 ? 1 : 0;
        driveBalls();
    }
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
}

void GameInterpreter::event(const PinballEvent& e) {
    if (phase == Phase::STOPPED || !sound) {
        return;
    }
    countBalls(e);
    scheduler.deliver(ruleEvent(e));
    settleBalls(e);
    update(scheduler.time());
}

void GameInterpreter::countBalls(const PinballEvent& e) {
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
            scheduler.raise(MULTIBALL_STARTED_EVENT);
        }
        break;
    case EventType::RELEASE_FAILED:
        // The store tries again with the next pass.
        underway = underway > 0 ? uint8_t(underway - 1) : 0;
        wanted = uint8_t(wanted + 1);
        break;
    case EventType::BALL_DRAINED:
        // The ball stays in play until the store holds it.
        draining = uint8_t(draining + 1);
        break;
    case EventType::BALL_STORED:
        draining = draining > 0 ? uint8_t(draining - 1) : 0;
        inPlay = outsideStore(e.payload);
        break;
    case EventType::TOP_LANE_PASSED:
        // A launched ball runs through a top lane first, so the first top lane after a release
        // launches the ball.
        if (launchDue) {
            launchDue = false;
            scheduler.raise(BALL_LAUNCHED_EVENT);
        }
        break;
    default:
        break;
    }
    flush();
}

void GameInterpreter::settleBalls(const PinballEvent& e) {
    if (machine->drain == nullptr) {
        return;
    }
    if (e.type == EventType::BALL_STORED) {
        // A ball that a rule released in answer to the drain keeps the multiball and the ball.
        const uint8_t balls = uint8_t(inPlay + wanted + underway);
        if (multiball && balls < 2) {
            multiball = false;
            scheduler.raise(MULTIBALL_ENDED_EVENT);
            flush();
        }
        if (phase == Phase::PLAY && balls == 0) {
            endBall();
        }
    }
    driveBalls();
}

void GameInterpreter::driveBalls() {
    if (machine == nullptr) {
        return;
    }
    GameDrain* drain = machine->drain;
    if (drain != nullptr && wanted > 0 && !drain->releasing() && drain->release()) {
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
    if (machine->drain == nullptr || staying + wanted + underway >= MACHINE_BALLS) {
        DEBUG_LOG("GameInterpreter::addBall: every ball is in play or on its way\n");
        return;
    }
    wanted = uint8_t(wanted + 1);
    driveBalls();
}

void GameInterpreter::update(uint32_t now) {
    if (phase == Phase::STOPPED || !sound) {
        return;
    }
    scheduler.advance(now);
    driveBalls();
    if (machine->lights != nullptr) {
        machine->lights->update(millis());
    }
    followFile();
    followPlayers();
    switch (phase) {
    case Phase::INTRO:
        phaseDone = !reading && (introDone == UINT16_MAX || holds(introDone, baseMode));
        break;
    case Phase::PLAY:
        followBonus();
        phaseDone = playOver;
        break;
    case Phase::POST_GAME:
        phaseDone = !writing && (postDone == UINT16_MAX || holds(postDone, baseMode));
        break;
    case Phase::STOPPED:
        break;
    }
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
    for (uint8_t i = 0; i < modeCount; ++i) {
        if (!modes[i].base && !modes[i].runsPlay) {
            stopMode(i, InterpretedMode::Outcome::FAILED);
        }
    }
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
    const uint8_t player = store.player();
    if (extraBalls[player] > 0) {
        --extraBalls[player];
        store.startBall();
    } else if (player + 1 < playerCount) {
        changePlayer(uint8_t(player + 1));
        store.startBall();
    } else if (ball < balls()) {
        ball = uint8_t(ball + 1);
        changePlayer(0);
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

void GameInterpreter::clearSlides() {
    if (machine == nullptr) {
        return;
    }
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
    // The timers of the player before stand still at the time of the change.
    flush();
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
            const Option& option = game.options[o.firstOption + k];
            if (option.button == b && !game.shows(option, o.mode)) {
                w.skip = true;
            }
        }
    }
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
    declareRaised(report);
    makeObjects(on, report);
    resolveModes(on, report);
    compileHandlers(report);
    compilePhases(report);
    return mistakes == 0;
}

void GameInterpreter::declareVariables(FileReport& report) {
    for (uint8_t i = 0; i < definition.variableCount; ++i) {
        const GameDefinition::Variable& v = definition.variables[i];
        if (store.declare(v.name, v.scope, v.start, v.size) == VariableStore::NONE) {
            problem(report, v.at, "variable \"%s\" declared twice, of a wrong size or past room",
                    v.name);
            continue;
        }
        machineVariables = machineVariables || v.scope == Scope::MACHINE;
    }
    if (definition.players < 1 || definition.players > MAX_PLAYERS) {
        problem(report, EntryPlace{definition.file, 0, 0}, "players %u outside 1 to %u",
                unsigned(definition.players), unsigned(MAX_PLAYERS));
    }
    if (definition.balls < 1) {
        problem(report, EntryPlace{definition.file, 0, 0}, "balls 0");
    }
    for (uint8_t i = 0; i < definition.variableCount; ++i) {
        const GameDefinition::Variable& v = definition.variables[i];
        const uint8_t id = store.find(v.name, strlen(v.name));
        if (id == VariableStore::NONE) {
            continue;
        }
        if (v.times != nullptr && !store.multiply(id, store.find(v.times, strlen(v.times)))) {
            problem(report, v.at, "multiplier \"%s\" of \"%s\" is no number variable", v.times,
                    v.name);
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
            if (d.timeoutMs == 0 && d.doneWhen == nullptr) {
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
        if (d.startOn.count > 0 || d.stopOn.count > 0 || d.timeoutMs > 0 || d.once ||
            d.doneWhen != nullptr) {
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

uint8_t GameInterpreter::findSetting(const char* name, size_t length) const {
    for (uint8_t i = 0; i < definition.settingCount; ++i) {
        if (same(name, length, definition.settings[i].name)) {
            return i;
        }
    }
    return UINT8_MAX;
}

uint8_t GameInterpreter::balls() const {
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
    return definition.settingCount == 0 ||
           SettingsFile::read(files, id(), definition, settings, wait);
}

bool GameInterpreter::writeSettings(const FileSystem& files, CardWait* wait) {
    return definition.settingCount == 0 ||
           SettingsFile::write(files, id(), definition, settings, wait);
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
    if (texts.count > room) {
        problem(report, at, "%s names %u events, more than %u", what, unsigned(texts.count),
                unsigned(room));
    }
    uint8_t n = 0;
    for (uint16_t i = 0; i < texts.count && n < room; ++i) {
        const char* text = definition.texts[texts.first + i];
        uint16_t condition = UINT16_MAX;
        const bool known = when != nullptr
                               ? resolveConditional(text, out[n], condition, mode, at, report)
                               : resolveEvent(text, out[n], mode);
        if (!known) {
            problem(report, at, "%s: event \"%s\" unknown", what, text);
            continue;
        }
        if (when != nullptr) {
            when[n] = condition;
        }
        ++n;
    }
    return n;
}

bool GameInterpreter::resolveConditional(const char* text, EventMatch& out, uint16_t& when,
                                         uint8_t mode, const EntryPlace& at, FileReport& report) {
    when = UINT16_MAX;
    const char* open = strchr(text, '{');
    if (open == nullptr) {
        return resolveEvent(text, out, mode);
    }
    const size_t length = strlen(text);
    const size_t eventLength = size_t(open - text);
    char event[GameDefinition::JOINED_NAME_BYTES];
    if (text[length - 1] != '}' || eventLength >= sizeof event) {
        return false;
    }
    memcpy(event, text, eventLength);
    event[eventLength] = '\0';
    if (!resolveEvent(event, out, mode)) {
        return false;
    }
    // The condition runs from after the brace to before the closing one.
    compile(open + 1, length - eventLength - 2, false, mode, at, report, when);
    return true;
}

void GameInterpreter::makeObjects(Machine& on, FileReport& report) {
    (void)on;
    // The events of a counter, an accrual or a sequence, as many as the largest takes.
    constexpr uint8_t MATCHES =
        Counter::EVENTS_MAX > Sequence::STEPS_MAX ? Counter::EVENTS_MAX : Sequence::STEPS_MAX;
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
                if (d.ms > Sequence::WINDOW_MAX_MS) {
                    problem(report, d.at, "sequence \"%s\": window out of range", d.name);
                }
                o.rule = sequences.make(context, matches, n, d.flag, d.ms, d.repeat,
                                        Sequence::Events{e, EventId(e + 1), EventId(e + 2)});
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
                o.rule = groups.make(context, members, n, ShotGroup::Events{e, EventId(e + 1)});
                break;
            }
            case RuleKind::AWARDS:
                if (d.target < 1 || d.target > AwardList::AWARDS_MAX ||
                    (d.weightCount != 0 && d.weightCount != d.target)) {
                    problem(report, d.at, "awards \"%s\": count or weights out of range", d.name);
                }
                o.rule = awardLists.make(context, uint8_t(d.target), d.order, e,
                                         d.weightCount == 0 ? nullptr
                                                            : definition.weights + d.firstWeight);
                break;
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
                o.firstOption = optionCount;
                uint8_t picked = 0;
                for (uint16_t k = 0; k < d.texts.count; ++k) {
                    const char* name = definition.texts[d.texts.first + k];
                    const uint8_t b = findButton(name, strlen(name));
                    if (b == UINT8_MAX) {
                        problem(report, d.at,
                                "choice \"%s\": option \"%s\" is no button of a slide", d.name,
                                name);
                    } else if (o.optionCount >= Choice::OPTIONS_MAX || optionCount >= OPTIONS) {
                        problem(report, d.at, "choice \"%s\": past the options kept", d.name);
                        break;
                    }
                    if (d.event != nullptr && strcmp(d.event, name) == 0) {
                        picked = uint8_t(k);
                    }
                    Option& option = options[optionCount++];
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
                if (v == VariableStore::NONE || d.ms == 0 || d.ms > HurryUp::SPAN_MAX_MS) {
                    problem(report, d.at, "hurry \"%s\": variable unknown or span out of range",
                            d.name);
                }
                if (d.line != nullptr) {
                    compile(d.line, false, d.mode, d.at, report, o.line);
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
        if (d.timeoutMs == 0) {
            continue;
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
    }
}

void GameInterpreter::compileHandlers(FileReport& report) {
    for (uint16_t i = 0; i < definition.handlerCount; ++i) {
        const GameDefinition::Handler& d = definition.handlers[i];
        if (d.mode >= definition.modeCount) {
            continue;
        }
        Handler& h = handlers[handlerCount++];
        h.mode = d.mode;
        h.take = d.take;
        h.afterUs = d.afterMs * US_PER_MS;
        if (d.event == nullptr ||
            !resolveConditional(d.event, h.match, h.when, d.mode, d.at, report)) {
            problem(report, d.at, "mode \"%s\": event \"%s\" unknown",
                    definition.modes[d.mode].name, d.event == nullptr ? "" : d.event);
        }
        if (d.afterMs > GameTimer::SPAN_MAX_MS) {
            problem(report, d.at, "mode \"%s\": after %lu ms is out of range",
                    definition.modes[d.mode].name, static_cast<unsigned long>(d.afterMs));
        }
        h.first = lineCount;
        for (uint16_t k = 0; k < d.actions.count; ++k) {
            uint16_t at = 0;
            compile(definition.texts[d.actions.first + k], true, d.mode, d.at, report, at);
            lines[lineCount++] = at;
        }
        h.count = uint8_t(d.actions.count);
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
        const uint8_t m = findMode(name, nameLength);
        if (m == UINT8_MAX) {
            return false;
        }
        const struct {
            const char* what;
            uint8_t offset;
        } MODE_EVENT_NAMES[] = {
            {"completed", MODE_COMPLETED}, {"failed", MODE_FAILED}, {"started", MODE_STARTED}};
        for (const auto& n : MODE_EVENT_NAMES) {
            if (same(what, whatLength, n.what)) {
                out.id = EventId(modes[m].firstEvent + n.offset);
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

bool GameInterpreter::Names::name(const char* text, size_t length, NameRef& out) const {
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
    } BALL_STATES[] = {{"balls.in_play", StateKind::BALLS_IN_PLAY},
                       {"balls.locked", StateKind::BALLS_LOCKED},
                       {"scoop.holding", StateKind::BALLS_LOCKED}};
    for (const auto& b : BALL_STATES) {
        if (same(text, length, b.name)) {
            if (!game.addState(b.state, 0, index)) {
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
        {"accrual", "collected", StateKind::ACCRUAL_COLLECTED},
        {"sequence", "length", StateKind::SEQUENCE_LENGTH},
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
    if (!same(function, functionLength, "completed")) {
        return false;
    }
    for (uint8_t m = 0; m < game.modeCount; ++m) {
        if (same(argument, argumentLength, game.modes[m].group)) {
            return game.addState(StateKind::GROUP_COMPLETED, m, state);
        }
    }
    return false;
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
    switch (command) {
    case START:
    case STOP: {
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
        return object(RuleKind::TIMER);
    case AWARD:
        return object(RuleKind::AWARDS);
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

void GameInterpreter::Target::handle(const RuleEvent& e) {
    game.handle(e);
}

void GameInterpreter::handle(const RuleEvent& e) {
    if (e.id == NO_EVENT) {
        return;
    }
    fields[0] = e.source;
    fields[1] = e.value;
    fields[2] = int32_t(uint32_t(e.value) & TOUCH_X_MASK);
    fields[3] = int32_t(uint32_t(e.value) >> TOUCH_Y_SHIFT);
    // The shots and groups of the game take every event before the modes.
    for (uint8_t i = 0; i < objectCount; ++i) {
        if (objects[i].mode == GameDefinition::GAME) {
            objects[i].rule->event(e);
        }
    }
    for (uint8_t m = 0; m < modeCount; ++m) {
        if (e.id == EventId(modes[m].firstEvent + MODE_TIMED_OUT)) {
            stopMode(m, InterpretedMode::Outcome::FAILED);
        }
    }
    stack.walk([&](Mode& m) { return handleIn(modes[static_cast<InterpretedMode&>(m).index], e); });
    for (uint8_t m = 0; m < modeCount; ++m) {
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

bool GameInterpreter::handleIn(ModeRun& run, const RuleEvent& e) {
    const uint8_t m = run.mode.index;
    for (uint8_t i = 0; i < objectCount; ++i) {
        if (objects[i].mode != m) {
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
    for (uint16_t h = 0; h < handlerCount; ++h) {
        if (handlers[h].mode == m && handlers[h].match.matches(e) &&
            (handlers[h].when == UINT16_MAX || holds(handlers[h].when, m))) {
            runHandler(h);
            took = took || handlers[h].take;
        }
    }
    return took;
}

void GameInterpreter::runHandler(uint16_t handler) {
    const Handler& h = handlers[handler];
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

void GameInterpreter::Delays::fired(uint8_t tag, uint32_t time) {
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

void GameInterpreter::runLines(uint16_t firstLine, uint8_t count, uint8_t mode) {
    const uint8_t before = lineMode;
    lineMode = mode;
    ExpressionContext ctx{store, fields, FIELDS, &runner, &runner};
    for (uint8_t i = 0; i < count; ++i) {
        runExpression(code + lines[firstLine + i], ctx);
    }
    lineMode = before;
}

bool GameInterpreter::holds(uint16_t at, uint8_t mode) {
    return evaluate(at, mode) != 0;
}

int64_t GameInterpreter::evaluate(uint16_t at, uint8_t mode) {
    const uint8_t before = lineMode;
    lineMode = mode;
    ExpressionContext ctx{store, fields, FIELDS, &runner, &runner};
    const int64_t result = runExpression(code + at, ctx);
    lineMode = before;
    return result;
}

void GameInterpreter::settle() {
    for (uint8_t m = 0; m < modeCount; ++m) {
        ModeRun& run = modes[m];
        if (run.doneWhen != UINT16_MAX && run.mode.outcome == InterpretedMode::Outcome::NONE &&
            stack.running(run.mode) && holds(run.doneWhen, m)) {
            run.mode.outcome = InterpretedMode::Outcome::COMPLETED;
        }
    }
    stack.sweep();
    for (uint8_t i = 0; i < definition.lampCount; ++i) {
        followLamp(i);
    }
}

void GameInterpreter::followLamp(uint8_t lamp) {
    const uint8_t m = definition.lamps[lamp].mode;
    if (lampWhen[lamp] == UINT16_MAX || m >= modeCount || !stack.running(modes[m].mode)) {
        return;
    }
    const bool lit = holds(lampWhen[lamp], m);
    if (lit == lampLit[lamp]) {
        return;
    }
    lampLit[lamp] = lit;
    if (lit) {
        paintModeLamp(lamp, modes[m].mode.layer());
    } else {
        paintLamp(definition.lamps[lamp].lamp, lampTarget[lamp], modes[m].mode.layer(), OFF_COLOR);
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
    stack.start(modes[mode].mode, *machine);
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
            HurryUp* hurry = static_cast<HurryUp*>(objects[i].rule);
            if (objects[i].line == UINT16_MAX) {
                hurry->start();
            } else {
                hurry->start(evaluate(objects[i].line, mode.index));
            }
        }
        if (objects[i].kind == RuleKind::CHOICE) {
            static_cast<Choice*>(objects[i].rule)->open();
        }
    }
    if (run.timeout != UINT8_MAX) {
        static_cast<GameTimer*>(objects[run.timeout].rule)->start();
    }
    for (uint8_t i = 0; i < definition.lampCount; ++i) {
        if (definition.lamps[i].mode != mode.index) {
            continue;
        }
        lampLit[i] = false;
        if (lampWhen[i] == UINT16_MAX) {
            paintModeLamp(i, mode.layer());
        } else {
            followLamp(i);
        }
    }
    if (run.slide != nullptr) {
        buildSlide(run);
    }
    // The light show plays over the mode's lamps, on the same layer.
    ShowPlayer* show = lightsOf(mode.index);
    if (show != nullptr) {
        show->start(mode.layer(), millis());
    }
    scheduler.raise(EventId(run.firstEvent + MODE_STARTED));
}

ShowPlayer* GameInterpreter::lightsOf(uint8_t mode) const {
    if (definition.modes[mode].lights == nullptr || machine->lights == nullptr) {
        return nullptr;
    }
    return machine->lights->find(id(), definition.modes[mode].name);
}

void GameInterpreter::buildSlide(ModeRun& run) {
    char path[NAME_BYTES];
    snprintf(path, sizeof path, "%s/%s", id(), run.slide);
    const SlideLayout* layout = machine->slides.find(path);
    lv_obj_t* parent = slideParent(run);
    if (layout == nullptr || parent == nullptr) {
        return;
    }
    building = run.mode.index;
    run.mode.slide.build(parent, *layout, values);
    building = GameDefinition::GAME;
    strip.attach(run.mode.slide, *this);
    for (uint16_t i = 0; i < layout->size(); ++i) {
        const SlideWidget& w = (*layout)[i];
        const uint8_t b =
            w.kind == WidgetKind::BUTTON ? findButton(w.name, strlen(w.name)) : UINT8_MAX;
        lv_obj_t* object = run.mode.slide.object(i);
        if (b != UINT8_MAX && object != nullptr) {
            lv_obj_add_event_cb(object, buttonClicked, LV_EVENT_CLICKED, &buttons[b]);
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
            const Option& option = options[o.firstOption + k];
            if (option.button == button && shows(option, o.mode)) {
                choice->pick(k);
            }
        }
    }
    flush();
    update(nowUs());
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
            static_cast<Shot*>(objects[i].rule)->release(mode.key());
        }
    }
    ShowPlayer* show = lightsOf(mode.index);
    if (show != nullptr) {
        show->stop();
    }
    // The stack deletes the slide's objects after this call.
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
}

Layer GameInterpreter::layerOfKey(uint8_t key) const {
    for (size_t i = 0; i < stack.size(); ++i) {
        if (stack[i].key() == key) {
            return stack[i].layer();
        }
    }
    return modes[baseMode].mode.layer();
}

void GameInterpreter::paintLamp(const char* name, uint8_t target, Layer layer, int32_t color) {
    ::Lamps& lamps = machine->lamps;
    if (target >= STRIP_TARGET) {
        LampGroups groups = lamps.groups(layer);
        Strip& strip = stripOf(groups, uint8_t(target - STRIP_TARGET));
        if (color == OFF_COLOR) {
            strip.clear();
        } else {
            strip.set(PAINTS[color]);
        }
        return;
    }
    if (target == GROUP_TARGET) {
        LampRange range = lamps.range(name, layer);
        if (color == OFF_COLOR) {
            range.clear();
        } else {
            range.set(PAINTS[color]);
        }
        return;
    }
    Lamp lamp = lamps.lamp(name, layer);
    if (color == OFF_COLOR) {
        lamp.clear();
    } else {
        lamp.set(PAINTS[color]);
    }
}

void GameInterpreter::paintModeLamp(uint8_t lamp, Layer layer) {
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

void GameInterpreter::ShotLamps::changed(const Shot& shot) {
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
            o.painted[k] = Layer{m.key, m.priority};
            game.paintLamp(o.lamp, o.lampTarget, o.painted[k], m.color < COLOR_COUNT ? m.color : 0);
        }
        return;
    }
}

int64_t GameInterpreter::Runner::state(uint16_t index) const {
    if (index >= game.stateCount) {
        return 0;
    }
    const StateRef s = game.states[index];
    const uint8_t player = game.store.player();
    switch (s.kind) {
    case StateKind::MODE_RUNNING:
        return game.stack.running(game.modes[s.of].mode) ? 1 : 0;
    case StateKind::SETTING:
        return game.settings[s.of];
    case StateKind::BALLS_IN_PLAY:
        return game.inPlay;
    case StateKind::BALLS_LOCKED:
        return game.machine->scoop != nullptr && game.machine->scoop->holding() ? 1 : 0;
    case StateKind::MODE_PLAYED:
        return game.modes[s.of].played[player];
    case StateKind::MODE_COMPLETED:
        return game.modes[s.of].completed[player];
    case StateKind::MUSIC_ENDED: {
        const uint8_t m = s.of == GameDefinition::GAME ? game.baseMode : s.of;
        return game.machine->sounds.musicEnded(game.modes[m].mode.layer()) ? 1 : 0;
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
    case StateKind::SEQUENCE_LENGTH:
        return static_cast<Sequence*>(rule)->length();
    case StateKind::SHOT_LIT:
        return static_cast<Shot*>(rule)->lit() ? 1 : 0;
    case StateKind::SHOT_AGO:
        return static_cast<Shot*>(rule)->agoMs();
    case StateKind::GROUP_LIT:
        return static_cast<ShotGroup*>(rule)->litCount();
    case StateKind::AWARDS_NEXT:
        return static_cast<AwardList*>(rule)->upcoming();
    case StateKind::CHOICE_OPEN:
        return static_cast<Choice*>(rule)->waiting() ? 1 : 0;
    default:
        return 0;
    }
}

void GameInterpreter::Runner::run(uint8_t command, const int64_t* arguments, uint8_t count) {
    GameInterpreter& g = game;
    const uint8_t mode = g.lineMode == GameDefinition::GAME ? g.baseMode : g.lineMode;
    const Layer layer = g.modes[mode].mode.layer();
    const int64_t a = count > 0 ? arguments[0] : 0;
    const int32_t color = count > 1 ? int32_t(arguments[1]) : int32_t(Shot::DEFAULT_COLOR);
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
        if (g.wordText(word & WORD_MASK, name, sizeof name)) {
            g.paintLamp(name, uint8_t(word >> TARGET_SHIFT), layer, color);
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
    default:
        break;
    }
    // Every other command names an object of the rules.
    const Object* object = count > 0 && a >= 0 && a < g.objectCount ? &g.objects[a] : nullptr;
    if (object == nullptr || object->rule == nullptr) {
        return;
    }
    Rule* rule = object->rule;
    const bool shot = object->kind == RuleKind::SHOT;
    switch (Command(command)) {
    case LIGHT:
        if (shot) {
            static_cast<Shot*>(rule)->light(uint8_t(color), layer.key, layer.priority);
        } else {
            static_cast<ShotGroup*>(rule)->lightAll(uint8_t(color), layer.key, layer.priority);
        }
        break;
    case UNLIGHT:
        // A mode puts out what it lit, and the lights of the other modes stay.
        if (shot) {
            static_cast<Shot*>(rule)->release(layer.key);
        } else {
            static_cast<ShotGroup*>(rule)->releaseAll(layer.key);
        }
        break;
    case LIGHT_RANDOM:
        static_cast<ShotGroup*>(rule)->lightRandom(uint8_t(color), layer.key, layer.priority);
        break;
    case ROVE:
        if (count > 1) {
            static_cast<ShotGroup*>(rule)->roveEvery(uint32_t(arguments[1]));
        } else {
            static_cast<ShotGroup*>(rule)->rove();
        }
        break;
    case TIMER_START:
        static_cast<GameTimer*>(rule)->start();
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
        static_cast<GameTimer*>(rule)->restart();
        break;
    case TIMER_ADD: {
        const int64_t ms = count > 1 ? arguments[1] : 0;
        const int64_t limit = GameTimer::SPAN_MAX_MS;
        static_cast<GameTimer*>(rule)->add(
            int32_t(ms > limit ? limit : (ms < -limit ? -limit : ms)));
        break;
    }
    case AWARD:
        static_cast<AwardList*>(rule)->next();
        break;
    default:
        break;
    }
}
