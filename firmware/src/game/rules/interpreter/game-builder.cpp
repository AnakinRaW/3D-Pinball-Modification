#include "game-builder.h"
#include <stdio.h>
#include <string.h>

/// The room for an event's source in its name: a colon, the digits of the largest source and the
/// end.
constexpr size_t SOURCE_BYTES = 8;

void GameDefinition::clear() {
    // Every entry is written whole when it is added, so the counts alone forget the entries.
    players = 1;
    balls = BALLS;
    ballsSetting = nullptr;
    goal = Goal{};
    scores = Scores::SCORE;
    settingCount = 0;
    optionCount = 0;
    presetCount = 0;
    variableCount = 0;
    intro = Phase{};
    postGame = Phase{};
    modeCount = 0;
    objectCount = 0;
    handlerCount = 0;
    lampCount = 0;
    textCount = 0;
    weightCount = 0;
    cardCount = 0;
    nameBytes = 0;
    full = nullptr;
    file = "";
}

GameBuilder::GameBuilder(GameDefinition& definition, const char* file)
    : definition(definition), file(file) {
    definition.clear();
    definition.file = file;
}

void GameBuilder::full(const char* table) {
    if (definition.full == nullptr) {
        definition.full = table;
    }
}

namespace {

/// Appends a text to a name, false where the name has no room left for it and its end.
bool append(char* out, size_t& length, const char* text) {
    const size_t n = strlen(text);
    if (length + n >= GameDefinition::JOINED_NAME_BYTES) {
        return false;
    }
    memcpy(out + length, text, n);
    length += n;
    out[length] = '\0';
    return true;
}

}   // namespace

const char* GameBuilder::name(const GameEvent& event) {
    // A pinball event from any source keeps its name as it stands.
    if (event.part(1) == nullptr && event.source() == GameEvent::ANY_SOURCE &&
        event.condition() == nullptr) {
        return event.part(0);
    }
    char text[GameDefinition::JOINED_NAME_BYTES] = {};
    size_t length = 0;
    bool fits = true;
    for (uint8_t i = 0; i < 3 && event.part(i) != nullptr; ++i) {
        fits = fits && (i == 0 || append(text, length, ".")) && append(text, length, event.part(i));
    }
    if (event.source() != GameEvent::ANY_SOURCE) {
        char source[SOURCE_BYTES];
        snprintf(source, sizeof source, ":%d", int(event.source()));
        fits = fits && append(text, length, source);
    }
    if (event.condition() != nullptr) {
        fits = fits && append(text, length, "{") && append(text, length, event.condition()) &&
               append(text, length, "}");
    }
    if (!fits) {
        full("name length");
        return nullptr;
    }
    // An equal name joined before serves again.
    GameDefinition& d = definition;
    for (uint16_t at = 0; at < d.nameBytes; at = uint16_t(at + strlen(d.names + at) + 1)) {
        if (strcmp(d.names + at, text) == 0) {
            return d.names + at;
        }
    }
    if (d.nameBytes + length + 1 > GameDefinition::JOINED_BYTES) {
        full("names");
        return nullptr;
    }
    char* kept = d.names + d.nameBytes;
    memcpy(kept, text, length + 1);
    d.nameBytes = uint16_t(d.nameBytes + length + 1);
    return kept;
}

GameDefinition::Texts GameBuilder::keep(std::initializer_list<GameEvent> events) {
    GameDefinition::Texts t{definition.textCount, 0};
    for (const GameEvent& e : events) {
        const char* text = name(e);
        // An event without room for its name is left out, and the check reports the room.
        if (text == nullptr) {
            continue;
        }
        if (definition.textCount >= GameDefinition::TEXTS) {
            full("texts");
            break;
        }
        definition.texts[definition.textCount++] = text;
        ++t.count;
    }
    return t;
}

GameDefinition::Texts GameBuilder::keep(std::initializer_list<ShotName> shots) {
    GameDefinition::Texts t{definition.textCount, 0};
    for (const ShotName& s : shots) {
        if (definition.textCount >= GameDefinition::TEXTS) {
            full("texts");
            break;
        }
        definition.texts[definition.textCount++] = s.name;
        ++t.count;
    }
    return t;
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

GameBuilder& GameBuilder::times(const char* by, int64_t per) {
    if (definition.variableCount > 0) {
        definition.variables[definition.variableCount - 1].times = by;
        definition.variables[definition.variableCount - 1].per = per;
    }
    return *this;
}

GameBuilder& GameBuilder::starts(std::initializer_list<const char*> values) {
    if (definition.variableCount > 0) {
        definition.variables[definition.variableCount - 1].starts = keep(values);
    }
    return *this;
}

GameBuilder& GameBuilder::champion(const char* title) {
    if (definition.variableCount > 0) {
        definition.variables[definition.variableCount - 1].champion = title;
    }
    return *this;
}

GameBuilder& GameBuilder::title(const char* text) {
    if (definition.variableCount > 0) {
        definition.variables[definition.variableCount - 1].title = text;
    }
    return *this;
}

GameBuilder& GameBuilder::card(const char* title, const char* text, const char* when) {
    if (definition.cardCount < GameDefinition::CARD_LINES) {
        GameDefinition::CardLine& line = definition.card[definition.cardCount];
        line = GameDefinition::CardLine{};
        line.title = title;
        line.text = text;
        line.when = when;
        line.at = place();
        definition.cardCount = uint8_t(definition.cardCount + 1);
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

GameBuilder& GameBuilder::shot(ShotName shot, GameEvent hit, const char* lamp, bool stay) {
    GameDefinition::Object* o = object(RuleKind::SHOT, shot.name, GameDefinition::GAME);
    if (o != nullptr) {
        o->event = name(hit);
        o->lamp = lamp;
        o->flag = stay;
    }
    return *this;
}

GameBuilder& GameBuilder::group(GroupName group, std::initializer_list<ShotName> shots) {
    GameDefinition::Object* o = object(RuleKind::GROUP, group.name, GameDefinition::GAME);
    if (o != nullptr) {
        o->texts = keep(shots);
    }
    return *this;
}

GameBuilder& GameBuilder::setting(const char* name, const char* label, int32_t start, int32_t min,
                                  int32_t max) {
    if (definition.settingCount >= GameDefinition::SETTINGS) {
        full("settings");
        return *this;
    }
    GameDefinition::Setting& s = definition.settings[definition.settingCount++];
    s = GameDefinition::Setting{};
    s.name = name;
    s.label = label;
    s.start = start;
    s.min = min;
    s.max = max;
    s.at = EntryPlace{definition.file, 0, 0};
    return *this;
}

GameBuilder& GameBuilder::setting(const char* name, const char* label,
                                  std::initializer_list<const char*> options, int32_t start) {
    const uint8_t before = definition.settingCount;
    setting(name, label, start, 0, int32_t(options.size()) - 1);
    if (definition.settingCount > before) {
        definition.settings[before].options = keep(options);
    }
    return *this;
}

GameBuilder& GameBuilder::ballsFrom(const char* setting) {
    definition.ballsSetting = setting;
    return *this;
}

GameBuilder& GameBuilder::sharedScores() {
    if (definition.settingCount > 0) {
        definition.settings[definition.settingCount - 1].shared = true;
    }
    return *this;
}

GameBuilder& GameBuilder::goal(const char* reach, uint32_t withinMs, bool pauseOnDrain) {
    definition.goal = GameDefinition::Goal{true, reach, withinMs, pauseOnDrain, place()};
    return *this;
}

GameBuilder& GameBuilder::needs(MachinePart part) {
    definition.needs.add(part);
    return *this;
}

GameBuilder& GameBuilder::highScores(GameDefinition::Scores kind) {
    definition.scores = kind;
    return *this;
}

GameBuilder& GameBuilder::option(const char* name, const char* label, uint8_t start, bool shared) {
    if (definition.optionCount >= GameDefinition::OPTIONS) {
        full("options");
        return *this;
    }
    GameDefinition::Option& o = definition.options[definition.optionCount++];
    o = GameDefinition::Option{};
    o.name = name;
    o.label = label;
    o.start = start;
    o.shared = shared;
    o.at = place();
    return *this;
}

GameBuilder& GameBuilder::choice(const char* name, const char* label, const char* about) {
    GameDefinition::Option* o =
        definition.optionCount > 0 ? &definition.options[definition.optionCount - 1] : nullptr;
    if (o == nullptr || o->choiceCount >= GameDefinition::CHOICES) {
        full("choices");
        return *this;
    }
    GameDefinition::Choice& c = o->choices[o->choiceCount++];
    c = GameDefinition::Choice{};
    c.name = name;
    c.label = label;
    c.about = about;
    c.firstPreset = definition.presetCount;
    c.at = place();
    return *this;
}

GameDefinition::Choice* GameBuilder::lastChoice() {
    if (definition.optionCount == 0) {
        return nullptr;
    }
    GameDefinition::Option& o = definition.options[definition.optionCount - 1];
    return o.choiceCount > 0 ? &o.choices[o.choiceCount - 1] : nullptr;
}

GameBuilder& GameBuilder::choiceSets(const char* variable, int64_t value) {
    GameDefinition::Choice* c = lastChoice();
    if (c == nullptr || definition.presetCount >= GameDefinition::PRESETS) {
        full("presets");
        return *this;
    }
    definition.presets[definition.presetCount++] = GameDefinition::Preset{variable, value, place()};
    c->presetCount = uint8_t(c->presetCount + 1);
    return *this;
}

GameBuilder& GameBuilder::choiceBalls(uint8_t count) {
    GameDefinition::Choice* c = lastChoice();
    if (c != nullptr) {
        c->setsBalls = true;
        c->balls = count;
    }
    return *this;
}

GameBuilder& GameBuilder::choiceGoal(const char* reach, uint32_t withinMs, bool pauseOnDrain) {
    GameDefinition::Choice* c = lastChoice();
    if (c != nullptr) {
        c->goal = GameDefinition::Goal{true, reach, withinMs, pauseOnDrain, place()};
    }
    return *this;
}

GameBuilder& GameBuilder::choiceHighScores(GameDefinition::Scores kind) {
    GameDefinition::Choice* c = lastChoice();
    if (c != nullptr) {
        c->setsScores = true;
        c->scores = kind;
    }
    return *this;
}

GameBuilder& GameBuilder::combo(ComboName combo, std::initializer_list<ShotName> shots,
                                uint32_t windowMs, bool ordered) {
    GameDefinition::Object* o = object(RuleKind::COMBO, combo.name, GameDefinition::GAME);
    if (o != nullptr) {
        o->texts = keep(shots);
        o->ms = windowMs;
        o->flag = ordered;
    }
    return *this;
}

ModeBuilder GameBuilder::mode(ModeName name) {
    if (definition.modeCount >= GameDefinition::MODES) {
        full("modes");
        return ModeBuilder(*this, GameDefinition::MODES);
    }
    const uint8_t index = definition.modeCount++;
    GameDefinition::Mode& m = definition.modes[index];
    m = GameDefinition::Mode{};
    m.name = name.name;
    m.at = place();
    return ModeBuilder(*this, index);
}

ModeBuilder& ModeBuilder::priority(uint8_t value) {
    if (mode < GameDefinition::MODES) {
        game->definition.modes[mode].priority = value;
    }
    return *this;
}

ModeBuilder& ModeBuilder::startOn(std::initializer_list<GameEvent> events) {
    if (mode < GameDefinition::MODES) {
        game->definition.modes[mode].startOn = game->keep(events);
    }
    return *this;
}

ModeBuilder& ModeBuilder::stopOn(std::initializer_list<GameEvent> events) {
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

ModeBuilder& ModeBuilder::timeoutFrom(const char* line) {
    if (mode < GameDefinition::MODES) {
        game->definition.modes[mode].timeoutLine = line;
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

ModeBuilder& ModeBuilder::bonus() {
    if (mode < GameDefinition::MODES) {
        game->definition.modes[mode].bonus = true;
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

ModeBuilder& ModeBuilder::lamp(const char* name, LampColor color, const char* when) {
    GameDefinition& d = game->definition;
    if (d.lampCount >= GameDefinition::MODE_LAMPS) {
        game->full("mode lamps");
        return *this;
    }
    d.lamps[d.lampCount++] = GameDefinition::ModeLamp{mode, name, color, game->place(), when};
    return *this;
}

ModeBuilder& ModeBuilder::lamp(const char* name, LampColor color, LampEffect effect,
                               uint32_t periodMs, std::initializer_list<LampColor> with) {
    GameDefinition& d = game->definition;
    lamp(name, color);
    if (d.lampCount > 0 && d.lamps[d.lampCount - 1].lamp == name) {
        GameDefinition::ModeLamp& l = d.lamps[d.lampCount - 1];
        l.effect = effect;
        l.periodMs = periodMs;
        l.paired = with.size() > 0;
        l.with = l.paired ? *with.begin() : LampColor::OFF;
    }
    return *this;
}

ModeBuilder& ModeBuilder::timer(TimerName timer, uint32_t ms, uint32_t tickMs) {
    GameDefinition::Object* o = game->object(RuleKind::TIMER, timer.name, mode);
    if (o != nullptr) {
        o->ms = ms;
        o->tickMs = tickMs;
    }
    return *this;
}

ModeBuilder& ModeBuilder::timerFrom(TimerName timer, const char* time, uint32_t tickMs) {
    GameDefinition::Object* o = game->object(RuleKind::TIMER, timer.name, mode);
    if (o != nullptr) {
        o->msLine = time;
        o->tickMs = tickMs;
    }
    return *this;
}

ModeBuilder& ModeBuilder::counter(CounterName counter, std::initializer_list<GameEvent> events,
                                  int32_t target, bool repeat) {
    GameDefinition::Object* o = game->object(RuleKind::COUNTER, counter.name, mode);
    if (o != nullptr) {
        o->texts = game->keep(events);
        o->target = target;
        o->repeat = repeat;
    }
    return *this;
}

ModeBuilder& ModeBuilder::counter(CounterName counter, std::initializer_list<GameEvent> events,
                                  const char* target, bool repeat) {
    GameDefinition::Object* o = game->object(RuleKind::COUNTER, counter.name, mode);
    if (o != nullptr) {
        o->texts = game->keep(events);
        o->line = target;
        o->repeat = repeat;
    }
    return *this;
}

ModeBuilder& ModeBuilder::accrual(AccrualName accrual, std::initializer_list<GameEvent> events,
                                  bool repeat) {
    GameDefinition::Object* o = game->object(RuleKind::ACCRUAL, accrual.name, mode);
    if (o != nullptr) {
        o->texts = game->keep(events);
        o->repeat = repeat;
    }
    return *this;
}

ModeBuilder& ModeBuilder::sequence(SequenceName sequence, std::initializer_list<GameEvent> events,
                                   uint32_t windowMs, bool ordered, bool repeat,
                                   std::initializer_list<GameEvent> breaks) {
    GameDefinition::Object* o = game->object(RuleKind::SEQUENCE, sequence.name, mode);
    if (o != nullptr) {
        o->texts = game->keep(events);
        o->breaks = game->keep(breaks);
        o->ms = windowMs;
        o->flag = ordered;
        o->repeat = repeat;
    }
    return *this;
}

ModeBuilder& ModeBuilder::choice(ChoiceName choice, std::initializer_list<const char*> options,
                                 uint8_t defaultOption, uint32_t timeMs,
                                 std::initializer_list<const char*> when) {
    GameDefinition::Object* o = game->object(RuleKind::CHOICE, choice.name, mode);
    if (o != nullptr) {
        o->texts = game->keep(options);
        o->conditions = game->keep(when);
        o->ms = timeMs;
        o->event = defaultOption < options.size() ? options.begin()[defaultOption] : nullptr;
    }
    return *this;
}

ModeBuilder& ModeBuilder::awards(AwardsName awards, uint8_t count, AwardList::Order order,
                                 std::initializer_list<uint8_t> weights,
                                 std::initializer_list<const char*> when) {
    GameDefinition::Object* o = game->object(RuleKind::AWARDS, awards.name, mode);
    if (o == nullptr) {
        return *this;
    }
    GameDefinition& d = game->definition;
    o->conditions = game->keep(when);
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

ModeBuilder& ModeBuilder::hurry(HurryName hurry, int64_t from, int64_t to, uint32_t overMs) {
    GameDefinition::Object* o = game->object(RuleKind::HURRY, hurry.variable, mode);
    if (o != nullptr) {
        o->from = from;
        o->to = to;
        o->ms = overMs;
    }
    return *this;
}

ModeBuilder& ModeBuilder::hurry(HurryName hurry, const char* from, int64_t to, uint32_t overMs) {
    GameDefinition::Object* o = game->object(RuleKind::HURRY, hurry.variable, mode);
    if (o != nullptr) {
        o->line = from;
        o->to = to;
        o->ms = overMs;
    }
    return *this;
}

ModeBuilder& ModeBuilder::hurry(HurryName hurry, const char* from, const char* to,
                                const char* over) {
    GameDefinition::Object* o = game->object(RuleKind::HURRY, hurry.variable, mode);
    if (o != nullptr) {
        o->line = from;
        o->toLine = to;
        o->msLine = over;
    }
    return *this;
}

ModeBuilder& ModeBuilder::on(GameEvent event, std::initializer_list<const char*> actions,
                             bool take) {
    GameDefinition& d = game->definition;
    if (d.handlerCount >= GameDefinition::HANDLERS) {
        game->full("handlers");
        return *this;
    }
    GameDefinition::Handler& h = d.handlers[d.handlerCount++];
    h = GameDefinition::Handler{};
    h.mode = mode;
    h.event = game->name(event);
    h.take = take;
    h.actions = game->keep(actions);
    h.at = game->place();
    return *this;
}

ModeBuilder& ModeBuilder::after(uint32_t ms, std::initializer_list<const char*> actions) {
    GameDefinition& d = game->definition;
    // The delayed lines follow the event of this mode's handler before.
    const char* event = nullptr;
    for (uint16_t i = d.handlerCount; i-- > 0;) {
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
