#include "rule-analysis.h"
#include "components/slide-files.h"
#include "game/rules/expressions/expression.h"
#include <limits.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace {

/// The name each kind of object takes in an event's name, in the order of RuleKind, as the
/// interpreter resolves them. eventName() resolves every name it writes once more, so a name that
/// differs from the interpreter's comes out as "?".
constexpr const char* KIND_WORDS[RULE_KINDS] = {"timer", "counter", "accrual", "sequence",
                                                "shot",  "group",   "awards",  "hurry",
                                                "combo", "choice"};

/// The events each kind of object raises, in the order of its events.
constexpr uint8_t KIND_EVENTS_MAX = 4;
constexpr const char* KIND_EVENT_WORDS[RULE_KINDS][KIND_EVENTS_MAX] = {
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

// The places of an object's events among its events, as KIND_EVENT_WORDS gives them.
constexpr uint8_t TIMER_DONE = 0;
constexpr uint8_t TIMER_TICK = 1;
constexpr uint8_t COUNTER_COUNTED = 0;
constexpr uint8_t COUNTER_DONE = 1;
constexpr uint8_t SEQUENCE_ADVANCED = 0;
constexpr uint8_t SEQUENCE_DONE = 1;
constexpr uint8_t SEQUENCE_BROKEN = 2;
constexpr uint8_t SHOT_HIT = 0;
constexpr uint8_t SHOT_COLLECTED = 1;
constexpr uint8_t GROUP_COMPLETE = 0;
constexpr uint8_t GROUP_CLEARED = 1;
constexpr uint8_t GROUP_HIT = 2;
constexpr uint8_t GROUP_COLLECTED = 3;
constexpr uint8_t COMBO_ADVANCED = 0;
constexpr uint8_t COMBO_BROKEN = 1;

// The events of a mode, from its first, as the interpreter numbers them. Its time limit's end
// follows its failure, and the events of a group of modes stand at its first member.
constexpr uint8_t MODE_COMPLETED = 0;
constexpr uint8_t MODE_FAILED = 1;
constexpr uint8_t MODE_TIMED_OUT = 2;
constexpr uint8_t MODE_STARTED = 4;
constexpr uint8_t MODE_ENDED = 5;
constexpr uint8_t GROUP_STARTED = 6;
constexpr uint8_t GROUP_COMPLETED = 7;
constexpr uint8_t GROUP_FAILED = 8;
constexpr uint8_t GROUP_ENDED = 9;
constexpr uint8_t MODE_EVENTS = 10;

/// The events of Play the interpreter raises after play.started, in the order of their ids.
constexpr const char* PLAY_EVENTS[] = {"play.started",      "ball.ended",      "ball.launched",
                                       "multiball.started", "multiball.ended", "goal.reached"};
constexpr uint8_t PLAY_STARTED = 0;
constexpr uint8_t BALL_ENDED = 1;
constexpr uint8_t BALL_LAUNCHED = 2;
constexpr uint8_t MULTIBALL_STARTED = 3;
constexpr uint8_t MULTIBALL_ENDED = 4;
constexpr uint8_t GOAL_REACHED = 5;

/// The sources each pinball event comes from on this machine, in the order of the event types.
/// A low above its high stands for any source, as a track's or a video's mode gives it.
struct SourceRange {
    int16_t low;
    int16_t high;
};
constexpr SourceRange PINBALL_SOURCES[] = {
    {1, 0},   // music_ended: the key of the track's mode
    {1, 0},   // movie_ended: the key of the video's mode
    {0, 0},   // screen_tapped
    {0, 0},   // screen_held
    {0, 0},   // toggle_switched
    {0, 0},   // sea_lion_shot
    {0, 0},   // ball_drained
    {0, 0},   // ball_stored
    {0, 0},   // ball_released
    {0, 0},   // release_failed
    {0, 0},   // ball_in_scoop
    {0, 0},   // ball_left_scoop
    {1, 3},   // top_lane_passed: game-files.md, the three top lanes
    {1, 3},   // ramp_passed: game-files.md, green, blue and red
    {1, 3},   // bumper_hit: game-files.md, the three bumpers
    {1, 2},   // bell_hit: game-files.md, the two bells
    {1, 2},   // target_hit: game-files.md, the left and the right target
    {1, 4},   // inlane_passed: game-files.md, the four inlanes
    {0, 0},   // orbit_passed
    {1, 2},   // flipper_pressed: the left and the right button
    {1, 2},   // flipper_released
};
static_assert(sizeof PINBALL_SOURCES / sizeof PINBALL_SOURCES[0] == PINBALL_EVENT_TYPES,
              "a range for every pinball event");
static_assert(GameDefinition::OPTIONS <= sizeof(uint8_t) * CHAR_BIT &&
                  GameDefinition::OPTIONS * GameDefinition::CHOICES <= sizeof(uint16_t) * CHAR_BIT,
              "a bit for every option and every choice of a line");

/// The folders whose files an entry names, each with its slash.
constexpr const char* NAMED_FOLDERS[] = {"slides/", "audio/",    "video/",
                                         "lights/", "pictures/", "templates/"};
/// The files a game uses by their place alone.
constexpr const char* IMPLICIT_FILES[] = {"slides/overlay.yml", "slides/background.yml",
                                          "video/preview.rgb"};

/// The most values a variable takes in a constant condition before the analysis gives up on it.
constexpr uint8_t VALUES_MAX = 8;
/// The longest name of an event the analysis writes, its end included.
constexpr size_t NAME_BYTES = GameDefinition::JOINED_NAME_BYTES;
/// The base of a number in a game file.
constexpr int DECIMAL = 10;

/// Gets whether a text of @p length characters is @p word.
bool same(const char* text, size_t length, const char* word) {
    return word != nullptr && strlen(word) == length && strncmp(text, word, length) == 0;
}

/// Gets whether a character may stand in a name.
bool nameChar(char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_';
}

/// Gets the end of a handler's first event: the bar after it outside braces, or @p last.
const char* alternativeEnd(const char* text, const char* last) {
    int depth = 0;
    for (; text < last; ++text) {
        depth += *text == '{' ? 1 : (*text == '}' ? -1 : 0);
        if (*text == '|' && depth == 0) {
            break;
        }
    }
    return text;
}

/// Gets the parenthesis that closes events in parentheses, nullptr where none stand in them.
const char* sharedClose(const char* text) {
    while (*text == ' ') {
        ++text;
    }
    if (*text != '(') {
        return nullptr;
    }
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

/// Splits an event's text into its events, as the interpreter splits them.
///
/// @param bars  True splits at every bar, as a handler's events do. False splits only inside
///              parentheses, as the events of a mode's start or of an object do.
template <typename Alternative>
uint8_t splitEvents(const char* text, bool bars, Alternative* out, uint8_t room) {
    const char* last = text + strlen(text);
    const char* close = sharedClose(text);
    const char* shared = nullptr;
    size_t sharedLength = 0;
    const char* part = text;
    if (close != nullptr) {
        shared = strchr(close, '{');
        if (shared != nullptr) {
            sharedLength = strlen(shared) - 2;
            ++shared;
        }
        part = strchr(text, '(') + 1;
        last = close;
    } else if (!bars) {
        last = text + strlen(text);
    }
    uint8_t n = 0;
    for (;;) {
        const char* end = close == nullptr && !bars ? last : alternativeEnd(part, last);
        const char* from = part;
        const char* to = end;
        while (from < to && *from == ' ') {
            ++from;
        }
        while (to > from && to[-1] == ' ') {
            --to;
        }
        if (n < room) {
            Alternative& a = out[n++];
            const char* own = static_cast<const char*>(memchr(from, '{', size_t(to - from)));
            a.name = from;
            a.nameLength = own == nullptr ? size_t(to - from) : size_t(own - from);
            a.own = own == nullptr ? nullptr : own + 1;
            a.ownLength = own == nullptr ? 0 : size_t(to - own) - 2;
            a.shared = shared;
            a.sharedLength = sharedLength;
        }
        if (end >= last || *end != '|') {
            break;
        }
        part = end + 1;
    }
    return n;
}

/// Reads a whole number, which may stand in one pair of parentheses.
bool constantOf(const char* text, size_t length, int64_t& out) {
    while (length > 0 && (*text == ' ' || *text == '(')) {
        ++text;
        --length;
    }
    while (length > 0 && (text[length - 1] == ' ' || text[length - 1] == ')')) {
        --length;
    }
    if (length == 0 || length >= NAME_BYTES) {
        return false;
    }
    char digits[NAME_BYTES];
    memcpy(digits, text, length);
    digits[length] = '\0';
    char* end = nullptr;
    const long long value = strtoll(digits, &end, DECIMAL);
    if (end == digits || *end != '\0') {
        return false;
    }
    out = value;
    return true;
}

/// Gets an argument of an action line after its command, counted from 0, as the spaces outside
/// parentheses part them.
bool argumentOf(const char* text, size_t length, uint8_t index, const char*& at, size_t& size) {
    size_t i = 0;
    while (i < length && text[i] != ' ') {
        ++i;
    }
    for (uint8_t k = 0;; ++k) {
        while (i < length && text[i] == ' ') {
            ++i;
        }
        if (i >= length) {
            return false;
        }
        const size_t from = i;
        int depth = 0;
        while (i < length && (text[i] != ' ' || depth > 0)) {
            depth += text[i] == '(' ? 1 : (text[i] == ')' ? -1 : 0);
            ++i;
        }
        if (k == index) {
            at = text + from;
            size = i - from;
            return true;
        }
    }
}

/// Gets whether a word stands in a text with no character of a name on either side.
bool standsIn(const char* text, size_t length, const char* word, size_t wordLength) {
    if (wordLength == 0) {
        return false;
    }
    for (size_t i = 0; i + wordLength <= length; ++i) {
        if (strncmp(text + i, word, wordLength) != 0) {
            continue;
        }
        const bool before = i == 0 || !nameChar(text[i - 1]);
        const bool after = i + wordLength == length || !nameChar(text[i + wordLength]);
        if (before && after) {
            return true;
        }
    }
    return false;
}

}   // namespace

/// Records what a line names while it compiles, and resolves each name as the interpreter does.
class RuleAnalysis::Recorder : public ExpressionNames {
public:
    Recorder(GameInterpreter& game, uint8_t mode, Line& line)
        : inner(game, mode), game(game), line(line) {}

    bool name(const char* text, size_t length, NameRef& out) const override {
        if (!inner.name(text, length, out)) {
            return false;
        }
        if (out.kind == NameRef::Kind::VARIABLE) {
            const uint8_t v = game.store.find(text, length);
            if (v != VariableStore::NONE) {
                if (*firstVariable == VariableStore::NONE) {
                    *firstVariable = v;
                }
                *firstCount = uint8_t(*firstCount + (v == *firstVariable ? 1 : 0));
                set(line.reads, v);
            }
        } else if (out.kind == NameRef::Kind::FIELD) {
            line.dynamic = true;
        } else {
            note(out.index);
        }
        return true;
    }

    bool call(const char* function, size_t functionLength, const char* argument,
              size_t argumentLength, uint16_t& state) const override {
        if (!inner.call(function, functionLength, argument, argumentLength, state)) {
            return false;
        }
        note(state);
        return true;
    }

    bool command(const char* text, size_t length, CommandSpec& out) const override {
        if (!inner.command(text, length, out)) {
            return false;
        }
        line.command = text;
        line.commandLength = uint8_t(length);
        return true;
    }

    bool word(uint8_t command, uint8_t position, const char* text, size_t length,
              int32_t& out) const override {
        if (!inner.word(command, position, text, length, out)) {
            return false;
        }
        if (position < ARGUMENTS) {
            line.words[position] = text;
            line.wordLengths[position] = uint8_t(length);
        }
        return true;
    }

    uint8_t* firstVariable = nullptr;   // the first variable the line names
    uint8_t* firstCount = nullptr;      // how often the line names it

private:
    /// Notes a state the line reads.
    void note(uint16_t index) const {
        const GameInterpreter::StateRef& s = game.states[index];
        using Kind = GameInterpreter::StateKind;
        switch (s.kind) {
        case Kind::SETTING:
            line.settingsRead = uint8_t(line.settingsRead | (1U << s.of));
            return;
        case Kind::OPTION_CHOICE:
            line.optionsRead = uint8_t(line.optionsRead | (1U << s.of));
            break;
        case Kind::OPTION_PICKED:
            line.choicesRead = uint16_t(line.choicesRead | (1U << s.of));
            break;
        case Kind::MODE_RUNNING:
        case Kind::MODE_PLAYED:
        case Kind::MODE_COMPLETED:
        case Kind::GROUP_COMPLETED:
        case Kind::GROUP_RUNNING:
            set(line.modesRead, s.of);
            break;
        case Kind::TIMER_REMAINING:
        case Kind::TIMER_RUNNING:
        case Kind::COUNTER_COUNT:
        case Kind::ACCRUAL_COLLECTED:
        case Kind::COUNTER_FINISHED:
        case Kind::ACCRUAL_FINISHED:
        case Kind::SEQUENCE_FINISHED:
        case Kind::SEQUENCE_LENGTH:
        case Kind::SHOT_LIT:
        case Kind::SHOT_AGO:
        case Kind::GROUP_LIT:
        case Kind::AWARDS_NEXT:
        case Kind::CHOICE_OPEN:
            set(line.objectsRead, s.of);
            break;
        default:
            break;
        }
        line.dynamic = true;
    }

    GameInterpreter::Names inner;
    GameInterpreter& game;
    Line& line;
};

/// Reads the settings' values for a constant condition, and every other state as 0.
class RuleAnalysis::Settings : public StateReader {
public:
    explicit Settings(const GameInterpreter& game) : game(game) {}
    int64_t state(uint16_t index) const override {
        const GameInterpreter::StateRef& s = game.states[index];
        return s.kind == GameInterpreter::StateKind::SETTING && s.of < GameDefinition::SETTINGS
                   ? values[s.of]
                   : 0;
    }
    int64_t values[GameDefinition::SETTINGS] = {};

private:
    const GameInterpreter& game;
};

// --- The run ----------------------------------------------------------------------------------

uint16_t RuleAnalysis::analyse(GameInterpreter& on, const GameFile* gameFiles, size_t count,
                               FileReport& warnings) {
    game = &on;
    d = &on.definition;
    files = gameFiles;
    fileCount = count;
    report = &warnings;
    warningCount = 0;
    if (!on.checked || !on.sound || on.nextEvent > EVENTS) {
        return 0;
    }
    lineCount = 0;
    poolUsed = 0;
    edgeCount = 0;
    ballAdds = false;
    memset(can, 0, sizeof can);
    memset(reached, 0, sizeof reached);
    memset(runs, 0, sizeof runs);
    memset(defRuns, 0, sizeof defRuns);
    memset(started, 0, sizeof started);
    memset(stopped, 0, sizeof stopped);
    memset(completed, 0, sizeof completed);
    memset(timerStarted, 0, sizeof timerStarted);
    memset(advanced, 0, sizeof advanced);
    memset(awarded, 0, sizeof awarded);
    memset(hurried, 0, sizeof hurried);
    memset(litBy, 0, sizeof litBy);
    memset(written, 0, sizeof written);
    memset(unknownWrite, 0, sizeof unknownWrite);
    memset(raisesRaised, 0, sizeof raisesRaised);
    prepareScratch();
    readLines();
    readGoals();
    readObjects();
    reachAll();
    findApart();
    reportReach();
    reportConditions();
    reportSources();
    reportUnused();
    reportFiles();
    reportLoops();
    reportStacking();
    reportBalls();
    reportCard();
    reportOptions();
    reportGoals();
    reportShared();
    return warningCount;
}

void RuleAnalysis::prepareScratch() {
    scratch.clear();
    for (uint8_t i = 0; i < d->variableCount; ++i) {
        const GameDefinition::Variable& v = d->variables[i];
        const uint8_t id = scratch.declare(v.name, v.scope, v.start, v.size);
        for (uint16_t k = 0; id != VariableStore::NONE && k < v.starts.count && k < v.size; ++k) {
            scratch.setStart(id, uint8_t(k),
                             strtoll(d->texts[v.starts.first + k], nullptr, DECIMAL));
        }
    }
    scratch.startGame(0);
    scratch.setPlayer(0);
}

// --- The lines ----------------------------------------------------------------------------------

uint16_t RuleAnalysis::addLine(const char* text, size_t length, uint8_t mode, bool action,
                               Owner owner, uint16_t of, const EntryPlace& at) {
    if (lineCount >= LINES || text == nullptr) {
        return UINT16_MAX;
    }
    Line& line = lines[lineCount];
    line = Line{};
    line.text = text;
    line.length = uint16_t(length);
    line.mode = mode;
    line.action = action;
    line.owner = owner;
    line.of = of;
    line.at = at;
    const uint8_t context = mode == GameDefinition::GAME ? game->baseMode : mode;
    uint8_t first = VariableStore::NONE;
    uint8_t firstCount = 0;
    Recorder names(*game, context, line);
    names.firstVariable = &first;
    names.firstCount = &firstCount;
    const CompileResult r = action ? compileAction(text, length, names, code, sizeof code)
                                   : compileExpression(text, length, names, code, sizeof code);
    line.compiled = r.ok;
    // A draw is a value no analysis can know.
    line.dynamic = line.dynamic || standsIn(text, length, "random", strlen("random"));
    if (action && line.command == nullptr && first != VariableStore::NONE) {
        line.target = first;
        // The assignment's sign follows its target: =, += or -=.
        const char* sign = static_cast<const char*>(memchr(text, '=', length));
        line.op = sign == nullptr || sign == text
                      ? '='
                      : (sign[-1] == '+' || sign[-1] == '-' ? sign[-1] : '=');
        line.listTarget =
            memchr(text, '[', size_t(sign == nullptr ? length : size_t(sign - text))) != nullptr ||
            strncmp(text, "of(", 3) == 0;
        if (firstCount == 1) {
            // The target alone is no read: a variable only ever added to is read by nothing.
            unset(line.reads, first);
        }
        bool other = line.dynamic || line.settingsRead != 0 || firstCount > 1;
        for (uint16_t i = 0; i < sizeof line.reads && !other; ++i) {
            other = line.reads[i] != 0;
        }
        for (uint16_t i = 0; i < sizeof line.objectsRead && !other; ++i) {
            other = line.objectsRead[i] != 0;
        }
        for (uint16_t i = 0; i < sizeof line.modesRead && !other; ++i) {
            other = line.modesRead[i] != 0;
        }
        line.constant = r.ok && !other && !line.listTarget && line.op == '=';
        if (line.constant) {
            ExpressionContext context{scratch};
            runExpression(code, context);
            line.value = scratch.get(game->store.slot(first));
            prepareScratch();
        }
    }
    return lineCount++;
}

const char* RuleAnalysis::joined(const Alternative& a, size_t& length) {
    if (a.own == nullptr && a.shared == nullptr) {
        length = 0;
        return nullptr;
    }
    if (a.own == nullptr || a.shared == nullptr) {
        length = a.own == nullptr ? a.sharedLength : a.ownLength;
        return a.own == nullptr ? a.shared : a.own;
    }
    const int n = snprintf(pool + poolUsed, sizeof pool - poolUsed, "(%.*s) and (%.*s)",
                           int(a.ownLength), a.own, int(a.sharedLength), a.shared);
    if (n < 0 || size_t(n) >= sizeof pool - poolUsed) {
        length = a.ownLength;
        return a.own;
    }
    const char* out = pool + poolUsed;
    poolUsed = uint16_t(poolUsed + n + 1);
    length = size_t(n);
    return out;
}

void RuleAnalysis::readLines() {
    // The actions of the handlers, and which of the interpreter's handlers each one makes.
    uint16_t h = 0;
    for (uint16_t i = 0; i < d->handlerCount; ++i) {
        const GameDefinition::Handler& dh = d->handlers[i];
        firstAction[i] = lineCount;
        if (dh.mode >= d->modeCount) {
            continue;
        }
        for (uint16_t k = 0; k < dh.actions.count; ++k) {
            const char* t = d->texts[dh.actions.first + k];
            addLine(t, strlen(t), dh.mode, true, Owner::HANDLER, i, dh.at);
        }
        Alternative parts[GameInterpreter::START_EVENTS * 2];
        const uint8_t n = splitEvents(dh.event == nullptr ? "" : dh.event, true, parts,
                                      uint8_t(sizeof parts / sizeof parts[0]));
        for (uint8_t k = 0; k < n && h < game->handlerCount; ++k, ++h) {
            defOf[h] = i;
            handlerText[h] = parts[k].name;
            handlerLength[h] = uint8_t(parts[k].nameLength);
            handlerWhen[h] = parts[k].own == nullptr
                                 ? UINT16_MAX
                                 : addLine(parts[k].own, parts[k].ownLength, dh.mode, false,
                                           Owner::CONDITION, i, dh.at);
            handlerAlso[h] = parts[k].shared == nullptr
                                 ? UINT16_MAX
                                 : addLine(parts[k].shared, parts[k].sharedLength, dh.mode, false,
                                           Owner::CONDITION, i, dh.at);
        }
    }
    handlersRead = h;
    actionEnd = lineCount;
    // The phases' actions run as lines of the base mode.
    const GameDefinition::Phase* phases[] = {&d->intro, &d->postGame};
    for (uint8_t p = 0; p < 2; ++p) {
        for (uint16_t k = 0; k < phases[p]->actions.count; ++k) {
            const char* t = d->texts[phases[p]->actions.first + k];
            addLine(t, strlen(t), GameDefinition::GAME, true, Owner::PHASE, p, phases[p]->at);
        }
        phaseDone[p] =
            phases[p]->doneWhen == nullptr
                ? UINT16_MAX
                : addLine(phases[p]->doneWhen, strlen(phases[p]->doneWhen), GameDefinition::GAME,
                          false, Owner::CONDITION, p, phases[p]->at);
    }
    // The modes' starts, stops and ends.
    for (uint8_t m = 0; m <= GameDefinition::MODES; ++m) {
        doneWhen[m] = UINT16_MAX;
        for (uint8_t k = 0; k < GameInterpreter::START_EVENTS; ++k) {
            startWhen[m][k] = UINT16_MAX;
            stopWhen[m][k] = UINT16_MAX;
        }
    }
    for (uint8_t m = 0; m < d->modeCount; ++m) {
        const GameDefinition::Mode& dm = d->modes[m];
        const GameDefinition::Texts lists[] = {dm.startOn, dm.stopOn};
        for (uint8_t which = 0; which < 2; ++which) {
            uint8_t k = 0;
            for (uint16_t t = 0; t < lists[which].count; ++t) {
                Alternative parts[GameInterpreter::START_EVENTS];
                const uint8_t n = splitEvents(d->texts[lists[which].first + t], false, parts,
                                              GameInterpreter::START_EVENTS);
                for (uint8_t p = 0; p < n && k < GameInterpreter::START_EVENTS; ++p, ++k) {
                    size_t length = 0;
                    const char* condition = joined(parts[p], length);
                    const uint16_t line =
                        condition == nullptr
                            ? UINT16_MAX
                            : addLine(condition, length, m, false, Owner::CONDITION, m, dm.at);
                    (which == 0 ? startWhen : stopWhen)[m][k] = line;
                }
            }
        }
        if (dm.doneWhen != nullptr) {
            doneWhen[m] =
                addLine(dm.doneWhen, strlen(dm.doneWhen), m, false, Owner::CONDITION, m, dm.at);
        }
        if (dm.timeoutLine != nullptr) {
            addLine(dm.timeoutLine, strlen(dm.timeoutLine), m, false, Owner::VALUE, m, dm.at);
        }
    }
    for (uint8_t i = 0; i < d->lampCount; ++i) {
        const GameDefinition::ModeLamp& l = d->lamps[i];
        lampWhen[i] =
            l.when == nullptr || l.mode >= d->modeCount
                ? UINT16_MAX
                : addLine(l.when, strlen(l.when), l.mode, false, Owner::CONDITION, i, l.at);
    }
    // The values and conditions of the objects.
    for (uint8_t i = 0; i < d->objectCount; ++i) {
        const GameDefinition::Object& o = d->objects[i];
        for (uint8_t k = 0; k < AwardList::AWARDS_MAX; ++k) {
            awardWhen[i][k] = UINT16_MAX;
        }
        const char* values[] = {o.line, o.msLine, o.toLine};
        for (const char* v : values) {
            if (v != nullptr) {
                addLine(v, strlen(v), o.mode, false, Owner::VALUE, i, o.at);
            }
        }
        for (uint16_t k = 0; k < o.conditions.count; ++k) {
            const char* c = d->texts[o.conditions.first + k];
            if (c == nullptr) {
                continue;
            }
            const uint16_t line = addLine(c, strlen(c), o.mode, false, Owner::CONDITION, i, o.at);
            if (o.kind == RuleKind::AWARDS && k < AwardList::AWARDS_MAX) {
                awardWhen[i][k] = line;
            }
        }
        const GameDefinition::Texts lists[] = {o.texts, o.breaks};
        for (uint8_t which = 0; which < 2; ++which) {
            if (o.kind != RuleKind::COUNTER && o.kind != RuleKind::ACCRUAL &&
                o.kind != RuleKind::SEQUENCE) {
                continue;
            }
            for (uint16_t t = 0; t < lists[which].count; ++t) {
                Alternative parts[OBJECT_EVENTS];
                const uint8_t n =
                    splitEvents(d->texts[lists[which].first + t], false, parts, OBJECT_EVENTS);
                for (uint8_t p = 0; p < n; ++p) {
                    size_t length = 0;
                    const char* condition = joined(parts[p], length);
                    if (condition != nullptr) {
                        addLine(condition, length, o.mode, false, Owner::CONDITION, i, o.at);
                    }
                }
            }
        }
    }
}

void RuleAnalysis::readGoals() {
    // The goals and the conditions of the rule card read the picked choices, so they count among
    // the lines that read an option.
    const GameDefinition::Goal& g = d->goal;
    goalWhen = g.reach == nullptr ? UINT16_MAX
                                  : addLine(g.reach, strlen(g.reach), GameDefinition::GAME, false,
                                            Owner::CONDITION, 0, g.at);
    for (uint8_t o = 0; o < GameDefinition::OPTIONS; ++o) {
        for (uint8_t c = 0; c < GameDefinition::CHOICES; ++c) {
            choiceGoalWhen[o][c] = UINT16_MAX;
        }
    }
    for (uint8_t o = 0; o < d->optionCount; ++o) {
        for (uint8_t c = 0; c < d->options[o].choiceCount; ++c) {
            const GameDefinition::Goal& cg = d->options[o].choices[c].goal;
            if (cg.reach != nullptr) {
                choiceGoalWhen[o][c] = addLine(cg.reach, strlen(cg.reach), GameDefinition::GAME,
                                               false, Owner::CONDITION, 0, cg.at);
            }
        }
    }
    for (uint8_t i = 0; i < d->cardCount; ++i) {
        const GameDefinition::CardLine& line = d->card[i];
        if (line.when != nullptr) {
            addLine(line.when, strlen(line.when), GameDefinition::GAME, false, Owner::CONDITION, i,
                    line.at);
        }
    }
}

void RuleAnalysis::readObjects() {
    for (uint8_t i = 0; i < d->objectCount; ++i) {
        const GameDefinition::Object& o = d->objects[i];
        objectEventCount[i] = 0;
        breakCount[i] = 0;
        if (o.kind == RuleKind::SHOT) {
            EventMatch hit;
            if (o.event != nullptr && game->resolveEvent(o.event, hit)) {
                objectEvents[i][0] = hit;
                objectEventCount[i] = 1;
            }
            continue;
        }
        if (o.kind != RuleKind::COUNTER && o.kind != RuleKind::ACCRUAL &&
            o.kind != RuleKind::SEQUENCE) {
            continue;
        }
        const GameDefinition::Texts lists[] = {o.texts, o.breaks};
        for (uint8_t which = 0; which < 2; ++which) {
            for (uint16_t t = 0; t < lists[which].count; ++t) {
                Alternative parts[OBJECT_EVENTS];
                const uint8_t n =
                    splitEvents(d->texts[lists[which].first + t], false, parts, OBJECT_EVENTS);
                for (uint8_t p = 0; p < n; ++p) {
                    char name[NAME_BYTES];
                    EventMatch match;
                    if (parts[p].nameLength >= sizeof name) {
                        continue;
                    }
                    memcpy(name, parts[p].name, parts[p].nameLength);
                    name[parts[p].nameLength] = '\0';
                    if (!game->resolveEvent(name, match, o.mode)) {
                        continue;
                    }
                    if (which == 0 && objectEventCount[i] < OBJECT_EVENTS) {
                        objectEvents[i][objectEventCount[i]++] = match;
                    } else if (which == 1 && breakCount[i] < OBJECT_EVENTS) {
                        breaks[i][breakCount[i]++] = match;
                    }
                }
            }
        }
    }
}

bool RuleAnalysis::lineRuns(const Line& line) const {
    switch (line.owner) {
    case Owner::PHASE:
        return true;
    case Owner::HANDLER:
        return defRuns[line.of];
    default:
        return false;
    }
}

bool RuleAnalysis::is(const Line& line, const char* command) const {
    return line.command != nullptr && same(line.command, line.commandLength, command);
}

uint8_t RuleAnalysis::lineMode(const Line& line) const {
    return line.mode == GameDefinition::GAME ? game->baseMode : line.mode;
}

uint8_t RuleAnalysis::wordObject(const Line& line, uint8_t position, RuleKind kind) const {
    if (position >= ARGUMENTS || line.words[position] == nullptr) {
        return UINT8_MAX;
    }
    return game->findObject(kind, line.words[position], line.wordLengths[position], lineMode(line));
}

uint8_t RuleAnalysis::wordMode(const Line& line) const {
    if (line.words[0] == nullptr) {
        return lineMode(line);
    }
    return game->findMode(line.words[0], line.wordLengths[0]);
}

uint8_t RuleAnalysis::wordGroup(const Line& line) const {
    if (line.words[0] == nullptr) {
        return UINT8_MAX;
    }
    return game->findGroup(line.words[0], line.wordLengths[0]);
}

bool RuleAnalysis::constantArgument(const Line& line, uint8_t index, int64_t& out) const {
    const char* at = nullptr;
    size_t size = 0;
    return argumentOf(line.text, line.length, index, at, size) && constantOf(at, size, out);
}

bool RuleAnalysis::placeArgument(const Line& line, int64_t& place) const {
    // A light's place follows its color, among the words of its style and its period. An
    // unlight's place follows its shot.
    const uint8_t from = is(line, "light") ? 2 : 1;
    for (uint8_t i = from; i < ARGUMENTS + 1; ++i) {
        const char* at = nullptr;
        size_t size = 0;
        if (!argumentOf(line.text, line.length, i, at, size)) {
            return false;
        }
        if (constantOf(at, size, place)) {
            return true;
        }
        if (at[0] == '(') {
            return false;
        }
    }
    return false;
}

void RuleAnalysis::mark(bool& flag) {
    if (!flag) {
        flag = true;
        changed = true;
    }
}

void RuleAnalysis::markBit(uint8_t* bits, uint16_t i) {
    if (!has(bits, i)) {
        set(bits, i);
        changed = true;
    }
}

void RuleAnalysis::light(uint8_t object, uint8_t mode) {
    if (object == UINT8_MAX || object >= d->objectCount) {
        return;
    }
    markBit(litBy[object], mode);
    if (d->objects[object].kind != RuleKind::GROUP) {
        return;
    }
    const GameDefinition::Object& g = d->objects[object];
    for (uint16_t k = 0; k < g.texts.count; ++k) {
        const char* name = d->texts[g.texts.first + k];
        const uint8_t s = game->findObject(RuleKind::SHOT, name, strlen(name));
        if (s != UINT8_MAX) {
            markBit(litBy[s], mode);
        }
    }
}

void RuleAnalysis::applyLine(const Line& line) {
    if (line.command == nullptr) {
        if (line.target != VariableStore::NONE) {
            mark(written[line.target]);
            if (!line.constant) {
                mark(unknownWrite[line.target]);
            }
        }
        return;
    }
    const uint8_t own = lineMode(line);
    if (is(line, "start")) {
        const uint8_t m = wordMode(line);
        if (m != UINT8_MAX) {
            mark(started[m]);
            return;
        }
        const uint8_t g = wordGroup(line);
        int64_t place = -1;
        const bool fixed = constantArgument(line, 1, place);
        for (uint8_t k = 0; g != UINT8_MAX && k < game->modeCount; ++k) {
            if (game->leaderOf(k) == g && (!fixed || game->placeInGroup(k) == place)) {
                mark(started[k]);
            }
        }
    } else if (is(line, "stop") || is(line, "complete")) {
        const uint8_t m = wordMode(line);
        if (m != UINT8_MAX) {
            mark(is(line, "stop") ? stopped[m] : completed[m]);
        }
    } else if (is(line, "timer.start") || is(line, "timer.restart")) {
        const uint8_t t = wordObject(line, 0, RuleKind::TIMER);
        if (t != UINT8_MAX) {
            mark(timerStarted[t]);
        }
    } else if (is(line, "advance")) {
        uint8_t o = wordObject(line, 0, RuleKind::COUNTER);
        o = o != UINT8_MAX ? o : wordObject(line, 0, RuleKind::ACCRUAL);
        if (o != UINT8_MAX) {
            mark(advanced[o]);
        }
    } else if (is(line, "award")) {
        const uint8_t o = wordObject(line, 0, RuleKind::AWARDS);
        if (o != UINT8_MAX) {
            mark(awarded[o]);
        }
    } else if (is(line, "hurry.start")) {
        const uint8_t o = wordObject(line, 0, RuleKind::HURRY);
        if (o != UINT8_MAX) {
            mark(hurried[o]);
        }
    } else if (is(line, "light") || is(line, "light_random") || is(line, "rove")) {
        uint8_t o = wordObject(line, 0, RuleKind::SHOT);
        o = o != UINT8_MAX ? o : wordObject(line, 0, RuleKind::GROUP);
        light(o, own);
    } else if (is(line, "raise")) {
        const uint8_t r = line.words[0] == nullptr
                              ? UINT8_MAX
                              : game->findRaised(line.words[0], line.wordLengths[0]);
        if (r != UINT8_MAX) {
            mark(raisesRaised[r]);
            allow(game->raised[r].id);
        }
    } else if (is(line, "ball.add")) {
        mark(ballAdds);
    }
}

// --- Conditions -------------------------------------------------------------------------------

bool RuleAnalysis::constantValues(uint8_t variable, int64_t* values, uint8_t& count) const {
    const GameDefinition::Variable& v = d->variables[variable];
    count = 0;
    // A machine variable comes from the machine's file, and a list or a changed value may hold
    // anything once a line that runs changes it.
    if (v.scope == Scope::MACHINE || unknownWrite[variable] || (v.size > 1 && written[variable])) {
        return false;
    }
    values[count++] = v.start;
    // A choice of an option gives the variable another start value for its game.
    for (uint8_t i = 0; i < d->presetCount; ++i) {
        const GameDefinition::Preset& p = d->presets[i];
        bool known = strcmp(p.variable, v.name) != 0;
        for (uint8_t k = 0; k < count && !known; ++k) {
            known = values[k] == p.value;
        }
        if (known) {
            continue;
        }
        if (count >= VALUES_MAX) {
            return false;
        }
        values[count++] = p.value;
    }
    if (v.size > 1 || !written[variable]) {
        return true;
    }
    for (uint16_t i = 0; i < lineCount; ++i) {
        const Line& l = lines[i];
        if (l.target != variable || !l.constant || !lineRuns(l)) {
            continue;
        }
        bool known = false;
        for (uint8_t k = 0; k < count; ++k) {
            known = known || values[k] == l.value;
        }
        if (known) {
            continue;
        }
        if (count >= VALUES_MAX) {
            return false;
        }
        values[count++] = l.value;
    }
    return true;
}

RuleAnalysis::Truth RuleAnalysis::truth(uint16_t at) {
    if (at == UINT16_MAX || at >= lineCount) {
        return Truth::UNKNOWN;
    }
    const Line& line = lines[at];
    if (!line.compiled || line.dynamic) {
        return Truth::UNKNOWN;
    }
    // Each variable and each setting the condition reads, with the values it takes.
    uint8_t keys[VariableStore::VARIABLES + GameDefinition::SETTINGS];
    int64_t values[VariableStore::VARIABLES + GameDefinition::SETTINGS][VALUES_MAX];
    uint8_t counts[VariableStore::VARIABLES + GameDefinition::SETTINGS];
    uint8_t n = 0;
    uint32_t combinations = 1;
    for (uint8_t v = 0; v < d->variableCount; ++v) {
        if (!has(line.reads, v)) {
            continue;
        }
        if (!constantValues(v, values[n], counts[n])) {
            return Truth::UNKNOWN;
        }
        keys[n] = v;
        combinations *= counts[n];
        ++n;
    }
    const uint8_t variables = n;
    for (uint8_t s = 0; s < d->settingCount; ++s) {
        if ((uint32_t(line.settingsRead) >> s & 1U) == 0) {
            continue;
        }
        const GameDefinition::Setting& setting = d->settings[s];
        const int64_t span = int64_t(setting.max) - setting.min + 1;
        if (span < 1 || span > VALUES_MAX) {
            return Truth::UNKNOWN;
        }
        keys[n] = s;
        counts[n] = uint8_t(span);
        for (int64_t k = 0; k < span; ++k) {
            values[n][k] = setting.min + k;
        }
        combinations *= counts[n];
        ++n;
    }
    if (combinations > COMBINATIONS) {
        return Truth::UNKNOWN;
    }
    GameInterpreter::Names resolve(*game, lineMode(line));
    const CompileResult r = compileExpression(line.text, line.length, resolve, code, sizeof code);
    if (!r.ok) {
        return Truth::UNKNOWN;
    }
    Settings reader(*game);
    bool anyTrue = false;
    bool anyFalse = false;
    uint8_t digit[VariableStore::VARIABLES + GameDefinition::SETTINGS] = {};
    for (uint32_t c = 0; c < combinations; ++c) {
        prepareScratch();
        for (uint8_t k = 0; k < n; ++k) {
            if (k >= variables) {
                reader.values[keys[k]] = values[k][digit[k]];
            } else {
                scratch.set(game->store.slot(keys[k]), values[k][digit[k]]);
            }
        }
        ExpressionContext context{scratch, nullptr, 0, &reader, nullptr};
        const bool holds = runExpression(code, context) != 0;
        anyTrue = anyTrue || holds;
        anyFalse = anyFalse || !holds;
        // The next combination, counted like the digits of a number.
        for (uint8_t k = 0; k < n; ++k) {
            if (++digit[k] < counts[k]) {
                break;
            }
            digit[k] = 0;
        }
    }
    prepareScratch();
    return anyTrue && !anyFalse ? Truth::ALWAYS : (!anyTrue ? Truth::NEVER : Truth::UNKNOWN);
}

bool RuleAnalysis::mayHold(uint16_t line) {
    return line == UINT16_MAX || truth(line) != Truth::NEVER;
}

void RuleAnalysis::unchanged(uint16_t at, char* out, size_t room) const {
    // Names the variables of a condition that no line that runs changes.
    out[0] = '\0';
    size_t used = 0;
    const Line& line = lines[at];
    for (uint8_t v = 0; v < d->variableCount && used < room; ++v) {
        if (has(line.reads, v) && !written[v]) {
            const int n = snprintf(out + used, room - used, "%s\"%s\"", used == 0 ? "" : ", ",
                                   d->variables[v].name);
            used += n > 0 ? size_t(n) : 0;
        }
    }
    if (used == 0) {
        snprintf(out, room, "its values");
    }
}

// --- The graph --------------------------------------------------------------------------------

void RuleAnalysis::allow(EventId id) {
    if (id < EVENTS && !can[id]) {
        can[id] = true;
        changed = true;
    }
}

bool RuleAnalysis::sourceRange(EventId id, int32_t& low, int32_t& high) const {
    if (id < PINBALL_EVENT_TYPES) {
        low = PINBALL_SOURCES[id].low;
        high = PINBALL_SOURCES[id].high;
        // The machine config names the bells and the targets.
        if (id == EventId(EventType::BELL_HIT)) {
            high = hits.bells;
        } else if (id == EventId(EventType::TARGET_HIT)) {
            high = hits.targets;
        }
        return low <= high;
    }
    uint8_t n = 0;
    const uint8_t m = modeOf(id, n);
    if (m != UINT8_MAX && n >= GROUP_STARTED) {
        uint8_t members = 0;
        for (uint8_t k = 0; k < game->modeCount; ++k) {
            members = uint8_t(members + (game->leaderOf(k) == m ? 1 : 0));
        }
        low = 0;
        high = int32_t(members) - 1;
        return true;
    }
    const uint8_t o = objectOf(id, n);
    if (o == UINT8_MAX) {
        return false;
    }
    const GameDefinition::Object& object = d->objects[o];
    switch (object.kind) {
    case RuleKind::COUNTER:
        low = 1;
        high = objectEventCount[o];
        return n == COUNTER_COUNTED;
    case RuleKind::SEQUENCE:
        low = 1;
        high = objectEventCount[o];
        return n == SEQUENCE_ADVANCED || n == SEQUENCE_DONE;
    case RuleKind::COMBO:
        low = 1;
        high = int32_t(object.texts.count);
        return n == COMBO_ADVANCED;
    case RuleKind::AWARDS:
        low = 0;
        high = object.target - 1;
        return true;
    case RuleKind::GROUP:
        low = 0;
        high = int32_t(object.texts.count) - 1;
        return n == GROUP_HIT || n == GROUP_COLLECTED;
    case RuleKind::CHOICE:
        low = 0;
        high = int32_t(object.texts.count) - 1;
        return true;
    default:
        return false;
    }
}

bool RuleAnalysis::sourceComes(EventId id, int16_t source) const {
    int32_t low = 0;
    int32_t high = 0;
    return source == EventMatch::ANY || !sourceRange(id, low, high) ||
           (source >= low && source <= high);
}

uint8_t RuleAnalysis::objectOf(EventId id, uint8_t& event) const {
    for (uint8_t i = 0; i < d->objectCount; ++i) {
        const GameInterpreter::Object& o = game->objects[i];
        const uint8_t count = eventCount(i);
        if (id >= o.firstEvent && id < o.firstEvent + count) {
            event = uint8_t(id - o.firstEvent);
            return i;
        }
    }
    return UINT8_MAX;
}

uint8_t RuleAnalysis::modeOf(EventId id, uint8_t& event) const {
    for (uint8_t m = 0; m < game->modeCount; ++m) {
        const EventId first = game->modes[m].firstEvent;
        if (id >= first && id < first + MODE_EVENTS) {
            event = uint8_t(id - first);
            return m;
        }
    }
    return UINT8_MAX;
}

uint8_t RuleAnalysis::eventCount(uint8_t object) const {
    uint8_t n = 0;
    const uint8_t kind = uint8_t(d->objects[object].kind);
    while (n < KIND_EVENTS_MAX && KIND_EVENT_WORDS[kind][n] != nullptr) {
        ++n;
    }
    return n;
}

bool RuleAnalysis::groupHas(uint8_t group, uint8_t shot) const {
    const GameDefinition::Object& g = d->objects[group];
    for (uint16_t k = 0; k < g.texts.count; ++k) {
        const char* name = d->texts[g.texts.first + k];
        if (game->findObject(RuleKind::SHOT, name, strlen(name)) == shot) {
            return true;
        }
    }
    return false;
}

bool RuleAnalysis::litByAny(uint8_t object) const {
    for (uint16_t i = 0; i < MODE_BYTES; ++i) {
        if (litBy[object][i] != 0) {
            return true;
        }
    }
    return false;
}

bool RuleAnalysis::reachesMode(uint16_t h) const {
    // A collection, and a group's completion and clearing, reach the mode whose lights they took.
    const GameInterpreter::Handler& handler = game->handlers[h];
    uint8_t n = 0;
    const uint8_t o = objectOf(handler.match.id, n);
    if (o == UINT8_MAX) {
        return true;
    }
    const RuleKind kind = d->objects[o].kind;
    const bool layered = (kind == RuleKind::SHOT && n == SHOT_COLLECTED) ||
                         (kind == RuleKind::GROUP &&
                          (n == GROUP_COMPLETE || n == GROUP_CLEARED || n == GROUP_COLLECTED));
    if (!layered || has(litBy[o], handler.mode)) {
        return true;
    }
    // A group's collection reaches the mode that lit one of its shots alone as well.
    for (uint8_t s = 0; kind == RuleKind::GROUP && s < d->objectCount; ++s) {
        if (d->objects[s].kind == RuleKind::SHOT && groupHas(o, s) && has(litBy[s], handler.mode)) {
            return true;
        }
    }
    return false;
}

bool RuleAnalysis::eventComes(const EventMatch& match) const {
    return possible(match.id) && sourceComes(match.id, match.source);
}

bool RuleAnalysis::handlerRuns(uint16_t h) {
    const GameInterpreter::Handler& handler = game->handlers[h];
    return reached[handler.mode] && eventComes(handler.match) && reachesMode(h) &&
           mayHold(handlerWhen[h]) && mayHold(handlerAlso[h]);
}

bool RuleAnalysis::startCan(uint8_t mode, uint8_t k, bool stop) {
    const GameInterpreter::ModeRun& run = game->modes[mode];
    const EventMatch& match = stop ? run.stopOn[k] : run.startOn[k];
    return eventComes(match) && mayHold(stop ? stopWhen[mode][k] : startWhen[mode][k]);
}

bool RuleAnalysis::startsWithPlay(uint8_t mode) const {
    const GameInterpreter::ModeRun& run = game->modes[mode];
    return run.base || run.runsPlay || run.bonus;
}

bool RuleAnalysis::anyEvent(uint8_t object) const {
    for (uint8_t k = 0; k < objectEventCount[object]; ++k) {
        if (eventComes(objectEvents[object][k])) {
            return true;
        }
    }
    return false;
}

void RuleAnalysis::raiseModes() {
    for (uint8_t m = 0; m < game->modeCount; ++m) {
        if (!reached[m]) {
            continue;
        }
        const GameInterpreter::ModeRun& run = game->modes[m];
        const EventId e = run.firstEvent;
        const uint8_t lead = game->leaderOf(m);
        const EventId g = lead == UINT8_MAX ? NO_EVENT : game->modes[lead].firstEvent;
        allow(EventId(e + MODE_STARTED));
        if (g != NO_EVENT) {
            allow(EventId(g + GROUP_STARTED));
        }
        if (run.base) {
            continue;
        }
        if ((doneWhen[m] != UINT16_MAX && mayHold(doneWhen[m])) || completed[m]) {
            allow(EventId(e + MODE_COMPLETED));
            allow(EventId(e + MODE_ENDED));
            if (g != NO_EVENT) {
                allow(EventId(g + GROUP_COMPLETED));
                allow(EventId(g + GROUP_ENDED));
            }
        }
        if (fails(m)) {
            allow(EventId(e + MODE_FAILED));
            allow(EventId(e + MODE_ENDED));
            if (g != NO_EVENT) {
                allow(EventId(g + GROUP_FAILED));
                allow(EventId(g + GROUP_ENDED));
            }
        }
        if (run.timeout != UINT8_MAX) {
            allow(EventId(e + MODE_TIMED_OUT));
        }
    }
}

bool RuleAnalysis::fails(uint8_t m, bool ballEnds) {
    const GameInterpreter::ModeRun& run = game->modes[m];
    if (run.base) {
        return false;
    }
    if (run.timeout != UINT8_MAX || stopped[m] || (ballEnds && !run.runsPlay)) {
        return true;
    }
    for (uint8_t k = 0; k < run.stopCount; ++k) {
        if (startCan(m, k, true)) {
            return true;
        }
    }
    return false;
}

void RuleAnalysis::raiseObjects() {
    for (uint8_t i = 0; i < d->objectCount; ++i) {
        const GameDefinition::Object& o = d->objects[i];
        const EventId e = game->objects[i].firstEvent;
        const bool active = o.mode == GameDefinition::GAME || reached[o.mode];
        switch (o.kind) {
        case RuleKind::TIMER:
            if (active && timerStarted[i]) {
                allow(EventId(e + TIMER_DONE));
                if (o.tickMs > 0) {
                    allow(EventId(e + TIMER_TICK));
                }
            }
            break;
        case RuleKind::COUNTER:
        case RuleKind::ACCRUAL:
            if (active && (anyEvent(i) || advanced[i])) {
                allow(EventId(e + COUNTER_COUNTED));
                allow(EventId(e + COUNTER_DONE));
            }
            break;
        case RuleKind::SEQUENCE:
            if (active && anyEvent(i)) {
                allow(EventId(e + SEQUENCE_ADVANCED));
                allow(EventId(e + SEQUENCE_DONE));
                if (o.ms > 0 || breakCount[i] > 0) {
                    allow(EventId(e + SEQUENCE_BROKEN));
                }
            }
            break;
        case RuleKind::SHOT:
            if (anyEvent(i)) {
                allow(EventId(e + SHOT_HIT));
                if (litByAny(i)) {
                    allow(EventId(e + SHOT_COLLECTED));
                }
            }
            break;
        case RuleKind::GROUP:
            for (uint8_t s = 0; s < d->objectCount; ++s) {
                if (d->objects[s].kind != RuleKind::SHOT || !groupHas(i, s)) {
                    continue;
                }
                const EventId se = game->objects[s].firstEvent;
                if (possible(EventId(se + SHOT_HIT))) {
                    allow(EventId(e + GROUP_HIT));
                }
                if (possible(EventId(se + SHOT_COLLECTED))) {
                    allow(EventId(e + GROUP_COLLECTED));
                }
                if (litByAny(s)) {
                    allow(EventId(e + GROUP_COMPLETE));
                    allow(EventId(e + GROUP_CLEARED));
                }
            }
            break;
        case RuleKind::AWARDS:
            if (active && awarded[i]) {
                allow(e);
            }
            break;
        case RuleKind::HURRY:
            if ((active && o.mode != GameDefinition::GAME) || hurried[i]) {
                allow(e);
                const uint8_t v = game->store.find(o.name, strlen(o.name));
                if (v != VariableStore::NONE) {
                    mark(written[v]);
                    mark(unknownWrite[v]);
                }
            }
            break;
        case RuleKind::COMBO:
            for (uint16_t k = 0; k < o.texts.count; ++k) {
                const char* name = d->texts[o.texts.first + k];
                const uint8_t s = game->findObject(RuleKind::SHOT, name, strlen(name));
                const uint8_t which = o.flag ? SHOT_HIT : SHOT_COLLECTED;
                if (s != UINT8_MAX && possible(EventId(game->objects[s].firstEvent + which))) {
                    allow(EventId(e + COMBO_ADVANCED));
                    allow(EventId(e + COMBO_BROKEN));
                }
            }
            break;
        case RuleKind::CHOICE:
            if (active) {
                allow(e);
            }
            break;
        }
    }
    // A button raises its event while a mode that shows it runs.
    for (uint8_t m = 0; m < d->modeCount; ++m) {
        const char* slide = d->modes[m].slide;
        if (!reached[m] || slide == nullptr) {
            continue;
        }
        char path[NAME_BYTES];
        snprintf(path, sizeof path, "%s/%s", game->id(), slide);
        const SlideLayout* layout = game->machine->slides.find(path);
        for (uint16_t i = 0; layout != nullptr && i < layout->size(); ++i) {
            const SlideWidget& w = (*layout)[i];
            const uint8_t b =
                w.kind == WidgetKind::BUTTON ? game->findButton(w.name, strlen(w.name)) : UINT8_MAX;
            if (b != UINT8_MAX) {
                allow(game->buttons[b].pressed);
            }
        }
    }
    if (ballAdds) {
        allow(EventId(GameInterpreter::FIRST_RAISED + MULTIBALL_STARTED));
        allow(EventId(GameInterpreter::FIRST_RAISED + MULTIBALL_ENDED));
    }
    // A goal with a condition may hold in any game whose setup names it.
    bool reachable = d->goal.reach != nullptr;
    for (uint8_t o = 0; o < d->optionCount; ++o) {
        for (uint8_t c = 0; c < d->options[o].choiceCount; ++c) {
            reachable = reachable || d->options[o].choices[c].goal.reach != nullptr;
        }
    }
    if (reachable) {
        allow(EventId(GameInterpreter::FIRST_RAISED + GOAL_REACHED));
    }
}

void RuleAnalysis::reachAll() {
    for (uint8_t m = 0; m < game->modeCount; ++m) {
        reached[m] = startsWithPlay(m);
    }
    for (EventId id = 0; id < PINBALL_EVENT_TYPES; ++id) {
        can[id] = true;
    }
    can[GameInterpreter::FIRST_RAISED + PLAY_STARTED] = true;
    can[GameInterpreter::FIRST_RAISED + BALL_ENDED] = true;
    can[GameInterpreter::FIRST_RAISED + BALL_LAUNCHED] = true;
    // What the reachable parts make possible grows until a pass adds nothing.
    do {
        changed = false;
        for (uint16_t i = 0; i < lineCount; ++i) {
            if (lines[i].action && lineRuns(lines[i])) {
                applyLine(lines[i]);
            }
        }
        raiseModes();
        raiseObjects();
        for (uint8_t m = 0; m < game->modeCount; ++m) {
            if (reached[m]) {
                continue;
            }
            bool can = started[m];
            for (uint8_t k = 0; k < game->modes[m].startCount && !can; ++k) {
                can = startCan(m, k, false);
            }
            if (can) {
                mark(reached[m]);
            }
        }
        for (uint16_t h = 0; h < handlersRead; ++h) {
            if (!runs[h] && handlerRuns(h)) {
                runs[h] = true;
                defRuns[defOf[h]] = true;
                changed = true;
            }
        }
    } while (changed);
}

// --- Names and places ---------------------------------------------------------------------------

bool RuleAnalysis::eventName(const GameInterpreter& game, EventId id, char* out, size_t room) {
    const GameDefinition& d = game.definition;
    if (id < PINBALL_EVENT_TYPES) {
        snprintf(out, room, "%s", PINBALL_EVENT_NAMES[id]);
        return true;
    }
    if (id >= GameInterpreter::FIRST_RAISED &&
        id < GameInterpreter::FIRST_RAISED + sizeof PLAY_EVENTS / sizeof PLAY_EVENTS[0]) {
        snprintf(out, room, "%s", PLAY_EVENTS[id - GameInterpreter::FIRST_RAISED]);
        return true;
    }
    for (uint8_t m = 0; m < game.modeCount; ++m) {
        const GameInterpreter::ModeRun& run = game.modes[m];
        if (id < run.firstEvent || id >= run.firstEvent + MODE_EVENTS) {
            continue;
        }
        const uint8_t n = uint8_t(id - run.firstEvent);
        const char* group = run.group == nullptr ? run.name : run.group;
        switch (n) {
        case MODE_COMPLETED:
            snprintf(out, room, "mode.%s.completed", run.name);
            return true;
        case MODE_FAILED:
            snprintf(out, room, "mode.%s.failed", run.name);
            return true;
        case MODE_TIMED_OUT:
            snprintf(out, room, "timer.%s.done", run.name);
            return true;
        case MODE_STARTED:
            snprintf(out, room, "mode.%s.started", run.name);
            return true;
        case MODE_ENDED:
            snprintf(out, room, "mode.%s.ended", run.name);
            return true;
        case GROUP_STARTED:
            snprintf(out, room, "mode.%s.started", group);
            return true;
        case GROUP_COMPLETED:
            snprintf(out, room, "mode.%s.completed", group);
            return true;
        case GROUP_FAILED:
            snprintf(out, room, "mode.%s.failed", group);
            return true;
        case GROUP_ENDED:
            snprintf(out, room, "mode.%s.ended", group);
            return true;
        default:
            break;
        }
    }
    for (uint8_t i = 0; i < d.objectCount; ++i) {
        const GameInterpreter::Object& o = game.objects[i];
        const uint8_t kind = uint8_t(o.kind);
        for (uint8_t n = 0; n < KIND_EVENTS_MAX && KIND_EVENT_WORDS[kind][n] != nullptr; ++n) {
            if (id == o.firstEvent + n) {
                snprintf(out, room, "%s.%s.%s", KIND_WORDS[kind], o.name,
                         KIND_EVENT_WORDS[kind][n]);
                return true;
            }
        }
    }
    for (uint8_t b = 0; b < game.buttonCount; ++b) {
        if (game.buttons[b].pressed == id) {
            snprintf(out, room, "button.%s.pressed", game.buttons[b].name);
            return true;
        }
    }
    for (uint8_t r = 0; r < game.raisedCount; ++r) {
        if (game.raised[r].id == id) {
            snprintf(out, room, "%.*s", int(game.raised[r].length), game.raised[r].name);
            return true;
        }
    }
    snprintf(out, room, "?");
    return false;
}

uint8_t RuleAnalysis::eventsOf(const char* event) {
    Alternative parts[UINT8_MAX];
    return splitEvents(event == nullptr ? "" : event, true, parts, UINT8_MAX);
}

EntryPlace RuleAnalysis::handlerPlace(const GameInterpreter& game, uint16_t handler) {
    const GameDefinition& d = game.definition;
    // The interpreter makes a handler for each event a handler of a mode lists, in their order.
    uint16_t h = 0;
    for (uint16_t i = 0; i < d.handlerCount && handler < game.handlerCount; ++i) {
        if (d.handlers[i].mode >= d.modeCount) {
            continue;
        }
        h = uint16_t(h + eventsOf(d.handlers[i].event));
        if (handler < h) {
            return d.handlers[i].at;
        }
    }
    return EntryPlace{d.file, 0, 0};
}

const char* RuleAnalysis::name(EventId id, uint8_t which) {
    char* out = eventNames[which % NAME_SLOTS];
    eventName(*game, id, out, NAME_BYTES);
    return out;
}

const char* RuleAnalysis::modeName(uint8_t mode) const {
    return mode < game->modeCount ? game->modes[mode].name : "?";
}

EntryPlace RuleAnalysis::modePlace(uint8_t mode) const {
    return mode < d->modeCount ? d->modes[mode].at : EntryPlace{d->file, 0, 0};
}

void RuleAnalysis::warn(const EntryPlace& at, const Entry& entry, const char* format, ...) {
    va_list arguments;
    va_start(arguments, format);
    vsnprintf(text, sizeof text, format, arguments);
    va_end(arguments);
    const int length = entry.length < 0 ? int(strlen(entry.name)) : entry.length;
    if (entry.mode != nullptr) {
        snprintf(entryText, sizeof entryText, "%s %s/%.*s", entry.kind, entry.mode, length,
                 entry.name);
    } else {
        snprintf(entryText, sizeof entryText, "%s %.*s", entry.kind, length, entry.name);
    }
    FileProblem problem{at.file, at.line, at.column, text};
    problem.entry = entryText;
    if (hasAlso) {
        problem.alsoFile = also.file;
        problem.alsoLine = also.line;
        problem.alsoColumn = also.column;
    }
    hasAlso = false;
    report->found(problem);
    ++warningCount;
}

RuleAnalysis::Entry RuleAnalysis::handlerEntry(uint16_t definition) const {
    const GameDefinition::Handler& h = d->handlers[definition];
    return Entry{"handler", h.event == nullptr ? "" : h.event, -1, modeName(h.mode)};
}

RuleAnalysis::Entry RuleAnalysis::objectEntry(uint8_t object) const {
    return Entry{KIND_WORDS[uint8_t(d->objects[object].kind)], d->objects[object].name};
}

RuleAnalysis::Entry RuleAnalysis::lineEntry(const Line& line) const {
    if (line.owner == Owner::HANDLER) {
        return handlerEntry(line.of);
    }
    if (line.owner == Owner::PHASE) {
        return Entry{"phase", line.of == 0 ? "intro" : "post_game"};
    }
    return Entry{"mode", modeName(line.mode)};
}

RuleAnalysis::Entry RuleAnalysis::edgeEntry(const Edge& edge) const {
    if (edge.step == Step::OBJECT) {
        return objectEntry(uint8_t(edge.of));
    }
    if (edge.byMode) {
        return Entry{"mode", modeName(uint8_t(edge.of))};
    }
    return handlerEntry(defOf[edge.of]);
}

void RuleAnalysis::why(EventId id, char* out, size_t room) {
    uint8_t n = 0;
    const uint8_t m = modeOf(id, n);
    if (m != UINT8_MAX) {
        const GameInterpreter::ModeRun& run = game->modes[m];
        if (!reached[m]) {
            snprintf(out, room, "mode \"%s\" never starts", run.name);
        } else if (n == MODE_COMPLETED || n == GROUP_COMPLETED) {
            snprintf(out, room,
                     doneWhen[m] == UINT16_MAX ? "mode \"%s\" has no done_when and no complete"
                                               : "the done_when of mode \"%s\" never holds",
                     run.name);
        } else if (n == MODE_TIMED_OUT) {
            snprintf(out, room, "mode \"%s\" has no timeout", run.name);
        } else {
            snprintf(out, room,
                     "mode \"%s\" has no timeout, no stop_on and no stop and runs through Play",
                     run.name);
        }
        return;
    }
    const uint8_t o = objectOf(id, n);
    if (o != UINT8_MAX) {
        const GameDefinition::Object& object = d->objects[o];
        const char* kind = KIND_WORDS[uint8_t(object.kind)];
        if (object.mode != GameDefinition::GAME && !reached[object.mode]) {
            snprintf(out, room, "its mode \"%s\" never starts", modeName(object.mode));
        } else if (object.kind == RuleKind::TIMER) {
            snprintf(out, room, "nothing starts timer \"%s\"", object.name);
        } else if (object.kind == RuleKind::SHOT && n == SHOT_COLLECTED) {
            snprintf(out, room, "no mode lights shot \"%s\"", object.name);
        } else if (object.kind == RuleKind::GROUP && n != GROUP_HIT) {
            snprintf(out, room, "no mode lights a shot of group \"%s\"", object.name);
        } else if (object.kind == RuleKind::AWARDS) {
            snprintf(out, room, "no line that runs gives an award of \"%s\"", object.name);
        } else if (object.kind == RuleKind::HURRY) {
            snprintf(out, room, "nothing starts hurry-up \"%s\"", object.name);
        } else {
            snprintf(out, room, "no event that %s \"%s\" follows ever comes", kind, object.name);
        }
        return;
    }
    for (uint8_t r = 0; r < game->raisedCount; ++r) {
        if (game->raised[r].id != id) {
            continue;
        }
        // The mode of the first line that raises it, which shows why it never runs.
        for (uint16_t i = 0; i < actionEnd; ++i) {
            const Line& l = lines[i];
            if (is(l, "raise") && l.words[0] != nullptr &&
                game->findRaised(l.words[0], l.wordLengths[0]) == r) {
                if (!reached[lineMode(l)]) {
                    snprintf(out, room, "only \"%s\" raises it, and \"%s\" never starts",
                             modeName(lineMode(l)), modeName(lineMode(l)));
                } else {
                    snprintf(out, room, "the handler of \"%s\" that raises it never runs",
                             modeName(lineMode(l)));
                    also = l.at;
                    hasAlso = true;
                }
                return;
            }
        }
    }
    for (uint8_t b = 0; b < game->buttonCount; ++b) {
        if (game->buttons[b].pressed == id) {
            snprintf(out, room, "no mode that starts shows button \"%s\"", game->buttons[b].name);
            return;
        }
    }
    if (id == GameInterpreter::FIRST_RAISED + MULTIBALL_STARTED ||
        id == GameInterpreter::FIRST_RAISED + MULTIBALL_ENDED) {
        snprintf(out, room, "no line that runs adds a ball");
        return;
    }
    snprintf(out, room, "nothing raises it");
}

bool RuleAnalysis::namedInFiles(const char* word, size_t length, bool braces) const {
    for (size_t f = 0; f < fileCount; ++f) {
        const char* t = files[f].text;
        const size_t size = strlen(t);
        if (strncmp(files[f].path, "slides/", strlen("slides/")) == 0 ||
            strncmp(files[f].path, "templates/", strlen("templates/")) == 0) {
            if (standsIn(t, size, word, length)) {
                return true;
            }
            continue;
        }
        if (!braces) {
            continue;
        }
        // A figure in braces, as a card line's text or a step's shows it.
        for (const char* open = strchr(t, '{'); open != nullptr; open = strchr(open + 1, '{')) {
            const char* close = strchr(open, '}');
            if (close == nullptr) {
                break;
            }
            if (standsIn(open + 1, size_t(close - open - 1), word, length)) {
                return true;
            }
        }
    }
    return false;
}

// --- Reachability and conditions --------------------------------------------------------------

void RuleAnalysis::reportReach() {
    char reason[TEXT_BYTES / 2];
    for (uint8_t m = 0; m < d->modeCount; ++m) {
        if (reached[m]) {
            continue;
        }
        const GameInterpreter::ModeRun& run = game->modes[m];
        if (run.startCount == 0) {
            warn(d->modes[m].at, Entry{"mode", run.name},
                 "mode \"%s\" never starts: no start_on and no start names it", run.name);
            continue;
        }
        const EventMatch& first = run.startOn[0];
        if (!possible(first.id)) {
            why(first.id, reason, sizeof reason);
        } else if (!sourceComes(first.id, first.source)) {
            snprintf(reason, sizeof reason, "its source %d never comes", int(first.source));
        } else {
            snprintf(reason, sizeof reason, "its condition never holds");
        }
        warn(d->modes[m].at, Entry{"mode", run.name},
             "mode \"%s\" never starts: \"%s\" never comes, since %s%s", run.name, name(first.id),
             reason, run.startCount > 1 ? ", and no other start comes" : "");
    }
    for (uint16_t h = 0; h < handlersRead; ++h) {
        const GameInterpreter::Handler& handler = game->handlers[h];
        if (runs[h] || !reached[handler.mode] ||
            !sourceComes(handler.match.id, handler.match.source)) {
            continue;
        }
        const EntryPlace& at = d->handlers[defOf[h]].at;
        const Entry entry = handlerEntry(defOf[h]);
        const int length = int(handlerLength[h]);
        if (!possible(handler.match.id)) {
            why(handler.match.id, reason, sizeof reason);
            warn(at, entry, "handler \"%.*s\" never runs: %s", length, handlerText[h], reason);
        } else if (!reachesMode(h)) {
            warn(at, entry,
                 "handler \"%.*s\" never runs: a collection reaches only the mode whose light it "
                 "took, and \"%s\" lights none of it",
                 length, handlerText[h], modeName(handler.mode));
        } else {
            const uint16_t line =
                truth(handlerWhen[h]) == Truth::NEVER ? handlerWhen[h] : handlerAlso[h];
            char names[TEXT_BYTES / 2];
            unchanged(line, names, sizeof names);
            warn(at, entry,
                 "handler \"%.*s\" never runs: its condition \"%.*s\" never holds for %s", length,
                 handlerText[h], int(lines[line].length), lines[line].text, names);
        }
    }
    const char* phaseNames[] = {"intro", "post_game"};
    const GameDefinition::Phase* phases[] = {&d->intro, &d->postGame};
    for (uint8_t p = 0; p < 2; ++p) {
        if (phaseDone[p] != UINT16_MAX && truth(phaseDone[p]) == Truth::NEVER) {
            char names[TEXT_BYTES / 2];
            unchanged(phaseDone[p], names, sizeof names);
            warn(phases[p]->at, Entry{"phase", phaseNames[p]},
                 "%s never ends: its done_when \"%s\" never holds for %s", phaseNames[p],
                 phases[p]->doneWhen, names);
        }
    }
}

void RuleAnalysis::reportCondition(uint16_t line, const char* what, const char* owner,
                                   const Entry& entry) {
    if (line == UINT16_MAX) {
        return;
    }
    const Truth t = truth(line);
    const Line& l = lines[line];
    if (t == Truth::NEVER) {
        char names[TEXT_BYTES / 2];
        unchanged(line, names, sizeof names);
        warn(l.at, entry, "%s: %s \"%.*s\" never holds for %s", owner, what, int(l.length), l.text,
             names);
    }
}

void RuleAnalysis::reportConditions() {
    char owner[NAME_BYTES];
    for (uint8_t m = 0; m < d->modeCount; ++m) {
        if (!reached[m]) {
            continue;
        }
        snprintf(owner, sizeof owner, "mode \"%s\"", modeName(m));
        if (doneWhen[m] != UINT16_MAX && truth(doneWhen[m]) == Truth::ALWAYS) {
            const Line& l = lines[doneWhen[m]];
            warn(l.at, Entry{"mode", modeName(m)},
                 "%s: done_when \"%.*s\" holds as the mode starts, so it completes at once", owner,
                 int(l.length), l.text);
        } else {
            reportCondition(doneWhen[m], "done_when", owner, Entry{"mode", modeName(m)});
        }
        const GameInterpreter::ModeRun& run = game->modes[m];
        for (uint8_t k = 0; k < run.startCount; ++k) {
            if (eventComes(run.startOn[k])) {
                reportCondition(startWhen[m][k], "the condition of its start", owner,
                                Entry{"mode", modeName(m)});
            }
        }
        for (uint8_t k = 0; k < run.stopCount; ++k) {
            if (eventComes(run.stopOn[k])) {
                reportCondition(stopWhen[m][k], "the condition of its stop", owner,
                                Entry{"mode", modeName(m)});
            }
        }
    }
    for (uint8_t i = 0; i < d->lampCount; ++i) {
        if (d->lamps[i].mode < d->modeCount && reached[d->lamps[i].mode]) {
            snprintf(owner, sizeof owner, "lamp \"%s\" of \"%s\"", d->lamps[i].lamp,
                     modeName(d->lamps[i].mode));
            reportCondition(lampWhen[i], "when", owner,
                            Entry{"lamp", d->lamps[i].lamp, -1, modeName(d->lamps[i].mode)});
        }
    }
    for (uint8_t i = 0; i < d->objectCount; ++i) {
        const GameDefinition::Object& o = d->objects[i];
        if (o.kind != RuleKind::AWARDS || !awarded[i]) {
            continue;
        }
        snprintf(owner, sizeof owner, "awards \"%s\"", o.name);
        for (uint8_t k = 0; k < AwardList::AWARDS_MAX; ++k) {
            reportCondition(awardWhen[i][k], "the when of an award", owner, objectEntry(i));
        }
    }
}

// --- Event sources ----------------------------------------------------------------------------

void RuleAnalysis::reportSource(const EventMatch& match, const EntryPlace& at, const Entry& entry) {
    int32_t low = 0;
    int32_t high = 0;
    if (match.source == EventMatch::ANY || !sourceRange(match.id, low, high) ||
        (match.source >= low && match.source <= high)) {
        return;
    }
    warn(at, entry, "\"%s:%d\" never comes: \"%s\" comes from %ld to %ld", name(match.id),
         int(match.source), name(match.id, 1), long(low), long(high));
}

void RuleAnalysis::reportSources() {
    for (uint16_t h = 0; h < handlersRead; ++h) {
        reportSource(game->handlers[h].match, d->handlers[defOf[h]].at, handlerEntry(defOf[h]));
    }
    for (uint8_t m = 0; m < d->modeCount; ++m) {
        const GameInterpreter::ModeRun& run = game->modes[m];
        for (uint8_t k = 0; k < run.startCount; ++k) {
            reportSource(run.startOn[k], d->modes[m].at, Entry{"mode", run.name});
        }
        for (uint8_t k = 0; k < run.stopCount; ++k) {
            reportSource(run.stopOn[k], d->modes[m].at, Entry{"mode", run.name});
        }
    }
    for (uint8_t i = 0; i < d->objectCount; ++i) {
        for (uint8_t k = 0; k < objectEventCount[i]; ++k) {
            reportSource(objectEvents[i][k], d->objects[i].at, objectEntry(i));
        }
        for (uint8_t k = 0; k < breakCount[i]; ++k) {
            reportSource(breaks[i][k], d->objects[i].at, objectEntry(i));
        }
    }
    // A constant place in an action, which the firmware passes over without a word.
    for (uint16_t i = 0; i < lineCount; ++i) {
        const Line& l = lines[i];
        int64_t at = 0;
        if ((is(l, "light") || is(l, "unlight")) && placeArgument(l, at)) {
            const uint8_t g = wordObject(l, 0, RuleKind::GROUP);
            const int64_t shots = g == UINT8_MAX ? 0 : int64_t(d->objects[g].texts.count);
            if (g != UINT8_MAX && (at < 0 || at >= shots)) {
                warn(l.at, lineEntry(l),
                     "\"%.*s\": group \"%s\" has no shot at place %lld, it holds %lld",
                     int(l.length), l.text, d->objects[g].name, static_cast<long long>(at),
                     static_cast<long long>(shots));
            }
        } else if (is(l, "start") && constantArgument(l, 1, at)) {
            const uint8_t g = wordGroup(l);
            int64_t members = 0;
            for (uint8_t k = 0; g != UINT8_MAX && k < game->modeCount; ++k) {
                members += game->leaderOf(k) == g ? 1 : 0;
            }
            if (g != UINT8_MAX && (at < 0 || at >= members)) {
                warn(l.at, lineEntry(l),
                     "\"%.*s\": group \"%s\" has no mode at place %lld, it holds %lld",
                     int(l.length), l.text, game->modes[g].group, static_cast<long long>(at),
                     static_cast<long long>(members));
            }
        }
    }
}

// --- Unused parts -----------------------------------------------------------------------------

bool RuleAnalysis::heard(EventId id) const {
    for (uint16_t h = 0; h < handlersRead; ++h) {
        if (game->handlers[h].match.id == id) {
            return true;
        }
    }
    for (uint8_t m = 0; m < game->modeCount; ++m) {
        const GameInterpreter::ModeRun& run = game->modes[m];
        for (uint8_t k = 0; k < run.startCount; ++k) {
            if (run.startOn[k].id == id) {
                return true;
            }
        }
        for (uint8_t k = 0; k < run.stopCount; ++k) {
            if (run.stopOn[k].id == id) {
                return true;
            }
        }
    }
    for (uint8_t i = 0; i < d->objectCount; ++i) {
        for (uint8_t k = 0; k < objectEventCount[i]; ++k) {
            if (d->objects[i].kind != RuleKind::SHOT && objectEvents[i][k].id == id) {
                return true;
            }
        }
        for (uint8_t k = 0; k < breakCount[i]; ++k) {
            if (breaks[i][k].id == id) {
                return true;
            }
        }
    }
    return false;
}

bool RuleAnalysis::objectRead(uint8_t object) const {
    for (uint16_t i = 0; i < lineCount; ++i) {
        if (has(lines[i].objectsRead, object)) {
            return true;
        }
    }
    const GameDefinition::Object& o = d->objects[object];
    return namedInFiles(o.name, strlen(o.name), true);
}

bool RuleAnalysis::lineNames(uint8_t object) const {
    const GameDefinition::Object& o = d->objects[object];
    for (uint16_t i = 0; i < lineCount; ++i) {
        const Line& l = lines[i];
        for (uint8_t k = 0; l.command != nullptr && k < ARGUMENTS; ++k) {
            if (l.words[k] != nullptr && same(l.words[k], l.wordLengths[k], o.name)) {
                return true;
            }
        }
    }
    return false;
}

bool RuleAnalysis::cardNames(const char* word) const {
    for (uint8_t c = 0; c < d->cardCount; ++c) {
        const GameDefinition::CardLine& line = d->card[c];
        for (uint16_t k = 0; k < line.shots.count; ++k) {
            if (strcmp(d->texts[line.shots.first + k], word) == 0) {
                return true;
            }
        }
    }
    return false;
}

void RuleAnalysis::reportObjects() {
    for (uint8_t i = 0; i < d->objectCount; ++i) {
        const GameDefinition::Object& o = d->objects[i];
        const EventId first = game->objects[i].firstEvent;
        bool events = false;
        for (uint8_t n = 0; n < eventCount(i); ++n) {
            events = events || heard(EventId(first + n));
        }
        const char* kind = KIND_WORDS[uint8_t(o.kind)];
        switch (o.kind) {
        case RuleKind::SHOT: {
            bool inGroup = false;
            for (uint8_t g = 0; g < d->objectCount; ++g) {
                const RuleKind k = d->objects[g].kind;
                inGroup =
                    inGroup || ((k == RuleKind::GROUP || k == RuleKind::COMBO) && groupHas(g, i));
            }
            const bool named = lineNames(i) || inGroup || cardNames(o.name);
            // A shot the machine offers stays unused in a game that leaves it alone.
            if (!o.machine && !litByAny(i) && !named && !events && !objectRead(i)) {
                warn(o.at, objectEntry(i), "shot \"%s\": no mode lights it and nothing names it",
                     o.name);
            } else if (litByAny(i) && !events && !inGroup && !objectRead(i)) {
                warn(o.at, objectEntry(i),
                     "shot \"%s\": modes light it, but nothing takes its hit or collection",
                     o.name);
            }
            reportTwin(i);
            break;
        }
        case RuleKind::GROUP:
            if (!o.machine && !events && !lineNames(i) && !objectRead(i) && !cardNames(o.name)) {
                warn(o.at, objectEntry(i), "group \"%s\": nothing names it", o.name);
            }
            break;
        case RuleKind::HURRY:
            break;
        default:
            if (!events && !objectRead(i)) {
                warn(o.at, objectEntry(i), "%s \"%s\": nothing takes its events or reads it", kind,
                     o.name);
            }
            break;
        }
        if (o.kind == RuleKind::TIMER) {
            bool starts = false;
            for (uint16_t l = 0; l < lineCount; ++l) {
                const Line& line = lines[l];
                starts = starts || ((is(line, "timer.start") || is(line, "timer.restart")) &&
                                    wordObject(line, 0, RuleKind::TIMER) == i);
            }
            if (!starts) {
                warn(o.at, objectEntry(i), "timer \"%s\": nothing starts it", o.name);
            }
        }
    }
}

void RuleAnalysis::reportTwin(uint8_t shot) {
    const GameDefinition::Object& o = d->objects[shot];
    if (o.machine || o.event == nullptr) {
        return;
    }
    for (uint8_t i = 0; i < d->objectCount; ++i) {
        const GameDefinition::Object& m = d->objects[i];
        if (m.kind == RuleKind::SHOT && m.machine && m.event != nullptr &&
            strcmp(m.event, o.event) == 0) {
            warn(o.at, objectEntry(shot), "shot \"%s\": the machine's shot \"%s\" takes its event",
                 o.name, m.name);
            return;
        }
    }
}

void RuleAnalysis::reportVariables() {
    bool read[VariableStore::VARIABLES] = {};
    bool changes[VariableStore::VARIABLES] = {};
    for (uint16_t i = 0; i < lineCount; ++i) {
        for (uint8_t v = 0; v < d->variableCount; ++v) {
            read[v] = read[v] || has(lines[i].reads, v);
        }
        if (lines[i].target != VariableStore::NONE) {
            changes[lines[i].target] = true;
        }
        // reset changes a variable back to its start value, which counts as no change.
    }
    for (uint8_t i = 0; i < d->objectCount; ++i) {
        if (d->objects[i].kind == RuleKind::HURRY) {
            const uint8_t v = game->store.find(d->objects[i].name, strlen(d->objects[i].name));
            if (v != VariableStore::NONE) {
                changes[v] = true;
            }
        }
    }
    // A choice that gives a variable another start value changes it for its game.
    for (uint8_t i = 0; i < d->presetCount; ++i) {
        const uint8_t v = game->store.find(d->presets[i].variable, strlen(d->presets[i].variable));
        if (v != VariableStore::NONE) {
            changes[v] = true;
        }
    }
    for (uint8_t v = 0; v < d->variableCount; ++v) {
        const GameDefinition::Variable& var = d->variables[v];
        if (var.times != nullptr) {
            const uint8_t by = game->store.find(var.times, strlen(var.times));
            if (by != VariableStore::NONE) {
                read[by] = true;
            }
        }
    }
    for (uint8_t i = 0; i < game->valueCount; ++i) {
        const uint8_t v = game->store.find(game->valueNames[i], strlen(game->valueNames[i]));
        if (v != VariableStore::NONE) {
            read[v] = true;
        }
    }
    for (uint8_t v = 0; v < d->variableCount; ++v) {
        const GameDefinition::Variable& var = d->variables[v];
        const bool host = strcmp(var.name, "score") == 0 || var.champion != nullptr ||
                          (var.scope == Scope::MACHINE && var.title != nullptr);
        if (!read[v] && !host && !namedInFiles(var.name, strlen(var.name), true)) {
            warn(var.at, Entry{"variable", var.name}, "variable \"%s\": nothing reads it",
                 var.name);
        } else if (!changes[v] && var.scope != Scope::MACHINE) {
            warn(var.at, Entry{"variable", var.name},
                 "variable \"%s\": nothing changes it from its start value", var.name);
        }
    }
    for (uint8_t s = 0; s < d->settingCount; ++s) {
        bool used = game->ballsSetting == s;
        for (uint16_t i = 0; i < lineCount && !used; ++i) {
            used = (uint32_t(lines[i].settingsRead) >> s & 1U) != 0;
        }
        const GameDefinition::Setting& setting = d->settings[s];
        if (!used && !namedInFiles(setting.name, strlen(setting.name), true)) {
            warn(setting.at, Entry{"setting", setting.name}, "setting \"%s\": nothing reads it",
                 setting.name);
        }
    }
}

void RuleAnalysis::reportUnused() {
    reportObjects();
    reportVariables();
    for (uint8_t r = 0; r < game->raisedCount; ++r) {
        if (heard(game->raised[r].id)) {
            continue;
        }
        for (uint16_t i = 0; i < lineCount; ++i) {
            const Line& l = lines[i];
            if (is(l, "raise") && l.words[0] != nullptr &&
                game->findRaised(l.words[0], l.wordLengths[0]) == r) {
                warn(l.at, Entry{"event", name(game->raised[r].id)},
                     "event \"%s\": nothing listens to it", name(game->raised[r].id, 1));
                break;
            }
        }
    }
    for (uint8_t m = 0; m < game->modeCount; ++m) {
        if (game->leaderOf(m) != m) {
            continue;
        }
        uint8_t members = 0;
        for (uint8_t k = 0; k < game->modeCount; ++k) {
            members = uint8_t(members + (game->leaderOf(k) == m ? 1 : 0));
        }
        if (members == 1) {
            warn(modePlace(m), Entry{"modes", game->modes[m].group},
                 "group of modes \"%s\" holds the one mode \"%s\"", game->modes[m].group,
                 modeName(m));
        }
    }
}

void RuleAnalysis::reportFiles() {
    for (size_t f = 0; f < fileCount; ++f) {
        const char* path = files[f].path;
        bool named = false;
        for (const char* folder : NAMED_FOLDERS) {
            named = named || strncmp(path, folder, strlen(folder)) == 0;
        }
        for (const char* implicit : IMPLICIT_FILES) {
            named = named && strcmp(path, implicit) != 0;
        }
        if (!named) {
            continue;
        }
        // A file is named by its name, with or without its extension, or by its path.
        const char* base = strrchr(path, '/') + 1;
        const char* dot = strrchr(base, '.');
        const size_t stem = dot == nullptr ? strlen(base) : size_t(dot - base);
        bool used = false;
        for (size_t g = 0; g < fileCount && !used; ++g) {
            if (g == f) {
                continue;
            }
            const char* t = files[g].text;
            used = standsIn(t, strlen(t), base, stem);
        }
        // A mode names its light show by the mode's name.
        for (uint8_t m = 0; m < d->modeCount && !used; ++m) {
            used = d->modes[m].lights != nullptr && same(base, stem, d->modes[m].name);
        }
        if (!used) {
            warn(EntryPlace{path, 0, 0}, Entry{"file", path}, "file \"%s\": no entry names it",
                 path);
        }
    }
}

// --- Loops ------------------------------------------------------------------------------------

void RuleAnalysis::addEdge(EventId from, EventId to, Step step, uint16_t of, uint16_t condition,
                           const EntryPlace& at, bool listening) {
    if (from >= EVENTS || to >= EVENTS || edgeCount >= EDGES) {
        return;
    }
    edges[edgeCount++] = Edge{from, to, step, of, condition, at, listening};
}

void RuleAnalysis::modeEdges(EventId from, uint8_t mode, uint8_t which, Step step, uint16_t of,
                             uint16_t condition, const EntryPlace& at, bool listening) {
    const EventId e = game->modes[mode].firstEvent;
    const uint8_t lead = game->leaderOf(mode);
    const EventId g = lead == UINT8_MAX ? NO_EVENT : game->modes[lead].firstEvent;
    addEdge(from, EventId(e + which), step, of, condition, at, listening);
    if (which != MODE_STARTED) {
        addEdge(from, EventId(e + MODE_ENDED), step, of, condition, at, listening);
    }
    if (g == NO_EVENT) {
        return;
    }
    const uint8_t groupWhich = which == MODE_STARTED     ? GROUP_STARTED
                               : which == MODE_COMPLETED ? GROUP_COMPLETED
                                                         : GROUP_FAILED;
    addEdge(from, EventId(g + groupWhich), step, of, condition, at, listening);
    if (which != MODE_STARTED) {
        addEdge(from, EventId(g + GROUP_ENDED), step, of, condition, at, listening);
    }
}

void RuleAnalysis::lineEdges(const Line& l, EventId from, uint16_t h, uint16_t condition,
                             const EntryPlace& at) {
    if (is(l, "raise")) {
        const uint8_t r =
            l.words[0] == nullptr ? UINT8_MAX : game->findRaised(l.words[0], l.wordLengths[0]);
        if (r != UINT8_MAX) {
            addEdge(from, game->raised[r].id, Step::HANDLER, h, condition, at);
        }
    } else if (is(l, "start")) {
        const uint8_t m = wordMode(l);
        if (m != UINT8_MAX) {
            modeEdges(from, m, MODE_STARTED, Step::START, h, condition, at);
            return;
        }
        const uint8_t g = wordGroup(l);
        int64_t place = -1;
        const bool fixed = constantArgument(l, 1, place);
        for (uint8_t k = 0; g != UINT8_MAX && k < game->modeCount; ++k) {
            if (game->leaderOf(k) == g && (!fixed || game->placeInGroup(k) == place)) {
                modeEdges(from, k, MODE_STARTED, Step::START, h, condition, at);
            }
        }
    } else if (is(l, "stop") || is(l, "complete")) {
        const uint8_t m = wordMode(l);
        if (m != UINT8_MAX) {
            modeEdges(from, m, is(l, "stop") ? MODE_FAILED : MODE_COMPLETED, Step::STOP, h,
                      condition, at);
        }
    } else if (is(l, "advance")) {
        uint8_t o = wordObject(l, 0, RuleKind::COUNTER);
        o = o != UINT8_MAX ? o : wordObject(l, 0, RuleKind::ACCRUAL);
        if (o != UINT8_MAX) {
            addEdge(from, game->objects[o].firstEvent, Step::HANDLER, h, condition, at);
            addEdge(from, EventId(game->objects[o].firstEvent + COUNTER_DONE), Step::HANDLER, h,
                    condition, at);
        }
    } else if (is(l, "award")) {
        const uint8_t o = wordObject(l, 0, RuleKind::AWARDS);
        if (o != UINT8_MAX) {
            addEdge(from, game->objects[o].firstEvent, Step::HANDLER, h, condition, at);
        }
    } else if (is(l, "light") || is(l, "light_random") || is(l, "unlight") || is(l, "rove")) {
        // A light completes the groups that hold its shots, and the last light out clears them.
        const uint8_t which = is(l, "unlight") ? GROUP_CLEARED : GROUP_COMPLETE;
        uint8_t o = wordObject(l, 0, RuleKind::SHOT);
        o = o != UINT8_MAX ? o : wordObject(l, 0, RuleKind::GROUP);
        for (uint8_t g = 0; o != UINT8_MAX && g < d->objectCount; ++g) {
            if (d->objects[g].kind == RuleKind::GROUP && (g == o || groupHas(g, o))) {
                addEdge(from, EventId(game->objects[g].firstEvent + which), Step::HANDLER, h,
                        condition, at);
            }
        }
    } else if (is(l, "ball.end")) {
        addEdge(from, EventId(GameInterpreter::FIRST_RAISED + BALL_ENDED), Step::HANDLER, h,
                condition, at);
    }
}

void RuleAnalysis::collectEdges() {
    edgeCount = 0;
    for (uint16_t h = 0; h < handlersRead; ++h) {
        const GameInterpreter::Handler& handler = game->handlers[h];
        if (!runs[h] || handler.afterUs > 0) {
            continue;
        }
        const uint16_t def = defOf[h];
        const uint16_t condition = handlerWhen[h] != UINT16_MAX ? handlerWhen[h] : handlerAlso[h];
        const uint16_t end = def + 1 < d->handlerCount ? firstAction[def + 1] : actionEnd;
        for (uint16_t i = firstAction[def]; i < end && i < actionEnd; ++i) {
            if (lines[i].owner == Owner::HANDLER && lines[i].of == def) {
                lineEdges(lines[i], handler.match.id, h, condition, d->handlers[def].at);
            }
        }
    }
    for (uint8_t i = 0; i < d->objectCount; ++i) {
        const GameDefinition::Object& o = d->objects[i];
        const EventId e = game->objects[i].firstEvent;
        switch (o.kind) {
        case RuleKind::COUNTER:
        case RuleKind::ACCRUAL:
        case RuleKind::SEQUENCE:
            for (uint8_t k = 0; k < objectEventCount[i]; ++k) {
                addEdge(objectEvents[i][k].id, e, Step::OBJECT, i, UINT16_MAX, o.at);
                addEdge(objectEvents[i][k].id, EventId(e + 1), Step::OBJECT, i, UINT16_MAX, o.at);
            }
            break;
        case RuleKind::SHOT:
            if (objectEventCount[i] > 0) {
                addEdge(objectEvents[i][0].id, EventId(e + SHOT_HIT), Step::OBJECT, i, UINT16_MAX,
                        o.at);
                addEdge(objectEvents[i][0].id, EventId(e + SHOT_COLLECTED), Step::OBJECT, i,
                        UINT16_MAX, o.at);
            }
            break;
        case RuleKind::GROUP:
            for (uint8_t s = 0; s < d->objectCount; ++s) {
                if (d->objects[s].kind == RuleKind::SHOT && groupHas(i, s)) {
                    const EventId se = game->objects[s].firstEvent;
                    addEdge(EventId(se + SHOT_HIT), EventId(e + GROUP_HIT), Step::OBJECT, i,
                            UINT16_MAX, o.at);
                    addEdge(EventId(se + SHOT_COLLECTED), EventId(e + GROUP_COLLECTED),
                            Step::OBJECT, i, UINT16_MAX, o.at);
                }
            }
            break;
        default:
            break;
        }
    }
    for (uint8_t m = 0; m < d->modeCount; ++m) {
        if (!reached[m]) {
            continue;
        }
        const GameInterpreter::ModeRun& run = game->modes[m];
        for (uint8_t k = 0; k < run.startCount; ++k) {
            modeEdges(run.startOn[k].id, m, MODE_STARTED, Step::START, m, startWhen[m][k],
                      d->modes[m].at, true);
        }
        for (uint8_t k = 0; k < run.stopCount; ++k) {
            modeEdges(run.stopOn[k].id, m, MODE_FAILED, Step::STOP, m, stopWhen[m][k],
                      d->modes[m].at, true);
        }
    }
}

void RuleAnalysis::sortEdges() {
    // The edges of each event follow each other, from firstEdge[e] to firstEdge[e + 1].
    memset(firstEdge, 0, sizeof firstEdge);
    for (uint16_t i = 0; i < edgeCount; ++i) {
        ++firstEdge[edges[i].from + 1];
    }
    for (uint16_t e = 0; e < EVENTS; ++e) {
        firstEdge[e + 1] = uint16_t(firstEdge[e + 1] + firstEdge[e]);
    }
    uint16_t next[EVENTS];
    memcpy(next, firstEdge, sizeof next);
    for (uint16_t i = 0; i < edgeCount; ++i) {
        edgeOrder[next[edges[i].from]++] = i;
    }
}

void RuleAnalysis::components() {
    // Tarjan's search for strongly connected components, with a stack in place of recursion.
    constexpr uint16_t UNSEEN = UINT16_MAX;
    for (uint16_t e = 0; e < EVENTS; ++e) {
        order[e] = UNSEEN;
        component[e] = UNSEEN;
    }
    uint16_t counter = 0;
    uint16_t stackSize = 0;
    uint16_t components = 0;
    for (uint16_t root = 0; root < EVENTS; ++root) {
        if (order[root] != UNSEEN || firstEdge[root] == firstEdge[root + 1]) {
            continue;
        }
        uint16_t depth = 0;
        calls[depth] = Call{root, firstEdge[root]};
        order[root] = low[root] = counter++;
        held[stackSize++] = root;
        onStack[root] = true;
        for (;;) {
            Call& c = calls[depth];
            if (c.next < firstEdge[c.node + 1]) {
                const EventId to = edges[edgeOrder[c.next++]].to;
                if (order[to] == UNSEEN) {
                    order[to] = low[to] = counter++;
                    held[stackSize++] = to;
                    onStack[to] = true;
                    calls[++depth] = Call{to, firstEdge[to]};
                } else if (onStack[to] && order[to] < low[c.node]) {
                    low[c.node] = order[to];
                }
                continue;
            }
            const uint16_t node = c.node;
            if (low[node] == order[node]) {
                uint16_t taken = UNSEEN;
                do {
                    taken = held[--stackSize];
                    onStack[taken] = false;
                    component[taken] = components;
                } while (taken != node);
                ++components;
            }
            if (depth == 0) {
                break;
            }
            --depth;
            if (low[node] < low[calls[depth].node]) {
                low[calls[depth].node] = low[node];
            }
        }
    }
}

uint8_t RuleAnalysis::cycleFrom(EventId start, uint16_t* path, uint8_t room) {
    // A search by breadth inside the component, from the start back to it.
    constexpr uint16_t NONE = UINT16_MAX;
    for (uint16_t e = 0; e < EVENTS; ++e) {
        via[e] = NONE;
    }
    uint16_t head = 0;
    uint16_t tail = 0;
    queue[tail++] = start;
    uint16_t closing = NONE;
    while (head < tail && closing == NONE) {
        const EventId at = queue[head++];
        for (uint16_t k = firstEdge[at]; k < firstEdge[at + 1]; ++k) {
            const Edge& edge = edges[edgeOrder[k]];
            if (component[edge.to] != component[start]) {
                continue;
            }
            if (edge.to == start) {
                closing = edgeOrder[k];
                break;
            }
            if (via[edge.to] == NONE) {
                via[edge.to] = edgeOrder[k];
                queue[tail++] = edge.to;
            }
        }
    }
    if (closing == NONE) {
        return 0;
    }
    // The path backwards from the closing edge, then turned round.
    uint8_t n = 0;
    for (uint16_t e = closing; n < room;) {
        path[n++] = e;
        const EventId from = edges[e].from;
        if (from == start) {
            break;
        }
        e = via[from];
    }
    for (uint8_t i = 0; i < n / 2; ++i) {
        const uint16_t swap = path[i];
        path[i] = path[n - 1 - i];
        path[n - 1 - i] = swap;
    }
    return n;
}

bool RuleAnalysis::restarts(const uint16_t* path, uint8_t n) const {
    // A mode that runs does not start again, so a start in a loop needs the mode's end in it.
    for (uint8_t i = 0; i < n; ++i) {
        const Edge& start = edges[path[i]];
        if (start.step != Step::START) {
            continue;
        }
        uint8_t which = 0;
        const uint8_t m = modeOf(start.to, which);
        bool ends = false;
        for (uint8_t k = 0; k < n && m != UINT8_MAX; ++k) {
            uint8_t e = 0;
            ends = ends || (modeOf(edges[path[k]].to, e) == m && e != MODE_STARTED);
        }
        if (!ends) {
            return false;
        }
    }
    return true;
}

void RuleAnalysis::describeLoop(const uint16_t* path, uint8_t n) {
    size_t used = 0;
    char out[TEXT_BYTES];
    const Edge& first = edges[path[0]];
    int w = snprintf(out, sizeof out, "\"%s\" %s \"%s\"%s", name(first.from),
                     first.step == Step::START ? "starts" : "raises", name(first.to, 1),
                     n == 1 ? " again" : "");
    used = w > 0 ? size_t(w) : 0;
    for (uint8_t i = 1; i < n && used < sizeof out; ++i) {
        const Edge& e = edges[path[i]];
        const char* again = i + 1 == n ? " again" : "";
        if (e.step == Step::OBJECT) {
            w = snprintf(out + used, sizeof out - used, ", which %s \"%s\" turns into \"%s\"%s",
                         KIND_WORDS[uint8_t(d->objects[e.of].kind)], d->objects[e.of].name,
                         name(e.to), again);
        } else if (e.byMode) {
            uint8_t which = 0;
            w = snprintf(out + used, sizeof out - used, ", on which mode \"%s\" %s \"%s\"%s",
                         modeName(modeOf(e.to, which)),
                         e.step == Step::START ? "starts with" : "stops with", name(e.to), again);
        } else {
            w = snprintf(out + used, sizeof out - used, ", whose handler raises \"%s\"%s",
                         name(e.to), again);
        }
        used += w > 0 ? size_t(w) : 0;
    }
    bool conditional = false;
    for (uint8_t i = 0; i < n; ++i) {
        conditional = conditional || edges[path[i]].condition != UINT16_MAX;
    }
    if (n > 1) {
        also = edges[path[1]].at;
        hasAlso = true;
    }
    if (!conditional) {
        warn(first.at, edgeEntry(first),
             "%s, and no step carries a condition, so it repeats until the queue is full", out);
        return;
    }
    char conditions[TEXT_BYTES / 2] = {};
    size_t c = 0;
    for (uint8_t i = 0; i < n && c < sizeof conditions; ++i) {
        const uint16_t line = edges[path[i]].condition;
        if (line != UINT16_MAX) {
            w = snprintf(conditions + c, sizeof conditions - c, "%s\"%.*s\"", c == 0 ? "" : ", ",
                         int(lines[line].length), lines[line].text);
            c += w > 0 ? size_t(w) : 0;
        }
    }
    if (n > 1) {
        also = edges[path[1]].at;
        hasAlso = true;
    }
    warn(first.at, edgeEntry(first), "%s, and it ends only where %s stops it", out, conditions);
}

void RuleAnalysis::reportLoops() {
    collectEdges();
    sortEdges();
    components();
    bool done[EVENTS] = {};
    for (uint16_t e = 0; e < EVENTS; ++e) {
        if (component[e] == UINT16_MAX || done[component[e] % EVENTS]) {
            continue;
        }
        uint16_t path[LOOP_STEPS];
        const uint8_t n = cycleFrom(e, path, LOOP_STEPS);
        if (n == 0) {
            continue;
        }
        done[component[e] % EVENTS] = true;
        if (!restarts(path, n)) {
            continue;
        }
        // The loop opens with a handler where it has one, at whose place the warning stands.
        uint8_t shift = 0;
        while (shift < n && edges[path[shift]].step != Step::HANDLER) {
            ++shift;
        }
        shift = shift == n ? 0 : shift;
        uint16_t turned[LOOP_STEPS];
        for (uint8_t i = 0; i < n; ++i) {
            turned[i] = path[(i + shift) % n];
        }
        describeLoop(turned, n);
    }
    // A handler of its mode's start that ends the mode without a condition.
    for (uint16_t h = 0; h < handlersRead; ++h) {
        const GameInterpreter::Handler& handler = game->handlers[h];
        const uint8_t m = handler.mode;
        if (!runs[h] || handler.afterUs > 0 || handlerWhen[h] != UINT16_MAX ||
            handlerAlso[h] != UINT16_MAX ||
            handler.match.id != EventId(game->modes[m].firstEvent + MODE_STARTED)) {
            continue;
        }
        const uint16_t def = defOf[h];
        for (uint16_t i = 0; i < actionEnd; ++i) {
            const Line& l = lines[i];
            if (l.owner == Owner::HANDLER && l.of == def && (is(l, "stop") || is(l, "complete")) &&
                wordMode(l) == m) {
                warn(d->handlers[def].at, handlerEntry(def),
                     "mode \"%s\" ends as it starts: its handler of \"%s\" runs \"%.*s\"",
                     modeName(m), name(handler.match.id), int(l.length), l.text);
                break;
            }
        }
    }
}

// --- Stacking ---------------------------------------------------------------------------------

namespace {

bool nameCharacter(char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' ||
           c == '.';
}

bool space(char c) {
    return c == ' ' || c == '\t';
}

/// Gets whether @p word stands at @p at in a text, with no letter of a name beside it.
bool wordAt(const char* text, size_t length, size_t at, const char* word) {
    const size_t w = strlen(word);
    return at + w <= length && strncmp(text + at, word, w) == 0 &&
           (at == 0 || !nameCharacter(text[at - 1])) &&
           (at + w == length || !nameCharacter(text[at + w]));
}

void trim(const char*& text, size_t& length) {
    while (length > 0 && space(*text)) {
        ++text;
        --length;
    }
    while (length > 0 && space(text[length - 1])) {
        --length;
    }
}

}   // namespace

uint8_t RuleAnalysis::runningMode(const char* text, size_t length) const {
    trim(text, length);
    constexpr char PREFIX[] = "mode.";
    constexpr char SUFFIX[] = ".running";
    const size_t prefix = sizeof PREFIX - 1;
    const size_t suffix = sizeof SUFFIX - 1;
    if (length <= prefix + suffix || strncmp(text, PREFIX, prefix) != 0 ||
        strncmp(text + length - suffix, SUFFIX, suffix) != 0) {
        return UINT8_MAX;
    }
    const char* name = text + prefix;
    const size_t nameLength = length - prefix - suffix;
    for (size_t i = 0; i < nameLength; ++i) {
        if (!nameCharacter(name[i]) || name[i] == '.') {
            return UINT8_MAX;
        }
    }
    return game->findMode(name, nameLength);
}

uint64_t RuleAnalysis::guardsOf(uint16_t at) const {
    if (at >= lineCount) {
        return 0;
    }
    const char* text = lines[at].text;
    const size_t length = lines[at].length;
    uint64_t guards = 0;
    size_t from = 0;
    int depth = 0;
    for (size_t i = 0; i <= length; ++i) {
        if (i < length) {
            const char c = text[i];
            depth += c == '(' || c == '[' || c == '{' ? 1 : 0;
            depth -= c == ')' || c == ']' || c == '}' ? 1 : 0;
            if (depth != 0) {
                continue;
            }
            // An "or" lets the condition hold through its other side, so no part guards it.
            if (wordAt(text, length, i, "or")) {
                return 0;
            }
            if (!wordAt(text, length, i, "and")) {
                continue;
            }
        }
        const char* part = text + from;
        size_t partLength = i - from;
        trim(part, partLength);
        uint8_t m = UINT8_MAX;
        if (wordAt(part, partLength, 0, "not")) {
            m = runningMode(part + 3, partLength - 3);
        } else {
            const char* equal = static_cast<const char*>(memchr(part, '=', partLength));
            const size_t left = equal == nullptr ? 0 : size_t(equal - part);
            if (equal != nullptr && left + 1 < partLength && equal[1] == '=') {
                const char* value = equal + 2;
                size_t valueLength = partLength - left - 2;
                trim(value, valueLength);
                m = valueLength == 1 && value[0] == '0' ? runningMode(part, left) : UINT8_MAX;
            }
        }
        guards |= m < game->modeCount ? uint64_t(1) << m : 0;
        from = i + 3;
        i += 2;
    }
    return guards;
}

uint64_t RuleAnalysis::startedBy(const Line& line, bool& known) const {
    if (!is(line, "start")) {
        return 0;
    }
    const uint8_t m = wordMode(line);
    if (m != UINT8_MAX) {
        return uint64_t(1) << m;
    }
    const uint8_t g = wordGroup(line);
    if (g == UINT8_MAX) {
        known = false;
        return 0;
    }
    int64_t place = -1;
    const bool fixed = constantArgument(line, 1, place);
    uint64_t modes = 0;
    for (uint8_t k = 0; k < game->modeCount; ++k) {
        if (game->leaderOf(k) == g && (!fixed || game->placeInGroup(k) == place)) {
            modes |= uint64_t(1) << k;
        }
    }
    return modes;
}

uint64_t RuleAnalysis::neverStartsDuring(uint8_t mode, const uint64_t* startsIn) const {
    const GameInterpreter::ModeRun& run = game->modes[mode];
    // A mode of the play runs from its start, and the bonus mode starts at each ball's end.
    if (!reached[mode] || run.base || run.runsPlay || run.bonus) {
        return 0;
    }
    // A start keeps the mode from starting during the modes its condition rules out, and a line
    // of a mode during the modes that never run with that one. A line before it in the mode's
    // handlers may start one of them, so the modes its own mode starts never count.
    uint64_t never = ~uint64_t(0);
    bool starts = run.startCount > 0;
    for (uint8_t k = 0; k < run.startCount; ++k) {
        never &= guardsOf(startWhen[mode][k]);
    }
    bool known = true;
    for (uint16_t i = 0; i < lineCount; ++i) {
        const Line& l = lines[i];
        if (!l.action || (startedBy(l, known) >> mode & 1U) == 0) {
            continue;
        }
        if (l.owner != Owner::HANDLER) {
            return 0;
        }
        const GameDefinition::Handler& dh = d->handlers[l.of];
        // A delayed step runs once its time is up, whatever its condition and its mode do then.
        if (dh.afterMs > 0) {
            return 0;
        }
        uint64_t guards = ~uint64_t(0);
        for (uint16_t h = 0; h < handlersRead; ++h) {
            if (defOf[h] == l.of) {
                guards &= guardsOf(handlerWhen[h]) | guardsOf(handlerAlso[h]);
            }
        }
        never &= (guards | apart[dh.mode]) & ~startsIn[dh.mode];
        starts = true;
    }
    return starts ? never & ~(uint64_t(1) << mode) : 0;
}

void RuleAnalysis::findApart() {
    memset(apart, 0, sizeof apart);
    // The modes each mode's lines start. A start the analysis cannot follow leaves no pair apart.
    uint64_t startsIn[GameDefinition::MODES] = {};
    bool known = true;
    for (uint16_t i = 0; i < lineCount; ++i) {
        const Line& l = lines[i];
        const uint64_t modes = l.action ? startedBy(l, known) : 0;
        if (l.owner == Owner::HANDLER && d->handlers[l.of].mode < game->modeCount) {
            startsIn[d->handlers[l.of].mode] |= modes;
        }
    }
    if (!known) {
        return;
    }
    // Two modes run apart where neither starts while the other runs. A pair found apart can keep
    // the modes that its modes start apart from a third, so the search runs until a pass finds
    // no pair.
    bool grew = true;
    while (grew) {
        grew = false;
        uint64_t never[GameDefinition::MODES] = {};
        for (uint8_t m = 0; m < game->modeCount; ++m) {
            never[m] = neverStartsDuring(m, startsIn);
        }
        for (uint8_t a = 0; a < game->modeCount; ++a) {
            for (uint8_t b = uint8_t(a + 1); b < game->modeCount; ++b) {
                if ((never[a] >> b & 1U) != 0 && (never[b] >> a & 1U) != 0 &&
                    (apart[a] >> b & 1U) == 0) {
                    apart[a] |= uint64_t(1) << b;
                    apart[b] |= uint64_t(1) << a;
                    grew = true;
                }
            }
        }
    }
}

bool RuleAnalysis::canRunTogether(uint8_t a, uint8_t b) const {
    if (a == b || !reached[a] || !reached[b] || (apart[a] >> b & 1U) != 0) {
        return false;
    }
    const GameInterpreter::ModeRun& ra = game->modes[a];
    const GameInterpreter::ModeRun& rb = game->modes[b];
    if (ra.base || rb.base) {
        return true;
    }
    const uint8_t la = game->leaderOf(a);
    if (la != UINT8_MAX && la == game->leaderOf(b)) {
        return false;
    }
    // No mode starts while the bonus mode runs, and the modes of Play run on through it.
    if (ra.bonus || rb.bonus) {
        return (ra.bonus ? rb : ra).runsPlay;
    }
    return true;
}

bool RuleAnalysis::alwaysRuns(uint8_t mode) {
    const GameInterpreter::ModeRun& run = game->modes[mode];
    // A mode whose every start takes a condition, such as a picked option, may never start.
    bool starts = run.startCount == 0;
    for (uint8_t i = 0; i < run.startCount; ++i) {
        starts = starts || run.startWhen[i] == UINT16_MAX;
    }
    return run.base ||
           (run.runsPlay && starts && reached[mode] && !fails(mode) && !completed[mode] &&
            (doneWhen[mode] == UINT16_MAX || truth(doneWhen[mode]) == Truth::NEVER));
}

uint8_t RuleAnalysis::priority(uint8_t mode) const {
    return game->modes[mode].mode.priority();
}

bool RuleAnalysis::needs(uint8_t mode, EventId id, char* what, size_t room) {
    for (uint16_t h = 0; h < handlersRead; ++h) {
        if (game->handlers[h].mode == mode && game->handlers[h].match.id == id && runs[h]) {
            snprintf(what, room, "a handler");
            also = d->handlers[defOf[h]].at;
            hasAlso = true;
            return true;
        }
    }
    for (uint8_t i = 0; i < d->objectCount; ++i) {
        if (d->objects[i].mode != mode) {
            continue;
        }
        for (uint8_t k = 0; k < objectEventCount[i]; ++k) {
            if (objectEvents[i][k].id == id) {
                snprintf(what, room, "the %s \"%s\"", KIND_WORDS[uint8_t(d->objects[i].kind)],
                         d->objects[i].name);
                return true;
            }
        }
    }
    return false;
}

void RuleAnalysis::reportTakes() {
    char what[TEXT_BYTES / 2];
    for (uint16_t h = 0; h < handlersRead; ++h) {
        const GameInterpreter::Handler& handler = game->handlers[h];
        if (!handler.take || !runs[h] || handlerWhen[h] != UINT16_MAX ||
            handlerAlso[h] != UINT16_MAX) {
            continue;
        }
        const uint8_t a = handler.mode;
        for (uint8_t b = 0; b < game->modeCount; ++b) {
            if (priority(b) >= priority(a) || !canRunTogether(a, b) ||
                !needs(b, handler.match.id, what, sizeof what)) {
                continue;
            }
            warn(d->handlers[defOf[h]].at, handlerEntry(defOf[h]),
                 "\"%s\" takes \"%s\", which %s of \"%s\" needs while \"%s\" runs", modeName(a),
                 name(handler.match.id), what, modeName(b), modeName(a));
        }
    }
}

namespace {

/// The size of the largest set among @p candidates whose modes can all run together, where bit b of
/// @p together[a] says that modes a and b can. The search branches on one mode at a time, takes it
/// or leaves it, and drops a branch that cannot beat the largest set found. An explicit stack holds
/// the open branches, one for each mode taken on the way down.
uint8_t largestTogether(const uint64_t* together, uint64_t candidates) {
    struct Branch {
        uint8_t size;
        uint64_t open;
    };
    Branch stack[GameDefinition::MODES + 1];
    uint8_t depth = 0;
    stack[depth++] = {0, candidates};
    uint8_t best = 0;
    while (depth > 0) {
        const Branch b = stack[--depth];
        if (b.size + __builtin_popcountll(b.open) <= best) {
            continue;
        }
        if (b.open == 0) {
            best = b.size;
            continue;
        }
        const uint8_t m = uint8_t(__builtin_ctzll(b.open));
        const uint64_t rest = b.open & ~(uint64_t(1) << m);
        stack[depth++] = {b.size, rest};
        stack[depth++] = {uint8_t(b.size + 1), rest & together[m]};
    }
    return best;
}

}   // namespace

void RuleAnalysis::reportStacking() {
    reportTakes();
    // The modes of one priority that can run with another of it, in one warning a priority.
    bool told[GameDefinition::MODES + 1] = {};
    for (uint8_t a = 0; a < game->modeCount; ++a) {
        if (told[a]) {
            continue;
        }
        char list[TEXT_BYTES / 2];
        size_t used = 0;
        uint8_t count = 0;
        for (uint8_t b = a; b < game->modeCount; ++b) {
            bool together = false;
            for (uint8_t c = a; c < game->modeCount && !together; ++c) {
                together = priority(c) == priority(b) && canRunTogether(b, c);
            }
            if (priority(b) != priority(a) || !together) {
                continue;
            }
            told[b] = true;
            ++count;
            const int w = snprintf(list + used, sizeof list - used, "%s\"%s\"",
                                   used == 0 ? "" : ", ", modeName(b));
            used += w > 0 && size_t(w) < sizeof list - used ? size_t(w) : 0;
        }
        if (count > 1) {
            warn(modePlace(a), Entry{"mode", modeName(a)},
                 "modes %s share priority %u and can run together, so the firmware sets the order "
                 "of their handlers and lamps",
                 list, unsigned(priority(a)));
        }
    }
    // A lamp or a slide below a mode that runs whenever the lower one runs.
    for (uint8_t i = 0; i < d->lampCount; ++i) {
        const GameDefinition::ModeLamp& low = d->lamps[i];
        if (low.mode >= d->modeCount || !reached[low.mode] || low.color == LampColor::OFF) {
            continue;
        }
        for (uint8_t k = 0; k < d->lampCount; ++k) {
            const GameDefinition::ModeLamp& high = d->lamps[k];
            if (high.mode >= d->modeCount || high.when != nullptr ||
                priority(high.mode) <= priority(low.mode) || strcmp(high.lamp, low.lamp) != 0 ||
                !canRunTogether(high.mode, low.mode) || !alwaysRuns(high.mode)) {
                continue;
            }
            warn(low.at, Entry{"lamp", low.lamp, -1, modeName(low.mode)},
                 "lamp \"%s\" of \"%s\" never shows: \"%s\" lights it as well, runs whenever "
                 "\"%s\" runs and stands higher",
                 low.lamp, modeName(low.mode), modeName(high.mode), modeName(low.mode));
            break;
        }
    }
    for (uint8_t low = 0; low < d->modeCount; ++low) {
        if (!reached[low] || d->modes[low].slide == nullptr) {
            continue;
        }
        for (uint8_t high = 0; high < d->modeCount; ++high) {
            if (d->modes[high].slide != nullptr && priority(high) > priority(low) &&
                canRunTogether(high, low) && alwaysRuns(high)) {
                warn(d->modes[low].at, Entry{"mode", modeName(low)},
                     "the slide of \"%s\" never shows: \"%s\" shows a slide, runs whenever \"%s\" "
                     "runs and stands higher",
                     modeName(low), modeName(high), modeName(low));
                break;
            }
        }
    }
    for (uint8_t s = 0; s < d->objectCount; ++s) {
        if (d->objects[s].kind != RuleKind::SHOT) {
            continue;
        }
        // The shot holds the marks of the modes that run at one time, so the count is the largest
        // set of its modes that can all run together. The modes of a group never run together,
        // so a group counts as one mode.
        uint64_t lit = 0;
        uint64_t together[GameDefinition::MODES] = {};
        for (uint8_t a = 0; a < game->modeCount; ++a) {
            if (!has(litBy[s], a) || !reached[a]) {
                continue;
            }
            lit |= uint64_t(1) << a;
            for (uint8_t b = 0; b < game->modeCount; ++b) {
                together[a] |= canRunTogether(a, b) ? uint64_t(1) << b : 0;
            }
        }
        const uint8_t count = largestTogether(together, lit);
        if (count > Shot::MARKS_MAX) {
            warn(d->objects[s].at, objectEntry(s),
                 "shot \"%s\": %u modes light it, and it holds the lights of %u",
                 d->objects[s].name, unsigned(count), unsigned(Shot::MARKS_MAX));
        }
    }
    // A handler that raises an event or gives an award, then ends the mode that listens to it.
    for (uint16_t def = 0; def < d->handlerCount; ++def) {
        if (!defRuns[def]) {
            continue;
        }
        EventId raisedHere[ARGUMENTS] = {};
        uint8_t raisedCount = 0;
        for (uint16_t i = 0; i < actionEnd; ++i) {
            const Line& l = lines[i];
            if (l.owner != Owner::HANDLER || l.of != def) {
                continue;
            }
            const uint8_t m = lineMode(l);
            if (is(l, "raise") && l.words[0] != nullptr && raisedCount < ARGUMENTS) {
                const uint8_t r = game->findRaised(l.words[0], l.wordLengths[0]);
                if (r != UINT8_MAX) {
                    raisedHere[raisedCount++] = game->raised[r].id;
                }
            } else if (is(l, "award") && raisedCount < ARGUMENTS) {
                const uint8_t o = wordObject(l, 0, RuleKind::AWARDS);
                if (o != UINT8_MAX) {
                    raisedHere[raisedCount++] = game->objects[o].firstEvent;
                }
            } else if ((is(l, "stop") || is(l, "complete")) && wordMode(l) == m) {
                for (uint8_t k = 0; k < raisedCount; ++k) {
                    char what[TEXT_BYTES / 2];
                    if (needs(m, raisedHere[k], what, sizeof what)) {
                        warn(l.at, lineEntry(l),
                             "\"%.*s\" ends \"%s\" before \"%s\" goes out, which %s of the mode "
                             "needs",
                             int(l.length), l.text, modeName(m), name(raisedHere[k]), what);
                    }
                }
                break;
            }
        }
    }
}

// --- Players and balls ------------------------------------------------------------------------

bool RuleAnalysis::runsLine(uint16_t def, const char* command) const {
    for (uint16_t i = 0; i < actionEnd; ++i) {
        if (lines[i].owner == Owner::HANDLER && lines[i].of == def && is(lines[i], command)) {
            return true;
        }
    }
    return false;
}

void RuleAnalysis::reportBalls() {
    for (uint16_t h = 0; h < handlersRead; ++h) {
        const GameInterpreter::Handler& handler = game->handlers[h];
        if (!runs[h] || handlerWhen[h] != UINT16_MAX || handlerAlso[h] != UINT16_MAX) {
            continue;
        }
        const uint16_t def = defOf[h];
        const uint8_t m = handler.mode;
        const EventId id = handler.match.id;
        if (id == EventId(EventType::BALL_DRAINED) && runsLine(def, "ball.add") &&
            !fails(m, false) && !completed[m] && doneWhen[m] == UINT16_MAX) {
            warn(d->handlers[def].at, handlerEntry(def),
                 "mode \"%s\" adds a ball for every drained ball and never ends, so the ball "
                 "never ends",
                 modeName(m));
        }
        if ((id == EventId(GameInterpreter::FIRST_RAISED + BALL_ENDED) ||
             id == EventId(GameInterpreter::FIRST_RAISED + BALL_LAUNCHED)) &&
            runsLine(def, "extra_ball")) {
            warn(d->handlers[def].at, handlerEntry(def),
                 "\"%s\" gives an extra ball every ball without a condition, so the game never "
                 "ends",
                 name(id));
        }
    }
}

// --- The rule card ----------------------------------------------------------------------------

void RuleAnalysis::reportCard() {
    for (uint8_t c = 0; c < d->cardCount; ++c) {
        const GameDefinition::CardLine& line = d->card[c];
        for (uint16_t k = 0; k < line.shots.count; ++k) {
            const char* shot = d->texts[line.shots.first + k];
            const uint8_t s = game->findObject(RuleKind::SHOT, shot, strlen(shot));
            const uint8_t g = game->findObject(RuleKind::GROUP, shot, strlen(shot));
            bool lit = s != UINT8_MAX && litByAny(s);
            for (uint8_t o = 0; g != UINT8_MAX && o < d->objectCount && !lit; ++o) {
                lit = (o == g || (d->objects[o].kind == RuleKind::SHOT && groupHas(g, o))) &&
                      litByAny(o);
            }
            if (!lit) {
                warn(line.at, Entry{"card", line.title}, "card line \"%s\": no mode lights \"%s\"",
                     line.title, shot);
            }
        }
        if (line.explore != nullptr) {
            const uint8_t m = game->findMode(line.explore, strlen(line.explore));
            if (m != UINT8_MAX && !reached[m]) {
                warn(line.at, Entry{"card", line.title},
                     "card line \"%s\" explores \"%s\", which never starts", line.title,
                     line.explore);
            }
        } else if (line.shots.count == 0) {
            warn(line.at, Entry{"card", line.title}, "card line \"%s\" names no mode and no shot",
                 line.title);
        }
    }
}

// --- Options, goals and lists of high scores ---------------------------------------------------

bool RuleAnalysis::optionRead(uint8_t option) const {
    for (uint16_t i = 0; i < lineCount; ++i) {
        if ((uint32_t(lines[i].optionsRead) >> option & 1U) != 0) {
            return true;
        }
    }
    return false;
}

bool RuleAnalysis::choiceRead(uint8_t option, uint8_t choice) const {
    const uint32_t bit = uint32_t(option) * GameDefinition::CHOICES + choice;
    for (uint16_t i = 0; i < lineCount; ++i) {
        if ((uint32_t(lines[i].choicesRead) >> bit & 1U) != 0) {
            return true;
        }
    }
    return false;
}

bool RuleAnalysis::sameChoices(const GameDefinition::Choice& a,
                               const GameDefinition::Choice& b) const {
    const GameDefinition::Goal& ga = a.goal;
    const GameDefinition::Goal& gb = b.goal;
    const bool sameReach =
        (ga.reach == nullptr && gb.reach == nullptr) ||
        (ga.reach != nullptr && gb.reach != nullptr && strcmp(ga.reach, gb.reach) == 0);
    if (a.presetCount != b.presetCount || a.setsBalls != b.setsBalls ||
        (a.setsBalls && a.balls != b.balls) || a.setsScores != b.setsScores ||
        (a.setsScores && a.scores != b.scores) || ga.named != gb.named || !sameReach ||
        ga.withinMs != gb.withinMs || ga.pauseOnDrain != gb.pauseOnDrain) {
        return false;
    }
    // Every start value of the one choice stands among the other's, so the two sets are equal.
    for (uint8_t i = 0; i < a.presetCount; ++i) {
        const GameDefinition::Preset& p = d->presets[a.firstPreset + i];
        bool found = false;
        for (uint8_t k = 0; k < b.presetCount && !found; ++k) {
            const GameDefinition::Preset& q = d->presets[b.firstPreset + k];
            found = strcmp(p.variable, q.variable) == 0 && p.value == q.value;
        }
        if (!found) {
            return false;
        }
    }
    return true;
}

void RuleAnalysis::scoreInputs(bool* inputs) const {
    const uint8_t score = game->store.find("score", strlen("score"));
    if (score == VariableStore::NONE) {
        return;
    }
    inputs[score] = true;
    // A variable that a change of an input reads is an input as well, until a pass adds none.
    bool grew = true;
    while (grew) {
        grew = false;
        for (uint16_t i = 0; i < lineCount; ++i) {
            const Line& l = lines[i];
            if (l.target == VariableStore::NONE || !inputs[l.target]) {
                continue;
            }
            for (uint8_t v = 0; v < d->variableCount; ++v) {
                if (has(l.reads, v) && !inputs[v]) {
                    inputs[v] = true;
                    grew = true;
                }
            }
        }
    }
}

void RuleAnalysis::reportOptions() {
    char name[NAME_BYTES];
    for (uint8_t o = 0; o < d->optionCount; ++o) {
        const GameDefinition::Option& option = d->options[o];
        bool sets = false;
        bool read = optionRead(o);
        for (uint8_t c = 0; c < option.choiceCount; ++c) {
            const GameDefinition::Choice& choice = option.choices[c];
            sets = sets || choice.presetCount > 0 || choice.setsBalls || choice.goal.named ||
                   choice.setsScores;
            read = read || choiceRead(o, c);
        }
        snprintf(name, sizeof name, "option.%s", option.name);
        if (!sets && !read && !namedInFiles(name, strlen(name), true)) {
            warn(option.at, Entry{"option", option.name},
                 "option \"%s\" changes nothing: its choices set nothing, name no goal and no "
                 "list, and nothing reads it",
                 option.name);
            continue;
        }
        if (optionRead(o)) {
            continue;
        }
        for (uint8_t a = 0; a < option.choiceCount; ++a) {
            for (uint8_t b = uint8_t(a + 1); b < option.choiceCount; ++b) {
                const GameDefinition::Choice& first = option.choices[a];
                const GameDefinition::Choice& second = option.choices[b];
                if (choiceRead(o, a) || choiceRead(o, b) || !sameChoices(first, second)) {
                    continue;
                }
                also = first.at;
                hasAlso = true;
                warn(second.at, Entry{"choice", second.name, -1, option.name},
                     "option \"%s\": choices \"%s\" and \"%s\" play the same game", option.name,
                     first.name, second.name);
            }
        }
    }
}

void RuleAnalysis::reportStill(uint16_t at, const Entry& entry) {
    if (at == UINT16_MAX || !lines[at].compiled || lines[at].dynamic) {
        return;
    }
    const Line& l = lines[at];
    for (uint8_t v = 0; v < d->variableCount; ++v) {
        if (has(l.reads, v) && (written[v] || unknownWrite[v])) {
            return;
        }
    }
    char names[TEXT_BYTES / 2];
    unchanged(at, names, sizeof names);
    warn(l.at, entry, "goal \"%.*s\" reads only %s, which nothing changes", int(l.length), l.text,
         names);
}

void RuleAnalysis::reportGoals() {
    for (uint8_t o = 0; o < d->optionCount; ++o) {
        const GameDefinition::Option& option = d->options[o];
        for (uint8_t c = 0; c < option.choiceCount; ++c) {
            reportStill(choiceGoalWhen[o][c],
                        Entry{"choice", option.choices[c].name, -1, option.name});
        }
    }
    reportStill(goalWhen, Entry{"goal", "reach"});
    // A list of times ranks the time to the goal, which a player sees on a slide alone.
    const char* clock = "goal.time";
    if (namedInFiles(clock, strlen(clock), false)) {
        return;
    }
    if (d->scores == ScoreKind::TIME) {
        warn(d->goal.named ? d->goal.at : EntryPlace{d->file, 0, 0}, Entry{"goal", "reach"},
             "the game keeps a list of times, and no slide shows goal.time");
        return;
    }
    for (uint8_t o = 0; o < d->optionCount; ++o) {
        for (uint8_t c = 0; c < d->options[o].choiceCount; ++c) {
            const GameDefinition::Choice& choice = d->options[o].choices[c];
            if (choice.setsScores && choice.scores == ScoreKind::TIME) {
                warn(choice.at, Entry{"choice", choice.name, -1, d->options[o].name},
                     "choice \"%s\" keeps a list of times, and no slide shows goal.time",
                     choice.name);
                return;
            }
        }
    }
}

void RuleAnalysis::reportShared() {
    bool inputs[VariableStore::VARIABLES] = {};
    scoreInputs(inputs);
    for (uint8_t o = 0; o < d->optionCount; ++o) {
        const GameDefinition::Option& option = d->options[o];
        if (!option.shared) {
            continue;
        }
        const Entry entry{"option", option.name};
        bool told = false;
        for (uint8_t c = 0; c < option.choiceCount && !told; ++c) {
            const GameDefinition::Choice& choice = option.choices[c];
            if (choice.setsBalls) {
                warn(choice.at, entry,
                     "option \"%s\" has scores: shared, and its choice \"%s\" sets the balls, "
                     "which the score depends on",
                     option.name, choice.name);
                told = true;
            }
            for (uint8_t k = 0; k < choice.presetCount && !told; ++k) {
                const GameDefinition::Preset& p = d->presets[choice.firstPreset + k];
                const uint8_t v = game->store.find(p.variable, strlen(p.variable));
                if (v != VariableStore::NONE && inputs[v]) {
                    warn(p.at, entry,
                         "option \"%s\" has scores: shared, and its choice \"%s\" sets \"%s\", "
                         "which the score depends on",
                         option.name, choice.name, p.variable);
                    told = true;
                }
            }
        }
        const uint32_t choiceBits = ((1U << GameDefinition::CHOICES) - 1U)
                                    << (uint32_t(o) * GameDefinition::CHOICES);
        for (uint16_t i = 0; i < lineCount && !told; ++i) {
            const Line& l = lines[i];
            const bool reads = (uint32_t(l.optionsRead) >> o & 1U) != 0 ||
                               (uint32_t(l.choicesRead) & choiceBits) != 0;
            if (reads && l.target != VariableStore::NONE && inputs[l.target]) {
                also = l.at;
                hasAlso = true;
                warn(option.at, entry,
                     "option \"%s\" has scores: shared, and \"%.*s\" reads it, which the score "
                     "depends on",
                     option.name, int(l.length), l.text);
                told = true;
            }
        }
    }
    for (uint8_t s = 0; s < d->settingCount; ++s) {
        const GameDefinition::Setting& setting = d->settings[s];
        if (!setting.shared) {
            continue;
        }
        const Entry entry{"setting", setting.name};
        if (game->ballsSetting == s) {
            warn(setting.at, entry,
                 "setting \"%s\" has scores: shared, and it gives the balls, which the score "
                 "depends on",
                 setting.name);
            continue;
        }
        for (uint16_t i = 0; i < lineCount; ++i) {
            const Line& l = lines[i];
            if ((uint32_t(l.settingsRead) >> s & 1U) != 0 && l.target != VariableStore::NONE &&
                inputs[l.target]) {
                also = l.at;
                hasAlso = true;
                warn(setting.at, entry,
                     "setting \"%s\" has scores: shared, and \"%.*s\" reads it, which the score "
                     "depends on",
                     setting.name, int(l.length), l.text);
                break;
            }
        }
    }
}
