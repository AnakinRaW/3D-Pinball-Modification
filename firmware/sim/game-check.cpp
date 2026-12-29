// Reads a game's files for the Arcade as the firmware reads a game of the card. The firmware's
// loader fills the definition from the files, and the interpreter checks it against the lamps of
// the machine config setUp() read and against the firmware's slides. A game that passes the check
// goes through the rule analysis, whose findings are warnings. The Arcade shows every mistake and
// every warning with its file, its line and its column, and draws the game's rules from the
// definition. Node runs the same check as a command.
#include <emscripten/bind.h>
#include <emscripten/val.h>
#include <cstdlib>
#include <map>
#include <new>
#include <string>
#include <vector>
#include "components/config-settings-targets.h"
#include "components/file-system.h"
#include "components/rotating-sea-lion.h"
#include "components/screen.h"
#include "components/sounds.h"
#include "components/video-player.h"
#include "drivers/storage-service.h"
#include "game/game-lights.h"
#include "game/game.h"
#include "game/machine.h"
#include "analysis/random-play.h"
#include "analysis/rule-analysis.h"
#include "game/rules/interpreter/game-interpreter.h"
#include "game/rules/loader/game-keys.h"
#include "game/rules/loader/game-loader.h"
#include "host/file-system-access.h"
#include "host/replay-recorder.h"
#include "host/views/view-files.h"
#include "simulator.h"

using emscripten::val;

namespace {

constexpr int DECIMAL = 10;   // the base of a start value's digits

/// The names of the kinds of rule objects, in the order of RuleKind, as game.yml names them.
constexpr const char* KINDS[] = {"timer", "counter", "accrual", "sequence", "shot",
                                 "group", "awards",  "hurry",   "combo",    "choice"};
static_assert(sizeof KINDS / sizeof KINDS[0] == RULE_KINDS, "a name for each kind");

/// A memory card that holds the files of one game as text and serves reads only.
struct TextCard : CardFiles {
    std::map<std::string, std::string> files;
    std::string slotPath[SLOTS];

    bool mount() override { return true; }
    bool remount() override { return true; }
    uint32_t failedTransfers() const override { return 0; }
    uint32_t errorCode() const override { return 0; }
    bool open(uint8_t slot, const char* path, bool writes) override {
        if (writes || files.count(path) == 0) {
            return false;
        }
        slotPath[slot] = path;
        return true;
    }
    void close(uint8_t slot) override { slotPath[slot].clear(); }
    uint32_t size(uint8_t slot) override { return uint32_t(files[slotPath[slot]].size()); }
    bool read(uint8_t slot, uint32_t at, uint8_t* to, size_t n, size_t& got) override {
        const std::string& f = files[slotPath[slot]];
        got = at >= f.size() ? 0 : (n < f.size() - at ? n : f.size() - at);
        f.copy(reinterpret_cast<char*>(to), got, at);
        return true;
    }
    bool write(uint8_t, uint32_t, const uint8_t*, size_t) override { return false; }
    bool cut(uint8_t, uint32_t) override { return false; }
    bool commit(uint8_t) override { return false; }

    /// Lists a directory as the storage driver does: a line "F <size> <name>" for each file and
    /// "D 0 <name>" for each directory, from the entry @p first on.
    bool list(const char* path, uint32_t first, uint8_t* to, size_t n, size_t& got) override {
        std::string dir = path;
        if (dir.empty() || dir.back() != '/') {
            dir += '/';
        }
        std::string lines[GameDefinition::MODES * 4];
        std::map<std::string, bool> dirs;
        uint32_t count = 0;
        for (const auto& [name, content] : files) {
            if (name.rfind(dir, 0) != 0 || count >= sizeof lines / sizeof lines[0]) {
                continue;
            }
            const std::string rest = name.substr(dir.size());
            const size_t slash = rest.find('/');
            if (slash == std::string::npos) {
                lines[count++] = "F " + std::to_string(content.size()) + " " + rest + "\n";
            } else if (!dirs[rest.substr(0, slash)]) {
                dirs[rest.substr(0, slash)] = true;
                lines[count++] = "D 0 " + rest.substr(0, slash) + "\n";
            }
        }
        got = 0;
        if (count == 0) {
            return false;
        }
        for (uint32_t i = first; i < count && got + lines[i].size() <= n; ++i) {
            lines[i].copy(reinterpret_cast<char*>(to) + got, lines[i].size());
            got += lines[i].size();
        }
        return true;
    }
};

/// The storage service on the card in memory, which serves a request that waits on the spot.
struct TextService : StorageService {
    explicit TextService(CardFiles& card) : StorageService(card) {}

    void pause() override { serveNext(); }
};

/// Gets a problem as an object for JavaScript.
///
/// @param severity  "mistake" or "warning".
/// @param seed      The seed of the run that showed it, null for none.
val problemOf(const FileProblem& p, const char* severity, val seed) {
    val problem = val::object();
    problem.set("file", std::string(p.file));
    problem.set("line", p.line);
    problem.set("column", p.column);
    problem.set("text", std::string(p.text));
    problem.set("severity", std::string(severity));
    problem.set("entry", p.entry == nullptr ? val::null() : val(std::string(p.entry)));
    val also = val::null();
    if (p.alsoFile != nullptr) {
        also = val::object();
        also.set("file", std::string(p.alsoFile));
        also.set("line", p.alsoLine);
        also.set("column", p.alsoColumn);
    }
    problem.set("also", also);
    problem.set("seed", seed);
    return problem;
}

/// Collects every mistake and every warning as an object for JavaScript.
struct ProblemList final : FileReport {
    void found(const FileProblem& p) override {
        list.call<void>("push", problemOf(p, severity, val::null()));
    }

    val list = val::array();
    const char* severity = "mistake";   // what the problems found from now on are
};

TextCard card;
TextService service(card);
FileSystem files(service);
Display display;
Screen screen(display);
AudioDriver audio;
Sounds sounds(audio, files);
VideoPlayer player(screen, files, sounds);
RotatingSeaLion seaLion;
YamlTree::Entry entries[GameLoader::TREE_ENTRIES];
char treeText[GameLoader::TREE_TEXT_BYTES];
char fileRoom[GameLoader::FILE_BYTES];
char textRoom[GameLoader::TEXT_BYTES];
// The interpreter of the game read last, built anew in its room for each game.
alignas(GameInterpreter) uint8_t room[sizeof(GameInterpreter)];
GameInterpreter* engine = nullptr;
std::string engineId;
RuleAnalysis analysis;

/// Fills the interpreter's definition from the game's files on the card.
class LoadedFiles : public GameSource {
public:
    LoadedFiles(GameLoader& loader, const char* id, FileReport& report)
        : loader(loader), id(id), report(report) {}
    void fill(GameDefinition& definition) override { read = loader.load(id, definition, report); }
    bool read = false;

private:
    GameLoader& loader;
    const char* id;
    FileReport& report;
};

/// Gets a text or null.
val text(const char* t) {
    return t == nullptr ? val::null() : val(std::string(t));
}

/// Gets a list of the definition's texts.
val texts(const GameDefinition& d, const GameDefinition::Texts& list) {
    val out = val::array();
    for (uint16_t i = 0; i < list.count; ++i) {
        out.call<void>("push", text(d.texts[list.first + i]));
    }
    return out;
}

/// Gets where an entry stands.
val place(const EntryPlace& at) {
    val out = val::object();
    out.set("file", std::string(at.file));
    out.set("line", at.line);
    out.set("column", at.column);
    return out;
}

/// Gets a phase, the intro or Post-game.
val phase(const GameDefinition& d, const GameDefinition::Phase& p) {
    val out = val::object();
    out.set("actions", texts(d, p.actions));
    out.set("doneWhen", text(p.doneWhen));
    return out;
}

/// Gets an object of the rules with the fields its kind takes.
val object(const GameDefinition& d, const GameDefinition::Object& o) {
    val out = val::object();
    out.set("kind", std::string(KINDS[uint8_t(o.kind)]));
    out.set("name", text(o.name));
    out.set("ms", o.ms);
    out.set("tickMs", o.tickMs);
    out.set("from", double(o.from));
    out.set("to", double(o.to));
    out.set("target", o.target);
    out.set("line", text(o.line));
    out.set("msLine", text(o.msLine));
    out.set("toLine", text(o.toLine));
    out.set("repeat", o.repeat);
    out.set("flag", o.flag);
    out.set("machine", o.machine);
    out.set("event", text(o.event));
    out.set("lamp", text(o.lamp));
    out.set("order", std::string(GameKeys::ORDER_NAMES[uint8_t(o.order)]));
    val weights = val::array();
    for (uint8_t i = 0; i < o.weightCount; ++i) {
        weights.call<void>("push", d.weights[o.firstWeight + i]);
    }
    out.set("weights", weights);
    out.set("texts", texts(d, o.texts));
    out.set("conditions", texts(d, o.conditions));
    out.set("breaks", texts(d, o.breaks));
    out.set("at", place(o.at));
    return out;
}

/// Gets a goal, null where none is named.
val goalOf(const GameDefinition::Goal& g) {
    if (!g.named) {
        return val::null();
    }
    val out = val::object();
    out.set("reach", text(g.reach));
    out.set("withinMs", g.withinMs);
    out.set("pauseOnDrain", g.pauseOnDrain);
    out.set("at", place(g.at));
    return out;
}

/// Gets the name of a kind of list of high scores, as game.yml writes it.
val scoresOf(ScoreKind kind) {
    return val(std::string(GameKeys::SCORES_NAMES[uint8_t(kind)]));
}

/// Gets the options with their choices: what each shows and what each sets.
val optionsOf(const GameDefinition& d) {
    val options = val::array();
    for (uint8_t o = 0; o < d.optionCount; ++o) {
        const GameDefinition::Option& option = d.options[o];
        val e = val::object();
        e.set("name", text(option.name));
        e.set("label", text(option.label));
        e.set("start", option.start);
        e.set("shared", option.shared);
        e.set("at", place(option.at));
        val choices = val::array();
        for (uint8_t c = 0; c < option.choiceCount; ++c) {
            const GameDefinition::Choice& choice = option.choices[c];
            val ch = val::object();
            ch.set("name", text(choice.name));
            ch.set("label", text(choice.label));
            ch.set("about", text(choice.about));
            ch.set("balls", choice.setsBalls ? val(choice.balls) : val::null());
            ch.set("goal", goalOf(choice.goal));
            ch.set("scores", choice.setsScores ? scoresOf(choice.scores) : val::null());
            val set = val::array();
            for (uint8_t k = 0; k < choice.presetCount; ++k) {
                const GameDefinition::Preset& p = d.presets[choice.firstPreset + k];
                val v = val::object();
                v.set("variable", text(p.variable));
                v.set("value", double(p.value));
                set.call<void>("push", v);
            }
            ch.set("set", set);
            ch.set("at", place(choice.at));
            choices.call<void>("push", ch);
        }
        e.set("choices", choices);
        options.call<void>("push", e);
    }
    return options;
}

/// Gets a definition as the Arcade draws it: the game's numbers, its goal, its options, its
/// variables, its settings, its phases, its objects that no mode holds, and its modes with their
/// lamps, objects and handlers.
val rulesOf(const GameDefinition& d) {
    val out = val::object();
    out.set("players", d.players);
    out.set("balls", d.balls);
    out.set("ballsSetting", text(d.ballsSetting));
    out.set("goal", goalOf(d.goal));
    out.set("scores", scoresOf(d.scores));
    out.set("options", optionsOf(d));
    val variables = val::array();
    for (uint8_t i = 0; i < d.variableCount; ++i) {
        const GameDefinition::Variable& v = d.variables[i];
        val e = val::object();
        e.set("name", text(v.name));
        e.set("start", double(v.start));
        val starts = val::array();
        for (uint16_t k = 0; k < v.starts.count; ++k) {
            starts.call<void>("push",
                              double(strtoll(d.texts[v.starts.first + k], nullptr, DECIMAL)));
        }
        e.set("starts", starts);
        e.set("scope", std::string(GameKeys::SCOPE_NAMES[uint8_t(v.scope)]));
        e.set("size", v.size);
        e.set("times", text(v.times));
        e.set("per", double(v.per));
        e.set("champion", text(v.champion));
        e.set("title", text(v.title));
        variables.call<void>("push", e);
    }
    out.set("variables", variables);
    val settings = val::array();
    for (uint8_t i = 0; i < d.settingCount; ++i) {
        const GameDefinition::Setting& s = d.settings[i];
        val e = val::object();
        e.set("name", text(s.name));
        e.set("label", text(s.label));
        e.set("start", s.start);
        e.set("min", s.min);
        e.set("max", s.max);
        e.set("options", texts(d, s.options));
        e.set("shared", s.shared);
        settings.call<void>("push", e);
    }
    out.set("settings", settings);
    val card = val::array();
    for (uint8_t i = 0; i < d.cardCount; ++i) {
        const GameDefinition::CardLine& c = d.card[i];
        val e = val::object();
        e.set("title", text(c.title));
        e.set("text", text(c.text));
        e.set("shots", texts(d, c.shots));
        e.set("explore", text(c.explore));
        e.set("when", text(c.when));
        e.set("at", place(c.at));
        card.call<void>("push", e);
    }
    out.set("card", card);
    out.set("intro", phase(d, d.intro));
    out.set("postGame", phase(d, d.postGame));
    val shared = val::array();
    for (uint8_t i = 0; i < d.objectCount; ++i) {
        if (d.objects[i].mode == GameDefinition::GAME) {
            shared.call<void>("push", object(d, d.objects[i]));
        }
    }
    out.set("objects", shared);
    val modes = val::array();
    for (uint8_t m = 0; m < d.modeCount; ++m) {
        const GameDefinition::Mode& mode = d.modes[m];
        val e = val::object();
        e.set("name", text(mode.name));
        e.set("priority", mode.priority);
        e.set("runsPlay", mode.runsPlay);
        e.set("once", mode.once);
        e.set("bonus", mode.bonus);
        e.set("group", text(mode.group));
        e.set("timeoutMs", mode.timeoutMs);
        e.set("timeoutLine", text(mode.timeoutLine));
        e.set("doneWhen", text(mode.doneWhen));
        e.set("slide", text(mode.slide));
        e.set("lights", text(mode.lights));
        e.set("startOn", texts(d, mode.startOn));
        e.set("stopOn", texts(d, mode.stopOn));
        e.set("at", place(mode.at));
        val lamps = val::array();
        for (uint8_t i = 0; i < d.lampCount; ++i) {
            if (d.lamps[i].mode == m) {
                val l = val::object();
                l.set("lamp", text(d.lamps[i].lamp));
                l.set("color", std::string(MODE_LAMP_COLOR_NAMES[uint8_t(d.lamps[i].color)]));
                l.set("when", text(d.lamps[i].when));
                const GameDefinition::ModeLamp& lamp = d.lamps[i];
                l.set("effect", std::string(LAMP_EFFECT_NAMES[uint8_t(lamp.effect)]));
                l.set("with", lamp.paired
                                  ? val(std::string(MODE_LAMP_COLOR_NAMES[uint8_t(lamp.with)]))
                                  : val::null());
                l.set("periodMs", lamp.periodMs);
                lamps.call<void>("push", l);
            }
        }
        e.set("lamps", lamps);
        val objects = val::array();
        for (uint8_t i = 0; i < d.objectCount; ++i) {
            if (d.objects[i].mode == m) {
                objects.call<void>("push", object(d, d.objects[i]));
            }
        }
        e.set("objects", objects);
        val handlers = val::array();
        for (uint16_t i = 0; i < d.handlerCount; ++i) {
            const GameDefinition::Handler& h = d.handlers[i];
            if (h.mode != m) {
                continue;
            }
            val l = val::object();
            l.set("event", text(h.event));
            l.set("take", h.take);
            l.set("afterMs", h.afterMs);
            l.set("actions", texts(d, h.actions));
            l.set("at", place(h.at));
            handlers.call<void>("push", l);
        }
        e.set("handlers", handlers);
        modes.call<void>("push", e);
    }
    out.set("modes", modes);
    return out;
}

/// Gets the machine the games are checked against and played on, with the lamps of the machine
/// config setUp() read.
Machine& gameMachine() {
    static GameLights lights(simulatorLamps());
    static Machine machine{screen, sounds,  simulatorLamps(), player,
                           files,  seaLion, viewFiles(),      &lights};
    return machine;
}

/// Gets the highest number of the bells and of the targets that the hit targets of the machine
/// config setUp() read name.
HitNumbers machineHitNumbers() {
    const HitTargets::Settings s =
        hitTargetSettings(simulatorConfig(), switchPins(simulatorConfig()));
    HitNumbers n{0, 0};
    for (uint8_t i = 0; i < s.count; ++i) {
        const HitTargets::Target& t = s.targets[i];
        uint8_t& high = t.type == EventType::BELL_HIT ? n.bells : n.targets;
        high = t.number > high ? t.number : high;
    }
    return n;
}

/// Reads a game from its files as the firmware reads /games/<id> on the card, and checks it.
///
/// @param id         The game's folder, such as "star-hunt".
/// @param gameFiles  The game's files as text by their paths inside its folder, such as
///                   "modes/base.yml". A file that holds no text, such as a picture, is "".
/// @return           {title, problems, rules}: the title game.yml gives, every mistake of the files
///                   and the check and every warning of the rule analysis, each with its file,
///                   line, column, text, severity "mistake" or "warning", the entry a warning
///                   concerns, a second place or null, and seed null, and the
///                   rules the files hold, null where a file could not be read.
/// @note             The lamps are those of the machine config setUp() read.
val checkGame(std::string id, val gameFiles) {
    Machine& machine = gameMachine();
    static GameLoader loader(files, {entries, treeText, fileRoom, textRoom}, nullptr, &viewFiles(),
                             machine.lights, &simulatorShots());
    static const bool mounted = service.mount();
    (void)mounted;
    card.files.clear();
    const val paths = val::global("Object").call<val>("keys", gameFiles);
    const uint32_t count = paths["length"].as<uint32_t>();
    std::vector<std::string> names(count);
    std::vector<std::string> contents(count);
    for (uint32_t i = 0; i < count; ++i) {
        names[i] = paths[i].as<std::string>();
        contents[i] = gameFiles[names[i]].as<std::string>();
        card.files["/games/" + id + "/" + names[i]] = contents[i];
    }
    if (engine != nullptr) {
        engine->stop();
        engine->~GameInterpreter();
        engine = nullptr;
    }
    engineId = id;
    ProblemList problems;
    LoadedFiles source(loader, engineId.c_str(), problems);
    engine = new (room) GameInterpreter(engineId.c_str(), engineId.c_str(), source);
    if (source.read && engine->check(machine, problems)) {
        std::vector<GameFile> gameFileList(count);
        for (uint32_t i = 0; i < count; ++i) {
            gameFileList[i] = GameFile{names[i].c_str(), contents[i].c_str()};
        }
        problems.severity = "warning";
        analysis.hitNumbers(machineHitNumbers());
        analysis.analyse(*engine, gameFileList.data(), gameFileList.size(), problems);
    }
    val out = val::object();
    out.set("title", std::string(loader.title()));
    out.set("problems", problems.list);
    out.set("rules", source.read ? rulesOf(*engine->rules()) : val::null());
    return out;
}

constexpr uint32_t PLAY_US_PER_MS = 1000;

/// Moves the clock of the computer tests' fakes, which the game reads, and serves the card.
struct FakeClock final : PlayClock {
    void pass(uint32_t nowUs) override {
        GPT2_CNT = nowUs;
        fakeMillis = nowUs / PLAY_US_PER_MS;
        // The card serves at once, so a run reads the same as every other run of its seed.
        while (service.serveNext()) {
        }
    }
};

/// Collects every finding of the runs as an object for JavaScript, a warning with its seed.
struct PlayList final : PlayReport {
    void found(const FileProblem& p, bool seeded, uint32_t seed) override {
        list.call<void>("push", problemOf(p, "warning", seeded ? val(seed) : val::null()));
    }

    val list = val::array();
};

/// Picks the choices and the setting values a setup names, every other at its default.
///
/// @param choose  {name: value}: an option's name with a choice's name, or a setting's name with
///                one of its options or a number in its range. null or undefined for the defaults.
/// @return        "" where every name and value fits the game, otherwise what does not.
std::string chooseSetup(GameInterpreter& game, const val& choose) {
    if (choose.isNull() || choose.isUndefined()) {
        return "";
    }
    const GameDefinition& d = *game.rules();
    const val keys = val::global("Object").call<val>("keys", choose);
    const uint32_t count = keys["length"].as<uint32_t>();
    for (uint32_t i = 0; i < count; ++i) {
        const std::string key = keys[i].as<std::string>();
        const std::string value = choose[key].call<std::string>("toString");
        bool known = false;
        for (uint8_t o = 0; o < d.optionCount && !known; ++o) {
            const GameDefinition::Option& option = d.options[o];
            if (key != option.name) {
                continue;
            }
            known = true;
            uint8_t c = 0;
            while (c < option.choiceCount && value != option.choices[c].name) {
                ++c;
            }
            if (c == option.choiceCount || !game.changePick(o, c)) {
                return "option \"" + key + "\" has no choice \"" + value + "\"";
            }
        }
        for (uint8_t s = 0; s < d.settingCount && !known; ++s) {
            const GameDefinition::Setting& setting = d.settings[s];
            if (key != setting.name) {
                continue;
            }
            known = true;
            int32_t number = 0;
            bool fits = false;
            if (setting.options.count > 0) {
                for (uint16_t k = 0; k < setting.options.count && !fits; ++k) {
                    fits = value == d.texts[setting.options.first + k];
                    number = int32_t(k);
                }
            } else {
                char* end = nullptr;
                number = int32_t(strtol(value.c_str(), &end, DECIMAL));
                fits = !value.empty() && *end == '\0';
            }
            if (!fits || !game.changeSetting(s, number)) {
                return "setting \"" + key + "\" takes no value \"" + value + "\"";
            }
        }
        if (!known) {
            return "the game has no option and no setting \"" + key + "\"";
        }
    }
    return "";
}

/// Reads and checks a game as checkGame() does, picks a setup, then plays it @p runs times with
/// random events.
///
/// @param runs    Up to RandomPlay::RUNS_MAX.
/// @param seed    The first run's seed. The runs after it take the seeds that follow.
/// @param choose  The setup, as chooseSetup() takes it, null for the defaults.
/// @return        {problems, runs, handlers, modes, awards, spread, setup, goal}: the warnings of
///                the runs, each with the seed that repeats it or null for one of every run, the
///                runs played, the runs each handler, mode and award ran in, the score each mode
///                paid in the runs it ran in, the setup played as a replay's header names it, and
///                {games, reached, medianMs} of the goal, null where the setup names none.
///                medianMs is null where no game reached the goal. problems holds the check's
///                mistakes alone where it found one, or the setup's mistake, and runs is 0.
val playSetup(std::string id, val gameFiles, uint32_t runs, uint32_t seed, val choose) {
    const val checked = checkGame(id, gameFiles);
    val out = val::object();
    const val problems = checked["problems"];
    const uint32_t count = problems["length"].as<uint32_t>();
    for (uint32_t i = 0; i < count; ++i) {
        if (problems[i]["severity"].as<std::string>() == "mistake") {
            out.set("problems", problems);
            out.set("runs", 0);
            return out;
        }
    }
    const std::string wrong = chooseSetup(*engine, choose);
    if (!wrong.empty()) {
        val list = val::array();
        list.call<void>("push", problemOf(FileProblem{"game.yml", 0, 0, wrong.c_str()}, "mistake",
                                          val::null()));
        out.set("problems", list);
        out.set("runs", 0);
        return out;
    }
    static FakeClock clock;
    static RandomPlay* play = nullptr;
    alignas(RandomPlay) static uint8_t playRoom[sizeof(RandomPlay)];
    if (play != nullptr) {
        play->~RandomPlay();
    }
    play = new (playRoom) RandomPlay(*engine, gameMachine(), clock);
    play->hitNumbers(machineHitNumbers());
    const uint32_t clockUs = GPT2_CNT;
    const uint32_t clockMs = fakeMillis;
    FileSystemAccess::use(files, engine->id());
    PlayList findings;
    const uint16_t played = play->play(
        uint16_t(runs > RandomPlay::RUNS_MAX ? RandomPlay::RUNS_MAX : runs), seed, findings);
    GPT2_CNT = clockUs;
    fakeMillis = clockMs;
    const GameDefinition& d = *engine->rules();
    val handlers = val::array();
    for (uint16_t i = 0; i < d.handlerCount; ++i) {
        val e = val::object();
        e.set("event", text(d.handlers[i].event));
        e.set("at", place(d.handlers[i].at));
        e.set("runs", play->handlerRuns(i));
        handlers.call<void>("push", e);
    }
    val modes = val::array();
    val spread = val::array();
    for (uint8_t m = 0; m < d.modeCount; ++m) {
        val e = val::object();
        e.set("name", text(d.modes[m].name));
        e.set("runs", play->modeRuns(m));
        modes.call<void>("push", e);
        const RandomPlay::Spread& s = play->spread(m);
        val r = val::object();
        r.set("mode", text(d.modes[m].name));
        r.set("runs", s.runs);
        r.set("mean", s.runs == 0 ? 0.0 : double(s.total) / s.runs);
        r.set("low", double(s.low));
        r.set("high", double(s.high));
        spread.call<void>("push", r);
    }
    val awards = val::array();
    for (uint8_t o = 0; o < d.objectCount; ++o) {
        if (d.objects[o].kind != RuleKind::AWARDS) {
            continue;
        }
        for (int32_t k = 0; k < d.objects[o].target && k < AwardList::AWARDS_MAX; ++k) {
            val e = val::object();
            e.set("list", text(d.objects[o].name));
            e.set("award", k);
            e.set("runs", play->awardRuns(o, uint8_t(k)));
            awards.call<void>("push", e);
        }
    }
    out.set("problems", findings.list);
    out.set("runs", played);
    out.set("handlers", handlers);
    out.set("modes", modes);
    out.set("awards", awards);
    out.set("spread", spread);
    char setup[ReplayRecorder::SETUP_BYTES];
    size_t setupBytes = 0;
    out.set("setup", ReplayRecorder::setup(*engine, setup, sizeof setup, setupBytes)
                         ? val::global("JSON").call<val>("parse", std::string(setup, setupBytes))
                         : val::null());
    if (!play->hasGoal()) {
        out.set("goal", val::null());
    } else {
        val goal = val::object();
        goal.set("games", play->goalGames());
        goal.set("reached", play->goalReached());
        const uint32_t median = play->goalMedianMs();
        goal.set("medianMs", median == Game::NO_TIME ? val::null() : val(median));
        out.set("goal", goal);
    }
    return out;
}

/// Plays a game with its default setup, as playSetup() does.
val playGame(std::string id, val gameFiles, uint32_t runs, uint32_t seed) {
    return playSetup(std::move(id), std::move(gameFiles), runs, seed, val::null());
}

/// Gets the rules of a game the firmware carries, null for an id it lacks.
val firmwareRules(std::string id) {
    for (size_t i = 0; i < GAME_COUNT; ++i) {
        if (id == GAMES[i]->id() && GAMES[i]->rules() != nullptr) {
            return rulesOf(*GAMES[i]->rules());
        }
    }
    return val::null();
}

}   // namespace

EMSCRIPTEN_BINDINGS(game_check) {
    emscripten::function("checkGame", &checkGame);
    emscripten::function("firmwareRules", &firmwareRules);
    emscripten::function("playGame", &playGame);
    emscripten::function("playSetup", &playSetup);
}
