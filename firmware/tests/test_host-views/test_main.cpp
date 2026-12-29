// Tests on the computer the host's views: LVGL on a display that draws nowhere, with a pointer the
// test presses, and each view filled with data as the storyboard shows it.
//
//   score            a score groups its digits in threes
//   notice           a card shows its lines and reports its buttons, and a modal one dims the page
//   notice objects   the objects of a notice's last build are found by their widgets' names
//   starved          a build without room in LVGL's heap counts as starved, a control without
//                    room stays unbound, and a closed view forgets its objects
//   gone             a view that goes before its parent closes and frees its bindings
//   layouts          every layout the firmware carries reads without a mistake
//   contracts        every view's layout has a contract, and every contract has a layout
//   shared room      the layouts read over and over, more widgets in all than their shared room
//                    holds, each find room and keep the widgets of their files
//   replace          a layout read from a text takes the place of the one the firmware carries, a
//                    mistake in the text is reported with its line, and a text that lacks a widget
//                    the view needs leaves the carried layout
//   templates        a game's slide takes its template's widgets, and a template read anew
//                    reads the slides anew
//   card wait        a caller's wait runs while each request of the layouts waits for the card
//   card directories the card is asked once for each directory above the layouts, and for no file
//                    below a directory it lacks
//   card layouts     a layout file on the card takes the place of the one the firmware carries,
//                    and one with a mistake, a missing widget or past the size limit leaves the
//                    firmware's layout
//   presses          a widget that names an action with on_press reports it, a widget in a list
//                    with its item, a switch with its state and a level with its value, and the
//                    binding goes with the widget
//   launch card      the launch card names the game and its high score
//   launch card setup  the launch card names the picked modes above the best, and shows no box
//                    for a setup without a list
//   curtain          the curtain closes on its plaque and opens again, then hides
//   game over        Game over lists the players by score with the winner first, shows a new high
//                    score, gives a single player the score large, and goes on at a tap
//   game over times  a list of times ranks and shows the times and NO TIME, and a setup without a
//                    list offers Games and Play again with the countdown
//   games            the game choice reports Play, the gear and the status bulb, turns its ring of
//                    cards from the last game to the first, and keeps Play off for a broken game
//   games setup      a card shows its best as a time, the picked modes and a changed setting, and
//                    the setup button shows for a game with options and reports it
//   setup            the setup shows the options, the picked choices and the best, its chips and
//                    buttons report, and a focused chip shows its sentence
//   score lists      the page shows a list's places as times or scores, its arrows only beside
//                    further lists, and its buttons report
//   settings         the menu's tiles and rows report their pages and Status glows red for a fault
//   game-settings    Game settings lists the games and reports one, and a game's page lists its
//                    settings with their values, reports a tap and shows a value anew
//   game-stats       STATS shows the high scores, the champions and the kept values, its tabs
//                    switch the lists, and a game without settings shows STATS alone
//   game settings defaults  a changed setting lights its bulb and shows the button of the
//                    defaults, which reports
//   rule-card        the rule card shows its heading and its lines without numbers, reports back
//                    from the left edge, over a game from the right edge, and a game without a
//                    card shows the empty line
//   rule card lists  the trophy shows outside a game where the lists are offered, and reports
//   extras           the switches of Settings report and show their state
//   levels           the levels show and report their values, each from 0 to 100 %
//   three-levels     a page of three levels keeps each on the screen apart from the header and
//                    the others, and each reports its value
//   service          the steps report their pages, the firmware and the config show, and a change
//                    of the lights' adapter asks first and warns before the larger one
//   sensors          the ball sensors stand in a list that scrolls, each with its recording
//   record sensor    the recording asks for every sensor clear and then for the ball, and ends
//                    with Done and a note
//   calibrate touch  the mark moves from corner to corner and Cancel reports
//   warning lights   a tile per device reports its index
//   warnings         the warnings show with their counts in a list that scrolls, with fades at
//                    the edges more lies beyond
//   status           the status bulb shows for a fault and reports a tap, and the card indicator
//                    shows while the card is written
//   balls            the page that asks for balls shows a place for each and a ball in every one
//                    taken
//   balls confirm    a double tap on that page and two presses of both flipper buttons confirm the
//                    balls, a single one does not
//   shake            the page that asks for a shake trembles, rolls its ball and takes the touch
//   toast            a toast drops in, reports a tap, and shrinks away after its time
//   choose name      the names report their index, Other name and Skip report
//   name             the keys type a name of up to ten letters, delete takes one off, OK reports
//                    the length
//   high scores      the list lights its new entries, the countdown shows on Play again, the
//                    tabs switch to the champions and back, and the buttons report
//   test view        a test page shows its values in labels, bulbs and widgets, an item's label its
//                    item's value, reports its presses with the item, writes its values as a line
//                    that another build takes back, and gives up its values to the next page
//   test items       a label of a test page's list shows several of its item's values in one text
//   test menu        the test's menu names a tile for each device, lights its bulbs, and only a
//                    tile with a station reports
//   flipper games    the flipper buttons turn the game choice's ring while the focus stays on
//                    Play, and start the game in the middle
//   flipper hold     a hold of both flipper buttons moves the game choice's focus between the
//                    ring and the buttons below it and presses nothing
//   flipper hold untaken  a hold on a control that takes none presses it at the release
//   flipper keys     the flipper buttons reach a key of the keyboard and type its letter
//   flipper levels   the flipper buttons reach a slider's plus and raise its level
//
// Run: pio test -e computer, which runs in CI as well.

#include <Arduino.h>
#include <algorithm>
#include <map>
#include <stdio.h>
#include <string.h>
#include <string>
#include <unity.h>
#include <memory>
#include <vector>
#include "components/file-system.h"
#include "components/flipper-focus.h"
#include "components/slide-reader.h"
#include "components/yaml-tree.h"
#include "drivers/storage-service.h"
#include "host/views/in-game/balls-view.h"
#include "host/views/in-game/shake-view.h"
#include "host/views/in-game/status-view.h"
#include "host/views/in-game/toast-view.h"
#include "host/views/games-view.h"
#include "host/views/view-files.h"
#include "host/views/view-layouts.h"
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
#include "host/views/settings/settings-view.h"
#include "host/views/stage/curtain-view.h"
#include "host/views/post-game/game-over-view.h"
#include "host/views/stage/launch-card-view.h"
#include "host/views/view-contracts.h"
#include "host/views/test/solenoids-test-view.h"
#include "host/views/test/card-test-view.h"
#include "host/views/test/test-menu-view.h"

constexpr int32_t W = 320;
constexpr int32_t H = 240;
constexpr uint32_t STEP_MS = 5;            // one pass of LVGL's timers
constexpr uint32_t SHAKE_WATCH_MS = 600;   // longer than the shake page's ball rolls once
constexpr uint32_t BUFFER_ROWS = 10;
constexpr uint32_t REFRESH_MS =
    40;   // longer than LVGL's refresh period, which its animations step at

struct Pointer {
    bool down = false;
    int32_t x = 0;
    int32_t y = 0;
};
static Pointer pointer;
static lv_indev_t* indev = nullptr;
static uint8_t buffer[W * BUFFER_ROWS * 2];

// the presses a view reported, the last one first
struct Press {
    int32_t action = -1;
    int32_t value = 0;
};
static Press last;
static uint32_t presses = 0;

static void pressed(uint8_t action, int32_t value, void*) {
    last = {action, value};
    ++presses;
}

static uint32_t tick() {
    return fakeMillis;
}

static void flush(lv_display_t* d, const lv_area_t*, uint8_t*) {
    lv_display_flush_ready(d);
}

static void read(lv_indev_t*, lv_indev_data_t* data) {
    data->point.x = pointer.x;
    data->point.y = pointer.y;
    data->state = pointer.down ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
}

// Runs LVGL's timers for ms and lays the objects out, so their coordinates hold.
static void run(uint32_t ms = STEP_MS) {
    for (uint32_t t = 0; t < ms; t += STEP_MS) {
        fakeMillis += STEP_MS;
        lv_timer_handler();
    }
    lv_obj_update_layout(lv_screen_active());
}

// Presses the pointer at a point and lets it go.
static void tapAt(int32_t x, int32_t y) {
    run();
    pointer = {true, x, y};
    lv_indev_read(indev);
    pointer.down = false;
    lv_indev_read(indev);
    run();
}

// Presses the pointer at the middle of an object and lets it go.
static void tap(lv_obj_t* o) {
    run();
    lv_area_t a;
    lv_obj_get_coords(o, &a);
    tapAt((a.x1 + a.x2) / 2, (a.y1 + a.y2) / 2);
}

// Finds the first label under o whose text holds text, nullptr for none.
static lv_obj_t* find(lv_obj_t* o, const char* text) {
    if (lv_obj_check_type(o, &lv_label_class) && strstr(lv_label_get_text(o), text) != nullptr) {
        return o;
    }
    const uint32_t n = lv_obj_get_child_count(o);
    for (uint32_t i = 0; i < n; ++i) {
        if (lv_obj_t* f = find(lv_obj_get_child(o, int32_t(i)), text)) {
            return f;
        }
    }
    return nullptr;
}

// Taps the label that holds text, which hands the touch to the control it stands on.
static void tapText(lv_obj_t* root, const char* text) {
    lv_obj_t* l = find(root, text);
    TEST_ASSERT_NOT_NULL_MESSAGE(l, text);
    tap(l);
}

static uint32_t hex(lv_color_t c) {
    return lv_color_to_u32(c) & 0xFFFFFF;
}

// A clean full-screen parent.
struct Rig {
    lv_obj_t* parent = nullptr;
    Rig() {
        parent = lv_obj_create(lv_screen_active());
        lv_obj_remove_style_all(parent);
        lv_obj_set_size(parent, W, H);
        lv_obj_set_clickable(parent, false);
        last = {};
        presses = 0;
    }
    ~Rig() { lv_obj_delete(parent); }
};

void setUp() {
    if (indev == nullptr) {
        lv_init();
        lv_tick_set_cb(tick);
        lv_display_t* d = lv_display_create(W, H);
        lv_display_set_buffers(d, buffer, nullptr, sizeof buffer, LV_DISPLAY_RENDER_MODE_PARTIAL);
        lv_display_set_flush_cb(d, flush);
        indev = lv_indev_create();
        lv_indev_set_type(indev, LV_INDEV_TYPE_POINTER);
        lv_indev_set_read_cb(indev, read);
        lv_timer_set_period(lv_indev_get_read_timer(indev), UINT32_MAX);
    }
    pointer = {};
}

void tearDown() {}

// score: a score groups its digits in threes.
void testScore() {
    char out[View::SCORE_CHARS];
    const struct {
        int64_t value;
        const char* text;
    } cases[] = {{-5, "0"},
                 {0, "0"},
                 {999, "999"},
                 {1000, "1,000"},
                 {1352330, "1,352,330"},
                 {4294967296, "4,294,967,296"},
                 {INT64_MAX, "9,223,372,036,854,775,807"}};
    for (const auto& c : cases) {
        View::score(c.value, out);
        TEST_ASSERT_EQUAL_STRING(c.text, out);
    }
}

// place: a place in the list gets its short name, and a place outside it none.
void testPlace() {
    TEST_ASSERT_EQUAL_STRING("", View::placeName(0));
    TEST_ASSERT_EQUAL_STRING("1ST", View::placeName(1));
    TEST_ASSERT_EQUAL_STRING("2ND", View::placeName(2));
    TEST_ASSERT_EQUAL_STRING("3RD", View::placeName(3));
    TEST_ASSERT_EQUAL_STRING("5TH", View::placeName(5));
    TEST_ASSERT_EQUAL_STRING("", View::placeName(6));
}

// caption: the box that names a player shows the place only where the score made the list, and
// the score in cyan.
void testCaption() {
    char out[NameFor::CAPTION_CHARS];
    NameFor{2, 3, 1352330, 3}.caption(out);
    TEST_ASSERT_EQUAL_STRING("PLAYER 2 \xC2\xB7 3RD \xC2\xB7 #78ffe6 1,352,330#", out);
    NameFor{1, 0, 999, 2}.caption(out);
    TEST_ASSERT_EQUAL_STRING("PLAYER 1 \xC2\xB7 #78ffe6 999#", out);
    // A single player's caption names no player.
    NameFor{1, 4, 744600, 1}.caption(out);
    TEST_ASSERT_EQUAL_STRING("4TH \xC2\xB7 #78ffe6 744,600#", out);
}

// notice: a card shows its lines and reports its buttons, and a modal one dims the page.
void testNotice() {
    Rig rig;
    NoticeView v;
    NoticeView::Notice n;
    n.tone = controls::Tone::FAULT;
    n.title = "2 FAULTS AT START";
    n.lines[0] = {controls::Light::FAILED, true, "Drain beam", "Beam blocked"};
    n.lines[1] = {controls::Light::WARNING, true, "3 warnings", ""};
    n.count = 2;
    n.secondary = "DETAILS";
    v.build(rig.parent, n, pressed, nullptr);
    run();
    TEST_ASSERT_TRUE(v.isOpen());
    TEST_ASSERT_NOT_NULL(find(v.root(), "2 FAULTS AT START"));
    TEST_ASSERT_NOT_NULL(find(v.root(), "Beam blocked"));
    tapText(v.root(), "OK");
    TEST_ASSERT_EQUAL_INT32(NoticeView::PRIMARY, last.action);
    tapText(v.root(), "DETAILS");
    TEST_ASSERT_EQUAL_INT32(NoticeView::SECONDARY, last.action);

    // A modal card stands on a backdrop over the page, which takes the touch beside the card.
    n.lines[0] = {controls::Light::FAILED, true, "Top lane 2 failed",
                  "Its sensor reads as covered. The game goes on without this lane."};
    n.lines[1] = {controls::Light::WORKS, true, "15 sensors work", ""};
    n.modal = true;
    n.width = NoticeView::DIALOG_PX;
    n.secondary = nullptr;
    v.build(rig.parent, n, pressed, nullptr);
    run();
    lv_obj_t* backdrop = lv_obj_get_child(v.root(), 0);
    TEST_ASSERT_EQUAL_HEX32(controls::color::NIGHT,
                            hex(lv_obj_get_style_bg_color(backdrop, LV_PART_MAIN)));
    presses = 0;
    tapAt(4, 4);
    TEST_ASSERT_EQUAL_UINT32(0, presses);
    TEST_ASSERT_NULL(find(v.root(), "DETAILS"));
    // the strip sits right under the card's rim, a fault's card as much as a note's
    lv_obj_t* card = lv_obj_get_child(backdrop, 0);
    lv_area_t c;
    lv_area_t s;
    lv_obj_get_coords(card, &c);
    lv_obj_get_coords(lv_obj_get_child(card, 0), &s);
    TEST_ASSERT_EQUAL_INT32(c.y1 + 2, s.y1);
    TEST_ASSERT_EQUAL_INT32(c.x1 + 2, s.x1);
    v.close();
    TEST_ASSERT_FALSE(v.isOpen());
}

// notice objects: the objects of a notice's last build are found by their widgets' names, and a
// widget the notice leaves out has none.
void testNoticeObjects() {
    Rig rig;
    NoticeView v;
    NoticeView::Notice n;
    n.title = "NO CARD";
    n.lines[0] = {controls::Light::FAILED, true, "No memory card", ""};
    n.count = 1;
    n.width = NoticeView::DIALOG_PX;
    v.build(rig.parent, n, pressed, nullptr);
    run();
    lv_obj_t* card = v.built().object("card");
    TEST_ASSERT_NOT_NULL(card);
    TEST_ASSERT_EQUAL_INT32(NoticeView::DIALOG_PX, lv_obj_get_width(card));
    TEST_ASSERT_NOT_NULL(v.built().object("primary"));
    TEST_ASSERT_NULL(v.built().object("secondary"));
    // the body holds the list of the one line and the buttons
    TEST_ASSERT_EQUAL_UINT32(2, lv_obj_get_child_count(v.built().object("body")));
    TEST_ASSERT_EQUAL_UINT32(1, lv_obj_get_child_count(v.built().object("list")));
    // a card that fits the screen keeps its lines still
    TEST_ASSERT_FALSE(lv_obj_is_scrollable(v.built().object("list")));
    TEST_ASSERT_NOT_NULL(v.built().object("title"));
    TEST_ASSERT_NULL(v.built().object("detail"));
}

void testNoticeScrolls() {
    Rig rig;
    NoticeView v;
    NoticeView::Notice n;
    n.title = "START REPORT";
    const char* detail = "A detail long enough to wrap over several lines of the card, so three "
                         "of them make the card taller than the screen";
    for (uint8_t i = 0; i < NoticeView::LINES_MAX; ++i) {
        n.lines[i] = {controls::Light::FAILED, true, "A device failed at the start", detail};
    }
    n.count = NoticeView::LINES_MAX;
    n.secondary = "DETAILS";
    v.build(rig.parent, n, pressed, nullptr);
    run();
    lv_obj_t* list = v.built().object("list");
    TEST_ASSERT_TRUE(lv_obj_is_scrollable(list));
    TEST_ASSERT_GREATER_THAN_INT32(0, lv_obj_get_scroll_bottom(list));
    // the card and both buttons stay on the screen
    lv_area_t card;
    lv_area_t screen;
    lv_obj_get_coords(v.built().object("card"), &card);
    lv_obj_get_coords(rig.parent, &screen);
    TEST_ASSERT_GREATER_OR_EQUAL_INT32(screen.y1, card.y1);
    TEST_ASSERT_LESS_OR_EQUAL_INT32(screen.y2, card.y2);
    for (const char* name : {"primary", "secondary"}) {
        lv_area_t button;
        lv_obj_get_coords(v.built().object(name), &button);
        TEST_ASSERT_LESS_OR_EQUAL_INT32(screen.y2, button.y2);
    }
}

// Takes LVGL's heap whole, so the next object finds no room, and gives it back when it goes.
struct FullHeap {
    static constexpr size_t BLOCKS = 4096;
    void* blocks[BLOCKS] = {};
    size_t count = 0;
    FullHeap() {
        for (size_t size = 4096; size >= 8; size /= 2) {
            void* p = nullptr;
            while (count < BLOCKS && (p = lv_malloc(size)) != nullptr) {
                blocks[count++] = p;
            }
        }
    }
    ~FullHeap() {
        for (size_t i = 0; i < count; ++i) {
            lv_free(blocks[i]);
        }
    }
};

// starved: a build without room in LVGL's heap counts as starved and a whole one does not, a
// control without room for its callbacks stays unbound and takes no binding, and a closed view
// forgets its objects.
void testStarved() {
    Rig rig;
    NoticeView v;
    NoticeView::Notice n;
    n.title = "FULL";
    n.lines[0] = {controls::Light::FAILED, true, "No room", ""};
    n.count = 1;
    const uint16_t before = Presses::starved();
    {
        FullHeap full;
        v.build(rig.parent, n, pressed, nullptr);
    }
    TEST_ASSERT_EQUAL_UINT16(before + 1, Presses::starved());
    v.build(rig.parent, n, pressed, nullptr);
    run();
    TEST_ASSERT_EQUAL_UINT16(before + 1, Presses::starved());
    TEST_ASSERT_NOT_NULL(v.built().object("card"));
    // a control that finds no room for its callbacks stays unbound
    lv_obj_t* control = lv_obj_create(rig.parent);
    const uint8_t used = Presses::used();
    {
        FullHeap full;
        TEST_ASSERT_FALSE(Presses::bind(control, v, NoticeView::PRIMARY));
    }
    TEST_ASSERT_EQUAL_UINT8(used, Presses::used());
    lv_obj_delete(control);
    TEST_ASSERT_EQUAL_UINT8(used, Presses::used());
    v.close();
    TEST_ASSERT_NULL(v.built().object("card"));
}

// gone: a view that goes before its parent closes, which frees its bindings, and the parent's
// deletion afterwards reaches nothing of it.
void testGone() {
    Rig rig;
    const uint8_t used = Presses::used();
    {
        NoticeView v;
        NoticeView::Notice n;
        n.title = "GONE";
        n.count = 0;
        v.build(rig.parent, n, pressed, nullptr);
        TEST_ASSERT_TRUE(Presses::used() > used);
    }
    TEST_ASSERT_EQUAL_UINT8(used, Presses::used());
    TEST_ASSERT_EQUAL_UINT32(0, lv_obj_get_child_count(rig.parent));
}

// Counts the mistakes a layout reports and keeps the last.
// The problems a read reported: the line and the text of the first, and the texts of all.
struct LayoutProblems : FileReport {
    uint32_t count = 0;
    uint16_t line = 0;
    char text[128] = "";
    std::string all;
    void found(const FileProblem& p) override {
        if (++count == 1) {
            line = p.line;
            snprintf(text, sizeof text, "%s: %s", p.file, p.text);
        }
        all += p.text;
        all += "\n";
    }
};

// layouts: every layout the firmware carries reads without a mistake.
void testLayouts() {
    TEST_ASSERT_NOT_EQUAL(0, viewFiles().count());
    for (size_t i = 0; i < viewFiles().count(); ++i) {
        size_t bytes = 0;
        const char* text = viewFiles().text(i, bytes);
        LayoutProblems problems;
        TEST_ASSERT_TRUE_MESSAGE(viewFiles().replace(viewFiles().name(i), text, bytes, problems),
                                 problems.text);
        TEST_ASSERT_EQUAL_UINT32_MESSAGE(0, problems.count, problems.text);
        TEST_ASSERT_NOT_NULL(viewFiles().find(viewFiles().name(i)));
    }
    TEST_ASSERT_NULL(viewFiles().name(viewFiles().count()));
    TEST_ASSERT_NULL(viewFiles().find("no-view"));
}

// contracts: every view's layout has a contract, and every contract has a layout.
void testContracts() {
    for (size_t i = 0; i < viewFiles().count(); ++i) {
        // A game's slide joins the game's id and the file's name, and no view takes it.
        const char* name = viewFiles().name(i);
        if (strchr(name, '/') == nullptr) {
            TEST_ASSERT_NOT_NULL_MESSAGE(viewContract(name), name);
        }
    }
    TEST_ASSERT_NOT_EQUAL(0, viewContractCount());
    for (size_t i = 0; i < viewContractCount(); ++i) {
        TEST_ASSERT_NOT_NULL_MESSAGE(viewFiles().find(viewContractLayout(i)),
                                     viewContractLayout(i));
    }
    TEST_ASSERT_NULL(viewContractLayout(viewContractCount()));
    TEST_ASSERT_NULL(viewContract("no-view"));
}

// A notice with every widget its view needs and nothing else. Its primary button stands on line 15.
static const std::string NOTICE = "page:\n"
                                  "  - sunburst_background: {name: background}\n"
                                  "  - backdrop:\n"
                                  "      name: backdrop\n"
                                  "      children:\n"
                                  "        - card:\n"
                                  "            name: card\n"
                                  "            children:\n"
                                  "              - stack:\n"
                                  "                  name: body\n"
                                  "                  children:\n"
                                  "                    - stack: {name: list, scroll: bar}\n"
                                  "                    - stack:\n"
                                  "                        name: buttons\n"
                                  "                        children:\n"
                                  "                          - button: {name: primary, on_press: "
                                  "primary}\n"
                                  "                          - button: {name: secondary, on_press: "
                                  "secondary}\n";
constexpr uint16_t NOTICE_WIDGETS = 8;

// Gets a text with the first appearance of what replaced by with.
static std::string changed(const std::string& text, const char* what, const char* with) {
    std::string out = text;
    const size_t at = out.find(what);
    TEST_ASSERT_NOT_EQUAL(std::string::npos, at);
    out.replace(at, strlen(what), with);
    return out;
}

/// Gets a sum over each widget's kind, place, size, name and text, which tells two reads of a
/// layout apart where a widget moved or changed.
uint32_t widgetSum(const SlideLayout& layout) {
    uint32_t sum = 2166136261U;                                             // FNV-1a's offset basis
    const auto add = [&sum](uint32_t v) { sum = (sum ^ v) * 16777619U; };   // FNV-1a's prime
    for (uint16_t w = 0; w < layout.size(); ++w) {
        add(uint32_t(layout[w].kind));
        add(uint32_t(layout[w].x));
        add(uint32_t(layout[w].y));
        add(uint32_t(layout[w].width));
        add(uint32_t(layout[w].height));
        for (const char* c = layout[w].name; *c != '\0'; ++c) {
            add(uint8_t(*c));
        }
        for (const char* c = layout[w].text; *c != '\0'; ++c) {
            add(uint8_t(*c));
        }
    }
    return sum;
}

/// Slide files over the files the firmware carries, with rooms of their own, so a test that reads
/// them leaves the firmware's slide files as they were.
struct OwnFiles {
    static constexpr size_t LAYOUTS = VIEW_LAYOUT_COUNT + SlideFiles::CARD_LAYOUTS;
    SlideWidget widgets[SlideFiles::ALL_WIDGETS];
    char texts[LAYOUTS][SlideFiles::TEXT_BYTES];
    SlideTransition moves[LAYOUTS][SlideFiles::TRANSITIONS];
    YamlTree::Entry entries[SlideFiles::TREE_ENTRIES];
    char treeText[SlideFiles::TREE_TEXT_BYTES];
    char cardText[SlideFiles::CARD_FILE_BYTES];
    SlideLayout layouts[LAYOUTS];
    uint16_t starts[LAYOUTS] = {};
    SlideFiles files{VIEW_LAYOUT_FILES,
                     VIEW_LAYOUT_COUNT,
                     {layouts, starts, texts, moves, widgets, entries, treeText, cardText},
                     viewContract};
};

// shared-room: the layouts read over and over, more widgets in all than their shared room holds,
// each find room and keep the widgets of their files.
void testSharedRoom() {
    const auto own = std::make_unique<OwnFiles>();
    SlideFiles& store = own->files;
    std::vector<uint16_t> sizes;
    std::vector<uint32_t> sums;
    size_t all = 0;
    for (size_t i = 0; i < store.count(); ++i) {
        const SlideLayout* layout = store.find(store.name(i));
        sizes.push_back(layout->size());
        sums.push_back(widgetSum(*layout));
        all += layout->size();
    }
    TEST_ASSERT_LESS_THAN_size_t(SlideFiles::ALL_WIDGETS, all);
    const size_t rounds = SlideFiles::ALL_WIDGETS / all + 2;
    for (size_t r = 0; r < rounds; ++r) {
        // Each round reads the layouts in another order, so a run moves between others.
        for (size_t k = 0; k < store.count(); ++k) {
            const size_t i = (k * (r + 1)) % store.count();
            size_t bytes = 0;
            const char* text = store.text(i, bytes);
            LayoutProblems problems;
            TEST_ASSERT_TRUE_MESSAGE(store.replace(store.name(i), text, bytes, problems),
                                     problems.text);
        }
    }
    for (size_t i = 0; i < store.count(); ++i) {
        const SlideLayout* layout = store.find(store.name(i));
        TEST_ASSERT_EQUAL_UINT16_MESSAGE(sizes[i], layout->size(), store.name(i));
        TEST_ASSERT_EQUAL_UINT32_MESSAGE(sums[i], widgetSum(*layout), store.name(i));
    }
}

// replace: a layout read from a text takes the place of the one the firmware carries, a mistake in
// the text is reported with its line, and a text that lacks a widget the view needs leaves the
// carried layout.
void testReplace() {
    const auto own = std::make_unique<OwnFiles>();
    SlideFiles& store = own->files;
    size_t notice = 0;
    while (notice < store.count() && strcmp(store.name(notice), "notice-view") != 0) {
        ++notice;
    }
    size_t bytes = 0;
    const char* carried = store.text(notice, bytes);
    TEST_ASSERT_EQUAL_STRING("notice-view", store.name(notice));
    LayoutProblems none;
    TEST_ASSERT_TRUE(store.replace("notice-view", carried, bytes, none));
    const uint16_t carriedWidgets = store.find("notice-view")->size();
    TEST_ASSERT_NOT_EQUAL(NOTICE_WIDGETS, carriedWidgets);
    // A notice with every widget reads in place of the carried one.
    TEST_ASSERT_TRUE(store.replace("notice-view", NOTICE.data(), NOTICE.size(), none));
    TEST_ASSERT_EQUAL_UINT32(0, none.count);
    TEST_ASSERT_EQUAL_UINT16(NOTICE_WIDGETS, store.find("notice-view")->size());
    // A key the button lacks is reported with its line, and the rest of the text reads.
    const std::string wobbles =
        changed(NOTICE, "on_press: primary", "on_press: primary, wobble: 3");
    LayoutProblems problems;
    TEST_ASSERT_FALSE(store.replace("notice-view", wobbles.data(), wobbles.size(), problems));
    TEST_ASSERT_EQUAL_UINT32(1, problems.count);
    TEST_ASSERT_EQUAL_UINT16(16, problems.line);
    TEST_ASSERT_NOT_NULL(strstr(problems.text, "notice-view.yml: wobble"));
    TEST_ASSERT_EQUAL_UINT16(NOTICE_WIDGETS, store.find("notice-view")->size());
    // An on_press that names none of the view's actions is reported with its line, and so is the
    // action no widget names any more.
    const std::string shut = changed(NOTICE, "on_press: primary", "on_press: shut");
    LayoutProblems actions;
    TEST_ASSERT_FALSE(store.replace("notice-view", shut.data(), shut.size(), actions));
    TEST_ASSERT_EQUAL_UINT32(2, actions.count);
    TEST_ASSERT_NOT_NULL(strstr(actions.text, "notice-view.yml: on_press \"shut\" is none of"));
    TEST_ASSERT_EQUAL_UINT16(16, actions.line);
    TEST_ASSERT_NOT_NULL(strstr(actions.all.c_str(), "the view's action primary"));
    TEST_ASSERT_EQUAL_UINT16(NOTICE_WIDGETS, store.find("notice-view")->size());
    // A text without the card and its widgets names each widget it lacks, and the carried layout
    // stands.
    const std::string bare = NOTICE.substr(0, NOTICE.find("      children:"));
    LayoutProblems lacking;
    TEST_ASSERT_FALSE(store.replace("notice-view", bare.data(), bare.size(), lacking));
    TEST_ASSERT_EQUAL_UINT32(8, lacking.count);
    TEST_ASSERT_NOT_NULL(strstr(lacking.text, "the view needs a widget named card"));
    TEST_ASSERT_EQUAL_UINT16(carriedWidgets, store.find("notice-view")->size());
    TEST_ASSERT_FALSE(store.replace("no-view", bare.data(), bare.size(), problems));
    // The notice keeps what the firmware carries once its file reads again.
    TEST_ASSERT_TRUE(store.replace("notice-view", carried, bytes, none));
    TEST_ASSERT_EQUAL_UINT32(0, none.count);
    TEST_ASSERT_NOT_NULL(store.find("notice-view")->named("primary"));
}

// templates: a game's slide takes the widgets of the template its control names, and a template
// read anew reads the slides anew.
void testTemplates() {
    const auto own = std::make_unique<OwnFiles>();
    SlideFiles& store = own->files;
    const SlideLayout* slide = store.find("free-play/play");
    TEST_ASSERT_NOT_NULL(slide);
    TEST_ASSERT_NOT_NULL(slide->named("player_4"));
    TEST_ASSERT_EQUAL_INT32(64, slide->named("player_1")->width);
    size_t at = 0;
    while (at < store.count() && strcmp(store.name(at), "templates/players") != 0) {
        ++at;
    }
    TEST_ASSERT_EQUAL_STRING("templates/players", store.name(at));
    size_t bytes = 0;
    const char* carried = store.text(at, bytes);
    const std::string text(carried, bytes);
    const std::string wide = changed(text, "width: 64", "width: 70");
    LayoutProblems none;
    TEST_ASSERT_TRUE(store.replace("templates/players", wide.data(), wide.size(), none));
    TEST_ASSERT_EQUAL_INT32(70, store.find("free-play/play")->named("player_1")->width);
    TEST_ASSERT_TRUE(store.replace("templates/players", carried, bytes, none));
    TEST_ASSERT_EQUAL_INT32(64, store.find("free-play/play")->named("player_1")->width);
}

// The fake card keeps its files in memory, each a string, and reads them. A directory is there
// while a file lies below it. It keeps every path it was asked to open and to list.
struct FakeCard : CardFiles {
    std::map<std::string, std::string> files;
    std::string slotPath[SLOTS];
    std::vector<std::string> opened;
    std::vector<std::string> listed;

    bool mount() override { return true; }
    bool remount() override { return true; }
    uint32_t failedTransfers() const override { return 0; }
    uint32_t errorCode() const override { return 0; }
    bool open(uint8_t slot, const char* path, bool writes) override {
        opened.push_back(path);
        if (writes || files.count(path) == 0) {
            return false;
        }
        slotPath[slot] = path;
        return true;
    }
    bool list(const char* path, uint32_t, uint8_t*, size_t, size_t& got) override {
        listed.push_back(path);
        got = 0;
        const std::string below = std::string(path) + "/";
        for (const auto& f : files) {
            if (f.first.compare(0, below.size(), below) == 0) {
                return true;
            }
        }
        return false;
    }
    void close(uint8_t) override {}
    uint32_t size(uint8_t slot) override { return uint32_t(files[slotPath[slot]].size()); }
    bool read(uint8_t slot, uint32_t at, uint8_t* to, size_t n, size_t& got) override {
        const std::string& f = files[slotPath[slot]];
        got = at >= f.size() ? 0 : std::min(n, f.size() - at);
        f.copy(reinterpret_cast<char*>(to), got, at);
        return true;
    }
    bool write(uint8_t, uint32_t, const uint8_t*, size_t) override { return false; }
    bool cut(uint8_t, uint32_t) override { return false; }
    bool commit(uint8_t) override { return false; }
};

// The service with the storage task played by the test: a caller that waits serves the next
// request, as the storage task would meanwhile.
struct TestService : StorageService {
    explicit TestService(FakeCard& card) : StorageService(card) {}
    void pause() override { serveNext(); }
};

// card layouts: a layout file on the card takes the place of the one the firmware carries, and one
// with a mistake, a missing widget or past the size limit leaves the firmware's layout.
void testCardLayouts() {
    const auto own = std::make_unique<OwnFiles>();
    SlideFiles& store = own->files;
    constexpr char PATH[] = "/views/notice-view.yml";
    FakeCard card;
    TestService storage{card};
    FileSystem files{storage};
    TEST_ASSERT_TRUE(storage.mount());
    // Without a file on the card, the firmware's layout stands.
    LayoutProblems none;
    TEST_ASSERT_TRUE(store.begin(files, none));
    TEST_ASSERT_EQUAL_UINT32(0, none.count);
    TEST_ASSERT_NOT_NULL(store.find("notice-view")->named("primary"));
    const uint16_t carriedWidgets = store.find("notice-view")->size();
    // The card's file takes its place.
    card.files[PATH] = NOTICE;
    TEST_ASSERT_TRUE(store.begin(files, none));
    TEST_ASSERT_EQUAL_UINT32(0, none.count);
    TEST_ASSERT_EQUAL_UINT16(NOTICE_WIDGETS, store.find("notice-view")->size());
    // A mistake is reported under the card's path, and the firmware's layout stands.
    card.files[PATH] = changed(NOTICE, "on_press: primary", "on_press: primary, wobble: 3");
    LayoutProblems problems;
    TEST_ASSERT_FALSE(store.begin(files, problems));
    TEST_ASSERT_EQUAL_UINT32(1, problems.count);
    TEST_ASSERT_EQUAL_UINT16(16, problems.line);
    TEST_ASSERT_NOT_NULL(strstr(problems.text, "/views/notice-view.yml: wobble"));
    TEST_ASSERT_EQUAL_UINT16(carriedWidgets, store.find("notice-view")->size());
    // A file without the view's buttons names them, and the firmware's layout stands.
    card.files[PATH] = changed(NOTICE, "name: primary, ", "");
    LayoutProblems lacking;
    TEST_ASSERT_FALSE(store.begin(files, lacking));
    TEST_ASSERT_EQUAL_UINT32(1, lacking.count);
    TEST_ASSERT_NOT_NULL(strstr(lacking.text, "the view needs a widget named primary"));
    TEST_ASSERT_EQUAL_UINT16(carriedWidgets, store.find("notice-view")->size());
    // A file past the limit is not read, and the firmware's layout stands.
    card.files[PATH] = "page: []\n" + std::string(SlideFiles::CARD_FILE_BYTES, '#');
    LayoutProblems large;
    TEST_ASSERT_FALSE(store.begin(files, large));
    TEST_ASSERT_EQUAL_UINT32(0, large.count);
    TEST_ASSERT_NOT_NULL(store.find("notice-view")->named("primary"));
}

// Plays the storage task while a layout waits, and counts how often it was asked.
struct ServedWait final : CardWait {
    explicit ServedWait(StorageService& storage) : storage(storage) {}
    void waiting() override {
        ++calls;
        storage.serveNext();
    }
    StorageService& storage;
    uint32_t calls = 0;
};

// card wait: a caller's wait runs while each request of the layouts waits for the card, and the
// card's file takes the place of the carried one as without the wait.
void testCardWait() {
    const auto own = std::make_unique<OwnFiles>();
    SlideFiles& store = own->files;
    FakeCard card;
    TestService storage{card};
    FileSystem files{storage};
    TEST_ASSERT_TRUE(storage.mount());
    card.files["/views/notice-view.yml"] = NOTICE;
    ServedWait wait{storage};
    LayoutProblems none;
    TEST_ASSERT_TRUE(store.begin(files, none, &wait));
    TEST_ASSERT_EQUAL_UINT32(0, none.count);
    const size_t requests = card.opened.size() + card.listed.size();
    TEST_ASSERT_GREATER_THAN_size_t(0, requests);
    TEST_ASSERT_GREATER_OR_EQUAL_UINT32(requests, wait.calls);
    TEST_ASSERT_EQUAL_UINT16(NOTICE_WIDGETS, store.find("notice-view")->size());
}

// card directories: the card is asked once for each directory above the layouts, and for no file
// below a directory it lacks, while the file it holds takes the place of the carried one.
void testCardDirectories() {
    const auto own = std::make_unique<OwnFiles>();
    SlideFiles& store = own->files;
    FakeCard card;
    TestService storage{card};
    FileSystem files{storage};
    TEST_ASSERT_TRUE(storage.mount());
    card.files["/views/notice-view.yml"] = NOTICE;
    LayoutProblems none;
    TEST_ASSERT_TRUE(store.begin(files, none));
    TEST_ASSERT_EQUAL_UINT32(0, none.count);
    TEST_ASSERT_EQUAL_UINT16(NOTICE_WIDGETS, store.find("notice-view")->size());
    // Each directory is listed once, /views among them.
    std::vector<std::string> listed = card.listed;
    std::sort(listed.begin(), listed.end());
    TEST_ASSERT_TRUE(std::adjacent_find(listed.begin(), listed.end()) == listed.end());
    TEST_ASSERT_EQUAL_size_t(1, std::count(listed.begin(), listed.end(), "/views"));
    // Only the files right below /views are asked for, since no other directory is there.
    TEST_ASSERT_GREATER_THAN_size_t(0, card.opened.size());
    for (const std::string& path : card.opened) {
        TEST_ASSERT_EQUAL_STRING_MESSAGE("/views/", path.substr(0, 7).c_str(), path.c_str());
        TEST_ASSERT_TRUE_MESSAGE(path.find('/', 7) == std::string::npos, path.c_str());
    }
    // The carried layouts below the other directories were read, each without the card.
    TEST_ASSERT_LESS_THAN_size_t(store.count(), card.opened.size());
}

// Gets the text the firmware carries for a layout.
static std::string carriedText(SlideFiles& store, const char* name) {
    size_t at = 0;
    while (at < store.count() && strcmp(store.name(at), name) != 0) {
        ++at;
    }
    size_t bytes = 0;
    const char* text = store.text(at, bytes);
    return text != nullptr ? std::string(text, bytes) : std::string();
}

// card templates: a game's slide on the card takes a template from the game's folder on the card
// that the firmware does not carry, the firmware's slide takes the game's template of a name in
// place of the firmware's, and a template with a mistake leaves the firmware's template.
void testCardTemplates() {
    const auto own = std::make_unique<OwnFiles>();
    SlideFiles& store = own->files;
    FakeCard card;
    TestService storage{card};
    FileSystem files{storage};
    TEST_ASSERT_TRUE(storage.mount());
    const std::string players = carriedText(store, "templates/players");
    const std::string slide = carriedText(store, "free-play/play");
    TEST_ASSERT_FALSE(players.empty());
    TEST_ASSERT_FALSE(slide.empty());
    // A slide that names a template only the card holds takes its widgets.
    card.files["/games/free-play/slides/play.yml"] =
        changed(slide, "players: {}", "players: {template: wide}");
    card.files["/games/free-play/templates/wide.yml"] = changed(players, "width: 64", "width: 70");
    LayoutProblems none;
    TEST_ASSERT_TRUE_MESSAGE(store.begin(files, none), none.text);
    TEST_ASSERT_EQUAL_UINT32(0, none.count);
    TEST_ASSERT_EQUAL_INT32(70, store.find("free-play/play")->named("player_1")->width);
    // The game's template of the firmware's name takes the firmware's place in the carried slide.
    card.files.clear();
    card.files["/games/free-play/templates/players.yml"] =
        changed(players, "width: 64", "width: 72");
    TEST_ASSERT_TRUE_MESSAGE(store.begin(files, none), none.text);
    TEST_ASSERT_EQUAL_INT32(72, store.find("free-play/play")->named("player_1")->width);
    // A template with a mistake is reported with its path, and the firmware's template stands.
    card.files["/games/free-play/templates/players.yml"] =
        changed(players, "          radius: 6\n", "          radius: 6\n          wobble: 3\n");
    LayoutProblems problems;
    TEST_ASSERT_FALSE(store.begin(files, problems));
    TEST_ASSERT_EQUAL_UINT32(1, problems.count);
    TEST_ASSERT_NOT_NULL(strstr(problems.text, "/games/free-play/templates/players.yml: wobble"));
    TEST_ASSERT_EQUAL_INT32(64, store.find("free-play/play")->named("player_1")->width);
    // A slide on the card that names a template nowhere is reported, and the firmware's slide
    // stands.
    card.files.clear();
    card.files["/games/free-play/slides/play.yml"] =
        changed(slide, "players: {}", "players: {template: gone}");
    LayoutProblems missing;
    TEST_ASSERT_FALSE(store.begin(files, missing));
    TEST_ASSERT_EQUAL_UINT32(1, missing.count);
    TEST_ASSERT_NOT_NULL(strstr(missing.text, "no template is called gone"));
    TEST_ASSERT_EQUAL_INT32(64, store.find("free-play/play")->named("player_1")->width);
    // Without the card, the carried layouts read with the firmware's template again.
    card.files.clear();
    TEST_ASSERT_TRUE(store.begin(files, none));
    TEST_ASSERT_EQUAL_INT32(64, store.find("free-play/play")->named("player_1")->width);
}

// card slides: a game of the card reads the slides its modes name from its folder slides/, each
// once and with the game's templates, reports a slide with a mistake with its file and leaves a
// slide the card lacks unread. The next game's slides take the place of the first game's, and the
// templates begin() read stand.
void testCardSlides() {
    const auto own = std::make_unique<OwnFiles>();
    SlideFiles& store = own->files;
    FakeCard card;
    TestService storage{card};
    FileSystem files{storage};
    TEST_ASSERT_TRUE(storage.mount());
    const std::string players = carriedText(store, "templates/players");
    card.files["/games/free-play/templates/players.yml"] =
        changed(players, "width: 64", "width: 72");
    LayoutProblems none;
    TEST_ASSERT_TRUE_MESSAGE(store.begin(files, none), none.text);
    // A slide that names the game's template, a name twice, and a slide the card lacks.
    card.files["/games/star/slides/board.yml"] =
        "page:\n  - label: {name: score, text: \"{score}\"}\n"
        "  - players: {template: wide}\n";
    card.files["/games/star/templates/wide.yml"] = changed(players, "width: 64", "width: 70");
    const char* const starNames[] = {"board", "board", "gone"};
    TEST_ASSERT_TRUE_MESSAGE(store.readGame(files, "star", starNames, 3, none), none.text);
    TEST_ASSERT_EQUAL_UINT32(0, none.count);
    TEST_ASSERT_NOT_NULL(store.find("star/board")->named("score"));
    TEST_ASSERT_EQUAL_INT32(70, store.find("star/board")->named("player_1")->width);
    TEST_ASSERT_NULL(store.find("star/gone"));
    // The next game's slide with a mistake is reported with its file inside the game's folder.
    card.files["/games/moon/slides/board.yml"] = "page:\n  - label: {wobble: 3}\n";
    const char* const moonNames[] = {"board"};
    LayoutProblems problems;
    TEST_ASSERT_FALSE(store.readGame(files, "moon", moonNames, 1, problems));
    TEST_ASSERT_EQUAL_UINT32(1, problems.count);
    TEST_ASSERT_EQUAL_UINT16(2, problems.line);
    TEST_ASSERT_NOT_NULL(strstr(problems.text, "slides/board.yml: wobble"));
    // The first game's slide gave its place back, and begin()'s template still stands.
    TEST_ASSERT_NULL(store.find("star/board"));
    TEST_ASSERT_EQUAL_INT32(72, store.find("free-play/play")->named("player_1")->width);
    // A game whose modes name more slides than the room holds reports the first past it.
    const char* const many[] = {"s0", "s1", "s2", "s3", "s4", "s5", "s6", "s7", "s8"};
    for (const char* name : many) {
        card.files[std::string("/games/many/slides/") + name + ".yml"] = "page: []\n";
    }
    static_assert(sizeof many / sizeof many[0] == SlideFiles::CARD_SLIDES + 1);
    LayoutProblems full;
    TEST_ASSERT_FALSE(store.readGame(files, "many", many, SlideFiles::CARD_SLIDES + 1, full));
    TEST_ASSERT_EQUAL_UINT32(1, full.count);
    TEST_ASSERT_NOT_NULL(strstr(full.text, "slides/s8.yml: more than 8 slides"));
    TEST_ASSERT_NOT_NULL(store.find("many/s7"));
}

// A view of four actions, the second without a name, built from a layout the test reads.
class PressView final : public View {
public:
    enum Action : uint8_t { GO, UNNAMED, FLIP, MOVE };
    static constexpr const char* ACTIONS[] = {"go", nullptr, "flip", "move"};

    void build(lv_obj_t* parent, const SlideLayout& layout) {
        lv_obj_t* root = create(parent, true, ::pressed, nullptr);
        buildLayout(slide, root, layout, ACTIONS);
    }

    Slide slide;

private:
    // Counts three items in the list "items".
    uint16_t items(const char* list) override { return strcmp(list, "items") == 0 ? 3 : 0; }
};

// Drops what the tree reports.
struct QuietTree : YamlTree::Report {
    void found(const YamlTree::Problem&) override {}
};

static YamlTree::Entry pressEntries[128];
static char pressTreeText[2048];
static SlideWidget pressWidgets[16];
static char pressText[512];

// presses: a widget that names an action with on_press reports it, a widget in a list with its
// item, a switch with its state and a level with its value. The binding leaves the widget's user
// data alone and goes with the widget, and a full table binds nothing more.
void testPresses() {
    const char* yaml = "page:\n"
                       "  - button: {name: button, text: GO, on_press: go, width: 80}\n"
                       "  - label: {name: label, text: TAP, on_press: go, x: 120}\n"
                       "  - stack:\n"
                       "      name: list\n"
                       "      flow: row\n"
                       "      y: 60\n"
                       "      children:\n"
                       "        - rect: {name: item, repeat: items, width: 40, height: 40, "
                       "on_press: go}\n"
                       "  - toggle: {name: toggle, text: Switch, on: true, on_press: flip, "
                       "y: 110, width: 200}\n"
                       "  - level: {name: level, on_press: move, y: 160, width: 300}\n";
    YamlTree tree(pressEntries, 128, pressTreeText, sizeof pressTreeText);
    SlideLayout layout(pressWidgets, 16, pressText, sizeof pressText);
    QuietTree quiet;
    LayoutProblems problems;
    TEST_ASSERT_TRUE(tree.parse(yaml, strlen(yaml), quiet, YamlTree::Names::WORDS));
    TEST_ASSERT_TRUE_MESSAGE(
        SlideReader::read(tree, "presses.yml", SlideReader::Format::HOST, layout, problems),
        problems.text);
    Rig rig;
    PressView view;
    const uint8_t before = Presses::used();
    view.build(rig.parent, layout);
    // The button, the label, three items, the switch and the level.
    TEST_ASSERT_EQUAL_UINT8(before + 7, Presses::used());
    tap(view.slide.object("button"));
    TEST_ASSERT_EQUAL_INT32(PressView::GO, last.action);
    TEST_ASSERT_EQUAL_INT32(0, last.value);
    presses = 0;
    tap(view.slide.object("label"));
    TEST_ASSERT_EQUAL_UINT32(1, presses);
    TEST_ASSERT_EQUAL_INT32(PressView::GO, last.action);
    lv_obj_t* list = view.slide.object("list");
    for (uint8_t i = 0; i < 3; ++i) {
        lv_obj_t* item = lv_obj_get_child(list, i);
        tap(item);
        TEST_ASSERT_EQUAL_INT32(PressView::GO, last.action);
        TEST_ASSERT_EQUAL_INT32(i, last.value);
        TEST_ASSERT_NULL(lv_obj_get_user_data(item));
    }
    TEST_ASSERT_NULL(lv_obj_get_user_data(view.slide.object("button")));
    TEST_ASSERT_NULL(lv_obj_get_user_data(view.slide.object("label")));
    // The switch stands on, so a tap turns it off.
    tap(view.slide.object("toggle"));
    TEST_ASSERT_EQUAL_INT32(PressView::FLIP, last.action);
    TEST_ASSERT_EQUAL_INT32(0, last.value);
    lv_obj_t* track = controls::levelTrack(view.slide.object("level"));
    lv_slider_set_value(track, 37, LV_ANIM_OFF);
    lv_obj_send_event(track, LV_EVENT_VALUE_CHANGED, nullptr);
    TEST_ASSERT_EQUAL_INT32(PressView::MOVE, last.action);
    TEST_ASSERT_EQUAL_INT32(37, last.value);
    // Closing the view frees its bindings.
    view.close();
    TEST_ASSERT_EQUAL_UINT8(before, Presses::used());
    // A full table binds nothing more, and a deleted control frees its bindings.
    lv_obj_t* control = lv_obj_create(rig.parent);
    for (uint16_t i = before; i < Presses::BINDINGS; ++i) {
        TEST_ASSERT_TRUE(Presses::bind(control, view, PressView::GO));
    }
    TEST_ASSERT_FALSE(Presses::bind(control, view, PressView::GO));
    lv_obj_delete(control);
    TEST_ASSERT_EQUAL_UINT8(before, Presses::used());
}

// launch card: the launch card names the game and its high score.
void testLaunchCard() {
    Rig rig;
    LaunchCardView v;
    LaunchCardView::Card c;
    c.name = "CLASSIC";
    c.caption = "HIGH SCORE";
    c.best = "1,352,330";
    v.build(rig.parent, c);
    run();
    TEST_ASSERT_NOT_NULL(find(v.root(), "NOW PLAYING"));
    TEST_ASSERT_NOT_NULL(find(v.root(), "1,352,330"));
    TEST_ASSERT_NULL(v.built().object("modes"));
    // the swipe line stays between the curtains at both sides
    lv_obj_t* swipe = find(v.root(), "SWIPE IN FROM THE RIGHT");
    TEST_ASSERT_NOT_NULL(swipe);
    lv_area_t a;
    lv_obj_get_coords(swipe, &a);
    TEST_ASSERT_TRUE(a.x1 >= 34);
    TEST_ASSERT_TRUE(a.x2 < W - 34);
    TEST_ASSERT_NOT_NULL(v.built().object("name"));
}

// curtain: the curtain closes on its plaque and opens again, and the open curtain hides with its
// valance.
void testCurtain() {
    Rig rig;
    CurtainView v;
    v.build(rig.parent);
    run();
    TEST_ASSERT_FALSE(v.isClosed());
    TEST_ASSERT_TRUE(lv_obj_is_hidden(v.root()));
    lv_obj_t* left = lv_obj_get_child(v.root(), 0);
    TEST_ASSERT_EQUAL_PTR(left, v.built().object("left"));
    TEST_ASSERT_TRUE(lv_obj_get_x(left) < 0);
    v.close("CLASSIC");
    TEST_ASSERT_FALSE(lv_obj_is_hidden(v.root()));
    TEST_ASSERT_TRUE(v.closeMs() > 0);
    run(v.closeMs() + STEP_MS);
    TEST_ASSERT_TRUE(v.isClosed());
    TEST_ASSERT_EQUAL_INT32(0, lv_obj_get_x(left));
    lv_obj_t* name = find(v.root(), "CLASSIC");
    TEST_ASSERT_NOT_NULL(name);
    TEST_ASSERT_FALSE(lv_obj_is_visible(name) == false);
    v.open();
    TEST_ASSERT_TRUE(v.openMs() > 0);
    run(v.openMs() / 2);
    TEST_ASSERT_FALSE(lv_obj_is_hidden(v.root()));
    run(v.openMs() / 2 + STEP_MS);
    TEST_ASSERT_FALSE(v.isClosed());
    TEST_ASSERT_TRUE(lv_obj_get_x(left) < 0);
    // LVGL's animations step with its refresh, so the end of the opening comes a step later.
    run(LV_DEF_REFR_PERIOD);
    TEST_ASSERT_TRUE(lv_obj_is_hidden(v.root()));
}

// Counts the labels below @p obj that read @p text exactly.
constexpr int32_t TITLE_GAP_PX = 4;   // between the valance's scallops and a title

static uint32_t countText(lv_obj_t* obj, const char* text) {
    uint32_t n = 0;
    if (lv_obj_check_type(obj, &lv_label_class) && strcmp(lv_label_get_text(obj), text) == 0) {
        n = 1;
    }
    for (uint32_t i = 0; i < lv_obj_get_child_count(obj); ++i) {
        n += countText(lv_obj_get_child(obj, int32_t(i)), text);
    }
    return n;
}

// Gets the result of a game with a list of scores.
static GameOverView::Result overOf(const GameOverView::Player* players, uint8_t count) {
    GameOverView::Result r;
    r.players = players;
    r.count = count;
    return r;
}

// game over: Game over lists several players by their scores with the winner first and marks
// each score that made the game's list TOP 5, shows a new high score, gives a single player the
// score large, marked or not, and goes on at a tap.
void testGameOver() {
    Rig rig;
    GameOverView v;
    const GameOverView::Player players[] = {{980120, 3}, {1288450, 2}, {212300, 0}};
    v.build(rig.parent, overOf(players, 3), pressed, nullptr);
    run();
    TEST_ASSERT_NOT_NULL(find(v.root(), "WINNER"));
    // the two scores in the list are marked, with no place that would stand beside WINNER
    TEST_ASSERT_EQUAL_UINT32(2, countText(v.root(), "TOP 5"));
    TEST_ASSERT_NULL(find(v.root(), "2ND"));
    TEST_ASSERT_NULL(find(v.root(), "3RD"));
    TEST_ASSERT_NULL(find(v.root(), "NEW HIGH SCORE"));
    TEST_ASSERT_NOT_NULL(find(v.root(), "your names"));
    // the lines stand by score: P2 first and lit, then P1, then P3
    lv_area_t first;
    lv_area_t second;
    lv_area_t third;
    lv_obj_get_coords(find(v.root(), "1,288,450"), &first);
    lv_obj_get_coords(find(v.root(), "980,120"), &second);
    lv_obj_get_coords(find(v.root(), "212,300"), &third);
    TEST_ASSERT_TRUE(first.y1 < second.y1);
    TEST_ASSERT_TRUE(second.y1 < third.y1);
    // the layout's line names the last line, and a group's page builds no single score
    TEST_ASSERT_EQUAL_PTR(lv_obj_get_parent(find(v.root(), "212,300")), v.built().object("line"));
    TEST_ASSERT_NULL(v.built().object("single"));
    lv_obj_t* winner = lv_obj_get_parent(find(v.root(), "WINNER"));
    TEST_ASSERT_EQUAL_PTR(winner, lv_obj_get_parent(find(v.root(), "P2")));
    TEST_ASSERT_EQUAL_HEX32(controls::color::BULB,
                            hex(lv_obj_get_style_border_color(winner, LV_PART_MAIN)));
    // the winner's line is an opaque gold, so the stage does not show through it
    TEST_ASSERT_EQUAL_UINT8(LV_OPA_COVER, lv_obj_get_style_bg_opa(winner, LV_PART_MAIN));
    TEST_ASSERT_EQUAL_UINT8(LV_OPA_COVER, lv_obj_get_style_bg_main_opa(winner, LV_PART_MAIN));
    TEST_ASSERT_EQUAL_UINT8(LV_OPA_COVER, lv_obj_get_style_bg_grad_opa(winner, LV_PART_MAIN));
    TEST_ASSERT_EQUAL(LV_GRAD_DIR_VER, lv_obj_get_style_bg_grad_dir(winner, LV_PART_MAIN));
    TEST_ASSERT_TRUE(lv_obj_get_style_bg_color(winner, LV_PART_MAIN).red > 100);
    tapAt(W / 2, H - 10);
    TEST_ASSERT_EQUAL_INT32(GameOverView::GO_ON, last.action);

    // the title stands clear of the valance's scallops, and four lines leave the footer room
    // below them; the stage places the rays, two curtains, the valance and then the title
    lv_area_t valance;
    lv_area_t title;
    lv_obj_get_coords(lv_obj_get_child(v.root(), 3), &valance);
    lv_obj_get_coords(lv_obj_get_child(v.root(), 4), &title);
    TEST_ASSERT_TRUE(title.y1 >= valance.y2 + TITLE_GAP_PX);
    const GameOverView::Player four[] = {{400, 0}, {300, 0}, {200, 0}, {100, 0}};
    v.build(rig.parent, overOf(four, 4), pressed, nullptr);
    run();
    lv_area_t lowest;
    lv_area_t footer;
    lv_obj_get_coords(lv_obj_get_parent(find(v.root(), "100")), &lowest);
    lv_obj_get_coords(find(v.root(), "your names"), &footer);
    TEST_ASSERT_TRUE(lowest.y2 < footer.y1);
    TEST_ASSERT_TRUE(footer.y2 < H);

    const GameOverView::Player best[] = {{1402760, 1}, {655300, 0}};
    v.build(rig.parent, overOf(best, 2), pressed, nullptr);
    run();
    TEST_ASSERT_NOT_NULL(find(v.root(), "NEW HIGH SCORE"));
    TEST_ASSERT_EQUAL_UINT32(1, countText(v.root(), "TOP 5"));

    // a score of ten characters ends before the winner's TOP 5
    const GameOverView::Player wide[] = {{12345670, 2}, {980120, 0}};
    v.build(rig.parent, overOf(wide, 2), pressed, nullptr);
    run();
    lv_area_t digits;
    lv_area_t top;
    lv_obj_get_coords(find(v.root(), "12,345,670"), &digits);
    lv_obj_get_coords(find(v.root(), "TOP 5"), &top);
    TEST_ASSERT_TRUE(digits.x2 < top.x1);

    const GameOverView::Player single[] = {{744600, 4}};
    v.build(rig.parent, overOf(single, 1), pressed, nullptr);
    run();
    TEST_ASSERT_NOT_NULL(find(v.root(), "YOUR SCORE"));
    TEST_ASSERT_NOT_NULL(find(v.root(), "744,600"));
    TEST_ASSERT_NOT_NULL(find(v.root(), "TOP 5"));
    TEST_ASSERT_NULL(find(v.root(), "4TH"));
    TEST_ASSERT_NULL(find(v.root(), "NEW HIGH SCORE"));
    TEST_ASSERT_NULL(find(v.root(), "WINNER"));
    TEST_ASSERT_NOT_NULL(find(v.root(), "your name"));
    TEST_ASSERT_NULL(v.built().object("line"));

    // a single best score shows the banner alone, and a score off the list no mark
    const GameOverView::Player singleBest[] = {{1402760, 1}};
    v.build(rig.parent, overOf(singleBest, 1), pressed, nullptr);
    run();
    TEST_ASSERT_NOT_NULL(find(v.root(), "NEW HIGH SCORE"));
    TEST_ASSERT_NULL(find(v.root(), "TOP 5"));
    const GameOverView::Player singleMissed[] = {{212300, 0}};
    v.build(rig.parent, overOf(singleMissed, 1), pressed, nullptr);
    run();
    TEST_ASSERT_NOT_NULL(find(v.root(), "212,300"));
    TEST_ASSERT_NULL(find(v.root(), "NEW HIGH SCORE"));
    TEST_ASSERT_NULL(find(v.root(), "TOP 5"));
    TEST_ASSERT_NOT_NULL(find(v.root(), "your name"));
}

// Gets a card of the game choice whose list holds @p best, or no entry for 0.
static GamesView::Game gameCard(const char* name, int64_t best) {
    GamesView::Game g;
    g.name = name;
    g.highScore = best;
    g.ranked = best > 0;
    return g;
}

// Gets the card of a game the loader rejected.
static GamesView::Game brokenCard(const char* name, const char* at, const char* error) {
    GamesView::Game g;
    g.name = name;
    g.broken = true;
    g.errorAt = at;
    g.error = error;
    return g;
}

// games: the game choice reports Play, the gear, the speaker and the status bulb, turns its ring of
// cards with a tap on a neighbor or a drag past the snap, lets a short drag slide back, leads from
// the last game back to the first, and keeps Play off for a game that cannot start.
void testGames() {
    Rig rig;
    GamesView v;
    const GamesView::Game games[] = {gameCard("CLASSIC", 1352330),
                                     brokenCard("CROC RIDE", "game.yml line 42", "Unknown"),
                                     gameCard("SPACE RUN", 845200)};
    v.build(rig.parent, games, 3, 0, true, false, pressed, nullptr);
    run();
    // The ring holds five cards, and the cards' objects name the last one built into it.
    lv_obj_t* ring = v.built().object("ring");
    TEST_ASSERT_EQUAL_UINT32(5, lv_obj_get_child_count(ring));
    TEST_ASSERT_EQUAL_PTR(lv_obj_get_child(ring, 4), v.builtCards().object("card"));
    TEST_ASSERT_NOT_NULL(v.built().object("status"));
    TEST_ASSERT_NOT_NULL(find(v.root(), "1,352,330"));
    // both neighbors peek in, the game before the first being the last
    TEST_ASSERT_NOT_NULL(find(v.root(), "845,200"));
    TEST_ASSERT_NOT_NULL(find(v.root(), "game.yml line 42"));
    tapText(v.root(), "PLAY");
    TEST_ASSERT_EQUAL_INT32(GamesView::PLAY, last.action);
    TEST_ASSERT_EQUAL_INT32(0, last.value);
    tapText(v.root(), LV_SYMBOL_SETTINGS);
    TEST_ASSERT_EQUAL_INT32(GamesView::SETTINGS, last.action);
    // The info button beside Play opens the rule card of the game in the middle.
    tap(v.built().object("rules"));
    TEST_ASSERT_EQUAL_INT32(GamesView::RULES, last.action);
    TEST_ASSERT_EQUAL_INT32(0, last.value);
    // The speaker beside the gear mutes, and shows crossed out once muted.
    tapText(v.root(), LV_SYMBOL_VOLUME_MAX);
    TEST_ASSERT_EQUAL_INT32(GamesView::MUTE, last.action);
    v.setMuted(true);
    TEST_ASSERT_NOT_NULL(find(v.root(), controls::ICON_MUTED));
    v.setMuted(false);
    TEST_ASSERT_NOT_NULL(find(v.root(), LV_SYMBOL_VOLUME_MAX));
    tapAt(22, 17);
    TEST_ASSERT_EQUAL_INT32(GamesView::STATUS, last.action);
    // the neighbor at the right turns the ring to the game that cannot start
    tapAt(W - 10, 110);
    run(GamesView::SLIDE_MS + REFRESH_MS);
    TEST_ASSERT_EQUAL_INT32(GamesView::SHOWN, last.action);
    TEST_ASSERT_EQUAL_INT32(1, last.value);
    TEST_ASSERT_EQUAL_UINT8(1, v.shown());
    presses = 0;
    tapText(v.root(), "PLAY");
    TEST_ASSERT_EQUAL_UINT32(0, presses);
    // on past the last game to the first, and back by the neighbor at the left
    v.step(true);
    run(GamesView::SLIDE_MS + REFRESH_MS);
    v.step(true);
    run(GamesView::SLIDE_MS + REFRESH_MS);
    TEST_ASSERT_EQUAL_UINT8(0, v.shown());
    tapAt(10, 110);
    run(GamesView::SLIDE_MS + REFRESH_MS);
    TEST_ASSERT_EQUAL_UINT8(2, v.shown());

    // A finger dragging the ring moves it along, a short drag lets it slide back, and a drag past
    // the snap turns it.
    const uint8_t before = v.shown();
    v.drag(-20);
    TEST_ASSERT_EQUAL_INT32(-20, v.offset());
    v.letGo();
    run(GamesView::SLIDE_MS + REFRESH_MS);
    TEST_ASSERT_EQUAL_UINT8(before, v.shown());
    v.drag(-GamesView::SNAP_PX - 4);
    v.letGo();
    run(GamesView::SLIDE_MS + REFRESH_MS);
    TEST_ASSERT_EQUAL_UINT8((before + 1) % 3, v.shown());
    v.drag(GamesView::SNAP_PX + 4);
    v.letGo();
    run(GamesView::SLIDE_MS + REFRESH_MS);
    TEST_ASSERT_EQUAL_UINT8(before, v.shown());
    // a finger dragged across a neighbor and lifted there turns the ring once, by the drag
    presses = 0;
    run();
    pointer = {true, W - 10, 110};
    lv_indev_read(indev);
    for (int32_t x = W - 10; x > W - 10 - GamesView::SNAP_PX - 20; x -= 8) {
        pointer.x = x;
        lv_indev_read(indev);
    }
    pointer.down = false;
    lv_indev_read(indev);
    run(GamesView::SLIDE_MS + REFRESH_MS);
    TEST_ASSERT_EQUAL_UINT32(1, presses);
    TEST_ASSERT_EQUAL_UINT8((before + 1) % 3, v.shown());

    // Without a fault the status bulb stays away, and a single game has no neighbors.
    v.build(rig.parent, games, 1, 0, false, false, pressed, nullptr);
    run();
    presses = 0;
    tapAt(22, 17);
    v.step(true);
    run(GamesView::SLIDE_MS + REFRESH_MS);
    TEST_ASSERT_EQUAL_UINT32(0, presses);
    TEST_ASSERT_NULL(find(v.root(), "845,200"));
    TEST_ASSERT_EQUAL_UINT32(1, lv_obj_get_child_count(v.built().object("ring")));
    TEST_ASSERT_NULL(v.built().object("status"));
}

// games lacking: the card of a game that needs a part the machine lacks shows a warning triangle
// beside its best. A tap on it reports the game, a drag from it turns the ring, a neighbor's
// triangle turns the ring as the card does, and the game still starts.
void testGamesLacking() {
    Rig rig;
    GamesView v;
    GamesView::Game games[] = {gameCard("CLASSIC", 1352330), gameCard("SPACE RUN", 845200)};
    v.build(rig.parent, games, 1, 0, false, false, pressed, nullptr);
    run();
    TEST_ASSERT_NULL(find(v.root(), LV_SYMBOL_WARNING));
    games[0].lacks = true;
    v.build(rig.parent, games, 1, 0, false, false, pressed, nullptr);
    run();
    TEST_ASSERT_NOT_NULL(find(v.root(), "1,352,330"));
    lv_obj_t* triangle = v.builtCards().object("lacks");
    TEST_ASSERT_NOT_NULL(triangle);
    lv_area_t a;
    lv_obj_get_coords(triangle, &a);
    TEST_ASSERT_TRUE(lv_area_get_width(&a) >= 44 && lv_area_get_height(&a) >= 44);
    presses = 0;
    tap(triangle);
    TEST_ASSERT_EQUAL_UINT32(1, presses);
    TEST_ASSERT_EQUAL_INT32(GamesView::NEEDS, last.action);
    TEST_ASSERT_EQUAL_INT32(0, last.value);
    tapText(v.root(), "PLAY");
    TEST_ASSERT_EQUAL_INT32(GamesView::PLAY, last.action);

    v.build(rig.parent, games, 2, 0, false, false, pressed, nullptr);
    run();
    presses = 0;
    pointer = {true, a.x1 + 15, a.y1 + 15};
    lv_indev_read(indev);
    for (int32_t moved = 0; moved < GamesView::SNAP_PX + 20; moved += 8) {
        pointer.x = a.x1 + 15 + moved;
        lv_indev_read(indev);
    }
    pointer.down = false;
    lv_indev_read(indev);
    run(GamesView::SLIDE_MS + REFRESH_MS);
    TEST_ASSERT_EQUAL_UINT32(1, presses);
    TEST_ASSERT_EQUAL_INT32(GamesView::SHOWN, last.action);
    TEST_ASSERT_EQUAL_UINT8(1, v.shown());
}

// games preview: a card that can start asks for its preview once it has stood PREVIEW_MS in the
// middle, once each time it comes there, its cover has the preview's size, a dragged or turning
// ring has no cover to play in, and a finger that takes the ring before the wait ends keeps the
// preview away.
void testGamesPreview() {
    Rig rig;
    GamesView v;
    const GamesView::Game games[] = {gameCard("CLASSIC", 1352330),
                                     brokenCard("CROC RIDE", "game.yml line 42", "Unknown"),
                                     gameCard("SPACE RUN", 845200)};
    v.build(rig.parent, games, 3, 0, false, false, pressed, nullptr);
    presses = 0;
    run(GamesView::PREVIEW_MS - REFRESH_MS);
    TEST_ASSERT_EQUAL_UINT32(0, presses);
    run(2 * REFRESH_MS);
    TEST_ASSERT_EQUAL_UINT32(1, presses);
    TEST_ASSERT_EQUAL_INT32(GamesView::PREVIEW, last.action);
    TEST_ASSERT_EQUAL_INT32(0, last.value);
    lv_obj_t* cover = v.preview();
    TEST_ASSERT_NOT_NULL(cover);
    lv_area_t a;
    lv_obj_get_content_coords(cover, &a);
    TEST_ASSERT_EQUAL_INT32(GamesView::PREVIEW_WIDTH, lv_area_get_width(&a));
    TEST_ASSERT_EQUAL_INT32(GamesView::PREVIEW_HEIGHT, lv_area_get_height(&a));
    // a short drag takes the cover away, and the card that slides back asks no second time
    v.drag(-20);
    TEST_ASSERT_NULL(v.preview());
    v.letGo();
    run(GamesView::SLIDE_MS + GamesView::PREVIEW_MS + 2 * REFRESH_MS);
    TEST_ASSERT_EQUAL_PTR(cover, v.preview());
    TEST_ASSERT_EQUAL_UINT32(1, presses);
    // the game that cannot start asks for none
    v.step(true);
    TEST_ASSERT_NULL(v.preview());
    run(GamesView::SLIDE_MS + GamesView::PREVIEW_MS + 2 * REFRESH_MS);
    TEST_ASSERT_EQUAL_INT32(GamesView::SHOWN, last.action);
    TEST_ASSERT_EQUAL_INT32(1, last.value);
    // a finger on the ring before the wait ends holds the preview until the ring stands again
    v.step(true);
    run(GamesView::SLIDE_MS + REFRESH_MS);
    presses = 0;
    v.drag(-20);
    run(GamesView::PREVIEW_MS + REFRESH_MS);
    TEST_ASSERT_EQUAL_UINT32(0, presses);
    v.letGo();
    run(GamesView::SLIDE_MS + GamesView::PREVIEW_MS + 2 * REFRESH_MS);
    TEST_ASSERT_EQUAL_INT32(GamesView::PREVIEW, last.action);
    TEST_ASSERT_EQUAL_INT32(2, last.value);
}

// settings: the menu's four tiles and the rows of Game settings and Service report their pages,
// Status glows red for a fault, and a tile's detail with its icons fits the tile.
void testSettings() {
    Rig rig;
    SettingsView v;
    SettingsView::State s;
    s.sound = LV_SYMBOL_AUDIO " 50 %   " LV_SYMBOL_BELL " 70 %";
    s.lights = "80 %";
    s.status = "1 fault";
    s.fault = true;
    s.extras = "Background turns";
    s.games = "3 games";
    v.build(rig.parent, s, pressed, nullptr);
    run();
    TEST_ASSERT_NOT_NULL(find(v.root(), "MENU"));
    TEST_ASSERT_NOT_NULL(find(v.root(), "3 games"));
    TEST_ASSERT_NOT_NULL(find(v.root(), "Background turns"));
    const struct {
        const char* name;
        SettingsView::Action action;
    } tiles[] = {{"SOUND", SettingsView::SOUND},         {"LIGHTS", SettingsView::LIGHTS},
                 {"STATUS", SettingsView::STATUS},       {"SETTINGS", SettingsView::EXTRAS},
                 {"Game settings", SettingsView::GAMES}, {"Service", SettingsView::SERVICE}};
    for (const auto& t : tiles) {
        tapText(v.root(), t.name);
        TEST_ASSERT_EQUAL_INT32(t.action, last.action);
    }
    tapText(v.root(), LV_SYMBOL_LEFT);
    TEST_ASSERT_EQUAL_INT32(SettingsView::BACK, last.action);
    lv_obj_t* status = lv_obj_get_parent(find(v.root(), "STATUS"));
    TEST_ASSERT_EQUAL_HEX32(controls::color::NEON,
                            hex(lv_obj_get_style_border_color(status, LV_PART_MAIN)));
    // the tiles come from settings-view.yml
    TEST_ASSERT_EQUAL_PTR(status, v.built().object("status"));
    TEST_ASSERT_NOT_NULL(find(v.root(), "1 fault"));
    TEST_ASSERT_NOT_NULL(find(v.root(), "Machine setup"));
    // a tile's detail with its icons stands in one line inside the tile
    lv_obj_t* detail = find(v.root(), " 70 %");
    lv_area_t d;
    lv_area_t t;
    lv_obj_get_coords(detail, &d);
    lv_obj_get_coords(lv_obj_get_parent(detail), &t);
    TEST_ASSERT_TRUE(d.x2 < t.x2 && d.y2 < t.y2);
}

// game settings: the list of Game settings shows each game with its detail and reports a tap with
// the game's row, and a game's page lists the settings with their values, reports a tap on one and
// shows its value anew.
// rule card: the heading and the lines show without numbers, back reports from the left edge or
// over a game from the right edge, and a game without a card shows the empty line.
void testRuleCard() {
    Rig rig;
    RuleCardView v;
    const RuleCardView::Line lines[] = {
        {"TOP LANES", "Roll over all three lanes to light the next star."},
        {"SCOOP", "Starts the lit mission."}};
    RuleCardView::Card c;
    c.heading = "STAR HUNT \u00B7 3 BALLS \u00B7 1 TO 4 PLAYERS";
    c.lines = lines;
    c.count = 2;
    v.build(rig.parent, c, pressed, nullptr);
    run();
    TEST_ASSERT_NOT_NULL(find(v.root(), "RULES"));
    TEST_ASSERT_NOT_NULL(find(v.root(), c.heading));
    TEST_ASSERT_NOT_NULL(find(v.root(), "TOP LANES"));
    TEST_ASSERT_NOT_NULL(find(v.root(), "Starts the lit mission."));
    // a line opens with a dot that holds no number
    lv_obj_t* dot = lv_obj_get_child(v.built().object("line"), 0);
    TEST_ASSERT_EQUAL_UINT32(0, lv_obj_get_child_count(dot));
    TEST_ASSERT_NULL(find(v.root(), "2"));
    TEST_ASSERT_NULL(v.built().object("empty"));
    TEST_ASSERT_NULL(v.built().object("close"));
    // the lines come from rule-card-view.yml, and its line gives the objects of the last
    TEST_ASSERT_EQUAL_PTR(find(v.root(), "SCOOP"), v.built().object("title"));
    tapText(v.root(), LV_SYMBOL_LEFT);
    TEST_ASSERT_EQUAL_INT32(RuleCardView::BACK, last.action);

    c.count = 0;
    c.inGame = true;
    v.build(rig.parent, c, pressed, nullptr);
    run();
    TEST_ASSERT_NOT_NULL(v.built().object("empty"));
    TEST_ASSERT_NULL(v.built().object("back"));
    TEST_ASSERT_NULL(find(v.root(), "TOP LANES"));
    last = {};
    tapText(v.root(), "\uF054\uF054");
    TEST_ASSERT_EQUAL_INT32(RuleCardView::BACK, last.action);
}

void testGameSettings() {
    Rig rig;
    GameListView list;
    const GameListView::Game games[] = {{"Free Play", "No settings, stats only"},
                                        {"Star Hunt", "4 settings"}};
    list.build(rig.parent, games, 2, pressed, nullptr);
    run();
    TEST_ASSERT_NOT_NULL(find(list.root(), "GAME SETTINGS"));
    TEST_ASSERT_NOT_NULL(find(list.root(), "No settings, stats only"));
    tapText(list.root(), "Star Hunt");
    TEST_ASSERT_EQUAL_INT32(GameListView::GAME, last.action);
    TEST_ASSERT_EQUAL_INT32(1, last.value);
    // the rows come from game-list-view.yml, and its row gives the objects of the last
    TEST_ASSERT_EQUAL_PTR(lv_obj_get_parent(find(list.root(), "Star Hunt")),
                          list.built().object("game"));
    tapText(list.root(), LV_SYMBOL_LEFT);
    TEST_ASSERT_EQUAL_INT32(GameListView::BACK, last.action);

    GameSettingsView v;
    const GameSettingsView::Setting rows[] = {{"Balls", "3"}, {"Difficulty", "normal"}};
    v.build(rig.parent, "STAR HUNT", rows, 2, GameSettingsView::Stats{}, false, pressed, nullptr);
    run();
    TEST_ASSERT_NOT_NULL(find(v.root(), "STAR HUNT"));
    TEST_ASSERT_NOT_NULL(find(v.root(), "normal"));
    TEST_ASSERT_FALSE(v.statsShown());
    tapText(v.root(), "Difficulty");
    TEST_ASSERT_EQUAL_INT32(GameSettingsView::SETTING, last.action);
    TEST_ASSERT_EQUAL_INT32(1, last.value);
    v.show(1, "hard", false);
    TEST_ASSERT_NOT_NULL(find(v.root(), "hard"));
    TEST_ASSERT_NULL(find(v.root(), "normal"));
    // the rows come from game-settings-view.yml, and its row gives the objects of the last
    TEST_ASSERT_EQUAL_PTR(lv_obj_get_parent(find(v.root(), "Difficulty")),
                          v.built().object("setting"));
    tapText(v.root(), LV_SYMBOL_LEFT);
    TEST_ASSERT_EQUAL_INT32(GameSettingsView::BACK, last.action);
}

// game stats: STATS shows the places, the champions and the values a game keeps, its tab switches
// the lists and shows Reset stats, which reports, and a game without settings shows STATS alone
// with the empty list's line.
void testGameStats() {
    Rig rig;
    GameSettingsView v;
    const GameSettingsView::Setting rows[] = {{"Balls", "3"}};
    const GameSettingsView::Entry entries[] = {{"ANNA", 1204500}, {"BEN", 987250}};
    const GameSettingsView::Record records[] = {{"Sea Lion Spinner", "BEN", 42}};
    const GameSettingsView::Stat values[] = {{"Games played", 37}};
    GameSettingsView::Stats stats;
    stats.entries = entries;
    stats.entryCount = 2;
    stats.records = records;
    stats.recordCount = 1;
    stats.values = values;
    stats.valueCount = 1;
    v.build(rig.parent, "STAR HUNT", rows, 1, stats, false, pressed, nullptr);
    run();
    TEST_ASSERT_TRUE(lv_obj_is_hidden(v.built().object("stats")));
    TEST_ASSERT_TRUE(lv_obj_is_hidden(v.built().object("reset")));
    tapText(v.root(), "STATS");
    TEST_ASSERT_EQUAL_INT32(GameSettingsView::STATS_TAB, last.action);
    TEST_ASSERT_TRUE(v.statsShown());
    TEST_ASSERT_TRUE(lv_obj_is_hidden(v.built().object("settings")));
    TEST_ASSERT_FALSE(lv_obj_is_hidden(v.built().object("stats")));
    TEST_ASSERT_NOT_NULL(find(v.root(), "ANNA"));
    TEST_ASSERT_NOT_NULL(find(v.root(), "1,204,500"));
    TEST_ASSERT_NOT_NULL(find(v.root(), "Sea Lion Spinner"));
    TEST_ASSERT_NOT_NULL(find(v.root(), "Games played"));
    TEST_ASSERT_NOT_NULL(find(v.root(), "37"));
    TEST_ASSERT_NULL(find(v.root(), "No high scores yet"));
    tapText(v.root(), "RESET STATS");
    TEST_ASSERT_EQUAL_INT32(GameSettingsView::RESET, last.action);
    tapText(v.root(), "SETTINGS");
    TEST_ASSERT_EQUAL_INT32(GameSettingsView::SETTINGS_TAB, last.action);
    TEST_ASSERT_FALSE(v.statsShown());

    GameSettingsView::Stats none;
    v.build(rig.parent, "FREE PLAY", nullptr, 0, none, false, pressed, nullptr);
    run();
    TEST_ASSERT_TRUE(v.statsShown());
    TEST_ASSERT_NULL(v.built().object("tab_settings"));
    TEST_ASSERT_NOT_NULL(find(v.root(), "No high scores yet"));
    TEST_ASSERT_FALSE(lv_obj_is_hidden(v.built().object("reset")));
}

// extras: Settings lists a switch for the animated background, one for the boot film and one for
// replays, each reports off and then on, and a switch built off shows off.
void testExtras() {
    Rig rig;
    ExtrasView v;
    ExtrasView::State s;
    v.build(rig.parent, s, pressed, nullptr);
    run();
    const struct {
        const char* title;
        ExtrasView::Action action;
    } switches[] = {{"Animated background", ExtrasView::ANIMATED},
                    {"Boot film", ExtrasView::BOOT_FILM},
                    {"Replays", ExtrasView::REPLAYS}};
    for (const auto& sw : switches) {
        presses = 0;
        tapText(v.root(), sw.title);
        TEST_ASSERT_EQUAL_INT32(sw.action, last.action);
        TEST_ASSERT_EQUAL_INT32(0, last.value);
        tapText(v.root(), sw.title);
        TEST_ASSERT_EQUAL_INT32(1, last.value);
        TEST_ASSERT_EQUAL_UINT32(2, presses);
    }
    tapText(v.root(), LV_SYMBOL_LEFT);
    TEST_ASSERT_EQUAL_INT32(ExtrasView::BACK, last.action);
    s.bootFilm = false;
    s.replays = false;
    v.build(rig.parent, s, pressed, nullptr);
    run();
    TEST_ASSERT_FALSE(controls::isOn(lv_obj_get_parent(find(v.root(), "Boot film"))));
    TEST_ASSERT_FALSE(controls::isOn(lv_obj_get_parent(find(v.root(), "Replays"))));
    TEST_ASSERT_TRUE(controls::isOn(lv_obj_get_parent(find(v.root(), "Animated background"))));
    // the switches come from extras-view.yml
    TEST_ASSERT_EQUAL_PTR(lv_obj_get_parent(find(v.root(), "Boot film")),
                          v.built().object("boot_film"));
}

// levels: the levels show and report their values, each from 0 to 100 %.
void testLevels() {
    Rig rig;
    LevelsView v;
    LevelsView::Levels l;
    l.title = "SOUND";
    l.names[0] = "MUSIC";
    l.names[1] = "EFFECTS";
    l.values[0] = 50;
    l.values[1] = 95;
    v.build(rig.parent, l, pressed, nullptr);
    run();
    TEST_ASSERT_NOT_NULL(find(v.root(), "50 %"));
    TEST_ASSERT_NOT_NULL(find(v.root(), "95 %"));
    // the levels come from levels-view.yml
    TEST_ASSERT_EQUAL_PTR(lv_obj_get_parent(find(v.root(), "EFFECTS")), v.built().object("second"));
    // the first level's plus, at the right end of its slider
    tapAt(W - 30, 60 + 20 + 22);
    TEST_ASSERT_EQUAL_INT32(LevelsView::FIRST, last.action);
    TEST_ASSERT_EQUAL_INT32(55, last.value);
    TEST_ASSERT_EQUAL_INT32(55, v.level(0));
    // the second level reaches the end of its track whatever the first one holds
    tapAt(W - 30, 146 + 20 + 22);
    TEST_ASSERT_EQUAL_INT32(LevelsView::SECOND, last.action);
    TEST_ASSERT_EQUAL_INT32(controls::SLIDER_MAX, v.level(1));
    tapText(v.root(), LV_SYMBOL_LEFT);
    TEST_ASSERT_EQUAL_INT32(LevelsView::BACK, last.action);
}

// three-levels: a page of three levels keeps each on the screen apart from the header and the
// others, and each reports its value.
void testThreeLevels() {
    Rig rig;
    LevelsView v;
    LevelsView::Levels l;
    l.title = "LIGHTS";
    l.fill = controls::Fill::LIGHT;
    l.count = LevelsView::MOST;
    l.names[0] = "PLAYFIELD";
    l.names[1] = "AMBIENT";
    l.names[2] = "SCREEN";
    l.values[0] = 80;
    l.values[1] = 60;
    l.values[2] = 40;
    v.build(rig.parent, l, pressed, nullptr);
    run();
    const char* names[] = {"PLAYFIELD", "AMBIENT", "SCREEN"};
    const LevelsView::Action actions[] = {LevelsView::FIRST, LevelsView::SECOND, LevelsView::THIRD};
    int32_t above = controls::HEADER_PX + controls::BULBS_PX;
    for (uint8_t i = 0; i < LevelsView::MOST; ++i) {
        lv_obj_t* name = find(v.root(), names[i]);
        TEST_ASSERT_NOT_NULL(name);
        lv_area_t box;
        lv_obj_get_coords(lv_obj_get_parent(name), &box);
        TEST_ASSERT_GREATER_OR_EQUAL_INT32(above, box.y1);
        TEST_ASSERT_LESS_OR_EQUAL_INT32(H - 1, box.y2);
        above = box.y2 + 1;
        // the level's plus, at the right end of its slider
        tapAt(W - 30, box.y1 + 20 + 22);
        TEST_ASSERT_EQUAL_INT32(actions[i], last.action);
        TEST_ASSERT_EQUAL_INT32(l.values[i] + controls::STEP_PERCENT, last.value);
        TEST_ASSERT_EQUAL_INT32(l.values[i] + controls::STEP_PERCENT, v.level(i));
    }
    // the levels come from levels-view.yml, stacked, and the spread pair stays unbuilt
    TEST_ASSERT_EQUAL_PTR(lv_obj_get_parent(find(v.root(), "SCREEN")), v.built().object("bottom"));
    TEST_ASSERT_NULL(v.built().object("first"));
}

// service: the steps report their pages, the firmware and the config show, and a change of the
// lights' adapter asks first, warns before the larger one, and reports only once confirmed.
void testService() {
    Rig rig;
    ServiceView v;
    ServiceView::About a;
    a.firmware = "5835ccf";
    a.config = "/config.yml";
    a.adapterA = ServiceView::SMALL_ADAPTER_A;
    v.build(rig.parent, a, pressed, nullptr);
    run();
    TEST_ASSERT_NOT_NULL(find(v.root(), "5835ccf"));
    TEST_ASSERT_NOT_NULL(find(v.root(), "/config.yml"));
    TEST_ASSERT_NOT_NULL(find(v.root(), "3 A adapter"));
    // the rows come from service-view.yml
    TEST_ASSERT_EQUAL_PTR(lv_obj_get_parent(find(v.root(), "Lights adapter")),
                          v.built().object("adapter"));
    tapText(v.root(), "Ball sensors");
    TEST_ASSERT_EQUAL_INT32(ServiceView::RECORD, last.action);
    tapText(v.root(), "Calibrate touch");
    TEST_ASSERT_EQUAL_INT32(ServiceView::CALIBRATE, last.action);
    tapText(v.root(), "Test devices");
    TEST_ASSERT_EQUAL_INT32(ServiceView::TEST, last.action);
    // every row is a touch target high, and the firmware and the config share the line below them
    for (const char* row : {"record", "calibrate", "adapter", "test"}) {
        TEST_ASSERT_GREATER_OR_EQUAL_INT32(controls::TARGET_PX,
                                           lv_obj_get_height(v.built().object(row)));
    }
    lv_area_t firmwareBox;
    lv_area_t configBox;
    lv_area_t testRow;
    lv_obj_get_coords(v.built().object("firmware"), &firmwareBox);
    lv_obj_get_coords(v.built().object("config"), &configBox);
    lv_obj_get_coords(v.built().object("test"), &testRow);
    TEST_ASSERT_TRUE(firmwareBox.x2 < configBox.x1);
    TEST_ASSERT_TRUE(testRow.y2 < firmwareBox.y1);
    TEST_ASSERT_TRUE(configBox.y2 < H);
    // the larger adapter asks with a warning, and keeping the smaller one changes nothing
    presses = 0;
    tapText(v.root(), "Lights adapter");
    TEST_ASSERT_NOT_NULL(find(v.root(), "SWITCH TO 6 A?"));
    TEST_ASSERT_NOT_NULL(find(v.root(), "runs hot"));
    // the dialog comes from adapter-dialog.yml
    TEST_ASSERT_NOT_NULL(v.asked().object("dialog"));
    tapText(v.root(), "KEEP 3 A");
    run();
    TEST_ASSERT_EQUAL_UINT32(0, presses);
    TEST_ASSERT_NULL(find(v.root(), "SWITCH TO 6 A?"));
    TEST_ASSERT_NULL(v.asked().object("dialog"));
    TEST_ASSERT_EQUAL_UINT8(ServiceView::SMALL_ADAPTER_A, v.adapter());
    // confirmed, it reports the larger adapter and shows it
    tapText(v.root(), "Lights adapter");
    tapText(v.root(), "USE 6 A");
    run();
    TEST_ASSERT_EQUAL_INT32(ServiceView::ADAPTER, last.action);
    TEST_ASSERT_EQUAL_INT32(ServiceView::LARGE_ADAPTER_A, last.value);
    TEST_ASSERT_NOT_NULL(find(v.root(), "6 A adapter"));
    // back to the smaller one asks without the warning, with 3 A still at the left
    tapText(v.root(), "Lights adapter");
    TEST_ASSERT_NOT_NULL(find(v.root(), "SWITCH TO 3 A?"));
    TEST_ASSERT_NULL(find(v.root(), "runs hot"));
    run();
    lv_area_t small;
    lv_area_t large;
    lv_obj_get_coords(find(v.root(), "USE 3 A"), &small);
    lv_obj_get_coords(find(v.root(), "KEEP 6 A"), &large);
    TEST_ASSERT_TRUE(small.x1 < large.x1);
    tapText(v.root(), "USE 3 A");
    run();
    TEST_ASSERT_EQUAL_INT32(ServiceView::SMALL_ADAPTER_A, last.value);
    tapText(v.root(), LV_SYMBOL_LEFT);
    TEST_ASSERT_EQUAL_INT32(ServiceView::BACK, last.action);
}

// sensors: the ball sensors stand in a list that scrolls, each says whether it is recorded, and a
// tap reports the sensor.
void testSensors() {
    Rig rig;
    SensorsView v;
    SensorsView::Sensor list[10];
    for (auto& sensor : list) {
        sensor = {"Inlane 1", SensorsView::Recorded::YES};
    }
    list[1] = {"Top lane 2", SensorsView::Recorded::AGAIN};
    list[2] = {"Scoop", SensorsView::Recorded::NO};
    v.build(rig.parent, list, 10, pressed, nullptr);
    run();
    TEST_ASSERT_NOT_NULL(find(v.root(), "Record it again"));
    TEST_ASSERT_NOT_NULL(find(v.root(), "Not recorded"));
    TEST_ASSERT_EQUAL_HEX32(
        controls::color::AMBER,
        hex(lv_obj_get_style_text_color(find(v.root(), "Not recorded"), LV_PART_MAIN)));
    tapText(v.root(), "Top lane 2");
    TEST_ASSERT_EQUAL_INT32(SensorsView::SENSOR, last.action);
    TEST_ASSERT_EQUAL_INT32(1, last.value);
    lv_obj_t* rows = lv_obj_get_parent(lv_obj_get_parent(find(v.root(), "Top lane 2")));
    TEST_ASSERT_TRUE(lv_obj_get_scroll_bottom(rows) > 0);
    // the rows come from sensors-view.yml, and its row gives the objects of the last
    TEST_ASSERT_EQUAL_PTR(lv_obj_get_child(rows, 9), v.built().object("sensor"));
    tapText(v.root(), LV_SYMBOL_LEFT);
    TEST_ASSERT_EQUAL_INT32(SensorsView::BACK, last.action);
}

// record sensor: the recording asks for every sensor clear, then for the ball, each started with
// Start, shows its progress while it measures, and ends with Done and a note.
void testRecordSensor() {
    using Stage = RecordSensorView::Stage;
    Rig rig;
    RecordSensorView v;
    v.build(rig.parent, "Top lane 2", pressed, nullptr);
    run();
    TEST_ASSERT_NOT_NULL(find(v.root(), "Keep every ball off the sensors"));
    TEST_ASSERT_NOT_NULL(find(v.root(), "TOP LANE 2"));
    // the page comes from record-sensor-view.yml
    TEST_ASSERT_EQUAL_PTR(lv_obj_get_parent(find(v.root(), "START")), v.built().object("start"));
    tapText(v.root(), "START");
    TEST_ASSERT_EQUAL_INT32(RecordSensorView::START, last.action);
    v.setStage(Stage::MEASURING_CLEAR);
    v.setProgress(40);
    run();
    // while it measures, the bar shows and Start waits
    TEST_ASSERT_FALSE(lv_obj_is_visible(lv_obj_get_parent(find(v.root(), "START"))));
    v.setStage(Stage::BALL);
    run();
    TEST_ASSERT_NOT_NULL(find(v.root(), "Lay a ball on Top lane 2"));
    v.setStage(Stage::DONE, "Top lane 3 moved in the read order. Record it again.");
    run();
    TEST_ASSERT_NOT_NULL(find(v.root(), "Top lane 2 is recorded"));
    TEST_ASSERT_NOT_NULL(find(v.root(), "Record it again"));
    TEST_ASSERT_FALSE(lv_obj_is_visible(lv_obj_get_parent(find(v.root(), "CANCEL"))));
    tapText(v.root(), "DONE");
    TEST_ASSERT_EQUAL_INT32(RecordSensorView::DONE, last.action);
}

// calibrate touch: the mark moves from corner to corner and Cancel reports.
void testCalibrateTouch() {
    Rig rig;
    CalibrateTouchView v;
    v.build(rig.parent, pressed, nullptr);
    run();
    // the page comes from calibrate-touch-view.yml
    lv_obj_t* mark = v.built().object("mark");
    TEST_ASSERT_NOT_NULL(mark);
    lv_area_t a;
    lv_obj_get_coords(mark, &a);
    TEST_ASSERT_EQUAL_INT32(0, a.x1);
    TEST_ASSERT_EQUAL_INT32(0, a.y1);
    v.setMark(2);
    run();
    lv_obj_get_coords(mark, &a);
    TEST_ASSERT_EQUAL_INT32(W - 1, a.x2);
    TEST_ASSERT_EQUAL_INT32(H - 1, a.y2);
    v.setMark(3);
    run();
    lv_obj_get_coords(mark, &a);
    TEST_ASSERT_EQUAL_INT32(0, a.x1);
    TEST_ASSERT_EQUAL_INT32(H - 1, a.y2);
    tapText(v.root(), "CANCEL");
    TEST_ASSERT_EQUAL_INT32(CalibrateTouchView::CANCEL, last.action);
}

// warning lights: a tile per device reports its index, and the warnings' count in the header
// reports the warnings.
void testWarningLights() {
    Rig rig;
    WarningLightsView v;
    const WarningLightsView::Tile tiles[] = {{"Sea lion sensor", controls::Light::WORKS},
                                             {"Drain beam", controls::Light::UNCONFIRMED},
                                             {"Solenoids", controls::Light::WORKS},
                                             {"Ball sensors", controls::Light::FAILED}};
    v.build(rig.parent, tiles, 4, 3, pressed, nullptr);
    run();
    tapText(v.root(), "Ball sensors");
    TEST_ASSERT_EQUAL_INT32(WarningLightsView::TILE, last.action);
    TEST_ASSERT_EQUAL_INT32(3, last.value);
    tapText(v.root(), LV_SYMBOL_WARNING " 3");
    TEST_ASSERT_EQUAL_INT32(WarningLightsView::WARNINGS, last.action);
    lv_obj_t* failed = lv_obj_get_parent(find(v.root(), "Ball sensors"));
    TEST_ASSERT_EQUAL_HEX32(controls::color::NEON,
                            hex(lv_obj_get_style_border_color(failed, LV_PART_MAIN)));
    // The unconfirmed device's bulb is a green ring around a dark middle.
    lv_obj_t* ring = lv_obj_get_child(lv_obj_get_parent(find(v.root(), "Drain beam")), 0);
    TEST_ASSERT_EQUAL_UINT8(LV_OPA_TRANSP, lv_obj_get_style_bg_opa(ring, LV_PART_MAIN));
    TEST_ASSERT_EQUAL_HEX32(controls::color::GREEN,
                            hex(lv_obj_get_style_border_color(ring, LV_PART_MAIN)));
    tapText(v.root(), LV_SYMBOL_LEFT);
    TEST_ASSERT_EQUAL_INT32(WarningLightsView::BACK, last.action);
    // The tiles come from warning-lights-view.yml, and its tile gives the objects of the last.
    TEST_ASSERT_EQUAL_PTR(failed, v.built().object("tile"));
    TEST_ASSERT_NOT_NULL(v.built().object("warnings"));
    // The store's bulbs light for the balls that lie in it.
    const auto glow = [&](const char* name) {
        return lv_obj_get_style_shadow_width(v.built().object(name), LV_PART_MAIN);
    };
    TEST_ASSERT_EQUAL_INT32(0, glow("front_ball"));
    TEST_ASSERT_EQUAL_INT32(0, glow("back_ball"));
    v.showStore(true, false);
    TEST_ASSERT_TRUE(glow("front_ball") > 0);
    TEST_ASSERT_EQUAL_INT32(0, glow("back_ball"));
    v.showStore(false, true);
    TEST_ASSERT_EQUAL_INT32(0, glow("front_ball"));
    TEST_ASSERT_TRUE(glow("back_ball") > 0);
    // Without warnings the header holds no button for them.
    v.build(rig.parent, tiles, 4, 0, pressed, nullptr);
    run();
    TEST_ASSERT_NULL(find(v.root(), LV_SYMBOL_WARNING " 0"));
    TEST_ASSERT_NULL(v.built().object("warnings"));
}

// warnings: the warnings show with their counts in a list that scrolls, with a fade at the foot
// while more lies below and at the top once scrolled.
void testWarnings() {
    Rig rig;
    WarningsView v;
    WarningsView::Warning list[8];
    for (auto& w : list) {
        w = {"Config", "audio.music_volume is 1.4, held at 1", 1};
    }
    list[0].count = 2;
    v.build(rig.parent, list, 8, pressed, nullptr);
    run();
    TEST_ASSERT_NOT_NULL(find(v.root(), "\xC3\x97"
                                        "2"));
    TEST_ASSERT_NOT_NULL(find(v.root(), "8"));
    lv_obj_t* entries = lv_obj_get_parent(lv_obj_get_parent(find(v.root(), "audio.music")));
    TEST_ASSERT_TRUE(lv_obj_get_scroll_bottom(entries) > 0);
    lv_obj_t* top = lv_obj_get_sibling(entries, 1);
    lv_obj_t* foot = lv_obj_get_sibling(entries, 2);
    TEST_ASSERT_TRUE(lv_obj_is_hidden(top));
    TEST_ASSERT_FALSE(lv_obj_is_hidden(foot));
    lv_obj_scroll_to_y(entries, LV_COORD_MAX, LV_ANIM_OFF);
    run();
    TEST_ASSERT_FALSE(lv_obj_is_hidden(top));
    TEST_ASSERT_TRUE(lv_obj_is_hidden(foot));
    tapText(v.root(), LV_SYMBOL_LEFT);
    TEST_ASSERT_EQUAL_INT32(WarningsView::BACK, last.action);
    // The entries come from warnings-view.yml, and its entry gives the objects of the last.
    TEST_ASSERT_EQUAL_PTR(lv_obj_get_child(entries, 7), v.built().object("entry"));
    TEST_ASSERT_NULL(v.built().object("times"));
}

// status: the status bulb shows for a fault and reports a tap, and the card indicator shows while
// the card is written.
void testStatus() {
    Rig rig;
    StatusView v;
    v.build(rig.parent, pressed, nullptr);
    run();
    tapAt(W - 10, 10);
    TEST_ASSERT_EQUAL_UINT32(0, presses);
    v.setFault(true);
    tapAt(W - 10, 10);
    TEST_ASSERT_EQUAL_INT32(StatusView::STATUS, last.action);
    lv_obj_t* card = lv_obj_get_child(v.root(), 1);
    TEST_ASSERT_EQUAL_PTR(card, v.built().object("card"));
    TEST_ASSERT_EQUAL_STRING(LV_SYMBOL_SD_CARD, lv_label_get_text(lv_obj_get_child(card, 0)));
    TEST_ASSERT_FALSE(lv_obj_is_visible(card));
    v.setWriting(true);
    run();
    TEST_ASSERT_TRUE(lv_obj_is_visible(card));
    // a tap beside the bulb goes through to what lies beneath
    presses = 0;
    tapAt(W / 2, H / 2);
    TEST_ASSERT_EQUAL_UINT32(0, presses);
}

// balls: a place stands for each ball wanted, and a ball fills each one taken.
void testBalls() {
    Rig rig;
    BallsView v;
    v.build(rig.parent, pressed, nullptr);
    v.show(0, 2);
    run();
    TEST_ASSERT_TRUE(lv_obj_is_clickable(v.root()));
    lv_obj_t* placeOne = v.built().object("place_one");
    lv_obj_t* placeTwo = v.built().object("place_two");
    lv_obj_t* ballOne = v.built().object("ball_one");
    lv_obj_t* ballTwo = v.built().object("ball_two");
    TEST_ASSERT_TRUE(lv_obj_is_visible(placeOne) && lv_obj_is_visible(placeTwo));
    TEST_ASSERT_FALSE(lv_obj_is_visible(ballOne) || lv_obj_is_visible(ballTwo));
    TEST_ASSERT_NOT_NULL(find(v.root(), "0 of 2 in the drain"));
    v.show(1, 2);
    run();
    TEST_ASSERT_TRUE(lv_obj_is_visible(ballOne));
    TEST_ASSERT_FALSE(lv_obj_is_visible(ballTwo));
    TEST_ASSERT_NOT_NULL(find(v.root(), "1 of 2 in the drain"));
    v.show(2, 2);
    run();
    TEST_ASSERT_TRUE(lv_obj_is_visible(ballTwo));
    // One place alone stands in the middle.
    v.show(0, 1);
    run();
    TEST_ASSERT_FALSE(lv_obj_is_visible(placeTwo));
    TEST_ASSERT_NOT_NULL(find(v.root(), "0 of 1 in the drain"));
    lv_area_t a;
    lv_obj_get_coords(placeOne, &a);
    TEST_ASSERT_INT32_WITHIN(1, W / 2, (a.x1 + a.x2 + 1) / 2);
    v.close();
    TEST_ASSERT_FALSE(v.isOpen());
}

// shake: the word trembles, the ball rolls between its posts, and the page takes every touch.
void testShake() {
    Rig rig;
    ShakeView v;
    v.build(rig.parent);
    run();
    TEST_ASSERT_TRUE(lv_obj_is_clickable(v.root()));
    TEST_ASSERT_NOT_NULL(find(v.root(), "THE BALL IS STUCK"));
    lv_obj_t* word = v.built().object("word");
    lv_obj_t* ball = v.built().object("ball");
    TEST_ASSERT_NOT_NULL(word);
    TEST_ASSERT_NOT_NULL(ball);
    int32_t wordLeft = W;
    int32_t wordRight = 0;
    int32_t ballLeft = W;
    int32_t ballRight = 0;
    for (uint32_t ms = 0; ms < SHAKE_WATCH_MS; ms += STEP_MS) {
        run(STEP_MS);
        lv_area_t a;
        lv_obj_get_coords(word, &a);
        wordLeft = LV_MIN(wordLeft, a.x1);
        wordRight = LV_MAX(wordRight, a.x2);
        lv_obj_get_coords(ball, &a);
        ballLeft = LV_MIN(ballLeft, a.x1);
        ballRight = LV_MAX(ballRight, a.x2);
    }
    TEST_ASSERT_TRUE(wordRight - wordLeft > lv_obj_get_width(word));
    TEST_ASSERT_TRUE(ballRight - ballLeft > 2 * lv_obj_get_width(ball));
    // Neither leaves the screen.
    TEST_ASSERT_TRUE(wordLeft >= 0 && wordRight < W);
    TEST_ASSERT_TRUE(ballLeft >= 0 && ballRight < W);
    v.close();
    TEST_ASSERT_FALSE(v.isOpen());
}

// toast: a toast drops in, reports a tap, and shrinks away after its time.
void testToast() {
    Rig rig;
    ToastView v;
    v.build(rig.parent, pressed, nullptr);
    run();
    TEST_ASSERT_FALSE(v.isShowing());
    v.show(true, "BALL SENSOR FAILED", "Top lane 2");
    run(v.built().length("drop") + STEP_MS);
    TEST_ASSERT_TRUE(v.isShowing());
    lv_obj_t* toast = v.built().object("toast");
    TEST_ASSERT_EQUAL_PTR(toast, lv_obj_get_parent(find(v.root(), "BALL SENSOR FAILED")));
    TEST_ASSERT_EQUAL_HEX32(controls::color::NEON,
                            hex(lv_obj_get_style_border_color(toast, LV_PART_MAIN)));
    tapText(v.root(), "BALL SENSOR FAILED");
    TEST_ASSERT_EQUAL_INT32(ToastView::OPEN, last.action);
    run(v.built().length("leave_failed"));
    TEST_ASSERT_FALSE(v.isShowing());
    // a toast of a device that works again takes no tap and goes sooner
    TEST_ASSERT_LESS_THAN_UINT32(v.built().length("leave_failed"), v.built().length("leave_works"));
    presses = 0;
    v.show(false, "BALL SENSOR WORKS AGAIN", "Top lane 2");
    run(v.built().length("drop") + STEP_MS);
    // the second toast replaces the first, rimmed green
    TEST_ASSERT_NULL(find(v.root(), "BALL SENSOR FAILED"));
    TEST_ASSERT_EQUAL_HEX32(controls::color::GREEN, hex(lv_obj_get_style_border_color(
                                                        v.built().object("toast"), LV_PART_MAIN)));
    tapText(v.root(), "WORKS AGAIN");
    TEST_ASSERT_EQUAL_UINT32(0, presses);
    run(v.built().length("leave_works"));
    TEST_ASSERT_FALSE(v.isShowing());
}

// choose name: the names report their index, Other name and Skip report.
void testChooseName() {
    Rig rig;
    ChooseNameView v;
    const char* const names[] = {"LEA", "ANNA", "MAXI"};
    v.build(rig.parent, NameFor{1, 3, 980120, 1}, names, 3, true, pressed, nullptr);
    run();
    TEST_ASSERT_NOT_NULL(find(v.root(), "980,120"));
    // A single player's box holds neither the players' bulbs nor the tag.
    TEST_ASSERT_NULL(find(v.root(), "PLAYER 1"));
    TEST_ASSERT_NULL(v.built().object("turns"));
    TEST_ASSERT_NULL(v.built().object("champion"));
    tapText(v.root(), "ANNA");
    TEST_ASSERT_EQUAL_INT32(ChooseNameView::NAME, last.action);
    TEST_ASSERT_EQUAL_INT32(1, last.value);
    tapText(v.root(), "OTHER NAME");
    TEST_ASSERT_EQUAL_INT32(ChooseNameView::OTHER, last.action);
    tapText(v.root(), "SKIP");
    TEST_ASSERT_EQUAL_INT32(ChooseNameView::SKIP, last.action);
    lv_obj_t* lit = lv_obj_get_parent(find(v.root(), "LEA"));
    TEST_ASSERT_EQUAL_HEX32(controls::color::BULB,
                            hex(lv_obj_get_style_border_color(lit, LV_PART_MAIN)));
    // the layout's key names the key of the last name
    TEST_ASSERT_EQUAL_PTR(lv_obj_get_parent(find(v.root(), "MAXI")), v.built().object("name"));
    // The second of three players who took a record sees the player named, the bulbs and the tag.
    v.build(rig.parent, NameFor{2, 2, 1288450, 3, "SEA LION SPINNER"}, names, 3, false, pressed,
            nullptr);
    run();
    TEST_ASSERT_NOT_NULL(find(v.root(), "PLAYER 2"));
    TEST_ASSERT_NOT_NULL(v.built().object("turns"));
    TEST_ASSERT_NOT_NULL(find(v.root(), "CHAMPION"));
    TEST_ASSERT_NOT_NULL(find(v.root(), "SEA LION SPINNER"));
}

// name: the keys type a name of up to ten letters, delete takes one off, OK reports the length.
void testName() {
    Rig rig;
    NameView v;
    v.build(rig.parent, NameFor{2, 2, 1288450, 2}, pressed, nullptr);
    run();
    TEST_ASSERT_NOT_NULL(find(v.root(), "0 / 10"));
    TEST_ASSERT_NOT_NULL(find(v.root(), "PLAYER 2"));
    TEST_ASSERT_NOT_NULL(v.built().object("turns"));
    TEST_ASSERT_EQUAL_PTR(lv_obj_get_parent(find(v.root(), "Z")), v.built().object("letter"));
    // the keys of the first row stand 46 px apart from the left edge, 51 px from the top
    const auto key = [](char c) { tapAt(22 + 46 * ((c - 'A') % 7), 73 + 47 * ((c - 'A') / 7)); };
    key('M');
    key('A');
    key('X');
    TEST_ASSERT_EQUAL_INT32(NameView::KEY, last.action);
    TEST_ASSERT_EQUAL_INT32('X', last.value);
    tapText(v.root(), LV_SYMBOL_BACKSPACE);
    TEST_ASSERT_EQUAL_INT32(0, last.value);
    TEST_ASSERT_EQUAL_STRING("MA", v.name());
    TEST_ASSERT_NOT_NULL(find(v.root(), "2 / 10"));
    for (int i = 0; i < 12; ++i) {
        key('Z');
    }
    TEST_ASSERT_EQUAL_size_t(NameView::LETTERS_MAX, strlen(v.name()));
    tapText(v.root(), "OK");
    TEST_ASSERT_EQUAL_INT32(NameView::OK, last.action);
    TEST_ASSERT_EQUAL_INT32(NameView::LETTERS_MAX, last.value);
    tapText(v.root(), "SKIP");
    TEST_ASSERT_EQUAL_INT32(NameView::SKIP, last.action);
}

// The flipper buttons over the views, with the screen's page as the host's layer.
static FlipperFocus flippers;
static uint32_t flipperUs = 0;   // the time of the last flipper press

// Begins the flipper buttons' focus and hides its ring, as a touch does.
static void flipperStart() {
    TEST_ASSERT_TRUE(flippers.begin(lv_screen_active()));
    flippers.touched();
    flippers.settle();
    run();
}

// A press of one flipper button that ends before its partner could join it.
static void flipperTap(uint8_t button) {
    flipperUs += 1000000;
    TEST_ASSERT_FALSE(flippers.press(button, true, flipperUs));
    TEST_ASSERT_FALSE(flippers.press(button, false, flipperUs + 30000));
    flippers.settle();
    run();
}

// A press of both flipper buttons, the second within BOTH_MS of the first.
static void flipperBoth() {
    flipperUs += 1000000;
    const uint32_t joinUs = FlipperFocus::BOTH_MS * 1000 / 2;
    TEST_ASSERT_FALSE(flippers.press(FlipperFocus::RIGHT, true, flipperUs));
    TEST_ASSERT_FALSE(flippers.press(FlipperFocus::LEFT, true, flipperUs + joinUs));
    TEST_ASSERT_FALSE(flippers.press(FlipperFocus::RIGHT, false, flipperUs + 2 * joinUs));
    TEST_ASSERT_FALSE(flippers.press(FlipperFocus::LEFT, false, flipperUs + 3 * joinUs));
    flippers.settle();
    run();
}

// Gets the control that holds the flipper buttons' focus, or nullptr.
static lv_obj_t* flipperFocused(lv_obj_t* control) {
    lv_group_t* g = lv_obj_get_group(control);
    return g == nullptr ? nullptr : lv_group_get_focused(g);
}

// Moves the focus on with the right button until @p control holds it, at most @p steps times.
static void flipperTo(lv_obj_t* control, uint8_t steps) {
    for (uint8_t i = 0; i < steps && flipperFocused(control) != control; ++i) {
        flipperTap(FlipperFocus::RIGHT);
    }
    TEST_ASSERT_EQUAL_PTR(control, flipperFocused(control));
    TEST_ASSERT_TRUE(lv_obj_has_state(control, LV_STATE_FOCUS_KEY));
}

// Gets the object a touch at a point reaches.
static lv_obj_t* touchedAt(int32_t x, int32_t y) {
    lv_point_t p = {x, y};
    return lv_indev_search_obj(lv_screen_active(), &p);
}

// flipper-games: in the game choice the flipper buttons turn the ring from the last game on to the
// first while the focus stays on Play, and a press of both starts the game in the middle.
void testFlipperGames() {
    Rig rig;
    GamesView v;
    const GamesView::Game games[] = {gameCard("CLASSIC", 1352330), gameCard("CROC RIDE", 0),
                                     gameCard("SPACE RUN", 845200)};
    v.build(rig.parent, games, 3, 0, true, false, pressed, nullptr);
    run();
    lv_obj_t* play = v.built().object("play");
    TEST_ASSERT_NOT_NULL(play);
    flipperStart();
    // The first press already turns the ring, with Play in the focus.
    const uint8_t right[] = {1, 2, 0, 1};
    for (uint8_t shown : right) {
        flipperTap(FlipperFocus::RIGHT);
        run(GamesView::SLIDE_MS + REFRESH_MS);
        TEST_ASSERT_EQUAL_PTR(play, flipperFocused(play));
        TEST_ASSERT_EQUAL_UINT8(shown, v.shown());
    }
    const uint8_t left[] = {0, 2};
    for (uint8_t shown : left) {
        flipperTap(FlipperFocus::LEFT);
        run(GamesView::SLIDE_MS + REFRESH_MS);
        TEST_ASSERT_EQUAL_PTR(play, flipperFocused(play));
        TEST_ASSERT_EQUAL_UINT8(shown, v.shown());
    }
    // The header's buttons take no focus.
    static const char* const touchOnly[] = {"status", "settings", "mute"};
    for (const char* name : touchOnly) {
        lv_obj_t* o = v.built().object(name);
        TEST_ASSERT_TRUE(o == nullptr || lv_obj_get_group(o) == nullptr);
    }
    last = {};
    flipperBoth();
    TEST_ASSERT_EQUAL_INT32(GamesView::PLAY, last.action);
    TEST_ASSERT_EQUAL_INT32(2, last.value);
}

// balls confirm: a double tap anywhere on the page that asks for balls and two presses of both
// flipper buttons confirm the balls, and nothing less does.
void testBallsConfirm() {
    Rig rig;
    BallsView v;
    v.build(rig.parent, pressed, nullptr);
    v.show(0, 2);
    run();
    lv_obj_t* line = v.built().object("confirm");
    TEST_ASSERT_NOT_NULL(line);
    flipperStart();
    presses = 0;
    // Two taps too far apart in time are two single taps.
    tapAt(W / 4, H / 4);
    run(BallsView::TWICE_MS);
    tapAt(W / 4, H / 4);
    TEST_ASSERT_EQUAL_UINT32(0, presses);
    // The second tap may land elsewhere, also on the line that names the gestures.
    run(BallsView::TWICE_MS);
    tapAt(W / 4, H / 4);
    tap(line);
    TEST_ASSERT_EQUAL_UINT32(1, presses);
    TEST_ASSERT_EQUAL_INT32(BallsView::CONFIRM, last.action);
    // A third tap starts anew.
    tapAt(W / 4, H / 4);
    TEST_ASSERT_EQUAL_UINT32(1, presses);
    // Single flippers only show the ring, and both together count from the second press on, with
    // and without the ring.
    run(BallsView::TWICE_MS);
    flipperTap(FlipperFocus::LEFT);
    flipperTap(FlipperFocus::LEFT);
    TEST_ASSERT_EQUAL_UINT32(1, presses);
    for (uint32_t confirmed = 2; confirmed < 4; ++confirmed) {
        flipperBoth();
        run(BallsView::TWICE_MS);
        flipperBoth();
        TEST_ASSERT_EQUAL_UINT32(confirmed - 1, presses);
        flipperBoth();
        TEST_ASSERT_EQUAL_UINT32(confirmed, presses);
        flippers.touched();
        flippers.settle();
    }
    TEST_ASSERT_EQUAL_INT32(BallsView::CONFIRM, last.action);
}

// flipper-keys: the flipper buttons reach every key of the keyboard, and a press of both types the
// focused letter.
void testFlipperKeys() {
    Rig rig;
    NameView v;
    v.build(rig.parent, NameFor{2, 2, 1288450, 2}, pressed, nullptr);
    run();
    flipperStart();
    flipperTap(FlipperFocus::RIGHT);
    lv_obj_t* m = touchedAt(22 + 46 * (('M' - 'A') % 7), 73 + 47 * (('M' - 'A') / 7));
    TEST_ASSERT_NOT_NULL(m);
    flipperTo(m, 40);
    flipperBoth();
    TEST_ASSERT_EQUAL_INT32(NameView::KEY, last.action);
    TEST_ASSERT_EQUAL_INT32('M', last.value);
    TEST_ASSERT_EQUAL_STRING("M", v.name());
}

// flipper-levels: the flipper buttons reach a slider's plus, and a press of both raises its level.
void testFlipperLevels() {
    Rig rig;
    LevelsView v;
    LevelsView::Levels l;
    l.title = "SOUND";
    l.names[0] = "MUSIC";
    l.names[1] = "EFFECTS";
    l.values[0] = 50;
    l.values[1] = 95;
    v.build(rig.parent, l, pressed, nullptr);
    run();
    flipperStart();
    flipperTap(FlipperFocus::RIGHT);
    lv_obj_t* plus = touchedAt(W - 30, 60 + 20 + 22);
    TEST_ASSERT_NOT_NULL(plus);
    flipperTo(plus, 12);
    flipperBoth();
    TEST_ASSERT_EQUAL_INT32(LevelsView::FIRST, last.action);
    TEST_ASSERT_EQUAL_INT32(55, last.value);
}

// high scores: the list lights its new entries, the countdown shows on Play again, and the
// buttons report.
void testHighScores() {
    Rig rig;
    HighScoresView v;
    const HighScoresView::Entry entries[] = {
        {"ANNA", 1352330, false}, {"MAXI", 1288450, true}, {"LEA", 980120, true}};
    const HighScoresView::Record records[] = {{"Sea Lion Spinner", "JULE", 23, true},
                                              {"Bumper Basher", "ANNA", 5000000000, false}};
    v.build(rig.parent, "CLASSIC", entries, 3, records, 2, nullptr, false, 15, pressed, nullptr);
    run();
    TEST_ASSERT_NOT_NULL(find(v.root(), "1,288,450"));
    // the lines stand 27 px apart from 46 px, and the layout's line names the last
    lv_obj_t* third = v.built().object("line");
    TEST_ASSERT_EQUAL_PTR(lv_obj_get_parent(find(v.root(), "LEA")), third);
    lv_area_t a;
    lv_obj_get_coords(third, &a);
    TEST_ASSERT_EQUAL_INT32(46 + 2 * 27, a.y1);
    TEST_ASSERT_NULL(v.built().object("others"));
    TEST_ASSERT_NOT_NULL(find(v.root(), "3RD"));
    lv_obj_t* fresh = lv_obj_get_parent(find(v.root(), "MAXI"));
    lv_obj_t* old = lv_obj_get_parent(find(v.root(), "ANNA"));
    TEST_ASSERT_EQUAL_HEX32(controls::color::BULB,
                            hex(lv_obj_get_style_border_color(fresh, LV_PART_MAIN)));
    TEST_ASSERT_TRUE(hex(lv_obj_get_style_border_color(old, LV_PART_MAIN)) !=
                     controls::color::BULB);
    TEST_ASSERT_NOT_NULL(find(v.root(), "15#"));
    v.setCountdown(3);
    TEST_ASSERT_NOT_NULL(find(v.root(), " 3#"));
    tapText(v.root(), "PLAY AGAIN");
    TEST_ASSERT_EQUAL_INT32(HighScoresView::PLAY_AGAIN, last.action);
    tapText(v.root(), "GAMES");
    TEST_ASSERT_EQUAL_INT32(HighScoresView::GAMES, last.action);
    // the champions stand hidden in the list's place, each new record lit, until the tab
    // CHAMPIONS shows them in place of the list
    lv_obj_t* table = v.built().object("table");
    lv_obj_t* champions = v.built().object("records");
    TEST_ASSERT_FALSE(lv_obj_is_hidden(table));
    TEST_ASSERT_TRUE(lv_obj_is_hidden(champions));
    TEST_ASSERT_FALSE(v.championsShown());
    lv_obj_t* spinner = lv_obj_get_parent(find(v.root(), "Sea Lion Spinner"));
    TEST_ASSERT_EQUAL_PTR(spinner, lv_obj_get_parent(find(v.root(), "JULE")));
    TEST_ASSERT_NOT_NULL(find(v.root(), "5,000,000,000"));
    TEST_ASSERT_EQUAL_HEX32(controls::color::BULB,
                            hex(lv_obj_get_style_border_color(spinner, LV_PART_MAIN)));
    // Both tabs hold a new entry, so both carry their bulb, and the tab shown is gold.
    TEST_ASSERT_NOT_NULL(v.built().object("new_list"));
    TEST_ASSERT_NOT_NULL(v.built().object("new_champions"));
    lv_obj_t* listFace = v.built().object("face_list");
    lv_obj_t* championsFace = v.built().object("face_champions");
    TEST_ASSERT_EQUAL_HEX32(controls::color::GOLD,
                            hex(lv_obj_get_style_bg_color(listFace, LV_PART_MAIN)));
    tapText(v.root(), "CHAMPIONS");
    TEST_ASSERT_EQUAL_INT32(HighScoresView::CHAMPIONS, last.action);
    TEST_ASSERT_TRUE(v.championsShown());
    TEST_ASSERT_TRUE(lv_obj_is_hidden(table));
    TEST_ASSERT_FALSE(lv_obj_is_hidden(champions));
    TEST_ASSERT_EQUAL_HEX32(controls::color::GOLD,
                            hex(lv_obj_get_style_bg_color(championsFace, LV_PART_MAIN)));
    TEST_ASSERT_EQUAL_HEX32(controls::color::COAL,
                            hex(lv_obj_get_style_bg_color(listFace, LV_PART_MAIN)));
    // A tab's touch area reaches below the header's band.
    lv_area_t tab;
    lv_obj_get_coords(v.built().object("tab_list"), &tab);
    TEST_ASSERT_EQUAL_INT32(controls::TARGET_PX, tab.y2 - tab.y1 + 1);
    tapAt((tab.x1 + tab.x2) / 2, tab.y2 - 1);
    TEST_ASSERT_EQUAL_INT32(HighScoresView::LIST, last.action);
    TEST_ASSERT_FALSE(v.championsShown());
    TEST_ASSERT_FALSE(lv_obj_is_hidden(table));
    // the players' scores stand below a list none of them made, and a game without records keeps
    // the list
    v.build(rig.parent, "CLASSIC", entries, 3, nullptr, 0, "P1 TOM 212,300", false, 15, pressed,
            nullptr);
    run();
    TEST_ASSERT_NOT_NULL(find(v.root(), "P1 TOM 212,300"));
    // the lines then stand 24 px apart
    lv_obj_get_coords(v.built().object("line"), &a);
    TEST_ASSERT_EQUAL_INT32(46 + 2 * 24, a.y1);
    TEST_ASSERT_NULL(v.built().object("records"));
    TEST_ASSERT_NULL(v.built().object("tab_champions"));
    v.showChampions(true);
    TEST_ASSERT_FALSE(lv_obj_is_hidden(v.built().object("table")));
    TEST_ASSERT_FALSE(v.championsShown());
    // A list without an entry of this game carries no bulb on its tab.
    const HighScoresView::Entry earlier[] = {{"ANNA", 1352330, false}};
    v.build(rig.parent, "CLASSIC", earlier, 1, records, 2, nullptr, false, 15, pressed, nullptr);
    run();
    TEST_ASSERT_NULL(v.built().object("new_list"));
    TEST_ASSERT_NOT_NULL(v.built().object("new_champions"));
}

// test view: the coils' page shows its values, an item's label its item's value, a widget named
// after a value while it is not 0, reports a tile with its item, writes its values as a line that a
// second build takes back, and gives up its values to the next page.
void testTestView() {
    Rig rig;
    SolenoidsTestView v;
    v.build(rig.parent, pressed, nullptr);
    run();
    TEST_ASSERT_TRUE(v.holdsValues());
    v.setText("name.2", "Bumper 3");
    v.set("pull.2", 21);
    v.set("hits.2", 4);
    v.setText("note", "Disarm first");
    run();
    TEST_ASSERT_NOT_NULL(find(v.root(), "Bumper 3"));
    TEST_ASSERT_NOT_NULL(find(v.root(), "21 ms"));
    TEST_ASSERT_NOT_NULL(find(v.root(), "4x"));
    TEST_ASSERT_NOT_NULL(find(v.root(), "Disarm first"));
    TEST_ASSERT_EQUAL_INT32(21, v.number("pull.2"));
    TEST_ASSERT_EQUAL_STRING("Bumper 3", v.text("name.2"));
    // a widget named after a value shows while it is not 0
    lv_obj_t* banner = v.built().object("arm_left");
    TEST_ASSERT_TRUE(lv_obj_is_hidden(banner));
    v.set("arm_left", 42);
    run();
    TEST_ASSERT_FALSE(lv_obj_is_hidden(banner));
    TEST_ASSERT_NOT_NULL(find(v.root(), "ARMED 42 s"));
    // a name the view does not hold, or of the other kind, is refused
    v.set("nothing", 1);
    v.set("name.2", 1);
    v.setText("pull.2", "x");
    TEST_ASSERT_EQUAL_INT32(0, v.number("nothing"));
    TEST_ASSERT_EQUAL_STRING("Bumper 3", v.text("name.2"));
    TEST_ASSERT_EQUAL_INT32(21, v.number("pull.2"));
    // the tile of coil 2 reports CHOOSE with its item, FIRE reports alone
    tapText(v.root(), "Bumper 3");
    TEST_ASSERT_EQUAL_INT32(SolenoidsTestView::CHOOSE, last.action);
    TEST_ASSERT_EQUAL_INT32(2, last.value);
    tapText(v.root(), "FIRE");
    TEST_ASSERT_EQUAL_INT32(SolenoidsTestView::FIRE, last.action);
    // the line names the layout and every value, and a text's tab becomes a space
    v.setText("note", "one\ttwo");
    char line[512];
    const size_t length = v.line(line, sizeof line);
    TEST_ASSERT_EQUAL_size_t(strlen(line), length);
    TEST_ASSERT_EQUAL_INT(0, strncmp(line, "TEST solenoids-test-view\t", 25));
    TEST_ASSERT_NOT_NULL(strstr(line, "\tpull.2=21"));
    TEST_ASSERT_NOT_NULL(strstr(line, "\tname.2=Bumper 3"));
    TEST_ASSERT_NOT_NULL(strstr(line, "\tnote=one two"));
    TEST_ASSERT_NOT_NULL(strstr(line, "\tarm_left=42"));
    TEST_ASSERT_EQUAL_size_t(0, v.line(line, 20));
    // the next page takes the room, and the coils' page gives its values up
    CardTestView card;
    card.build(rig.parent, pressed, nullptr);
    run();
    TEST_ASSERT_FALSE(v.holdsValues());
    TEST_ASSERT_EQUAL_INT32(0, v.number("pull.2"));
    v.set("pull.2", 5);
    TEST_ASSERT_EQUAL_INT32(0, v.number("pull.2"));
    card.setText("result", "passed in 14 ms");
    run();
    TEST_ASSERT_NOT_NULL(find(card.root(), "passed in 14 ms"));
}

// test items: a label of a list shows several of its item's values in one text, beside a value of
// the page and a name without one.
void testTestItems() {
    size_t place = 0;
    while (strcmp(viewFiles().name(place), "solenoids-test-view") != 0) {
        ++place;
    }
    size_t bytes = 0;
    const char* text = viewFiles().text(place, bytes);
    const std::string original(text, bytes);
    std::string edited = original;
    const std::string before = "\"{pull} ms\"";
    edited.replace(edited.find(before), before.size(), "\"{hits}/{pull} {arm_left} {no}\"");
    LayoutProblems problems;
    TEST_ASSERT_TRUE_MESSAGE(
        viewFiles().replace("solenoids-test-view", edited.data(), edited.size(), problems),
        problems.text);
    {
        Rig rig;
        SolenoidsTestView v;
        v.build(rig.parent, pressed, nullptr);
        v.set("pull.2", 21);
        v.set("hits.2", 4);
        v.set("arm_left", 9);
        run();
        TEST_ASSERT_NOT_NULL(find(v.root(), "4/21 9 {no}"));
        TEST_ASSERT_NOT_NULL(find(v.root(), "0/0 9 {no}"));
    }
    TEST_ASSERT_TRUE(
        viewFiles().replace("solenoids-test-view", original.data(), original.size(), problems));
}

// test menu: a tile for each device with its name and its bulb, and only a tile with a station
// reports.
void testTestMenu() {
    Rig rig;
    TestMenuView v;
    const char* const names[] = {"Sea lion sensor", "Drain beam", "Ball sensors"};
    v.tiles(names, 3, 0b101);
    v.build(rig.parent, pressed, nullptr);
    run();
    for (const char* name : names) {
        TEST_ASSERT_NOT_NULL_MESSAGE(find(v.root(), name), name);
    }
    v.set("bulb.2", int32_t(controls::Light::FAILED));
    TEST_ASSERT_EQUAL_INT32(int32_t(controls::Light::FAILED), v.number("bulb.2"));
    tapText(v.root(), "Ball sensors");
    TEST_ASSERT_EQUAL_INT32(TestMenuView::STATION, last.action);
    TEST_ASSERT_EQUAL_INT32(2, last.value);
    presses = 0;
    tapText(v.root(), "Drain beam");
    TEST_ASSERT_EQUAL_UINT32(0, presses);
    tapText(v.root(), LV_SYMBOL_LEFT);
    TEST_ASSERT_EQUAL_INT32(TestMenuView::BACK, last.action);
}

// launch card setup: the launch card names the modes picked away from the game's start, keeps the
// box below them, and shows no box for a setup without a list.
void testLaunchCardSetup() {
    Rig rig;
    LaunchCardView v;
    LaunchCardView::Card c;
    c.name = "CLASSIC";
    c.modes = "1000 CHALLENGE";
    c.caption = "BEST TIME";
    c.best = "1:05.3";
    v.build(rig.parent, c);
    run();
    lv_obj_t* modes = find(v.root(), "1000 CHALLENGE");
    TEST_ASSERT_NOT_NULL(modes);
    TEST_ASSERT_NOT_NULL(find(v.root(), "BEST TIME"));
    lv_area_t line;
    lv_area_t box;
    lv_obj_get_coords(modes, &line);
    lv_obj_get_coords(v.built().object("best"), &box);
    TEST_ASSERT_TRUE(line.y2 < box.y1);
    c.modes = "";
    c.caption = "";
    v.build(rig.parent, c);
    run();
    TEST_ASSERT_NULL(v.built().object("best"));
    TEST_ASSERT_NULL(v.built().object("modes"));
}

// game over times: a list of times ranks a time before no time, shows each time, the score dimmed
// with NO TIME for a player without one and the list's name where no banner stands; a setup
// without a list shows Games and Play again with the countdown, which report, and no footer.
void testGameOverTimes() {
    Rig rig;
    GameOverView v;
    const GameOverView::Player players[] = {{720, 0}, {1000, 1, 65300}};
    GameOverView::Result r;
    r.players = players;
    r.count = 2;
    r.times = true;
    r.list = "1000 CHALLENGE";
    v.build(rig.parent, r, pressed, nullptr);
    run();
    TEST_ASSERT_NOT_NULL(find(v.root(), "NEW BEST TIME"));
    TEST_ASSERT_NULL(v.built().object("list"));
    lv_area_t first;
    lv_area_t second;
    lv_obj_get_coords(find(v.root(), "1:05.3"), &first);
    lv_obj_get_coords(find(v.root(), "720"), &second);
    TEST_ASSERT_TRUE(first.y1 < second.y1);
    TEST_ASSERT_EQUAL_UINT32(1, countText(v.root(), "NO TIME"));
    TEST_ASSERT_EQUAL_HEX32(controls::color::MUTED,
                            hex(lv_obj_get_style_text_color(find(v.root(), "720"), LV_PART_MAIN)));
    // a single player without a time reads NO TIME large, and the list's name stands above
    const GameOverView::Player missed[] = {{720, 0}};
    r.players = missed;
    r.count = 1;
    v.build(rig.parent, r, pressed, nullptr);
    run();
    TEST_ASSERT_NOT_NULL(find(v.root(), "NO TIME"));
    TEST_ASSERT_NOT_NULL(find(v.root(), "720"));
    TEST_ASSERT_NOT_NULL(find(v.root(), "1000 CHALLENGE"));

    const GameOverView::Player unlisted[] = {{845200, 0}, {512090, 0}};
    GameOverView::Result none;
    none.players = unlisted;
    none.count = 2;
    none.kept = false;
    none.seconds = 15;
    v.build(rig.parent, none, pressed, nullptr);
    run();
    TEST_ASSERT_NULL(find(v.root(), "your names"));
    TEST_ASSERT_NULL(find(v.root(), "TOP 5"));
    TEST_ASSERT_NOT_NULL(find(v.root(), "15#"));
    v.setCountdown(4);
    TEST_ASSERT_NOT_NULL(find(v.root(), " 4#"));
    tapText(v.root(), "GAMES");
    TEST_ASSERT_EQUAL_INT32(GameOverView::GAMES, last.action);
    tapText(v.root(), "PLAY AGAIN");
    TEST_ASSERT_EQUAL_INT32(GameOverView::PLAY_AGAIN, last.action);
}

// games setup: a card shows the best of its list as a time or a score, nothing for an empty list,
// the modes picked away from the start and a bulb for a changed setting, and the setup button
// shows only for a game with options and reports the game in the middle.
void testGamesSetup() {
    Rig rig;
    GamesView v;
    GamesView::Game games[] = {gameCard("CLASSIC", 65300), gameCard("SPACE RUN", 845200)};
    games[0].times = true;
    games[0].modes = "1000 CHALLENGE";
    games[0].custom = true;
    games[0].setup = true;
    games[1].ranked = false;
    v.build(rig.parent, games, 2, 0, false, false, pressed, nullptr);
    run();
    TEST_ASSERT_NOT_NULL(find(v.root(), "1:05.3"));
    TEST_ASSERT_NOT_NULL(find(v.root(), "1000 CHALLENGE"));
    TEST_ASSERT_NULL(find(v.root(), "845,200"));
    const uint32_t gears = countText(v.root(), LV_SYMBOL_SETTINGS);
    lv_obj_t* setup = v.built().object("setup");
    TEST_ASSERT_NOT_NULL(setup);
    TEST_ASSERT_FALSE(lv_obj_is_hidden(setup));
    tap(setup);
    TEST_ASSERT_EQUAL_INT32(GamesView::SETUP, last.action);
    TEST_ASSERT_EQUAL_INT32(0, last.value);
    games[0].custom = false;
    v.build(rig.parent, games, 2, 1, false, false, pressed, nullptr);
    run();
    TEST_ASSERT_TRUE(countText(v.root(), LV_SYMBOL_SETTINGS) < gears);
    TEST_ASSERT_TRUE(lv_obj_is_hidden(v.built().object("setup")));
}

// setup: the setup names the game, its options with their choices, the picked one in gold, and
// the best of the list the picks play for; a chip reports its option and choice, a focused chip
// shows its sentence, Reset shows only for changed picks, and Play and back report.
void testSetup() {
    Rig rig;
    SetupView v;
    SetupView::Option options[2];
    const char* const modes[] = {"CLASSIC", "1000 CHALLENGE", "SURVIVAL"};
    const char* const levels[] = {"EASY", "HARD"};
    options[0].label = "MODE";
    for (uint8_t c = 0; c < 3; ++c) {
        options[0].choices[c] = {modes[c], "A sentence."};
    }
    options[0].choices[2].about = "One ball.";
    options[0].count = 3;
    options[0].picked = 1;
    options[1].label = "DIFFICULTY";
    options[1].choices[0] = {levels[0], ""};
    options[1].choices[1] = {levels[1], ""};
    options[1].count = 2;
    SetupView::Setup s;
    s.game = "CLASSIC";
    s.options = options;
    s.count = 2;
    s.changed = true;
    s.bestLabel = "BEST TIME";
    s.best = "1:05.3";
    s.about = "A sentence.";
    v.build(rig.parent, s, pressed, nullptr);
    run();
    TEST_ASSERT_NOT_NULL(find(v.root(), "DIFFICULTY"));
    TEST_ASSERT_NOT_NULL(find(v.root(), "SURVIVAL"));
    TEST_ASSERT_NOT_NULL(find(v.root(), "BEST TIME"));
    TEST_ASSERT_NOT_NULL(find(v.root(), "1:05.3"));
    TEST_ASSERT_NULL(v.chip(1, 2));
    // the chips of a row share its width
    TEST_ASSERT_TRUE(lv_obj_get_width(v.chip(1, 0)) > lv_obj_get_width(v.chip(0, 0)));
    // a long choice stays inside its chip's rim, and a short one keeps the plaque's font
    lv_obj_t* longText = controls::buttonLabel(v.chip(0, 1));
    TEST_ASSERT_TRUE(lv_obj_get_width(longText) <=
                     lv_obj_get_width(v.chip(0, 1)) - controls::TEXT_ROOM_PX);
    TEST_ASSERT_TRUE(
        lv_obj_get_style_text_font(controls::buttonLabel(v.chip(0, 0)), LV_PART_MAIN) !=
        lv_obj_get_style_text_font(longText, LV_PART_MAIN));
    tap(v.chip(0, 2));
    TEST_ASSERT_EQUAL_INT32(SetupView::PICK_2, last.action);
    TEST_ASSERT_EQUAL_INT32(0, last.value);
    tap(v.chip(1, 1));
    TEST_ASSERT_EQUAL_INT32(SetupView::PICK_1, last.action);
    TEST_ASSERT_EQUAL_INT32(1, last.value);
    lv_obj_send_event(v.chip(0, 2), LV_EVENT_FOCUSED, nullptr);
    TEST_ASSERT_NOT_NULL(find(v.root(), "One ball."));
    tap(v.built().object("reset"));
    TEST_ASSERT_EQUAL_INT32(SetupView::RESET, last.action);
    tapText(v.root(), "PLAY");
    TEST_ASSERT_EQUAL_INT32(SetupView::PLAY, last.action);
    tapText(v.root(), LV_SYMBOL_LEFT);
    TEST_ASSERT_EQUAL_INT32(SetupView::BACK, last.action);
    s.changed = false;
    s.kept = false;
    s.best = "NOT KEPT";
    v.build(rig.parent, s, pressed, nullptr);
    run();
    TEST_ASSERT_NULL(v.built().object("reset"));
    TEST_ASSERT_EQUAL_HEX32(controls::color::MUTED, hex(lv_obj_get_style_text_color(
                                                        find(v.root(), "NOT KEPT"), LV_PART_MAIN)));
}

// score lists: the page names the game and the list, shows its places as scores or times, the
// arrows only where further lists wait and the empty line for a list without an entry, and its
// buttons report.
void testScoreLists() {
    Rig rig;
    ScoreListsView v;
    const ScoreListsView::Entry entries[] = {{"ANNA", 65300}, {"BEN", 71840}};
    ScoreListsView::List l;
    l.game = "CLASSIC";
    l.name = "1000 CHALLENGE";
    l.entries = entries;
    l.count = 2;
    l.times = true;
    l.stepping = true;
    v.build(rig.parent, l, pressed, nullptr);
    run();
    TEST_ASSERT_NOT_NULL(find(v.root(), "CLASSIC"));
    TEST_ASSERT_NOT_NULL(find(v.root(), "1000 CHALLENGE"));
    TEST_ASSERT_NOT_NULL(find(v.root(), "1:11.8"));
    TEST_ASSERT_NULL(v.built().object("empty"));
    tap(v.built().object("next"));
    TEST_ASSERT_EQUAL_INT32(ScoreListsView::NEXT, last.action);
    tap(v.built().object("previous"));
    TEST_ASSERT_EQUAL_INT32(ScoreListsView::PREVIOUS, last.action);
    tap(v.built().object("stats"));
    TEST_ASSERT_EQUAL_INT32(ScoreListsView::STATS, last.action);
    tapText(v.root(), LV_SYMBOL_LEFT);
    TEST_ASSERT_EQUAL_INT32(ScoreListsView::BACK, last.action);
    l.count = 0;
    l.stepping = false;
    l.times = false;
    v.build(rig.parent, l, pressed, nullptr);
    run();
    TEST_ASSERT_NOT_NULL(v.built().object("empty"));
    TEST_ASSERT_NULL(v.built().object("next"));
}

// rule card lists: the trophy stands outside a game where the card offers the lists and
// reports, and never over a game.
void testRuleCardLists() {
    Rig rig;
    RuleCardView v;
    RuleCardView::Card c;
    c.heading = "STAR HUNT";
    c.lists = true;
    v.build(rig.parent, c, pressed, nullptr);
    run();
    tap(v.built().object("lists"));
    TEST_ASSERT_EQUAL_INT32(RuleCardView::LISTS, last.action);
    c.inGame = true;
    v.build(rig.parent, c, pressed, nullptr);
    run();
    TEST_ASSERT_NULL(v.built().object("lists"));
    c.inGame = false;
    c.lists = false;
    v.build(rig.parent, c, pressed, nullptr);
    run();
    TEST_ASSERT_NULL(v.built().object("lists"));
}

// game settings defaults: a setting away from its default lights its bulb, the header shows the
// button of the defaults while one does, which reports, and hides it once none does.
void testGameSettingsDefaults() {
    Rig rig;
    GameSettingsView v;
    const GameSettingsView::Setting rows[] = {{"Balls", "3", false}, {"Difficulty", "hard", true}};
    v.build(rig.parent, "STAR HUNT", rows, 2, GameSettingsView::Stats{}, false, pressed, nullptr);
    run();
    lv_obj_t* defaults = v.built().object("defaults");
    TEST_ASSERT_NOT_NULL(defaults);
    TEST_ASSERT_FALSE(lv_obj_is_hidden(defaults));
    lv_obj_t* bulb = v.built().object("changed");
    TEST_ASSERT_FALSE(lv_obj_is_hidden(bulb));
    tap(defaults);
    TEST_ASSERT_EQUAL_INT32(GameSettingsView::DEFAULTS, last.action);
    v.show(1, "normal", false);
    TEST_ASSERT_TRUE(lv_obj_is_hidden(bulb));
    TEST_ASSERT_TRUE(lv_obj_is_hidden(defaults));
}

// A press of both flipper buttons held HOLD_MS.
static void flipperHold() {
    flipperUs += 1000000;
    const uint32_t holdUs = (FlipperFocus::HOLD_MS + 1) * 1000;
    TEST_ASSERT_FALSE(flippers.press(FlipperFocus::RIGHT, true, flipperUs));
    TEST_ASSERT_FALSE(flippers.press(FlipperFocus::LEFT, true, flipperUs + 1000));
    run();
    flippers.update(flipperUs + holdUs);
    run();
    TEST_ASSERT_FALSE(flippers.press(FlipperFocus::RIGHT, false, flipperUs + holdUs + 1000));
    TEST_ASSERT_FALSE(flippers.press(FlipperFocus::LEFT, false, flipperUs + holdUs + 2000));
    flippers.settle();
    run();
}

// flipper-hold: in the game choice a hold of both flipper buttons moves the focus from the ring
// onto the buttons below it without pressing Play, the flipper buttons then step between those
// buttons and a press of both presses one, and a further hold leads back to the ring. Each of the
// buttons carries the focus's ring outside its rim, where the ring shows on a gold button.
void testFlipperHold() {
    Rig rig;
    GamesView v;
    GamesView::Game games[] = {gameCard("CLASSIC", 1352330), gameCard("SPACE RUN", 845200)};
    games[0].setup = true;
    v.build(rig.parent, games, 2, 0, false, false, pressed, nullptr);
    run();
    lv_obj_t* play = v.built().object("play");
    lv_obj_t* rules = v.built().object("rules");
    flipperStart();
    presses = 0;
    flipperHold();
    TEST_ASSERT_EQUAL_UINT32(0, presses);
    TEST_ASSERT_EQUAL_PTR(rules, flipperFocused(play));
    TEST_ASSERT_GREATER_THAN_INT32(0, lv_obj_get_style_outline_pad(rules, LV_PART_MAIN));
    // The buttons stand from left to right: the setup, Play and the info button.
    flipperTap(FlipperFocus::LEFT);
    TEST_ASSERT_EQUAL_PTR(play, flipperFocused(play));
    TEST_ASSERT_GREATER_THAN_INT32(0, lv_obj_get_style_outline_pad(play, LV_PART_MAIN));
    flipperTap(FlipperFocus::LEFT);
    lv_obj_t* setup = v.built().object("setup");
    TEST_ASSERT_EQUAL_PTR(setup, flipperFocused(play));
    TEST_ASSERT_GREATER_THAN_INT32(0, lv_obj_get_style_outline_pad(setup, LV_PART_MAIN));
    TEST_ASSERT_EQUAL_UINT8(0, v.shown());
    flipperBoth();
    TEST_ASSERT_EQUAL_INT32(GamesView::SETUP, last.action);
    flipperHold();
    TEST_ASSERT_EQUAL_PTR(play, flipperFocused(play));
    flipperTap(FlipperFocus::RIGHT);
    run(GamesView::SLIDE_MS + REFRESH_MS);
    TEST_ASSERT_EQUAL_UINT8(1, v.shown());
}

// flipper-hold-untaken: a hold of both flipper buttons on a control that takes no hold presses it
// at the release, as a press of both does.
void testFlipperHoldUntaken() {
    Rig rig;
    NameView v;
    v.build(rig.parent, NameFor{1, 1, 1288450, 1}, pressed, nullptr);
    run();
    flipperStart();
    // The first press shows the ring on a key.
    flipperTap(FlipperFocus::RIGHT);
    last = {};
    flipperHold();
    const int32_t held = last.action;
    TEST_ASSERT_TRUE(held >= 0);
    last = {};
    flipperBoth();
    TEST_ASSERT_EQUAL_INT32(held, last.action);
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(testScore);
    RUN_TEST(testPlace);
    RUN_TEST(testCaption);
    RUN_TEST(testNotice);
    RUN_TEST(testNoticeObjects);
    RUN_TEST(testNoticeScrolls);
    RUN_TEST(testStarved);
    RUN_TEST(testGone);
    RUN_TEST(testLayouts);
    RUN_TEST(testContracts);
    RUN_TEST(testSharedRoom);
    RUN_TEST(testReplace);
    RUN_TEST(testTemplates);
    RUN_TEST(testCardLayouts);
    RUN_TEST(testCardWait);
    RUN_TEST(testCardDirectories);
    RUN_TEST(testCardTemplates);
    RUN_TEST(testCardSlides);
    RUN_TEST(testPresses);
    RUN_TEST(testLaunchCard);
    RUN_TEST(testLaunchCardSetup);
    RUN_TEST(testCurtain);
    RUN_TEST(testGameOver);
    RUN_TEST(testGameOverTimes);
    RUN_TEST(testGames);
    RUN_TEST(testGamesLacking);
    RUN_TEST(testGamesSetup);
    RUN_TEST(testSetup);
    RUN_TEST(testScoreLists);
    RUN_TEST(testGamesPreview);
    RUN_TEST(testSettings);
    RUN_TEST(testGameSettings);
    RUN_TEST(testGameSettingsDefaults);
    RUN_TEST(testGameStats);
    RUN_TEST(testRuleCard);
    RUN_TEST(testRuleCardLists);
    RUN_TEST(testExtras);
    RUN_TEST(testLevels);
    RUN_TEST(testThreeLevels);
    RUN_TEST(testService);
    RUN_TEST(testSensors);
    RUN_TEST(testRecordSensor);
    RUN_TEST(testCalibrateTouch);
    RUN_TEST(testWarningLights);
    RUN_TEST(testWarnings);
    RUN_TEST(testStatus);
    RUN_TEST(testBalls);
    RUN_TEST(testBallsConfirm);
    RUN_TEST(testShake);
    RUN_TEST(testToast);
    RUN_TEST(testChooseName);
    RUN_TEST(testName);
    RUN_TEST(testFlipperGames);
    RUN_TEST(testFlipperHold);
    RUN_TEST(testFlipperHoldUntaken);
    RUN_TEST(testFlipperKeys);
    RUN_TEST(testFlipperLevels);
    RUN_TEST(testHighScores);
    RUN_TEST(testTestView);
    RUN_TEST(testTestItems);
    RUN_TEST(testTestMenu);
    return UNITY_END();
}
