#include "host/post-game-pages.h"
#include "game/card-games.h"
#include "game/rules/interpreter/game-definition.h"
#include "host/file-system-access.h"
#include "logging/debug-log.h"
#include "logging/logger.h"
#include <Arduino.h>
#include <ctype.h>
#include <stdio.h>
#include <string.h>

constexpr char GAMES_DIRECTORY[] = "/games";            // file-system.md: a game's directory
constexpr char HIGH_SCORES_FILE[] = "highscores.yml";   // game-abstraction.md: a game's list
constexpr char NAMES_FILE[] = "/names.yml";             // the names the players entered
constexpr uint32_t MS_PER_S = 1000;
constexpr int64_t NO_TIME_ENTRY = -1;   // a player without a time, which a list of times skips
static_assert(HighScoreList::LISTS >= GameDefinition::SCORE_LISTS, "the file holds every list");
static_assert(HighScoreList::PLACES == HighScoresView::PLACES, "the page shows the whole list");
static_assert(HighScoreList::CATEGORIES == HighScoresView::RECORDS, "the page shows every record");
static_assert(HighScoreList::PLAYERS == GameOverView::PLAYERS_MAX, "Game over shows every player");
static_assert(KnownNames::CHOICES == ChooseNameView::NAMES_MAX, "the page shows every choice");
static_assert(NAME_LETTERS == NameView::LETTERS_MAX, "the keyboard types a whole name");

namespace {

// A game's highscores.yml takes more room than RAM2 can spare, and its read waits for the card
// anyway.
EXTMEM char scoresText[PostGamePages::SCORES_BYTES];

/// The keys of a game's lists, as the game gives them.
class SetupKeys final : public ScoreKeys {
public:
    explicit SetupKeys(const Game& game) : game(game) { game.scoresKey(start, true); }

    bool keeps(const char* key) const override { return game.keepsScores(key); }

    const char* first() const override { return start; }

private:
    const Game& game;
    char start[Game::SCORES_KEY_BYTES] = {};
};

}   // namespace

PostGamePages::PostGamePages(GameHost& host, FileSystem& files, const FaultSource& card,
                             Leave leave, void* context)
    : host(host), files(files), card(card), leave(leave), context(context) {}

void PostGamePages::begin(lv_obj_t* layerIn, lv_obj_t* aboveIn) {
    layer = layerIn;
    above = aboveIn;
}

void PostGamePages::loadSaved(Game* const* games, size_t count) {
    savedGames = games;
    savedCount = uint8_t(count < MAX_GAMES ? count : MAX_GAMES);
    for (uint8_t i = 0; i < savedCount; ++i) {
        char key[HighScoreList::KEY_BYTES];
        games[i]->scoresKey(key, false);
        lists[i].clear(games[i]->scoreKind(), key);
    }
    if (card.failed().parts != 0) {
        return;
    }
    // A missing file reads as empty and counts as read, so its first write creates it.
    size_t n = 0;
    namesKnown = readWhole(NAMES_FILE, namesText, sizeof namesText, n) &&
                 taken(NAMES_FILE, n == 0 ? FileRead::READ : names.read(namesText, n));
    for (uint8_t i = 0; i < savedCount; ++i) {
        char path[FILE_PATH_BYTES];
        snprintf(path, sizeof path, "%s/%s/%s", GAMES_DIRECTORY, games[i]->id(), HIGH_SCORES_FILE);
        listKnown[i] = readList(*games[i], path, lists[i]);
    }
}

bool PostGamePages::readList(const Game& game, const char* path, HighScoreList& out) {
    size_t n = 0;
    return readWhole(path, scoresText, sizeof scoresText, n) &&
           taken(path, n == 0 ? FileRead::READ : out.read(scoresText, n, SetupKeys(game)));
}

int64_t PostGamePages::bestOf(const Game& game) const {
    for (uint8_t k = 0; k < savedCount; ++k) {
        if (savedGames[k] == &game) {
            return lists[k].best();
        }
    }
    return 0;
}

bool PostGamePages::scoresOf(const Game& game, HighScoreList& out) {
    char key[HighScoreList::KEY_BYTES];
    game.scoresKey(key, false);
    const ScoreKind kind = game.scoreKind();
    if (kind == ScoreKind::NONE) {
        out.clear(kind, key);
        return true;
    }
    return scoresOf(game, key, kind == ScoreKind::TIME, out);
}

bool PostGamePages::scoresOf(const Game& game, const char* key, bool time, HighScoreList& out) {
    for (uint8_t k = 0; k < savedCount; ++k) {
        if (savedGames[k] == &game && strcmp(lists[k].key(), key) == 0 &&
            lists[k].byTime() == time) {
            out = lists[k];
            return true;
        }
    }
    if (strcmp(scoresId, game.id()) == 0 && strcmp(scores.key(), key) == 0 &&
        scores.byTime() == time) {
        out = scores;
        return true;
    }
    out.clear(time ? ScoreKind::TIME : ScoreKind::SCORE, key);
    if (card.failed().parts != 0) {
        return true;
    }
    char path[FILE_PATH_BYTES];
    snprintf(path, sizeof path, "%s/%s/%s", GAMES_DIRECTORY, game.id(), HIGH_SCORES_FILE);
    return readList(game, path, out);
}

uint8_t PostGamePages::listsOf(const Game& game, HighScoreList::Listed* out, uint8_t room) {
    if (card.failed().parts != 0) {
        return 0;
    }
    char path[FILE_PATH_BYTES];
    snprintf(path, sizeof path, "%s/%s/%s", GAMES_DIRECTORY, game.id(), HIGH_SCORES_FILE);
    size_t n = 0;
    if (!readWhole(path, scoresText, sizeof scoresText, n) || n == 0) {
        return 0;
    }
    return HighScoreList::listsIn(scoresText, n, SetupKeys(game), out, room);
}

bool PostGamePages::resetScores(const Game& game) {
    for (uint8_t k = 0; k < savedCount; ++k) {
        if (savedGames[k] == &game) {
            lists[k].clear();
        }
    }
    if (strcmp(scoresId, game.id()) == 0) {
        scores.clear();
    }
    if (card.failed().parts != 0) {
        return true;
    }
    char path[FILE_PATH_BYTES];
    snprintf(path, sizeof path, "%s/%s/%s", GAMES_DIRECTORY, game.id(), HIGH_SCORES_FILE);
    FileRequest r;
    const FileWriter file = FileSystemAccess::openFull(files, path);
    file.remove(r);
    if (r.wait()) {
        return true;
    }
    // The removal fails for a missing file as well, which a read tells apart: it finds no bytes.
    file.read(0, scoresText, 1, r);
    if (r.wait() && r.fileSize() == 0) {
        return true;
    }
    logWarning("host", "%s cannot be removed, so the high scores return at the next start", path);
    return false;
}

bool PostGamePages::readWhole(const char* path, char* text, size_t room, size_t& bytes) {
    FileRequest r;
    FileSystemAccess::openFull(files, path).read(0, text, room, r);
    if (!r.wait() || r.fileSize() > room) {
        logWarning("host", "%s cannot be read whole, so it stays as it is", path);
        return false;
    }
    bytes = r.bytes();
    return true;
}

bool PostGamePages::taken(const char* path, FileRead result) {
    if (result == FileRead::NO_HEAP) {
        logWarning("host", "the heap has no room to read %s, so it stays as it is", path);
    } else if (result == FileRead::BROKEN) {
        logWarning("host", "%s is broken, so it stays as it is", path);
    }
    return result == FileRead::READ;
}

void PostGamePages::loadScores(const Game& game) {
    char key[HighScoreList::KEY_BYTES];
    game.scoresKey(key, false);
    const ScoreKind kind = game.scoreKind();
    if (strcmp(scoresId, game.id()) == 0 && strcmp(scores.key(), key) == 0 && scoresKind == kind) {
        return;
    }
    snprintf(scoresId, sizeof scoresId, "%s", game.id());
    snprintf(scoresPath, sizeof scoresPath, "%s/%s/%s", GAMES_DIRECTORY, game.id(),
             HIGH_SCORES_FILE);
    scoresKind = kind;
    listIndex = MAX_GAMES;
    for (uint8_t i = 0; i < savedCount; ++i) {
        if (savedGames[i] == &game) {
            listIndex = i;
        }
    }
    if (listIndex < MAX_GAMES && strcmp(lists[listIndex].key(), key) == 0 &&
        lists[listIndex].byTime() == (kind == ScoreKind::TIME)) {
        scores = lists[listIndex];
        scoresKnown = listKnown[listIndex];
        return;
    }
    scores.clear(kind, key);
    scoresKnown =
        card.failed().parts == 0 && kind != ScoreKind::NONE && readList(game, scoresPath, scores);
    // A game the pages keep in memory keeps the list of its picked setup.
    if (listIndex < MAX_GAMES) {
        lists[listIndex] = scores;
        listKnown[listIndex] = scoresKnown;
    }
}

void PostGamePages::shown(HostStage stage) {
    if (above != nullptr) {
        lv_obj_move_foreground(above);
    }
    step = stage;
    stepMs = millis();
}

void PostGamePages::start() {
    ended = nullptr;
    for (size_t i = 0; i < host.allGameCount(); ++i) {
        if (host.allGames()[i] == host.game()) {
            ended = host.allGames()[i];
        }
    }
    CardGames* card = host.cardGames();
    for (uint8_t i = 0; card != nullptr && i < card->count(); ++i) {
        if (card->game(i) == host.game()) {
            ended = card->game(i);
        }
    }
    if (ended == nullptr) {
        DEBUG_LOG("PostGamePages::start: the game that ended is none of the host's\n");
        return;
    }
    // The picks may have changed since the launch, so the list is the one of the setup played.
    loadScores(*ended);
    const uint8_t n = ended->players();
    players = n < HighScoreList::PLAYERS ? n : HighScoreList::PLAYERS;
    GameOverView::Player results[HighScoreList::PLAYERS];
    int64_t values[HighScoreList::PLAYERS] = {};
    for (uint8_t p = 0; p < players; ++p) {
        endScores[p] = ended->score(p);
        const uint32_t t = ended->time(p);
        endTimes[p] = t;
        values[p] = scoresKind != ScoreKind::TIME ? endScores[p]
                    : t == Game::NO_TIME          ? NO_TIME_ENTRY
                                                  : int64_t(t);
    }
    memset(places, 0, sizeof places);
    if (scoresKind != ScoreKind::NONE) {
        scores.enter(values, players, places);
    }
    for (uint8_t c = 0; scoresKind == ScoreKind::SCORE && c < ended->champions(); ++c) {
        int64_t values[HighScoreList::PLAYERS] = {};
        for (uint8_t p = 0; p < players; ++p) {
            values[p] = ended->championValue(c, p);
        }
        scores.enterChampion(ended->championTitle(c), values, players);
    }
    for (uint8_t p = 0; p < players; ++p) {
        const uint32_t t = scoresKind == ScoreKind::TIME ? endTimes[p] : GameOverView::NO_TIME;
        results[p] = {endScores[p] > 0 ? endScores[p] : 0, places[p], t};
    }
    setupTexts::listName(*ended, scores.key(), listText);
    GameOverView::Result result;
    result.players = results;
    result.count = players;
    result.times = scoresKind == ScoreKind::TIME;
    result.kept = scoresKind != ScoreKind::NONE;
    result.list = listText;
    result.seconds = PLAY_AGAIN_S;
    secondsShown = PLAY_AGAIN_S;
    logInfo("host", "%s is over", ended->id());
    gameOver.build(layer, result, overPressed, this);
    asking = 0;
    for (char* g : given) {
        g[0] = '\0';
    }
    leading = true;
    shown(HostStage::GAME_OVER);
}

void PostGamePages::update() {
    if (!leading) {
        return;
    }
    const uint32_t elapsed = millis() - stepMs;
    switch (step) {
    case HostStage::GAME_OVER:
        if (scoresKind == ScoreKind::NONE) {
            countDown(elapsed);
        } else if (elapsed >= GAME_OVER_MS) {
            goOn();
        }
        return;
    case HostStage::CHOOSING:
    case HostStage::NAMING:
        if (elapsed >= NAME_IDLE_MS) {
            logInfo("host", "player %u gave no name", unsigned(asking + 1));
            skipName();
        }
        return;
    case HostStage::SAVING:
        if (host.phase() != GameHost::Phase::POST_GAME || host.game()->done()) {
            showHighScores();
        }
        return;
    case HostStage::HIGH_SCORES:
        countDown(elapsed);
        return;
    default:
        return;
    }
}

void PostGamePages::countDown(uint32_t elapsed) {
    if (elapsed >= PLAY_AGAIN_S * MS_PER_S) {
        afterScores(true);
        return;
    }
    const auto left = uint8_t(PLAY_AGAIN_S - elapsed / MS_PER_S);
    if (left != secondsShown) {
        secondsShown = left;
        scoresPage.setCountdown(left);
        gameOver.setCountdown(left);
    }
}

void PostGamePages::close() {
    gameOver.close();
    choosePage.close();
    namePage.close();
    scoresPage.close();
    leading = false;
}

void PostGamePages::goOn() {
    if (!leading || step != HostStage::GAME_OVER || scoresKind == ScoreKind::NONE) {
        return;
    }
    gameOver.close();
    askName();
}

void PostGamePages::askName() {
    // A setup that keeps no list asks for no names.
    if (asking >= players || scoresKind == ScoreKind::NONE) {
        finishNames();
        return;
    }
    const NameFor who = asked();
    bool lit = false;
    choiceCount = names.choices(asking, choices, lit);
    // A name an earlier player of this game took is no choice for the next. The first name keeps
    // its light only where it stays.
    lit = lit && choiceCount > 0 && !takenBefore(choices[0]);
    uint8_t kept = 0;
    for (uint8_t i = 0; i < choiceCount; ++i) {
        if (!takenBefore(choices[i])) {
            choices[kept++] = choices[i];
        }
    }
    choiceCount = kept;
    // Without a known name the keyboard shows at once.
    if (choiceCount == 0) {
        namePage.build(layer, who, namePressed, this);
        shown(HostStage::NAMING);
    } else {
        choosePage.build(layer, who, choices, choiceCount, lit, choosePressed, this);
        shown(HostStage::CHOOSING);
    }
}

NameFor PostGamePages::asked() const {
    NameFor who;
    who.player = uint8_t(asking + 1);
    who.place = places[asking];
    who.score = endScores[asking] > 0 ? endScores[asking] : 0;
    who.players = players;
    uint8_t records = 0;
    for (uint8_t c = 0; c < scores.champions(); ++c) {
        const HighScoreList::Champion& r = scores.champion(c);
        if (!r.fresh || r.player != asking) {
            continue;
        }
        if (records == 0) {
            size_t i = 0;
            for (; r.title[i] != '\0' && i + 1 < sizeof who.record; ++i) {
                who.record[i] = char(toupper(static_cast<unsigned char>(r.title[i])));
            }
            who.record[i] = '\0';
        }
        ++records;
    }
    if (records > 1) {
        const size_t used = strlen(who.record);
        snprintf(who.record + used, sizeof who.record - used, " +%u", unsigned(records - 1));
    }
    return who;
}

bool PostGamePages::takenBefore(const char* name) const {
    for (uint8_t p = 0; p < asking; ++p) {
        if (strcmp(given[p], name) == 0) {
            return true;
        }
    }
    return false;
}

void PostGamePages::chooseName(uint8_t index) {
    if (!leading || step != HostStage::CHOOSING || index >= choiceCount) {
        return;
    }
    named(choices[index]);
}

void PostGamePages::otherName() {
    if (!leading || step != HostStage::CHOOSING) {
        return;
    }
    choosePage.close();
    const NameFor who = asked();
    namePage.build(layer, who, namePressed, this);
    shown(HostStage::NAMING);
}

void PostGamePages::enterName(const char* name) {
    if (!leading || step != HostStage::NAMING) {
        return;
    }
    named(isName(name) ? name : nullptr);
}

void PostGamePages::skipName() {
    if (!leading || (step != HostStage::CHOOSING && step != HostStage::NAMING)) {
        return;
    }
    named(nullptr);
}

void PostGamePages::named(const char* name) {
    // The name may lie in the known names, which entered() changes.
    char copy[NAME_BYTES] = {};
    given[asking][0] = '\0';
    if (name != nullptr) {
        snprintf(copy, sizeof copy, "%s", name);
        snprintf(given[asking], sizeof given[asking], "%s", name);
        names.entered(asking, copy);
        scores.name(places[asking], copy);
        scores.nameChampions(asking, copy);
    }
    choosePage.close();
    namePage.close();
    asking = uint8_t(asking + 1);
    askName();
}

void PostGamePages::finishNames() {
    // The lists last until power-off, also where the card does not take them.
    if (listIndex < MAX_GAMES) {
        lists[listIndex] = scores;
    }
    step = HostStage::SAVING;
    if (card.failed().parts != 0 || scoresKind == ScoreKind::NONE) {
        return;
    }
    // The file holds the lists of the other setups as well, so the list goes into the text the
    // card holds now.
    size_t n = 0;
    if (!scoresKnown) {
        DEBUG_LOG("PostGamePages: %s was not read, so it is not written\n", scoresPath);
    } else if (!readWhole(scoresPath, scoresText, sizeof scoresText, n)) {
        DEBUG_LOG("PostGamePages: %s cannot be read again, so it is not written\n", scoresPath);
    } else if (scores.write(scoresText, n, SetupKeys(*ended), scoresText, sizeof scoresText, n)) {
        writeFile(scoresPath, scoresText, n, scoresRequest);
    } else {
        logWarning("host", "%s cannot take the list in %u bytes, so it is not saved", scoresPath,
                   unsigned(sizeof scoresText));
    }
    if (!namesKnown) {
        DEBUG_LOG("PostGamePages: %s was not read, so it is not written\n", NAMES_FILE);
    } else if (names.write(namesText, sizeof namesText, n)) {
        writeFile(NAMES_FILE, namesText, n, namesRequest);
    } else {
        logWarning("host", "%s takes more than %u bytes, so it is not saved", NAMES_FILE,
                   unsigned(sizeof namesText));
    }
}

void PostGamePages::writeFile(const char* path, const char* text, size_t bytes, FileRequest& r) {
    if (r.status() == FileStatus::PENDING) {
        logWarning("host", "%s is not saved, since its last request has not ended", path);
        return;
    }
    FileSystemAccess::openFull(files, path).rewrite(text, bytes, r);
}

void PostGamePages::showHighScores() {
    host.stop();
    controls::holdTurning(false);
    HighScoresView::Entry rows[HighScoreList::PLACES];
    for (uint8_t i = 0; i < scores.count(); ++i) {
        rows[i] = {scores.entry(i).name, scores.entry(i).score, scores.entry(i).fresh};
    }
    HighScoresView::Record records[HighScoreList::CATEGORIES];
    for (uint8_t i = 0; i < scores.champions(); ++i) {
        const HighScoreList::Champion& c = scores.champion(i);
        records[i] = {c.title, c.name, c.value, c.fresh};
    }
    // A game whose every score missed the list names them below it.
    bool placed = false;
    for (uint8_t p = 0; p < players; ++p) {
        placed = placed || places[p] != 0;
    }
    const char* others = nullptr;
    if (!placed) {
        size_t at = 0;
        othersText[0] = '\0';
        const bool times = scores.byTime();
        for (uint8_t p = 0; p < players && at < sizeof othersText; ++p) {
            char digits[View::SCORE_CHARS];
            if (!times) {
                View::score(endScores[p], digits);
            } else if (endTimes[p] == Game::NO_TIME) {
                snprintf(digits, sizeof digits, "NO TIME");
            } else {
                View::entry(endTimes[p], true, digits);
            }
            const char* own = times ? "Your time %s" : "Your score %s";
            const int w = players == 1
                              ? snprintf(othersText, sizeof othersText, own, digits)
                              : snprintf(othersText + at, sizeof othersText - at, "%sP%u %s",
                                         p == 0 ? "" : "   ", unsigned(p + 1), digits);
            at += w > 0 ? size_t(w) : 0;
        }
        others = othersText;
    }
    // The band names the list the game played for, or the game where its setups share one list.
    const char* band = listText[0] != '\0' ? listText : ended->title();
    size_t i = 0;
    for (const char* c = band; *c != '\0' && i + 1 < sizeof gameName; ++c, ++i) {
        gameName[i] = char(toupper(static_cast<unsigned char>(*c)));
    }
    gameName[i] = '\0';
    scoresPage.build(layer, gameName, rows, scores.count(), records, scores.champions(), others,
                     scores.byTime(), PLAY_AGAIN_S, scoresPressed, this);
    secondsShown = PLAY_AGAIN_S;
    shown(HostStage::HIGH_SCORES);
}

void PostGamePages::showChampions(bool champions) {
    if (!leading || step != HostStage::HIGH_SCORES) {
        return;
    }
    scoresPage.showChampions(champions);
    // A look at the other tab counts as a touch, so the countdown starts again.
    stepMs = millis();
}

void PostGamePages::afterScores(bool again) {
    const bool over = step == HostStage::GAME_OVER && scoresKind == ScoreKind::NONE;
    if (!leading || (step != HostStage::HIGH_SCORES && !over)) {
        return;
    }
    if (over) {
        // Game over of a setup without a list leaves the game's post-game phase early.
        host.stop();
        controls::holdTurning(false);
    }
    // The high scores stay on the screen until close(), behind the curtain that closes over them.
    leading = false;
    if (leave != nullptr) {
        leave(again, context);
    }
}

void PostGamePages::overPressed(uint8_t action, int32_t value, void* context) {
    (void)value;
    PostGamePages* self = static_cast<PostGamePages*>(context);
    if (action == GameOverView::GO_ON) {
        self->goOn();
    } else {
        self->afterScores(action == GameOverView::PLAY_AGAIN);
    }
}

void PostGamePages::choosePressed(uint8_t action, int32_t value, void* context) {
    PostGamePages* self = static_cast<PostGamePages*>(context);
    if (action == ChooseNameView::NAME && value >= 0) {
        self->chooseName(uint8_t(value));
    } else if (action == ChooseNameView::OTHER) {
        self->otherName();
    } else {
        self->skipName();
    }
}

void PostGamePages::namePressed(uint8_t action, int32_t value, void* context) {
    (void)value;
    PostGamePages* self = static_cast<PostGamePages*>(context);
    if (action == NameView::KEY) {
        // Every key counts as a touch, so the wait for the name starts again.
        self->stepMs = millis();
    } else if (action == NameView::OK) {
        self->enterName(self->namePage.name());
    } else {
        self->skipName();
    }
}

void PostGamePages::scoresPressed(uint8_t action, int32_t value, void* context) {
    (void)value;
    PostGamePages* self = static_cast<PostGamePages*>(context);
    if (action == HighScoresView::LIST || action == HighScoresView::CHAMPIONS) {
        self->showChampions(action == HighScoresView::CHAMPIONS);
    } else {
        self->afterScores(action == HighScoresView::PLAY_AGAIN);
    }
}
