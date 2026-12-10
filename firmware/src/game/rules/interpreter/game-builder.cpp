#include "game-builder.h"

void GameDefinition::clear() {
    // Every entry is written whole when it is added, so the counts alone forget the entries.
    players = 1;
    balls = BALLS;
    variableCount = 0;
    intro = Phase{};
    postGame = Phase{};
    modeCount = 0;
    objectCount = 0;
    handlerCount = 0;
    lampCount = 0;
    textCount = 0;
    weightCount = 0;
    full = nullptr;
}

GameBuilder::GameBuilder(GameDefinition& definition, const char* file)
    : definition(definition), file(file) {
    definition.clear();
}

void GameBuilder::full(const char* table) {
    if (definition.full == nullptr) {
        definition.full = table;
    }
}

GameDefinition::Texts GameBuilder::keep(std::initializer_list<const char*> list) {
    GameDefinition::Texts t{definition.textCount, 0};
    for (const char* text : list) {
        if (definition.textCount >= GameDefinition::TEXTS) {
            full("texts");
            break;
        }
        definition.texts[definition.textCount++] = text;
        ++t.count;
    }
    return t;
}

GameBuilder& GameBuilder::players(uint8_t count) {
    definition.players = count;
    return *this;
}

GameBuilder& GameBuilder::balls(uint8_t count) {
    definition.balls = count;
    return *this;
}

GameBuilder& GameBuilder::variable(const char* name, int64_t start, Scope scope, uint8_t size) {
    if (definition.variableCount >= VariableStore::VARIABLES) {
        full("variables");
        return *this;
    }
    GameDefinition::Variable& v = definition.variables[definition.variableCount++];
    v = GameDefinition::Variable{};
    v.name = name;
    v.start = start;
    v.scope = scope;
    v.size = size;
    v.at = place();
    return *this;
}

GameBuilder& GameBuilder::times(const char* by) {
    if (definition.variableCount > 0) {
        definition.variables[definition.variableCount - 1].times = by;
    }
    return *this;
}

GameBuilder& GameBuilder::champion(const char* title) {
    if (definition.variableCount > 0) {
        definition.variables[definition.variableCount - 1].champion = title;
    }
    return *this;
}

GameBuilder& GameBuilder::intro(std::initializer_list<const char*> actions, const char* doneWhen) {
    definition.intro.actions = keep(actions);
    definition.intro.doneWhen = doneWhen;
    definition.intro.at = place();
    return *this;
}

GameBuilder& GameBuilder::postGame(std::initializer_list<const char*> actions,
                                   const char* doneWhen) {
    definition.postGame.actions = keep(actions);
    definition.postGame.doneWhen = doneWhen;
    definition.postGame.at = place();
    return *this;
}

GameDefinition::Object* GameBuilder::object(RuleKind kind, const char* name, uint8_t mode) {
    if (definition.objectCount >= GameDefinition::OBJECTS) {
        full("objects");
        return nullptr;
    }
    GameDefinition::Object& o = definition.objects[definition.objectCount++];
    o = GameDefinition::Object{};
    o.kind = kind;
    o.name = name;
    o.mode = mode;
    o.at = place();
    return &o;
}

GameBuilder& GameBuilder::shot(const char* name, const char* event, const char* lamp, bool stay) {
    GameDefinition::Object* o = object(RuleKind::SHOT, name, GameDefinition::GAME);
    if (o != nullptr) {
        o->event = event;
        o->lamp = lamp;
        o->flag = stay;
    }
    return *this;
}

GameBuilder& GameBuilder::group(const char* name, std::initializer_list<const char*> shots) {
    GameDefinition::Object* o = object(RuleKind::GROUP, name, GameDefinition::GAME);
    if (o != nullptr) {
        o->texts = keep(shots);
    }
    return *this;
}

ModeBuilder GameBuilder::mode(const char* name) {
    if (definition.modeCount >= GameDefinition::MODES) {
        full("modes");
        return ModeBuilder(*this, GameDefinition::MODES);
    }
    const uint8_t index = definition.modeCount++;
    GameDefinition::Mode& m = definition.modes[index];
    m = GameDefinition::Mode{};
    m.name = name;
    m.at = place();
    return ModeBuilder(*this, index);
}

ModeBuilder& ModeBuilder::priority(uint8_t value) {
    if (mode < GameDefinition::MODES) {
        game->definition.modes[mode].priority = value;
    }
    return *this;
}

ModeBuilder& ModeBuilder::startOn(std::initializer_list<const char*> events) {
    if (mode < GameDefinition::MODES) {
        game->definition.modes[mode].startOn = game->keep(events);
    }
    return *this;
}

ModeBuilder& ModeBuilder::stopOn(std::initializer_list<const char*> events) {
    if (mode < GameDefinition::MODES) {
        game->definition.modes[mode].stopOn = game->keep(events);
    }
    return *this;
}

ModeBuilder& ModeBuilder::timeout(uint32_t ms) {
    if (mode < GameDefinition::MODES) {
        game->definition.modes[mode].timeoutMs = ms;
    }
    return *this;
}

ModeBuilder& ModeBuilder::runsPlay() {
    if (mode < GameDefinition::MODES) {
        game->definition.modes[mode].runsPlay = true;
    }
    return *this;
}

ModeBuilder& ModeBuilder::once() {
    if (mode < GameDefinition::MODES) {
        game->definition.modes[mode].once = true;
    }
    return *this;
}

ModeBuilder& ModeBuilder::group(const char* name) {
    if (mode < GameDefinition::MODES) {
        game->definition.modes[mode].group = name;
    }
    return *this;
}

ModeBuilder& ModeBuilder::doneWhen(const char* condition) {
    if (mode < GameDefinition::MODES) {
        game->definition.modes[mode].doneWhen = condition;
    }
    return *this;
}

ModeBuilder& ModeBuilder::slide(const char* name) {
    if (mode < GameDefinition::MODES) {
        game->definition.modes[mode].slide = name;
    }
    return *this;
}

ModeBuilder& ModeBuilder::lamp(const char* name, const char* color) {
    GameDefinition& d = game->definition;
    if (d.lampCount >= GameDefinition::MODE_LAMPS) {
        game->full("mode lamps");
        return *this;
    }
    d.lamps[d.lampCount++] = GameDefinition::ModeLamp{mode, name, color, game->place()};
    return *this;
}

ModeBuilder& ModeBuilder::timer(const char* name, uint32_t ms, uint32_t tickMs) {
    GameDefinition::Object* o = game->object(RuleKind::TIMER, name, mode);
    if (o != nullptr) {
        o->ms = ms;
        o->tickMs = tickMs;
    }
    return *this;
}

ModeBuilder& ModeBuilder::counter(const char* name, std::initializer_list<const char*> events,
                                  int32_t target, bool repeat) {
    GameDefinition::Object* o = game->object(RuleKind::COUNTER, name, mode);
    if (o != nullptr) {
        o->texts = game->keep(events);
        o->target = target;
        o->repeat = repeat;
    }
    return *this;
}

ModeBuilder& ModeBuilder::accrual(const char* name, std::initializer_list<const char*> events,
                                  bool repeat) {
    GameDefinition::Object* o = game->object(RuleKind::ACCRUAL, name, mode);
    if (o != nullptr) {
        o->texts = game->keep(events);
        o->repeat = repeat;
    }
    return *this;
}

ModeBuilder& ModeBuilder::sequence(const char* name, std::initializer_list<const char*> events,
                                   uint32_t windowMs, bool ordered, bool repeat) {
    GameDefinition::Object* o = game->object(RuleKind::SEQUENCE, name, mode);
    if (o != nullptr) {
        o->texts = game->keep(events);
        o->ms = windowMs;
        o->flag = ordered;
        o->repeat = repeat;
    }
    return *this;
}

ModeBuilder& ModeBuilder::awards(const char* name, uint8_t count, AwardList::Order order,
                                 std::initializer_list<uint8_t> weights) {
    GameDefinition::Object* o = game->object(RuleKind::AWARDS, name, mode);
    if (o == nullptr) {
        return *this;
    }
    GameDefinition& d = game->definition;
    o->target = count;
    o->order = order;
    o->firstWeight = d.weightCount;
    for (uint8_t w : weights) {
        if (d.weightCount >= GameDefinition::WEIGHTS) {
            game->full("weights");
            break;
        }
        d.weights[d.weightCount++] = w;
        ++o->weightCount;
    }
    return *this;
}

ModeBuilder& ModeBuilder::hurry(const char* variable, int64_t from, int64_t to, uint32_t overMs) {
    GameDefinition::Object* o = game->object(RuleKind::HURRY, variable, mode);
    if (o != nullptr) {
        o->from = from;
        o->to = to;
        o->ms = overMs;
    }
    return *this;
}

ModeBuilder& ModeBuilder::on(const char* event, std::initializer_list<const char*> actions,
                             bool take) {
    GameDefinition& d = game->definition;
    if (d.handlerCount >= GameDefinition::HANDLERS) {
        game->full("handlers");
        return *this;
    }
    GameDefinition::Handler& h = d.handlers[d.handlerCount++];
    h = GameDefinition::Handler{};
    h.mode = mode;
    h.event = event;
    h.take = take;
    h.actions = game->keep(actions);
    h.at = game->place();
    return *this;
}

ModeBuilder& ModeBuilder::after(uint32_t ms, std::initializer_list<const char*> actions) {
    GameDefinition& d = game->definition;
    // The delayed lines follow the event of this mode's handler before.
    const char* event = nullptr;
    for (uint8_t i = d.handlerCount; i-- > 0;) {
        if (d.handlers[i].mode == mode && d.handlers[i].afterMs == 0) {
            event = d.handlers[i].event;
            break;
        }
    }
    if (d.handlerCount >= GameDefinition::HANDLERS) {
        game->full("handlers");
        return *this;
    }
    GameDefinition::Handler& h = d.handlers[d.handlerCount++];
    h = GameDefinition::Handler{};
    h.mode = mode;
    h.event = event;
    h.afterMs = ms;
    h.actions = game->keep(actions);
    h.at = game->place();
    return *this;
}
