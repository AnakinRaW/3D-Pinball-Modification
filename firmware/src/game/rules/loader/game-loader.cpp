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
constexpr char MS_UNIT[] = "ms";      // game-files.md: a time in milliseconds
constexpr char S_UNIT[] = "s";        // game-files.md: a time in seconds
constexpr uint32_t MS_PER_S = 1000;   // the milliseconds of a second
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

/// Reads a time such as 1500ms, 20s or 1500, which counts milliseconds, up to the longest time a
/// key takes.
bool readTime(const char* text, uint32_t& ms) {
    const size_t length = strlen(text);
    int64_t number = 0;
    bool read = false;
    if (endsWith(text, MS_UNIT)) {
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
                       SlideFiles* slides, GameLights* lights)
    : files(files), rooms(rooms), wait(wait), slides(slides), lights(lights),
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
    readGame();
    readModes();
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
            if (text != nullptr && !readWhole(text, strlen(text), probe)) {
                d.ballsSetting = keep(text);
            } else if (whole(e, k->min, k->max, number)) {
                d.balls = uint8_t(number);
            }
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
                if (strcmp(key, "value") == 0) {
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
                    }
                } else if (strcmp(key, "times") == 0) {
                    const char* text = valueOf(k);
                    v.times = text != nullptr ? keep(text) : nullptr;
                } else {
                    unknown(k);
                }
            }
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
        GameDefinition::Object* o = object(RuleKind::SHOT, e, GameDefinition::GAME);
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
        GameDefinition::Object* o = object(RuleKind::GROUP, e, GameDefinition::GAME);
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
            duration(e, m.timeoutMs);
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
        } else {
            unknown(e);
        }
    }
}

void GameLoader::readLamps(YamlTree::Id at, uint8_t mode) {
    if (!isSection(at)) {
        return;
    }
    GameDefinition& d = *definition;
    for (YamlTree::Id e = tree.first(at); e != YamlTree::NONE; e = tree.next(e)) {
        const char* color = valueOf(e);
        uint8_t c = 0;
        if (color == nullptr) {
            continue;
        }
        if (!lookUp(color, LAMP_COLOR_NAMES, c)) {
            problem(e, "color \"%s\" unknown", color);
            continue;
        }
        if (d.lampCount >= GameDefinition::MODE_LAMPS) {
            full("mode lamps");
            return;
        }
        d.lamps[d.lampCount++] =
            GameDefinition::ModeLamp{mode, keep(tree.name(e)), LampColor(c), place(e)};
    }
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
            duration(e, o->ms);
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
                timeSeen = duration(k, o->ms);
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
                if (whole(k, is->min, is->max, number)) {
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
        bool windowSeen = false;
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
                windowSeen = duration(k, o->ms);
            } else if (strcmp(key, "ordered") == 0) {
                flag(k, o->flag);
            } else if (strcmp(key, "repeat") == 0) {
                flag(k, o->repeat);
            } else {
                unknown(k);
            }
        }
        if (!eventsSeen) {
            problem(e, "sequence \"%s\": events missing", o->name);
        }
        if (!windowSeen) {
            problem(e, "sequence \"%s\": within missing", o->name);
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
            } else {
                unknown(k);
            }
        }
        if (!countSeen) {
            problem(e, "awards \"%s\": count missing", o->name);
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
                seen = uint8_t(seen + (whole(k, is->min, is->max, o->from) ? 1 : 0));
            } else if (strcmp(key, "to") == 0) {
                seen = uint8_t(seen + (whole(k, is->min, is->max, o->to) ? 1 : 0));
            } else if (strcmp(key, "over") == 0) {
                seen = uint8_t(seen + (duration(k, o->ms) ? 1 : 0));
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

bool GameLoader::duration(YamlTree::Id at, uint32_t& ms) {
    const char* text = valueOf(at);
    if (text == nullptr) {
        return false;
    }
    if (!readTime(text, ms)) {
        problem(at, "\"%s\": a time such as 1500ms or 20s expected", text);
        return false;
    }
    return true;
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
