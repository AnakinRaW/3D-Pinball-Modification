// The screen in the Arcade's WebAssembly module. The firmware's screen component draws with LVGL
// into the simulated display, whose pixels the browser reads. The firmware's touch driver reads the
// simulated touch controller, which answers with the finger the browser reports, so taps, holds
// and moves come out of the driver as they do on the machine. The scene "host" runs the firmware's
// game host with its screens and the built-in game. Beside it, a stand-in for a game fills the
// game's layers, a page shows every control of the host's screens, the gallery shows every view of
// the host with made-up data, and a stand-in for the host's menu follows the swipe at the right
// edge while a scene of a running game shows.
#include "screen-simulator.h"
#include <emscripten/bind.h>
#include <emscripten/val.h>
#include <memory>
#include <stdio.h>
#include <string>
#include <vector>
#include "components/screen.h"
#include "core/clock.h"
#include "core/event-queue.h"
#include "drivers/display.h"
#include "drivers/driver-base.h"
#include "drivers/touch.h"
#include "host-simulator.h"
#include "host/file-system-access.h"
#include "host/screen-access.h"
#include "components/controls.h"
#include "host/views/in-game/edge-menu-view.h"
#include "logging/debug-log.h"
#include "video-simulator.h"
#include "view-gallery.h"

using emscripten::val;

/// The host's menu at the right edge for the gallery's scenes of a running game. It follows the
/// swipe and gives the menu's rows made-up figures. It reaches the host's layer and the swipe
/// through ScreenAccess. The menu comes from its layout file.
class MenuStandIn {
public:
    /// Places the menu at the right edge on the host's layer, built from its layout file.
    static void build(Screen& screen);

    /// Builds the menu afresh from its layout file and opens it over the gallery's scene.
    ///
    /// @return  The objects of the menu built from its file.
    static const Slide* open();

    /// Gets the host's layer, which the pages of the gallery stand on.
    static lv_obj_t* layer(Screen& screen) { return ScreenAccess::hostLayer(screen); }

    /// Brings the menu in front of a scene placed after it.
    static void raise();

    /// Plays the boot film from the card's root on the whole screen, over and over and without its
    /// sound, on a slide in front of the game.
    ///
    /// @return  False when the screen has no slide for it or the video player refuses it.
    static bool playBootFilm(Screen& screen);

    /// Takes the boot film's slide away, with the film.
    static void stopBootFilm(Screen& screen);

    /// Plays a game's preview from its directory in @p viewport, over and over and without sound.
    static void playPreview(lv_obj_t* viewport, const char* game);

    /// Hands the menu the touch at the right edge: the hint, the swipe and its let-go.
    ///
    /// @param inGame  Whether a game runs, the only time the menu comes in.
    /// @note          Every pass calls it, after the touch events.
    static void follow(Screen& screen, bool inGame);

    /// Closes an open menu, as a tap on the game does.
    static void tapped();

    /// Takes an open menu away at once, for a scene that comes in its place. A menu that closes
    /// already goes on closing.
    static void leave();

private:
    /// Takes an item the player chose in the menu.
    static void chosen(EdgeMenuView::Item item, void* context);

    /// Hands the menu its rows' made-up figures and whether the sound is muted.
    static void showStatus();

    /// Builds the menu from its layout file in place of the one standing.
    static void rebuild();

    static Screen* hostScreen;   // the screen build() placed the menu on
    static std::unique_ptr<EdgeMenuView> menu;
    static ScreenAccess::Edge last;
    static bool muted;
};

Screen* MenuStandIn::hostScreen = nullptr;
std::unique_ptr<EdgeMenuView> MenuStandIn::menu;
ScreenAccess::Edge MenuStandIn::last = ScreenAccess::Edge::NONE;
bool MenuStandIn::muted = false;

namespace {

constexpr uint32_t US_PER_MS = 1000;
constexpr uint32_t TOUCH_READY_MS =
    580;   // touch.cpp: the controller's first answer after power-up
constexpr uint32_t EVENTS_PER_PASS = 16;   // the driver events one pass takes at most
constexpr size_t EVENTS_KEPT = 256;        // the events screenEvents() hands over at most
// FT6x06 register map: TD_STATUS holds the number of touch points, and the upper four bits of a
// coordinate share P1_XH and P1_YH with the event flag
constexpr uint8_t ONE_TOUCH = 1;
constexpr uint8_t NO_TOUCH = 0;
constexpr uint8_t CONTACT_FLAG = 0x80;
constexpr uint8_t BYTE_BITS = 8;
constexpr uint8_t READ_BYTES = 5;
constexpr uint8_t GAME_LAYER_KEY = 1;   // the stand-in game's slide
constexpr uint8_t GAME_LAYER_PRIORITY = 1;
// The boot film's slide, in front of the stand-in game as the boot film stands on the machine
constexpr Layer BOOT_LAYER = {2, 2};
constexpr char BOOT_FILM[] = "intro";   // media.md: video/intro.rgb at the card's root
constexpr char BOOT_FILM_SCENE[] = "boot-film";
constexpr char PREVIEW[] = "preview";   // game-files.md: a game's video/preview.rgb
constexpr char HOST_SCENE[] = "host";   // the firmware's game host
constexpr uint32_t NIGHT = 0x0e061a;    // host-screens.md: the screen's background
constexpr int32_t GAME_TITLE_Y = 64;    // the stand-in game's lettering and its score
constexpr int32_t GAME_SCORE_Y = 140;
constexpr int32_t GAME_OUTLINE_PX = 2;
constexpr int32_t SCENE_PERCENT = 100;     // a scene covers the whole host's layer
constexpr int32_t SHEET_INSET_PX = 4;      // the controls page's margin
constexpr int32_t SHEET_BUTTON_PX = 100;   // a button's width on the controls page
constexpr int32_t SHEET_BUTTONS_Y = 46;    // the controls page's rows, from the top
constexpr int32_t SHEET_LIGHTS_Y = 94;
constexpr int32_t SHEET_SLIDER_Y = 142;
constexpr int32_t SHEET_LIST_Y = 190;
constexpr int32_t SHEET_BULB_X = 12;   // the first warning light and the step to the next
constexpr int32_t SHEET_BULB_STEP_PX = 24;
constexpr int32_t SHEET_SLIDER_START = 50;   // the slider's value at first, in percent
constexpr int32_t DIALOG_WIDTH_PX = 280;     // host-screens.md's End game dialog
constexpr int32_t DIALOG_HEIGHT_PX = 150;
constexpr int32_t DIALOG_TEXT_X = 14;
constexpr int32_t DIALOG_TEXT_Y = 42;
constexpr int32_t DIALOG_BUTTON_PX = 122;
constexpr int32_t DIALOG_BUTTONS_Y = 92;

/// An event the browser lists: a touch event of the driver, a gesture the screen made, a step of
/// the swipe and the menu, a press on a control, or the scene that shows.
struct Noted {
    const char* type;
    uint16_t x;
    uint16_t y;
    uint32_t ms;
    const char* name = nullptr;   // the control a press or a change came from
};

Display display;
EventQueue driverEvents;
DriverTick driverTick;
io::I2cBus touchBus;
Touch touch(touchBus, driverEvents, driverTick);
Screen screen(display);
IntervalTimer* tickTimer = nullptr;   // the driver tick's timer, which the passes fire
uint32_t lastTickUs = 0;
uint32_t answered = 0;   // the controller's reads the simulator has answered
Finger finger = {false, 0, 0};
std::vector<Noted> noted;

/// A pass that sent pixels to the display: when, and how many.
struct Frame {
    uint32_t ms;
    uint32_t pixels;
};
std::vector<Frame> frames;          // since the last screenFrames()
uint32_t pixelsBefore = 0;          // the display's pixels at the end of the pass before
lv_obj_t* scene = nullptr;          // what the controls page or a view stands on while it shows
lv_obj_t* controlsPage = nullptr;   // the controls page while it shows
bool inGame = false;                // the scene shown stands over the running game
bool gameRunning = false;           // a game runs, also beneath a page the menu opened
bool fromMenu = false;              // the scene to come is a page the menu opened
lv_obj_t* openDialog = nullptr;     // the dialog START opens on the controls page
bool begun = false;
bool hostShown = false;        // the firmware's host runs and leads the screen
uint32_t standInObjects = 0;   // the host layer's objects of the stand-in's menu, which come first
std::vector<lv_obj_t*> hostHidden;   // the host's objects hidden while the gallery shows

/// Hides the objects the firmware's host placed on the host's layer, so a scene of the gallery
/// shows alone, or shows them again.
void hideHost(bool hidden) {
    lv_obj_t* layer = ScreenAccess::hostLayer(screen);
    if (!hidden) {
        for (lv_obj_t* o : hostHidden) {
            lv_obj_set_hidden(o, false);
        }
        hostHidden.clear();
        return;
    }
    for (uint32_t i = standInObjects; i < lv_obj_get_child_count(layer); ++i) {
        lv_obj_t* o = lv_obj_get_child(layer, int32_t(i));
        if (!lv_obj_is_hidden(o)) {
            lv_obj_set_hidden(o, true);
            hostHidden.push_back(o);
        }
    }
}
std::string pendingScene;   // the scene a press leads to, shown on the next pass
std::string notedScene;     // the scene noted last

void note(const char* type, uint16_t x, uint16_t y) {
    if (noted.size() < EVENTS_KEPT) {
        noted.push_back({type, x, y, nowUs() / US_PER_MS});
    }
}

/// Gets the controller's reading at a picture's coordinate: the inverse of the touch driver's map
/// between the readings at the picture's two edges, rounded to the nearest reading.
uint16_t reading(int32_t first, int32_t last, uint16_t at, int32_t pixels) {
    const int32_t scaled = int32_t(at) * (last - first);
    const int32_t steps = pixels - 1;
    const int32_t rounded =
        scaled >= 0 ? (scaled * 2 + steps) / (2 * steps) : -((-scaled * 2 + steps) / (2 * steps));
    return uint16_t(first + rounded);
}

/// Ends the read the touch driver asked for with the bytes of the browser's finger.
void answerRead() {
    io::I2cTransfer* read = touchBus.reading;
    if (read == nullptr || read->requests == answered) {
        return;
    }
    answered = read->requests;
    // The landscape picture's x runs along the panel's y and its y along the panel's x, as the
    // touch driver maps them.
    const Touch::Settings s = touch.settings();
    const uint16_t panelY = reading(s.rawLeft, s.rawRight, finger.x, Display::WIDTH);
    const uint16_t panelX = reading(s.rawTop, s.rawBottom, finger.y, Display::HEIGHT);
    const uint8_t bytes[READ_BYTES] = {finger.down ? ONE_TOUCH : NO_TOUCH,
                                       uint8_t(CONTACT_FLAG | panelX >> BYTE_BITS), uint8_t(panelX),
                                       uint8_t(panelY >> BYTE_BITS), uint8_t(panelY)};
    touchBus.end(*read, bytes, 0);
}

const char* touchName(DriverEventType type) {
    switch (type) {
    case DriverEventType::TOUCH_DOWN:
        return "touchDown";
    case DriverEventType::TOUCH_MOVED:
        return "touchMoved";
    case DriverEventType::TOUCH_HELD:
        return "touchHeld";
    case DriverEventType::TOUCH_UP:
        return "touchUp";
    default:
        return nullptr;
    }
}

/// Notes a gesture for the browser. A tap on the game closes an open menu.
void showGesture(const PinballEvent& e) {
    const bool tap = e.type == EventType::SCREEN_TAPPED;
    const TouchPoint at =
        tap ? payload<EventType::SCREEN_TAPPED>(e) : payload<EventType::SCREEN_HELD>(e);
    note(tap ? "screenTapped" : "screenHeld", at.x, at.y);
    if (tap) {
        MenuStandIn::tapped();
    }
}

/// Notes a press or a change of a control on the controls page.
void noteControl(const char* name, uint16_t value) {
    if (noted.size() < EVENTS_KEPT) {
        noted.push_back({"control", value, 0, nowUs() / US_PER_MS, name});
    }
}

void openStartDialog();

// A control of the controls page names itself through its user data. START opens a dialog, and
// either of the dialog's buttons closes it.
void controlPressed(lv_event_t* e) {
    const char* name = static_cast<const char*>(lv_event_get_user_data(e));
    noteControl(name, 0);
    const std::string n = name;
    if (n == "START" && openDialog == nullptr) {
        openStartDialog();
    } else if ((n == "BACK" || n == "OK") && openDialog != nullptr) {
        controls::closeDialog(openDialog);
        openDialog = nullptr;
    }
}

void sliderChanged(lv_event_t* e) {
    lv_obj_t* track = static_cast<lv_obj_t*>(lv_event_get_current_target(e));
    noteControl("slider", uint16_t(lv_slider_get_value(track)));
}

lv_obj_t* pressable(lv_obj_t* control, const char* name) {
    lv_obj_add_event_cb(control, controlPressed, LV_EVENT_CLICKED, const_cast<char*>(name));
    return control;
}

void openStartDialog() {
    openDialog = controls::dialog(controlsPage, "START GAME?", DIALOG_WIDTH_PX, DIALOG_HEIGHT_PX);
    lv_obj_t* text = controls::label(openDialog, "The ball is served once the game begins.",
                                     &montserrat_semibold_14, controls::color::CREAM);
    lv_obj_set_width(text, DIALOG_WIDTH_PX - DIALOG_TEXT_X * 2);
    lv_obj_set_pos(text, DIALOG_TEXT_X, DIALOG_TEXT_Y);
    lv_obj_t* back = pressable(
        controls::button(openDialog, controls::Plaque::VIOLET, "BACK", DIALOG_BUTTON_PX), "BACK");
    lv_obj_align(back, LV_ALIGN_TOP_LEFT, DIALOG_TEXT_X - 2, DIALOG_BUTTONS_Y);
    lv_obj_t* ok = pressable(
        controls::button(openDialog, controls::Plaque::RED, "OK", DIALOG_BUTTON_PX), "OK");
    lv_obj_align(ok, LV_ALIGN_TOP_RIGHT, -(DIALOG_TEXT_X - 2), DIALOG_BUTTONS_Y);
}

/// Places every control on a page, as host-screens.md's controls show them.
void buildControlsPage() {
    controlsPage = scene;
    lv_obj_set_style_bg_color(controlsPage, lv_color_hex(NIGHT), 0);
    lv_obj_set_style_bg_opa(controlsPage, LV_OPA_COVER, 0);
    lv_obj_t* header = controls::header(controlsPage, "CONTROLS", true);
    pressable(controls::headerButton(header, true, LV_SYMBOL_LEFT), "back");
    pressable(controls::headerButton(header, false, LV_SYMBOL_SETTINGS), "gear");

    const struct {
        controls::Plaque plaque;
        const char* text;
    } buttons[] = {{controls::Plaque::GOLD, "PLAY"},
                   {controls::Plaque::RED, "START"},
                   {controls::Plaque::VIOLET, "CANCEL"}};
    int32_t x = SHEET_INSET_PX;
    for (const auto& b : buttons) {
        lv_obj_t* o =
            pressable(controls::button(controlsPage, b.plaque, b.text, SHEET_BUTTON_PX), b.text);
        lv_obj_set_pos(o, x, SHEET_BUTTONS_Y);
        x += SHEET_BUTTON_PX + SHEET_INSET_PX + 2;
    }
    lv_obj_t* off = pressable(
        controls::button(controlsPage, controls::Plaque::RED, "OFF", SHEET_BUTTON_PX), "OFF");
    lv_obj_set_pos(off, x - SHEET_BUTTON_PX - SHEET_INSET_PX - 2, SHEET_LIGHTS_Y);
    lv_obj_add_state(off, LV_STATE_DISABLED);

    const controls::Light lights[] = {controls::Light::LIT, controls::Light::UNLIT,
                                      controls::Light::WORKS, controls::Light::WARNING,
                                      controls::Light::FAILED};
    int32_t bx = SHEET_BULB_X;
    for (controls::Light l : lights) {
        lv_obj_t* b = controls::bulb(controlsPage, l);
        lv_obj_set_pos(b, bx,
                       SHEET_LIGHTS_Y +
                           (controls::TARGET_PX - lv_obj_get_style_height(b, LV_PART_MAIN)) / 2);
        bx += SHEET_BULB_STEP_PX;
    }

    lv_obj_t* slider =
        controls::slider(controlsPage, controls::Fill::SOUND, Display::WIDTH - SHEET_INSET_PX * 2);
    lv_obj_set_pos(slider, SHEET_INSET_PX, SHEET_SLIDER_Y);
    lv_obj_t* track = controls::sliderTrack(slider);
    lv_slider_set_value(track, SHEET_SLIDER_START, LV_ANIM_OFF);
    lv_obj_add_event_cb(track, sliderChanged, LV_EVENT_VALUE_CHANGED, nullptr);

    lv_obj_t* row = pressable(controls::row(controlsPage, "Record ball sensors",
                                            "After a change to the playfield",
                                            Display::WIDTH - SHEET_INSET_PX * 2),
                              "row");
    lv_obj_set_pos(row, SHEET_INSET_PX, SHEET_LIST_Y);
}

/// Places the stand-in game on the game's layers: a sunburst, the gold lettering of a mode and a
/// score, as a game's slide would show them.
void buildGame() {
    lv_obj_t* back = screen.background();
    lv_obj_set_style_bg_color(back, lv_color_hex(NIGHT), 0);
    lv_obj_set_style_bg_opa(back, LV_OPA_COVER, 0);
    lv_obj_t* slide = screen.slide(Layer{GAME_LAYER_KEY, GAME_LAYER_PRIORITY});
    controls::rays(slide, false);
    lv_obj_align(controls::lettering(slide, "MULTIBALL", &archivo_black_40, GAME_OUTLINE_PX),
                 LV_ALIGN_TOP_MID, 0, GAME_TITLE_Y);
    lv_obj_t* score =
        controls::label(slide, "1,352,330", &jetbrains_mono_bold_20, controls::color::CYAN);
    lv_obj_align(score, LV_ALIGN_TOP_MID, 0, GAME_SCORE_Y);
}

// Starts the display, the touch driver and the screen as the main task does, and places the
// stand-in game. The touch driver waits for the controller's first answer after power-up, so a
// clock before it moves on to that time. Returns false when the touch driver does not begin, and on
// a second call what the first returned.
bool screenBegin() {
    static bool result = false;
    if (begun) {
        return result;
    }
    begun = true;
    if (fakeMillis < TOUCH_READY_MS) {
        GPT2_CNT = TOUCH_READY_MS * US_PER_MS;
        fakeMillis = TOUCH_READY_MS;
    }
    display.begin();
    if (!touch.begin()) {
        DEBUG_LOG("simulator: the touch driver does not begin\n");
        return false;
    }
    tickTimer = fakeTimers.running;
    lastTickUs = nowUs();
    screen.begin();
    videoBegin(screen, driverEvents);
    buildGame();
    MenuStandIn::build(screen);
    standInObjects = lv_obj_get_child_count(ScreenAccess::hostLayer(screen));
    galleryBegin(
        screen, [](const char* name, int32_t value) { noteControl(name, uint16_t(value)); },
        [](const char* key) { pendingScene = key; }, MenuStandIn::playPreview, MenuStandIn::open);
    result = true;
    return true;
}

/// Notes the scene that shows, so the Arcade's picker follows a press that led elsewhere.
///
/// @param picked  True for a scene the Arcade picked, which is noted only where it differs from the
///                scene noted last, since the Arcade draws a scene again after each change it
///                makes.
void noteScene(const char* key, bool picked) {
    if (picked && notedScene == key) {
        return;
    }
    notedScene = key;
    if (noted.size() < EVENTS_KEPT) {
        noted.push_back({"scene", 0, 0, nowUs() / US_PER_MS, key});
    }
}

/// Takes the controls page or a view away, with what the view runs.
void leaveScene() {
    galleryLeave();
    MenuStandIn::stopBootFilm(screen);
    if (scene != nullptr) {
        lv_obj_delete(scene);
        scene = nullptr;
        controlsPage = nullptr;
        openDialog = nullptr;
    }
}

/// Shows a scene on the host's layer, as the host shows its pages.
///
/// @param picked  True for a scene picked in the Arcade, false for one a press led to.
bool showScene(const std::string& name, bool picked) {
    if (name == HOST_SCENE) {
        // The host that leads the screen keeps it, so a second call leaves its boot film playing.
        if (hostShown) {
            noteScene(HOST_SCENE, picked);
            return true;
        }
        leaveScene();
        MenuStandIn::leave();
        // The stand-in's menu stays closed while the host runs, which has its own. The stand-in
        // game's slide would cover the slide of the host's game.
        screen.remove(Layer{GAME_LAYER_KEY, GAME_LAYER_PRIORITY});
        inGame = false;
        gameRunning = false;
        hostShown = true;
        hideHost(false);
        hostBegin(screen, touch, driverEvents);
        noteScene(HOST_SCENE, picked);
        return true;
    }
    if (name != "controls" && name != BOOT_FILM_SCENE && !galleryInGame(name.c_str())) {
        size_t count = 0;
        const GalleryScene* scenes = galleryScenes(count);
        bool known = false;
        for (size_t i = 0; i < count; ++i) {
            known = known || name == scenes[i].key;
        }
        if (!known) {
            DEBUG_LOG("simulator: no scene %s\n", name.c_str());
            return false;
        }
    }
    leaveScene();
    // The host stops where it stands, and its screens lie beneath the scene until it shows again.
    if (hostShown) {
        hostShown = false;
        hideHost(true);
        buildGame();
    }
    // A scene picked while the menu stands open takes its place, so the menu goes at once.
    MenuStandIn::leave();
    scene = lv_obj_create(MenuStandIn::layer(screen));
    lv_obj_remove_style_all(scene);
    lv_obj_set_size(scene, lv_pct(SCENE_PERCENT), lv_pct(SCENE_PERCENT));
    lv_obj_set_clickable(scene, false);
    if (name == "controls") {
        inGame = false;
        gameRunning = false;
        controls::holdTurning(false);
        buildControlsPage();
        noteScene("controls", picked);
        return true;
    }
    if (name == BOOT_FILM_SCENE) {
        inGame = false;
        gameRunning = false;
        controls::holdTurning(false);
        MenuStandIn::playBootFilm(screen);
        noteScene(BOOT_FILM_SCENE, picked);
        return true;
    }
    inGame = galleryInGame(name.c_str());
    // A game runs from its screens on, and beneath the pages its menu opens, until another scene
    // leaves it. The host holds every sunburst still meanwhile.
    gameRunning = inGame || (fromMenu && gameRunning);
    fromMenu = false;
    controls::holdTurning(gameRunning);
    noteScene(galleryBuild(name.c_str(), scene, picked), picked);
    MenuStandIn::raise();
    return true;
}

// Shows a scene the Arcade picks: "controls" for the page of every control, or a view of the
// gallery. Returns false for another name, and leaves the scene shown as it is.
bool screenScene(std::string name) {
    return showScene(name, true);
}

// Gets the scenes, each {key, label, inGame}: the controls page and the gallery's views.
val screenScenes() {
    val out = val::array();
    const auto add = [&](const char* key, const char* label, const char* group, bool inGame) {
        val s = val::object();
        s.set("key", key);
        s.set("label", label);
        s.set("group", group);
        s.set("inGame", inGame);
        out.call<void>("push", s);
    };
    add("controls", "Controls", "start", false);
    add(BOOT_FILM_SCENE, "Boot film", "start", false);
    size_t count = 0;
    const GalleryScene* scenes = galleryScenes(count);
    for (size_t i = 0; i < count; ++i) {
        add(scenes[i].key, scenes[i].label, scenes[i].group, galleryInGame(scenes[i].key));
    }
    return out;
}

// Runs the firmware's host and starts a game, such as "free-play" or a game in /games on the card,
// once the game choice shows. Returns false for an id neither holds a game of.
bool screenPlay(std::string id) {
    showScene(HOST_SCENE, true);
    return hostPlay(id.c_str());
}

// Sets the finger the simulated touch controller reports from its next read on, held inside the
// screen. down false lifts it.
void touchAt(bool down, int32_t x, int32_t y) {
    const int32_t maxX = Display::WIDTH - 1;
    const int32_t maxY = Display::HEIGHT - 1;
    finger.down = down;
    finger.x = uint16_t(x < 0 ? 0 : x > maxX ? maxX : x);
    finger.y = uint16_t(y < 0 ? 0 : y > maxY ? maxY : y);
}

// Hands over a press or a release of a flipper button, 0 for the left one, as the flipper button
// driver publishes it. The host takes it while it runs, and the screen of a gallery's scene
// otherwise, so the browser's keys work every scene. Returns false before screenBegin().
bool flipperAt(uint8_t button, bool down) {
    if (!begun) {
        return false;
    }
    const DriverEvent e = {nowUs(), DriverEventType::FLIPPER_BUTTON, button, down ? 1U : 0U};
    if (hostShown) {
        hostDispatch(e);
        return true;
    }
    PinballEvents made;
    return screen.translate(e, made);
}

// Gets the display's pixels: 320 × 240, row by row from the top left, two bytes each in RGB565,
// high byte first. The view lies in the module's memory, so the browser copies it at once.
val screenPixels() {
    return val(emscripten::typed_memory_view(
        size_t(Display::WIDTH) * Display::HEIGHT * Display::PIXEL_BYTES, display.pixels()));
}

// Gets how many rectangles the display has taken, which rises with every change on the screen.
uint32_t screenRectangles() {
    return display.rectangles();
}

// Gets the events since the last call, oldest first, each {type, x, y, ms}: the touch driver's
// touchDown, touchMoved, touchHeld and touchUp, the screen's screenTapped and screenHeld, the
// host stand-in's edgeTouched, swipeStarted and swipeLetGo with the finger's x, menuOpened and
// menuClosed, the menu's items sound, lights, machine, endGame and close, control with the name of
// a control on the controls page or of a view's action, with a slider's value or a key's letter in
// x, and scene with the scene that shows.
val screenEvents() {
    val out = val::array();
    for (const Noted& n : noted) {
        val e = val::object();
        e.set("type", n.type);
        e.set("x", n.x);
        e.set("y", n.y);
        e.set("ms", n.ms);
        if (n.name != nullptr) {
            e.set("name", n.name);
        }
        out.call<void>("push", e);
    }
    noted.clear();
    return out;
}

// Gets the passes that sent pixels to the display since the last call, oldest first, each {ms,
// pixels}, which the Arcade weighs against what drawing and sending them takes on the Teensy.
val screenFrames() {
    val out = val::array();
    for (const Frame& f : frames) {
        val e = val::object();
        e.set("ms", f.ms);
        e.set("pixels", f.pixels);
        out.call<void>("push", e);
    }
    frames.clear();
    return out;
}

}   // namespace

void screenPass() {
    if (!begun || tickTimer == nullptr) {
        return;
    }
    if (elapsedUs(lastTickUs, DriverTick::PERIOD_US)) {
        lastTickUs += DriverTick::PERIOD_US;
        tickTimer->fire();
    }
    answerRead();
    if (hostShown) {
        hostFeed();
    }
    DriverEvent pending[EVENTS_PER_PASS];
    const uint32_t n = driverEvents.read(pending, EVENTS_PER_PASS);
    for (uint32_t i = 0; i < n; ++i) {
        const DriverEvent& e = pending[i];
        if (const char* name = touchName(e.type)) {
            const TouchPoint at = payload<DriverEventType::TOUCH_DOWN>(e);
            note(name, at.x, at.y);
        }
        if (hostShown) {
            hostDispatch(e);
            continue;
        }
        PinballEvents made;
        if (!screen.translate(e, made)) {
            continue;
        }
        for (uint8_t k = 0; k < made.count; ++k) {
            showGesture(made.events[k]);
        }
    }
    if (hostShown) {
        hostPass();
    } else {
        MenuStandIn::follow(screen, inGame);
        // A flipper button held over a gallery's scene moves the focus on, as the host lets it.
        PinballEvents none;
        screen.update(nowUs(), none);
    }
    if (!pendingScene.empty()) {
        const std::string to = pendingScene;
        pendingScene.clear();
        showScene(to, false);
    }
    videoPass(!hostShown);
    screen.render();
    const uint32_t sent = display.sentPixels() - pixelsBefore;
    pixelsBefore = display.sentPixels();
    if (sent != 0 && frames.size() < EVENTS_KEPT) {
        frames.push_back({nowUs() / US_PER_MS, sent});
    }
}

void MenuStandIn::build(Screen& s) {
    hostScreen = &s;
    rebuild();
}

void MenuStandIn::rebuild() {
    lv_obj_t* layer = ScreenAccess::hostLayer(*hostScreen);
    if (menu != nullptr) {
        for (const char* name : {"drawer", "tab"}) {
            lv_obj_t* o = menu->built().object(name);
            if (o != nullptr) {
                lv_obj_delete(o);
            }
        }
    }
    const uint32_t first = lv_obj_get_child_count(layer);
    menu = std::make_unique<EdgeMenuView>();
    menu->build(layer, chosen, nullptr);
    // The menu's objects come first on the host's layer, ahead of what the host places there.
    for (uint32_t i = first; i < lv_obj_get_child_count(layer); ++i) {
        lv_obj_move_to_index(lv_obj_get_child(layer, int32_t(i)), int32_t(i - first));
    }
    showStatus();
}

void MenuStandIn::raise() {
    menu->raise();
}

const Slide* MenuStandIn::open() {
    rebuild();
    menu->letGo(0);
    return &menu->built();
}

void MenuStandIn::showStatus() {
    // Made-up figures stand in for the machine's, as the menu's storyboard shows them.
    EdgeMenuView::Status status;
    status.sound = muted ? "Muted" : LV_SYMBOL_AUDIO " 50 %   " LV_SYMBOL_BELL " 70 %";
    static char lights[32];
    snprintf(lights, sizeof lights, "%s 80 %%   %s 60 %%", controls::ICON_BULB, controls::ICON_SUN);
    status.lights = lights;
    status.devices = "1 fault";
    status.fault = true;
    status.muted = muted;
    menu->show(status);
}

void MenuStandIn::follow(Screen& screen, bool inGame) {
    uint16_t x = 0;
    // The host's menu belongs to a running game. On a page the edge is a part of the page.
    const ScreenAccess::Edge e = inGame ? ScreenAccess::edge(screen, x) : ScreenAccess::Edge::NONE;
    if (e == ScreenAccess::Edge::TOUCHED && last != ScreenAccess::Edge::TOUCHED) {
        note("edgeTouched", x, 0);
        menu->hint();
    } else if (e == ScreenAccess::Edge::SWIPING) {
        if (last != ScreenAccess::Edge::SWIPING) {
            note("swipeStarted", x, 0);
        }
        menu->follow(x);
    } else if (e == ScreenAccess::Edge::LET_GO) {
        note("swipeLetGo", x, 0);
        const bool was = menu->isOpen();
        const bool opens = menu->letGo(x);
        if (opens != was) {
            note(opens ? "menuOpened" : "menuClosed", 0, 0);
        }
    } else if (e == ScreenAccess::Edge::NONE && last == ScreenAccess::Edge::TOUCHED) {
        // A tap or a rest at the edge lets the hint stand and fade, and the game gets its touch.
        menu->releaseHint();
    }
    last = e == ScreenAccess::Edge::LET_GO ? ScreenAccess::Edge::NONE : e;
}

bool MenuStandIn::playBootFilm(Screen& screen) {
    VideoPlayer* player = videoPlayer();
    lv_obj_t* slide = screen.slide(BOOT_LAYER);
    if (player == nullptr || slide == nullptr) {
        DEBUG_LOG("simulator: no slide or no video player for the boot film\n");
        return false;
    }
    FileSystemAccess::useRoot(videoFiles());
    lv_obj_t* viewport = lv_obj_create(slide);
    lv_obj_remove_style_all(viewport);
    lv_obj_set_size(viewport, Display::WIDTH, Display::HEIGHT);
    if (!player->play(viewport, BOOT_FILM, true, false)) {
        DEBUG_LOG("simulator: the video player refuses the boot film\n");
        screen.remove(BOOT_LAYER);
        return false;
    }
    return true;
}

void MenuStandIn::stopBootFilm(Screen& screen) {
    screen.remove(BOOT_LAYER);
}

void MenuStandIn::playPreview(lv_obj_t* viewport, const char* game) {
    VideoPlayer* player = videoPlayer();
    if (player == nullptr) {
        return;
    }
    FileSystemAccess::use(videoFiles(), game);
    if (!player->play(viewport, PREVIEW, true, false)) {
        DEBUG_LOG("simulator: the video player refuses the preview of %s\n", game);
    }
}

void MenuStandIn::leave() {
    if (!menu->isOpen()) {
        return;
    }
    rebuild();
    note("menuClosed", 0, 0);
}

void MenuStandIn::tapped() {
    if (!menu->isOpen()) {
        return;
    }
    menu->close();
    note("menuClosed", 0, 0);
}

void MenuStandIn::chosen(EdgeMenuView::Item item, void*) {
    static const char* const NAMES[] = {"sound", "lights", "status", "endGame",
                                        "close", "mute",   "rules"};
    // The items lead to the gallery's pages, as the host's menu opens them. Mute leaves the menu
    // open on the muted or unmuted sound.
    static const char* const PAGES[] = {"sound", "lights", "warning-lights", "end-game",
                                        nullptr, nullptr,  "rules-in-game"};
    static_assert(sizeof PAGES / sizeof PAGES[0] ==
                      sizeof EdgeMenuView::ACTIONS / sizeof EdgeMenuView::ACTIONS[0],
                  "a page for every item");
    note(NAMES[uint8_t(item)], 0, 0);
    if (item == EdgeMenuView::Item::MUTE) {
        muted = !muted;
        showStatus();
        return;
    }
    tapped();
    if (PAGES[uint8_t(item)] != nullptr) {
        fromMenu = true;
        galleryOpen(PAGES[uint8_t(item)]);
    }
}

EMSCRIPTEN_BINDINGS(screen) {
    emscripten::function("screenBegin", &screenBegin);
    emscripten::function("touch", &touchAt);
    emscripten::function("flipper", &flipperAt);
    emscripten::function("screenPixels", &screenPixels);
    emscripten::function("screenRectangles", &screenRectangles);
    emscripten::function("screenEvents", &screenEvents);
    emscripten::function("screenFrames", &screenFrames);
    emscripten::function("screenScene", &screenScene);
    emscripten::function("screenScenes", &screenScenes);
    emscripten::function("screenPlay", &screenPlay);
    emscripten::function("screenAnimate", &controls::setAnimated);
}
