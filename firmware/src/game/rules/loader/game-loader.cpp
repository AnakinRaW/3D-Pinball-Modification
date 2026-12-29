#include "game-loader.h"
#include "game/game-lights.h"
#include "logging/debug-log.h"
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

constexpr char GAMES_DIRECTORY[] = "/games";   // file-system.md: a game's directory
constexpr char MODES_DIRECTORY[] = "modes";    // game-files.md: a mode's file
constexpr char YAML_SUFFIX[] = ".yml";
constexpr char LIGHTS_DIRECTORY[] = "lights";   // game-files.md: a game's light shows
constexpr char LIGHTS_SUFFIX[] = ".lights";
constexpr char MACHINE_FILE[] = "/config.yml";   // config.md: the machine config on the card
constexpr char MS_UNIT[] = "ms";                 // game-files.md: a time in milliseconds
constexpr char S_UNIT[] = "s";                   // game-files.md: a time in seconds
constexpr char MIN_UNIT[] = "min";               // game-files.md: a time in minutes
constexpr uint32_t MS_PER_S = 1000;              // the milliseconds of a second
constexpr uint32_t MS_PER_MIN = 60000;           // the milliseconds of a minute
constexpr int64_t BIGGEST = INT64_MAX;
constexpr uint8_t DECIMAL = 10;
/// A listing's line: "F <size> <name>" for a file, "D 0 <name>" for a directory.
constexpr size_t LISTING_NAME_AT = 2;   // after the kind and its space

namespace {

/// Gets whether @p text is one of @p names, and which.
template <size_t N> bool lookUp(const char* text, const char* const (&names)[N], uint8_t& out) {
    for (size_t i = 0; i < N; ++i) {
        if (strcmp(text, names[i]) == 0) {
            out = uint8_t(i);
            return true;
        }
    }
    return false;
}

/// Reads a whole number in decimal with an optional minus sign, and nothing after it.
bool readWhole(const char* text, size_t length, int64_t& out) {
    const bool negative = length > 0 && text[0] == '-';
    size_t i = negative ? 1 : 0;
    if (i >= length) {
        return false;
    }
    uint64_t v = 0;
    for (; i < length; ++i) {
        const char c = text[i];
        if (c < '0' || c > '9') {
            return false;
        }
        const uint64_t digit = uint64_t(c - '0');
        if (v > (uint64_t(BIGGEST) - digit) / DECIMAL) {
            return false;
        }
        v = v * DECIMAL + digit;
    }
    out = negative ? -int64_t(v) : int64_t(v);
    return true;
}

/// Gets whether @p text ends in @p suffix.
bool endsWith(const char* text, const char* suffix) {
    const size_t n = strlen(text);
    const size_t s = strlen(suffix);
    return n >= s && strcmp(text + n - s, suffix) == 0;
}

/// Reads a time such as 1500ms, 20s, 2min or 1500, which counts milliseconds, up to the longest
/// time a key takes.
bool readTime(const char* text, uint32_t& ms) {
    const size_t length = strlen(text);
    int64_t number = 0;
    bool read = false;
    if (endsWith(text, MIN_UNIT)) {
        read = readWhole(text, length - strlen(MIN_UNIT), number) &&
               number <= int64_t(GameKeys::LONGEST_MS / MS_PER_MIN);
        number = number * MS_PER_MIN;
    } else if (endsWith(text, MS_UNIT)) {
        read = readWhole(text, length - strlen(MS_UNIT), number);
    } else if (endsWith(text, S_UNIT)) {
        read = readWhole(text, length - strlen(S_UNIT), number) &&
               number <= int64_t(GameKeys::LONGEST_MS / MS_PER_S);
        number = number * MS_PER_S;
    } else {
        read = readWhole(text, length, number);
    }
    if (!read || number < 0 || number > int64_t(GameKeys::LONGEST_MS)) {
        return false;
    }
    ms = uint32_t(number);
    return true;
}

}   // namespace

GameLoader::GameLoader(const FileSystem& files, const Rooms& rooms, CardWait* wait,
                       SlideFiles* slides, GameLights* lights, const MachineShots* shots)
    : files(files), rooms(rooms), wait(wait), slides(slides), lights(lights), machineShots(shots),
      tree(rooms.entries, TREE_ENTRIES, rooms.treeText, TREE_TEXT_BYTES) {}

void GameLoader::TreeReport::found(const YamlTree::Problem& p) {
    loader.sound = false;
    loader.report->found(FileProblem{loader.file, uint16_t(p.line), uint16_t(p.column), p.text});
}

bool GameLoader::load(const char* id, GameDefinition& into, FileReport& to) {
    definition = &into;
    report = &to;
    gameId = id;
    gameTitle = "";
    textUsed = 0;
    textFull = false;
    sound = true;
    into.clear();
    into.file = GAME_FILE;
    bool missing = false;
    file = GAME_FILE;
    if (!readFile(GAME_FILE, YamlTree::Names::WORDS, missing)) {
        if (missing) {
            report->found(FileProblem{GAME_FILE, 0, 0, "missing"});
            sound = false;
        }
        return false;
    }
    addMachineShots();
    file = GAME_FILE;
    readGame();
    readModes();
    checkModeSteps();
    checkCard();
    readSlides();
    readLights();
    DEBUG_LOG("GameLoader: %s read with %u modes, %u bytes kept\n", id, unsigned(into.modeCount),
              unsigned(textUsed));
    return sound;
}

bool GameLoader::finish(FileRequest& r) {
    while (wait != nullptr && r.status() == FileStatus::PENDING) {
        wait->waiting();
    }
    return r.wait();
}

bool GameLoader::readFile(const char* path, YamlTree::Names names, bool& missing) {
    missing = false;
    char full[PATH_BYTES];
    snprintf(full, sizeof full, "%s/%s/%s", GAMES_DIRECTORY, gameId, path);
    FileRequest r;
    files.openFull(full).read(0, rooms.file, FILE_BYTES, r);
    if (!finish(r)) {
        report->found(FileProblem{file, 0, 0, "unreadable"});
        sound = false;
        return false;
    }
    if (r.fileSize() > FILE_BYTES) {
        char message[MESSAGE_BYTES];
        snprintf(message, sizeof message, "larger than %u bytes", unsigned(FILE_BYTES));
        report->found(FileProblem{file, 0, 0, message});
        sound = false;
        return false;
    }
    if (r.bytes() == 0) {
        missing = true;
        return false;
    }
    if (!tree.parse(rooms.file, r.bytes(), treeReport, names)) {
        sound = false;
        return false;
    }
    return true;
}

void GameLoader::addMachineShots() {
    if (machineShots == nullptr) {
        return;
    }
    GameDefinition& d = *definition;
    file = MACHINE_FILE;
    const EntryPlace at{MACHINE_FILE, 0, 0};
    for (uint8_t i = 0; i < machineShots->shotCount; ++i) {
        const MachineShots::Shot& s = machineShots->shots[i];
        if (d.objectCount >= GameDefinition::OBJECTS) {
            full("objects");
            break;
        }
        GameDefinition::Object& o = d.objects[d.objectCount++];
        o = GameDefinition::Object{};
        o.kind = RuleKind::SHOT;
        o.name = keep(s.name);
        o.event = keep(s.event);
        o.lamp = s.lamp != nullptr ? keep(s.lamp) : nullptr;
        o.machine = true;
        o.at = at;
    }
    for (uint8_t i = 0; i < machineShots->groupCount; ++i) {
        const MachineShots::Group& g = machineShots->groups[i];
        if (d.objectCount >= GameDefinition::OBJECTS) {
            full("objects");
            break;
        }
        GameDefinition::Object& o = d.objects[d.objectCount++];
        o = GameDefinition::Object{};
        o.kind = RuleKind::GROUP;
        o.name = keep(g.name);
        o.machine = true;
        o.at = at;
        o.texts = GameDefinition::Texts{d.textCount, 0};
        for (uint8_t k = 0; k < g.shotCount; ++k) {
            if (d.textCount >= GameDefinition::TEXTS) {
                full("texts");
                break;
            }
            d.texts[d.textCount++] = keep(g.shots[k]);
            o.texts.count = uint16_t(o.texts.count + 1);
        }
    }
    file = GAME_FILE;
}

GameDefinition::Object* GameLoader::machineObject(RuleKind kind, const char* name) {
    GameDefinition& d = *definition;
    for (uint8_t i = 0; i < d.objectCount; ++i) {
        GameDefinition::Object& o = d.objects[i];
        if (o.machine && o.kind == kind && strcmp(o.name, name) == 0) {
            return &o;
        }
    }
    return nullptr;
}

void GameLoader::readGame() {
    GameDefinition& d = *definition;
    bool formatSeen = false;
    for (YamlTree::Id e = tree.first(tree.root()); e != YamlTree::NONE; e = tree.next(e)) {
        const GameKeys::Key* k = keyOf(e, GameKeys::gameFile());
        if (k == nullptr) {
            continue;
        }
        const char* key = k->name;
        int64_t number = 0;
        if (strcmp(key, "format") == 0) {
            formatSeen = true;
            if (whole(e, 0, BIGGEST, number) && number != k->max) {
                problem(e, "format %lld needs a newer firmware", static_cast<long long>(number));
            }
        } else if (strcmp(key, "version") == 0) {
            valueOf(e);
        } else if (strcmp(key, "title") == 0) {
            const char* title = valueOf(e);
            gameTitle = title != nullptr ? keep(title) : "";
        } else if (strcmp(key, "players") == 0) {
            if (whole(e, k->min, k->max, number)) {
                d.players = uint8_t(number);
            }
        } else if (strcmp(key, "balls") == 0) {
            const char* text = valueOf(e);
            int64_t probe = 0;
            if (text != nullptr && strcmp(text, GameKeys::UNLIMITED) == 0) {
                d.balls = GameDefinition::UNLIMITED;
            } else if (text != nullptr && !readWhole(text, strlen(text), probe)) {
                d.ballsSetting = keep(text);
            } else if (whole(e, k->min, k->max, number)) {
                d.balls = uint8_t(number);
            }
        } else if (strcmp(key, "needs") == 0) {
            readNeeds(e);
        } else if (strcmp(key, "variables") == 0) {
            readVariables(e);
        } else if (strcmp(key, "champions") == 0) {
            readChampions(e);
        } else if (strcmp(key, "intro") == 0) {
            readPhase(e, d.intro);
        } else if (strcmp(key, "post_game") == 0) {
            readPhase(e, d.postGame);
        } else if (strcmp(key, "shots") == 0) {
            readShots(e);
        } else if (strcmp(key, "groups") == 0) {
            readGroups(e);
        } else if (strcmp(key, "combos") == 0) {
            readCombos(e);
        } else if (strcmp(key, "settings") == 0) {
            readSettings(e);
        } else if (strcmp(key, "goal") == 0) {
            readGoal(e, d.goal);
        } else if (strcmp(key, "high_scores") == 0) {
            readScores(e, d.scores);
        } else if (strcmp(key, "options") == 0) {
            readOptions(e);
        } else if (strcmp(key, "card") == 0) {
            readCard(e);
        } else {
            unknown(e);
        }
    }
    if (!formatSeen) {
        problem(tree.root(), "format missing");
    }
    if (gameTitle[0] == '\0') {
        problem(tree.root(), "title missing");
    }
}

void GameLoader::readNeeds(YamlTree::Id at) {
    if (tree.kind(at) != YamlTree::Kind::LIST) {
        problem(at, "needs: a list of parts expected");
        return;
    }
    for (YamlTree::Id e = tree.first(at); e != YamlTree::NONE; e = tree.next(e)) {
        const char* text = valueOf(e);
        uint8_t part = 0;
        if (text == nullptr) {
            continue;
        }
        if (lookUp(text, MachineParts::NAMES, part)) {
            definition->needs.add(MachinePart(part));
        } else {
            problem(
                e,
                "needs \"%s\" unknown, bells, targets, flipper_buttons or toggle_switch expected",
                text);
        }
    }
}

void GameLoader::readVariables(YamlTree::Id at) {
    if (!isSection(at)) {
        return;
    }
    const GameKeys::Key& variable = *GameKeys::entry(GameKeys::gameFile(), "variables");
    GameDefinition& d = *definition;
    for (YamlTree::Id e = tree.first(at); e != YamlTree::NONE; e = tree.next(e)) {
        if (d.variableCount >= VariableStore::VARIABLES) {
            full("variables");
            return;
        }
        GameDefinition::Variable v;
        v.name = keep(tree.name(e));
        v.at = place(e);
        int64_t number = 0;
        bool sized = false;
        if (tree.kind(e) == YamlTree::Kind::VALUE) {
            if (whole(e, variable.min, variable.max, number)) {
                v.start = number;
            }
        } else if (isSection(e)) {
            for (YamlTree::Id k = tree.first(e); k != YamlTree::NONE; k = tree.next(k)) {
                const GameKeys::Key* is = keyOf(k, variable);
                if (is == nullptr) {
                    continue;
                }
                const char* key = is->name;
                uint8_t scope = 0;
                if (strcmp(key, "value") == 0 && tree.kind(k) == YamlTree::Kind::LIST) {
                    // Each entry of a list starts at the value at its place.
                    bool numbers = true;
                    for (YamlTree::Id w = tree.first(k); w != YamlTree::NONE; w = tree.next(w)) {
                        numbers = whole(w, is->min, is->max, number) && numbers;
                    }
                    if (numbers) {
                        v.starts = keepList(k);
                    }
                } else if (strcmp(key, "value") == 0) {
                    if (whole(k, is->min, is->max, number)) {
                        v.start = number;
                    }
                } else if (strcmp(key, "scope") == 0) {
                    const char* text = valueOf(k);
                    if (text != nullptr && lookUp(text, GameKeys::SCOPE_NAMES, scope)) {
                        v.scope = Scope(scope);
                    } else if (text != nullptr) {
                        problem(k, "scope \"%s\" unknown", text);
                    }
                } else if (strcmp(key, "size") == 0) {
                    if (whole(k, is->min, is->max, number)) {
                        v.size = uint8_t(number);
                        sized = true;
                    }
                } else if (strcmp(key, "times") == 0) {
                    const char* text = valueOf(k);
                    v.times = text != nullptr ? keep(text) : nullptr;
                } else if (strcmp(key, "per") == 0) {
                    if (whole(k, is->min, is->max, number)) {
                        v.per = number;
                    }
                } else if (strcmp(key, "title") == 0) {
                    const char* text = valueOf(k);
                    v.title = text != nullptr ? keep(text) : nullptr;
                } else {
                    unknown(k);
                }
            }
        }
        // A list of start values gives the list its size, which a size has to agree with.
        if (v.starts.count > 0 && !sized) {
            v.size = v.starts.count > VariableStore::LIST_MAX ? uint8_t(VariableStore::LIST_MAX)
                                                              : uint8_t(v.starts.count);
        }
        if (v.starts.count > 0 && v.starts.count != v.size) {
            problem(e, "\"%s\": %u start values for %u entries", v.name, unsigned(v.starts.count),
                    unsigned(v.size));
        }
        // The page of the statistics shows what lasts across games, so only a machine variable
        // takes a title.
        if (v.title != nullptr && v.scope != Scope::MACHINE) {
            problem(e, "title on \"%s\", which is no machine variable", v.name);
        }
        d.variables[d.variableCount++] = v;
    }
}

void GameLoader::readChampions(YamlTree::Id at) {
    if (!isSection(at)) {
        return;
    }
    GameDefinition& d = *definition;
    for (YamlTree::Id e = tree.first(at); e != YamlTree::NONE; e = tree.next(e)) {
        const char* title = valueOf(e);
        if (title == nullptr) {
            continue;
        }
        bool found = false;
        for (uint8_t i = 0; i < d.variableCount && !found; ++i) {
            if (strcmp(d.variables[i].name, tree.name(e)) == 0) {
                d.variables[i].champion = keep(title);
                found = true;
            }
        }
        if (!found) {
            problem(e, "variable \"%s\" unknown", tree.name(e));
        }
    }
}

void GameLoader::readPhase(YamlTree::Id at, GameDefinition::Phase& phase) {
    if (!isSection(at)) {
        return;
    }
    phase.at = place(at);
    for (YamlTree::Id e = tree.first(at); e != YamlTree::NONE; e = tree.next(e)) {
        const GameKeys::Key* is = keyOf(e, *GameKeys::find(GameKeys::gameFile(), "intro"));
        if (is == nullptr) {
            continue;
        }
        const char* key = is->name;
        if (strcmp(key, "do") == 0) {
            phase.actions = keepList(e);
        } else if (strcmp(key, "done_when") == 0) {
            const char* text = valueOf(e);
            phase.doneWhen = text != nullptr ? keep(text) : nullptr;
        } else {
            unknown(e);
        }
    }
}

void GameLoader::readShots(YamlTree::Id at) {
    if (!isSection(at)) {
        return;
    }
    for (YamlTree::Id e = tree.first(at); e != YamlTree::NONE; e = tree.next(e)) {
        if (!isSection(e)) {
            continue;
        }
        // A shot of the machine's takes the keys the game names, and keeps the others.
        GameDefinition::Object* o = machineObject(RuleKind::SHOT, tree.name(e));
        if (o != nullptr) {
            o->at = place(e);
        } else {
            o = object(RuleKind::SHOT, e, GameDefinition::GAME);
        }
        if (o == nullptr) {
            return;
        }
        for (YamlTree::Id k = tree.first(e); k != YamlTree::NONE; k = tree.next(k)) {
            const GameKeys::Key* is = keyOf(k, *GameKeys::entry(GameKeys::gameFile(), "shots"));
            if (is == nullptr) {
                continue;
            }
            const char* key = is->name;
            const char* text = nullptr;
            if (strcmp(key, "event") == 0) {
                text = valueOf(k);
                o->event = text != nullptr ? keep(text) : nullptr;
            } else if (strcmp(key, "lamp") == 0) {
                text = valueOf(k);
                o->lamp = text != nullptr ? keep(text) : nullptr;
            } else if (strcmp(key, "stay") == 0) {
                flag(k, o->flag);
            } else if (strcmp(key, "period") == 0) {
                duration(k, o->ms);
            } else if (strcmp(key, "title") == 0 || strcmp(key, "place") == 0) {
                // The Arcade reads the shot's words and its place from the file.
                valueOf(k);
            } else if (strcmp(key, "from") == 0) {
                text = valueOf(k);
                uint8_t flipper = 0;
                if (text != nullptr && !lookUp(text, GameKeys::FLIPPER_NAMES, flipper)) {
                    problem(k, "from \"%s\" unknown, left or right expected", text);
                }
            } else if (strcmp(key, "path") == 0) {
                checkTexts(k);
            } else {
                unknown(k);
            }
        }
        if (o->event == nullptr) {
            problem(e, "shot \"%s\": event missing", o->name);
        }
    }
}

void GameLoader::readGroups(YamlTree::Id at) {
    if (!isSection(at)) {
        return;
    }
    for (YamlTree::Id e = tree.first(at); e != YamlTree::NONE; e = tree.next(e)) {
        // A group of the game takes the place of the machine's of its name.
        GameDefinition::Object* o = machineObject(RuleKind::GROUP, tree.name(e));
        if (o != nullptr) {
            o->at = place(e);
        } else {
            o = object(RuleKind::GROUP, e, GameDefinition::GAME);
        }
        if (o == nullptr) {
            return;
        }
        o->texts = keepList(e);
    }
}

void GameLoader::readSettings(YamlTree::Id at) {
    if (!isSection(at)) {
        return;
    }
    GameDefinition& d = *definition;
    const GameKeys::Key& keys = *GameKeys::entry(GameKeys::gameFile(), "settings");
    for (YamlTree::Id e = tree.first(at); e != YamlTree::NONE; e = tree.next(e)) {
        if (!isSection(e)) {
            continue;
        }
        if (d.settingCount >= GameDefinition::SETTINGS) {
            full("settings");
            return;
        }
        GameDefinition::Setting& s = d.settings[d.settingCount++];
        s = GameDefinition::Setting{};
        s.name = keep(tree.name(e));
        s.at = place(e);
        YamlTree::Id start = YamlTree::NONE;
        bool minSeen = false;
        bool maxSeen = false;
        for (YamlTree::Id k = tree.first(e); k != YamlTree::NONE; k = tree.next(k)) {
            const GameKeys::Key* is = keyOf(k, keys);
            if (is == nullptr) {
                continue;
            }
            const char* key = is->name;
            int64_t number = 0;
            if (strcmp(key, "label") == 0) {
                const char* text = valueOf(k);
                s.label = text != nullptr ? keep(text) : nullptr;
            } else if (strcmp(key, "default") == 0) {
                start = k;
            } else if (strcmp(key, "min") == 0) {
                minSeen = whole(k, is->min, is->max, number);
                s.min = int32_t(number);
            } else if (strcmp(key, "max") == 0) {
                maxSeen = whole(k, is->min, is->max, number);
                s.max = int32_t(number);
            } else if (strcmp(key, "options") == 0) {
                s.options = keepList(k);
            } else if (strcmp(key, "scores") == 0) {
                s.shared = readShared(k);
            } else {
                unknown(k);
            }
        }
        if (s.label == nullptr) {
            problem(e, "setting \"%s\": label missing", s.name);
        }
        const char* text = start == YamlTree::NONE ? nullptr : valueOf(start);
        if (text == nullptr) {
            problem(e, "setting \"%s\": default missing", s.name);
            continue;
        }
        if (s.options.count > 0) {
            // A setting with options holds an option's number.
            s.min = 0;
            s.max = int32_t(s.options.count) - 1;
            bool found = false;
            for (uint16_t i = 0; i < s.options.count && !found; ++i) {
                found = strcmp(d.texts[s.options.first + i], text) == 0;
                s.start = int32_t(i);
            }
            if (!found) {
                problem(start, "setting \"%s\": default \"%s\" is no option", s.name, text);
            }
            continue;
        }
        int64_t number = 0;
        if (!minSeen || !maxSeen) {
            problem(e, "setting \"%s\": min and max or options missing", s.name);
        } else if (whole(start, s.min, s.max, number)) {
            s.start = int32_t(number);
        }
    }
}

void GameLoader::readOptions(YamlTree::Id at) {
    if (!isSection(at)) {
        return;
    }
    GameDefinition& d = *definition;
    const GameKeys::Key& keys = *GameKeys::entry(GameKeys::gameFile(), "options");
    for (YamlTree::Id e = tree.first(at); e != YamlTree::NONE; e = tree.next(e)) {
        if (!isSection(e)) {
            continue;
        }
        if (d.optionCount >= GameDefinition::OPTIONS) {
            problem(e, "options: more than %u", unsigned(GameDefinition::OPTIONS));
            return;
        }
        GameDefinition::Option& o = d.options[d.optionCount++];
        o = GameDefinition::Option{};
        o.name = keep(tree.name(e));
        o.at = place(e);
        YamlTree::Id start = YamlTree::NONE;
        for (YamlTree::Id k = tree.first(e); k != YamlTree::NONE; k = tree.next(k)) {
            const GameKeys::Key* is = keyOf(k, keys);
            if (is == nullptr) {
                continue;
            }
            const char* key = is->name;
            if (strcmp(key, "label") == 0) {
                const char* text = valueOf(k);
                o.label = text != nullptr ? keep(text) : nullptr;
            } else if (strcmp(key, "default") == 0) {
                start = k;
            } else if (strcmp(key, "choices") == 0) {
                readOptionChoices(k, o);
            } else if (strcmp(key, "scores") == 0) {
                o.shared = readShared(k);
            } else {
                unknown(k);
            }
        }
        if (o.label == nullptr) {
            problem(e, "option \"%s\": label missing", o.name);
        }
        const char* text = start == YamlTree::NONE ? nullptr : valueOf(start);
        if (text == nullptr) {
            continue;
        }
        bool found = false;
        for (uint8_t i = 0; i < o.choiceCount && !found; ++i) {
            found = strcmp(o.choices[i].name, text) == 0;
            o.start = i;
        }
        if (!found) {
            o.start = 0;
            problem(start, "option \"%s\": default \"%s\" is no choice", o.name, text);
        }
    }
}

void GameLoader::readOptionChoices(YamlTree::Id at, GameDefinition::Option& option) {
    if (!isSection(at)) {
        return;
    }
    const GameKeys::Key& keys =
        *GameKeys::entry(*GameKeys::entry(GameKeys::gameFile(), "options"), "choices");
    for (YamlTree::Id e = tree.first(at); e != YamlTree::NONE; e = tree.next(e)) {
        if (!isSection(e)) {
            continue;
        }
        if (option.choiceCount >= GameDefinition::CHOICES) {
            problem(e, "option \"%s\": more than %u choices", option.name,
                    unsigned(GameDefinition::CHOICES));
            return;
        }
        GameDefinition::Choice& c = option.choices[option.choiceCount++];
        c = GameDefinition::Choice{};
        c.name = keep(tree.name(e));
        c.at = place(e);
        c.firstPreset = definition->presetCount;
        for (YamlTree::Id k = tree.first(e); k != YamlTree::NONE; k = tree.next(k)) {
            const GameKeys::Key* is = keyOf(k, keys);
            if (is == nullptr) {
                continue;
            }
            const char* key = is->name;
            const char* text = nullptr;
            if (strcmp(key, "label") == 0) {
                text = valueOf(k);
                c.label = text != nullptr ? keep(text) : nullptr;
            } else if (strcmp(key, "about") == 0) {
                text = valueOf(k);
                c.about = text != nullptr ? keep(text) : nullptr;
            } else if (strcmp(key, "set") == 0) {
                readPresets(k, c);
            } else if (strcmp(key, "goal") == 0) {
                readGoal(k, c.goal);
            } else if (strcmp(key, "high_scores") == 0) {
                c.setsScores = readScores(k, c.scores);
            } else {
                unknown(k);
            }
        }
        if (c.label == nullptr) {
            problem(e, "choice \"%s\": label missing", c.name);
        }
    }
}

void GameLoader::readPresets(YamlTree::Id at, GameDefinition::Choice& choice) {
    if (!isSection(at)) {
        return;
    }
    GameDefinition& d = *definition;
    const GameKeys::Key* balls = GameKeys::find(GameKeys::gameFile(), "balls");
    for (YamlTree::Id e = tree.first(at); e != YamlTree::NONE; e = tree.next(e)) {
        const char* name = tree.name(e);
        int64_t number = 0;
        if (strcmp(name, "balls") == 0) {
            // The balls of each player, a count or unlimited.
            const char* text = valueOf(e);
            if (text != nullptr && strcmp(text, GameKeys::UNLIMITED) == 0) {
                choice.setsBalls = true;
                choice.balls = GameDefinition::UNLIMITED;
            } else if (text != nullptr && whole(e, balls->min, balls->max, number)) {
                choice.setsBalls = true;
                choice.balls = uint8_t(number);
            }
            continue;
        }
        if (!whole(e, -BIGGEST, BIGGEST, number)) {
            continue;
        }
        if (d.presetCount >= GameDefinition::PRESETS) {
            full("presets");
            return;
        }
        d.presets[d.presetCount++] = GameDefinition::Preset{keep(name), number, place(e)};
        choice.presetCount = uint8_t(choice.presetCount + 1);
    }
}

void GameLoader::readGoal(YamlTree::Id at, GameDefinition::Goal& goal) {
    if (!isSection(at)) {
        return;
    }
    goal = GameDefinition::Goal{};
    goal.named = true;
    goal.at = place(at);
    for (YamlTree::Id k = tree.first(at); k != YamlTree::NONE; k = tree.next(k)) {
        const GameKeys::Key* is = keyOf(k, *GameKeys::find(GameKeys::gameFile(), "goal"));
        if (is == nullptr) {
            continue;
        }
        const char* key = is->name;
        const char* text = nullptr;
        if (strcmp(key, "reach") == 0) {
            text = valueOf(k);
            goal.reach = text != nullptr ? keep(text) : nullptr;
        } else if (strcmp(key, "within") == 0) {
            duration(k, goal.withinMs);
        } else if (strcmp(key, "pause") == 0) {
            text = valueOf(k);
            goal.pauseOnDrain = text != nullptr && strcmp(text, "drain") == 0;
            if (text != nullptr && !goal.pauseOnDrain) {
                problem(k, "pause \"%s\" unknown, drain expected", text);
            }
        } else {
            unknown(k);
        }
    }
}

bool GameLoader::readScores(YamlTree::Id at, GameDefinition::Scores& out) {
    const char* text = valueOf(at);
    uint8_t kind = 0;
    if (text == nullptr) {
        return false;
    }
    if (!lookUp(text, GameKeys::SCORES_NAMES, kind)) {
        problem(at, "high_scores \"%s\" unknown, score, time or none expected", text);
        return false;
    }
    out = GameDefinition::Scores(kind);
    return true;
}

bool GameLoader::readShared(YamlTree::Id at) {
    const char* text = valueOf(at);
    if (text != nullptr && strcmp(text, "shared") != 0) {
        problem(at, "scores \"%s\" unknown, shared expected", text);
    }
    return text != nullptr && strcmp(text, "shared") == 0;
}

void GameLoader::readCombos(YamlTree::Id at) {
    if (!isSection(at)) {
        return;
    }
    for (YamlTree::Id e = tree.first(at); e != YamlTree::NONE; e = tree.next(e)) {
        if (!isSection(e)) {
            continue;
        }
        GameDefinition::Object* o = object(RuleKind::COMBO, e, GameDefinition::GAME);
        if (o == nullptr) {
            return;
        }
        // A combo counts its shots in their order unless it says otherwise.
        o->flag = true;
        bool shotsSeen = false;
        bool windowSeen = false;
        for (YamlTree::Id k = tree.first(e); k != YamlTree::NONE; k = tree.next(k)) {
            const GameKeys::Key* is = keyOf(k, *GameKeys::entry(GameKeys::gameFile(), "combos"));
            if (is == nullptr) {
                continue;
            }
            const char* key = is->name;
            if (strcmp(key, "shots") == 0) {
                o->texts = keepList(k);
                shotsSeen = true;
            } else if (strcmp(key, "within") == 0) {
                windowSeen = duration(k, o->ms);
            } else if (strcmp(key, "ordered") == 0) {
                flag(k, o->flag);
            } else {
                unknown(k);
            }
        }
        if (!shotsSeen) {
            problem(e, "combo \"%s\": shots missing", o->name);
        }
        if (!windowSeen) {
            problem(e, "combo \"%s\": within missing", o->name);
        }
    }
}

/// Reads the slides the modes name from the game's folder slides/.
void GameLoader::readSlides() {
    if (slides == nullptr) {
        return;
    }
    const char* names[GameDefinition::MODES];
    uint8_t count = 0;
    for (uint8_t m = 0; m < definition->modeCount; ++m) {
        if (definition->modes[m].slide != nullptr) {
            names[count++] = definition->modes[m].slide;
        }
    }
    if (!slides->readGame(files, gameId, names, count, *report, wait)) {
        sound = false;
    }
}

/// Reads the light shows the modes name from the game's folder lights/, a player for each mode.
void GameLoader::readLights() {
    if (lights == nullptr) {
        return;
    }
    lights->clear();
    for (uint8_t m = 0; m < definition->modeCount; ++m) {
        const GameDefinition::Mode& mode = definition->modes[m];
        if (mode.lights == nullptr) {
            continue;
        }
        char path[PATH_BYTES];
        snprintf(path, sizeof path, "%s/%s%s", LIGHTS_DIRECTORY, mode.lights, LIGHTS_SUFFIX);
        file = path;
        bool missing = false;
        // A light show the card lacks stays unread. The game's check names the mode that wants it.
        if (!readFile(path, YamlTree::Names::WORDS, missing)) {
            continue;
        }
        ShowPlayer* player = lights->add(gameId, mode.name);
        if (player == nullptr) {
            char message[MESSAGE_BYTES];
            snprintf(message, sizeof message, "more than %u light shows",
                     unsigned(GameLights::SHOWS));
            report->found(FileProblem{path, 0, 0, message});
            sound = false;
            break;
        }
        if (!player->load(tree, path, *report)) {
            sound = false;
        }
    }
    file = "";
}

void GameLoader::readModes() {
    char directory[PATH_BYTES];
    snprintf(directory, sizeof directory, "%s/%s/%s", GAMES_DIRECTORY, gameId, MODES_DIRECTORY);
    const FileWriter modes = files.openFull(directory);
    uint32_t first = 0;
    for (;;) {
        FileRequest r;
        modes.list(first, listing, sizeof listing, r);
        // A game without modes/ fails the listing, and holds no mode.
        if (!finish(r) || r.bytes() == 0) {
            return;
        }
        const size_t bytes = r.bytes();
        size_t at = 0;
        uint32_t lines = 0;
        while (at < bytes) {
            char* line = listing + at;
            char* end = static_cast<char*>(memchr(line, '\n', bytes - at));
            const size_t length = end != nullptr ? size_t(end - line) : bytes - at;
            at += length + 1;
            lines = lines + 1;
            line[length] = '\0';
            if (length <= LISTING_NAME_AT || line[0] != 'F') {
                continue;
            }
            const char* name = strchr(line + LISTING_NAME_AT, ' ');
            if (name == nullptr || !endsWith(name + 1, YAML_SUFFIX)) {
                continue;
            }
            readMode(name + 1);
        }
        first += lines;
    }
}

void GameLoader::readMode(const char* fileName) {
    char path[PATH_BYTES];
    snprintf(path, sizeof path, "%s/%s", MODES_DIRECTORY, fileName);
    file = keep(path);
    bool missing = false;
    if (!readFile(path, YamlTree::Names::EVENTS, missing)) {
        return;
    }
    GameDefinition& d = *definition;
    if (d.modeCount >= GameDefinition::MODES) {
        full("modes");
        return;
    }
    const uint8_t mode = d.modeCount++;
    GameDefinition::Mode& m = d.modes[mode];
    m = GameDefinition::Mode{};
    // The mode's name is its file's name without .yml.
    char name[PATH_BYTES];
    const size_t length = strlen(fileName) - strlen(YAML_SUFFIX);
    memcpy(name, fileName, length);
    name[length] = '\0';
    m.name = keep(name);
    m.at = EntryPlace{file, 0, 0};
    YamlTree::Id steps = YamlTree::NONE;
    for (YamlTree::Id e = tree.first(tree.root()); e != YamlTree::NONE; e = tree.next(e)) {
        const GameKeys::Key* is = keyOf(e, GameKeys::modeFile());
        if (is == nullptr) {
            continue;
        }
        const char* key = is->name;
        int64_t number = 0;
        const char* text = nullptr;
        if (strcmp(key, "priority") == 0) {
            if (whole(e, is->min, is->max, number)) {
                m.priority = uint8_t(number);
            }
        } else if (strcmp(key, "start_on") == 0) {
            m.startOn = keepList(e);
        } else if (strcmp(key, "stop_on") == 0) {
            m.stopOn = keepList(e);
        } else if (strcmp(key, "timeout") == 0) {
            durationOrLine(e, m.timeoutMs, m.timeoutLine);
        } else if (strcmp(key, "runs") == 0) {
            text = valueOf(e);
            m.runsPlay = text != nullptr && strcmp(text, "play") == 0;
            if (text != nullptr && !m.runsPlay) {
                problem(e, "runs \"%s\" unknown, play expected", text);
            }
        } else if (strcmp(key, "once") == 0) {
            text = valueOf(e);
            m.once = text != nullptr && strcmp(text, "game") == 0;
            if (text != nullptr && !m.once) {
                problem(e, "once \"%s\" unknown, game expected", text);
            }
        } else if (strcmp(key, "kind") == 0) {
            text = valueOf(e);
            m.bonus = text != nullptr && strcmp(text, "bonus") == 0;
            if (text != nullptr && !m.bonus) {
                problem(e, "kind \"%s\" unknown, bonus expected", text);
            }
        } else if (strcmp(key, "group") == 0) {
            text = valueOf(e);
            m.group = text != nullptr ? keep(text) : nullptr;
        } else if (strcmp(key, "done_when") == 0) {
            text = valueOf(e);
            m.doneWhen = text != nullptr ? keep(text) : nullptr;
        } else if (strcmp(key, "slide") == 0) {
            text = valueOf(e);
            if (text != nullptr && !endsWith(text, YAML_SUFFIX)) {
                problem(e, "slide \"%s\" names no .yml file", text);
            } else if (text != nullptr) {
                char slide[PATH_BYTES];
                snprintf(slide, sizeof slide, "%.*s", int(strlen(text) - strlen(YAML_SUFFIX)),
                         text);
                m.slide = keep(slide);
            }
        } else if (strcmp(key, "lights") == 0) {
            text = valueOf(e);
            if (text != nullptr && !endsWith(text, LIGHTS_SUFFIX)) {
                problem(e, "lights \"%s\" names no .lights file", text);
            } else if (text != nullptr) {
                char show[PATH_BYTES];
                snprintf(show, sizeof show, "%.*s", int(strlen(text) - strlen(LIGHTS_SUFFIX)),
                         text);
                m.lights = keep(show);
            }
        } else if (strcmp(key, "lamps") == 0) {
            readLamps(e, mode);
        } else if (strcmp(key, "timers") == 0) {
            readTimers(e, mode);
        } else if (strcmp(key, "counters") == 0) {
            readCounters(e, RuleKind::COUNTER, mode);
        } else if (strcmp(key, "accruals") == 0) {
            readCounters(e, RuleKind::ACCRUAL, mode);
        } else if (strcmp(key, "sequences") == 0) {
            readSequences(e, mode);
        } else if (strcmp(key, "awards") == 0) {
            readAwards(e, mode);
        } else if (strcmp(key, "hurry") == 0) {
            readHurries(e, mode);
        } else if (strcmp(key, "choices") == 0) {
            readChoices(e, mode);
        } else if (strcmp(key, "on") == 0) {
            readHandlers(e, mode);
        } else if (strcmp(key, "title") == 0 || strcmp(key, "about") == 0) {
            // The Arcade reads the mode's words from the file.
            valueOf(e);
        } else if (strcmp(key, "steps") == 0) {
            steps = e;
        } else {
            unknown(e);
        }
    }
    // The steps may name the objects of modes read later, so they are checked once all are read.
    stepped[mode] = steps != YamlTree::NONE;
}

void GameLoader::checkModeSteps() {
    const GameDefinition& d = *definition;
    for (uint8_t m = 0; m < d.modeCount; ++m) {
        if (!stepped[m]) {
            continue;
        }
        file = d.modes[m].at.file;
        bool missing = false;
        if (!readFile(file, YamlTree::Names::EVENTS, missing)) {
            continue;
        }
        for (YamlTree::Id e = tree.first(tree.root()); e != YamlTree::NONE; e = tree.next(e)) {
            if (strcmp(tree.name(e), "steps") == 0) {
                checkSteps(e, m);
            }
        }
    }
    file = "";
}

void GameLoader::readCard(YamlTree::Id at) {
    if (tree.kind(at) != YamlTree::Kind::LIST) {
        problem(at, "\"%s\": a list expected", tree.name(at));
        return;
    }
    GameDefinition& d = *definition;
    const GameKeys::Key& entry = *GameKeys::entry(GameKeys::gameFile(), "card");
    for (YamlTree::Id e = tree.first(at); e != YamlTree::NONE; e = tree.next(e)) {
        if (tree.kind(e) != YamlTree::Kind::SECTION) {
            problem(e, "a line of the card expected");
            continue;
        }
        if (d.cardCount >= GameDefinition::CARD_LINES) {
            problem(e, "card: more than %u lines", unsigned(GameDefinition::CARD_LINES));
            return;
        }
        GameDefinition::CardLine& line = d.card[d.cardCount++];
        line = GameDefinition::CardLine{};
        line.at = place(e);
        for (YamlTree::Id k = tree.first(e); k != YamlTree::NONE; k = tree.next(k)) {
            const GameKeys::Key* is = keyOf(k, entry);
            if (is == nullptr) {
                continue;
            }
            const char* text = nullptr;
            if (strcmp(is->name, "title") == 0) {
                text = valueOf(k);
                line.title = text != nullptr ? keep(text) : nullptr;
            } else if (strcmp(is->name, "text") == 0) {
                text = valueOf(k);
                line.text = text != nullptr ? keep(text) : nullptr;
            } else if (strcmp(is->name, "shots") == 0) {
                line.shots = keepList(k);
            } else if (strcmp(is->name, "explore") == 0) {
                text = valueOf(k);
                line.explore = text != nullptr ? keep(text) : nullptr;
            } else if (strcmp(is->name, "when") == 0) {
                text = valueOf(k);
                line.when = text != nullptr ? keep(text) : nullptr;
            } else {
                unknown(k);
            }
        }
        if (line.title == nullptr) {
            problem(e, "card line: title missing");
        }
        if (line.text == nullptr) {
            problem(e, "card line: text missing");
        }
    }
}

void GameLoader::checkCard() {
    const GameDefinition& d = *definition;
    for (uint8_t i = 0; i < d.cardCount; ++i) {
        const GameDefinition::CardLine& line = d.card[i];
        const char* title = line.title != nullptr ? line.title : "";
        for (uint16_t k = 0; k < line.shots.count; ++k) {
            const char* shot = d.texts[line.shots.first + k];
            if (!isShot(shot)) {
                problemAt(line.at, "card line \"%s\": shot \"%s\" unknown", title, shot);
            }
        }
        // The figures of the text find the objects of the mode the line explores first.
        uint8_t explored = GameDefinition::GAME;
        for (uint8_t m = 0; m < d.modeCount && line.explore != nullptr; ++m) {
            if (strcmp(d.modes[m].name, line.explore) == 0) {
                explored = m;
                break;
            }
        }
        if (line.text != nullptr) {
            checkFigures(line.at, line.text, explored);
        }
        if (line.explore != nullptr && explored == GameDefinition::GAME) {
            problemAt(line.at, "card line \"%s\": mode \"%s\" unknown", title, line.explore);
        }
    }
}

void GameLoader::checkSteps(YamlTree::Id at, uint8_t mode) {
    if (tree.kind(at) != YamlTree::Kind::LIST) {
        problem(at, "\"%s\": a list expected", tree.name(at));
        return;
    }
    const GameKeys::Key& entry = *GameKeys::entry(GameKeys::modeFile(), "steps");
    unsigned number = 0;
    for (YamlTree::Id e = tree.first(at); e != YamlTree::NONE; e = tree.next(e)) {
        ++number;
        if (tree.kind(e) != YamlTree::Kind::SECTION) {
            problem(e, "a step expected");
            continue;
        }
        bool hasText = false;
        for (YamlTree::Id k = tree.first(e); k != YamlTree::NONE; k = tree.next(k)) {
            const GameKeys::Key* is = keyOf(k, entry);
            if (is == nullptr) {
                continue;
            }
            const char* text = nullptr;
            if (strcmp(is->name, "text") == 0) {
                text = valueOf(k);
                hasText = text != nullptr;
                if (text != nullptr) {
                    checkFigures(place(k), text, mode);
                }
            } else if (strcmp(is->name, "shots") == 0) {
                if (tree.kind(k) == YamlTree::Kind::SECTION) {
                    problem(k, "\"%s\": a value or a list expected", tree.name(k));
                    continue;
                }
                const bool single = tree.kind(k) == YamlTree::Kind::VALUE;
                for (YamlTree::Id s = single ? k : tree.first(k); s != YamlTree::NONE;
                     s = single ? YamlTree::NONE : tree.next(s)) {
                    text = valueOf(s);
                    if (text != nullptr && !isShot(text)) {
                        problem(s, "step %u: shot \"%s\" unknown", number, text);
                    }
                }
            } else if (strcmp(is->name, "object") == 0) {
                text = valueOf(k);
                if (text != nullptr && objectNamed(text, strlen(text), mode) == nullptr) {
                    problem(k, "step %u: object \"%s\" unknown", number, text);
                }
            } else {
                unknown(k);
            }
        }
        if (!hasText) {
            problem(e, "step %u: text missing", number);
        }
    }
}

void GameLoader::checkFigures(const EntryPlace& at, const char* text, uint8_t mode) {
    const GameDefinition& d = *definition;
    // What each kind of object shows of its figures, in the order of RuleKind.
    static constexpr const char* FIGURES[RULE_KINDS][3] = {
        {"time", "tick", nullptr},      // timer
        {"target", nullptr, nullptr},   // counter
        {nullptr, nullptr, nullptr},    // accrual
        {"time", nullptr, nullptr},     // sequence: its window
        {nullptr, nullptr, nullptr},    // shot
        {nullptr, nullptr, nullptr},    // group
        {"count", nullptr, nullptr},    // awards
        {"from", "to", "time"},         // hurry
        {"time", nullptr, nullptr},     // combo: its window
        {"time", nullptr, nullptr},     // choice
    };
    for (const char* open = strchr(text, '{'); open != nullptr; open = strchr(open + 1, '{')) {
        const char* close = strchr(open, '}');
        if (close == nullptr) {
            problemAt(at, "\"%s\": a figure without its }", text);
            return;
        }
        const char* name = open + 1;
        const size_t length = size_t(close - name);
        const char* dot = static_cast<const char*>(memchr(name, '.', length));
        bool known = false;
        if (dot == nullptr) {
            // A variable or a setting by its name.
            for (uint8_t i = 0; i < d.variableCount && !known; ++i) {
                known = strlen(d.variables[i].name) == length &&
                        strncmp(d.variables[i].name, name, length) == 0;
            }
            for (uint8_t i = 0; i < d.settingCount && !known; ++i) {
                known = strlen(d.settings[i].name) == length &&
                        strncmp(d.settings[i].name, name, length) == 0;
            }
        } else {
            const char* field = dot + 1;
            const size_t fieldLength = size_t(close - field);
            const auto is = [&](const char* word) {
                return word != nullptr && strlen(word) == fieldLength &&
                       strncmp(word, field, fieldLength) == 0;
            };
            const GameDefinition::Object* o = objectNamed(name, size_t(dot - name), mode);
            if (o != nullptr) {
                for (const char* word : FIGURES[uint8_t(o->kind)]) {
                    known = known || is(word);
                }
            }
            // The mode's time: {rescue.timeout}.
            for (uint8_t m = 0; m < d.modeCount && !known; ++m) {
                known = strlen(d.modes[m].name) == size_t(dot - name) &&
                        strncmp(d.modes[m].name, name, size_t(dot - name)) == 0 && is("timeout");
            }
        }
        if (!known) {
            problemAt(at, "figure \"%.*s\" unknown", int(length), name);
        }
        open = close;
    }
}

bool GameLoader::isShot(const char* name) const {
    const GameDefinition& d = *definition;
    for (uint8_t i = 0; i < d.objectCount; ++i) {
        const GameDefinition::Object& o = d.objects[i];
        if ((o.kind == RuleKind::SHOT || o.kind == RuleKind::GROUP) && o.name != nullptr &&
            strcmp(o.name, name) == 0) {
            return true;
        }
    }
    return false;
}

const GameDefinition::Object* GameLoader::objectNamed(const char* name, size_t length,
                                                      uint8_t mode) const {
    const GameDefinition& d = *definition;
    // The mode's objects and those of the game come first, then those of every other mode.
    for (uint8_t pass = 0; pass < 2; ++pass) {
        for (uint8_t i = 0; i < d.objectCount; ++i) {
            const GameDefinition::Object& o = d.objects[i];
            const bool near = o.mode == mode || o.mode == GameDefinition::GAME;
            if (near == (pass == 0) && o.name != nullptr && strlen(o.name) == length &&
                strncmp(o.name, name, length) == 0) {
                return &o;
            }
        }
    }
    return nullptr;
}

void GameLoader::checkTexts(YamlTree::Id at) {
    if (tree.kind(at) == YamlTree::Kind::SECTION) {
        problem(at, "\"%s\": a value or a list expected", tree.name(at));
        return;
    }
    if (tree.kind(at) == YamlTree::Kind::VALUE) {
        return;
    }
    for (YamlTree::Id item = tree.first(at); item != YamlTree::NONE; item = tree.next(item)) {
        valueOf(item);
    }
}

void GameLoader::readLamps(YamlTree::Id at, uint8_t mode) {
    if (!isSection(at)) {
        return;
    }
    for (YamlTree::Id e = tree.first(at); e != YamlTree::NONE; e = tree.next(e)) {
        if (tree.kind(e) != YamlTree::Kind::LIST) {
            readLamp(e, tree.name(e), mode);
            continue;
        }
        // A list holds the lamp's entries in their order, each a color or a section with its
        // color and its condition.
        for (YamlTree::Id item = tree.first(e); item != YamlTree::NONE; item = tree.next(item)) {
            if (tree.kind(item) == YamlTree::Kind::LIST) {
                problem(item, "lamp \"%s\": an entry with a color expected", tree.name(e));
                continue;
            }
            readLamp(item, tree.name(e), mode);
        }
    }
}

void GameLoader::readLamp(YamlTree::Id e, const char* name, uint8_t mode) {
    GameDefinition& d = *definition;
    // A lamp names its color, or its color with a condition and an effect.
    GameDefinition::ModeLamp lamp{mode, nullptr, LampColor::WHITE, place(e), nullptr};
    const char* color = nullptr;
    YamlTree::Id colorAt = e;
    bool read = true;
    if (tree.kind(e) == YamlTree::Kind::SECTION) {
        for (YamlTree::Id k = tree.first(e); k != YamlTree::NONE; k = tree.next(k)) {
            const GameKeys::Key* is = keyOf(k, *GameKeys::entry(GameKeys::modeFile(), "lamps"));
            if (is == nullptr) {
                continue;
            }
            const char* text = valueOf(k);
            uint8_t c = 0;
            if (strcmp(is->name, "color") == 0) {
                color = text;
                colorAt = k;
            } else if (strcmp(is->name, "when") == 0) {
                lamp.when = text == nullptr ? nullptr : keep(text);
            } else if (strcmp(is->name, "effect") == 0) {
                if (text != nullptr && lookUp(text, LAMP_EFFECT_NAMES, c)) {
                    lamp.effect = LampEffect(c);
                } else {
                    problem(k, "effect \"%s\" unknown", text == nullptr ? "" : text);
                    read = false;
                }
            } else if (strcmp(is->name, "with") == 0) {
                if (text != nullptr && lookUp(text, MODE_LAMP_COLOR_NAMES, c)) {
                    lamp.with = LampColor(c);
                    lamp.paired = true;
                } else {
                    problem(k, "color \"%s\" unknown", text == nullptr ? "" : text);
                    read = false;
                }
            } else if (strcmp(is->name, "period") == 0) {
                read = duration(k, lamp.periodMs) && read;
            } else {
                unknown(k);
            }
        }
        if (color == nullptr) {
            problem(e, "lamp \"%s\": color missing", name);
            return;
        }
    } else {
        color = valueOf(e);
    }
    uint8_t c = 0;
    if (color == nullptr || !read) {
        return;
    }
    if (!lookUp(color, MODE_LAMP_COLOR_NAMES, c)) {
        problem(colorAt, "color \"%s\" unknown", color);
        return;
    }
    if (d.lampCount >= GameDefinition::MODE_LAMPS) {
        full("mode lamps");
        return;
    }
    lamp.lamp = keep(name);
    lamp.color = LampColor(c);
    d.lamps[d.lampCount++] = lamp;
}

void GameLoader::readTimers(YamlTree::Id at, uint8_t mode) {
    if (!isSection(at)) {
        return;
    }
    for (YamlTree::Id e = tree.first(at); e != YamlTree::NONE; e = tree.next(e)) {
        GameDefinition::Object* o = object(RuleKind::TIMER, e, mode);
        if (o == nullptr) {
            return;
        }
        if (tree.kind(e) == YamlTree::Kind::VALUE) {
            durationOrLine(e, o->ms, o->msLine);
            continue;
        }
        if (!isSection(e)) {
            continue;
        }
        bool timeSeen = false;
        for (YamlTree::Id k = tree.first(e); k != YamlTree::NONE; k = tree.next(k)) {
            const GameKeys::Key* is = keyOf(k, *GameKeys::entry(GameKeys::modeFile(), "timers"));
            if (is == nullptr) {
                continue;
            }
            const char* key = is->name;
            if (strcmp(key, "time") == 0) {
                timeSeen = durationOrLine(k, o->ms, o->msLine);
            } else if (strcmp(key, "tick") == 0) {
                duration(k, o->tickMs);
            } else {
                unknown(k);
            }
        }
        if (!timeSeen) {
            problem(e, "timer \"%s\": time missing", o->name);
        }
    }
}

void GameLoader::readCounters(YamlTree::Id at, RuleKind kind, uint8_t mode) {
    if (!isSection(at)) {
        return;
    }
    const GameKeys::Key& counter =
        *GameKeys::entry(GameKeys::modeFile(), kind == RuleKind::COUNTER ? "counters" : "accruals");
    for (YamlTree::Id e = tree.first(at); e != YamlTree::NONE; e = tree.next(e)) {
        if (!isSection(e)) {
            continue;
        }
        GameDefinition::Object* o = object(kind, e, mode);
        if (o == nullptr) {
            return;
        }
        bool eventsSeen = false;
        bool targetSeen = kind != RuleKind::COUNTER;
        for (YamlTree::Id k = tree.first(e); k != YamlTree::NONE; k = tree.next(k)) {
            const GameKeys::Key* is = keyOf(k, counter);
            if (is == nullptr) {
                continue;
            }
            const char* key = is->name;
            int64_t number = 0;
            if (strcmp(key, "events") == 0) {
                o->texts = keepList(k);
                eventsSeen = true;
            } else if (strcmp(key, "target") == 0) {
                if (wholeOrLine(k, is->min, is->max, number, o->line) && o->line == nullptr) {
                    o->target = int32_t(number);
                }
                targetSeen = true;
            } else if (strcmp(key, "repeat") == 0) {
                flag(k, o->repeat);
            } else {
                unknown(k);
            }
        }
        if (!eventsSeen) {
            problem(e, "\"%s\": events missing", o->name);
        }
        if (!targetSeen) {
            problem(e, "counter \"%s\": target missing", o->name);
        }
    }
}

void GameLoader::readSequences(YamlTree::Id at, uint8_t mode) {
    if (!isSection(at)) {
        return;
    }
    for (YamlTree::Id e = tree.first(at); e != YamlTree::NONE; e = tree.next(e)) {
        if (!isSection(e)) {
            continue;
        }
        GameDefinition::Object* o = object(RuleKind::SEQUENCE, e, mode);
        if (o == nullptr) {
            return;
        }
        // A sequence follows its events in their order unless it says otherwise.
        o->flag = true;
        bool eventsSeen = false;
        for (YamlTree::Id k = tree.first(e); k != YamlTree::NONE; k = tree.next(k)) {
            const GameKeys::Key* is = keyOf(k, *GameKeys::entry(GameKeys::modeFile(), "sequences"));
            if (is == nullptr) {
                continue;
            }
            const char* key = is->name;
            if (strcmp(key, "events") == 0) {
                o->texts = keepList(k);
                eventsSeen = true;
            } else if (strcmp(key, "within") == 0) {
                duration(k, o->ms);
            } else if (strcmp(key, "ordered") == 0) {
                flag(k, o->flag);
            } else if (strcmp(key, "repeat") == 0) {
                flag(k, o->repeat);
            } else if (strcmp(key, "break_on") == 0) {
                o->breaks = keepList(k);
            } else {
                unknown(k);
            }
        }
        if (!eventsSeen) {
            problem(e, "sequence \"%s\": events missing", o->name);
        }
    }
}

void GameLoader::readAwards(YamlTree::Id at, uint8_t mode) {
    if (!isSection(at)) {
        return;
    }
    GameDefinition& d = *definition;
    for (YamlTree::Id e = tree.first(at); e != YamlTree::NONE; e = tree.next(e)) {
        if (!isSection(e)) {
            continue;
        }
        GameDefinition::Object* o = object(RuleKind::AWARDS, e, mode);
        if (o == nullptr) {
            return;
        }
        bool countSeen = false;
        YamlTree::Id when = YamlTree::NONE;
        o->firstWeight = d.weightCount;
        for (YamlTree::Id k = tree.first(e); k != YamlTree::NONE; k = tree.next(k)) {
            const GameKeys::Key* is = keyOf(k, *GameKeys::entry(GameKeys::modeFile(), "awards"));
            if (is == nullptr) {
                continue;
            }
            const char* key = is->name;
            int64_t number = 0;
            uint8_t order = 0;
            if (strcmp(key, "count") == 0) {
                if (whole(k, is->min, is->max, number)) {
                    o->target = int32_t(number);
                }
                countSeen = true;
            } else if (strcmp(key, "order") == 0) {
                const char* text = valueOf(k);
                if (text != nullptr && lookUp(text, GameKeys::ORDER_NAMES, order)) {
                    o->order = AwardList::Order(order);
                } else if (text != nullptr) {
                    problem(k, "order \"%s\" unknown", text);
                }
            } else if (strcmp(key, "weights") == 0) {
                if (tree.kind(k) != YamlTree::Kind::LIST) {
                    problem(k, "a list of weights expected");
                    continue;
                }
                o->firstWeight = d.weightCount;
                o->weightCount = 0;
                for (YamlTree::Id w = tree.first(k); w != YamlTree::NONE; w = tree.next(w)) {
                    if (!whole(w, is->min, is->max, number)) {
                        continue;
                    }
                    if (d.weightCount >= GameDefinition::WEIGHTS) {
                        full("weights");
                        break;
                    }
                    d.weights[d.weightCount++] = uint8_t(number);
                    o->weightCount = uint8_t(o->weightCount + 1);
                }
            } else if (strcmp(key, "when") == 0) {
                when = isSection(k) ? k : YamlTree::NONE;
            } else {
                unknown(k);
            }
        }
        if (!countSeen) {
            problem(e, "awards \"%s\": count missing", o->name);
        }
        if (when != YamlTree::NONE) {
            readAwardConditions(when, *o);
        }
    }
}

void GameLoader::readChoices(YamlTree::Id at, uint8_t mode) {
    if (!isSection(at)) {
        return;
    }
    GameDefinition& d = *definition;
    const GameKeys::Key& keys = *GameKeys::entry(GameKeys::modeFile(), "choices");
    for (YamlTree::Id e = tree.first(at); e != YamlTree::NONE; e = tree.next(e)) {
        if (!isSection(e)) {
            continue;
        }
        GameDefinition::Object* o = object(RuleKind::CHOICE, e, mode);
        if (o == nullptr) {
            return;
        }
        bool optionsSeen = false;
        YamlTree::Id when = YamlTree::NONE;
        for (YamlTree::Id k = tree.first(e); k != YamlTree::NONE; k = tree.next(k)) {
            const GameKeys::Key* is = keyOf(k, keys);
            if (is == nullptr) {
                continue;
            }
            const char* key = is->name;
            if (strcmp(key, "options") == 0) {
                o->texts = keepList(k);
                optionsSeen = true;
            } else if (strcmp(key, "default") == 0) {
                const char* text = valueOf(k);
                o->event = text == nullptr ? nullptr : keep(text);
            } else if (strcmp(key, "time") == 0) {
                duration(k, o->ms);
            } else if (strcmp(key, "when") == 0) {
                when = isSection(k) ? k : YamlTree::NONE;
            } else {
                unknown(k);
            }
        }
        if (!optionsSeen) {
            problem(e, "choice \"%s\": options missing", o->name);
            continue;
        }
        if (when == YamlTree::NONE) {
            continue;
        }
        // The conditions follow the options in their order, nullptr where an option has none.
        o->conditions = GameDefinition::Texts{d.textCount, 0};
        for (uint16_t k = 0; k < o->texts.count; ++k) {
            if (d.textCount >= GameDefinition::TEXTS) {
                full("texts");
                break;
            }
            const char* option = d.texts[o->texts.first + k];
            const char* condition = nullptr;
            for (YamlTree::Id c = tree.first(when); c != YamlTree::NONE; c = tree.next(c)) {
                if (strcmp(tree.name(c), option) == 0) {
                    condition = valueOf(c);
                }
            }
            d.texts[d.textCount++] = condition == nullptr ? nullptr : keep(condition);
            o->conditions.count = uint16_t(o->conditions.count + 1);
        }
        for (YamlTree::Id c = tree.first(when); c != YamlTree::NONE; c = tree.next(c)) {
            bool named = false;
            for (uint16_t k = 0; k < o->texts.count; ++k) {
                named = named || strcmp(tree.name(c), d.texts[o->texts.first + k]) == 0;
            }
            if (!named) {
                problem(c, "choice \"%s\": \"%s\" is no option", o->name, tree.name(c));
            }
        }
    }
}

void GameLoader::readHurries(YamlTree::Id at, uint8_t mode) {
    if (!isSection(at)) {
        return;
    }
    for (YamlTree::Id e = tree.first(at); e != YamlTree::NONE; e = tree.next(e)) {
        if (!isSection(e)) {
            continue;
        }
        GameDefinition::Object* o = object(RuleKind::HURRY, e, mode);
        if (o == nullptr) {
            return;
        }
        uint8_t seen = 0;
        for (YamlTree::Id k = tree.first(e); k != YamlTree::NONE; k = tree.next(k)) {
            const GameKeys::Key* is = keyOf(k, *GameKeys::entry(GameKeys::modeFile(), "hurry"));
            if (is == nullptr) {
                continue;
            }
            const char* key = is->name;
            if (strcmp(key, "from") == 0) {
                seen = uint8_t(seen + (wholeOrLine(k, is->min, is->max, o->from, o->line) ? 1 : 0));
            } else if (strcmp(key, "to") == 0) {
                seen = uint8_t(seen + (wholeOrLine(k, is->min, is->max, o->to, o->toLine) ? 1 : 0));
            } else if (strcmp(key, "over") == 0) {
                seen = uint8_t(seen + (durationOrLine(k, o->ms, o->msLine) ? 1 : 0));
            } else {
                unknown(k);
            }
        }
        // from, to and over each have to stand.
        if (seen != 3) {
            problem(e, "hurry \"%s\": from, to and over expected", o->name);
        }
    }
}

void GameLoader::readHandlers(YamlTree::Id at, uint8_t mode) {
    if (!isSection(at)) {
        return;
    }
    for (YamlTree::Id e = tree.first(at); e != YamlTree::NONE; e = tree.next(e)) {
        readHandler(e, keep(tree.name(e)), mode);
    }
}

void GameLoader::readHandler(YamlTree::Id at, const char* event, uint8_t mode) {
    YamlTree::Id lines = at;
    bool take = false;
    if (tree.kind(at) == YamlTree::Kind::SECTION) {
        lines = YamlTree::NONE;
        for (YamlTree::Id k = tree.first(at); k != YamlTree::NONE; k = tree.next(k)) {
            const GameKeys::Key* is = keyOf(k, GameKeys::handler());
            if (is == nullptr) {
                continue;
            }
            const char* key = is->name;
            if (strcmp(key, "do") == 0) {
                lines = k;
            } else if (strcmp(key, "take") == 0) {
                flag(k, take);
            } else {
                unknown(k);
            }
        }
        if (lines == YamlTree::NONE) {
            problem(at, "\"%s\": do missing", event);
            return;
        }
    }
    addHandler(lines, event, mode, take, 0, at);
    if (tree.kind(lines) != YamlTree::Kind::LIST) {
        return;
    }
    // Each item "after 1500ms:" holds lines that run that long after the event.
    for (YamlTree::Id item = tree.first(lines); item != YamlTree::NONE; item = tree.next(item)) {
        if (tree.kind(item) != YamlTree::Kind::SECTION) {
            continue;
        }
        for (YamlTree::Id k = tree.first(item); k != YamlTree::NONE; k = tree.next(k)) {
            const char* key = tree.name(k);
            uint32_t ms = 0;
            if (strncmp(key, GameKeys::AFTER, strlen(GameKeys::AFTER)) != 0) {
                unknown(k);
                continue;
            }
            // The time stands in the key.
            if (!readTime(key + strlen(GameKeys::AFTER), ms) || ms == 0) {
                problem(k, "\"%s\": a time such as after 1500ms expected", key);
                continue;
            }
            addHandler(k, event, mode, false, ms, k);
        }
    }
}

void GameLoader::addHandler(YamlTree::Id lines, const char* event, uint8_t mode, bool take,
                            uint32_t afterMs, YamlTree::Id at) {
    GameDefinition& d = *definition;
    if (d.handlerCount >= GameDefinition::HANDLERS) {
        full("handlers");
        return;
    }
    GameDefinition::Handler& h = d.handlers[d.handlerCount++];
    h = GameDefinition::Handler{};
    h.mode = mode;
    h.event = event;
    h.take = take;
    h.afterMs = afterMs;
    h.at = place(at);
    h.actions = GameDefinition::Texts{d.textCount, 0};
    if (tree.kind(lines) == YamlTree::Kind::VALUE) {
        h.actions = keepList(lines);
        return;
    }
    if (tree.kind(lines) != YamlTree::Kind::LIST) {
        problem(lines, "a line or a list of lines expected");
        return;
    }
    // The lines at once are the list's values. Its sections hold lines for later.
    for (YamlTree::Id item = tree.first(lines); item != YamlTree::NONE; item = tree.next(item)) {
        if (tree.kind(item) == YamlTree::Kind::SECTION) {
            continue;
        }
        const char* text = valueOf(item);
        if (text == nullptr) {
            continue;
        }
        if (d.textCount >= GameDefinition::TEXTS) {
            full("texts");
            return;
        }
        d.texts[d.textCount++] = keep(text);
        h.actions.count = uint16_t(h.actions.count + 1);
    }
}

GameDefinition::Object* GameLoader::object(RuleKind kind, YamlTree::Id at, uint8_t mode) {
    GameDefinition& d = *definition;
    if (d.objectCount >= GameDefinition::OBJECTS) {
        full("objects");
        return nullptr;
    }
    GameDefinition::Object& o = d.objects[d.objectCount++];
    o = GameDefinition::Object{};
    o.kind = kind;
    o.name = keep(tree.name(at));
    o.mode = mode;
    o.at = place(at);
    return &o;
}

void GameLoader::problem(YamlTree::Id at, const char* format, ...) {
    char text[MESSAGE_BYTES];
    va_list args;
    va_start(args, format);
    vsnprintf(text, sizeof text, format, args);
    va_end(args);
    sound = false;
    const EntryPlace p = place(at);
    report->found(FileProblem{p.file, p.line, p.column, text});
}

void GameLoader::problemAt(const EntryPlace& at, const char* format, ...) {
    char text[MESSAGE_BYTES];
    va_list args;
    va_start(args, format);
    vsnprintf(text, sizeof text, format, args);
    va_end(args);
    sound = false;
    report->found(FileProblem{at.file, at.line, at.column, text});
}

const GameKeys::Key* GameLoader::keyOf(YamlTree::Id at, const GameKeys::Key& section) {
    const char* name = tree.name(at);
    const GameKeys::Key* key = GameKeys::find(section, name);
    if (key == nullptr) {
        unknown(at);
        return nullptr;
    }
    if (key->value == GameKeys::Value::NEWER) {
        problem(at, "%s needs a newer firmware", name);
        return nullptr;
    }
    return key;
}

void GameLoader::unknown(YamlTree::Id at) {
    problem(at, "key \"%s\" unknown", tree.name(at));
}

bool GameLoader::isSection(YamlTree::Id at) {
    if (tree.kind(at) == YamlTree::Kind::SECTION) {
        return true;
    }
    problem(at, "\"%s\": a section expected", tree.name(at));
    return false;
}

const char* GameLoader::keep(const char* text) {
    const size_t n = strlen(text) + 1;
    if (textUsed + n > TEXT_BYTES) {
        if (!textFull) {
            textFull = true;
            char message[MESSAGE_BYTES];
            snprintf(message, sizeof message, "more than %u bytes of names and lines",
                     unsigned(TEXT_BYTES));
            sound = false;
            report->found(FileProblem{file, 0, 0, message});
        }
        return "";
    }
    char* copy = rooms.text + textUsed;
    memcpy(copy, text, n);
    textUsed += n;
    return copy;
}

GameDefinition::Texts GameLoader::keepList(YamlTree::Id at) {
    GameDefinition& d = *definition;
    GameDefinition::Texts t{d.textCount, 0};
    if (tree.kind(at) == YamlTree::Kind::SECTION) {
        problem(at, "\"%s\": a value or a list expected", tree.name(at));
        return t;
    }
    const bool single = tree.kind(at) == YamlTree::Kind::VALUE;
    YamlTree::Id item = single ? at : tree.first(at);
    while (item != YamlTree::NONE) {
        const char* text = valueOf(item);
        if (text != nullptr) {
            if (d.textCount >= GameDefinition::TEXTS) {
                full("texts");
                return t;
            }
            d.texts[d.textCount++] = keep(text);
            t.count = uint16_t(t.count + 1);
        }
        item = single ? YamlTree::NONE : tree.next(item);
    }
    return t;
}

const char* GameLoader::valueOf(YamlTree::Id at) {
    if (tree.kind(at) != YamlTree::Kind::VALUE) {
        problem(at, "a value expected");
        return nullptr;
    }
    return tree.text(at);
}

bool GameLoader::whole(YamlTree::Id at, int64_t low, int64_t high, int64_t& out) {
    const char* text = valueOf(at);
    if (text == nullptr) {
        return false;
    }
    int64_t v = 0;
    if (!readWhole(text, strlen(text), v) || v < low || v > high) {
        problem(at, "\"%s\": a whole number from %lld to %lld expected", text,
                static_cast<long long>(low), static_cast<long long>(high));
        return false;
    }
    out = v;
    return true;
}

bool GameLoader::wholeOrLine(YamlTree::Id at, int64_t low, int64_t high, int64_t& out,
                             const char*& line) {
    line = nullptr;
    const char* text = valueOf(at);
    if (text == nullptr) {
        return false;
    }
    int64_t v = 0;
    if (!readWhole(text, strlen(text), v)) {
        // The interpreter compiles the expression and reports its mistakes.
        line = keep(text);
        return line != nullptr;
    }
    return whole(at, low, high, out);
}

bool GameLoader::duration(YamlTree::Id at, uint32_t& ms) {
    const char* text = valueOf(at);
    if (text == nullptr) {
        return false;
    }
    if (!readTime(text, ms)) {
        problem(at, "\"%s\": a time such as 1500ms, 20s or 2min expected", text);
        return false;
    }
    return true;
}

bool GameLoader::durationOrLine(YamlTree::Id at, uint32_t& ms, const char*& line) {
    line = nullptr;
    const char* text = valueOf(at);
    if (text == nullptr) {
        return false;
    }
    if (readTime(text, ms)) {
        return true;
    }
    // A text that reads as no time is an expression. The interpreter compiles it and reports its
    // mistakes.
    line = keep(text);
    return true;
}

void GameLoader::readAwardConditions(YamlTree::Id at, GameDefinition::Object& o) {
    GameDefinition& d = *definition;
    const uint16_t count =
        o.target > 0 && o.target <= AwardList::AWARDS_MAX ? uint16_t(o.target) : 0;
    // The conditions follow the awards in their order, nullptr where an award has none.
    o.conditions = GameDefinition::Texts{d.textCount, 0};
    for (uint16_t k = 0; k < count; ++k) {
        if (d.textCount >= GameDefinition::TEXTS) {
            full("texts");
            break;
        }
        d.texts[d.textCount++] = nullptr;
        o.conditions.count = uint16_t(o.conditions.count + 1);
    }
    for (YamlTree::Id c = tree.first(at); c != YamlTree::NONE; c = tree.next(c)) {
        const char* name = tree.name(c);
        int64_t award = -1;
        if (!readWhole(name, strlen(name), award) || award < 0 || award >= count) {
            problem(c, "awards \"%s\": \"%s\" is no award's number", o.name, name);
            continue;
        }
        const char* condition = valueOf(c);
        if (condition != nullptr && uint16_t(award) < o.conditions.count) {
            d.texts[o.conditions.first + award] = keep(condition);
        }
    }
}

bool GameLoader::flag(YamlTree::Id at, bool& out) {
    const char* text = valueOf(at);
    if (text == nullptr) {
        return false;
    }
    if (strcmp(text, "true") == 0 || strcmp(text, "false") == 0) {
        out = text[0] == 't';
        return true;
    }
    problem(at, "\"%s\": true or false expected", text);
    return false;
}

EntryPlace GameLoader::place(YamlTree::Id at) const {
    return EntryPlace{file, tree.line(at), tree.column(at)};
}

void GameLoader::full(const char* table) {
    if (definition->full == nullptr) {
        definition->full = table;
    }
}
