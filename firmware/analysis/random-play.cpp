#include "random-play.h"
#include "logging/debug-log.h"
#include "components/slide-files.h"
#include "analysis/rule-analysis.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace {

/// The time a run starts at, so every run of a seed reads the same times.
constexpr uint32_t START_MS = 1000;
constexpr uint32_t US_PER_MS_PLAY = 1000;
/// The longest step of the clock between two looks at the game.
constexpr uint32_t STEP_MS = 100;   // a decision: a hurry-up's step
/// A release takes this long until the ball lies in the plunger lane.
constexpr uint32_t RELEASE_MS = 500;   // a decision: about the drain's release
/// A launch takes this long from the plunger lane to a top lane.
constexpr uint32_t LAUNCH_MS = 1000;   // a decision: a plunger's shot
/// A drained ball takes this long into the store.
constexpr uint32_t STORE_MS = 800;   // a decision: the drain's ramp to its store
/// A ball the scoop kicks out reaches the playfield after this long.
constexpr uint32_t KICK_MS = 200;   // a decision
/// A ball stays on the playfield for at least DRAIN_MIN_MS and for up to DRAIN_SPAN_MS more.
constexpr uint32_t DRAIN_MIN_MS = 5000;     // a decision: a quick drain
constexpr uint32_t DRAIN_SPAN_MS = 50000;   // a decision: 30 s on average
/// A ball on the playfield hits a part every HIT_MIN_MS to HIT_MIN_MS + HIT_SPAN_MS.
constexpr uint32_t HIT_MIN_MS = 500;     // a decision: a bumper's quick rebound
constexpr uint32_t HIT_SPAN_MS = 1500;   // a decision: a shot about once a second
/// One hit in AIMED_EVERY finds a lit shot, as a player aims at one.
constexpr uint32_t AIMED_EVERY = 4;   // a decision: an average player
/// A choice waits this long for a press, at most.
constexpr uint32_t CHOICE_MS = 2000;
/// How often the variables are looked at for the range of a 64-bit number.
constexpr uint32_t VARIABLES_MS = 1000;
constexpr uint32_t MS_PER_MIN = 60000;
/// A touch's place on the screen, as TouchPoint packs it: x in the low half, y above.
constexpr uint32_t SCREEN_WIDTH = 320;
constexpr uint32_t SCREEN_HEIGHT = 240;
constexpr uint32_t TOUCH_Y_SHIFT_PLAY = 16;
/// A sea lion shot turns it by this many whole degrees at most.
constexpr uint32_t TURN_MAX_DEG = 360;
constexpr uint32_t PATH_BYTES = 64;
/// The shifts of Marsaglia's xorshift32, which runs through every value but 0.
constexpr uint32_t XORSHIFT_A = 13;
constexpr uint32_t XORSHIFT_B = 17;
constexpr uint32_t XORSHIFT_C = 5;
/// Spreads neighboring seeds over the generator's values, Knuth's multiplicative hash.
constexpr uint32_t SEED_SPREAD = 2654435761U;

/// A part of the machine a ball hits, with the sources the machine has of it.
struct Part {
    EventType type;
    uint8_t low;
    uint8_t high;
};
constexpr Part PARTS[] = {
    {EventType::TOP_LANE_PASSED, 1, 3}, {EventType::RAMP_PASSED, 1, 3},
    {EventType::BUMPER_HIT, 1, 3},      {EventType::BELL_HIT, 1, 2},
    {EventType::TARGET_HIT, 1, 2},      {EventType::INLANE_PASSED, 1, 4},
    {EventType::ORBIT_PASSED, 0, 0},    {EventType::SEA_LION_SHOT, 0, 0},
    {EventType::BALL_IN_SCOOP, 0, 0},   {EventType::SCREEN_TAPPED, 0, 0},
    {EventType::FLIPPER_PRESSED, 1, 2}, {EventType::TOGGLE_SWITCHED, 0, 0},
};
constexpr uint32_t PART_COUNT = sizeof PARTS / sizeof PARTS[0];

/// Gets the highest source of a part, which the machine config names for the bells and the
/// targets.
uint8_t highOf(const Part& part, const HitNumbers& hits) {
    if (part.type == EventType::BELL_HIT) {
        return hits.bells;
    }
    if (part.type == EventType::TARGET_HIT) {
        return hits.targets;
    }
    return part.high;
}

}   // namespace

RandomPlay::RandomPlay(GameInterpreter& game, Machine& machine, PlayClock& clock)
    : game(game), machine(machine), clock(clock) {}

uint16_t RandomPlay::play(uint16_t runs, uint32_t seed, PlayReport& report) {
    if (!game.checked || !game.sound) {
        return 0;
    }
    runs = runs > RUNS_MAX ? RUNS_MAX : runs;
    const GameDefinition& d = game.definition;
    // The definition's handler of each of the interpreter's handlers, as the check made them.
    uint16_t h = 0;
    for (uint16_t i = 0; i < d.handlerCount; ++i) {
        if (d.handlers[i].mode >= d.modeCount) {
            continue;
        }
        const uint8_t n = RuleAnalysis::eventsOf(d.handlers[i].event);
        for (uint8_t k = 0; k < n && h < game.handlerCount; ++k) {
            defOf[h++] = i;
        }
    }
    if (h != game.handlerCount) {
        DEBUG_LOG("RandomPlay::play: %u handlers made of %u, coverage is off\n", unsigned(h),
                  unsigned(game.handlerCount));
    }
    for (uint8_t i = 0; i < d.objectCount; ++i) {
        shotHit[i] = EventMatch{};
        if (d.objects[i].kind == RuleKind::SHOT && d.objects[i].event != nullptr) {
            game.resolveEvent(d.objects[i].event, shotHit[i]);
        }
    }
    memset(handlerTally, 0, sizeof handlerTally);
    memset(modeTally, 0, sizeof modeTally);
    memset(awardTally, 0, sizeof awardTally);
    for (Spread& s : spreads) {
        s = Spread{};
    }
    goalNamed = game.pickedGoal() != nullptr;
    goalGameCount = 0;
    goalReachCount = 0;
    goalTimeCount = 0;
    GameDrain* drain = machine.drain;
    GameScoop* scoop = machine.scoop;
    GameJournal* journal = machine.journal;
    machine.drain = this;
    machine.scoop = this;
    machine.journal = nullptr;
    RuleWatch* const watcher = game.watcher;
    game.watcher = this;
    findingCount = 0;
    keepMachine(false);
    // The runs neither read nor write the game's file of machine variables, so each run starts
    // from the values the call found.
    const bool machineFile = game.machineVariables;
    game.machineVariables = false;
    for (uint16_t r = 0; r < runs; ++r) {
        playOne(seed + r);
    }
    keepMachine(true);
    game.machineVariables = machineFile;
    game.watcher = watcher;
    machine.drain = drain;
    machine.scoop = scoop;
    machine.journal = journal;
    for (uint8_t i = 0; i < findingCount; ++i) {
        const Finding& f = findings[i];
        // The text, its count of runs and its detail, each up to TEXT_BYTES.
        char line[2 * TEXT_BYTES + TEXT_BYTES / 4];
        snprintf(line, sizeof line, "%s, in %u of %u runs%s", f.text, unsigned(f.runs),
                 unsigned(runs), f.detail);
        FileProblem problem{f.at.file, f.at.line, f.at.column, line};
        problem.entry = f.entry;
        report.found(problem, true, f.seed);
    }
    qsort(goalTimes, goalTimeCount, sizeof goalTimes[0], [](const void* a, const void* b) {
        const uint32_t x = *static_cast<const uint32_t*>(a);
        const uint32_t y = *static_cast<const uint32_t*>(b);
        return x < y ? -1 : (x > y ? 1 : 0);
    });
    reportCoverage(runs, report);
    return runs;
}

uint32_t RandomPlay::goalMedianMs() const {
    return goalTimeCount == 0 ? Game::NO_TIME : goalTimes[(goalTimeCount - 1) / 2];
}

void RandomPlay::noteGoal() {
    if (!goalNamed) {
        return;
    }
    for (uint8_t p = 0; p < game.players(); ++p) {
        ++goalGameCount;
        const uint32_t ms = game.time(p);
        if (ms == Game::NO_TIME) {
            continue;
        }
        ++goalReachCount;
        if (goalTimeCount < RUNS_MAX) {
            goalTimes[goalTimeCount++] = ms;
        }
    }
}

void RandomPlay::playOne(uint32_t seed) {
    const GameDefinition& d = game.definition;
    seedOfRun = seed;
    // The generator stays at 0 for ever, so 0 starts at 1.
    randomState = seed * SEED_SPREAD;
    randomState = randomState == 0 ? 1 : randomState;
    nowMs = START_MS;
    stopped = false;
    lastEvent = NO_EVENT;
    store = GameInterpreter::MACHINE_BALLS;
    releaseRuns = false;
    scoopHolds = false;
    for (uint8_t b = 0; b < GameInterpreter::MACHINE_BALLS; ++b) {
        onField[b] = false;
        inUse[b] = false;
    }
    for (Pending& p : dues) {
        p = Pending{};
    }
    memset(handlerRan, 0, sizeof handlerRan);
    memset(awardGiven, 0, sizeof awardGiven);
    memset(variableTold, 0, sizeof variableTold);
    memset(gained, 0, sizeof gained);
    lastScore = 0;
    clock.pass(nowMs * US_PER_MS_PLAY);
    // The machine's variables start each run as the call found them.
    keepMachine(true);
    game.seed(seed);
    game.start(machine);
    dropped = game.droppedEvents();
    noteDropped();
    const EntryPlace whole{d.file, 0, 0};
    // The intro, then Play, then Post-game, each until it ends or reaches its limit.
    uint32_t since = nowMs;
    while (!game.done() && !stopped) {
        if (nowMs - since > PHASE_LIMIT_MS) {
            note(whole, "phase intro", true, "the intro has not ended after %lu min",
                 static_cast<unsigned long>(PHASE_LIMIT_MS / MS_PER_MIN));
            break;
        }
        step(STEP_MS);
    }
    if (!stopped && game.done()) {
        game.play();
        // Further players join during the first ball.
        for (uint32_t extra = draw(d.players); extra > 0; --extra) {
            game.addPlayer();
        }
        gameStartMs = nowMs;
        ballStartMs = nowMs;
        ballSeen = game.ball;
        playerSeen = game.currentPlayer();
        nextHitMs = nowMs;
        while (!game.done() && !stopped) {
            step(STEP_MS);
            if (game.ball != ballSeen || game.currentPlayer() != playerSeen) {
                ballSeen = game.ball;
                playerSeen = game.currentPlayer();
                ballStartMs = nowMs;
            }
            if (nowMs - ballStartMs > BALL_LIMIT_MS) {
                describeBall();
                note(whole, "game", true, "a ball has not ended after %lu min",
                     static_cast<unsigned long>(BALL_LIMIT_MS / MS_PER_MIN));
            } else if (nowMs - gameStartMs > GAME_LIMIT_MS) {
                note(whole, "game", true, "the game has not ended after %lu min",
                     static_cast<unsigned long>(GAME_LIMIT_MS / MS_PER_MIN));
            }
        }
        notePlayed();
        noteGoal();
        if (!stopped) {
            game.end();
            since = nowMs;
            while (!game.done() && !stopped) {
                if (nowMs - since > PHASE_LIMIT_MS) {
                    note(whole, "phase post_game", true, "post_game has not ended after %lu min",
                         static_cast<unsigned long>(PHASE_LIMIT_MS / MS_PER_MIN));
                    break;
                }
                step(STEP_MS);
            }
        }
    }
    for (uint16_t i = 0; i < d.handlerCount; ++i) {
        handlerTally[i] = uint16_t(handlerTally[i] + (handlerRan[i] ? 1 : 0));
    }
    for (uint8_t o = 0; o < d.objectCount; ++o) {
        for (uint8_t k = 0; k < AwardList::AWARDS_MAX; ++k) {
            awardTally[o][k] = uint16_t(awardTally[o][k] + (awardGiven[o][k] ? 1 : 0));
        }
    }
    game.stop();
}

void RandomPlay::describeBall() {
    const size_t room = sizeof detail;
    auto n = size_t(snprintf(detail, room, "; in the first, ball %u of player %u",
                             unsigned(ballSeen), unsigned(playerSeen + 1)));
    const char* joiner = " ran with ";
    for (uint8_t m = 0; m < game.modeCount && n < room; ++m) {
        if (!game.modes[m].base && game.stack.running(game.modes[m].mode)) {
            n += size_t(snprintf(detail + n, room - n, "%s%s", joiner, game.modes[m].name));
            joiner = ", ";
        }
    }
}

void RandomPlay::notePlayed() {
    for (uint8_t m = 0; m < game.modeCount; ++m) {
        bool played = false;
        for (uint8_t p = 0; p < game.players(); ++p) {
            played = played || game.modes[m].played[p] > 0;
        }
        played = played || game.modes[m].base;
        if (!played) {
            continue;
        }
        ++modeTally[m];
        Spread& s = spreads[m];
        s.low = s.runs == 0 || gained[m] < s.low ? gained[m] : s.low;
        s.high = s.runs == 0 || gained[m] > s.high ? gained[m] : s.high;
        s.total += gained[m];
        ++s.runs;
    }
}

void RandomPlay::step(uint32_t ms) {
    const uint32_t until = nowMs + ms;
    for (;;) {
        // The earliest of the steps that wait, and of the playfield's next hit.
        uint8_t next = DUES;
        for (uint8_t i = 0; i < DUES; ++i) {
            if (dues[i].due != Due::NONE && dues[i].atMs <= until &&
                (next == DUES || dues[i].atMs < dues[next].atMs)) {
                next = i;
            }
        }
        bool ball = false;
        for (bool b : onField) {
            ball = ball || b;
        }
        const bool hits = (ball || game.choosing()) && nextHitMs <= until &&
                          (next == DUES || nextHitMs < dues[next].atMs);
        if (next == DUES && !hits) {
            break;
        }
        const uint32_t at = hits ? nextHitMs : dues[next].atMs;
        nowMs = at > nowMs ? at : nowMs;
        clock.pass(nowMs * US_PER_MS_PLAY);
        if (hits) {
            if (game.choosing()) {
                if (draw(2) == 0) {
                    pressButton();
                }
                nextHitMs = nowMs + draw(CHOICE_MS) + 1;
            } else {
                hit();
                nextHitMs = nowMs + HIT_MIN_MS + draw(HIT_SPAN_MS);
            }
            continue;
        }
        const Pending p = dues[next];
        dues[next] = Pending{};
        switch (p.due) {
        case Due::RELEASED: {
            releaseRuns = false;
            store = store > 0 ? uint8_t(store - 1) : 0;
            uint8_t b = 0;
            while (b < GameInterpreter::MACHINE_BALLS - 1 && inUse[b]) {
                ++b;
            }
            inUse[b] = true;
            hand(EventType::BALL_RELEASED, 0, store);
            wait(Due::LAUNCHED, LAUNCH_MS, b);
            break;
        }
        case Due::LAUNCHED:
            onField[p.ball] = true;
            nextHitMs = nowMs + HIT_MIN_MS;
            hand(EventType::TOP_LANE_PASSED, uint8_t(1 + draw(3)));
            drainLater(p.ball);
            break;
        case Due::DRAINED:
            // A ball in the scoop drains once it is back on the playfield, so its time there
            // runs on.
            if (onField[p.ball]) {
                onField[p.ball] = false;
                hand(EventType::BALL_DRAINED);
                wait(Due::STORED, STORE_MS, p.ball);
            } else {
                wait(Due::DRAINED, KICK_MS, p.ball);
            }
            break;
        case Due::STORED:
            inUse[p.ball] = false;
            store = uint8_t(store + 1);
            hand(EventType::BALL_STORED, 0, store);
            break;
        case Due::LEFT_SCOOP:
            onField[p.ball] = true;
            hand(EventType::BALL_LEFT_SCOOP);
            break;
        case Due::NONE:
            break;
        }
    }
    nowMs = until;
    clock.pass(nowMs * US_PER_MS_PLAY);
    game.update(nowMs * US_PER_MS_PLAY);
    noteDropped();
    // The score each running mode was there for.
    if (game.scoreSlot != UINT16_MAX) {
        int64_t score = 0;
        for (uint8_t p = 0; p < game.players(); ++p) {
            score += game.store.get(game.scoreSlot, p);
        }
        const int64_t delta = score - lastScore;
        lastScore = score;
        for (uint8_t m = 0; delta != 0 && m < game.modeCount; ++m) {
            if (game.stack.running(game.modes[m].mode)) {
                gained[m] += delta;
            }
        }
    }
}

void RandomPlay::hand(EventType type, uint8_t source, uint32_t payload) {
    game.event(PinballEvent{nowMs * US_PER_MS_PLAY, type, source, payload});
    noteDropped();
    if (nowMs % VARIABLES_MS < STEP_MS) {
        const GameDefinition& d = game.definition;
        for (uint8_t v = 0; v < d.variableCount; ++v) {
            const uint8_t id = game.store.find(d.variables[v].name, strlen(d.variables[v].name));
            for (uint8_t k = 0; id != VariableStore::NONE && k < game.store.size(id); ++k) {
                for (uint8_t p = 0; p < game.players() && !variableTold[v]; ++p) {
                    const int64_t value = game.store.get(uint16_t(game.store.slot(id) + k), p);
                    variableTold[v] = value == INT64_MAX || value == INT64_MIN;
                    if (variableTold[v]) {
                        char entry[ENTRY_BYTES];
                        snprintf(entry, sizeof entry, "variable %s", d.variables[v].name);
                        note(d.variables[v].at, entry, false,
                             "variable \"%s\" stopped at the range of a 64-bit number",
                             d.variables[v].name);
                    }
                }
            }
        }
    }
}

void RandomPlay::noteDropped() {
    if (game.droppedEvents() <= dropped) {
        return;
    }
    // The event taken last is the one whose chain filled the queue.
    char name[GameDefinition::JOINED_NAME_BYTES];
    RuleAnalysis::eventName(game, lastEvent, name, sizeof name);
    const EntryPlace whole{game.definition.file, 0, 0};
    char entry[ENTRY_BYTES];
    snprintf(entry, sizeof entry, "event %s", name);
    note(whole, entry, false, "the queue of events overflowed while \"%s\" was handled", name);
    dropped = game.droppedEvents();
}

void RandomPlay::hit() {
    if (draw(AIMED_EVERY) == 0 && hitLit()) {
        return;
    }
    const Part& part = PARTS[draw(PART_COUNT)];
    const uint8_t high = highOf(part, hits);
    // A machine without a part of the kind lets the ball miss.
    if (high < part.low) {
        return;
    }
    const uint8_t source = uint8_t(part.low + draw(uint32_t(high - part.low) + 1));
    switch (part.type) {
    case EventType::BALL_IN_SCOOP:
        for (uint8_t b = 0; b < GameInterpreter::MACHINE_BALLS && !scoopHolds; ++b) {
            if (onField[b]) {
                onField[b] = false;
                scoopHolds = true;
                scoopBall = b;
                scoopSince = nowMs;
                hand(EventType::BALL_IN_SCOOP);
            }
        }
        return;
    case EventType::SCREEN_TAPPED:
        if (!pressButton()) {
            hand(part.type, 0, draw(SCREEN_WIDTH) | draw(SCREEN_HEIGHT) << TOUCH_Y_SHIFT_PLAY);
        }
        return;
    case EventType::FLIPPER_PRESSED:
        hand(EventType::FLIPPER_PRESSED, source);
        hand(EventType::FLIPPER_RELEASED, source);
        return;
    case EventType::SEA_LION_SHOT:
        hand(part.type, 0, draw(TURN_MAX_DEG));
        return;
    case EventType::TOGGLE_SWITCHED:
        hand(part.type, 0, draw(2));
        return;
    default:
        hand(part.type, source);
        return;
    }
}

bool RandomPlay::hitLit() {
    const GameDefinition& d = game.definition;
    uint8_t lit[GameDefinition::OBJECTS];
    uint8_t count = 0;
    for (uint8_t i = 0; i < d.objectCount; ++i) {
        const Rule* rule = game.objects[i].rule;
        if (d.objects[i].kind == RuleKind::SHOT && rule != nullptr &&
            static_cast<const Shot*>(rule)->lit() && shotHit[i].id < PINBALL_EVENT_TYPES) {
            lit[count++] = i;
        }
    }
    if (count == 0) {
        return false;
    }
    const EventMatch& match = shotHit[lit[draw(count)]];
    const EventType type = EventType(match.id);
    if (type == EventType::BALL_IN_SCOOP) {
        if (scoopHolds) {
            return false;
        }
        for (uint8_t b = 0; b < GameInterpreter::MACHINE_BALLS && !scoopHolds; ++b) {
            if (onField[b]) {
                onField[b] = false;
                scoopHolds = true;
                scoopBall = b;
                scoopSince = nowMs;
            }
        }
    }
    uint8_t source = match.source == EventMatch::ANY ? 0 : uint8_t(match.source);
    for (const Part& p : PARTS) {
        const uint8_t high = highOf(p, hits);
        if (p.type == type && match.source == EventMatch::ANY && high >= p.low) {
            source = uint8_t(p.low + draw(uint32_t(high - p.low) + 1));
        }
    }
    hand(type, source);
    return true;
}

bool RandomPlay::pressButton() {
    const GameDefinition& d = game.definition;
    const char* shown[GameInterpreter::BUTTONS];
    uint8_t count = 0;
    for (uint8_t m = 0; m < d.modeCount; ++m) {
        if (d.modes[m].slide == nullptr || !game.stack.running(game.modes[m].mode)) {
            continue;
        }
        char path[PATH_BYTES];
        snprintf(path, sizeof path, "%s/%s", game.id(), d.modes[m].slide);
        const SlideLayout* layout = machine.slides.find(path);
        for (uint16_t i = 0; layout != nullptr && i < layout->size(); ++i) {
            const SlideWidget& w = (*layout)[i];
            if (w.kind == WidgetKind::BUTTON && w.name[0] != '\0' &&
                count < GameInterpreter::BUTTONS) {
                shown[count++] = w.name;
            }
        }
    }
    return count > 0 && game.press(shown[draw(count)]);
}

bool RandomPlay::release() {
    if (releaseRuns || store == 0) {
        return false;
    }
    releaseRuns = true;
    wait(Due::RELEASED, RELEASE_MS);
    return true;
}

bool RandomPlay::fire() {
    if (!scoopHolds) {
        return false;
    }
    scoopHolds = false;
    wait(Due::LEFT_SCOOP, KICK_MS, scoopBall);
    return true;
}

void RandomPlay::took(const RuleEvent& e) {
    lastEvent = e.id;
    const GameDefinition& d = game.definition;
    for (uint8_t o = 0; o < d.objectCount; ++o) {
        if (d.objects[o].kind == RuleKind::AWARDS && game.objects[o].firstEvent == e.id &&
            e.source < AwardList::AWARDS_MAX) {
            awardGiven[o][e.source] = true;
        }
    }
}

void RandomPlay::ran(uint16_t handler) {
    handlerRan[defOf[handler]] = true;
}

void RandomPlay::wait(Due due, uint32_t ms, uint8_t ball) {
    for (Pending& p : dues) {
        if (p.due == Due::NONE) {
            p = Pending{due, nowMs + ms, ball};
            return;
        }
    }
    DEBUG_LOG("RandomPlay::wait: no room for a further step\n");
}

void RandomPlay::drainLater(uint8_t ball) {
    wait(Due::DRAINED, DRAIN_MIN_MS + draw(DRAIN_SPAN_MS), ball);
}

void RandomPlay::keepMachine(bool back) {
    const GameDefinition& d = game.definition;
    uint16_t at = 0;
    for (uint8_t v = 0; v < d.variableCount; ++v) {
        if (d.variables[v].scope != Scope::MACHINE) {
            continue;
        }
        const uint8_t id = game.store.find(d.variables[v].name, strlen(d.variables[v].name));
        for (uint8_t k = 0; id != VariableStore::NONE && k < game.store.size(id); ++k) {
            const auto slot = uint16_t(game.store.slot(id) + k);
            if (at < VariableStore::MACHINE_SLOTS) {
                if (back) {
                    game.store.set(slot, 0, machineValues[at]);
                } else {
                    machineValues[at] = game.store.get(slot, 0);
                }
                ++at;
            }
        }
    }
}

uint32_t RandomPlay::draw(uint32_t below) {
    // The generator repeats from its seed.
    randomState ^= randomState << XORSHIFT_A;
    randomState ^= randomState >> XORSHIFT_B;
    randomState ^= randomState << XORSHIFT_C;
    return below == 0 ? 0 : randomState % below;
}

void RandomPlay::note(const EntryPlace& at, const char* entry, bool ends, const char* format, ...) {
    va_list arguments;
    va_start(arguments, format);
    vsnprintf(text, sizeof text, format, arguments);
    va_end(arguments);
    stopped = stopped || ends;
    char detail[TEXT_BYTES];
    snprintf(detail, sizeof detail, "%s", this->detail);
    this->detail[0] = '\0';
    // A finding that an earlier run made counts this run as well, once.
    for (uint8_t i = 0; i < findingCount; ++i) {
        Finding& f = findings[i];
        if (strcmp(f.text, text) == 0) {
            if (f.lastSeed != seedOfRun || f.runs == 0) {
                f.lastSeed = seedOfRun;
                ++f.runs;
            }
            return;
        }
    }
    if (findingCount == FINDINGS) {
        DEBUG_LOG("RandomPlay::note: no room for a further finding\n");
        return;
    }
    Finding& f = findings[findingCount++];
    snprintf(f.text, sizeof f.text, "%s", text);
    snprintf(f.detail, sizeof f.detail, "%s", detail);
    snprintf(f.entry, sizeof f.entry, "%s", entry);
    f.at = at;
    f.seed = seedOfRun;
    f.lastSeed = seedOfRun;
    f.runs = 1;
}

void RandomPlay::found(PlayReport& report, const EntryPlace& at, const char* entry, bool seeded,
                       uint32_t seed) {
    FileProblem problem{at.file, at.line, at.column, text};
    problem.entry = entry;
    report.found(problem, seeded, seed);
}

void RandomPlay::reportCoverage(uint16_t runs, PlayReport& report) {
    const GameDefinition& d = game.definition;
    const GameDefinition::Goal* goal = game.pickedGoal();
    if (runs > 0 && goal != nullptr && goal->reach != nullptr && goalReachCount == 0) {
        snprintf(text, sizeof text, "the goal \"%s\" held in none of %u runs", goal->reach,
                 unsigned(runs));
        found(report, goal->at, "goal", false, 0);
    }
    for (uint16_t i = 0; i < d.handlerCount; ++i) {
        if (d.handlers[i].mode < d.modeCount && handlerTally[i] == 0) {
            snprintf(text, sizeof text, "handler \"%s\" never ran in %u runs",
                     d.handlers[i].event == nullptr ? "" : d.handlers[i].event, unsigned(runs));
            char entry[ENTRY_BYTES];
            snprintf(entry, sizeof entry, "handler %s/%s", d.modes[d.handlers[i].mode].name,
                     d.handlers[i].event == nullptr ? "" : d.handlers[i].event);
            found(report, d.handlers[i].at, entry, false, 0);
        }
    }
    for (uint8_t m = 0; m < d.modeCount; ++m) {
        if (modeTally[m] == 0) {
            snprintf(text, sizeof text, "mode \"%s\" never ran in %u runs", d.modes[m].name,
                     unsigned(runs));
            char entry[ENTRY_BYTES];
            snprintf(entry, sizeof entry, "mode %s", d.modes[m].name);
            found(report, d.modes[m].at, entry, false, 0);
        }
    }
    for (uint8_t o = 0; o < d.objectCount; ++o) {
        const GameDefinition::Object& list = d.objects[o];
        if (list.kind != RuleKind::AWARDS) {
            continue;
        }
        for (int32_t k = 0; k < list.target && k < AwardList::AWARDS_MAX; ++k) {
            if (awardTally[o][k] == 0) {
                snprintf(text, sizeof text, "award %ld of \"%s\" never went out in %u runs",
                         static_cast<long>(k), list.name, unsigned(runs));
                char entry[ENTRY_BYTES];
                snprintf(entry, sizeof entry, "awards %s", list.name);
                found(report, list.at, entry, false, 0);
            }
        }
    }
}
