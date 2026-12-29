// Reads a game on the card, its game.yml and the files in its folder modes/, into a GameDefinition,
// so GameInterpreter runs it as it runs a game built in C++. The slides its modes name come from
// its folder slides/ through the slide files, and their light shows from its folder lights/. Each
// key of the files is checked as it is read, and each mistake goes to the report with the file, the
// line and the column. The names, the events and the lines are checked by GameInterpreter
// afterwards, as for a game in C++. What the definition keeps of the files stays in the loader's
// room until the next load.
//
// Design: docs/firmware/game-files.md.
#pragma once
#include "components/file-report.h"
#include "components/file-system.h"
#include "components/slide-files.h"
#include "components/yaml-tree.h"
#include "game/rules/interpreter/game-definition.h"
#include "game/rules/loader/game-keys.h"
#include "game/rules/loader/machine-shots.h"
#include <stddef.h>
#include <stdint.h>

class GameLights;

class GameLoader {
public:
    /// The entries of one file in the tree.
    static constexpr uint16_t TREE_ENTRIES = 1024;   // a decision: as a slide file's
    /// The names and values of one file in the tree.
    static constexpr size_t TREE_TEXT_BYTES = 16384;
    /// The largest file of a game.
    static constexpr size_t FILE_BYTES = 16384;   // a decision: as a slide file on the card
    /// What one game keeps of its files: its names, events, lines and the names of its files.
    static constexpr size_t TEXT_BYTES = 49152;   // a decision: about 1200 lines of 40 characters
    /// One page of the listing of a game's modes/.
    static constexpr size_t LISTING_BYTES = 1024;
    /// The file at the top of a game's folder.
    static constexpr const char* GAME_FILE = "game.yml";   // game-files.md: a game on the card
    /// The format of the game files this firmware reads.
    static constexpr int64_t FORMAT = GameKeys::FORMAT;

    /// The rooms the loader reads into, which may lie in the PSRAM.
    struct Rooms {
        YamlTree::Entry* entries;   // TREE_ENTRIES
        char* treeText;             // TREE_TEXT_BYTES
        char* file;                 // FILE_BYTES
        char* text;                 // TEXT_BYTES
    };

    /// Takes the card and the rooms, and reads nothing yet.
    ///
    /// @param files  The file system the game's files come from.
    /// @param rooms  The rooms, which stay in place and which no other object uses.
    /// @param wait    Runs while a file waits for the card. Without it, each read waits as
    ///                FileRequest::wait() does.
    /// @param slides  Reads the slides the modes name. Without it, a mode finds only the slides
    ///                the firmware carries for the game's id.
    /// @param lights  Takes the light shows the modes name. Without it, a mode that names a light
    ///                show finds none.
    /// @param shots   The shots and the shot groups the machine offers every game, read at each
    ///                load. Without it, a game holds only the shots its game.yml declares.
    GameLoader(const FileSystem& files, const Rooms& rooms, CardWait* wait = nullptr,
               SlideFiles* slides = nullptr, GameLights* lights = nullptr,
               const MachineShots* shots = nullptr);

    GameLoader(const GameLoader&) = delete;
    GameLoader& operator=(const GameLoader&) = delete;

    /// Reads the game in /games/<id> into a definition, in place of what it held.
    ///
    /// game.yml holds format, version, title, players, balls, needs, variables, champions, intro,
    /// post_game, shots, groups, combos, settings, goal, high_scores, options and card. The
    /// definition holds the machine's shots and groups as well. A shot of game.yml with the name
    /// of one of the machine's overrides the keys it names, and a group of game.yml with the name
    /// of one of the machine's takes its place. Each file
    /// modes/<name>.yml holds the mode <name>. A key the firmware does not read, a value of the
    /// wrong kind, a game without game.yml or its title, a format other than FORMAT and a file
    /// larger than FILE_BYTES are mistakes. A file in modes/ whose name does not end in .yml is
    /// passed over. The slides the modes name are read through SlideFiles::readGame(), in place of
    /// the slides of the game read before. Each mode's light show is read from lights/ into a
    /// player of GameLights, in place of the light shows of the game read before. A light show the
    /// card lacks stays unread. A light show with a mistake and the light shows past
    /// GameLights::SHOWS are mistakes.
    ///
    /// @param id          The game's folder, such as "star-hunt".
    /// @param definition  Takes the game. It points into the loader's room until the next load.
    /// @param report      Takes every mistake, with the file inside the game's folder.
    /// @return            False where a file held a mistake.
    /// @note              It waits for the card, so the main loop calls it only at the start and
    ///                    when the host switches games. libyaml takes its buffers from the heap
    ///                    during the call.
    bool load(const char* id, GameDefinition& definition, FileReport& report);

    /// Gets the title game.yml gave in the last load, the empty text for none.
    const char* title() const { return gameTitle; }

private:
    static constexpr size_t PATH_BYTES = 96;   // a decision: a file's path on the card
    static constexpr size_t MESSAGE_BYTES = 128;

    /// Hands the tree's problems on to the report as mistakes of the file being read.
    class TreeReport : public YamlTree::Report {
    public:
        explicit TreeReport(GameLoader& loader) : loader(loader) {}
        void found(const YamlTree::Problem& p) override;

    private:
        GameLoader& loader;
    };

    /// Reads a file of the game into the tree.
    ///
    /// @param path     The file inside the game's folder, such as "modes/jackpot.yml".
    /// @param missing  Set where the card holds no such file.
    /// @return         False where the file is missing, unreadable, too large or broken.
    bool readFile(const char* path, YamlTree::Names names, bool& missing);

    /// Waits for a request of the card to end.
    bool finish(FileRequest& r);

    /// Reads the modes from the files the listing of modes/ names.
    void readModes();
    void readSlides();
    void readLights();

    /// Puts the machine's shots and groups into the definition, before game.yml overrides them.
    void addMachineShots();
    /// Gets the shot or the group of the machine's of a name, nullptr for none.
    GameDefinition::Object* machineObject(RuleKind kind, const char* name);

    // The entries of game.yml.
    void readGame();
    void readNeeds(YamlTree::Id at);
    void readVariables(YamlTree::Id at);
    void readChampions(YamlTree::Id at);
    void readPhase(YamlTree::Id at, GameDefinition::Phase& phase);
    void readShots(YamlTree::Id at);
    void readGroups(YamlTree::Id at);
    void readCombos(YamlTree::Id at);
    void readSettings(YamlTree::Id at);
    void readOptions(YamlTree::Id at);
    /// Reads the choices of an option, @p at its key choices.
    void readOptionChoices(YamlTree::Id at, GameDefinition::Option& option);
    /// Reads the start values of a choice, @p at its key set.
    void readPresets(YamlTree::Id at, GameDefinition::Choice& choice);
    void readGoal(YamlTree::Id at, GameDefinition::Goal& goal);
    /// Reads the name of a list of high scores.
    bool readScores(YamlTree::Id at, GameDefinition::Scores& out);
    /// Reads scores: shared.
    bool readShared(YamlTree::Id at);
    void readCard(YamlTree::Id at);
    /// Checks the shots and the mode the rule card's lines name, once the modes are read.
    void checkCard();
    /// Checks a mode's steps against the shots and the objects, once every mode is read.
    void checkSteps(YamlTree::Id at, uint8_t mode);
    /// Reads the file of each mode with steps once more and checks its steps, once every mode
    /// has its objects.
    void checkModeSteps();
    /// Checks the figures in braces of a step's or a card line's text, such as {hits.target}.
    void checkFigures(const EntryPlace& at, const char* text, uint8_t mode);
    /// Gets whether a name is a shot or a group of the game.
    bool isShot(const char* name) const;
    /// Gets an object of a mode or of the game by its name, nullptr where there is none.
    const GameDefinition::Object* objectNamed(const char* name, size_t length, uint8_t mode) const;
    /// Checks that an entry holds a value or a list of values, and keeps none of them.
    void checkTexts(YamlTree::Id at);
    void readChoices(YamlTree::Id at, uint8_t mode);

    // The entries of a mode's file.
    void readMode(const char* name);
    void readLamps(YamlTree::Id at, uint8_t mode);
    /// Reads one entry of a lamp, @p name, a color or a section.
    void readLamp(YamlTree::Id at, const char* name, uint8_t mode);
    void readTimers(YamlTree::Id at, uint8_t mode);
    void readCounters(YamlTree::Id at, RuleKind kind, uint8_t mode);
    void readSequences(YamlTree::Id at, uint8_t mode);
    void readAwards(YamlTree::Id at, uint8_t mode);
    void readHurries(YamlTree::Id at, uint8_t mode);
    void readHandlers(YamlTree::Id at, uint8_t mode);

    /// Adds the handlers of one event: one for its lines at once, and one for each delay.
    void readHandler(YamlTree::Id at, const char* event, uint8_t mode);

    /// Adds a handler of a mode for an event's lines, from a value or a list of values. The
    /// sections of a list hold the lines for later and are passed over.
    void addHandler(YamlTree::Id lines, const char* event, uint8_t mode, bool take,
                    uint32_t afterMs, YamlTree::Id at);

    /// Takes the next object of a kind with the entry's name, nullptr where the table is full.
    GameDefinition::Object* object(RuleKind kind, YamlTree::Id at, uint8_t mode);

    /// Reports a mistake at an entry of the file being read.
    void problem(YamlTree::Id at, const char* format, ...) __attribute__((format(printf, 3, 4)));
    /// Reports a mistake at an entry's place.
    void problemAt(const EntryPlace& at, const char* format, ...)
        __attribute__((format(printf, 3, 4)));

    /// Reports a key the entry does not take.
    void unknown(YamlTree::Id at);

    /// Gets the key of a section an entry of the tree names, and reports a name the section lacks
    /// and a key a newer firmware reads.
    ///
    /// @return  nullptr where the entry is no key this firmware reads.
    const GameKeys::Key* keyOf(YamlTree::Id at, const GameKeys::Key& section);

    /// Gets whether an entry holds a section, and reports it where it does not.
    bool isSection(YamlTree::Id at);

    /// Copies a text into the loader's room.
    ///
    /// @return  The copy, the empty text once the room is full, which is reported once.
    const char* keep(const char* text);

    /// Copies a value or a list of values into the definition's texts.
    ///
    /// @return  The list, empty where @p at holds neither, which is reported.
    GameDefinition::Texts keepList(YamlTree::Id at);

    /// Gets a value's text, reporting a section or a list in its place.
    const char* valueOf(YamlTree::Id at);

    /// Reads a whole number within a range.
    bool whole(YamlTree::Id at, int64_t low, int64_t high, int64_t& out);

    /// Reads a whole number within a range, or keeps an expression in its place.
    ///
    /// @param line  Takes the expression, nullptr where a number stands.
    bool wholeOrLine(YamlTree::Id at, int64_t low, int64_t high, int64_t& out, const char*& line);

    /// Reads a time such as 1500ms, 20s or 1500, which counts milliseconds.
    bool duration(YamlTree::Id at, uint32_t& ms);

    /// Reads a time as duration() does, or keeps an expression of milliseconds in its place.
    ///
    /// @param line  Takes the expression, nullptr where a time stands.
    bool durationOrLine(YamlTree::Id at, uint32_t& ms, const char*& line);

    /// Reads the conditions of an award list's awards, by the awards' numbers.
    void readAwardConditions(YamlTree::Id at, GameDefinition::Object& o);

    /// Reads true or false.
    bool flag(YamlTree::Id at, bool& out);

    /// Gets a place in the file being read.
    EntryPlace place(YamlTree::Id at) const;

    /// Notes the first table found full.
    void full(const char* table);

    const FileSystem& files;
    Rooms rooms;
    CardWait* wait;
    SlideFiles* slides;
    GameLights* lights;
    const MachineShots* machineShots;
    YamlTree tree;
    TreeReport treeReport{*this};
    GameDefinition* definition = nullptr;
    FileReport* report = nullptr;
    const char* gameId = "";
    const char* file = "";   // the file being read, inside the game's folder
    const char* gameTitle = "";
    size_t textUsed = 0;
    bool textFull = false;
    bool sound = true;                          // no mistake so far
    bool stepped[GameDefinition::MODES] = {};   // the modes whose file holds steps
    char listing[LISTING_BYTES] = {};
};
