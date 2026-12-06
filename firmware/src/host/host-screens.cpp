#include "host/host-screens.h"
#include "components/config-keys.h"
#include "core/version.h"
#include "host/file-system-access.h"
#include "host/sounds-access.h"
#include "logging/debug-log.h"
#include "logging/logger.h"
#include <Arduino.h>
#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

constexpr char GAMES_DIRECTORY[] = "/games";   // file-system.md: a game's directory
constexpr char CHOICE_PLAQUE[] = "GAMES";      // the curtain's plaque before the game choice
constexpr char NEWER_FIRMWARE[] = "needs a newer firmware";
constexpr char GAME_FILE[] = "game.yml";
constexpr double PERCENT = 100;       // a level's full range on its slider
constexpr bool ANIMATED_ON = true;    // host.animated's default
constexpr bool MUTED_OFF = false;     // host.muted's default
constexpr bool BOOT_FILM_ON = true;   // host.boot_film's default
/// The config's key of each level, in the order of HostScreens::Level
const char* const LEVEL_KEYS[] = {ConfigKey::AUDIO_MUSIC_VOLUME, ConfigKey::AUDIO_EFFECTS_VOLUME,
                                  ConfigKey::LAMPS_PLAYFIELD_BRIGHTNESS,
                                  ConfigKey::LAMPS_AMBIENT_BRIGHTNESS};
/// The default of each level, from 0 to 1, in the same order
const double LEVEL_DEFAULTS[] = {Sounds::MUSIC_VOLUME, Sounds::EFFECTS_VOLUME, 1, 1};
constexpr size_t DIRECTORY_LINE_MIN = 5;   // storage.md: "D 0 x", a listing's shortest directory
namespace {

/// A tile of the warning lights: its name and the devices it stands for, the second the same as
/// the first for a tile of one device
struct TileDevices {
    const char* name;
    Device first;
    Device second;
    bool confirms;   // the driver reports whether the device answers, not only its faults
};
const TileDevices TILES[HostScreens::DEVICE_TILES] = {
    // A driver still to be built confirms nothing until it joins the host.
    {"Sea lion sensor", Device::ROTARY_SENSOR, Device::ROTARY_SENSOR, false},
    // The break beam cannot tell a missing beam from a clear one.
    {"Drain beam", Device::BREAK_BEAM, Device::BREAK_BEAM, false},
    {"Bumpers", Device::SOLENOIDS, Device::SOLENOIDS, false},
    {"Ball sensors", Device::IR_SENSING, Device::IR_SENSING, false},
    {"Targets & bells", Device::CONTACTS, Device::CONTACTS, false},
    // The servo takes its pulses without an answer.
    {"Separator", Device::SERVO, Device::SERVO, false},
    {"Lights", Device::LED_CHAINS, Device::LED_CHAINS, false},
    {"Speaker", Device::AMPLIFIER, Device::AMPLIFIER, false},
    // The card fails where it does not mount.
    {"Memory card", Device::SD_CARD, Device::SD_CARD, true},
    {"Toggle", Device::TOGGLE_SWITCH, Device::TOGGLE_SWITCH, false},
    // The touch controller shares the display module's power, so the two fail together, and the
    // touch controller fails where it does not answer.
    {"Screen", Device::DISPLAY_MODULE, Device::TOUCH, true},
};

}   // namespace
static_assert(HostScreens::DEVICE_TILES + 1 <= WarningLightsView::TILES_MAX,
              "the warning lights hold every device's tile and the warnings");
constexpr uint8_t REPORT_DEVICES = 2;      // the failed devices the start report names one by one
constexpr size_t PARTS_BYTES = 48;         // a failed device's parts, such as "0, 3, 7"
constexpr size_t FAULT_LINE_BYTES = 128;   // a line of a failed device's dialog
constexpr char THEME[] = "theme.wav";      // the game choice's music in /audio/
constexpr char SAMPLE[] = "bumper.wav";    // the effect the effects' level plays in /audio/
constexpr Layer THEME_LAYER = {0, 0};      // the game choice's music, alone while no game runs
constexpr float THEME_SHARE = 0.75f;       // the music's level under the game choice, quieter
constexpr uint32_t SAMPLE_REST_MS = 250;   // the effects' level rests this long before its sample
constexpr char HIGH_SCORES_FILE[] = "highscores.yml";   // game-abstraction.md: a game's list
constexpr char NAMES_FILE[] = "/names.yml";             // the names the players entered
constexpr uint32_t MS_PER_S = 1000;
static_assert(HighScoreList::PLACES == HighScoresView::PLACES, "the page shows the whole list");
static_assert(HighScoreList::PLAYERS == GameOverView::PLAYERS_MAX, "Game over shows every player");
static_assert(KnownNames::CHOICES == ChooseNameView::NAMES_MAX, "the page shows every choice");
static_assert(NAME_LETTERS == NameView::LETTERS_MAX, "the keyboard types a whole name");

/// Copies @p from into @p to in capitals, cut to fit.
static void capitals(const char* from, char* to, size_t room) {
    size_t i = 0;
    for (; from[i] != '\0' && i + 1 < room; ++i) {
        to[i] = char(toupper(static_cast<unsigned char>(from[i])));
    }
    to[i] = '\0';
}

void HostScreens::begin() {
    lv_obj_t* layer = ScreenAccess::hostLayer(screen);
    ScreenAccess::showHost(screen, true);
    menu.build(layer, menuChosen, this);
    curtain.build(layer);
    stageMs = millis();
    for (uint8_t i = 0; i < LEVELS_COUNT; ++i) {
        levels[i] = int32_t(lround(config.get(LEVEL_KEYS[i], LEVEL_DEFAULTS[i], 0, 1) * PERCENT));
    }
    host.brightness(float(levels[PLAYFIELD] / PERCENT), float(levels[AMBIENT] / PERCENT));
    controls::setAnimated(config.get(ConfigKey::HOST_ANIMATED, ANIMATED_ON));
    mute = config.get(ConfigKey::HOST_MUTED, MUTED_OFF);
    if (mute) {
        applyVolumes();
    }
    showLevels();
    // A game that has ended waits in its post-game phase until every player has a name.
    host.holdPostGame(true);
}

void HostScreens::update() {
    if (savePending && config.save()) {
        savePending = false;
    }
    if (sampleDue && millis() - sampleMs >= SAMPLE_REST_MS) {
        SoundsAccess::machineEffect(sounds, SAMPLE);
        sampleDue = false;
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
    case Stage::CALIBRATING:
        followCalibration();
        return;
    case Stage::PLAYING: {
        if (host.phase() == GameHost::Phase::POST_GAME) {
            startPostGame();
            return;
        }
        followEdge();
        // A tap beside the open menu, on the game, closes it.
        TouchPoint at{};
        if (ScreenAccess::takeGesture(screen, at) == ScreenAccess::Gesture::TAP) {
            menu.close();
        }
        noteFaults();
        return;
    }
    case Stage::GAME_OVER:
        if (millis() - stageMs >= GAME_OVER_MS) {
            goOn();
        }
        return;
    case Stage::CHOOSING:
    case Stage::NAMING:
        if (millis() - stageMs >= NAME_IDLE_MS) {
            logInfo("host", "player %u gave no name", unsigned(asking + 1));
            skipName();
        }
        return;
    case Stage::SAVING:
        if (host.phase() != GameHost::Phase::POST_GAME || host.game()->done()) {
            showHighScores();
        }
        return;
    case Stage::HIGH_SCORES: {
        const uint32_t elapsed = millis() - stageMs;
        if (elapsed >= PLAY_AGAIN_S * MS_PER_S) {
            afterScores(true);
            return;
        }
        const auto left = uint8_t(PLAY_AGAIN_S - elapsed / MS_PER_S);
        if (left != secondsShown) {
            secondsShown = left;
            scoresPage.setCountdown(left);
        }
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
        for (uint8_t k = 0; k < savedCount; ++k) {
            if (savedGames[k] == g) {
                cards[n].highScore = lists[k].best();
            }
        }
        cardGame[n] = g;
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
        // A game the firmware lacks waits for the loader of game.yml.
        capitals(ids[i], ids[i], ID_BYTES);
        cards[n] = GamesView::Game{};
        cards[n].name = ids[i];
        cards[n].broken = true;
        cards[n].errorAt = GAME_FILE;
        cards[n].error = NEWER_FIRMWARE;
        cardGame[n] = nullptr;
        n = uint8_t(n + 1);
    }
    cardCount = n;
}

void HostScreens::showChoice() {
    logInfo("host", "the game choice shows %u games", unsigned(cardCount));
    games.build(ScreenAccess::hostLayer(screen), cards, cardCount, 0, anyFailed(), mute,
                gamesPressed, this);
    shownCard = 0;
    lv_obj_move_foreground(curtain.root());
    current = Stage::CHOICE;
    theme(true);
}

void HostScreens::play(uint8_t index) {
    if (current != Stage::CHOICE && current != Stage::NO_CARD) {
        return;
    }
    if (index >= cardCount || cardGame[index] == nullptr) {
        DEBUG_LOG("HostScreens::play: card %u cannot start\n", unsigned(index));
        return;
    }
    starting = cardGame[index];
    closeCurtain(starting->title(), Stage::CLOSING);
    // The lamps flicker in gold until the launch behind the curtain clears them.
    host.lightFlicker();
}

void HostScreens::turn(bool forward) {
    if (current == Stage::CHOICE) {
        games.step(forward);
    }
}

void HostScreens::askToEnd() {
    if (current != Stage::PLAYING || host.game() == nullptr) {
        return;
    }
    menu.close();
    char score[View::SCORE_CHARS];
    View::score(uint32_t(host.game()->score(0)), score);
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
    if (current == Stage::RESTARTED) {
        notice.close();
        restartCause = Restart::NONE;
        current = Stage::WAITING;
        return;
    }
    if (current == Stage::REPORT) {
        notice.close();
        if (primary) {
            proceed();
        } else {
            showStatus(Stage::REPORT);
        }
        return;
    }
    if (current == Stage::NO_CARD) {
        play(0);
        return;
    }
    if (current != Stage::ENDING) {
        return;
    }
    if (!primary) {
        notice.close();
        current = Stage::PLAYING;
        return;
    }
    closeCurtain(CHOICE_PLAQUE, Stage::RETURNING);
}

void HostScreens::closeCurtain(const char* where, Stage next) {
    if (next == Stage::CLOSING) {
        loadScores(*starting);
    }
    curtain.close(where);
    lv_obj_move_foreground(curtain.root());
    stageMs = millis();
    current = next;
}

void HostScreens::behindCurtain() {
    lv_obj_t* layer = ScreenAccess::hostLayer(screen);
    games.close();
    notice.close();
    status.close();
    toast.close();
    menu.close();
    gameOver.close();
    choosePage.close();
    namePage.close();
    scoresPage.close();
    if (current == Stage::CLOSING) {
        launchCard.build(layer, starting->title(), scores.best());
        // The launch silences every sound, the game choice's music with them.
        host.launch(*starting);
        theme(false);
        current = Stage::LAUNCHING;
    } else {
        host.stop();
        controls::holdTurning(false);
        games.build(layer, cards, cardCount, 0, anyFailed(), mute, gamesPressed, this);
        shownCard = 0;
        current = Stage::CHOICE;
        theme(true);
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
        showLevels();
    }
}

bool HostScreens::anyFailed() const {
    for (size_t d = 0; d < size_t(Device::COUNT); ++d) {
        if (host.failedDevices().anyFailed(Device(d))) {
            return true;
        }
    }
    return false;
}

void HostScreens::openSettings() {
    if (current != Stage::CHOICE) {
        return;
    }
    games.close();
    showSettings();
}

void HostScreens::showSettings() {
    SettingsView::State s;
    s.sound = soundText;
    s.lights = lightsText;
    s.status = statusText;
    s.fault = anyFailed();
    settingsPage.build(ScreenAccess::hostLayer(screen), s, settingsPressed, this);
    lv_obj_move_foreground(curtain.root());
    current = Stage::SETTINGS;
}

void HostScreens::openLevels(bool sound) {
    if (current != Stage::SETTINGS && current != Stage::PLAYING) {
        return;
    }
    beneath = current;
    menu.close();
    settingsPage.close();
    levelsSound = sound;
    LevelsView::Levels l;
    l.title = sound ? "SOUND" : "LIGHTS";
    l.fill = sound ? controls::Fill::SOUND : controls::Fill::LIGHT;
    l.names[0] = sound ? "MUSIC" : "PLAYFIELD";
    l.names[1] = sound ? "EFFECTS" : "AMBIENT";
    l.values[0] = levels[sound ? MUSIC : PLAYFIELD];
    l.values[1] = levels[sound ? EFFECTS : AMBIENT];
    levelsPage.build(ScreenAccess::hostLayer(screen), l, levelsPressed, this);
    lv_obj_move_foreground(curtain.root());
    current = Stage::LEVELS;
}

void HostScreens::openOptions() {
    if (current != Stage::SETTINGS) {
        return;
    }
    settingsPage.close();
    OptionsView::State s;
    s.animated = controls::isAnimated();
    s.bootFilm = config.get(ConfigKey::HOST_BOOT_FILM, BOOT_FILM_ON);
    optionsPage.build(ScreenAccess::hostLayer(screen), s, optionsPressed, this);
    lv_obj_move_foreground(curtain.root());
    current = Stage::OPTIONS;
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

bool HostScreens::showReport() {
    const uint8_t failed = failedTiles();
    if (failed == 0) {
        return false;
    }
    logInfo("host", "the start report names %u failed devices", unsigned(failed));
    char title[LINE_BYTES];
    snprintf(title, sizeof title, failed == 1 ? "%u FAULT AT START" : "%u FAULTS AT START",
             unsigned(failed));
    char details[NoticeView::LINES_MAX][LINE_BYTES] = {};
    char more[LINE_BYTES] = {};
    NoticeView::Notice n;
    n.tone = controls::Tone::FAULT;
    n.title = title;
    uint8_t named = 0;
    for (uint8_t t = 0; t < DEVICE_TILES && n.count < REPORT_DEVICES; ++t) {
        if (!tileFailed(t)) {
            continue;
        }
        const Device d =
            host.failedDevices().anyFailed(TILES[t].first) ? TILES[t].first : TILES[t].second;
        snprintf(details[n.count], LINE_BYTES, "Error code %lu. The game goes on without it.",
                 static_cast<unsigned long>(host.failedDevices().code(d)));
        n.lines[n.count] = {controls::Light::FAILED, true, TILES[t].name, details[n.count]};
        n.count = uint8_t(n.count + 1);
        named = uint8_t(named + 1);
    }
    if (failed > named) {
        snprintf(more, sizeof more, "%u more devices failed", unsigned(failed - named));
        n.lines[n.count] = {controls::Light::FAILED, true, more, ""};
        n.count = uint8_t(n.count + 1);
    }
    if (warningList.count() > 0 && n.count < NoticeView::LINES_MAX) {
        WarningEntry first;
        warningList.read(0, first);
        snprintf(warningsText, sizeof warningsText, "%u warnings", unsigned(warningList.count()));
        snprintf(details[n.count], LINE_BYTES, "%.*s", int(LINE_BYTES - 1), first.text);
        n.lines[n.count] = {controls::Light::WARNING, true, warningsText, details[n.count]};
        n.count = uint8_t(n.count + 1);
    }
    n.secondary = "DETAILS";
    notice.build(ScreenAccess::hostLayer(screen), n, noticePressed, this);
    lv_obj_move_foreground(curtain.root());
    current = Stage::REPORT;
    return true;
}

controls::Light HostScreens::tileLight(uint8_t tile) const {
    if (tile >= DEVICE_TILES) {
        return controls::Light::UNCONFIRMED;
    }
    if (tileFailed(tile)) {
        return controls::Light::FAILED;
    }
    const bool watched =
        deviceMonitor.watches(TILES[tile].first) || deviceMonitor.watches(TILES[tile].second);
    return watched && TILES[tile].confirms ? controls::Light::WORKS : controls::Light::UNCONFIRMED;
}

bool HostScreens::tileFailed(uint8_t tile) const {
    return tile < DEVICE_TILES && (host.failedDevices().anyFailed(TILES[tile].first) ||
                                   host.failedDevices().anyFailed(TILES[tile].second));
}

uint8_t HostScreens::failedTiles() const {
    uint8_t n = 0;
    for (uint8_t t = 0; t < DEVICE_TILES; ++t) {
        n = uint8_t(n + (tileFailed(t) ? 1 : 0));
    }
    return n;
}

void HostScreens::openStatus() {
    if (current == Stage::SETTINGS) {
        settingsPage.close();
        showStatus(Stage::SETTINGS);
    } else if (current == Stage::PLAYING) {
        menu.close();
        showStatus(Stage::PLAYING);
    }
}

void HostScreens::showStatus(Stage beneath) {
    statusBeneath = beneath;
    WarningLightsView::Tile tiles[DEVICE_TILES];
    for (uint8_t t = 0; t < DEVICE_TILES; ++t) {
        tiles[t].name = TILES[t].name;
        tiles[t].light = tileLight(t);
    }
    lightsPage.build(ScreenAccess::hostLayer(screen), tiles, DEVICE_TILES, warningList.count(),
                     lightsPressed, this);
    lv_obj_move_foreground(curtain.root());
    current = Stage::STATUS;
}

void HostScreens::openWarnings() {
    if (current != Stage::STATUS || warningList.count() == 0) {
        return;
    }
    WarningsView::Warning list[WarningList::ENTRIES];
    uint8_t n = 0;
    for (uint8_t i = 0; i < warningList.count() && i < WarningList::ENTRIES; ++i) {
        if (!warningList.read(i, shownWarnings[n])) {
            break;
        }
        // The writer's name stands as a word with a capital, such as "Config".
        snprintf(shownSources[n], ID_BYTES, "%s", shownWarnings[n].who);
        shownSources[n][0] = char(toupper(static_cast<unsigned char>(shownSources[n][0])));
        list[n] = {shownSources[n], shownWarnings[n].text, shownWarnings[n].count};
        n = uint8_t(n + 1);
    }
    lightsPage.close();
    warningsPage.build(ScreenAccess::hostLayer(screen), list, n, warningsPressed, this);
    lv_obj_move_foreground(curtain.root());
    current = Stage::WARNINGS;
}

void HostScreens::openTile(uint8_t tile) {
    if (current != Stage::STATUS || !tileFailed(tile)) {
        return;
    }
    char title[LINE_BYTES];
    capitals(TILES[tile].name, title, sizeof title);
    char lines[2][FAULT_LINE_BYTES] = {};
    NoticeView::Notice n;
    n.tone = controls::Tone::FAULT;
    n.title = title;
    const Device devices[] = {TILES[tile].first, TILES[tile].second};
    const uint8_t deviceCount = TILES[tile].first == TILES[tile].second ? 1 : 2;
    for (uint8_t i = 0; i < deviceCount; ++i) {
        const Device d = devices[i];
        if (!host.failedDevices().anyFailed(d)) {
            continue;
        }
        char parts[PARTS_BYTES] = {};
        size_t at = 0;
        uint8_t partCount = 0;
        host.failedDevices().forEach([&](Device device, uint8_t part) {
            if (device != d || at >= sizeof parts) {
                return;
            }
            const int w = snprintf(parts + at, sizeof parts - at, partCount == 0 ? "%u" : ", %u",
                                   unsigned(part));
            at = w > 0 ? at + size_t(w) : at;
            partCount = uint8_t(partCount + 1);
        });
        snprintf(lines[n.count], FAULT_LINE_BYTES, "%s: part%s %s failed, error code %lu",
                 deviceName(d), partCount == 1 ? "" : "s", parts,
                 static_cast<unsigned long>(host.failedDevices().code(d)));
        n.lines[n.count] = {controls::Light::FAILED, true, lines[n.count],
                            "The game goes on without it."};
        n.count = uint8_t(n.count + 1);
    }
    n.modal = true;
    n.width = NoticeView::DIALOG_PX;
    faultDialog.build(ScreenAccess::hostLayer(screen), n, faultPressed, this);
    lv_obj_move_foreground(curtain.root());
}

void HostScreens::openService() {
    if (current != Stage::SETTINGS && current != Stage::CALIBRATING) {
        return;
    }
    settingsPage.close();
    snprintf(firmwareText, sizeof firmwareText, "%s %s", FIRMWARE_VERSION, FIRMWARE_BUILD);
    ServiceView::About about;
    about.firmware = firmwareText;
    switch (config.source()) {
    case Config::Source::FILE:
        about.config = "config.yml read";
        break;
    case Config::Source::MISSING:
        about.config = "no config.yml, every default";
        break;
    default:
        about.config = "config.yml rejected, every default";
        break;
    }
    about.adapterA =
        uint8_t(lround(config.get(ConfigKey::LIGHTING_ADAPTER_A, ServiceView::SMALL_ADAPTER_A,
                                  ServiceView::SMALL_ADAPTER_A, ServiceView::LARGE_ADAPTER_A)));
    servicePage.build(ScreenAccess::hostLayer(screen), about, servicePressed, this);
    lv_obj_move_foreground(curtain.root());
    current = Stage::SERVICE;
}

void HostScreens::calibrate() {
    if (current != Stage::SERVICE) {
        return;
    }
    servicePage.close();
    calibration.start();
    markHeld = false;
    calibratePage.build(ScreenAccess::hostLayer(screen), calibratePressed, this);
    lv_obj_move_foreground(curtain.root());
    current = Stage::CALIBRATING;
}

void HostScreens::followCalibration() {
    switch (calibration.take(touch.reading(), millis())) {
    case TouchCalibration::Step::HELD:
        if (!markHeld) {
            calibratePage.setHeld(true);
            markHeld = true;
        }
        return;
    case TouchCalibration::Step::NEXT:
        calibratePage.setMark(calibration.mark());
        markHeld = false;
        return;
    case TouchCalibration::Step::DONE:
        endCalibration();
        return;
    default:
        return;
    }
}

void HostScreens::endCalibration() {
    Touch::Settings s;
    if (calibration.edges(CalibrateTouchView::MARK_INSET_PX, s)) {
        touch.configure(s);
        const bool kept = config.set(ConfigKey::TOUCH_LEFT_EDGE, s.rawLeft) &&
                          config.set(ConfigKey::TOUCH_RIGHT_EDGE, s.rawRight) &&
                          config.set(ConfigKey::TOUCH_TOP_EDGE, s.rawTop) &&
                          config.set(ConfigKey::TOUCH_BOTTOM_EDGE, s.rawBottom);
        if (kept) {
            save();
        } else {
            logWarning("host", "the config refuses the touch's edges, the next start loses them");
        }
        logInfo("host", "the touch is calibrated: left %u, right %u, top %u, bottom %u",
                unsigned(s.rawLeft), unsigned(s.rawRight), unsigned(s.rawTop),
                unsigned(s.rawBottom));
    } else {
        logWarning("host", "the touch calibration gives edges out of range, the old ones stay");
    }
    calibratePage.close();
    openService();
}

void HostScreens::setAdapter(uint8_t amperes) {
    if (amperes != ServiceView::SMALL_ADAPTER_A && amperes != ServiceView::LARGE_ADAPTER_A) {
        DEBUG_LOG("HostScreens::setAdapter: %u A refused, no adapter of the design\n",
                  unsigned(amperes));
        return;
    }
    if (!config.set(ConfigKey::LIGHTING_ADAPTER_A, amperes)) {
        logWarning("host", "the config refuses %s", ConfigKey::LIGHTING_ADAPTER_A);
        return;
    }
    logInfo("host", "the lights adapter is set to %u A for the next start", unsigned(amperes));
    save();
}

void HostScreens::back() {
    switch (current) {
    case Stage::LEVELS:
        levelsPage.close();
        if (beneath == Stage::PLAYING) {
            current = Stage::PLAYING;
        } else {
            showSettings();
        }
        return;
    case Stage::OPTIONS:
        optionsPage.close();
        showSettings();
        return;
    case Stage::SERVICE:
        servicePage.close();
        showSettings();
        return;
    case Stage::WARNINGS:
        warningsPage.close();
        showStatus(statusBeneath);
        return;
    case Stage::STATUS:
        faultDialog.close();
        lightsPage.close();
        if (statusBeneath == Stage::SETTINGS) {
            showSettings();
        } else if (statusBeneath == Stage::REPORT) {
            proceed();
        } else {
            current = Stage::PLAYING;
        }
        return;
    case Stage::CALIBRATING:
        calibratePage.close();
        openService();
        return;
    case Stage::SETTINGS:
        settingsPage.close();
        showChoice();
        return;
    default:
        return;
    }
}

void HostScreens::setLevel(Level which, int32_t percent) {
    const int32_t held =
        percent < 0 ? 0 : (percent > int32_t(PERCENT) ? int32_t(PERCENT) : percent);
    levels[which] = held;
    if (which == MUSIC || which == EFFECTS) {
        applyVolumes();
        if (which == EFFECTS) {
            preview();
        }
    } else {
        host.brightness(float(levels[PLAYFIELD] / PERCENT), float(levels[AMBIENT] / PERCENT));
    }
    if (!config.set(LEVEL_KEYS[which], held / PERCENT)) {
        logWarning("host", "the config refuses %s", LEVEL_KEYS[which]);
    }
    save();
    showLevels();
}

void HostScreens::setOption(uint8_t option, bool on) {
    if (option == OptionsView::ANIMATED) {
        controls::setAnimated(on);
        config.setSwitch(ConfigKey::HOST_ANIMATED, on);
    } else if (option == OptionsView::BOOT_FILM) {
        config.setSwitch(ConfigKey::HOST_BOOT_FILM, on);
    } else {
        return;
    }
    save();
}

void HostScreens::toggleMute() {
    mute = !mute;
    applyVolumes();
    showLevels();
    games.setMuted(mute);
    config.setSwitch(ConfigKey::HOST_MUTED, mute);
    save();
}

void HostScreens::applyVolumes() {
    const float music = float(levels[MUSIC] / PERCENT) * (themePlaying ? THEME_SHARE : 1);
    sounds.musicVolume(mute ? 0 : music);
    sounds.effectsVolume(mute ? 0 : float(levels[EFFECTS] / PERCENT));
}

void HostScreens::theme(bool on) {
    if (on && !themePlaying) {
        SoundsAccess::machineMusic(sounds, THEME_LAYER, THEME, true);
    }
    themePlaying = on;
    applyVolumes();
}

void HostScreens::preview() {
    sampleDue = true;
    sampleMs = millis();
}

void HostScreens::save() {
    // A save that the last one still holds up starts in a later update().
    savePending = true;
    if (config.save()) {
        savePending = false;
    }
}

void HostScreens::showLevels() {
    snprintf(soundText, sizeof soundText, "%s %ld %%   %s %ld %%", LV_SYMBOL_AUDIO,
             static_cast<long>(levels[MUSIC]), LV_SYMBOL_BELL, static_cast<long>(levels[EFFECTS]));
    snprintf(lightsText, sizeof lightsText, "%s %ld %%   %s %ld %%", controls::ICON_BULB,
             static_cast<long>(levels[PLAYFIELD]), controls::ICON_SUN,
             static_cast<long>(levels[AMBIENT]));
    const uint8_t failed = failedTiles();
    const uint8_t warnings = warningList.count();
    if (failed == 0 && warnings == 0) {
        snprintf(statusText, sizeof statusText, "All work");
    } else {
        snprintf(statusText, sizeof statusText, "%u failed, %u warnings", unsigned(failed),
                 unsigned(warnings));
    }
    EdgeMenuView::Status s;
    s.sound = soundText;
    s.lights = lightsText;
    s.devices = statusText;
    s.fault = anyFailed();
    s.muted = mute;
    menu.show(s);
}

void HostScreens::loadSaved(Game* const* games, size_t count) {
    savedGames = games;
    savedCount = uint8_t(count < MAX_GAMES ? count : MAX_GAMES);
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
        listKnown[i] = readWhole(path, scoresText, sizeof scoresText, n) &&
                       taken(path, n == 0 ? FileRead::READ : lists[i].read(scoresText, n));
    }
}

bool HostScreens::readWhole(const char* path, char* text, size_t room, size_t& bytes) {
    FileRequest r;
    FileSystemAccess::openFull(files, path).read(0, text, room, r);
    if (!r.wait() || r.fileSize() > room) {
        logWarning("host", "%s cannot be read whole, so it stays as it is", path);
        return false;
    }
    bytes = r.bytes();
    return true;
}

bool HostScreens::taken(const char* path, FileRead result) {
    if (result == FileRead::NO_HEAP) {
        logWarning("host", "the heap has no room to read %s, so it stays as it is", path);
    } else if (result == FileRead::BROKEN) {
        logWarning("host", "%s is broken, so it stays as it is", path);
    }
    return result == FileRead::READ;
}

void HostScreens::loadScores(const Game& game) {
    if (strcmp(scoresId, game.id()) == 0) {
        return;
    }
    snprintf(scoresId, sizeof scoresId, "%s", game.id());
    snprintf(scoresPath, sizeof scoresPath, "%s/%s/%s", GAMES_DIRECTORY, game.id(),
             HIGH_SCORES_FILE);
    listIndex = MAX_GAMES;
    for (uint8_t i = 0; i < savedCount; ++i) {
        if (savedGames[i] == &game) {
            listIndex = i;
        }
    }
    scores = listIndex < MAX_GAMES ? lists[listIndex] : HighScoreList{};
}

void HostScreens::startPostGame() {
    ended = nullptr;
    for (size_t i = 0; i < host.allGameCount(); ++i) {
        if (host.allGames()[i] == host.game()) {
            ended = host.allGames()[i];
        }
    }
    menu.close();
    status.close();
    toast.close();
    const uint8_t n = ended->players();
    players = n < HighScoreList::PLAYERS ? n : HighScoreList::PLAYERS;
    GameOverView::Player results[HighScoreList::PLAYERS];
    for (uint8_t p = 0; p < players; ++p) {
        endScores[p] = ended->score(p);
    }
    scores.enter(endScores, players, places);
    for (uint8_t p = 0; p < players; ++p) {
        results[p] = {uint32_t(endScores[p] > 0 ? endScores[p] : 0), places[p]};
    }
    logInfo("host", "%s is over", ended->id());
    gameOver.build(ScreenAccess::hostLayer(screen), results, players, overPressed, this);
    lv_obj_move_foreground(curtain.root());
    asking = 0;
    current = Stage::GAME_OVER;
    stageMs = millis();
}

void HostScreens::goOn() {
    if (current != Stage::GAME_OVER) {
        return;
    }
    gameOver.close();
    askName();
}

void HostScreens::askName() {
    if (asking >= players) {
        finishNames();
        return;
    }
    NameFor who;
    who.player = uint8_t(asking + 1);
    who.place = places[asking];
    who.score = uint32_t(endScores[asking] > 0 ? endScores[asking] : 0);
    bool lit = false;
    choiceCount = names.choices(asking, choices, lit);
    lv_obj_t* layer = ScreenAccess::hostLayer(screen);
    // Without a known name the keyboard shows at once.
    if (choiceCount == 0) {
        namePage.build(layer, who, namePressed, this);
        current = Stage::NAMING;
    } else {
        choosePage.build(layer, who, choices, choiceCount, lit, choosePressed, this);
        current = Stage::CHOOSING;
    }
    lv_obj_move_foreground(curtain.root());
    stageMs = millis();
}

void HostScreens::chooseName(uint8_t index) {
    if (current != Stage::CHOOSING || index >= choiceCount) {
        return;
    }
    named(choices[index]);
}

void HostScreens::otherName() {
    if (current != Stage::CHOOSING) {
        return;
    }
    choosePage.close();
    NameFor who;
    who.player = uint8_t(asking + 1);
    who.place = places[asking];
    who.score = uint32_t(endScores[asking] > 0 ? endScores[asking] : 0);
    namePage.build(ScreenAccess::hostLayer(screen), who, namePressed, this);
    lv_obj_move_foreground(curtain.root());
    current = Stage::NAMING;
    stageMs = millis();
}

void HostScreens::enterName(const char* name) {
    if (current != Stage::NAMING) {
        return;
    }
    named(isName(name) ? name : nullptr);
}

void HostScreens::skipName() {
    if (current != Stage::CHOOSING && current != Stage::NAMING) {
        return;
    }
    named(nullptr);
}

void HostScreens::named(const char* name) {
    // The name may lie in the known names, which entered() changes.
    char copy[NAME_BYTES] = {};
    if (name != nullptr) {
        snprintf(copy, sizeof copy, "%s", name);
        names.entered(asking, copy);
        scores.name(places[asking], copy);
    }
    choosePage.close();
    namePage.close();
    asking = uint8_t(asking + 1);
    askName();
}

void HostScreens::finishNames() {
    // The lists last until power-off, also where the card does not take them.
    const bool listSaved = listIndex < MAX_GAMES && listKnown[listIndex];
    if (listIndex < MAX_GAMES) {
        lists[listIndex] = scores;
    }
    for (uint8_t k = 0; k < cardCount; ++k) {
        if (cardGame[k] == ended) {
            cards[k].highScore = scores.best();
        }
    }
    current = Stage::SAVING;
    if (card.failed().parts != 0) {
        return;
    }
    size_t n = 0;
    if (!listSaved) {
        DEBUG_LOG("HostScreens: %s was not read, so it is not written\n", scoresPath);
    } else if (scores.write(scoresText, sizeof scoresText, n)) {
        writeFile(scoresPath, scoresText, n, scoresRequest);
    } else {
        logWarning("host", "%s takes more than %u bytes, so it is not saved", scoresPath,
                   unsigned(sizeof scoresText));
    }
    if (!namesKnown) {
        DEBUG_LOG("HostScreens: %s was not read, so it is not written\n", NAMES_FILE);
    } else if (names.write(namesText, sizeof namesText, n)) {
        writeFile(NAMES_FILE, namesText, n, namesRequest);
    } else {
        logWarning("host", "%s takes more than %u bytes, so it is not saved", NAMES_FILE,
                   unsigned(sizeof namesText));
    }
}

void HostScreens::writeFile(const char* path, const char* text, size_t bytes, FileRequest& r) {
    if (r.status() == FileStatus::PENDING) {
        logWarning("host", "%s is not saved, since its last request has not ended", path);
        return;
    }
    FileSystemAccess::openFull(files, path).rewrite(text, bytes, r);
}

void HostScreens::showHighScores() {
    host.stop();
    controls::holdTurning(false);
    HighScoresView::Entry rows[HighScoreList::PLACES];
    for (uint8_t i = 0; i < scores.count(); ++i) {
        rows[i] = {scores.entry(i).name, scores.entry(i).score, scores.entry(i).fresh};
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
        for (uint8_t p = 0; p < players && at < sizeof othersText; ++p) {
            char digits[View::SCORE_CHARS];
            View::score(uint32_t(endScores[p] > 0 ? endScores[p] : 0), digits);
            const int w = players == 1
                              ? snprintf(othersText, sizeof othersText, "Your score %s", digits)
                              : snprintf(othersText + at, sizeof othersText - at, "%sP%u %s",
                                         p == 0 ? "" : "   ", unsigned(p + 1), digits);
            at += w > 0 ? size_t(w) : 0;
        }
        others = othersText;
    }
    capitals(ended->title(), gameName, sizeof gameName);
    scoresPage.build(ScreenAccess::hostLayer(screen), gameName, rows, scores.count(), others,
                     PLAY_AGAIN_S, scoresPressed, this);
    lv_obj_move_foreground(curtain.root());
    secondsShown = PLAY_AGAIN_S;
    current = Stage::HIGH_SCORES;
    stageMs = millis();
}

void HostScreens::afterScores(bool again) {
    if (current != Stage::HIGH_SCORES) {
        return;
    }
    if (again) {
        starting = ended;
        closeCurtain(ended->title(), Stage::CLOSING);
    } else {
        closeCurtain(CHOICE_PLAQUE, Stage::RETURNING);
    }
}

void HostScreens::overPressed(uint8_t action, int32_t value, void* context) {
    (void)action;
    (void)value;
    static_cast<HostScreens*>(context)->goOn();
}

void HostScreens::choosePressed(uint8_t action, int32_t value, void* context) {
    HostScreens* self = static_cast<HostScreens*>(context);
    if (action == ChooseNameView::NAME && value >= 0) {
        self->chooseName(uint8_t(value));
    } else if (action == ChooseNameView::OTHER) {
        self->otherName();
    } else {
        self->skipName();
    }
}

void HostScreens::namePressed(uint8_t action, int32_t value, void* context) {
    (void)value;
    HostScreens* self = static_cast<HostScreens*>(context);
    if (action == NameView::KEY) {
        // Every key counts as a touch, so the wait for the name starts again.
        self->stageMs = millis();
    } else if (action == NameView::OK) {
        self->enterName(self->namePage.name());
    } else {
        self->skipName();
    }
}

void HostScreens::scoresPressed(uint8_t action, int32_t value, void* context) {
    (void)value;
    static_cast<HostScreens*>(context)->afterScores(action == HighScoresView::PLAY_AGAIN);
}

void HostScreens::gamesPressed(uint8_t action, int32_t value, void* context) {
    HostScreens* self = static_cast<HostScreens*>(context);
    if (action == GamesView::PLAY && value >= 0) {
        self->play(uint8_t(value));
    } else if (action == GamesView::SHOWN && value >= 0) {
        self->turned(uint8_t(value));
    } else if (action == GamesView::SETTINGS) {
        self->openSettings();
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

void HostScreens::settingsPressed(uint8_t action, int32_t value, void* context) {
    (void)value;
    HostScreens* self = static_cast<HostScreens*>(context);
    switch (action) {
    case SettingsView::BACK:
        self->back();
        return;
    case SettingsView::SOUND:
        self->openLevels(true);
        return;
    case SettingsView::LIGHTS:
        self->openLevels(false);
        return;
    case SettingsView::OPTIONS:
        self->openOptions();
        return;
    case SettingsView::SERVICE:
        self->openService();
        return;
    case SettingsView::STATUS:
        self->openStatus();
        return;
    default:
        return;
    }
}

void HostScreens::levelsPressed(uint8_t action, int32_t value, void* context) {
    HostScreens* self = static_cast<HostScreens*>(context);
    if (action == LevelsView::BACK) {
        self->back();
        return;
    }
    const bool first = action == LevelsView::FIRST;
    if (self->levelsSound) {
        self->setLevel(first ? MUSIC : EFFECTS, value);
    } else {
        self->setLevel(first ? PLAYFIELD : AMBIENT, value);
    }
}

void HostScreens::servicePressed(uint8_t action, int32_t value, void* context) {
    HostScreens* self = static_cast<HostScreens*>(context);
    switch (action) {
    case ServiceView::BACK:
        self->back();
        return;
    case ServiceView::CALIBRATE:
        self->calibrate();
        return;
    case ServiceView::ADAPTER:
        self->setAdapter(uint8_t(value));
        return;
    default:
        // The ball sensors are recorded once the IR sensing driver runs.
        DEBUG_LOG("HostScreens: Service's action %u leads nowhere yet\n", unsigned(action));
        return;
    }
}

void HostScreens::lightsPressed(uint8_t action, int32_t value, void* context) {
    HostScreens* self = static_cast<HostScreens*>(context);
    if (action == WarningLightsView::BACK) {
        self->back();
    } else if (action == WarningLightsView::TILE && value >= 0) {
        self->openTile(uint8_t(value));
    } else if (action == WarningLightsView::WARNINGS) {
        self->openWarnings();
    }
}

void HostScreens::warningsPressed(uint8_t action, int32_t value, void* context) {
    (void)value;
    if (action == WarningsView::BACK) {
        static_cast<HostScreens*>(context)->back();
    }
}

void HostScreens::faultPressed(uint8_t action, int32_t value, void* context) {
    (void)action;
    (void)value;
    static_cast<HostScreens*>(context)->faultDialog.close();
}

void HostScreens::calibratePressed(uint8_t action, int32_t value, void* context) {
    (void)value;
    if (action == CalibrateTouchView::CANCEL) {
        static_cast<HostScreens*>(context)->back();
    }
}

void HostScreens::optionsPressed(uint8_t action, int32_t value, void* context) {
    HostScreens* self = static_cast<HostScreens*>(context);
    if (action == OptionsView::BACK) {
        self->back();
        return;
    }
    self->setOption(action, value != 0);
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
    default:
        return;
    }
}
