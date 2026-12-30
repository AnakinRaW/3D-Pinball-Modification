// The host's views with made-up data, one scene per screen of host-screens.md. Each scene's presses
// lead where the host's flow leads, so the Arcade clicks through the host: Back returns to the page
// a page was opened from, the curtain closes and opens between the host and a game, and every
// player is asked for a name in turn.
#include "view-gallery.h"
#include <initializer_list>
#include <map>
#include <string>
#include <stdio.h>
#include <string.h>
#include <vector>
#include "components/lamps.h"
#include "components/rotating-sea-lion.h"
#include "game/free-play.h"
#include "game/machine.h"
#include "game/rules/interpreter/game-interpreter.h"
#include "host/host-screens.h"
#include "host/views/in-game/balls-view.h"
#include "host/views/in-game/shake-view.h"
#include "host/views/in-game/status-view.h"
#include "host/views/in-game/toast-view.h"
#include "host/views/games-view.h"
#include "host/views/service/warning-lights-view.h"
#include "host/views/service/warnings-view.h"
#include "host/views/post-game/choose-name-view.h"
#include "host/views/post-game/high-scores-view.h"
#include "host/views/post-game/name-view.h"
#include "host/views/notice-view.h"
#include "host/views/rule-card-view.h"
#include "host/views/score-lists-view.h"
#include "host/views/setup-view.h"
#include "host/views/service/calibrate-touch-view.h"
#include "host/views/settings/levels-view.h"
#include "host/views/settings/extras-view.h"
#include "host/views/settings/game-list-view.h"
#include "host/views/settings/game-settings-view.h"
#include "host/views/service/record-sensor-view.h"
#include "host/views/service/sensors-view.h"
#include "host/views/service/service-view.h"
#include "host/views/view-files.h"
#include "host/views/settings/settings-view.h"
#include "host/views/stage/curtain-view.h"
#include "host/views/post-game/game-over-view.h"
#include "host/views/stage/launch-card-view.h"
#include "host/device-tiles.h"
#include "host/views/test/solenoids-test-view.h"
#include "host/views/test/card-test-view.h"
#include "host/views/test/ball-sensors-test-view.h"
#include "host/views/test/drain-beam-test-view.h"
#include "host/views/test/lights-test-view.h"
#include "host/views/test/sea-lion-test-view.h"
#include "host/views/test/separator-test-view.h"
#include "host/views/test/test-menu-view.h"
#include "host/views/test/toggle-test-view.h"
#include "host/views/view-files.h"
#include "video-simulator.h"

namespace {

using controls::Light;
using controls::Plaque;
using controls::Tone;

constexpr uint32_t COUNTDOWN_MS = 1000;     // a second of the high scores' countdown
constexpr uint32_t PROGRESS_STEP_MS = 50;   // a step of a made-up measurement
constexpr int32_t PROGRESS_STEP = 4;        // percent a step, so a measurement takes 1.25 s
constexpr uint32_t MARK_STEP_MS = 1500;     // a mark of the made-up touch calibration
constexpr uint32_t LAUNCH_MS = 1500;        // host-screens.md: t_launch_card
constexpr uint32_t CURTAIN_HOLD_MS = HostScreens::CURTAIN_HOLD_MS;
constexpr uint8_t COUNTDOWN_S = 15;            // host-screens.md: t_play_again
constexpr size_t HISTORY_MAX = 16;             // the pages Back can return through
constexpr char BACK[] = "<back>";              // a step that returns to the page before
constexpr char NEXT_PLAYER[] = "<next>";       // a step to the next player's name
constexpr char TO_LAUNCH[] = "<launch>";       // a step through the curtain to the launch card
constexpr char TO_GAMES[] = "<games>";         // a step through the curtain to the games
constexpr char PLAY_PREVIEW[] = "<preview>";   // a step that plays the game's preview
constexpr int32_t FREE_PLAY_TAPS = 3;          // the taps the made-up free play has scored
// the points of the first three players of the made-up free play with four players
constexpr int64_t FOUR_PLAYERS_POINTS[] = {1288000, 980000, 212000};

GalleryNote noteFn = nullptr;
GalleryGo goFn = nullptr;
GalleryPreview previewFn = nullptr;
GalleryMenu menuFn = nullptr;
lv_timer_t* timer = nullptr;          // what the scene shown runs, such as a countdown
lv_timer_t* curtainTimer = nullptr;   // the curtain's steps, apart from what the scenes run
uint32_t ticks = 0;
const char* shown = nullptr;   // the scene that shows
const char* history[HISTORY_MAX] = {};
size_t depth = 0;

NoticeView notice;
NoticeView overNotice;   // a notice over a page built beneath it

/// A view the scene shown built from its layout file.
struct Built {
    const char* layout;   // the file's name, such as "notice-view"
    const Slide* slide;
};
constexpr size_t BUILT_MAX = 4;   // the views with a layout file a scene shows at once
Built built[BUILT_MAX];
size_t builtCount = 0;

/// The objects each slide created in its last build, every item of a list included.
std::map<const Slide*, std::vector<GalleryObject>> created;

void watchSlides(const Slide& slide, uint16_t i, lv_obj_t* object) {
    std::vector<GalleryObject>& objects = created[&slide];
    if (i == SlideLayout::NONE) {
        objects.clear();
    } else {
        objects.push_back({i, object});
    }
}

/// Notes the objects a view built from its layout file, in place of what the scene noted for it.
void noteBuilt(const char* layout, const Slide& slide) {
    for (size_t i = 0; i < builtCount; ++i) {
        if (strcmp(built[i].layout, layout) == 0) {
            built[i].slide = &slide;
            return;
        }
    }
    if (builtCount < BUILT_MAX) {
        built[builtCount++] = {layout, &slide};
    }
}
LaunchCardView launch;
CurtainView curtain;
CurtainView closedCurtain;   // the closed curtain as a picture
GameOverView gameOver;
GamesView games;
Screen* screenShown = nullptr;   // the screen the gallery's games run on
Lighting noLighting;             // without chains, so the gallery's games light nothing
Lamps noLamps(noLighting);
RotatingSeaLion noSeaLion;
// the built-in game, whose slide the gallery shows, once with one player and once with four
GameInterpreter freePlay(FREE_PLAY_ID, FREE_PLAY_TITLE, defineFreePlay);
GameInterpreter freePlayFour(FREE_PLAY_ID, FREE_PLAY_TITLE, defineFreePlay);
bool freePlayStarted = false;
bool freePlayFourStarted = false;
SettingsView settings;
GameListView gameList;
RuleCardView ruleCard;
SetupView setupView;
ScoreListsView scoreLists;
GameSettingsView gameSettings;
ExtrasView extras;
LevelsView levels;
ServiceView service;
SensorsView sensors;
RecordSensorView recordSensor;
CalibrateTouchView calibrate;
WarningLightsView warningLights;
WarningsView warnings;
ShakeView shake;
BallsView missingBalls;
StatusView status;
ToastView toast;
ChooseNameView chooseName;
NameView nameEntry;
HighScoresView highScores;

/// What a press on a scene's control names and where it leads: one entry per action, in the
/// order of the view's Action.
struct Step {
    const char* name;
    const char* to;   // the scene it leads to, one of the steps above, or nullptr to stay
};

// -- the way through the scenes -------------------------------------------------------------------

/// Leads to a scene. A page opened this way returns to the scene shown with Back.
void open(const char* key) {
    if (shown != nullptr && depth < HISTORY_MAX) {
        history[depth++] = shown;
    }
    goFn(key);
}

/// Leads to a scene in place of the one shown, which Back then skips.
void replace(const char* key) {
    goFn(key);
}

void back() {
    goFn(depth > 0 ? history[--depth] : "games");
}

const char* curtainTo = "launch-card";   // where the curtain opens
const char* curtainName = "CLASSIC";     // what its plaque names

/// Closes the curtain over the scene shown and opens it on @p key. A game's start or end leaves
/// no way back.
void throughCurtain(const char* key, const char* name) {
    curtainTo = key;
    curtainName = name;
    depth = 0;
    replace("curtain");
}

void follow(const char* to);

/// Notes a press and follows its step. The context is the scene's table of steps.
/// Plays the preview of the game of @p index in the middle card of the game choice.
void playPreview(int32_t index);

void pressed(uint8_t action, int32_t value, void* context) {
    const Step* steps = static_cast<const Step*>(context);
    noteFn(steps[action].name, value);
    if (steps[action].to == PLAY_PREVIEW) {
        playPreview(value);
        return;
    }
    if (steps[action].to != nullptr) {
        follow(steps[action].to);
    }
}

void every(uint32_t ms, lv_timer_cb_t cb) {
    ticks = 0;
    timer = lv_timer_create(cb, ms, nullptr);
}

/// A scene of the table: its key, its name in the Arcade, what builds it and whether it stands over
/// a running game.
struct Entry {
    GalleryScene scene;
    void (*build)(lv_obj_t* parent);
    bool inGame;
};

const Entry* find(const char* key);

// -- start-up -------------------------------------------------------------------------------------

/// Shows the sign the start shows while the layouts wait for the card, which fades in after its
/// delay. At the start the screen holds nothing else, so the sign stands on black.
void loadingSign(lv_obj_t* parent) {
    lv_obj_t* black = controls::bare(parent);
    lv_obj_set_size(black, lv_pct(controls::WHOLE_PERCENT), lv_pct(controls::WHOLE_PERCENT));
    lv_obj_set_style_bg_color(black, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(black, LV_OPA_COVER, 0);
    controls::loading(black);
}

const Step REPORT_STEPS[] = {{"OK", "games"}, {"DETAILS", "warning-lights"}};
const Step OK_GAMES[] = {{"OK", "games"}};
const Step OK_LAUNCH[] = {{"OK", TO_LAUNCH}};

/// Builds a notice from its layout file.
void buildNotice(NoticeView& view, lv_obj_t* parent, const NoticeView::Notice& n,
                 const Step* steps) {
    view.build(parent, n, pressed, const_cast<Step*>(steps));
    noteBuilt("notice-view", view.built());
}

void startReport(lv_obj_t* parent) {
    NoticeView::Notice n;
    n.tone = Tone::FAULT;
    n.title = "2 FAULTS AT START";
    n.lines[0] = {Light::FAILED, true, "Drain beam",
                  "The beam stays broken. The game goes on without it."};
    n.lines[1] = {Light::FAILED, true, "Sea lion sensor",
                  "No answer from the angle sensor. The game goes on without it."};
    n.lines[2] = {Light::WARNING, true, "3 warnings",
                  "expander: pins 0x0004 are held by another driver"};
    n.count = 3;
    n.secondary = "DETAILS";
    buildNotice(notice, parent, n, REPORT_STEPS);
}

void restarted(lv_obj_t* parent) {
    NoticeView::Notice n;
    n.title = "RESTARTED";
    n.lines[0] = {Light::WARNING, true, "The machine restarted itself after a fault.",
                  "Cause: a coil stayed on too long."};
    n.count = 1;
    buildNotice(notice, parent, n, OK_GAMES);
}

void noCard(lv_obj_t* parent) {
    NoticeView::Notice n;
    n.tone = Tone::WARNING;
    n.title = "NO MEMORY CARD";
    n.lines[0] = {Light::WARNING, true, "Only the built-in game can run.",
                  "Insert the card and restart."};
    n.count = 1;
    buildNotice(notice, parent, n, OK_LAUNCH);
}

void launchCard(lv_obj_t* parent) {
    LaunchCardView::Card c;
    c.name = "CLASSIC";
    c.modes = "1000 CHALLENGE \u00B7 HARD";
    c.caption = "BEST TIME";
    c.best = "1:05.3";
    launch.build(parent, c);
    noteBuilt("launch-card-view", launch.built());
    every(LAUNCH_MS, [](lv_timer_t*) {
        depth = 0;
        replace("game-runs");
    });
}

// -- the host
// --------------------------------------------------------------------------------------

/// Gets a card of the game choice.
GamesView::Game card(const char* name, int64_t best, bool times, const char* modes, bool custom,
                     bool setup) {
    GamesView::Game g;
    g.name = name;
    g.highScore = best;
    g.ranked = best > 0;
    g.times = times;
    g.modes = modes;
    g.custom = custom;
    g.setup = setup;
    return g;
}

/// Gets the card of a game the loader rejected.
GamesView::Game broken(const char* name, const char* at, const char* error) {
    GamesView::Game g;
    g.name = name;
    g.broken = true;
    g.errorAt = at;
    g.error = error;
    return g;
}

/// Gets the card of a game that needs parts the machine lacks.
GamesView::Game lacking(const char* name, int64_t best) {
    GamesView::Game g;
    g.name = name;
    g.highScore = best;
    g.ranked = true;
    g.lacks = true;
    return g;
}

const GamesView::Game GAMES[] = {
    card("CLASSIC", 65300, true, "1000 CHALLENGE \u00B7 HARD", true, true),
    broken("CROC RIDE", "game.yml line 42", "Unknown lamp \"scop\""),
    lacking("SPACE RUN", 845200),
};
/// The games' directories under /games on the card, in the order of GAMES
const char* const GAME_IDS[] = {"classic", "croc-ride", "space-run"};
static_assert(sizeof(GAME_IDS) / sizeof(GAME_IDS[0]) == sizeof(GAMES) / sizeof(GAMES[0]),
              "every game has its directory");
const Step GAMES_STEPS[] = {
    {"PLAY", TO_LAUNCH}, {"SETTINGS", "settings"},  {"STATUS", "warning-lights"},
    {"SHOWN", nullptr},  {"PREVIEW", PLAY_PREVIEW}, {"MUTE", nullptr},
    {"RULES", "rules"},  {"SETUP", "setup"},        {"NEEDS", "game-needs"}};

void playPreview(int32_t index) {
    lv_obj_t* viewport = games.preview();
    if (previewFn != nullptr && viewport != nullptr && index >= 0 &&
        size_t(index) < sizeof(GAME_IDS) / sizeof(GAME_IDS[0])) {
        previewFn(viewport, GAME_IDS[index]);
    }
}

void gameChoice(lv_obj_t* parent, uint8_t first) {
    games.build(parent, GAMES, sizeof(GAMES) / sizeof(GAMES[0]), first, true, false, pressed,
                const_cast<Step*>(GAMES_STEPS));
    noteBuilt("games-view", games.built());
    noteBuilt("game-card", games.builtCards());
}

const Step NEEDS_STEPS[] = {{"OK", "lacking-game"}};

/// Opens the parts a game needs over its card.
void gameNeeds(lv_obj_t* parent) {
    gameChoice(parent, 2);
    NoticeView::Notice n;
    n.tone = Tone::WARNING;
    n.title = "SPACE RUN NEEDS";
    n.lines[0] = {Light::WARNING, true, "Bells, flipper buttons", "Missing in this machine"};
    n.lines[1] = {Light::WORKS, true, "Targets", "In this machine"};
    n.count = 2;
    n.modal = true;
    n.width = NoticeView::DIALOG_PX;
    buildNotice(notice, parent, n, NEEDS_STEPS);
}

// The curtain closes over the scene it was called from, holds with its plaque while the scene to
// come takes the place beneath it, and opens on that scene.
lv_obj_t* beneath = nullptr;

void openCurtain(lv_timer_t* t) {
    if (!curtain.isClosed()) {
        lv_timer_pause(t);
        replace(curtainTo);
        return;
    }
    lv_obj_clean(beneath);
    find(curtainTo)->build(beneath);
    curtain.open();
    lv_timer_set_period(t, curtain.openMs());
}

/// Shows a game's slides in @p stage, and starts the game into Play the first time.
///
/// The game runs on the simulator's screen, sounds and files, on lamps without chains and on a sea
/// lion that never turns.
///
/// @return  True the first time.
bool playOn(GameInterpreter& game, lv_obj_t* stage, bool& started) {
    game.stage(stage);
    if (started) {
        return false;
    }
    started = true;
    static Machine machine{*screenShown, videoSounds(), noLamps,    *videoPlayer(),
                           videoFiles(), noSeaLion,     viewFiles()};
    game.check(machine);
    game.start(machine);
    game.play();
    return true;
}

/// Gets a black object across the parent, as the screen's background behind the game's slide.
lv_obj_t* blackBehind(lv_obj_t* parent) {
    lv_obj_t* back = lv_obj_create(parent);
    lv_obj_remove_style_all(back);
    lv_obj_set_size(back, lv_pct(100), lv_pct(100));
    lv_obj_set_style_bg_color(back, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(back, LV_OPA_COVER, 0);
    return back;
}

/// The values of the slide that the scene game-slide shows, each a subject its label follows.
class SlideValues : public SlideContext {
public:
    /// Takes new values. A label built before keeps its text until the next build.
    void set(const GalleryValue* values, size_t count) {
        clear();
        for (size_t i = 0; i < count && used < MAX; ++i) {
            lv_subject_t* subject = lv_subject_create(
                values[i].text != nullptr ? LV_SUBJECT_TYPE_STRING : LV_SUBJECT_TYPE_INT);
            if (subject == nullptr) {
                break;
            }
            Value& v = held[used++];
            v.subject = subject;
            snprintf(v.name, sizeof v.name, "%s", values[i].name);
            if (values[i].text != nullptr) {
                v.text[0] = '\0';
                lv_subject_set_string_buffer_static(subject, v.text, nullptr, sizeof v.text);
                lv_subject_copy_string(subject, values[i].text);
            } else {
                lv_subject_set_int(subject, values[i].number);
            }
        }
    }

    lv_subject_t* value(const char* name) override {
        for (size_t i = 0; i < used; ++i) {
            if (strcmp(held[i].name, name) == 0) {
                return held[i].subject;
            }
        }
        return nullptr;
    }

private:
    static constexpr size_t MAX = 64;          // a decision: more than a slide's labels name
    static constexpr size_t NAME_BYTES = 48;   // a decision: a variable's or a timer's name
    static constexpr size_t TEXT_BYTES = 64;   // a decision: a value shown as text
    struct Value {
        char name[NAME_BYTES];
        char text[TEXT_BYTES];
        lv_subject_t* subject;
    };

    void clear() {
        for (size_t i = 0; i < used; ++i) {
            lv_subject_delete(held[i].subject);
        }
        used = 0;
    }

    Value held[MAX] = {};
    size_t used = 0;
};

std::string slideShown;   // the layout the scene game-slide shows, "" for none
SlideValues slideValues;
Slide slideBuilt;

/// Shows the slide of a game outside the firmware that gallerySlide() set, on black.
void gameSlideScene(lv_obj_t* parent) {
    lv_obj_t* back = blackBehind(parent);
    const SlideLayout* layout = slideShown.empty() ? nullptr : viewFiles().find(slideShown.c_str());
    if (layout == nullptr) {
        return;
    }
    slideBuilt.build(back, *layout, slideValues, nullptr);
    noteBuilt(slideShown.c_str(), slideBuilt);
}

/// Shows free play's slide during the first player's turn, where + PLAYER adds a player.
void freePlayScene(lv_obj_t* parent) {
    lv_obj_t* back = blackBehind(parent);
    if (playOn(freePlay, back, freePlayStarted)) {
        while (freePlay.score(0) < FREE_PLAY_TAPS * FREE_PLAY_POINTS) {
            freePlay.event({0, EventType::SCREEN_TAPPED, 0, 0});
        }
    }
    noteBuilt("free-play/play", *freePlay.slideOf(FREE_PLAY_MODE));
}

/// Taps points for the player of free play whose turn it is.
void tapPoints(GameInterpreter& game, int64_t points) {
    const uint8_t p = game.currentPlayer();
    while (game.score(p) < points) {
        game.event({0, EventType::SCREEN_TAPPED, 0, 0});
    }
}

/// Shows free play's slide with four players, during the third player's turn.
void freePlayFourScene(lv_obj_t* parent) {
    lv_obj_t* back = blackBehind(parent);
    if (playOn(freePlayFour, back, freePlayFourStarted)) {
        while (freePlayFour.addPlayer()) {
        }
        for (const int64_t points : FOUR_PLAYERS_POINTS) {
            tapPoints(freePlayFour, points);
            if (freePlayFour.currentPlayer() + 1u < sizeof FOUR_PLAYERS_POINTS / sizeof(int64_t)) {
                freePlayFour.event({0, EventType::SCREEN_HELD, 0, 0});
            }
        }
    }
    noteBuilt("free-play/play", *freePlayFour.slideOf(FREE_PLAY_MODE));
}

void curtainScene(lv_obj_t* parent) {
    beneath = lv_obj_create(parent);
    lv_obj_remove_style_all(beneath);
    lv_obj_set_size(beneath, lv_pct(100), lv_pct(100));
    lv_obj_set_clickable(beneath, false);
    const Entry* from = shown != nullptr ? find(shown) : nullptr;
    if (from != nullptr && from->build != curtainScene) {
        from->build(beneath);
        // What the scene left beneath runs stands still under the curtain.
        galleryLeave();
    }
    curtain.build(parent);
    curtain.close(curtainName);
    noteBuilt("curtain-view", curtain.built());
    curtainTimer = lv_timer_create(openCurtain, curtain.closeMs() + CURTAIN_HOLD_MS, nullptr);
}

/// Shows the curtain closed, with its plaque, over nothing.
void curtainClosed(lv_obj_t* parent) {
    closedCurtain.build(parent);
    closedCurtain.close("CLASSIC", true);
    noteBuilt("curtain-view", closedCurtain.built());
}

const Step SETTINGS_STEPS[] = {{"BACK", BACK},         {"SOUND", "sound"},
                               {"LIGHTS", "lights"},   {"STATUS", "warning-lights"},
                               {"SERVICE", "service"}, {"SETTINGS", "extras"},
                               {"GAMES", "game-list"}};
const Step GAME_LIST_STEPS[] = {{"BACK", BACK}, {"GAME", "game-settings"}};
const Step GAME_SETTINGS_STEPS[] = {
    {"BACK", BACK},     {"SETTING", nullptr},           {"SETTINGS", nullptr},
    {"STATS", nullptr}, {"RESET STATS", "reset-stats"}, {"DEFAULTS", nullptr}};
const Step RESET_STEPS[] = {{"RESET", "game-stats-reset"}, {"CANCEL", BACK}};

// Made-up games of Game settings, each with what its page holds.
const GameListView::Game GALLERY_GAMES[] = {{"Free Play", "No settings, stats only"},
                                            {"Star Hunt", "3 settings"},
                                            {"Circus Night", "2 settings"},
                                            {"Ball Buster", "1 setting"}};

void gameListPage(lv_obj_t* parent) {
    gameList.build(parent, GALLERY_GAMES, sizeof GALLERY_GAMES / sizeof GALLERY_GAMES[0], pressed,
                   const_cast<Step*>(GAME_LIST_STEPS));
    noteBuilt("game-list-view", gameList.built());
}

// A made-up game's statistics, as its tab STATS shows them.
const GameSettingsView::Entry GALLERY_ENTRIES[] = {
    {"ANNA", 1204500}, {"BEN", 987250}, {"CLARA", 640100}, {"BEN", 512800}, {"DAVID", 233450}};
const GameSettingsView::Record GALLERY_RECORDS[] = {{"Sea Lion Spinner", "BEN", 42}};
const GameSettingsView::Stat GALLERY_STATS[] = {{"Games played", 37}};
const GameSettingsView::Stat GALLERY_NO_STATS[] = {{"Games played", 0}};

// A made-up game's settings, each with its values, which a tap moves on.
struct GallerySetting {
    const char* label;
    const char* const* values;
    uint8_t count;
    uint8_t value;
};
const char* const BALL_VALUES[] = {"1", "2", "3", "4", "5"};
const char* const LEVEL_VALUES[] = {"easy", "normal", "hard"};
const char* const SAVE_VALUES[] = {"off", "5 s", "10 s"};
GallerySetting gallerySettings[] = {
    {"Balls", BALL_VALUES, 5, 2},
    {"Difficulty", LEVEL_VALUES, 3, 1},
    {"Ball save", SAVE_VALUES, 3, 1},
};
// The values the settings start with, which DEFAULTS brings back.
const uint8_t GALLERY_DEFAULTS[] = {2, 1, 1};
GameSettingsView::Setting settingRows[3];

void gameSettingsPressed(uint8_t action, int32_t value, void* context) {
    pressed(action, value, context);
    if (action == GameSettingsView::SETTING && value >= 0 && value < 3) {
        GallerySetting& s = gallerySettings[value];
        s.value = uint8_t((s.value + 1) % s.count);
        gameSettings.show(uint8_t(value), s.values[s.value], s.value != GALLERY_DEFAULTS[value]);
    } else if (action == GameSettingsView::DEFAULTS) {
        for (uint8_t i = 0; i < 3; ++i) {
            GallerySetting& s = gallerySettings[i];
            s.value = GALLERY_DEFAULTS[i];
            gameSettings.show(i, s.values[s.value], false);
        }
    }
}

void gameSettingsPage(lv_obj_t* parent) {
    for (uint8_t i = 0; i < 3; ++i) {
        settingRows[i] = {gallerySettings[i].label,
                          gallerySettings[i].values[gallerySettings[i].value],
                          gallerySettings[i].value != GALLERY_DEFAULTS[i]};
    }
    GameSettingsView::Stats stats;
    stats.entries = GALLERY_ENTRIES;
    stats.entryCount = 5;
    stats.records = GALLERY_RECORDS;
    stats.recordCount = 1;
    stats.values = GALLERY_STATS;
    stats.valueCount = 1;
    gameSettings.build(parent, "STAR HUNT", settingRows, 3, stats, false, gameSettingsPressed,
                       const_cast<Step*>(GAME_SETTINGS_STEPS));
    noteBuilt("game-settings-view", gameSettings.built());
}

/// Shows a game's page on STATS, with its statistics or after their reset.
void gameStats(lv_obj_t* parent, bool reset) {
    GameSettingsView::Stats stats;
    if (!reset) {
        stats.entries = GALLERY_ENTRIES;
        stats.entryCount = 5;
        stats.records = GALLERY_RECORDS;
        stats.recordCount = 1;
        stats.values = GALLERY_STATS;
    } else {
        stats.values = GALLERY_NO_STATS;
    }
    stats.valueCount = 1;
    gameSettings.build(parent, "STAR HUNT", settingRows, 3, stats, true, gameSettingsPressed,
                       const_cast<Step*>(GAME_SETTINGS_STEPS));
    noteBuilt("game-settings-view", gameSettings.built());
}

void resetStats(lv_obj_t* parent) {
    gameStats(parent, false);
    NoticeView::Notice n;
    n.tone = Tone::FAULT;
    n.title = "RESET STATS?";
    n.lines[0] = {Light::WORKS, false,
                  "Deletes the high scores, the champions and the counts of STAR HUNT for good.",
                  ""};
    n.count = 1;
    n.primary = "RESET";
    n.primaryPlaque = controls::Plaque::RED;
    n.secondary = "CANCEL";
    n.modal = true;
    n.width = NoticeView::DIALOG_PX;
    buildNotice(overNotice, parent, n, RESET_STEPS);
}
const Step EXTRAS_STEPS[] = {{"BACK", BACK}, {"ANIMATED", nullptr}, {"BOOT FILM", nullptr}};
bool bootFilm = true;   // the boot film's switch, which the host saves for the next start

void extrasPressed(uint8_t action, int32_t value, void* context) {
    // The host keeps both choices in the saved settings. Every sunburst follows the first at once,
    // the boot film the second at the next start.
    if (action == ExtrasView::ANIMATED) {
        controls::setAnimated(value != 0);
    } else if (action == ExtrasView::BOOT_FILM) {
        bootFilm = value != 0;
    }
    pressed(action, value, context);
}

void settingsPage(lv_obj_t* parent) {
    SettingsView::State s;
    s.sound = LV_SYMBOL_AUDIO " 50 %   " LV_SYMBOL_BELL " 70 %";
    static char lights[32];
    snprintf(lights, sizeof lights, "%s 80 %%   %s 60 %%", controls::ICON_BULB, controls::ICON_SUN);
    s.lights = lights;
    s.status = "1 fault \xC2\xB7 3 warnings";
    s.fault = true;
    s.extras = "Background turns";
    s.games = "4 games";
    settings.build(parent, s, pressed, const_cast<Step*>(SETTINGS_STEPS));
    noteBuilt("settings-view", settings.built());
}

void extrasPage(lv_obj_t* parent) {
    ExtrasView::State s;
    s.animated = controls::isAnimated();
    s.bootFilm = bootFilm;
    extras.build(parent, s, extrasPressed, const_cast<Step*>(EXTRAS_STEPS));
    noteBuilt("extras-view", extras.built());
}

// -- in a game
// --------------------------------------------------------------------------------------

const Step STATUS_STEPS[] = {{"STATUS", "warning-lights"}};
const Step END_STEPS[] = {{"END GAME", TO_GAMES}, {"KEEP PLAYING", BACK}};
const Step TOAST_STEPS[] = {{"OPEN", "failed-device"}};

void gameRuns(lv_obj_t* parent) {
    status.build(parent, pressed, const_cast<Step*>(STATUS_STEPS));
    status.setFault(true);
    status.setWriting(true);
    noteBuilt("status-view", status.built());
}

bool toastFailed = false;      // the toast shown is a failed device's
const char* toastTitle = "";   // and says this

/// Drops a toast in over the game.
void showToast(lv_obj_t* parent, bool failed, const char* title) {
    toastFailed = failed;
    toastTitle = title;
    toast.build(parent, pressed, const_cast<Step*>(TOAST_STEPS));
    toast.show(failed, title, "Top lane 2");
    noteBuilt("toast-view", toast.built());
}

void endGame(lv_obj_t* parent) {
    NoticeView::Notice n;
    n.title = "END CLASSIC?";
    n.lines[0] = {Light::WORKS, false, "Its score of #78ffe6 12,340# is not saved.", ""};
    n.count = 1;
    n.primary = "END GAME";
    n.primaryPlaque = Plaque::RED;
    n.secondary = "KEEP PLAYING";
    n.modal = true;
    n.width = NoticeView::DIALOG_PX;
    buildNotice(notice, parent, n, END_STEPS);
}

/// Opens the host's menu over the running game.
// A made-up game's rule card, as the info button beside Play and the menu's open it.
const RuleCardView::Line GALLERY_RULES[] = {
    {"TOP LANES", "Roll over all three lanes to light the next star."},
    {"SEA LION", "Every spin scores 1,000. Five spins light the scoop."},
    {"SCOOP", "Starts the lit mission."},
    {"MISSIONS", "Finish three missions to light STAR HUNT."}};
const Step RULES_STEPS[] = {{"BACK", BACK}, {"HIGH SCORES", "score-lists"}};

void rulesPage(lv_obj_t* parent, bool inGame) {
    RuleCardView::Card c;
    c.heading = "STAR HUNT \u00B7 3 BALLS \u00B7 1 TO 4 PLAYERS";
    c.lines = GALLERY_RULES;
    c.count = sizeof GALLERY_RULES / sizeof GALLERY_RULES[0];
    c.inGame = inGame;
    c.lists = true;
    ruleCard.build(parent, c, pressed, const_cast<Step*>(RULES_STEPS));
    noteBuilt("rule-card-view", ruleCard.built());
}

// A made-up game's options, as its setup shows them.
const SetupView::Choice GALLERY_MODES[] = {
    {"CLASSIC", "Score as much as you can in three balls."},
    {"1000 CHALLENGE", "Reach 1,000 points as fast as you can."},
    {"SURVIVAL", "One ball. Every drain ends the game."}};
const SetupView::Choice GALLERY_LEVELS[] = {{"EASY", "Wide outlanes and a long ball save."},
                                            {"NORMAL", "The machine as it stands."},
                                            {"HARD", "No ball save and faster timers."}};
SetupView::Option galleryOptions[2];
uint8_t galleryPicks[2] = {1, 2};
const Step SETUP_STEPS[] = {{"BACK", BACK},      {"RESET", nullptr},  {"PLAY", TO_LAUNCH},
                            {"CHIP 1", nullptr}, {"CHIP 2", nullptr}, {"CHIP 3", nullptr},
                            {"CHIP 4", nullptr}};

void setupPage(lv_obj_t* parent);

void setupPressed(uint8_t action, int32_t value, void* context) {
    pressed(action, value, context);
    if (action == SetupView::RESET) {
        galleryPicks[0] = 0;
        galleryPicks[1] = 1;
    } else if (action >= SetupView::PICK_0 && value >= 0 && value < 2) {
        galleryPicks[value] = uint8_t(action - SetupView::PICK_0);
    } else {
        return;
    }
    replace("setup");
}

void setupPage(lv_obj_t* parent) {
    const SetupView::Choice* const choices[] = {GALLERY_MODES, GALLERY_LEVELS};
    const char* const labels[] = {"MODE", "DIFFICULTY"};
    for (uint8_t o = 0; o < 2; ++o) {
        galleryOptions[o] = SetupView::Option{};
        galleryOptions[o].label = labels[o];
        for (uint8_t c = 0; c < 3; ++c) {
            galleryOptions[o].choices[c] = choices[o][c];
        }
        galleryOptions[o].count = 3;
        galleryOptions[o].picked = galleryPicks[o];
    }
    SetupView::Setup s;
    s.game = "CLASSIC";
    s.options = galleryOptions;
    s.count = 2;
    s.changed = galleryPicks[0] != 0 || galleryPicks[1] != 1;
    s.bestLabel = galleryPicks[0] == 1 ? "BEST TIME" : "HIGH SCORE";
    s.best = galleryPicks[0] == 1 ? "1:05.3" : "1,352,330";
    s.about = choices[0][galleryPicks[0]].about;
    setupView.build(parent, s, setupPressed, const_cast<Step*>(SETUP_STEPS));
    noteBuilt("setup-view", setupView.built());
}

// A made-up game's lists of high scores, as the trophy on its rule card shows them.
const ScoreListsView::Entry GALLERY_TIMES[] = {
    {"ANNA", 65300}, {"BEN", 71840}, {"CLARA", 88020}, {"BEN", 93400}};
const ScoreListsView::Entry GALLERY_SCORES[] = {
    {"ANNA", 1352330}, {"MAXI", 1288450}, {"LEA", 980120}, {"JULE", 744600}, {"TOM", 512090}};
uint8_t galleryList = 0;
const Step LISTS_STEPS[] = {
    {"BACK", BACK}, {"STATS", "game-stats"}, {"PREVIOUS", nullptr}, {"NEXT", nullptr}};

void listsPressed(uint8_t action, int32_t value, void* context) {
    pressed(action, value, context);
    if (action == ScoreListsView::PREVIOUS || action == ScoreListsView::NEXT) {
        galleryList = uint8_t((galleryList + 1) % 2);
        replace("score-lists");
    }
}

void scoreListsPage(lv_obj_t* parent) {
    ScoreListsView::List l;
    l.game = "CLASSIC";
    l.times = galleryList == 0;
    l.name = l.times ? "1000 CHALLENGE \u00B7 HARD" : "CLASSIC \u00B7 NORMAL";
    l.entries = l.times ? GALLERY_TIMES : GALLERY_SCORES;
    l.count = l.times ? 4 : 5;
    l.stepping = true;
    scoreLists.build(parent, l, listsPressed, const_cast<Step*>(LISTS_STEPS));
    noteBuilt("score-lists-view", scoreLists.built());
}

void menuScene(lv_obj_t* parent) {
    gameRuns(parent);
    const Slide* menu = menuFn != nullptr ? menuFn() : nullptr;
    if (menu != nullptr) {
        noteBuilt("edge-menu-view", *menu);
    }
}

void shakePage(lv_obj_t* parent) {
    shake.build(parent);
    noteBuilt("shake-view", shake.built());
    gameRuns(parent);
}

void ballsPage(lv_obj_t* parent) {
    missingBalls.build(parent, nullptr, nullptr);
    missingBalls.show(1, 2);
    noteBuilt("balls-view", missingBalls.built());
    gameRuns(parent);
}

void deviceFails(lv_obj_t* parent) {
    gameRuns(parent);
    showToast(parent, true, "BALL SENSOR FAILED");
}

void deviceWorks(lv_obj_t* parent) {
    gameRuns(parent);
    showToast(parent, false, "BALL SENSOR WORKS AGAIN");
}

// -- after a game
// -----------------------------------------------------------------------------------

// The results of the games that ended, each player with the place made in the game's list
const NameFor THREE_PLAYERS[] = {
    {1, 3, 980120, 3}, {2, 2, 1288450, 3, "SEA LION SPINNER"}, {3, 0, 212300, 3}};
const NameFor BEST_OF_TWO[] = {{1, 1, 1402760, 2}, {2, 0, 655300, 2}};
const NameFor ONE_IN_LIST[] = {{1, 4, 744600, 1}};
const NameFor ONE_BEST[] = {{1, 1, 1402760, 1, "SEA LION SPINNER"}};
const NameFor ONE_MISSED[] = {{1, 0, 212300, 1}};

const NameFor* ended = THREE_PLAYERS;   // the players of the game that ended
uint8_t endedCount = 3;
uint8_t asking = 0;   // the player the name pages ask

const Step OVER_STEPS[] = {{"GO ON", "choose-name"}};
const Step CHOOSE_STEPS[] = {{"SKIP", NEXT_PLAYER}, {"NAME", NEXT_PLAYER}, {"OTHER", "name"}};
const Step NAME_STEPS[] = {{"SKIP", NEXT_PLAYER}, {"KEY", nullptr}, {"OK", NEXT_PLAYER}};
const Step SCORES_STEPS[] = {
    {"GAMES", TO_GAMES}, {"PLAY AGAIN", TO_LAUNCH}, {"TOP 5", nullptr}, {"CHAMPIONS", nullptr}};

/// Shows Game over for @p players, whom the name pages then ask in turn.
template <uint8_t N> void showGameOver(lv_obj_t* parent, const NameFor (&players)[N]) {
    static_assert(N <= GameOverView::PLAYERS_MAX, "a game has four players at most");
    ended = players;
    endedCount = N;
    asking = 0;
    GameOverView::Player results[N];
    for (uint8_t i = 0; i < N; ++i) {
        results[i] = {players[i].score, players[i].place};
    }
    GameOverView::Result r;
    r.players = results;
    r.count = N;
    r.list = "CLASSIC \u00B7 NORMAL";
    gameOver.build(parent, r, pressed, const_cast<Step*>(OVER_STEPS));
    noteBuilt("game-over-view", gameOver.built());
}

void gameOverPage(lv_obj_t* parent) {
    showGameOver(parent, THREE_PLAYERS);
}

void gameOverBest(lv_obj_t* parent) {
    showGameOver(parent, BEST_OF_TWO);
}

void gameOverSingle(lv_obj_t* parent) {
    showGameOver(parent, ONE_IN_LIST);
}

void gameOverSingleBest(lv_obj_t* parent) {
    showGameOver(parent, ONE_BEST);
}

void gameOverSingleMissed(lv_obj_t* parent) {
    showGameOver(parent, ONE_MISSED);
}

const Step OVER_NO_LIST_STEPS[] = {
    {"GO ON", nullptr}, {"GAMES", TO_GAMES}, {"PLAY AGAIN", TO_LAUNCH}};

/// Shows Game over of a race to the goal, where the second player missed it.
void gameOverTimes(lv_obj_t* parent) {
    ended = BEST_OF_TWO;
    endedCount = 2;
    asking = 0;
    const GameOverView::Player results[] = {{1000, 1, 65300}, {720, 0}};
    GameOverView::Result r;
    r.players = results;
    r.count = 2;
    r.times = true;
    r.list = "1000 CHALLENGE \u00B7 HARD";
    gameOver.build(parent, r, pressed, const_cast<Step*>(OVER_STEPS));
    noteBuilt("game-over-view", gameOver.built());
}

/// Shows Game over of a setup that keeps no list, with its buttons in place of the names.
void gameOverNoList(lv_obj_t* parent) {
    const GameOverView::Player results[] = {{845200, 0}, {512090, 0}};
    GameOverView::Result r;
    r.players = results;
    r.count = 2;
    r.kept = false;
    r.seconds = COUNTDOWN_S;
    gameOver.build(parent, r, pressed, const_cast<Step*>(OVER_NO_LIST_STEPS));
    noteBuilt("game-over-view", gameOver.built());
}

void chooseNamePage(lv_obj_t* parent) {
    static const char* const NAMES[] = {"LEA", "ANNA", "MAXI", "JULE", "TOM", "PAPA"};
    // The first player took LEA, so the later players see the others.
    const uint8_t taken = asking % endedCount == 0 ? 0 : 1;
    chooseName.build(parent, ended[asking % endedCount], NAMES + taken, uint8_t(6 - taken),
                     taken == 0, pressed, const_cast<Step*>(CHOOSE_STEPS));
    noteBuilt("choose-name-view", chooseName.built());
}

void namePage(lv_obj_t* parent) {
    nameEntry.build(parent, ended[asking % endedCount], pressed, const_cast<Step*>(NAME_STEPS));
    noteBuilt("name-view", nameEntry.built());
}

void countDown(lv_timer_t*) {
    ++ticks;
    if (ticks >= COUNTDOWN_S) {
        throughCurtain("launch-card", "CLASSIC");
        return;
    }
    highScores.setCountdown(uint8_t(COUNTDOWN_S - ticks));
}

void highScoresPage(lv_obj_t* parent) {
    const HighScoresView::Entry entries[] = {{"ANNA", 1352330, false},
                                             {"MAXI", 1288450, true},
                                             {"LEA", 980120, true},
                                             {"JULE", 744600, false},
                                             {"TOM", 512090, false}};
    const HighScoresView::Record records[] = {{"Sea Lion Spinner", "MAXI", 23, true},
                                              {"Bumper Basher", "ANNA", 1204, false}};
    highScores.build(parent, "CLASSIC \u00B7 NORMAL", entries, 5, records, 2, nullptr, false,
                     COUNTDOWN_S, pressed, const_cast<Step*>(SCORES_STEPS));
    noteBuilt("high-scores-view", highScores.built());
    every(COUNTDOWN_MS, countDown);
}

void highScoresChampions(lv_obj_t* parent) {
    highScoresPage(parent);
    highScores.showChampions(true);
}

void chooseNameSecond(lv_obj_t* parent) {
    ended = THREE_PLAYERS;
    endedCount = 3;
    asking = 1;
    chooseNamePage(parent);
}

// -- sound and lights
// ------------------------------------------------------------------------------

const Step SOUND_STEPS[] = {{"BACK", BACK}, {"MUSIC", nullptr}, {"EFFECTS", nullptr}};
const Step LIGHTS_STEPS[] = {
    {"BACK", BACK}, {"PLAYFIELD", nullptr}, {"AMBIENT", nullptr}, {"SCREEN", nullptr}};

/// Builds Sound or Lights.
void buildLevels(lv_obj_t* parent, const LevelsView::Levels& l, const Step* steps) {
    levels.build(parent, l, pressed, const_cast<Step*>(steps));
    noteBuilt("levels-view", levels.built());
}

void soundPage(lv_obj_t* parent) {
    LevelsView::Levels l;
    l.title = "SOUND";
    l.fill = controls::Fill::SOUND;
    l.names[0] = "MUSIC";
    l.names[1] = "EFFECTS";
    l.values[0] = 50;
    l.values[1] = 70;
    buildLevels(parent, l, SOUND_STEPS);
}

void lightsPage(lv_obj_t* parent) {
    LevelsView::Levels l;
    l.title = "LIGHTS";
    l.fill = controls::Fill::LIGHT;
    l.names[0] = "PLAYFIELD";
    l.names[1] = "AMBIENT";
    l.names[2] = "SCREEN";
    l.count = LevelsView::MOST;
    l.values[0] = 80;
    l.values[1] = 60;
    l.values[2] = 100;
    buildLevels(parent, l, LIGHTS_STEPS);
}

// -- machine and service
// ---------------------------------------------------------------------------

const WarningLightsView::Tile TILES[] = {
    {"Sea lion sensor", Light::WORKS}, {"Drain beam", Light::UNCONFIRMED},
    {"Solenoids", Light::WORKS},       {"Ball sensors", Light::FAILED},
    {"Targets & bells", Light::WORKS}, {"Separator", Light::UNCONFIRMED},
    {"Lights", Light::UNCONFIRMED},    {"Speaker", Light::UNCONFIRMED},
    {"Memory card", Light::WORKS},     {"Toggle", Light::UNLIT},
    {"Screen", Light::WORKS},
};
constexpr int32_t FAILED_TILE = 3;
constexpr uint8_t WARNINGS_COUNT = 8;   // the entries of the gallery's list of warnings
const Step TILES_STEPS[] = {{"BACK", BACK}, {"TILE", nullptr}, {"WARNINGS", "warnings"}};
const Step FAILED_STEPS[] = {{"OK", BACK}};
const Step WARNINGS_STEPS[] = {{"BACK", BACK}};
const Step SERVICE_STEPS[] = {{"BACK", BACK},
                              {"RECORD", "ball-sensors"},
                              {"CALIBRATE", "calibrate-touch"},
                              {"ADAPTER", nullptr},
                              {"TEST", "test-menu"}};
uint8_t adapterA = ServiceView::SMALL_ADAPTER_A;   // what the host would save in the config

void servicePressed(uint8_t action, int32_t value, void* context) {
    if (action == ServiceView::ADAPTER) {
        adapterA = uint8_t(value);
    }
    pressed(action, value, context);
}
const Step SENSORS_STEPS[] = {{"BACK", BACK}, {"SENSOR", nullptr}};
const Step RECORD_STEPS[] = {{"CANCEL", BACK}, {"START", nullptr}, {"DONE", BACK}};
const Step CALIBRATE_STEPS[] = {{"CANCEL", BACK}};

void tilePressed(uint8_t action, int32_t value, void* context) {
    pressed(action, value, context);
    if (action == WarningLightsView::TILE && value == FAILED_TILE) {
        open("failed-device");
    }
}

void warningLightsPage(lv_obj_t* parent) {
    warningLights.build(parent, TILES, sizeof(TILES) / sizeof(TILES[0]), WARNINGS_COUNT,
                        tilePressed, const_cast<Step*>(TILES_STEPS));
    warningLights.showStore(true, false);
    noteBuilt("warning-lights-view", warningLights.built());
}

void failedDevice(lv_obj_t* parent) {
    warningLightsPage(parent);
    NoticeView::Notice n;
    n.tone = Tone::FAULT;
    n.title = "BALL SENSORS";
    n.lines[0] = {Light::FAILED, true, "Top lane 2 failed",
                  "Its sensor reads as covered. The game goes on without this lane."};
    n.lines[1] = {Light::WORKS, true, "15 sensors work", ""};
    n.count = 2;
    n.modal = true;
    n.width = NoticeView::DIALOG_PX;
    buildNotice(overNotice, parent, n, FAILED_STEPS);
}

void warningsPage(lv_obj_t* parent) {
    const WarningsView::Warning list[] = {
        {"Config", "audio.music_volume is 1.4, held at 1", 2},
        {"Sounds", "Starting volumes too loud together, effects lowered to 0.87", 1},
        {"Lamps", "Group \"stars\" names lamp \"star-800\", which is missing", 1},
        {"Config", "ir.release_sigma is missing, the default holds", 1},
        {"Game", "Mode \"multiball\" plays the missing sound \"jackpot2\"", 3},
        {"Card", "Writing the log took 412 ms", 1},
        {"Lamps", "Group \"ramps\" is empty", 1},
        {"Config", "servo.speed_deg_s is 900, held at 600", 1},
    };
    warnings.build(parent, list, sizeof(list) / sizeof(list[0]), pressed,
                   const_cast<Step*>(WARNINGS_STEPS));
    noteBuilt("warnings-view", warnings.built());
}

void servicePage(lv_obj_t* parent) {
    ServiceView::About a;
    a.firmware = "5835ccf";
    a.config = "/config.yml \xC2\xB7 saved";
    a.adapterA = adapterA;
    service.build(parent, a, servicePressed, const_cast<Step*>(SERVICE_STEPS));
    noteBuilt("service-view", service.built());
}

// Service with the dialog that asks to change the adapter, as a tap on its row opens it.
void adapterDialog(lv_obj_t* parent) {
    servicePage(parent);
    lv_obj_send_event(service.built().object("adapter"), LV_EVENT_CLICKED, nullptr);
    noteBuilt("adapter-dialog", service.asked());
}

SensorsView::Sensor SENSORS[] = {
    {"Top lane 1", SensorsView::Recorded::YES}, {"Top lane 2", SensorsView::Recorded::YES},
    {"Top lane 3", SensorsView::Recorded::YES}, {"Inlane 1", SensorsView::Recorded::YES},
    {"Inlane 2", SensorsView::Recorded::YES},   {"Inlane 3", SensorsView::Recorded::NO},
    {"Inlane 4", SensorsView::Recorded::YES},   {"Drain 1", SensorsView::Recorded::YES},
    {"Drain 2", SensorsView::Recorded::YES},    {"Scoop", SensorsView::Recorded::YES},
};
constexpr uint8_t SENSOR_COUNT = sizeof(SENSORS) / sizeof(SENSORS[0]);
uint8_t chosenSensor = 0;   // the sensor the recording page records

void sensorPressed(uint8_t action, int32_t value, void* context) {
    pressed(action, value, context);
    if (action == SensorsView::SENSOR) {
        chosenSensor = uint8_t(value);
        open("record-sensor");
    }
}

void sensorsPage(lv_obj_t* parent) {
    sensors.build(parent, SENSORS, SENSOR_COUNT, sensorPressed, const_cast<Step*>(SENSORS_STEPS));
    noteBuilt("sensors-view", sensors.built());
}

RecordSensorView::Stage stage = RecordSensorView::Stage::CLEAR;
int32_t measured = 0;   // the made-up measurement's progress in percent

// A measurement runs to its end and leads to the next stage. The ball's measurement records the
// sensor.
void measure(lv_timer_t*) {
    using Stage = RecordSensorView::Stage;
    measured += PROGRESS_STEP;
    recordSensor.setProgress(measured);
    if (measured < controls::SLIDER_MAX) {
        return;
    }
    lv_timer_delete(timer);
    timer = nullptr;
    if (stage == Stage::MEASURING_CLEAR) {
        stage = Stage::BALL;
        recordSensor.setStage(stage);
        return;
    }
    stage = Stage::DONE;
    SENSORS[chosenSensor].recorded = SensorsView::Recorded::YES;
    recordSensor.setStage(stage, "The next start uses the new values.");
}

void recordPressed(uint8_t action, int32_t value, void* context) {
    using Stage = RecordSensorView::Stage;
    pressed(action, value, context);
    if (action == RecordSensorView::START && timer == nullptr) {
        stage = stage == Stage::CLEAR ? Stage::MEASURING_CLEAR : Stage::MEASURING_BALL;
        recordSensor.setStage(stage);
        measured = 0;
        every(PROGRESS_STEP_MS, measure);
    }
}

void recordPage(lv_obj_t* parent) {
    stage = RecordSensorView::Stage::CLEAR;
    recordSensor.build(parent, SENSORS[chosenSensor].name, recordPressed,
                       const_cast<Step*>(RECORD_STEPS));
    noteBuilt("record-sensor-view", recordSensor.built());
}

void markStep(lv_timer_t*) {
    ++ticks;
    // Each mark is held green for a step, then the next mark shows.
    if (ticks % 2 == 1) {
        calibrate.setHeld(true);
    } else {
        calibrate.setMark(uint8_t((ticks / 2) % CalibrateTouchView::MARKS));
    }
}

void calibratePage(lv_obj_t* parent) {
    calibrate.build(parent, pressed, const_cast<Step*>(CALIBRATE_STEPS));
    noteBuilt("calibrate-touch-view", calibrate.built());
    every(MARK_STEP_MS, markStep);
}

// -- the operator test ----------------------------------------------------------------------------

int32_t lightOf(Light light) {
    return int32_t(light);
}

TestMenuView testMenu;
SeaLionTestView seaLionTest;
DrainBeamTestView drainBeamTest;
BallSensorsTestView ballSensorsTest;
SolenoidsTestView solenoidsTest;
SeparatorTestView separatorTest;
LightsTestView lightsTest;
CardTestView cardTest;
ToggleTestView toggleTest;

/// The scene each tile opens, in the order of the warning lights' tiles. The targets with the
/// bells and the speaker have no station, and the screen's tile opens the touch calibration.
const char* const STATION_SCENES[deviceTiles::COUNT] = {
    "test-sea-lion", "test-drain-beam", "test-solenoids",  "test-ball-sensors",
    nullptr,         "test-separator",  "test-lights",     nullptr,
    "test-card",     "test-toggle",     "calibrate-touch",
};
const char* tileNames[deviceTiles::COUNT] = {};

const Step TEST_MENU_STEPS[] = {{"BACK", BACK}, {"STATION", nullptr}};
const Step SEA_LION_STEPS[] = {{"BACK", BACK}, {"ZERO", nullptr}};
const Step DRAIN_BEAM_STEPS[] = {{"BACK", BACK}};
const Step BALL_SENSORS_STEPS[] = {{"BACK", BACK}, {"CHOOSE", nullptr}};
const Step SOLENOIDS_STEPS[] = {{"BACK", BACK},    {"CHOOSE", nullptr}, {"MINUS", nullptr},
                                {"PLUS", nullptr}, {"FIRE", nullptr},   {"BUMPERS", nullptr},
                                {"ARM", nullptr},  {"CYCLE", nullptr},  {"SAVE", nullptr}};
const Step SEPARATOR_STEPS[] = {{"BACK", BACK},     {"GO START", nullptr}, {"GO END", nullptr},
                                {"MINUS", nullptr}, {"PLUS", nullptr},     {"SAVE", nullptr}};
const Step LIGHTS_TEST_STEPS[] = {
    {"BACK", BACK}, {"ALL ON", nullptr}, {"COLORS", nullptr}, {"DEMO", nullptr}, {"OFF", nullptr}};
const Step CARD_STEPS[] = {{"BACK", BACK}, {"WRITE", nullptr}};
const Step TOGGLE_STEPS[] = {{"BACK", BACK}};

void testMenuPressed(uint8_t action, int32_t value, void* context) {
    pressed(action, value, context);
    if (action == TestMenuView::STATION && value >= 0 && value < int32_t(deviceTiles::COUNT) &&
        STATION_SCENES[value] != nullptr) {
        open(STATION_SCENES[value]);
    }
}

void testMenuPage(lv_obj_t* parent) {
    uint16_t stations = 0;
    for (uint8_t t = 0; t < deviceTiles::COUNT; ++t) {
        tileNames[t] = deviceTiles::name(t);
        stations = uint16_t(stations | (STATION_SCENES[t] != nullptr ? 1U << t : 0U));
    }
    testMenu.tiles(tileNames, deviceTiles::COUNT, stations);
    testMenu.build(parent, testMenuPressed, const_cast<Step*>(TEST_MENU_STEPS));
    char name[TestView::TEXT_CHARS];
    for (uint8_t t = 0; t < deviceTiles::COUNT; ++t) {
        snprintf(name, sizeof name, "bulb.%u", unsigned(t));
        testMenu.set(name, lightOf(TILES[t].light));
    }
    noteBuilt(testMenu.layout(), testMenu.built());
}

void seaLionTestPage(lv_obj_t* parent) {
    seaLionTest.build(parent, pressed, const_cast<Step*>(SEA_LION_STEPS));
    seaLionTest.set("state", lightOf(Light::WORKS));
    seaLionTest.set("needle", 1275);
    seaLionTest.set("degrees", 127);
    seaLionTest.set("turns", 3);
    seaLionTest.set("steps", 4549);
    seaLionTest.setText("direction", "steps up");
    seaLionTest.set("magnet", lightOf(Light::WORKS));
    seaLionTest.set("agc", 42);
    seaLionTest.set("gain", 54);
    noteBuilt(seaLionTest.layout(), seaLionTest.built());
}

void drainBeamTestPage(lv_obj_t* parent) {
    drainBeamTest.build(parent, pressed, const_cast<Step*>(DRAIN_BEAM_STEPS));
    drainBeamTest.set("state", lightOf(Light::UNCONFIRMED));
    drainBeamTest.set("blocked", lightOf(Light::LIT));
    drainBeamTest.set("ball", 1);
    drainBeamTest.set("clear", 0);
    noteBuilt(drainBeamTest.layout(), drainBeamTest.built());
}

int32_t chosenBallSensor = 0;   // the sensor the made-up ball sensors' page shows the levels of
constexpr int32_t BALL_SENSOR_CLEAR = 212;   // a made-up sensor's value over a clear track
constexpr int32_t BALL_SENSOR_BALL = 540;    // and with a ball on it
constexpr uint8_t BALL_SENSOR_HELD = 4;      // the made-up sensor a ball lies on
constexpr uint8_t BALL_SENSOR_FAILED = 5;    // the made-up sensor that has failed

void showBallSensors() {
    char name[TestView::TEXT_CHARS];
    for (uint8_t at = 0; at < SENSOR_COUNT; ++at) {
        const bool held = at == BALL_SENSOR_HELD;
        snprintf(name, sizeof name, "name.%u", unsigned(at));
        ballSensorsTest.setText(name, SENSORS[at].name);
        snprintf(name, sizeof name, "value.%u", unsigned(at));
        ballSensorsTest.set(name, held ? BALL_SENSOR_BALL : BALL_SENSOR_CLEAR + at);
        snprintf(name, sizeof name, "light.%u", unsigned(at));
        ballSensorsTest.set(name, lightOf(at == BALL_SENSOR_FAILED ? Light::FAILED
                                          : held                   ? Light::LIT
                                                                   : Light::WORKS));
        snprintf(name, sizeof name, "chosen.%u", unsigned(at));
        ballSensorsTest.set(name, at == chosenBallSensor ? 1 : 0);
    }
}

void ballSensorsPressed(uint8_t action, int32_t value, void* context) {
    pressed(action, value, context);
    if (action == BallSensorsTestView::CHOOSE && value >= 0 && value < int32_t(SENSOR_COUNT)) {
        chosenBallSensor = value;
        showBallSensors();
    }
}

void ballSensorsTestPage(lv_obj_t* parent) {
    ballSensorsTest.show(SENSOR_COUNT);
    ballSensorsTest.build(parent, ballSensorsPressed, const_cast<Step*>(BALL_SENSORS_STEPS));
    ballSensorsTest.set("state", lightOf(Light::FAILED));
    ballSensorsTest.setText("fault", "Inlane 3 has failed");
    ballSensorsTest.set("sensors", SENSOR_COUNT);
    showBallSensors();
    noteBuilt(ballSensorsTest.layout(), ballSensorsTest.built());
}

// the coils the made-up coils' page acts on, bit 0 for coil 0
uint8_t chosenCoils = 0b0101;
int32_t coilPulls[SolenoidsTestView::COILS] = {18, 20, 20, 24};
constexpr int32_t SAVED_PULL_MS = 20;   // what the made-up config holds for every coil

void showCoils() {
    char name[TestView::TEXT_CHARS];
    bool unsaved = false;
    for (uint8_t c = 0; c < SolenoidsTestView::COILS; ++c) {
        snprintf(name, sizeof name, "chosen.%u", unsigned(c));
        solenoidsTest.set(name, (chosenCoils >> c) & 1);
        snprintf(name, sizeof name, "pull.%u", unsigned(c));
        solenoidsTest.set(name, coilPulls[c]);
        unsaved = unsaved || coilPulls[c] != SAVED_PULL_MS;
    }
    solenoidsTest.set("unsaved", unsaved ? 1 : 0);
}

void solenoidsPressed(uint8_t action, int32_t value, void* context) {
    pressed(action, value, context);
    if (action == SolenoidsTestView::CHOOSE) {
        chosenCoils = uint8_t(chosenCoils ^ (1U << value));
    } else if (action == SolenoidsTestView::MINUS || action == SolenoidsTestView::PLUS) {
        for (uint8_t c = 0; c < SolenoidsTestView::COILS; ++c) {
            if ((chosenCoils & (1U << c)) != 0) {
                coilPulls[c] = coilPulls[c] + (action == SolenoidsTestView::PLUS ? 1 : -1);
            }
        }
    } else if (action == SolenoidsTestView::SAVE) {
        for (int32_t& pull : coilPulls) {
            pull = SAVED_PULL_MS;
        }
    }
    showCoils();
}

void solenoidsTestPage(lv_obj_t* parent) {
    static const char* const NAMES[SolenoidsTestView::COILS] = {"Bumper 1", "Bumper 2", "Bumper 3",
                                                                "Scoop"};
    static const int32_t HITS[SolenoidsTestView::COILS] = {3, 1, 0, 2};
    solenoidsTest.build(parent, solenoidsPressed, const_cast<Step*>(SOLENOIDS_STEPS));
    solenoidsTest.set("state", lightOf(Light::WORKS));
    solenoidsTest.set("armed", lightOf(Light::LIT));
    solenoidsTest.set("arm_left", 42);
    char name[TestView::TEXT_CHARS];
    for (uint8_t c = 0; c < SolenoidsTestView::COILS; ++c) {
        snprintf(name, sizeof name, "name.%u", unsigned(c));
        solenoidsTest.setText(name, NAMES[c]);
        snprintf(name, sizeof name, "hits.%u", unsigned(c));
        solenoidsTest.set(name, HITS[c]);
        snprintf(name, sizeof name, "ball.%u", unsigned(c));
        solenoidsTest.set(name, lightOf(c == 2 ? Light::LIT : Light::UNLIT));
    }
    showCoils();
    noteBuilt(solenoidsTest.layout(), solenoidsTest.built());
}

void separatorTestPage(lv_obj_t* parent) {
    static const char* const NAMES[SeparatorTestView::SETTINGS] = {"Start", "End", "Speed"};
    static const char* const UNITS[SeparatorTestView::SETTINGS] = {"deg", "deg", "deg/s"};
    static const int32_t VALUES[SeparatorTestView::SETTINGS] = {0, 42, 50};
    separatorTest.build(parent, pressed, const_cast<Step*>(SEPARATOR_STEPS));
    separatorTest.set("state", lightOf(Light::UNCONFIRMED));
    separatorTest.setText("position", "at the start");
    separatorTest.set("unsaved", 1);
    char name[TestView::TEXT_CHARS];
    for (uint8_t i = 0; i < SeparatorTestView::SETTINGS; ++i) {
        snprintf(name, sizeof name, "name.%u", unsigned(i));
        separatorTest.setText(name, NAMES[i]);
        snprintf(name, sizeof name, "value.%u", unsigned(i));
        separatorTest.set(name, VALUES[i]);
        snprintf(name, sizeof name, "unit.%u", unsigned(i));
        separatorTest.setText(name, UNITS[i]);
    }
    noteBuilt(separatorTest.layout(), separatorTest.built());
}

void lightsTestPage(lv_obj_t* parent) {
    lightsTest.build(parent, pressed, const_cast<Step*>(LIGHTS_TEST_STEPS));
    lightsTest.set("state", lightOf(Light::UNCONFIRMED));
    lightsTest.setText("mode", "single lamp");
    lightsTest.setText("lamp", "top-lane-2");
    lightsTest.set("place", 7);
    lightsTest.set("lamps", 64);
    noteBuilt(lightsTest.layout(), lightsTest.built());
}

void cardTestPage(lv_obj_t* parent) {
    cardTest.build(parent, pressed, const_cast<Step*>(CARD_STEPS));
    cardTest.set("state", lightOf(Light::WORKS));
    cardTest.set("lost", 0);
    cardTest.setText("result", "passed in 14 ms");
    noteBuilt(cardTest.layout(), cardTest.built());
}

void toggleTestPage(lv_obj_t* parent) {
    toggleTest.build(parent, pressed, const_cast<Step*>(TOGGLE_STEPS));
    toggleTest.set("state", lightOf(Light::UNCONFIRMED));
    toggleTest.set("up", lightOf(Light::LIT));
    toggleTest.set("position", 1);
    noteBuilt(toggleTest.layout(), toggleTest.built());
}

const Entry SCENES[] = {
    {{"loading", "Loading at the start", "start"}, loadingSign, false},
    {{"start-report", "Start report", "start"}, startReport, false},
    {{"restarted", "Restarted", "start"}, restarted, false},
    {{"no-card", "No memory card", "start"}, noCard, false},
    {{"launch-card", "Launch card", "games"}, launchCard, false},
    {{"games", "Games", "games"}, [](lv_obj_t* p) { gameChoice(p, 0); }, false},
    {{"broken-game", "A game that cannot start", "games"},
     [](lv_obj_t* p) { gameChoice(p, 1); },
     false},
    {{"lacking-game", "A game that needs missing parts", "games"},
     [](lv_obj_t* p) { gameChoice(p, 2); },
     false},
    {{"game-needs", "What a game needs", "games"}, gameNeeds, false},
    {{"rules", "Rule card", "games"}, [](lv_obj_t* p) { rulesPage(p, false); }, false},
    {{"setup", "A game's setup", "games"}, setupPage, false},
    {{"score-lists", "A game's high scores", "games"}, scoreListsPage, false},
    {{"curtain", "Curtain", "games"}, curtainScene, false},
    {{"curtain-closed", "Curtain, closed", "games"}, curtainClosed, false},
    {{"settings", "Menu", "settings"}, settingsPage, false},
    {{"extras", "Settings", "settings"}, extrasPage, false},
    {{"game-list", "Game settings", "settings"}, gameListPage, false},
    {{"game-settings", "A game's settings", "settings"}, gameSettingsPage, false},
    {{"game-stats", "A game's stats", "settings"}, [](lv_obj_t* p) { gameStats(p, false); }, false},
    {{"reset-stats", "Reset a game's stats", "settings"}, resetStats, false},
    {{"game-stats-reset", "A game's stats, reset", "settings"},
     [](lv_obj_t* p) { gameStats(p, true); },
     false},
    {{"game-runs", "Game runs", "in-game"}, gameRuns, true},
    {{"menu", "Menu", "in-game"}, menuScene, true},
    {{"end-game", "End the game", "in-game"}, endGame, true},
    {{"rules-in-game", "Rule card in a game", "in-game"},
     [](lv_obj_t* p) { rulesPage(p, true); },
     false},
    {{"balls", "A ball is missing", "in-game"}, ballsPage, true},
    {{"shake", "Shake the machine", "in-game"}, shakePage, true},
    {{"device-fails", "A device fails", "in-game"}, deviceFails, true},
    {{"device-works", "A device works again", "in-game"}, deviceWorks, true},
    {{"game-over", "Game over", "post-game"}, gameOverPage, false},
    {{"game-over-best", "Game over, new high score", "post-game"}, gameOverBest, false},
    {{"game-over-single", "Game over, one player in the list", "post-game"}, gameOverSingle, false},
    {{"game-over-single-best", "Game over, one player, new high score", "post-game"},
     gameOverSingleBest,
     false},
    {{"game-over-single-missed", "Game over, one player off the list", "post-game"},
     gameOverSingleMissed,
     false},
    {{"game-over-times", "Game over, a list of times", "post-game"}, gameOverTimes, false},
    {{"game-over-no-list", "Game over, a setup without a list", "post-game"},
     gameOverNoList,
     false},
    {{"choose-name", "Choose a name", "post-game"}, chooseNamePage, false},
    {{"name", "Name", "post-game"}, namePage, false},
    {{"choose-name-second", "Choose a name, second of three", "post-game"},
     chooseNameSecond,
     false},
    {{"high-scores", "High scores", "post-game"}, highScoresPage, false},
    {{"high-scores-champions", "High scores, champions", "post-game"}, highScoresChampions, false},
    {{"sound", "Sound", "settings"}, soundPage, false},
    {{"lights", "Lights", "settings"}, lightsPage, false},
    {{"warning-lights", "Warning lights", "status"}, warningLightsPage, false},
    {{"failed-device", "Failed device", "status"}, failedDevice, false},
    {{"warnings", "Warnings", "status"}, warningsPage, false},
    {{"service", "Service", "service"}, servicePage, false},
    {{"adapter-dialog", "Adapter dialog", "service"}, adapterDialog, false},
    {{"ball-sensors", "Ball sensors", "service"}, sensorsPage, false},
    {{"record-sensor", "Record a sensor", "service"}, recordPage, false},
    {{"calibrate-touch", "Calibrate touch", "service"}, calibratePage, false},
    {{"test-menu", "Devices", "test"}, testMenuPage, false},
    {{"test-sea-lion", "Sea lion", "test"}, seaLionTestPage, false},
    {{"test-drain-beam", "Drain beam", "test"}, drainBeamTestPage, false},
    {{"test-ball-sensors", "Ball sensors", "test"}, ballSensorsTestPage, false},
    {{"test-solenoids", "Solenoids", "test"}, solenoidsTestPage, false},
    {{"test-separator", "Separator", "test"}, separatorTestPage, false},
    {{"test-lights", "Lights", "test"}, lightsTestPage, false},
    {{"test-card", "Memory card", "test"}, cardTestPage, false},
    {{"test-toggle", "Toggle", "test"}, toggleTestPage, false},
    {{"free-play", "Free play", "games"}, freePlayScene, false},
    {{"free-play-four", "Free play with four players", "games"}, freePlayFourScene, false},
    {{"game-slide", "A game's slide", "games"}, gameSlideScene, false},
};
constexpr size_t SCENE_COUNT = sizeof(SCENES) / sizeof(SCENES[0]);
GalleryScene table[SCENE_COUNT];

const Entry* find(const char* key) {
    for (const Entry& e : SCENES) {
        if (strcmp(e.scene.key, key) == 0) {
            return &e;
        }
    }
    return nullptr;
}

void follow(const char* to) {
    if (strcmp(to, BACK) == 0) {
        back();
    } else if (strcmp(to, TO_LAUNCH) == 0) {
        throughCurtain("launch-card", "CLASSIC");
    } else if (strcmp(to, TO_GAMES) == 0) {
        throughCurtain("games", "GAMES");
    } else if (strcmp(to, NEXT_PLAYER) == 0) {
        // Every player is asked in turn, whether the one before entered a name or skipped.
        ++asking;
        if (asking < endedCount) {
            replace("choose-name");
        } else {
            replace("high-scores");
        }
    } else {
        open(to);
    }
}

}   // namespace

void galleryBegin(Screen& screen, GalleryNote note, GalleryGo go, GalleryPreview preview,
                  GalleryMenu menu) {
    screenShown = &screen;
    previewFn = preview;
    menuFn = menu;
    noteFn = note;
    goFn = go;
    Slide::watch(watchSlides);
}

const GalleryScene* galleryScenes(size_t& count) {
    for (size_t i = 0; i < SCENE_COUNT; ++i) {
        table[i] = SCENES[i].scene;
    }
    count = SCENE_COUNT;
    return table;
}

const char* galleryBuild(const char* key, lv_obj_t* parent, bool picked) {
    const Entry* e = find(key);
    if (e == nullptr) {
        return nullptr;
    }
    if (picked) {
        depth = 0;
        shown = nullptr;
    }
    builtCount = 0;
    e->build(parent);
    shown = e->scene.key;
    return shown;
}

bool galleryInGame(const char* key) {
    const Entry* e = find(key);
    return e != nullptr && e->inGame;
}

void gallerySlide(const char* layout, const GalleryValue* values, size_t count) {
    slideShown = layout;
    slideValues.set(values, count);
}

void galleryOpen(const char* key) {
    open(key);
}

const GalleryObject* galleryObjects(const char* layout, size_t& count) {
    count = 0;
    for (size_t i = 0; i < builtCount; ++i) {
        if (strcmp(built[i].layout, layout) == 0) {
            const std::vector<GalleryObject>& objects = created[built[i].slide];
            count = objects.size();
            return objects.data();
        }
    }
    return nullptr;
}

bool galleryPlay(const char* layout, const char* transition) {
    // A toast hides once it has left, so each of its transitions starts from the toast standing
    // where its file places it.
    if (strcmp(layout, "toast-view") == 0 && toast.isOpen()) {
        toast.show(toastFailed, toastTitle, "Top lane 2", true);
        noteBuilt("toast-view", toast.built());
    }
    for (size_t i = 0; i < builtCount; ++i) {
        if (strcmp(built[i].layout, layout) == 0) {
            // A view hands out its slide to read only. The slide stays the view's, and only the
            // play changes where its objects stand.
            const_cast<Slide*>(built[i].slide)->play(transition);
            return true;
        }
    }
    return false;
}

void galleryLeave() {
    for (lv_timer_t** t : {&timer, &curtainTimer}) {
        if (*t != nullptr) {
            lv_timer_delete(*t);
            *t = nullptr;
        }
    }
}
