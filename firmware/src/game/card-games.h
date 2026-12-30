// The games on the card, each described by its game.yml. Every game of the card runs on one
// GameInterpreter that they share, so a game of the card costs the room of its id, its title and
// its first mistake. The interpreter is built anew from a game's files whenever another game of
// the card is checked or starts. A game's files are therefore read for its check before the game
// choice and again when it starts after another game of the card.
//
// Design: docs/firmware/game-files.md, Loading and checking.
#pragma once
#include "components/file-report.h"
#include "game/game.h"
#include "game/rules/interpreter/game-interpreter.h"
#include "game/rules/loader/game-loader.h"
#include <stddef.h>
#include <stdint.h>

class CardGames;

/// A game on the card, which runs on the interpreter its CardGames share.
class CardGame : public Game {
public:
    /// The longest id of a game, its end included.
    static constexpr size_t ID_BYTES = 32;   // a decision: as the host's ids
    /// The longest title the game choice shows, its end included.
    static constexpr size_t TITLE_BYTES = 48;   // a decision: two lines of a game's card
    /// The longest file name of the first mistake, its end included.
    static constexpr size_t FILE_BYTES = 48;   // a decision: modes/ and a long mode's name

    CardGame() = default;
    CardGame(const CardGame&) = delete;
    CardGame& operator=(const CardGame&) = delete;

    const char* id() const override { return gameId; }

    /// Gets the title its game.yml gives, or the id where the game was not read.
    const char* title() const override { return gameTitle; }

    uint8_t players() const override;
    uint8_t ballsNeeded() const override;
    uint8_t currentPlayer() const override;
    bool joinable() const override;
    bool addPlayer() override;
    const char* const* slideValues(size_t& count) const override;
    int64_t score(uint8_t player) const override;
    uint8_t champions() const override;
    const char* championTitle(uint8_t category) const override;
    int64_t championValue(uint8_t category, uint8_t player) const override;

    /// Reads the game's files and checks the game, once. A later call gives the first result.
    bool check(Machine& machine) override;

    const FileProblem* mistake() const override;
    /// Gets the settings the check found, also while another game of the card is bound.
    uint8_t settingCount() const override;
    bool setting(uint8_t i, GameSetting& out) const override;
    int32_t settingValue(uint8_t i) const override;
    bool changeSetting(uint8_t i, int32_t value) override;

    /// Reads the game's files where another game of the card ran since, then its settings.
    bool readSettings(const FileSystem& files, CardWait* wait) override;

    bool writeSettings(const FileSystem& files, CardWait* wait) override;
    /// Gets the options the check found, also while another game of the card is bound.
    uint8_t optionCount() const override;
    bool option(uint8_t i, GameOption& out) const override;
    bool choice(uint8_t option, uint8_t choice, GameChoice& out) const override;
    uint8_t pick(uint8_t option) const override;
    bool changePick(uint8_t option, uint8_t choice) override;
    ScoreKind scoreKind() const override;
    void scoresKey(char (&out)[SCORES_KEY_BYTES], bool defaults) const override;
    bool keepsScores(const char* key) const override;
    uint32_t time(uint8_t player) const override;
    bool showsCardLine(uint8_t line) const override;
    /// Gets the values readStats() read, none while another game of the card is bound.
    uint8_t statCount() const override;
    bool stat(uint8_t i, GameStat& out) const override;
    /// Reads the game's files where another game of the card ran since, then its statistics.
    bool readStats(const FileSystem& files, CardWait* wait) override;
    /// Reads the game's files where another game of the card ran since, then resets its
    /// statistics.
    bool resetStats(const FileSystem& files, CardWait* wait) override;
    /// Gets the rules of the interpreter while it is bound to the game.
    const GameDefinition* rules() const override;
    /// Gets the parts the check found, also while another game of the card is bound.
    MachineParts needs() const override { return needed; }
    uint8_t ballsEach() const override;
    /// Reads the game's files where another game of the card ran since, then its settings.
    bool readRules(const FileSystem& files, CardWait* wait) override;
    void seed(uint32_t value) override;

    /// Starts the game, after reading its files anew where another game of the card ran since.
    void start(Machine& machine) override;

    void play() override;
    void end() override;
    void stop() override;
    void event(const PinballEvent& e) override;
    void update(uint32_t now) override;
    bool done() const override;

private:
    friend class CardGames;

    /// Keeps the first mistake of the files and the check.
    class Mistakes : public FileReport {
    public:
        explicit Mistakes(CardGame& game) : game(game) {}
        void found(const FileProblem& p) override;
        uint16_t count = 0;

    private:
        CardGame& game;
    };

    /// Gets the interpreter while it runs this game, nullptr while it runs another.
    GameInterpreter* engine() const;

    CardGames* games = nullptr;
    char gameId[ID_BYTES] = {};
    char gameTitle[TITLE_BYTES] = {};
    bool checked = false;
    bool sound = false;     // the files read and the check passed
    uint8_t settings = 0;   // the settings the check found, kept for when another game is bound
    uint8_t options = 0;    // the options the check found, kept as the settings
    MachineParts needed;    // the parts the check found, kept as the settings
    FileProblem first = {};
    char firstFile[FILE_BYTES] = {};
    char firstText[GameInterpreter::MISTAKE_BYTES] = {};
    uint32_t nextSeed = 0;
    bool seeded = false;
};

class CardGames {
public:
    /// The most games of the card the host lists.
    static constexpr uint8_t GAMES = 8;   // a decision: as the game choice's cards

    /// The room of the interpreter the games share, which may lie in the PSRAM.
    struct Engine {
        alignas(GameInterpreter) uint8_t room[sizeof(GameInterpreter)];
    };

    /// Takes the machine, the loader and the interpreter's room, and reads nothing yet.
    ///
    /// @param machine  The components the games are checked against.
    /// @param loader   Reads the games' files. No other object uses it.
    /// @param engine   The interpreter's room, which no other object uses.
    CardGames(Machine& machine, GameLoader& loader, Engine& engine);

    CardGames(const CardGames&) = delete;
    CardGames& operator=(const CardGames&) = delete;

    /// Gets the game of the card in /games/<id>, read and checked on the first call for the id.
    ///
    /// @return  The game, broken or not, nullptr once GAMES games are listed or for an id longer
    ///          than CardGame::ID_BYTES.
    /// @note    The main loop, while no game of the card runs. It reads the card and waits for it.
    Game* offer(const char* id);

    /// Gets how many games offer() has listed.
    uint8_t count() const { return gameCount; }

    /// Gets a game offer() has listed, counted from 0, below count().
    Game* game(uint8_t i) { return &games[i]; }

private:
    friend class CardGame;

    /// Fills the interpreter's definition from a game's files.
    class Files : public GameSource {
    public:
        Files(GameLoader& loader, const char* id, FileReport& report)
            : loader(loader), id(id), report(report) {}
        void fill(GameDefinition& definition) override {
            read = loader.load(id, definition, report);
        }
        bool read = false;

    private:
        GameLoader& loader;
        const char* id;
        FileReport& report;
    };

    /// Builds the interpreter anew from a game's files, where it runs another game.
    ///
    /// @param read  Set to whether the files read without a mistake. A game the interpreter runs
    ///              already reads true.
    GameInterpreter& bind(CardGame& game, FileReport& report, bool& read);

    Machine& machine;
    GameLoader& loader;
    Engine& room;
    GameInterpreter* engine = nullptr;
    CardGame* bound = nullptr;   // the game the interpreter runs
    CardGame games[GAMES];
    uint8_t gameCount = 0;
};
