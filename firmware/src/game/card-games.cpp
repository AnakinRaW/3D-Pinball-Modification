#include "game/card-games.h"
#include "logging/debug-log.h"
#include "logging/logger.h"
#include <new>
#include <string.h>

namespace {

/// Copies a text, cut to fit its room.
void copy(char* to, size_t room, const char* from) {
    const size_t length = strnlen(from, room - 1);
    memcpy(to, from, length);
    to[length] = '\0';
}

/// Takes the mistakes of a game whose first mistake is kept already.
struct Quiet : FileReport {
    void found(const FileProblem& p) override { (void)p; }
};

}   // namespace

void CardGame::Mistakes::found(const FileProblem& p) {
    if (count == 0) {
        copy(game.firstFile, sizeof game.firstFile, p.file);
        copy(game.firstText, sizeof game.firstText, p.text);
        game.first = FileProblem{game.firstFile, p.line, p.column, game.firstText};
    }
    count = uint16_t(count + 1);
}

GameInterpreter* CardGame::engine() const {
    return games != nullptr && games->bound == this ? games->engine : nullptr;
}

uint8_t CardGame::players() const {
    const GameInterpreter* e = engine();
    return e != nullptr ? e->players() : 1;
}

uint8_t CardGame::ballsNeeded() const {
    const GameInterpreter* e = engine();
    return e != nullptr ? e->ballsNeeded() : 1;
}

uint8_t CardGame::currentPlayer() const {
    const GameInterpreter* e = engine();
    return e != nullptr ? e->currentPlayer() : 0;
}

bool CardGame::joinable() const {
    const GameInterpreter* e = engine();
    return e != nullptr && e->joinable();
}

bool CardGame::addPlayer() {
    GameInterpreter* e = engine();
    return e != nullptr && e->addPlayer();
}

const char* const* CardGame::slideValues(size_t& count) const {
    const GameInterpreter* e = engine();
    if (e == nullptr) {
        count = 0;
        return nullptr;
    }
    return e->slideValues(count);
}

int64_t CardGame::score(uint8_t player) const {
    const GameInterpreter* e = engine();
    return e != nullptr ? e->score(player) : 0;
}

uint8_t CardGame::champions() const {
    const GameInterpreter* e = engine();
    return e != nullptr ? e->champions() : 0;
}

const char* CardGame::championTitle(uint8_t category) const {
    const GameInterpreter* e = engine();
    return e != nullptr ? e->championTitle(category) : "";
}

int64_t CardGame::championValue(uint8_t category, uint8_t player) const {
    const GameInterpreter* e = engine();
    return e != nullptr ? e->championValue(category, player) : 0;
}

bool CardGame::check(Machine& machine) {
    if (checked) {
        return sound;
    }
    checked = true;
    Mistakes mistakes(*this);
    bool read = false;
    GameInterpreter& e = games->bind(*this, mistakes, read);
    if (games->loader.title()[0] != '\0') {
        copy(gameTitle, sizeof gameTitle, games->loader.title());
    }
    // A game whose files hold a mistake is not checked further, since the check would report what
    // the files left out.
    sound = read && e.check(machine, mistakes);
    settings = sound ? e.settingCount() : 0;
    options = sound ? e.optionCount() : 0;
    needed = sound ? e.needs() : MachineParts{};
    if (!sound) {
        logWarning("game", "%s: %u mistakes, the first %s:%u:%u: %s", gameId,
                   unsigned(mistakes.count), first.file, unsigned(first.line),
                   unsigned(first.column), first.text);
    }
    return sound;
}

const FileProblem* CardGame::mistake() const {
    return checked && !sound ? &first : nullptr;
}

uint8_t CardGame::settingCount() const {
    return settings;
}

bool CardGame::setting(uint8_t i, GameSetting& out) const {
    const GameInterpreter* e = engine();
    return e != nullptr && e->setting(i, out);
}

int32_t CardGame::settingValue(uint8_t i) const {
    const GameInterpreter* e = engine();
    return e != nullptr ? e->settingValue(i) : 0;
}

bool CardGame::changeSetting(uint8_t i, int32_t value) {
    GameInterpreter* e = engine();
    return e != nullptr && e->changeSetting(i, value);
}

bool CardGame::readSettings(const FileSystem& files, CardWait* wait) {
    Quiet quiet;
    bool read = false;
    GameInterpreter& e = games->bind(*this, quiet, read);
    // A game bound anew is checked anew, which gives its settings their defaults.
    return read && e.check(games->machine) && e.readSettings(files, wait);
}

bool CardGame::writeSettings(const FileSystem& files, CardWait* wait) {
    GameInterpreter* e = engine();
    return e != nullptr && e->writeSettings(files, wait);
}

uint8_t CardGame::optionCount() const {
    return options;
}

bool CardGame::option(uint8_t i, GameOption& out) const {
    const GameInterpreter* e = engine();
    return e != nullptr && e->option(i, out);
}

bool CardGame::choice(uint8_t option, uint8_t choice, GameChoice& out) const {
    const GameInterpreter* e = engine();
    return e != nullptr && e->choice(option, choice, out);
}

uint8_t CardGame::pick(uint8_t option) const {
    const GameInterpreter* e = engine();
    return e != nullptr ? e->pick(option) : 0;
}

bool CardGame::changePick(uint8_t option, uint8_t choice) {
    GameInterpreter* e = engine();
    return e != nullptr && e->changePick(option, choice);
}

ScoreKind CardGame::scoreKind() const {
    const GameInterpreter* e = engine();
    return e != nullptr ? e->scoreKind() : ScoreKind::SCORE;
}

void CardGame::scoresKey(char (&out)[SCORES_KEY_BYTES], bool defaults) const {
    const GameInterpreter* e = engine();
    if (e != nullptr) {
        e->scoresKey(out, defaults);
    } else {
        out[0] = '\0';
    }
}

bool CardGame::keepsScores(const char* key) const {
    const GameInterpreter* e = engine();
    return e != nullptr ? e->keepsScores(key) : key[0] == '\0';
}

uint32_t CardGame::time(uint8_t player) const {
    const GameInterpreter* e = engine();
    return e != nullptr ? e->time(player) : NO_TIME;
}

bool CardGame::showsCardLine(uint8_t line) const {
    const GameInterpreter* e = engine();
    return e == nullptr || e->showsCardLine(line);
}

uint8_t CardGame::statCount() const {
    const GameInterpreter* e = engine();
    return e != nullptr ? e->statCount() : 0;
}

bool CardGame::stat(uint8_t i, GameStat& out) const {
    const GameInterpreter* e = engine();
    return e != nullptr && e->stat(i, out);
}

bool CardGame::readStats(const FileSystem& files, CardWait* wait) {
    Quiet quiet;
    bool read = false;
    GameInterpreter& e = games->bind(*this, quiet, read);
    return read && e.check(games->machine) && e.readStats(files, wait);
}

bool CardGame::resetStats(const FileSystem& files, CardWait* wait) {
    Quiet quiet;
    bool read = false;
    GameInterpreter& e = games->bind(*this, quiet, read);
    return read && e.check(games->machine) && e.resetStats(files, wait);
}

const GameDefinition* CardGame::rules() const {
    const GameInterpreter* e = engine();
    return e != nullptr ? e->rules() : nullptr;
}

uint8_t CardGame::ballsEach() const {
    const GameInterpreter* e = engine();
    return e != nullptr ? e->ballsEach() : 0;
}

bool CardGame::readRules(const FileSystem& files, CardWait* wait) {
    Quiet quiet;
    bool read = false;
    GameInterpreter& e = games->bind(*this, quiet, read);
    // A card that cannot read the settings leaves their defaults, which the card shows.
    const bool sound = read && e.check(games->machine);
    if (sound) {
        e.readRules(files, wait);
    }
    return sound;
}

void CardGame::seed(uint32_t value) {
    nextSeed = value;
    seeded = true;
}

void CardGame::start(Machine& machine) {
    Quiet quiet;
    bool read = false;
    GameInterpreter& e = games->bind(*this, quiet, read);
    if (!read) {
        DEBUG_LOG("CardGame::start: %s no longer reads\n", gameId);
    }
    if (seeded) {
        e.seed(nextSeed);
        seeded = false;
    }
    e.start(machine);
}

void CardGame::play() {
    if (GameInterpreter* e = engine()) {
        e->play();
    }
}

void CardGame::end() {
    if (GameInterpreter* e = engine()) {
        e->end();
    }
}

void CardGame::stop() {
    if (GameInterpreter* e = engine()) {
        e->stop();
    }
}

void CardGame::event(const PinballEvent& ev) {
    if (GameInterpreter* e = engine()) {
        e->event(ev);
    }
}

void CardGame::update(uint32_t now) {
    if (GameInterpreter* e = engine()) {
        e->update(now);
    }
}

bool CardGame::done() const {
    const GameInterpreter* e = engine();
    return e == nullptr || e->done();
}

CardGames::CardGames(Machine& machine, GameLoader& loader, Engine& engine)
    : machine(machine), loader(loader), room(engine) {}

Game* CardGames::offer(const char* id) {
    for (uint8_t i = 0; i < gameCount; ++i) {
        if (strcmp(games[i].gameId, id) == 0) {
            return &games[i];
        }
    }
    if (gameCount >= GAMES || strlen(id) >= CardGame::ID_BYTES) {
        DEBUG_LOG("CardGames::offer: %s left out\n", id);
        return nullptr;
    }
    CardGame& g = games[gameCount++];
    g.games = this;
    copy(g.gameId, sizeof g.gameId, id);
    copy(g.gameTitle, sizeof g.gameTitle, id);
    g.check(machine);
    return &g;
}

GameInterpreter& CardGames::bind(CardGame& game, FileReport& report, bool& read) {
    if (bound == &game && engine != nullptr) {
        read = true;
        return *engine;
    }
    if (engine != nullptr) {
        engine->stop();
        engine->~GameInterpreter();
    }
    Files files(loader, game.gameId, report);
    engine = new (room.room) GameInterpreter(game.gameId, game.gameTitle, files);
    bound = &game;
    read = files.read;
    return *engine;
}
