#include "host/settings-pages.h"
#include "host/game-pages.h"
#include "components/config-keys.h"
#include "core/version.h"
#include "game/game-drain.h"
#include "game/rules/interpreter/game-definition.h"
#include "game/rules/interpreter/rule-figures.h"
#include "host/device-tiles.h"
#include "host/fault-causes.h"
#include "host/post-game-pages.h"
#include "host/sounds-access.h"
#include "logging/debug-log.h"
#include "logging/logger.h"
#include <Arduino.h>
#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

constexpr double PERCENT = 100;       // a level's full range on its slider
constexpr bool ANIMATED_ON = true;    // host.animated's default
constexpr bool MUTED_OFF = false;     // host.muted's default
constexpr bool BOOT_FILM_ON = true;   // host.boot_film's default
constexpr bool REPLAYS_ON = true;     // host.replays' default
/// The config's key of each level, in the order of SettingsPages::Level
const char* const LEVEL_KEYS[] = {ConfigKey::AUDIO_MUSIC_VOLUME, ConfigKey::AUDIO_EFFECTS_VOLUME,
                                  ConfigKey::LAMPS_PLAYFIELD_BRIGHTNESS,
                                  ConfigKey::LAMPS_AMBIENT_BRIGHTNESS,
                                  ConfigKey::BACKLIGHT_BRIGHTNESS};
/// The default of each level, from 0 to 1, in the same order
const double LEVEL_DEFAULTS[] = {Sounds::MUSIC_VOLUME, Sounds::EFFECTS_VOLUME, 1, 1,
                                 Backlight::LEVEL_DEFAULT};
constexpr float THEME_SHARE = 0.75f;       // the music's level under the game choice, quieter
constexpr char SAMPLE[] = "bumper.wav";    // the effect the effects' level plays in /audio/
constexpr uint32_t SAMPLE_REST_MS = 250;   // the effects' level rests this long before its sample
constexpr size_t PARTS_BYTES = 48;         // a failed device's parts, such as "0, 3, 7"
constexpr size_t FAULT_LINE_BYTES = 128;   // a line of a failed device's dialog
static_assert(GameListView::ROWS >= PostGamePages::MAX_GAMES, "the list holds every game");
static_assert(GameSettingsView::PLACES == HighScoreList::PLACES, "STATS shows the whole list");
static_assert(GameSettingsView::RECORDS == HighScoreList::CATEGORIES, "STATS shows every record");
static_assert(RuleCardView::LINES == GameDefinition::CARD_LINES, "the card shows every line");
constexpr char DOT[] = " \u00B7 ";   // the middle dot between the parts of the card's heading
static_assert(deviceTiles::COUNT <= WarningLightsView::TILES_MAX,
              "the warning lights hold every device's tile");

/// Copies @p from into @p to in capitals, cut to fit.
static void capitals(const char* from, char* to, size_t room) {
    size_t i = 0;
    for (; from[i] != '\0' && i + 1 < room; ++i) {
        to[i] = char(toupper(static_cast<unsigned char>(from[i])));
    }
    to[i] = '\0';
}

SettingsPages::SettingsPages(PageStack& stack, GameHost& host, Config& config, Sounds& sounds,
                             Touch& touch, Backlight& backlight, EdgeMenuView& menu)
    : stack(stack), host(host), config(config), sounds(sounds), touch(touch), backlight(backlight),
      menu(menu), settingsPage(*this), levelsPage(*this), extrasPage(*this), listPage(*this),
      gamePage(*this), servicePage(*this), calibratePage(*this), sensorsPage(*this),
      recordPage(*this), statusPage(*this), warningsPage(*this), rulesPage(*this) {}

void SettingsPages::begin() {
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
}

void SettingsPages::update() {
    if (savePending && config.save()) {
        savePending = false;
    }
    if (sampleDue && millis() - sampleMs >= SAMPLE_REST_MS) {
        SoundsAccess::machineEffect(sounds, SAMPLE);
        sampleDue = false;
    }
}

void SettingsPages::openSettings(Game* const* games, uint8_t count) {
    rowCount = 0;
    for (uint8_t i = 0; games != nullptr && i < count && rowCount < GameListView::ROWS; ++i) {
        if (games[i] != nullptr) {
            rowGame[rowCount++] = games[i];
        }
    }
    snprintf(gamesText, sizeof gamesText, rowCount == 1 ? "%u game" : "%u games",
             unsigned(rowCount));
    settingsGame = nullptr;
    stack.push(settingsPage);
}

void SettingsPages::openGameList() {
    stack.push(listPage);
}

void SettingsPages::openGame(uint8_t i) {
    if (i >= rowCount) {
        DEBUG_LOG("SettingsPages::openGame: no game in row %u\n", unsigned(i));
        return;
    }
    settingsGame = rowGame[i];
    if (settingsGame->settingCount() > 0 && !settingsGame->readSettings(host.files(), nullptr)) {
        logWarning("host", "%s: the settings could not be read", settingsGame->id());
    }
    if (!settingsGame->readStats(host.files(), nullptr)) {
        logWarning("host", "%s: the statistics could not be read", settingsGame->id());
    }
    gamePage.onStats = settingsGame->settingCount() == 0;
    stack.push(gamePage);
}

void SettingsPages::openStats(Game& game) {
    settingsGame = &game;
    if (game.settingCount() > 0 && !game.readSettings(host.files(), nullptr)) {
        logWarning("host", "%s: the settings could not be read", game.id());
    }
    if (!game.readStats(host.files(), nullptr)) {
        logWarning("host", "%s: the statistics could not be read", game.id());
    }
    gamePage.onStats = true;
    stack.push(gamePage);
}

void SettingsPages::defaultSettings() {
    if (settingsGame == nullptr || stack.top() != &gamePage) {
        return;
    }
    for (uint8_t i = 0; i < settingsGame->settingCount(); ++i) {
        GameSetting s;
        if (settingsGame->setting(i, s)) {
            settingsGame->changeSetting(i, s.start);
        }
    }
    if (!settingsGame->writeSettings(host.files(), nullptr)) {
        logWarning("host", "%s: the settings could not be written", settingsGame->id());
    }
    for (uint8_t i = 0; i < settingsGame->settingCount(); ++i) {
        gamePage.show(i);
    }
    if (changedFn != nullptr) {
        changedFn(*settingsGame, changedContext);
    }
}

void SettingsPages::askReset() {
    if (settingsGame != nullptr && stack.top() == &gamePage) {
        gamePage.ask();
    }
}

void SettingsPages::answerReset(bool reset) {
    if (!gamePage.asking() || settingsGame == nullptr) {
        return;
    }
    if (reset) {
        const bool scoresGone = scores == nullptr || scores->resetScores(*settingsGame);
        const bool valuesGone = settingsGame->resetStats(host.files(), nullptr);
        if (scoresGone && valuesGone) {
            logInfo("host", "%s: the statistics are reset", settingsGame->id());
        } else {
            logWarning("host", "%s: the card keeps part of the statistics", settingsGame->id());
        }
    }
    gamePage.answered(reset);
}

void SettingsPages::stepSetting(uint8_t i) {
    GameSetting s;
    if (settingsGame == nullptr || !settingsGame->setting(i, s)) {
        DEBUG_LOG("SettingsPages::stepSetting: no setting %u\n", unsigned(i));
        return;
    }
    const int32_t value = settingsGame->settingValue(i);
    settingsGame->changeSetting(i, value >= s.max ? s.min : value + 1);
    if (!settingsGame->writeSettings(host.files(), nullptr)) {
        logWarning("host", "%s: the settings could not be written", settingsGame->id());
    }
    gamePage.show(i);
    if (changedFn != nullptr) {
        changedFn(*settingsGame, changedContext);
    }
}

void SettingsPages::openRules(Game* game) {
    // A running game keeps its rules bound, so its card shows without a read that would bind
    // another game of the card.
    const Game* running = host.game();
    if (running != nullptr) {
        rulesPage.game = running;
    } else if (game != nullptr) {
        if (!game->readRules(host.files(), nullptr)) {
            DEBUG_LOG("SettingsPages::openRules: %s no longer reads\n", game->id());
        }
        rulesPage.game = game;
    } else {
        return;
    }
    stack.push(rulesPage);
}

void SettingsPages::openLevels(bool sound) {
    levelsPage.sound = sound;
    stack.push(levelsPage);
}

void SettingsPages::openExtras() {
    stack.push(extrasPage);
}

void SettingsPages::openService() {
    stack.push(servicePage);
}

void SettingsPages::openStatus() {
    stack.push(statusPage);
}

void SettingsPages::openTile(uint8_t tile) {
    // A device's tile leads to its station outside a game, as a pinball machine's switch test
    // starts from its status page.
    if (test != nullptr && host.game() == nullptr && test->hasStation(tile) &&
        test->openStation(stack, tile)) {
        return;
    }
    statusPage.openTile(tile);
}

void SettingsPages::useTest(TestEntry& entry) {
    test = &entry;
    entry.calibrateWith(calibrateFor, this);
}

void SettingsPages::openTest() {
    if (test == nullptr || !test->openMenu(stack)) {
        DEBUG_LOG("SettingsPages: the operator test does not open\n");
    }
}

void SettingsPages::useRecording(SensorRecording& r) {
    recording = &r;
}

void SettingsPages::openSensors() {
    if (recording == nullptr || !stack.push(sensorsPage)) {
        DEBUG_LOG("SettingsPages: the ball sensors do not open\n");
    }
}

void SettingsPages::calibrateFor(void* context) {
    static_cast<SettingsPages*>(context)->calibrate();
}

void SettingsPages::openWarnings() {
    if (warningList.count() == 0) {
        return;
    }
    stack.push(warningsPage);
}

void SettingsPages::calibrate() {
    stack.push(calibratePage);
}

void SettingsPages::setAdapter(uint8_t amperes) {
    if (amperes != ServiceView::SMALL_ADAPTER_A && amperes != ServiceView::LARGE_ADAPTER_A) {
        DEBUG_LOG("SettingsPages::setAdapter: %u A refused, no adapter of the design\n",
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

void SettingsPages::setLevel(Level which, int32_t percent) {
    const int32_t held =
        percent < 0 ? 0 : (percent > int32_t(PERCENT) ? int32_t(PERCENT) : percent);
    levels[which] = held;
    if (which == MUSIC || which == EFFECTS) {
        applyVolumes();
        if (which == EFFECTS) {
            preview();
        }
    } else if (which == SCREEN) {
        backlight.setLevel(float(held / PERCENT));
    } else {
        host.brightness(float(levels[PLAYFIELD] / PERCENT), float(levels[AMBIENT] / PERCENT));
    }
    if (!config.set(LEVEL_KEYS[which], held / PERCENT)) {
        logWarning("host", "the config refuses %s", LEVEL_KEYS[which]);
    }
    save();
    showLevels();
}

void SettingsPages::setExtra(uint8_t extra, bool on) {
    if (extra == ExtrasView::ANIMATED) {
        controls::setAnimated(on);
        config.setSwitch(ConfigKey::HOST_ANIMATED, on);
    } else if (extra == ExtrasView::BOOT_FILM) {
        config.setSwitch(ConfigKey::HOST_BOOT_FILM, on);
    } else if (extra == ExtrasView::REPLAYS) {
        config.setSwitch(ConfigKey::HOST_REPLAYS, on);
    } else {
        return;
    }
    save();
}

bool SettingsPages::bootFilm() const {
    return config.get(ConfigKey::HOST_BOOT_FILM, BOOT_FILM_ON);
}

bool SettingsPages::replays() const {
    return config.get(ConfigKey::HOST_REPLAYS, REPLAYS_ON);
}

void SettingsPages::toggleMute() {
    mute = !mute;
    applyVolumes();
    showLevels();
    config.setSwitch(ConfigKey::HOST_MUTED, mute);
    save();
}

void SettingsPages::musicUnderChoice(bool on) {
    theme = on;
    applyVolumes();
}

void SettingsPages::applyVolumes() {
    const float music = float(levels[MUSIC] / PERCENT) * (theme ? THEME_SHARE : 1);
    sounds.musicVolume(mute ? 0 : music);
    sounds.effectsVolume(mute ? 0 : float(levels[EFFECTS] / PERCENT));
}

void SettingsPages::preview() {
    sampleDue = true;
    sampleMs = millis();
}

void SettingsPages::save() {
    // A save that the last one still holds up starts in a later update().
    savePending = true;
    if (config.save()) {
        savePending = false;
    }
}

void SettingsPages::showLevels() {
    snprintf(soundText, sizeof soundText, "%s %ld %%   %s %ld %%", LV_SYMBOL_AUDIO,
             static_cast<long>(levels[MUSIC]), LV_SYMBOL_BELL, static_cast<long>(levels[EFFECTS]));
    snprintf(lightsText, sizeof lightsText, "%s %ld %%   %s %ld %%", controls::ICON_BULB,
             static_cast<long>(levels[PLAYFIELD]), controls::ICON_SUN,
             static_cast<long>(levels[AMBIENT]));
    const uint8_t failed = deviceTiles::failedCount(host.failedDevices());
    const uint8_t warnings = warningList.count();
    if (failed == 0 && warnings == 0) {
        snprintf(statusText, sizeof statusText, "All work");
    } else {
        snprintf(statusText, sizeof statusText, "%u failed, %u %s", unsigned(failed),
                 unsigned(warnings), warnings == 1 ? "warning" : "warnings");
    }
    EdgeMenuView::Status s;
    s.sound = soundText;
    s.lights = lightsText;
    s.devices = statusText;
    s.fault = deviceTiles::anyFailed(host.failedDevices());
    s.muted = mute;
    menu.show(s);
}

// ---- Menu

void SettingsPages::SettingsPage::open(lv_obj_t* layer) {
    SettingsView::State s;
    s.sound = owner.soundText;
    s.lights = owner.lightsText;
    s.status = owner.statusText;
    s.fault = deviceTiles::anyFailed(owner.host.failedDevices());
    s.extras = controls::isAnimated() ? "Background turns" : "Background stands";
    s.games = owner.gamesText;
    view.build(layer, s, pressed, this);
}

void SettingsPages::SettingsPage::pressed(uint8_t action, int32_t value, void* context) {
    (void)value;
    SettingsPages& owner = static_cast<SettingsPage*>(context)->owner;
    switch (action) {
    case SettingsView::BACK:
        owner.stack.pop();
        return;
    case SettingsView::SOUND:
        owner.openLevels(true);
        return;
    case SettingsView::LIGHTS:
        owner.openLevels(false);
        return;
    case SettingsView::EXTRAS:
        owner.openExtras();
        return;
    case SettingsView::SERVICE:
        owner.openService();
        return;
    case SettingsView::STATUS:
        owner.openStatus();
        return;
    case SettingsView::GAMES:
        owner.openGameList();
        return;
    default:
        return;
    }
}

// ---- The games of Game settings

void SettingsPages::GameListPage::open(lv_obj_t* layer) {
    for (uint8_t i = 0; i < owner.rowCount; ++i) {
        const Game& game = *owner.rowGame[i];
        const uint8_t n = game.settingCount();
        if (n == 0) {
            snprintf(details[i], sizeof details[i], "No settings, stats only");
        } else {
            snprintf(details[i], sizeof details[i], n == 1 ? "%u setting" : "%u settings",
                     unsigned(n));
        }
        rows[i].title = game.title();
        rows[i].detail = details[i];
    }
    view.build(layer, rows, owner.rowCount, pressed, this);
}

void SettingsPages::GameListPage::pressed(uint8_t action, int32_t value, void* context) {
    SettingsPages& owner = static_cast<GameListPage*>(context)->owner;
    if (action == GameListView::BACK) {
        owner.stack.pop();
    } else if (action == GameListView::GAME && value >= 0) {
        owner.openGame(uint8_t(value));
    }
}

// ---- A game's settings and statistics

static_assert(GameSettingsView::ROWS == GameDefinition::SETTINGS, "a row for each setting");

void SettingsPages::GameSettingsPage::open(lv_obj_t* layerIn) {
    layer = layerIn;
    Game& game = *owner.settingsGame;
    // The header shows the game's name in capitals, as the game choice does.
    size_t n = 0;
    for (const char* c = game.title(); *c != '\0' && n + 1 < sizeof title; ++c) {
        title[n++] = char(toupper(static_cast<unsigned char>(*c)));
    }
    title[n] = '\0';
    const uint8_t count =
        game.settingCount() < GameSettingsView::ROWS ? game.settingCount() : GameSettingsView::ROWS;
    for (uint8_t i = 0; i < count; ++i) {
        GameSetting s;
        game.setting(i, s);
        rows[i].label = s.label;
        rows[i].value = values[i];
        show(i);
    }
    takeStats();
    view.build(layer, title, rows, count, stats, onStats, pressed, this);
}

void SettingsPages::GameSettingsPage::close() {
    dialog.close();
    view.close();
}

void SettingsPages::GameSettingsPage::takeStats() {
    Game& game = *owner.settingsGame;
    if (owner.scores == nullptr || !owner.scores->scoresOf(game, list)) {
        list.clear();
    }
    stats = GameSettingsView::Stats{};
    for (uint8_t i = 0; i < list.count() && i < GameSettingsView::PLACES; ++i) {
        entries[i] = {list.entry(i).name, list.entry(i).score};
        stats.entryCount = uint8_t(i + 1);
    }
    for (uint8_t i = 0; i < list.champions() && i < GameSettingsView::RECORDS; ++i) {
        const HighScoreList::Champion& c = list.champion(i);
        records[i] = {c.title, c.name, c.value};
        stats.recordCount = uint8_t(i + 1);
    }
    for (uint8_t i = 0; i < game.statCount() && i < GameSettingsView::STATS; ++i) {
        GameStat s;
        if (!game.stat(i, s)) {
            break;
        }
        kept[i] = {s.title, s.value};
        stats.valueCount = uint8_t(i + 1);
    }
    stats.entries = entries;
    stats.records = records;
    stats.values = kept;
    stats.times = list.byTime();
}

void SettingsPages::GameSettingsPage::ask() {
    if (!view.isOpen() || dialog.isOpen()) {
        return;
    }
    snprintf(question, sizeof question,
             "Deletes the high scores, the champions and the counts of %s for good.", title);
    NoticeView::Notice n;
    n.tone = controls::Tone::FAULT;
    n.title = "RESET STATS?";
    n.lines[0] = {controls::Light::WORKS, false, question, ""};
    n.count = 1;
    n.primary = "RESET";
    n.primaryPlaque = controls::Plaque::RED;
    n.secondary = "CANCEL";
    n.modal = true;
    n.width = NoticeView::DIALOG_PX;
    dialog.build(layer, n, dialogPressed, this);
    owner.stack.raise();
}

void SettingsPages::GameSettingsPage::answered(bool reset) {
    dialog.close();
    if (!reset) {
        return;
    }
    // The page is built anew, so STATS shows the empty list.
    view.close();
    onStats = true;
    open(layer);
    owner.stack.raise();
}

void SettingsPages::GameSettingsPage::dialogPressed(uint8_t action, int32_t value, void* context) {
    (void)value;
    static_cast<GameSettingsPage*>(context)->owner.answerReset(action == NoticeView::PRIMARY);
}

void SettingsPages::GameSettingsPage::show(uint8_t i) {
    Game* game = owner.settingsGame;
    GameSetting s;
    if (game == nullptr || i >= GameSettingsView::ROWS || !game->setting(i, s)) {
        return;
    }
    const int32_t value = game->settingValue(i);
    if (s.options != nullptr) {
        snprintf(values[i], VALUE_BYTES, "%s", s.options[value - s.min]);
    } else {
        snprintf(values[i], VALUE_BYTES, "%ld", long(value));
    }
    rows[i].changed = value != s.start;
    view.show(i, values[i], rows[i].changed);
}

void SettingsPages::GameSettingsPage::pressed(uint8_t action, int32_t value, void* context) {
    SettingsPages& owner = static_cast<GameSettingsPage*>(context)->owner;
    if (action == GameSettingsView::BACK) {
        owner.stack.pop();
    } else if (action == GameSettingsView::SETTING && value >= 0) {
        owner.stepSetting(uint8_t(value));
    } else if (action == GameSettingsView::RESET) {
        owner.askReset();
    } else if (action == GameSettingsView::DEFAULTS) {
        owner.defaultSettings();
    }
}

// ---- A game's rule card

void SettingsPages::RulesPage::open(lv_obj_t* layer) {
    RuleCardView::Card c;
    // The heading names the game in capitals, its balls and its players, as an apron card does.
    capitals(game->title(), heading, sizeof heading);
    const size_t n = strlen(heading);
    const GameDefinition* d = game->rules();
    const uint8_t balls = game->ballsEach();
    if (d != nullptr && balls > 0 && n < sizeof heading) {
        const unsigned players = d->players;
        snprintf(heading + n, sizeof heading - n, "%s%u BALL%s%s%s%u PLAYER%s", DOT,
                 unsigned(balls), balls == 1 ? "" : "S", DOT, players > 1 ? "1 TO " : "", players,
                 players == 1 ? "" : "S");
    }
    c.heading = heading;
    const uint8_t count = d == nullptr ? 0 : d->cardCount;
    // The texts give the figures in braces with the values the game plays with.
    int32_t settings[GameDefinition::SETTINGS] = {};
    for (uint8_t i = 0; d != nullptr && i < d->settingCount; ++i) {
        settings[i] = game->settingValue(i);
    }
    uint8_t picks[GameDefinition::OPTIONS] = {};
    for (uint8_t i = 0; d != nullptr && i < d->optionCount; ++i) {
        picks[i] = game->pick(i);
    }
    c.count = 0;
    // A line whose condition fails for the picked options stays off the card.
    for (uint8_t k = 0; k < count && c.count < RuleCardView::LINES; ++k) {
        if (!game->showsCardLine(k)) {
            continue;
        }
        const uint8_t i = c.count;
        const GameDefinition::CardLine& line = d->card[k];
        uint8_t explored = GameDefinition::GAME;
        for (uint8_t m = 0; m < d->modeCount && line.explore != nullptr; ++m) {
            if (strcmp(d->modes[m].name, line.explore) == 0) {
                explored = m;
                break;
            }
        }
        fillFigures(*d, settings, picks, explored, line.text != nullptr ? line.text : "", texts[i],
                    sizeof texts[i]);
        lines[i] = {line.title, texts[i]};
        c.count = uint8_t(i + 1);
    }
    c.lines = lines;
    c.inGame = owner.host.game() != nullptr;
    c.lists = owner.gamePages != nullptr;
    view.build(layer, c, pressed, this);
}

void SettingsPages::RulesPage::pressed(uint8_t action, int32_t value, void* context) {
    (void)value;
    RulesPage* self = static_cast<RulesPage*>(context);
    if (action == RuleCardView::BACK) {
        self->owner.stack.pop();
    } else if (action == RuleCardView::LISTS && self->owner.gamePages != nullptr &&
               self->game != nullptr && self->owner.host.game() == nullptr) {
        // The rule card's game is the game the lists show, which no game runs over.
        self->owner.gamePages->openLists(*const_cast<Game*>(self->game));
    }
}

// ---- Sound and Lights

void SettingsPages::LevelsPage::open(lv_obj_t* layer) {
    LevelsView::Levels l;
    l.title = sound ? "SOUND" : "LIGHTS";
    l.fill = sound ? controls::Fill::SOUND : controls::Fill::LIGHT;
    l.names[0] = sound ? "MUSIC" : "PLAYFIELD";
    l.names[1] = sound ? "EFFECTS" : "AMBIENT";
    l.values[0] = owner.levels[sound ? MUSIC : PLAYFIELD];
    l.values[1] = owner.levels[sound ? EFFECTS : AMBIENT];
    if (!sound) {
        l.count = LevelsView::MOST;
        l.names[2] = "SCREEN";
        l.values[2] = owner.levels[SCREEN];
    }
    view.build(layer, l, pressed, this);
}

void SettingsPages::LevelsPage::pressed(uint8_t action, int32_t value, void* context) {
    LevelsPage* self = static_cast<LevelsPage*>(context);
    if (action == LevelsView::BACK) {
        self->owner.stack.pop();
        return;
    }
    const bool first = action == LevelsView::FIRST;
    if (self->sound) {
        self->owner.setLevel(first ? MUSIC : EFFECTS, value);
    } else if (action == LevelsView::THIRD) {
        self->owner.setLevel(SCREEN, value);
    } else {
        self->owner.setLevel(first ? PLAYFIELD : AMBIENT, value);
    }
}

// ---- Settings

void SettingsPages::ExtrasPage::open(lv_obj_t* layer) {
    ExtrasView::State s;
    s.animated = controls::isAnimated();
    s.bootFilm = owner.bootFilm();
    s.replays = owner.replays();
    view.build(layer, s, pressed, this);
}

void SettingsPages::ExtrasPage::pressed(uint8_t action, int32_t value, void* context) {
    SettingsPages& owner = static_cast<ExtrasPage*>(context)->owner;
    if (action == ExtrasView::BACK) {
        owner.stack.pop();
        return;
    }
    owner.setExtra(action, value != 0);
}

// ---- Service

void SettingsPages::ServicePage::open(lv_obj_t* layer) {
    snprintf(firmwareText, sizeof firmwareText, "%s %s", FIRMWARE_VERSION, FIRMWARE_BUILD);
    ServiceView::About about;
    about.firmware = firmwareText;
    switch (owner.config.source()) {
    case Config::Source::FILE:
        if (owner.config.warnings() == 0) {
            about.config = "read";
        } else {
            snprintf(configText, sizeof configText, "read, %u %s",
                     unsigned(owner.config.warnings()),
                     owner.config.warnings() == 1 ? "warning" : "warnings");
            about.config = configText;
        }
        break;
    case Config::Source::MISSING:
        about.config = "missing";
        break;
    default:
        about.config = "rejected";
        break;
    }
    about.adapterA = uint8_t(
        lround(owner.config.get(ConfigKey::LIGHTING_ADAPTER_A, ServiceView::SMALL_ADAPTER_A,
                                ServiceView::SMALL_ADAPTER_A, ServiceView::LARGE_ADAPTER_A)));
    view.build(layer, about, pressed, this);
}

void SettingsPages::ServicePage::pressed(uint8_t action, int32_t value, void* context) {
    SettingsPages& owner = static_cast<ServicePage*>(context)->owner;
    switch (action) {
    case ServiceView::BACK:
        owner.stack.pop();
        return;
    case ServiceView::CALIBRATE:
        owner.calibrate();
        return;
    case ServiceView::ADAPTER:
        owner.setAdapter(uint8_t(value));
        return;
    case ServiceView::TEST:
        owner.openTest();
        return;
    case ServiceView::RECORD:
        owner.openSensors();
        return;
    default:
        return;
    }
}

// ---- The ball sensors

void SettingsPages::SensorsPage::open(lv_obj_t* layer) {
    count = owner.recording->sensors(found);
    for (uint8_t i = 0; i < count; ++i) {
        shown[i].name = found[i].name;
        shown[i].recorded =
            found[i].recorded == SensorRecording::Recorded::YES     ? SensorsView::Recorded::YES
            : found[i].recorded == SensorRecording::Recorded::AGAIN ? SensorsView::Recorded::AGAIN
                                                                    : SensorsView::Recorded::NO;
    }
    view.build(layer, shown, count, pressed, this);
}

void SettingsPages::SensorsPage::pressed(uint8_t action, int32_t value, void* context) {
    SensorsPage& page = *static_cast<SensorsPage*>(context);
    if (action == SensorsView::BACK) {
        page.owner.stack.pop();
        return;
    }
    if (action != SensorsView::SENSOR || value < 0 || value >= int32_t(page.count)) {
        return;
    }
    RecordPage& record = page.owner.recordPage;
    record.channel = page.found[value].channel;
    snprintf(record.name, sizeof record.name, "%s", page.found[value].name);
    page.owner.stack.push(record);
}

void SettingsPages::RecordPage::open(lv_obj_t* layer) {
    stage = RecordSensorView::Stage::CLEAR;
    waiting = false;
    view.build(layer, name, pressed, this);
}

void SettingsPages::RecordPage::fail(const char* why) {
    waiting = false;
    stage = RecordSensorView::Stage::FAILED;
    view.setStage(stage, why);
}

void SettingsPages::RecordPage::update() {
    using Stage = RecordSensorView::Stage;
    using Step = SensorRecording::Step;
    if (!waiting) {
        return;
    }
    int32_t percent = 0;
    switch (owner.recording->step(percent)) {
    case Step::MEASURING:
        view.setProgress(percent);
        return;
    case Step::MEASURED:
        waiting = false;
        if (stage == Stage::MEASURING_CLEAR) {
            stage = Stage::BALL;
            view.setStage(stage);
            return;
        }
        {
            const char* why = owner.recording->save(channel);
            if (why != nullptr) {
                fail(why);
                return;
            }
        }
        stage = Stage::DONE;
        view.setStage(stage, "The next start uses the new values.");
        return;
    default:
        fail("The sensors gave no readings.");
        return;
    }
}

void SettingsPages::RecordPage::pressed(uint8_t action, int32_t, void* context) {
    using Stage = RecordSensorView::Stage;
    RecordPage& page = *static_cast<RecordPage*>(context);
    SensorRecording& recording = *page.owner.recording;
    switch (action) {
    case RecordSensorView::START:
        if (page.stage == Stage::CLEAR && recording.measureClear()) {
            page.stage = Stage::MEASURING_CLEAR;
        } else if (page.stage == Stage::BALL && recording.measureBall(page.channel)) {
            page.stage = Stage::MEASURING_BALL;
        } else {
            page.fail("The measurement does not start.");
            return;
        }
        page.waiting = true;
        page.view.setStage(page.stage);
        return;
    case RecordSensorView::CANCEL:
    case RecordSensorView::DONE:
        page.owner.stack.pop();
        return;
    default:
        return;
    }
}

// ---- The touch calibration

void SettingsPages::CalibratePage::open(lv_obj_t* layer) {
    calibration.start();
    markHeld = false;
    view.build(layer, pressed, this);
}

void SettingsPages::CalibratePage::update() {
    switch (calibration.take(owner.touch.reading(), millis())) {
    case TouchCalibration::Step::HELD:
        if (!markHeld) {
            view.setHeld(true);
            markHeld = true;
        }
        return;
    case TouchCalibration::Step::NEXT:
        view.setMark(calibration.mark());
        markHeld = false;
        return;
    case TouchCalibration::Step::DONE:
        end();
        return;
    default:
        return;
    }
}

void SettingsPages::CalibratePage::end() {
    Touch::Settings s;
    if (calibration.edges(CalibrateTouchView::MARK_INSET_PX, s)) {
        owner.touch.configure(s);
        const bool kept = owner.config.set(ConfigKey::TOUCH_LEFT_EDGE, s.rawLeft) &&
                          owner.config.set(ConfigKey::TOUCH_RIGHT_EDGE, s.rawRight) &&
                          owner.config.set(ConfigKey::TOUCH_TOP_EDGE, s.rawTop) &&
                          owner.config.set(ConfigKey::TOUCH_BOTTOM_EDGE, s.rawBottom);
        if (kept) {
            owner.save();
        } else {
            logWarning("host", "the config refuses the touch's edges, the next start loses them");
        }
        logInfo("host", "the touch is calibrated: left %u, right %u, top %u, bottom %u",
                unsigned(s.rawLeft), unsigned(s.rawRight), unsigned(s.rawTop),
                unsigned(s.rawBottom));
    } else {
        logWarning("host", "the touch calibration gives edges out of range, the old ones stay");
    }
    owner.stack.pop();
}

void SettingsPages::CalibratePage::pressed(uint8_t action, int32_t value, void* context) {
    (void)value;
    if (action == CalibrateTouchView::CANCEL) {
        static_cast<CalibratePage*>(context)->owner.stack.pop();
    }
}

// ---- The warning lights

void SettingsPages::StatusPage::open(lv_obj_t* layerIn) {
    layer = layerIn;
    WarningLightsView::Tile tiles[deviceTiles::COUNT];
    for (uint8_t t = 0; t < deviceTiles::COUNT; ++t) {
        tiles[t].name = deviceTiles::name(t);
        tiles[t].light = deviceTiles::light(owner.host.failedDevices(), t);
    }
    view.build(layer, tiles, deviceTiles::COUNT, warningList.count(), pressed, this);
    update();
}

void SettingsPages::StatusPage::update() {
    const GameDrain* drain = owner.host.drain();
    if (drain != nullptr) {
        view.showStore(drain->ballAt(GameDrain::Place::FRONT),
                       drain->ballAt(GameDrain::Place::BACK));
    }
}

void SettingsPages::StatusPage::close() {
    dialog.close();
    view.close();
}

void SettingsPages::StatusPage::openTile(uint8_t tile) {
    const FailedDevices& failed = owner.host.failedDevices();
    if (!view.isOpen() || !deviceTiles::failed(failed, tile)) {
        return;
    }
    char title[LINE_BYTES];
    capitals(deviceTiles::name(tile), title, sizeof title);
    char lines[2][FAULT_LINE_BYTES] = {};
    char details[2][FAULT_LINE_BYTES] = {};
    NoticeView::Notice n;
    n.tone = controls::Tone::FAULT;
    n.title = title;
    Device devices[2] = {};
    const uint8_t deviceCount = deviceTiles::devices(tile, devices);
    for (uint8_t i = 0; i < deviceCount; ++i) {
        const Device d = devices[i];
        if (!failed.anyFailed(d)) {
            continue;
        }
        char parts[PARTS_BYTES] = {};
        size_t at = 0;
        uint8_t partCount = 0;
        failed.forEach([&](Device device, uint8_t part) {
            if (device != d || at >= sizeof parts) {
                return;
            }
            const int w = snprintf(parts + at, sizeof parts - at, partCount == 0 ? "%u" : ", %u",
                                   unsigned(part));
            at = w > 0 ? at + size_t(w) : at;
            partCount = uint8_t(partCount + 1);
        });
        snprintf(lines[n.count], FAULT_LINE_BYTES, "%s: part%s %s failed", deviceName(d),
                 partCount == 1 ? "" : "s", parts);
        // The cause comes first, and the driver's code follows it for a search in its sources.
        char cause[FAULT_CAUSE_BYTES];
        const uint32_t code = failed.code(d);
        faultCause(d, code, cause);
        if (code != 0) {
            snprintf(details[n.count], FAULT_LINE_BYTES,
                     "%s, error %lu. The game goes on without it.", cause,
                     static_cast<unsigned long>(code));
        } else {
            snprintf(details[n.count], FAULT_LINE_BYTES, "%s. The game goes on without it.", cause);
        }
        n.lines[n.count] = {controls::Light::FAILED, true, lines[n.count], details[n.count]};
        n.count = uint8_t(n.count + 1);
    }
    n.modal = true;
    n.width = NoticeView::DIALOG_PX;
    dialog.build(layer, n, dialogPressed, this);
    owner.stack.raise();
}

void SettingsPages::StatusPage::pressed(uint8_t action, int32_t value, void* context) {
    SettingsPages& owner = static_cast<StatusPage*>(context)->owner;
    if (action == WarningLightsView::BACK) {
        owner.stack.pop();
    } else if (action == WarningLightsView::TILE && value >= 0) {
        owner.openTile(uint8_t(value));
    } else if (action == WarningLightsView::WARNINGS) {
        owner.openWarnings();
    }
}

void SettingsPages::StatusPage::dialogPressed(uint8_t action, int32_t value, void* context) {
    (void)action;
    (void)value;
    static_cast<StatusPage*>(context)->dialog.close();
}

// ---- The warnings

void SettingsPages::WarningsPage::open(lv_obj_t* layer) {
    WarningsView::Warning list[WarningList::ENTRIES];
    uint8_t n = 0;
    for (uint8_t i = 0; i < warningList.count() && i < WarningList::ENTRIES; ++i) {
        if (!warningList.read(i, shown[n])) {
            break;
        }
        // The writer's name stands as a word with a capital, such as "Config".
        snprintf(sources[n], SOURCE_BYTES, "%s", shown[n].who);
        sources[n][0] = char(toupper(static_cast<unsigned char>(sources[n][0])));
        list[n] = {sources[n], shown[n].text, shown[n].count};
        n = uint8_t(n + 1);
    }
    view.build(layer, list, n, pressed, this);
}

void SettingsPages::WarningsPage::pressed(uint8_t action, int32_t value, void* context) {
    (void)value;
    if (action == WarningsView::BACK) {
        static_cast<WarningsPage*>(context)->owner.stack.pop();
    }
}
