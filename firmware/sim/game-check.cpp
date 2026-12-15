// Reads a game's files for the Arcade as the firmware reads a game of the card. The firmware's
// loader fills the definition from the files, and the interpreter checks it against the lamps of
// the machine config setUp() read and against the firmware's slides. The Arcade shows every mistake
// with its file, its line and its column, and draws the game's rules from the definition. Node runs
// the same check as a command.
#include <emscripten/bind.h>
#include <emscripten/val.h>
#include <cstdlib>
#include <map>
#include <new>
#include <string>
#include "components/file-system.h"
#include "components/rotating-sea-lion.h"
#include "components/screen.h"
#include "components/sounds.h"
#include "components/video-player.h"
#include "drivers/storage-service.h"
#include "game/game-lights.h"
#include "game/game.h"
#include "game/machine.h"
#include "game/rules/interpreter/game-interpreter.h"
#include "game/rules/loader/game-keys.h"
#include "game/rules/loader/game-loader.h"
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

/// Collects every mistake as an object for JavaScript.
struct ProblemList final : FileReport {
    void found(const FileProblem& p) override {
        val problem = val::object();
        problem.set("file", std::string(p.file));
        problem.set("line", p.line);
        problem.set("column", p.column);
        problem.set("text", std::string(p.text));
        list.call<void>("push", problem);
    }

    val list = val::array();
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

/// Gets a definition as the Arcade draws it: the game's numbers, its variables, its settings, its
/// phases, its objects that no mode holds, and its modes with their lamps, objects and handlers.
val rulesOf(const GameDefinition& d) {
    val out = val::object();
    out.set("players", d.players);
    out.set("balls", d.balls);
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
            handlers.call<void>("push", l);
        }
        e.set("handlers", handlers);
        modes.call<void>("push", e);
    }
    out.set("modes", modes);
    return out;
}

/// Reads a game from its files as the firmware reads /games/<id> on the card, and checks it.
///
/// @param id         The game's folder, such as "star-hunt".
/// @param gameFiles  The game's files as text by their paths inside its folder, such as
///                   "modes/base.yml".
/// @return           {title, problems, rules}: the title game.yml gives, every mistake of the files
///                   and the check with its file, line, column and text, and the rules the files
///                   hold, null where a file could not be read.
/// @note             The lamps are those of the machine config setUp() read.
val checkGame(std::string id, val gameFiles) {
    static GameLights lights(simulatorLamps());
    static Machine machine{screen, sounds,  simulatorLamps(), player,
                           files,  seaLion, viewFiles(),      &lights};
    static GameLoader loader(files, {entries, treeText, fileRoom, textRoom}, nullptr, &viewFiles(),
                             &lights);
    static const bool mounted = service.mount();
    (void)mounted;
    card.files.clear();
    const val paths = val::global("Object").call<val>("keys", gameFiles);
    const uint32_t count = paths["length"].as<uint32_t>();
    for (uint32_t i = 0; i < count; ++i) {
        const std::string path = paths[i].as<std::string>();
        card.files["/games/" + id + "/" + path] = gameFiles[path].as<std::string>();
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
    if (source.read) {
        engine->check(machine, problems);
    }
    val out = val::object();
    out.set("title", std::string(loader.title()));
    out.set("problems", problems.list);
    out.set("rules", source.read ? rulesOf(*engine->rules()) : val::null());
    return out;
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
}
