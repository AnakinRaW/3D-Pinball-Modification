#include "host/host-screens.h"
#include "game/card-games.h"
#include "host/fault-causes.h"
#include "host/file-system-access.h"
#include "host/sounds-access.h"
#include "logging/debug-log.h"
#include "logging/logger.h"
#include <Arduino.h>
#include <ctype.h>
#include <stdio.h>
#include <string.h>

constexpr char GAMES_DIRECTORY[] = "/games";   // file-system.md: a game's directory
constexpr char CHOICE_PLAQUE[] = "GAMES";      // the curtain's plaque before the game choice
constexpr char NOT_LISTED[] = "past the games the firmware lists";
constexpr char GAME_FILE[] = "game.yml";
constexpr size_t DIRECTORY_LINE_MIN = 5;   // storage.md: "D 0 x", a listing's shortest directory
constexpr uint8_t REPORT_DEVICES = 2;      // the failed devices the start report names one by one
constexpr char THEME[] = "theme.wav";      // the game choice's music in /audio/
constexpr Layer THEME_LAYER = {0, 0};      // the game choice's music, alone while no game runs
constexpr char SCORE_CAPTION[] = "HIGH SCORE";   // the launch card's box over a list of scores
constexpr char TIME_CAPTION[] = "BEST TIME";     // and over a list of times
constexpr char EMPTY_BEST[] = "NONE YET";        // a list without an entry

// The list a card's best comes from, read while the cards fill.
static HighScoreList summaryList;

/// Copies @p from into @p to in capitals, cut to fit.
static void capitals(const char* from, char* to, size_t room) {
    size_t i = 0;
    for (; from[i] != '\0' && i + 1 < room; ++i) {
        to[i] = char(toupper(static_cast<unsigned char>(from[i])));
    }
    to[i] = '\0';
}

HostScreens::HostScreens(GameHost& host, Screen& screen, FileSystem& files, const FaultSource& card,
                         Config& config, Sounds& sounds, Touch& touch, Backlight& backlight)
    : host(host), screen(screen), files(files), card(card), config(config), sounds(sounds),
      pages(resumeBeneath, this), settings(pages, host, config, sounds, touch, backlight, menu),
      postGame(host, files, card, leftScores, this),
      gamePagesHeld(pages, host, postGame, setupPlay, setupChanged, this) {}

HostScreens::~HostScreens() = default;

void HostScreens::begin() {
    lv_obj_t* layer = ScreenAccess::hostLayer(screen);
    ScreenAccess::showHost(screen, true);
    menu.build(layer, menuChosen, this);
    curtain.build(layer);
    pages.begin(layer, curtain.root());
    postGame.begin(layer, curtain.root());
    settings.useScores(postGame);
    settings.useGamePages(gamePagesHeld);
    settings.onChange(setupChanged, this);
    gamePagesHeld.useSettings(settings);
    stageMs = millis();
    settings.begin();
    // A game that has ended waits in its post-game phase until every player has a name.
    host.holdPostGame(true);
}

HostScreens::Stage HostScreens::stage() const {
    if (!pages.empty()) {
        return pages.top()->stage();
    }
    if (postGame.active()) {
        return postGame.stage();
    }
    return current;
}

#if defined(DEBUG)
// The stages' names for the debug line, in the order of HostStage.
static const char* const STAGE_NAMES[] = {
    "WAITING", "LISTING",     "NO_CARD",     "CHOICE",       "CLOSING",   "LAUNCHING",
    "PLAYING", "ENDING",      "RETURNING",   "SETTINGS",     "LEVELS",    "EXTRAS",
    "SERVICE", "CALIBRATING", "SENSORS",     "RECORDING",    "RESTARTED", "OUT_OF_MEMORY",
    "REPORT",  "STATUS",      "WARNINGS",    "GAME_OVER",    "CHOOSING",  "NAMING",
    "SAVING",  "HIGH_SCORES", "TEST_MENU",   "TEST_STATION", "GAME_LIST", "GAME_SETTINGS",
    "RULES",   "SETUP",       "SCORE_LISTS", "NEEDS",
};
static_assert(sizeof(STAGE_NAMES) / sizeof(STAGE_NAMES[0]) == size_t(HostStage::COUNT),
              "a name for each stage");

void HostScreens::logStage() {
    const Stage s = stage();
    const bool open = menuOpen();
    const uint8_t card = s == Stage::CHOICE && shownCard < cardCount ? shownCard : 0xFF;
    if (uint8_t(s) == loggedStage && open == loggedMenu && card == loggedCard) {
        return;
    }
    loggedStage = uint8_t(s);
    loggedMenu = open;
    loggedCard = card;
    DEBUG_LOG("host: the screen is %s%s%s%s\n", STAGE_NAMES[uint8_t(s)],
              open ? " with the menu open" : "", card != 0xFF ? " showing " : "",
              card != 0xFF ? cards[card].name : "");
}
#endif

void HostScreens::update() {
#if defined(DEBUG)
    logStage();
#endif
    if (Presses::starved() != starvedSeen) {
        starvedSeen = Presses::starved();
        outOfMemory();
        return;
    }
    settings.update();
    if (!pages.empty()) {
        pages.update();
        return;
    }
    if (postGame.active()) {
        postGame.update();
        return;
    }
    switch (current) {
    case Stage::WAITING:
        if (!host.ready()) {
            return;
        }
        if (restartCause != Restart::NONE) {
            showRestart();
            return;
        }
        if (card.failed().parts != 0) {
            logInfo("host", "no memory card, so the built-in game alone runs");
            fillCards();
            NoticeView::Notice n;
            n.tone = controls::Tone::WARNING;
            n.title = "NO MEMORY CARD";
            n.lines[0] = {controls::Light::WARNING, true, "Only the built-in game can run.",
                          "Insert the card and restart."};
            n.count = 1;
            notice.build(ScreenAccess::hostLayer(screen), n, noticePressed, this);
            lv_obj_move_foreground(curtain.root());
            current = Stage::NO_CARD;
            return;
        }
        directory = FileSystemAccess::openFull(files, GAMES_DIRECTORY);
        listed = 0;
        cardCount = 0;
        current = Stage::LISTING;
        directory.list(listed, listing, sizeof listing, request);
        return;
    case Stage::LISTING:
        list();
        return;
    case Stage::CLOSING:
    case Stage::RETURNING:
        if (millis() - stageMs >= curtain.closeMs() + CURTAIN_HOLD_MS) {
            behindCurtain();
        }
        return;
    case Stage::LAUNCHING:
        if (millis() - stageMs >= LAUNCH_MS) {
            launchCard.close();
            lv_obj_t* layer = ScreenAccess::hostLayer(screen);
            status.build(layer, nullptr, nullptr);
            status.setFault(anyFailed());
            toast.build(layer, nullptr, nullptr);
            controls::holdTurning(true);
            // A device that failed before the game started gets no toast, only the bulb.
            for (size_t d = 0; d < size_t(Device::COUNT); ++d) {
                failedBefore[d] = host.failedDevices().anyFailed(Device(d));
            }
            menu.raise();
            lv_obj_move_foreground(curtain.root());
            current = Stage::PLAYING;
        }
        return;
    case Stage::PLAYING: {
        if (host.phase() == GameHost::Phase::POST_GAME) {
            shake.close();
            missing.close();
            menu.close();
            status.close();
            toast.close();
            postGame.start();
            return;
        }
        followEdge();
        // A tap beside the open menu, on the game, closes it.
        TouchPoint at{};
        if (ScreenAccess::takeGesture(screen, at) == ScreenAccess::Gesture::TAP) {
            menu.close();
        }
        askForShake();
        askForBalls();
        noteFaults();
        return;
    }
    default:
        return;
    }
}

void HostScreens::list() {
    if (request.status() == FileStatus::PENDING) {
        return;
    }
    const bool landed = request.status() == FileStatus::SUCCEEDED;
    const size_t bytes = landed ? request.bytes() : 0;
    // Each line is "D 0 <name>" for a directory and "F <size> <name>" for a file.
    size_t at = 0;
    uint32_t lines = 0;
    while (at < bytes) {
        const char* line = listing + at;
        const char* end = static_cast<const char*>(memchr(line, '\n', bytes - at));
        const size_t length = end != nullptr ? size_t(end - line) : bytes - at;
        at += length + 1;
        lines = lines + 1;
        // The shortest line of a directory is "D 0 x".
        if (length < DIRECTORY_LINE_MIN || line[0] != 'D') {
            continue;
        }
        const char* name = static_cast<const char*>(memchr(line + 2, ' ', length - 2));
        if (name == nullptr) {
            continue;
        }
        name = name + 1;
        const size_t nameLength = size_t(line + length - name);
        if (nameLength == 0 || nameLength >= ID_BYTES || cardCount + 1 >= MAX_GAMES) {
            DEBUG_LOG("HostScreens::list: a game of %u characters left out\n",
                      unsigned(nameLength));
            continue;
        }
        memcpy(ids[cardCount], name, nameLength);
        ids[cardCount][nameLength] = '\0';
        cardCount = uint8_t(cardCount + 1);
    }
    if (lines > 0) {
        listed += lines;
        directory.list(listed, listing, sizeof listing, request);
        return;
    }
    // The listing has passed its last entry, or the card holds no /games.
    fillCards();
    if (!reported) {
        reported = true;
        if (showReport()) {
            return;
        }
    }
    proceed();
}

void HostScreens::proceed() {
    // A single game, the built-in one, starts at once.
    if (cardCount == 1) {
        starting = host.allGames()[0];
        closeCurtain(starting->title(), Stage::CLOSING);
        return;
    }
    showChoice();
}

void HostScreens::fillCards() {
    // The listing left the card's ids in ids[], which the firmware's games go ahead of.
    const uint8_t listedIds = card.failed().parts != 0 ? 0 : cardCount;
    uint8_t n = 0;
    for (size_t i = 0; i < host.allGameCount() && n < MAX_GAMES; ++i) {
        Game* g = host.allGames()[i];
        cards[n] = GamesView::Game{};
        cards[n].name = g->title();
        cardGame[n] = g;
        if (const FileProblem* p = g->mistake()) {
            cards[n].broken = true;
            cards[n].errorAt = p->file;
            cards[n].error = p->text;
            cardGame[n] = nullptr;
        }
        summarize(n);
        n = uint8_t(n + 1);
    }
    for (uint8_t i = 0; i < listedIds && n < MAX_GAMES; ++i) {
        bool carried = false;
        for (size_t k = 0; k < host.allGameCount(); ++k) {
            carried = carried || strcmp(host.allGames()[k]->id(), ids[i]) == 0;
        }
        if (carried) {
            continue;
        }
        // A game the firmware lacks is read from its game.yml.
        Game* g = host.cardGames() != nullptr ? host.cardGames()->offer(ids[i]) : nullptr;
        cards[n] = GamesView::Game{};
        cardGame[n] = g;
        if (g == nullptr) {
            capitals(ids[i], ids[i], ID_BYTES);
            cards[n].name = ids[i];
            cards[n].broken = true;
            cards[n].errorAt = GAME_FILE;
            cards[n].error = NOT_LISTED;
        } else {
            cards[n].name = g->title();
            if (const FileProblem* p = g->mistake()) {
                cards[n].broken = true;
                cards[n].errorAt = p->file;
                cards[n].error = p->text;
                cardGame[n] = nullptr;
            }
            // A card game is bound to the interpreter only until the next is offered.
            summarize(n);
        }
        n = uint8_t(n + 1);
    }
    cardCount = n;
}

void HostScreens::summarize(uint8_t k) {
    Game* g = cardGame[k];
    GamesView::Game& c = cards[k];
    modes[k][0] = '\0';
    c.modes = modes[k];
    if (g == nullptr) {
        return;
    }
    if (!g->readSettings(files, nullptr)) {
        logWarning("host", "%s: the picked options could not be read", g->id());
    }
    c.lacks = !g->needs().without(fitted).empty();
    setupTexts::changedChoices(*g, modes[k]);
    c.custom = setupTexts::settingsChanged(*g);
    c.setup = g->optionCount() > 0;
    const ScoreKind kind = g->scoreKind();
    c.times = kind == ScoreKind::TIME;
    c.ranked = false;
    c.highScore = 0;
    if (kind != ScoreKind::NONE && postGame.scoresOf(*g, summaryList) && summaryList.count() > 0) {
        c.ranked = true;
        c.highScore = summaryList.best();
    }
}

void HostScreens::refreshCard(const Game& game) {
    for (uint8_t k = 0; k < cardCount; ++k) {
        if (cardGame[k] == &game) {
            summarize(k);
        }
    }
}

void HostScreens::setupPlay(Game& game, void* context) {
    HostScreens* self = static_cast<HostScreens*>(context);
    if (self->current != Stage::CHOICE) {
        return;
    }
    self->pages.clear();
    self->starting = &game;
    self->closeCurtain(game.title(), Stage::CLOSING);
    self->host.lightFlicker();
}

void HostScreens::setupChanged(Game& game, void* context) {
    HostScreens* self = static_cast<HostScreens*>(context);
    // A running game keeps the interpreter, which the card's summary would bind to another game.
    if (self->host.game() == nullptr) {
        self->refreshCard(game);
    }
}

void HostScreens::showChoice() {
    logInfo("host", "the game choice shows %u games", unsigned(cardCount));
    // The choice opens on the card it showed last, such as the game just played.
    if (shownCard >= cardCount) {
        shownCard = 0;
    }
    games.build(ScreenAccess::hostLayer(screen), cards, cardCount, shownCard, anyFailed(),
                settings.muted(), gamesPressed, this);
    lv_obj_move_foreground(curtain.root());
    current = Stage::CHOICE;
    theme(true);
}

void HostScreens::play(uint8_t index) {
    if (stage() != Stage::CHOICE && stage() != Stage::NO_CARD) {
        return;
    }
    if (index >= cardCount || cardGame[index] == nullptr) {
        DEBUG_LOG("HostScreens::play: card %u cannot start\n", unsigned(index));
        return;
    }
    starting = cardGame[index];
    // The card game's picks decide the list the launch card shows, so they are read first.
    if (!starting->readSettings(files, nullptr)) {
        logWarning("host", "%s: the picked options could not be read", starting->id());
    }
    closeCurtain(starting->title(), Stage::CLOSING);
    // The lamps flicker in gold until the launch behind the curtain clears them.
    host.lightFlicker();
}

/// Writes parts as "Bells, toggle switch".
static void writeParts(char* out, size_t room, MachineParts parts) {
    out[0] = '\0';
    size_t at = 0;
    for (uint8_t p = 0; p < uint8_t(MachinePart::COUNT); ++p) {
        if (!parts.has(MachinePart(p)) || at >= room) {
            continue;
        }
        const int n =
            snprintf(out + at, room - at, "%s%s", at == 0 ? "" : ", ", MachineParts::LABELS[p]);
        at += n > 0 ? size_t(n) : 0;
    }
    out[0] = char(toupper(static_cast<unsigned char>(out[0])));
}

void HostScreens::showNeeds(uint8_t index) {
    if (stage() != Stage::CHOICE || index >= cardCount || cardGame[index] == nullptr) {
        return;
    }
    const MachineParts needs = cardGame[index]->needs();
    const MachineParts lacking = needs.without(fitted);
    const MachineParts there = needs.without(lacking);
    char title[LINE_BYTES];
    char lackingText[PARTS_BYTES];
    char thereText[PARTS_BYTES];
    snprintf(title, sizeof title, "%s NEEDS", cards[index].name);
    writeParts(lackingText, sizeof lackingText, lacking);
    writeParts(thereText, sizeof thereText, there);
    NoticeView::Notice n;
    n.tone = controls::Tone::WARNING;
    n.title = title;
    if (!lacking.empty()) {
        n.lines[n.count++] = {controls::Light::WARNING, true, lackingText,
                              "Missing in this machine"};
    }
    if (!there.empty()) {
        n.lines[n.count++] = {controls::Light::WORKS, true, thereText, "In this machine"};
    }
    n.modal = true;
    n.width = NoticeView::DIALOG_PX;
    notice.build(ScreenAccess::hostLayer(screen), n, noticePressed, this);
    lv_obj_move_foreground(curtain.root());
    current = Stage::NEEDS;
}

void HostScreens::turn(bool forward) {
    if (stage() == Stage::CHOICE) {
        games.step(forward);
    }
}

void HostScreens::askToEnd() {
    if (stage() != Stage::PLAYING || host.game() == nullptr) {
        return;
    }
    menu.close();
    char score[View::SCORE_CHARS];
    View::score(host.game()->score(0), score);
    snprintf(endTitle, sizeof endTitle, "END %s?", host.game()->title());
    snprintf(endLine, sizeof endLine, "Its score of #%06lx %s# is not saved.",
             static_cast<unsigned long>(controls::color::CYAN), score);
    NoticeView::Notice n;
    n.title = endTitle;
    n.lines[0] = {controls::Light::WORKS, false, endLine, ""};
    n.count = 1;
    n.primary = "END GAME";
    n.primaryPlaque = controls::Plaque::RED;
    n.secondary = "KEEP PLAYING";
    n.modal = true;
    n.width = NoticeView::DIALOG_PX;
    notice.build(ScreenAccess::hostLayer(screen), n, noticePressed, this);
    lv_obj_move_foreground(curtain.root());
    current = Stage::ENDING;
}

void HostScreens::answer(bool primary) {
    switch (stage()) {
    case Stage::RESTARTED:
        notice.close();
        restartCause = Restart::NONE;
        current = Stage::WAITING;
        return;
    case Stage::OUT_OF_MEMORY:
    case Stage::NEEDS:
        notice.close();
        current = Stage::CHOICE;
        return;
    case Stage::REPORT:
        notice.close();
        if (primary) {
            proceed();
        } else {
            // The warning lights open over the report, and their Back leads on from it.
            settings.openStatus();
        }
        return;
    case Stage::NO_CARD:
        play(0);
        return;
    case Stage::ENDING:
        if (!primary) {
            notice.close();
            current = Stage::PLAYING;
            return;
        }
        closeCurtain(CHOICE_PLAQUE, Stage::RETURNING);
        return;
    default:
        return;
    }
}

void HostScreens::closeCurtain(const char* where, Stage next) {
    if (next == Stage::CLOSING) {
        postGame.loadScores(*starting);
    }
    curtain.close(where);
    lv_obj_move_foreground(curtain.root());
    stageMs = millis();
    current = next;
}

void HostScreens::behindCurtain() {
    lv_obj_t* layer = ScreenAccess::hostLayer(screen);
    pages.clear();
    postGame.close();
    games.close();
    notice.close();
    shake.close();
    missing.close();
    status.close();
    toast.close();
    menu.close();
    if (current == Stage::CLOSING) {
        const HighScoreList& list = postGame.highScores();
        const ScoreKind kind = starting->scoreKind();
        char best[View::SCORE_CHARS];
        if (list.count() == 0) {
            snprintf(best, sizeof best, "%s", EMPTY_BEST);
        } else {
            View::entry(list.best(), list.byTime(), best);
        }
        LaunchCardView::Card launch;
        launch.name = starting->title();
        launch.modes = cards[cardOf(starting)].modes;
        launch.caption = kind == ScoreKind::TIME    ? TIME_CAPTION
                         : kind == ScoreKind::SCORE ? SCORE_CAPTION
                                                    : "";
        launch.best = best;
        launchCard.build(layer, launch);
        // The launch silences every sound, the game choice's music with them.
        host.launch(*starting);
        theme(false);
        current = Stage::LAUNCHING;
    } else {
        host.stop();
        controls::holdTurning(false);
        // The choice comes back with the card of the game that ran in the middle.
        shownCard = cardOf(starting);
        games.build(layer, cards, cardCount, shownCard, anyFailed(), settings.muted(), gamesPressed,
                    this);
        current = Stage::CHOICE;
        theme(true);
        if (memoryNotice) {
            showOutOfMemory();
        }
    }
    lv_obj_move_foreground(curtain.root());
    curtain.open();
    stageMs = millis();
}

void HostScreens::followEdge() {
    uint16_t x = 0;
    const ScreenAccess::Edge e = ScreenAccess::edge(screen, x);
    if (e == ScreenAccess::Edge::TOUCHED && lastEdge != ScreenAccess::Edge::TOUCHED) {
        menu.hint();
    } else if (e == ScreenAccess::Edge::SWIPING) {
        menu.follow(x);
    } else if (e == ScreenAccess::Edge::LET_GO) {
        menu.letGo(x);
    } else if (e == ScreenAccess::Edge::NONE && lastEdge == ScreenAccess::Edge::TOUCHED) {
        // A tap or a rest at the edge lets the hint stand and fade, and the game gets its touch.
        menu.releaseHint();
    }
    lastEdge = e == ScreenAccess::Edge::LET_GO ? ScreenAccess::Edge::NONE : e;
}

void HostScreens::askForShake() {
    if (host.shakeDue() == shake.isOpen()) {
        return;
    }
    if (shake.isOpen()) {
        shake.close();
        return;
    }
    shake.build(ScreenAccess::hostLayer(screen));
    coverGame(shake.root());
}

void HostScreens::coverGame(lv_obj_t* page) {
    // The menu, the status bulb and the toasts stay in sight and in reach.
    lv_obj_move_background(page);
    ScreenAccess::leaveEdge(page);
    // The page keeps the tap beside the open menu that would otherwise reach the game.
    lv_obj_add_event_cb(
        page,
        [](lv_event_t* e) { static_cast<HostScreens*>(lv_event_get_user_data(e))->menu.close(); },
        LV_EVENT_SHORT_CLICKED, this);
}

void HostScreens::askForBalls() {
    if (!host.waitsForBalls()) {
        missing.close();
        return;
    }
    if (!missing.isOpen()) {
        missing.build(ScreenAccess::hostLayer(screen), ballsPressed, this);
        coverGame(missing.root());
    }
    missing.show(host.ballsStored(), host.ballsWanted());
    // Over the page the open menu takes the flipper buttons, and a tap beside it closes it.
    missing.pause(menu.isOpen());
}

void HostScreens::noteFaults() {
    const FailedDevices& failed = host.failedDevices();
    bool changed = false;
    for (size_t d = 0; d < size_t(Device::COUNT); ++d) {
        const bool now = failed.anyFailed(Device(d));
        if (now == failedBefore[d]) {
            continue;
        }
        failedBefore[d] = now;
        char name[ID_BYTES];
        capitals(deviceName(Device(d)), name, sizeof name);
        char title[LINE_BYTES];
        snprintf(title, sizeof title, now ? "%s FAILED" : "%s WORKS AGAIN", name);
        toast.show(now, title, "");
        changed = true;
    }
    status.setFault(anyFailed());
    if (changed) {
        settings.showLevels();
    }
}

void HostScreens::openSettings() {
    if (stage() != Stage::CHOICE) {
        return;
    }
    games.close();
    settings.openSettings(cardGame, cardCount);
}

void HostScreens::openLevels(bool sound) {
    if (stage() != Stage::SETTINGS && stage() != Stage::PLAYING) {
        return;
    }
    menu.close();
    settings.openLevels(sound);
}

void HostScreens::openExtras() {
    if (stage() == Stage::SETTINGS) {
        settings.openExtras();
    }
}

void HostScreens::openGameList() {
    if (stage() == Stage::SETTINGS) {
        settings.openGameList();
    }
}

void HostScreens::openGame(uint8_t i) {
    if (stage() == Stage::GAME_LIST) {
        settings.openGame(i);
    }
}

void HostScreens::askReset() {
    if (stage() == Stage::GAME_SETTINGS) {
        settings.askReset();
    }
}

void HostScreens::answerReset(bool reset) {
    if (stage() == Stage::GAME_SETTINGS) {
        settings.answerReset(reset);
    }
}

void HostScreens::stepSetting(uint8_t i) {
    if (stage() == Stage::GAME_SETTINGS) {
        settings.stepSetting(i);
    }
}

void HostScreens::openService() {
    if (stage() == Stage::SETTINGS) {
        settings.openService();
    }
}

void HostScreens::openRules(uint8_t card) {
    if (stage() == Stage::CHOICE && card < cardCount && cardGame[card] != nullptr) {
        games.close();
        settings.openRules(cardGame[card]);
    } else if (stage() == Stage::PLAYING && card == UINT8_MAX) {
        menu.close();
        settings.openRules(nullptr);
    }
}

void HostScreens::openSetup(uint8_t card) {
    if (stage() != Stage::CHOICE || card >= cardCount || cardGame[card] == nullptr ||
        !cards[card].setup) {
        return;
    }
    games.close();
    gamePagesHeld.openSetup(*cardGame[card]);
}

void HostScreens::openStatus() {
    if (stage() != Stage::SETTINGS && stage() != Stage::PLAYING) {
        return;
    }
    menu.close();
    settings.openStatus();
}

void HostScreens::openTile(uint8_t tile) {
    if (stage() == Stage::STATUS) {
        settings.openTile(tile);
    }
}

void HostScreens::openWarnings() {
    if (stage() == Stage::STATUS) {
        settings.openWarnings();
    }
}

controls::Light HostScreens::tileLight(uint8_t tile) const {
    return deviceTiles::light(host.failedDevices(), tile);
}

void HostScreens::calibrate() {
    if (stage() == Stage::SERVICE) {
        settings.calibrate();
    }
}

void HostScreens::openTest() {
    if (stage() == Stage::SERVICE) {
        settings.openTest();
    }
}

void HostScreens::back() {
    // A page of the operator test brings its device to rest as it goes.
    if (test != nullptr && test->leaveTop()) {
        return;
    }
    pages.pop();
}

void HostScreens::resumeBeneath(void* context) {
    HostScreens* self = static_cast<HostScreens*>(context);
    switch (self->current) {
    case Stage::CHOICE:
        self->showChoice();
        return;
    case Stage::REPORT:
        self->proceed();
        return;
    default:
        // The running game shows on beneath the pages.
        return;
    }
}

void HostScreens::toggleMute() {
    settings.toggleMute();
    games.setMuted(settings.muted());
}

void HostScreens::theme(bool on) {
    if (on && !themePlaying) {
        SoundsAccess::machineMusic(sounds, THEME_LAYER, THEME, true);
    }
    themePlaying = on;
    settings.musicUnderChoice(on);
}

void HostScreens::showRestart() {
    NoticeView::Notice n;
    n.tone = controls::Tone::WARNING;
    n.title = "RESTARTED";
    const char* cause = "Cause: the firmware stopped answering.";
    if (restartCause == Restart::COIL) {
        cause = "Cause: a coil stayed on too long.";
    } else if (restartCause == Restart::CRASH) {
        cause = "Cause: the firmware crashed.";
    }
    n.lines[0] = {controls::Light::WARNING, true, "The machine restarted itself after a fault.",
                  cause};
    n.count = 1;
    notice.build(ScreenAccess::hostLayer(screen), n, noticePressed, this);
    lv_obj_move_foreground(curtain.root());
    current = Stage::RESTARTED;
}

// The curtain closes over every view and page, which frees their room in LVGL's heap. Before the
// game choice has stood, the screens wait for the start, and the warning alone is left. A starved
// build behind the curtain or of the notice leads nowhere new.
void HostScreens::outOfMemory() {
    if (cardCount == 0 || memoryNotice || current == Stage::OUT_OF_MEMORY) {
        return;
    }
    memoryNotice = true;
    if (current == Stage::RETURNING) {
        return;
    }
    // A launch behind the curtain gives way to the game choice.
    if (current == Stage::CLOSING) {
        current = Stage::RETURNING;
        return;
    }
    closeCurtain(CHOICE_PLAQUE, Stage::RETURNING);
}

void HostScreens::showOutOfMemory() {
    memoryNotice = false;
    NoticeView::Notice n;
    n.tone = controls::Tone::FAULT;
    n.title = "OUT OF MEMORY";
    n.lines[0] = {controls::Light::FAILED, true, "A screen lacked memory and closed.",
                  "The game choice stands in its place."};
    n.count = 1;
    notice.build(ScreenAccess::hostLayer(screen), n, noticePressed, this);
    current = Stage::OUT_OF_MEMORY;
}

bool HostScreens::showReport() {
    const FailedDevices& f = host.failedDevices();
    const uint8_t failed = deviceTiles::failedCount(f);
    const bool rejected = config.source() == Config::Source::REJECTED;
    const uint16_t configWarnings = config.warnings();
    if (failed == 0 && configWarnings == 0) {
        return false;
    }
    logInfo("host", "the start report names %u failed devices and %u warnings of the config",
            unsigned(failed), unsigned(configWarnings));
    char title[LINE_BYTES];
    if (failed > 0) {
        snprintf(title, sizeof title, failed == 1 ? "%u FAULT AT START" : "%u FAULTS AT START",
                 unsigned(failed));
    } else {
        snprintf(title, sizeof title, "%s", rejected ? "CONFIG REJECTED" : "CONFIG WARNINGS");
    }
    char details[NoticeView::LINES_MAX][WarningEntry::TEXT_BYTES] = {};
    char more[LINE_BYTES] = {};
    NoticeView::Notice n;
    n.tone = failed > 0 ? controls::Tone::FAULT : controls::Tone::WARNING;
    n.title = title;
    uint8_t named = 0;
    for (uint8_t t = 0; t < DEVICE_TILES && n.count < REPORT_DEVICES; ++t) {
        if (!deviceTiles::failed(f, t)) {
            continue;
        }
        const Device d = deviceTiles::firstFailed(f, t);
        char cause[FAULT_CAUSE_BYTES];
        faultCause(d, f.code(d), cause);
        snprintf(details[n.count], sizeof details[n.count], "%s. The game goes on without it.",
                 cause);
        n.lines[n.count] = {controls::Light::FAILED, true, deviceTiles::name(t), details[n.count]};
        n.count = uint8_t(n.count + 1);
        named = uint8_t(named + 1);
    }
    if (failed > named) {
        snprintf(more, sizeof more, "%u more devices failed", unsigned(failed - named));
        n.lines[n.count] = {controls::Light::FAILED, true, more, ""};
        n.count = uint8_t(n.count + 1);
    }
    // The config's warnings stand apart from the others, with the first of them.
    WarningEntry firstOfConfig;
    WarningEntry firstOther;
    uint8_t others = 0;
    bool configFound = false;
    for (uint8_t i = 0; i < warningList.count(); ++i) {
        WarningEntry e;
        if (!warningList.read(i, e)) {
            continue;
        }
        if (e.who != nullptr && strcmp(e.who, Config::LOG_NAME) == 0) {
            if (!configFound) {
                firstOfConfig = e;
                configFound = true;
            }
        } else if (others++ == 0) {
            firstOther = e;
        }
    }
    if (configWarnings > 0 && n.count < NoticeView::LINES_MAX) {
        if (rejected) {
            snprintf(configText, sizeof configText, "config.yml rejected");
        } else {
            snprintf(configText, sizeof configText, "config.yml: %u %s", unsigned(configWarnings),
                     configWarnings == 1 ? "warning" : "warnings");
        }
        snprintf(details[n.count], sizeof details[n.count], "%s",
                 configFound ? firstOfConfig.text : "");
        n.lines[n.count] = {rejected ? controls::Light::FAILED : controls::Light::WARNING, true,
                            configText, details[n.count]};
        n.count = uint8_t(n.count + 1);
    }
    if (others > 0 && n.count < NoticeView::LINES_MAX) {
        snprintf(warningsText, sizeof warningsText, "%u %s", unsigned(others),
                 others == 1 ? "warning" : "warnings");
        snprintf(details[n.count], sizeof details[n.count], "%s", firstOther.text);
        n.lines[n.count] = {controls::Light::WARNING, true, warningsText, details[n.count]};
        n.count = uint8_t(n.count + 1);
    }
    n.secondary = "DETAILS";
    notice.build(ScreenAccess::hostLayer(screen), n, noticePressed, this);
    lv_obj_move_foreground(curtain.root());
    current = Stage::REPORT;
    return true;
}

void HostScreens::leftScores(bool again, void* context) {
    HostScreens* self = static_cast<HostScreens*>(context);
    Game* ended = self->postGame.endedGame();
    self->refreshCard(*ended);
    if (again) {
        self->starting = ended;
        self->closeCurtain(ended->title(), Stage::CLOSING);
    } else {
        self->closeCurtain(CHOICE_PLAQUE, Stage::RETURNING);
    }
}

void HostScreens::gamesPressed(uint8_t action, int32_t value, void* context) {
    HostScreens* self = static_cast<HostScreens*>(context);
    if (action == GamesView::PLAY && value >= 0) {
        self->play(uint8_t(value));
    } else if (action == GamesView::SHOWN && value >= 0) {
        self->turned(uint8_t(value));
    } else if (action == GamesView::SETTINGS) {
        self->openSettings();
    } else if (action == GamesView::RULES && value >= 0) {
        self->openRules(uint8_t(value));
    } else if (action == GamesView::SETUP && value >= 0) {
        self->openSetup(uint8_t(value));
    } else if (action == GamesView::NEEDS && value >= 0) {
        self->showNeeds(uint8_t(value));
    } else if (action == GamesView::MUTE) {
        self->toggleMute();
    }
}

void HostScreens::turned(uint8_t shown) {
    if (shown == shownCard || cardCount == 0) {
        return;
    }
    const bool forward = shown == (shownCard + 1) % cardCount;
    shownCard = shown;
    host.lightTurn(forward);
}

uint8_t HostScreens::cardOf(const Game* game) const {
    for (uint8_t n = 0; n < cardCount; ++n) {
        if (game != nullptr && cardGame[n] == game) {
            return n;
        }
    }
    return 0;
}

void HostScreens::ballsPressed(uint8_t action, int32_t value, void* context) {
    (void)value;
    if (action == BallsView::CONFIRM) {
        static_cast<HostScreens*>(context)->host.confirmBalls();
    }
}

void HostScreens::noticePressed(uint8_t action, int32_t value, void* context) {
    (void)value;
    static_cast<HostScreens*>(context)->answer(action == NoticeView::PRIMARY);
}

void HostScreens::menuChosen(EdgeMenuView::Item item, void* context) {
    HostScreens* self = static_cast<HostScreens*>(context);
    switch (item) {
    case EdgeMenuView::Item::END_GAME:
        self->askToEnd();
        return;
    case EdgeMenuView::Item::CLOSE:
        self->menu.close();
        return;
    case EdgeMenuView::Item::SOUND:
        self->openLevels(true);
        return;
    case EdgeMenuView::Item::LIGHTS:
        self->openLevels(false);
        return;
    case EdgeMenuView::Item::MUTE:
        self->toggleMute();
        return;
    case EdgeMenuView::Item::STATUS:
        self->openStatus();
        return;
    case EdgeMenuView::Item::RULES:
        self->openRules();
        return;
    default:
        return;
    }
}
