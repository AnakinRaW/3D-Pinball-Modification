#include "rule-trace.h"
#include <emscripten/bind.h>
#include <emscripten/val.h>
#include <algorithm>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <vector>
#include "analysis/rule-analysis.h"
#include "game/pinball-event.h"
#include "game/rules/interpreter/game-interpreter.h"

using emscripten::val;

namespace {

// the room for an event's name, such as "counter.comets.counted"
constexpr size_t EVENT_NAME_BYTES = 64;
// the steps kept until the browser takes them, so a browser that stops asking costs no more
constexpr size_t STEPS_MAX = 5000;   // a decision: as the Studio's trace keeps them
// the mode name of a handler or an object of the game's file rather than a mode's
constexpr char GAME_NAME[] = "game";

}   // namespace

/// Follows a game's rules as the interpreter runs them, a step for each event it takes.
class RuleTrace final : public RuleWatch {
public:
    /// Watches the interpreter, where it runs without the watch.
    void follow(GameInterpreter* g, uint32_t nowUs);

    /// Gets the steps since the last call, oldest first, the step in hand finished.
    val take();

    /// Sets the ball of the running game and the values of the player up.
    ///
    /// @return  False while no game runs.
    bool situation(val s);

    void took(const RuleEvent& e) override;
    void ran(uint16_t handler) override;

private:
    /// A handler the step ran, by its place among the interpreter's handlers.
    struct Ran {
        uint16_t handler;
        int64_t scoreBefore;   // the score of the player up as the handler started
        int64_t score;         // the points its actions scored
    };

    /// Ends the scoring of the handler that runs last, at the score as it stands.
    void closeHandler();

    /// Finishes the step in hand with the game as it stands.
    void finish();

    /// Gets the names of the modes that run.
    std::vector<std::string> runningModes() const;

    /// Gets the game as it stands after a step.
    val state() const;

    /// Gets the name of a mode by its place among the definition's modes, "game" for the game.
    const char* modeName(uint8_t mode) const;

    int64_t scoreUp() const { return game->score(game->currentPlayer()); }

    GameInterpreter* game = nullptr;
    uint32_t startUs = 0;
    std::vector<uint16_t> defOf;   // each interpreter handler's place among the definition's
    bool open = false;             // a step is in hand
    bool first = true;             // no step was taken since the watch began
    uint32_t stepUs = 0;
    std::string event;
    std::vector<Ran> handlers;
    std::vector<std::string> before;   // the modes that ran as the step began
    std::vector<val> steps;
};

void RuleTrace::follow(GameInterpreter* g, uint32_t nowUs) {
    if (g == nullptr) {
        game = nullptr;
        return;
    }
    if (g == game && g->watcher == this) {
        return;
    }
    game = g;
    g->watch(this);
    startUs = nowUs;
    open = false;
    first = true;
    handlers.clear();
    steps.clear();
    // The interpreter makes a handler for each event a handler of the files lists, in their order.
    defOf.clear();
    const GameDefinition& d = *g->rules();
    for (uint16_t i = 0; i < d.handlerCount; ++i) {
        const uint8_t n = RuleAnalysis::eventsOf(d.handlers[i].event);
        for (uint8_t k = 0; k < n; ++k) {
            defOf.push_back(i);
        }
    }
}

void RuleTrace::took(const RuleEvent& e) {
    if (game == nullptr) {
        return;
    }
    finish();
    char name[EVENT_NAME_BYTES];
    RuleAnalysis::eventName(*game, e.id, name, sizeof name);
    event = name;
    // A switch's event names its lane or its channel, which the files tell apart by it.
    if (e.id < PINBALL_EVENT_TYPES) {
        event += ":" + std::to_string(e.source);
    }
    // A raised event carries the time of its cause, which for a game's first events lies before the
    // watch began. The game's time then counts from the first of them.
    if (first && int32_t(e.time - startUs) < 0) {
        startUs = e.time;
    }
    stepUs = int32_t(e.time - startUs) < 0 ? 0 : e.time - startUs;
    // A game starts its first modes in the pass that starts it, before the watch begins, so the
    // first step counts every mode that runs as started.
    before = first ? std::vector<std::string>() : runningModes();
    first = false;
    open = true;
}

void RuleTrace::ran(uint16_t handler) {
    if (game == nullptr || !open) {
        return;
    }
    closeHandler();
    handlers.push_back({handler, scoreUp(), 0});
}

void RuleTrace::closeHandler() {
    if (!handlers.empty()) {
        Ran& last = handlers.back();
        last.score = scoreUp() - last.scoreBefore;
        last.scoreBefore = scoreUp();
    }
}

void RuleTrace::finish() {
    if (!open || game == nullptr) {
        return;
    }
    closeHandler();
    open = false;
    const GameDefinition& d = *game->rules();
    val step = val::object();
    step.set("us", stepUs);
    step.set("event", event);
    val list = val::array();
    for (const Ran& r : handlers) {
        const EntryPlace at = RuleAnalysis::handlerPlace(*game, r.handler);
        const uint16_t def = r.handler < defOf.size() ? defOf[r.handler] : 0;
        const uint8_t mode = def < d.handlerCount ? d.handlers[def].mode : GameDefinition::GAME;
        val h = val::object();
        h.set("mode", std::string(modeName(mode)));
        h.set("priority", mode < d.modeCount ? d.modes[mode].priority : 0);
        h.set("event", std::string(def < d.handlerCount ? d.handlers[def].event : ""));
        h.set("file", std::string(at.file != nullptr ? at.file : ""));
        h.set("line", at.line);
        h.set("score", double(r.score));
        list.call<void>("push", h);
    }
    step.set("handlers", list);
    const std::vector<std::string> after = runningModes();
    val started = val::array();
    val ended = val::array();
    for (const std::string& m : after) {
        if (std::find(before.begin(), before.end(), m) == before.end()) {
            started.call<void>("push", m);
        }
    }
    for (const std::string& m : before) {
        if (std::find(after.begin(), after.end(), m) == after.end()) {
            ended.call<void>("push", m);
        }
    }
    step.set("started", started);
    step.set("ended", ended);
    step.set("state", state());
    handlers.clear();
    if (steps.size() >= STEPS_MAX) {
        steps.erase(steps.begin());
    }
    steps.push_back(step);
}

std::vector<std::string> RuleTrace::runningModes() const {
    std::vector<std::string> out;
    for (uint8_t m = 0; m < game->modeCount; ++m) {
        if (game->modes[m].name != nullptr && game->stack.running(game->modes[m].mode)) {
            out.emplace_back(game->modes[m].name);
        }
    }
    return out;
}

const char* RuleTrace::modeName(uint8_t mode) const {
    const GameDefinition& d = *game->rules();
    return mode < d.modeCount && d.modes[mode].name != nullptr ? d.modes[mode].name : GAME_NAME;
}

val RuleTrace::state() const {
    const GameDefinition& d = *game->rules();
    val s = val::object();
    s.set("player", game->currentPlayer());
    s.set("ball", game->ball);
    val scores = val::array();
    for (uint8_t p = 0; p < game->players(); ++p) {
        scores.call<void>("push", double(game->score(p)));
    }
    s.set("scores", scores);
    val modes = val::array();
    for (uint8_t m = 0; m < game->modeCount; ++m) {
        const GameInterpreter::ModeRun& run = game->modes[m];
        if (run.name == nullptr || !game->stack.running(run.mode)) {
            continue;
        }
        val e = val::object();
        e.set("name", std::string(run.name));
        e.set("priority", run.mode.priority());
        const bool timed = run.timeout != UINT8_MAX && run.timeout < game->objectCount &&
                           game->objects[run.timeout].kind == RuleKind::TIMER;
        e.set("leftMs", timed ? val(static_cast<const GameTimer*>(game->objects[run.timeout].rule)
                                        ->remainingMs())
                              : val::null());
        modes.call<void>("push", e);
    }
    s.set("modes", modes);
    val values = val::object();
    for (uint8_t v = 0; v < d.variableCount; ++v) {
        if (d.variables[v].name != nullptr) {
            values.set(d.variables[v].name, double(game->value(d.variables[v].name)));
        }
    }
    s.set("values", values);
    val counts = val::object();
    for (uint8_t o = 0; o < game->objectCount; ++o) {
        const GameInterpreter::Object& object = game->objects[o];
        if (object.kind != RuleKind::COUNTER || object.name == nullptr || object.rule == nullptr) {
            continue;
        }
        const std::string key = std::string(modeName(object.mode)) + "." + object.name;
        counts.set(key, static_cast<const Counter*>(object.rule)->value());
    }
    s.set("counts", counts);
    return s;
}

val RuleTrace::take() {
    finish();
    val out = val::array();
    for (const val& s : steps) {
        out.call<void>("push", s);
    }
    steps.clear();
    return out;
}

bool RuleTrace::situation(val s) {
    if (game == nullptr || game->phase != GameInterpreter::Phase::PLAY) {
        return false;
    }
    const val ball = s["ball"];
    if (ball.isNumber() && ball.as<int>() >= 1) {
        game->ball = uint8_t(ball.as<int>());
    }
    const val values = s["values"];
    if (values.isUndefined() || values.isNull()) {
        return true;
    }
    const val keys = val::global("Object").call<val>("keys", values);
    const uint32_t count = keys["length"].as<uint32_t>();
    for (uint32_t i = 0; i < count; ++i) {
        const std::string name = keys[i].as<std::string>();
        const val v = values[name];
        int64_t number = 0;
        if (v.isNumber()) {
            number = int64_t(v.as<double>());
        } else if (v.isString()) {
            // A value written as text counts where it is a whole number.
            const std::string text = v.as<std::string>();
            char* end = nullptr;
            number = strtoll(text.c_str(), &end, 10);
            if (end == text.c_str() || *end != '\0') {
                continue;
            }
        } else {
            continue;
        }
        const uint8_t id = game->store.find(name.c_str(), name.size());
        if (id != VariableStore::NONE) {
            game->store.set(game->store.slot(id), number);
        }
    }
    finish();
    steps.clear();
    return true;
}

namespace {

RuleTrace trace;

val ruleTrace() {
    return trace.take();
}

bool ruleSituation(val situation) {
    return trace.situation(situation);
}

}   // namespace

void traceFollow(GameInterpreter* game, uint32_t nowUs) {
    trace.follow(game, nowUs);
}

EMSCRIPTEN_BINDINGS(rule_trace) {
    emscripten::function("ruleTrace", &ruleTrace);
    emscripten::function("ruleSituation", &ruleSituation);
}
