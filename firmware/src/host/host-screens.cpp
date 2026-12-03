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
constexpr bool BOOT_FILM_ON = true;   // host.boot_film's default
/// The config's key of each level, in the order of HostScreens::Level
const char* const LEVEL_KEYS[] = {ConfigKey::AUDIO_MUSIC_VOLUME, ConfigKey::AUDIO_EFFECTS_VOLUME,
                                  ConfigKey::LAMPS_PLAYFIELD_BRIGHTNESS,
                                  ConfigKey::LAMPS_AMBIENT_BRIGHTNESS};
/// The default of each level, from 0 to 1, in the same order
const double LEVEL_DEFAULTS[] = {Sounds::MUSIC_VOLUME, Sounds::EFFECTS_VOLUME, 1, 1};
constexpr size_t DIRECTORY_LINE_MIN = 5;   // storage.md: "D 0 x", a listing's shortest directory
constexpr char THEME[] = "theme.wav";      // the game choice's music in /audio/
constexpr char SAMPLE[] = "bumper.wav";    // the effect the effects' level plays in /audio/
constexpr Layer THEME_LAYER = {0, 0};      // the game choice's music, alone while no game runs
constexpr float THEME_SHARE = 0.75f;       // the music's level under the game choice, quieter
constexpr uint32_t SAMPLE_REST_MS = 250;   // the effects' level rests this long before its sample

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
    showLevels();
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
        if (millis() - stageMs >= CurtainView::CLOSE_MS + CURTAIN_HOLD_MS) {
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
        followEdge();
        // A tap beside the open menu, on the game, closes it.
        TouchPoint at{};
        if (ScreenAccess::takeGesture(screen, at) == ScreenAccess::Gesture::TAP) {
            menu.close();
        }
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
    games.build(ScreenAccess::hostLayer(screen), cards, cardCount, 0, anyFailed(), gamesPressed,
                this);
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
}

void HostScreens::askToEnd() {
    if (current != Stage::PLAYING || host.game() == nullptr) {
        return;
    }
    menu.close();
    char score[View::SCORE_CHARS];
    View::score(uint32_t(host.game()->score(0)), score);
    snprintf(endTitle, sizeof endTitle, "END %s?", host.game()->title());
    snprintf(endLine, sizeof endLine, "Its score of #78ffe6 %s# is not saved.", score);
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
    if (current == Stage::CLOSING) {
        launchCard.build(layer, starting->title(), 0);
        // The launch silences every sound, the game choice's music with them.
        host.launch(*starting);
        theme(false);
        current = Stage::LAUNCHING;
    } else {
        host.stop();
        controls::holdTurning(false);
        games.build(layer, cards, cardCount, 0, anyFailed(), gamesPressed, this);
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
    EdgeMenuView::Status s;
    s.sound = soundText;
    s.lights = lightsText;
    s.fault = anyFailed();
    s.muted = mute;
    menu.show(s);
}

void HostScreens::gamesPressed(uint8_t action, int32_t value, void* context) {
    HostScreens* self = static_cast<HostScreens*>(context);
    if (action == GamesView::PLAY && value >= 0) {
        self->play(uint8_t(value));
    } else if (action == GamesView::SETTINGS) {
        self->openSettings();
    }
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
    default:
        return;
    }
}
