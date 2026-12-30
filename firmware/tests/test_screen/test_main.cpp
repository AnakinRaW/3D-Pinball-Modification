// Tests on the computer the screen component: LVGL with a fake display driver, pictures from a fake
// card in memory, and the picture memory.
//
//   widen    every rectangle the driver gets spans whole rows and covers the change
//   slides   the slide of the highest priority shows, the later of equal priorities, a mode gets
//            its slide again, only the slide that shows takes a touch, and the next slide shows
//            once the top one is removed
//   memory   a frame gets the room a full-screen picture gave back, and a full memory fails a load
//   reset    a switch of games deletes the game's objects and slides and releases its pictures,
//            and the memory empties once the reads of a picture and a frame have landed
//   restart  the display restarts, nothing goes out meanwhile, and the whole screen goes out once
//            the display is back
//   covered  LVGL leaves out an object that another object covers, when the whole screen changes
//   gestures a touch on a control goes to the control, any other touch becomes a tap or a hold
//   hide-overlay  a hidden overlay keeps its objects, shows their changes once shown again, and a
//            new game starts with the overlay shown
//   host-layer  the host's objects lie in front of the overlay and of a message box, take the touch
//            there, give way once hidden and outlast a game switch
//   release-off  a button let go off its area gives no click, one let go on it gives one
//   swipe    a touch at the right edge moved to the left is the host's swipe and reaches no one
//            else, while a tap, a hold or another move there goes on as anywhere else
//   picture-covers  LVGL draws nothing behind a picture that holds no opacity, and draws what lies
//            in front of it
//   warnings a warning reaches the observers of the screen's warning subject with the next
//            render(), once
//   bad-pictures  a missing picture, a file that holds no picture and a short picture each fail
//            their load and write a warning with their path
//   flipper-move, -both, -repeat  a flipper press moves the focus in reading order, a press of
//            both presses the focused control, and a held button moves it again
//   flipper-ring, -reach, -scroll  the focused control shows the ring until a touch, only a control
//            a touch reaches takes the focus, and a list scrolls its focused control into sight
//   flipper-game, -step, -preferred  a press no control takes reaches the game, a control hears of
//            a step and can keep the focus, and a preferred control takes the first press
//
// Run: pio test -e computer, which runs in CI as well.

#include "components/controls.h"
#include "components/file-system.h"
#include "components/screen.h"
#include "components/sounds.h"
#include "components/video-player.h"
#include "drivers/touch.h"
#include "host/file-system-access.h"
#include "host/screen-access.h"
#include "host/video-player-access.h"
#include "io/psram.h"
#include <initializer_list>
#include "logging/logger.h"
#include "logging/warning-list.h"
#include <map>
#include <memory>
#include <vector>
#include <string>
#include <unity.h>

constexpr uint16_t W = Display::WIDTH;
constexpr uint16_t H = Display::HEIGHT;
constexpr uint32_t REFRESH_MS = 40;   // longer than LVGL's refresh period
constexpr char GAME[] = "a";
constexpr uint8_t MAGIC = 0x19;   // LV_IMAGE_HEADER_MAGIC
constexpr uint32_t FULL_BYTES = uint32_t(W) * H * 2;
constexpr size_t HEADER_BYTES = 12;   // LVGL's image header

// A card in memory. Each file is a string, each slot names the file it holds.
struct FakeCard : CardFiles {
    std::map<std::string, std::string> files;
    std::string slotPath[SLOTS];

    bool mount() override { return true; }
    bool remount() override { return true; }
    uint32_t failedTransfers() const override { return 0; }
    uint32_t errorCode() const override { return 0; }
    bool open(uint8_t slot, const char* path, bool) override {
        if (files.count(path) == 0) {
            return false;
        }
        slotPath[slot] = path;
        return true;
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

// The service with the storage task played by the test.
struct TestService : StorageService {
    explicit TestService(FakeCard& card) : StorageService(card) {}
    ~TestService() = default;

    void serveAll() {
        while (serveNext()) {
        }
    }
};

static FakeCard card;
static TestService service(card);
static FileSystem files(service);
static Display display;
static Screen screen(display);
static AudioDriver audio;
static Sounds sounds(audio, files);
static VideoPlayer player(screen, files, sounds);

// What the host's takeGesture() gives.
using Taken = ScreenAccess::Gesture;

// What the host's edge() gives.
using EdgeSeen = ScreenAccess::Edge;

static void put16(std::string& s, uint16_t v) {
    s.push_back(char(v & 0xFF));
    s.push_back(char(v >> 8));
}

// A log file whose writes end at once.
struct LogFile : AppendFile {
    std::string content;
    AppendStatus state = AppendStatus::IDLE;

    void write(uint32_t at, const uint8_t* data, size_t n) override {
        content.resize(at);
        content.append(reinterpret_cast<const char*>(data), n);
        state = AppendStatus::SUCCEEDED;
    }

    void rewrite(const uint8_t* data, size_t n) override {
        content.clear();
        write(0, data, n);
    }

    AppendStatus status() const override { return state; }
};

// The firmware's log, begun once, which logWarning() writes to.
static LogFile logA;
static LogFile logB;
static uint8_t logBuffer[16384];
static Logger logger(logA, logB, logBuffer, sizeof(logBuffer));

// Gets whether the log holds a line.
static bool logged(const char* line) {
    logger.flush();
    logger.update();
    logger.update();
    return logA.content.find(line) != std::string::npos;
}

// Gets a picture file of one color, opaque or with an opacity byte for each pixel.
static std::string pictureFile(uint16_t width, uint16_t height, uint16_t color, bool opaque) {
    std::string f;
    f.push_back(char(MAGIC));
    f.push_back(char(opaque ? LV_COLOR_FORMAT_RGB565_SWAPPED : LV_COLOR_FORMAT_RGB565A8));
    put16(f, 0);
    put16(f, width);
    put16(f, height);
    put16(f, uint16_t(width * 2));
    put16(f, 0);
    for (uint32_t i = 0; i < uint32_t(width) * height; ++i) {
        if (opaque) {
            f.push_back(char(color >> 8));
            f.push_back(char(color & 0xFF));
        } else {
            put16(f, color);
        }
    }
    if (!opaque) {
        f.append(size_t(width) * height, char(0xFF));
    }
    return f;
}

// Lets the storage task and the main loop run until every read has landed.
static void settle() {
    for (int i = 0; i < 4; ++i) {
        service.serveAll();
        screen.render();
    }
}

// Lets LVGL's refresh come due and runs the screen.
static void refresh() {
    fakeMillis += REFRESH_MS;
    GPT2_CNT = GPT2_CNT + REFRESH_MS * 1000;
    screen.render();
}

static lv_obj_t* box(lv_obj_t* parent, int32_t x, int32_t y, int32_t w, int32_t h) {
    lv_obj_t* o = lv_obj_create(parent);
    lv_obj_remove_style_all(o);
    lv_obj_set_style_bg_color(o, lv_color_white(), 0);
    lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
    lv_obj_set_pos(o, x, y);
    lv_obj_set_size(o, w, h);
    return o;
}

void setUp() {
    static bool begun = false;
    if (!begun) {
        begun = true;
        service.mount();
        FileSystemAccess::use(files, GAME);
        audio.begin();
        sounds.begin();
        screen.begin();
        player.begin();
    }
    VideoPlayerAccess::reset(player);
    ScreenAccess::reset(screen);
    settle();
    refresh();
    display.rects.clear();
    display.hold = false;
    display.panelBack = true;
}

void tearDown() {}

static void testWiden() {
    const Layer layer = {1, 10};
    lv_obj_t* s = screen.slide(layer);
    refresh();
    display.rects.clear();
    for (int32_t x = 0; x < W; x += 37) {
        const int32_t y = 3 + x / 8;
        lv_obj_t* o = box(s, x, y, 1 + x % 7, 5);
        refresh();
        TEST_ASSERT_EQUAL_UINT32(1, display.rects.size());
        const Display::Rect r = display.rects[0];
        TEST_ASSERT_EQUAL_UINT16(0, r.x);
        TEST_ASSERT_EQUAL_UINT16(W, r.width);
        TEST_ASSERT_TRUE(r.y <= y);
        TEST_ASSERT_TRUE(r.y + r.height >= y + 5);
        TEST_ASSERT_EQUAL_HEX16(0xFFFF, display.pixel(uint16_t(x), uint16_t(y)));
        display.rects.clear();
        lv_obj_delete(o);
        refresh();
        TEST_ASSERT_EQUAL_HEX16(0x0000, display.pixel(uint16_t(x), uint16_t(y)));
        display.rects.clear();
    }
    // Two changes far apart in one refresh reach the driver as one rectangle from the first
    // changed row to the last.
    box(s, 0, 10, 16, 4);
    box(s, 300, 200, 20, 4);
    refresh();
    TEST_ASSERT_EQUAL_UINT32(1, display.rects.size());
    TEST_ASSERT_TRUE(display.rects[0].y <= 10);
    TEST_ASSERT_TRUE(display.rects[0].y + display.rects[0].height >= 204);
    TEST_ASSERT_EQUAL_UINT32(0, display.refused);
    screen.remove(layer);
}

static void testSlides() {
    const Layer low = {1, 10};
    const Layer middle = {2, 50};
    const Layer middleLater = {3, 50};
    lv_obj_t* a = screen.slide(low);
    lv_obj_t* b = screen.slide(middle);
    lv_obj_t* c = screen.slide(middleLater);
    TEST_ASSERT_NOT_NULL(a);
    TEST_ASSERT_TRUE(a != b && b != c);
    TEST_ASSERT_EQUAL_PTR(c, ScreenAccess::top(screen));
    TEST_ASSERT_TRUE(lv_obj_is_hidden(a));
    TEST_ASSERT_TRUE(lv_obj_is_hidden(b));
    TEST_ASSERT_FALSE(lv_obj_is_hidden(c));
    TEST_ASSERT_EQUAL_PTR(b, screen.slide(middle));
    TEST_ASSERT_EQUAL_PTR(c, ScreenAccess::top(screen));

    // A button at the same place on each slide: LVGL finds only the one of the slide that shows.
    lv_obj_t* buttons[3];
    lv_obj_t* slides[3] = {a, b, c};
    for (int i = 0; i < 3; ++i) {
        buttons[i] = lv_button_create(slides[i]);
        lv_obj_set_pos(buttons[i], 100, 100);
        lv_obj_set_size(buttons[i], 50, 30);
    }
    lv_obj_update_layout(lv_screen_active());
    lv_point_t p = {120, 110};
    TEST_ASSERT_EQUAL_PTR(buttons[2], lv_indev_search_obj(lv_screen_active(), &p));

    screen.remove(middleLater);
    TEST_ASSERT_EQUAL_PTR(b, ScreenAccess::top(screen));
    TEST_ASSERT_FALSE(lv_obj_is_hidden(b));
    TEST_ASSERT_TRUE(lv_obj_is_hidden(a));
    TEST_ASSERT_EQUAL_PTR(buttons[1], lv_indev_search_obj(lv_screen_active(), &p));
    screen.remove(middle);
    TEST_ASSERT_EQUAL_PTR(a, ScreenAccess::top(screen));
    TEST_ASSERT_EQUAL_PTR(buttons[0], lv_indev_search_obj(lv_screen_active(), &p));
    screen.remove(low);
    TEST_ASSERT_NULL(ScreenAccess::top(screen));
    TEST_ASSERT_NULL(lv_indev_search_obj(lv_screen_active(), &p));

    // An animation on each of two slides, and one started on the covered slide: only the slide
    // that shows moves, and the covered one goes on where it stood once it shows.
    lv_obj_t* under = screen.slide(low);
    lv_obj_t* over = screen.slide(middle);
    lv_obj_t* moving[3] = {box(under, 0, 0, 10, 10), box(over, 0, 0, 10, 10),
                           box(under, 0, 50, 10, 10)};
    static int deletedCalls = 0;
    deletedCalls = 0;
    for (int i = 0; i < 3; ++i) {
        lv_anim_t a;
        lv_anim_init(&a);
        lv_anim_set_var(&a, moving[i]);
        lv_anim_set_values(&a, 0, 200);
        lv_anim_set_duration(&a, 2000);
        lv_anim_set_exec_cb(&a,
                            [](void* o, int32_t v) { lv_obj_set_x(static_cast<lv_obj_t*>(o), v); });
        lv_anim_set_deleted_cb(&a, [](lv_anim_t*) { ++deletedCalls; });
        TEST_ASSERT_NOT_NULL(screen.animate(a));
        if (i == 0) {
            refresh();
        }
    }
    for (int i = 0; i < 10; ++i) {
        refresh();
    }
    const int32_t underStood = lv_obj_get_x(moving[0]);
    TEST_ASSERT_TRUE(lv_obj_get_x(moving[1]) > 0);
    for (int i = 0; i < 10; ++i) {
        refresh();
    }
    TEST_ASSERT_EQUAL_INT32(underStood, lv_obj_get_x(moving[0]));
    TEST_ASSERT_EQUAL_INT32(0, lv_obj_get_x(moving[2]));
    screen.remove(middle);
    TEST_ASSERT_EQUAL_INT(1, deletedCalls);
    refresh();
    refresh();
    TEST_ASSERT_TRUE(lv_obj_get_x(moving[0]) > underStood);
    TEST_ASSERT_TRUE(lv_obj_get_x(moving[2]) > 0);
    // The animations end, and the functions their starter named run.
    for (int i = 0; i < 80; ++i) {
        refresh();
    }
    TEST_ASSERT_EQUAL_INT(3, deletedCalls);
    TEST_ASSERT_EQUAL_INT32(200, lv_obj_get_x(moving[0]));
    screen.remove(low);

    // A ninth mode gets no slide.
    for (uint8_t k = 1; k <= Screen::SLIDES; ++k) {
        TEST_ASSERT_NOT_NULL(screen.slide({k, k}));
    }
    TEST_ASSERT_NULL(screen.slide({Screen::SLIDES + 1, 1}));
}

static void testMemory() {
    card.files["/games/a/full.img"] = pictureFile(W, H, 0xF800, true);
    card.files["/games/a/small.img"] = pictureFile(40, 30, 0x07E0, true);
    // A picture stays in the screen's list for good, as a game's pictures live as long as the
    // firmware.
    static Picture full(screen);
    static Picture small1(screen);
    static Picture small2(screen);
    full.load(files.open("full.img"));
    small1.load(files.open("small.img"));
    small2.load(files.open("small.img"));
    TEST_ASSERT_TRUE(full.loading());
    settle();
    TEST_ASSERT_FALSE(full.loading());
    TEST_ASSERT_FALSE(full.failed());
    TEST_ASSERT_FALSE(small1.failed());
    TEST_ASSERT_FALSE(small2.failed());

    // The frame lands where the full-screen picture lay.
    PictureMemory& memory = ScreenAccess::pictures(screen);
    lv_obj_t* shown = full.show(screen.background());
    const auto* dsc = static_cast<const lv_image_dsc_t*>(lv_image_get_src(shown));
    TEST_ASSERT_NOT_NULL(dsc);
    const uint8_t* fullRoom = dsc->data - HEADER_BYTES;
    full.release();
    uint8_t* frame = memory.take(FULL_BYTES, true);
    TEST_ASSERT_TRUE(frame >= fullRoom);
    TEST_ASSERT_TRUE(frame < fullRoom + HEADER_BYTES + PictureMemory::ALIGN_BYTES);
    TEST_ASSERT_EQUAL_UINT32(0, reinterpret_cast<uintptr_t>(frame) % PictureMemory::ALIGN_BYTES);

    // Load full-screen pictures until the memory is full. Each takes its header and pixels,
    // rounded up to 32 bytes, beside the two small pictures and the frame.
    const size_t pictureRoom = (HEADER_BYTES + FULL_BYTES + 31) / 32 * 32;
    const size_t smallRoom = (HEADER_BYTES + 40 * 30 * 2 + 31) / 32 * 32;
    const size_t total = io::fakePsramBytes / 32 * 32 - 32;
    const size_t fitting = (total - 2 * smallRoom - FULL_BYTES) / pictureRoom;
    static std::vector<std::unique_ptr<Picture>> more;
    bool refused = false;
    while (!refused && more.size() < 64) {
        more.push_back(std::make_unique<Picture>(screen));
        more.back()->load(files.open("full.img"));
        settle();
        refused = more.back()->failed();
    }
    TEST_ASSERT_TRUE(refused);
    TEST_ASSERT_TRUE(more.size() - 1 >= fitting && more.size() - 1 <= fitting + 1);
    memory.give(frame);
    VideoPlayerAccess::reset(player);
    ScreenAccess::reset(screen);
    settle();
    TEST_ASSERT_TRUE(ScreenAccess::settled(screen));
}

static void testReset() {
    card.files["/games/a/full.img"] = pictureFile(W, H, 0x001F, true);
    std::string movie(size_t(FULL_BYTES) * 3, '\0');
    card.files["/games/a/video/m.rgb"] = movie;
    lv_obj_t* s = screen.slide({1, 10});
    lv_obj_t* back = box(screen.background(), 0, 0, 10, 10);
    static Picture p(screen);
    p.load(files.open("full.img"));
    lv_obj_t* image = p.show(s);
    settle();
    TEST_ASSERT_TRUE(lv_obj_is_valid(image));
    p.load(files.open("full.img"));
    service.serveAll();
    screen.render();
    // The pixels' read is on its way now, and the video's first read as well.
    lv_obj_t* viewport = lv_obj_create(s);
    lv_obj_remove_style_all(viewport);
    lv_obj_set_size(viewport, W, H);
    TEST_ASSERT_TRUE(player.play(viewport, "m", false, false));
    TEST_ASSERT_TRUE(p.loading());

    VideoPlayerAccess::reset(player);
    ScreenAccess::reset(screen);
    TEST_ASSERT_FALSE(lv_obj_is_valid(s));
    TEST_ASSERT_FALSE(lv_obj_is_valid(back));
    TEST_ASSERT_NULL(ScreenAccess::top(screen));
    TEST_ASSERT_FALSE(player.playing(viewport));
    TEST_ASSERT_FALSE(ScreenAccess::settled(screen));
    settle();
    TEST_ASSERT_TRUE(ScreenAccess::settled(screen));
    TEST_ASSERT_FALSE(p.loading());
}

static void testRestart() {
    const Layer layer = {1, 10};
    lv_obj_t* s = screen.slide(layer);
    box(s, 40, 50, 20, 20);
    refresh();
    display.rects.clear();
    const uint32_t before = display.restarts;
    const uint32_t refusedBefore = display.refused;
    ScreenAccess::restart(screen);
    TEST_ASSERT_EQUAL_UINT32(before + 1, display.restarts);

    // LVGL rests while the display restarts, so a change meanwhile reaches no rectangle.
    box(s, 200, 100, 20, 20);
    refresh();
    refresh();
    TEST_ASSERT_EQUAL_UINT32(0, display.rects.size());

    // The first refresh after the display is back sends every row, with the change in it.
    display.panelBack = true;
    refresh();
    TEST_ASSERT_EQUAL_UINT32(1, display.rects.size());
    const Display::Rect r = display.rects[0];
    TEST_ASSERT_EQUAL_UINT16(0, r.x);
    TEST_ASSERT_EQUAL_UINT16(0, r.y);
    TEST_ASSERT_EQUAL_UINT16(W, r.width);
    TEST_ASSERT_EQUAL_UINT16(H, r.height);
    TEST_ASSERT_EQUAL_HEX16(0xFFFF, display.pixel(45, 55));
    TEST_ASSERT_EQUAL_HEX16(0xFFFF, display.pixel(205, 105));
    TEST_ASSERT_EQUAL_HEX16(0x0000, display.pixel(0, 0));

    // The whole screen goes out once: a refresh without a change sends nothing.
    display.rects.clear();
    refresh();
    TEST_ASSERT_EQUAL_UINT32(0, display.rects.size());
    TEST_ASSERT_EQUAL_UINT32(refusedBefore, display.refused);
    screen.remove(layer);
}

static uint32_t draws = 0;

static void countDraw(lv_event_t*) {
    ++draws;
}

static void testCovered() {
    const Layer layer = {1, 10};
    lv_obj_t* below = box(screen.background(), 0, 0, W, H);
    lv_obj_add_event_cb(below, countDraw, LV_EVENT_DRAW_MAIN, nullptr);
    refresh();
    TEST_ASSERT_GREATER_THAN_UINT32(0, draws);

    // An object that fills the screen on a slide covers the background's object.
    lv_obj_t* above = box(screen.slide(layer), 0, 0, W, H);
    lv_obj_set_style_bg_color(above, lv_color_black(), 0);
    refresh();
    draws = 0;
    display.rects.clear();
    lv_obj_invalidate(above);
    refresh();
    TEST_ASSERT_EQUAL_UINT32(1, display.rects.size());
    TEST_ASSERT_EQUAL_UINT32(0, draws);
    TEST_ASSERT_EQUAL_HEX16(0x0000, display.pixel(10, 10));

    // Without the slide the background's object shows again and is drawn.
    screen.remove(layer);
    refresh();
    TEST_ASSERT_GREATER_THAN_UINT32(0, draws);
    TEST_ASSERT_EQUAL_HEX16(0xFFFF, display.pixel(10, 10));
    lv_obj_delete(below);
}

static void testPictureCovers() {
    card.files["/games/a/opaque.img"] = pictureFile(W, H, 0xF800, true);
    card.files["/games/a/clear.img"] = pictureFile(W, H, 0x07E0, false);
    lv_obj_t* below = box(screen.background(), 0, 0, W, H);
    lv_obj_add_event_cb(below, countDraw, LV_EVENT_DRAW_MAIN, nullptr);
    lv_obj_t* s = screen.slide({1, 10});
    static Picture opaque(screen);
    static Picture clear(screen);

    // The image gets its pixels once the picture has loaded. An object lies in front of it.
    opaque.load(files.open("opaque.img"));
    lv_obj_t* early = opaque.show(s);
    box(s, 10, 10, 20, 20);
    settle();
    refresh();
    draws = 0;
    lv_obj_invalidate(early);
    refresh();
    TEST_ASSERT_EQUAL_UINT32(0, draws);
    TEST_ASSERT_EQUAL_HEX16(0xF800, display.pixel(100, 100));
    TEST_ASSERT_EQUAL_HEX16(0xFFFF, display.pixel(15, 15));

    // An image of the loaded picture covers as well.
    lv_obj_delete(early);
    lv_obj_t* late = opaque.show(s);
    refresh();
    draws = 0;
    lv_obj_invalidate(late);
    refresh();
    TEST_ASSERT_EQUAL_UINT32(0, draws);
    TEST_ASSERT_EQUAL_HEX16(0xF800, display.pixel(100, 100));

    // A picture with opacity leaves what lies behind it drawn.
    opaque.release();
    clear.load(files.open("clear.img"));
    lv_obj_t* through = clear.show(s);
    settle();
    refresh();
    draws = 0;
    lv_obj_invalidate(through);
    refresh();
    TEST_ASSERT_GREATER_THAN_UINT32(0, draws);
    TEST_ASSERT_EQUAL_HEX16(0x07E0, display.pixel(100, 100));
}

static uint32_t touchBaseMs = 0;   // the clock when the test started, which the touches count from

// Gets a touch event at a time in milliseconds from touchBaseMs.
static DriverEvent touchAt(DriverEventType type, uint32_t ms, uint16_t x, uint16_t y) {
    const uint32_t packed = uint32_t(x) | uint32_t(y) << 16;
    return {(touchBaseMs + ms) * 1000, type, 0, packed};
}

// Hands a touch's events to the screen and counts the taps and holds it made.
static void feed(std::initializer_list<DriverEvent> touch, uint32_t& taps, uint32_t& holds) {
    for (const DriverEvent& e : touch) {
        // LVGL takes its times from the clock, which follows the events.
        fakeMillis = e.time / 1000;
        PinballEvents out;
        TEST_ASSERT_TRUE(screen.translate(e, out));
        for (uint8_t i = 0; i < out.count; ++i) {
            const TouchPoint at = payload<EventType::SCREEN_TAPPED>(out.events[i]);
            TEST_ASSERT_EQUAL_UINT16(touch.begin()->payload & 0xFFFF, at.x);
            TEST_ASSERT_EQUAL_UINT16(touch.begin()->payload >> 16, at.y);
            taps += out.events[i].type == EventType::SCREEN_TAPPED ? 1 : 0;
            holds += out.events[i].type == EventType::SCREEN_HELD ? 1 : 0;
        }
    }
}

static uint32_t clicks = 0;
static uint32_t longPresses = 0;

static void countClick(lv_event_t*) {
    ++clicks;
}

static void countLongPress(lv_event_t*) {
    ++longPresses;
}

static void testGestures() {
    using T = DriverEventType;
    const uint32_t tapMs = Screen::TAP_MS;
    const uint16_t slop = Touch::SLOP_PX;
    uint32_t taps = 0;
    uint32_t holds = 0;
    TouchPoint at = {};
    touchBaseMs = fakeMillis;
    // Another driver's event goes on to the next component.
    PinballEvents out;
    TEST_ASSERT_FALSE(screen.translate({0, T::SOUND_ENDED, 0, 1}, out));

    // A short touch on no object is a tap, also when the finger moves a little.
    feed({touchAt(T::TOUCH_DOWN, 1000, 100, 100), touchAt(T::TOUCH_UP, 1000 + tapMs, 105, 96)},
         taps, holds);
    TEST_ASSERT_EQUAL_UINT32(1, taps);
    TEST_ASSERT_TRUE(ScreenAccess::takeGesture(screen, at) == Taken::TAP);
    TEST_ASSERT_EQUAL_UINT16(100, at.x);
    TEST_ASSERT_EQUAL_UINT16(100, at.y);
    TEST_ASSERT_TRUE(ScreenAccess::takeGesture(screen, at) == Taken::NONE);

    // A touch too long, one that moves away and comes back, and one that ends too far away make
    // no tap.
    feed({touchAt(T::TOUCH_DOWN, 2000, 100, 100), touchAt(T::TOUCH_UP, 2001 + tapMs, 100, 100)},
         taps, holds);
    feed({touchAt(T::TOUCH_DOWN, 3000, 100, 100), touchAt(T::TOUCH_MOVED, 3050, 100 + slop, 100),
          touchAt(T::TOUCH_MOVED, 3100, 100, 100), touchAt(T::TOUCH_UP, 3150, 100, 100)},
         taps, holds);
    feed({touchAt(T::TOUCH_DOWN, 4000, 100, 100), touchAt(T::TOUCH_UP, 4100, 100, 100 + slop)},
         taps, holds);
    TEST_ASSERT_EQUAL_UINT32(1, taps);
    TEST_ASSERT_EQUAL_UINT32(0, holds);
    TEST_ASSERT_TRUE(ScreenAccess::takeGesture(screen, at) == Taken::NONE);

    // A resting finger is a hold, and it makes no tap when it leaves.
    feed({touchAt(T::TOUCH_DOWN, 5000, 50, 60), touchAt(T::TOUCH_HELD, 6000, 52, 60),
          touchAt(T::TOUCH_UP, 6100, 52, 60)},
         taps, holds);
    TEST_ASSERT_EQUAL_UINT32(1, holds);
    TEST_ASSERT_EQUAL_UINT32(1, taps);
    TEST_ASSERT_TRUE(ScreenAccess::takeGesture(screen, at) == Taken::HOLD);
    TEST_ASSERT_EQUAL_UINT16(50, at.x);
    TEST_ASSERT_EQUAL_UINT16(60, at.y);

    // A touch on a button goes to the button, short or long, and makes no gesture.
    lv_obj_t* button = box(screen.slide({1, 10}), 200, 100, 60, 40);
    lv_obj_set_clickable(button, true);
    lv_obj_add_event_cb(button, countClick, LV_EVENT_CLICKED, nullptr);
    refresh();
    clicks = 0;
    feed({touchAt(T::TOUCH_DOWN, 7000, 220, 120), touchAt(T::TOUCH_UP, 7100, 222, 121)}, taps,
         holds);
    TEST_ASSERT_EQUAL_UINT32(1, clicks);
    feed({touchAt(T::TOUCH_DOWN, 8000, 220, 120), touchAt(T::TOUCH_HELD, 9000, 220, 120),
          touchAt(T::TOUCH_UP, 9100, 220, 120)},
         taps, holds);
    TEST_ASSERT_EQUAL_UINT32(1, taps);
    TEST_ASSERT_EQUAL_UINT32(1, holds);
    TEST_ASSERT_TRUE(ScreenAccess::takeGesture(screen, at) == Taken::NONE);

    // A finger that comes down beside the button and slides onto it presses nothing.
    clicks = 0;
    feed({touchAt(T::TOUCH_DOWN, 10000, 180, 120), touchAt(T::TOUCH_MOVED, 10050, 220, 120),
          touchAt(T::TOUCH_UP, 10100, 220, 120)},
         taps, holds);
    TEST_ASSERT_EQUAL_UINT32(0, clicks);
    TEST_ASSERT_EQUAL_UINT32(1, taps);

    // A modal message box takes every touch, also beside its box.
    lv_obj_t* modal = lv_msgbox_create(nullptr);
    refresh();
    feed({touchAt(T::TOUCH_DOWN, 11000, 5, 5), touchAt(T::TOUCH_UP, 11100, 5, 5)}, taps, holds);
    TEST_ASSERT_EQUAL_UINT32(1, taps);
    TEST_ASSERT_TRUE(ScreenAccess::takeGesture(screen, at) == Taken::NONE);
    lv_msgbox_close(modal);
    refresh();
    feed({touchAt(T::TOUCH_DOWN, 12000, 5, 5), touchAt(T::TOUCH_UP, 12100, 5, 5)}, taps, holds);
    TEST_ASSERT_EQUAL_UINT32(2, taps);

    // A finger that rests on the button gives it a long press. LVGL reads the finger between the
    // touch events while it rests.
    lv_obj_add_event_cb(button, countLongPress, LV_EVENT_LONG_PRESSED, nullptr);
    longPresses = 0;
    feed({touchAt(T::TOUCH_DOWN, 13000, 220, 120)}, taps, holds);
    for (int i = 0; i < 25; ++i) {
        refresh();
    }
    TEST_ASSERT_EQUAL_UINT32(1, longPresses);
    feed({touchAt(T::TOUCH_UP, 14100, 220, 120)}, taps, holds);
    TEST_ASSERT_EQUAL_UINT32(1, longPresses);

    // A button deleted under the finger takes nothing more. The finger leaves without a gesture,
    // and the next touches land as usual.
    clicks = 0;
    feed({touchAt(T::TOUCH_DOWN, 15000, 220, 120)}, taps, holds);
    VideoPlayerAccess::reset(player);
    ScreenAccess::reset(screen);
    feed({touchAt(T::TOUCH_UP, 15100, 220, 120)}, taps, holds);
    TEST_ASSERT_EQUAL_UINT32(0, clicks);
    TEST_ASSERT_EQUAL_UINT32(2, taps);
    feed({touchAt(T::TOUCH_DOWN, 16000, 220, 120), touchAt(T::TOUCH_UP, 16100, 220, 120)}, taps,
         holds);
    TEST_ASSERT_EQUAL_UINT32(3, taps);
    lv_obj_t* again = box(screen.slide({1, 10}), 200, 100, 60, 40);
    lv_obj_set_clickable(again, true);
    lv_obj_add_event_cb(again, countClick, LV_EVENT_CLICKED, nullptr);
    refresh();
    feed({touchAt(T::TOUCH_DOWN, 17000, 220, 120), touchAt(T::TOUCH_UP, 17100, 220, 120)}, taps,
         holds);
    TEST_ASSERT_EQUAL_UINT32(1, clicks);
    TEST_ASSERT_EQUAL_UINT32(3, taps);
}

// hold: a held slide on top stays hidden and takes no touch while the slide below shows, letting it
// go shows it again, and holding a mode without a slide changes nothing.
static void testHold() {
    const Layer low = {1, 10};
    const Layer high = {2, 50};
    lv_obj_t* under = screen.slide(low);
    lv_obj_t* over = screen.slide(high);
    lv_obj_t* buttons[2] = {lv_button_create(under), lv_button_create(over)};
    for (lv_obj_t* b : buttons) {
        lv_obj_set_pos(b, 100, 100);
        lv_obj_set_size(b, 50, 30);
    }
    screen.hold(high, true);
    lv_obj_update_layout(lv_screen_active());
    lv_point_t p = {120, 110};
    TEST_ASSERT_EQUAL_PTR(under, ScreenAccess::top(screen));
    TEST_ASSERT_TRUE(lv_obj_is_hidden(over));
    TEST_ASSERT_FALSE(lv_obj_is_hidden(under));
    TEST_ASSERT_EQUAL_PTR(buttons[0], lv_indev_search_obj(lv_screen_active(), &p));
    // A slide taken by a mode below the held one shows in its place as well.
    screen.hold(Layer{3, 20}, true);
    TEST_ASSERT_EQUAL_PTR(under, ScreenAccess::top(screen));
    screen.hold(high, false);
    lv_obj_update_layout(lv_screen_active());
    TEST_ASSERT_EQUAL_PTR(over, ScreenAccess::top(screen));
    TEST_ASSERT_FALSE(lv_obj_is_hidden(over));
    TEST_ASSERT_TRUE(lv_obj_is_hidden(under));
    TEST_ASSERT_EQUAL_PTR(buttons[1], lv_indev_search_obj(lv_screen_active(), &p));
    screen.hold(low, true);
    screen.hold(high, true);
    TEST_ASSERT_NULL(ScreenAccess::top(screen));
    TEST_ASSERT_TRUE(lv_obj_is_hidden(under));
    TEST_ASSERT_TRUE(lv_obj_is_hidden(over));
    screen.remove(high);
    screen.remove(low);
}

static void testHideOverlay() {
    // The overlay lies in front of a slide that covers the screen.
    lv_obj_t* cover = box(screen.slide({1, 10}), 0, 0, W, H);
    lv_obj_set_style_bg_color(cover, lv_color_black(), 0);
    lv_obj_set_clickable(cover, false);
    lv_obj_t* score = box(screen.overlay(), 10, 10, 40, 20);
    refresh();
    TEST_ASSERT_EQUAL_HEX16(0xFFFF, display.pixel(20, 20));

    screen.showOverlay(false);
    refresh();
    TEST_ASSERT_EQUAL_HEX16(0x0000, display.pixel(20, 20));
    lv_obj_set_style_bg_color(score, lv_color_make(0xFF, 0, 0), 0);
    refresh();
    TEST_ASSERT_EQUAL_HEX16(0x0000, display.pixel(20, 20));
    screen.showOverlay(true);
    refresh();
    TEST_ASSERT_EQUAL_HEX16(0xF800, display.pixel(20, 20));

    // A button on the hidden overlay takes no touch, which becomes a tap. Shown, it takes it.
    using T = DriverEventType;
    uint32_t taps = 0;
    uint32_t holds = 0;
    touchBaseMs = fakeMillis;
    lv_obj_set_clickable(score, true);
    lv_obj_add_event_cb(score, countClick, LV_EVENT_CLICKED, nullptr);
    clicks = 0;
    screen.showOverlay(false);
    refresh();
    feed({touchAt(T::TOUCH_DOWN, 100, 20, 20), touchAt(T::TOUCH_UP, 200, 20, 20)}, taps, holds);
    TEST_ASSERT_EQUAL_UINT32(0, clicks);
    TEST_ASSERT_EQUAL_UINT32(1, taps);
    screen.showOverlay(true);
    refresh();
    feed({touchAt(T::TOUCH_DOWN, 1000, 20, 20), touchAt(T::TOUCH_UP, 1100, 20, 20)}, taps, holds);
    TEST_ASSERT_EQUAL_UINT32(1, clicks);
    TEST_ASSERT_EQUAL_UINT32(1, taps);

    // A new game starts with the overlay shown and empty.
    screen.showOverlay(false);
    VideoPlayerAccess::reset(player);
    ScreenAccess::reset(screen);
    settle();
    TEST_ASSERT_FALSE(lv_obj_is_valid(score));
    TEST_ASSERT_EQUAL_UINT32(0, lv_obj_get_child_count(screen.overlay()));
    box(screen.overlay(), 10, 10, 40, 20);
    refresh();
    TEST_ASSERT_EQUAL_HEX16(0xFFFF, display.pixel(20, 20));
}

static uint32_t hostClicks = 0;

static void countHostClick(lv_event_t*) {
    ++hostClicks;
}

static void testHostLayer() {
    using T = DriverEventType;
    uint32_t taps = 0;
    uint32_t holds = 0;
    touchBaseMs = fakeMillis;
    // A white button on the overlay, and a red one of the host at the same place.
    lv_obj_t* game = box(screen.overlay(), 100, 100, 60, 40);
    lv_obj_set_clickable(game, true);
    lv_obj_add_event_cb(game, countClick, LV_EVENT_CLICKED, nullptr);
    lv_obj_t* menu = box(ScreenAccess::hostLayer(screen), 100, 100, 60, 40);
    lv_obj_set_style_bg_color(menu, lv_color_make(0xFF, 0, 0), 0);
    lv_obj_set_clickable(menu, true);
    lv_obj_add_event_cb(menu, countHostClick, LV_EVENT_CLICKED, nullptr);
    clicks = 0;
    hostClicks = 0;
    refresh();
    TEST_ASSERT_EQUAL_HEX16(0xF800, display.pixel(120, 120));
    feed({touchAt(T::TOUCH_DOWN, 100, 120, 120), touchAt(T::TOUCH_UP, 200, 120, 120)}, taps, holds);
    TEST_ASSERT_EQUAL_UINT32(1, hostClicks);
    TEST_ASSERT_EQUAL_UINT32(0, clicks);

    // Hidden, the host's layer gives way to the overlay.
    ScreenAccess::showHost(screen, false);
    refresh();
    TEST_ASSERT_EQUAL_HEX16(0xFFFF, display.pixel(120, 120));
    feed({touchAt(T::TOUCH_DOWN, 1000, 120, 120), touchAt(T::TOUCH_UP, 1100, 120, 120)}, taps,
         holds);
    TEST_ASSERT_EQUAL_UINT32(1, hostClicks);
    TEST_ASSERT_EQUAL_UINT32(1, clicks);

    // The host's layer lies in front of a modal message box as well.
    ScreenAccess::showHost(screen, true);
    lv_obj_t* modal = lv_msgbox_create(nullptr);
    refresh();
    TEST_ASSERT_EQUAL_HEX16(0xF800, display.pixel(120, 120));
    feed({touchAt(T::TOUCH_DOWN, 2000, 120, 120), touchAt(T::TOUCH_UP, 2100, 120, 120)}, taps,
         holds);
    TEST_ASSERT_EQUAL_UINT32(2, hostClicks);
    lv_msgbox_close(modal);
    refresh();
    TEST_ASSERT_EQUAL_UINT32(0, taps);

    // A game switch leaves the host's objects in place.
    VideoPlayerAccess::reset(player);
    ScreenAccess::reset(screen);
    settle();
    TEST_ASSERT_FALSE(lv_obj_is_valid(game));
    TEST_ASSERT_TRUE(lv_obj_is_valid(menu));
    lv_obj_delete(menu);
}

// release-off: a button pressed and let go off its area gives no click, and one let go on it, also
// after the finger slid off and back, gives one.
static void testReleaseOff() {
    using T = DriverEventType;
    uint32_t taps = 0;
    uint32_t holds = 0;
    touchBaseMs = fakeMillis;
    lv_obj_t* button = box(screen.overlay(), 100, 100, 60, 40);
    lv_obj_set_clickable(button, true);
    lv_obj_add_event_cb(button, countClick, LV_EVENT_CLICKED, nullptr);
    clicks = 0;
    refresh();
    feed({touchAt(T::TOUCH_DOWN, 100, 120, 120), touchAt(T::TOUCH_MOVED, 150, 250, 120),
          touchAt(T::TOUCH_UP, 200, 250, 120)},
         taps, holds);
    TEST_ASSERT_EQUAL_UINT32(0, clicks);
    feed({touchAt(T::TOUCH_DOWN, 1000, 120, 120), touchAt(T::TOUCH_MOVED, 1050, 250, 120),
          touchAt(T::TOUCH_MOVED, 1100, 130, 120), touchAt(T::TOUCH_UP, 1150, 130, 120)},
         taps, holds);
    TEST_ASSERT_EQUAL_UINT32(1, clicks);
    lv_obj_delete(button);
}

static uint32_t presses = 0;

static void countPressed(lv_event_t*) {
    ++presses;
}

// Hands one touch event to the screen and gets the edge's state after it.
static EdgeSeen edgeAfter(const DriverEvent& e, uint32_t& taps, uint32_t& holds, uint16_t& x) {
    fakeMillis = e.time / 1000;
    PinballEvents out;
    TEST_ASSERT_TRUE(screen.translate(e, out));
    for (uint8_t i = 0; i < out.count; ++i) {
        taps += out.events[i].type == EventType::SCREEN_TAPPED ? 1 : 0;
        holds += out.events[i].type == EventType::SCREEN_HELD ? 1 : 0;
    }
    return ScreenAccess::edge(screen, x);
}

static void testSwipe() {
    using T = DriverEventType;
    const uint16_t edge = W - Screen::EDGE_PX;
    const uint16_t slop = Touch::SLOP_PX;
    uint32_t taps = 0;
    uint32_t holds = 0;
    uint16_t x = 0;
    TouchPoint at = {};
    touchBaseMs = fakeMillis;
    // A button of the game lies at the edge.
    lv_obj_t* button = box(screen.slide({1, 10}), edge, 100, Screen::EDGE_PX, 40);
    lv_obj_set_clickable(button, true);
    lv_obj_add_event_cb(button, countClick, LV_EVENT_CLICKED, nullptr);
    lv_obj_add_event_cb(button, countPressed, LV_EVENT_PRESSED, nullptr);
    refresh();
    clicks = 0;
    presses = 0;
    // An earlier test's gesture leaves.
    ScreenAccess::takeGesture(screen, at);

    // A swipe from the edge: the host follows the finger, and the button and the game get nothing.
    TEST_ASSERT_TRUE(edgeAfter(touchAt(T::TOUCH_DOWN, 100, W - 4, 110), taps, holds, x) ==
                     EdgeSeen::TOUCHED);
    TEST_ASSERT_EQUAL_UINT16(W - 4, x);
    TEST_ASSERT_TRUE(edgeAfter(touchAt(T::TOUCH_MOVED, 150, W - 4 - slop, 112), taps, holds, x) ==
                     EdgeSeen::SWIPING);
    TEST_ASSERT_EQUAL_UINT16(W - 4 - slop, x);
    TEST_ASSERT_TRUE(edgeAfter(touchAt(T::TOUCH_MOVED, 200, 200, 115), taps, holds, x) ==
                     EdgeSeen::SWIPING);
    TEST_ASSERT_EQUAL_UINT16(200, x);
    TEST_ASSERT_TRUE(edgeAfter(touchAt(T::TOUCH_UP, 300, 190, 115), taps, holds, x) ==
                     EdgeSeen::LET_GO);
    TEST_ASSERT_EQUAL_UINT16(190, x);
    TEST_ASSERT_TRUE(ScreenAccess::edge(screen, x) == EdgeSeen::NONE);
    refresh();
    TEST_ASSERT_EQUAL_UINT32(0, presses);
    TEST_ASSERT_EQUAL_UINT32(0, clicks);
    TEST_ASSERT_EQUAL_UINT32(0, taps);
    TEST_ASSERT_TRUE(ScreenAccess::takeGesture(screen, at) == Taken::NONE);

    // A tap at the edge shows the edge while the finger lies there and reaches the game.
    TEST_ASSERT_TRUE(edgeAfter(touchAt(T::TOUCH_DOWN, 1000, W - 4, 20), taps, holds, x) ==
                     EdgeSeen::TOUCHED);
    TEST_ASSERT_TRUE(edgeAfter(touchAt(T::TOUCH_UP, 1100, W - 5, 21), taps, holds, x) ==
                     EdgeSeen::NONE);
    TEST_ASSERT_EQUAL_UINT32(1, taps);
    TEST_ASSERT_TRUE(ScreenAccess::takeGesture(screen, at) == Taken::TAP);
    TEST_ASSERT_EQUAL_UINT16(W - 4, at.x);

    // A resting finger at the edge is a hold for the game.
    edgeAfter(touchAt(T::TOUCH_DOWN, 2000, W - 4, 20), taps, holds, x);
    TEST_ASSERT_TRUE(edgeAfter(touchAt(T::TOUCH_HELD, 3000, W - 4, 20), taps, holds, x) ==
                     EdgeSeen::NONE);
    edgeAfter(touchAt(T::TOUCH_UP, 3100, W - 4, 20), taps, holds, x);
    TEST_ASSERT_EQUAL_UINT32(1, holds);
    TEST_ASSERT_EQUAL_UINT32(1, taps);

    // A finger that moves along the edge is no swipe and no tap.
    edgeAfter(touchAt(T::TOUCH_DOWN, 4000, W - 4, 20), taps, holds, x);
    TEST_ASSERT_TRUE(edgeAfter(touchAt(T::TOUCH_MOVED, 4050, W - 4, 20 + slop), taps, holds, x) ==
                     EdgeSeen::NONE);
    edgeAfter(touchAt(T::TOUCH_UP, 4100, W - 4, 20 + slop), taps, holds, x);
    TEST_ASSERT_EQUAL_UINT32(1, taps);

    // A tap on the button at the edge presses it once the finger leaves.
    edgeAfter(touchAt(T::TOUCH_DOWN, 5000, W - 4, 120), taps, holds, x);
    TEST_ASSERT_EQUAL_UINT32(0, clicks);
    TEST_ASSERT_TRUE(edgeAfter(touchAt(T::TOUCH_UP, 5100, W - 4, 120), taps, holds, x) ==
                     EdgeSeen::NONE);
    TEST_ASSERT_EQUAL_UINT32(1, clicks);
    TEST_ASSERT_EQUAL_UINT32(1, taps);

    // An object of the host's layer at the edge takes its touch, and no swipe starts there.
    lv_obj_t* menu = box(ScreenAccess::hostLayer(screen), edge, 0, Screen::EDGE_PX, H);
    lv_obj_set_clickable(menu, true);
    lv_obj_add_event_cb(menu, countHostClick, LV_EVENT_CLICKED, nullptr);
    refresh();
    hostClicks = 0;
    TEST_ASSERT_TRUE(edgeAfter(touchAt(T::TOUCH_DOWN, 6000, W - 4, 20), taps, holds, x) ==
                     EdgeSeen::NONE);
    edgeAfter(touchAt(T::TOUCH_MOVED, 6050, W - 4 - slop, 20), taps, holds, x);
    TEST_ASSERT_TRUE(edgeAfter(touchAt(T::TOUCH_UP, 6100, W - 4 - slop, 20), taps, holds, x) ==
                     EdgeSeen::NONE);
    TEST_ASSERT_EQUAL_UINT32(1, hostClicks);
    // A page that leaves the edge to the swipe lets it start and takes a tap there, on a child
    // of the page as well.
    lv_obj_t* child = box(menu, 0, 0, Screen::EDGE_PX, 40);
    lv_obj_set_clickable(child, true);
    lv_obj_set_event_bubble(child, true);
    refresh();
    ScreenAccess::leaveEdge(menu);
    for (const uint16_t y : {uint16_t(20), uint16_t(100)}) {
        hostClicks = 0;
        TEST_ASSERT_TRUE(edgeAfter(touchAt(T::TOUCH_DOWN, 6200, W - 4, y), taps, holds, x) ==
                         EdgeSeen::TOUCHED);
        edgeAfter(touchAt(T::TOUCH_MOVED, 6250, W - 4 - slop, y), taps, holds, x);
        TEST_ASSERT_TRUE(edgeAfter(touchAt(T::TOUCH_UP, 6300, W - 4 - slop, y), taps, holds, x) ==
                         EdgeSeen::LET_GO);
        TEST_ASSERT_EQUAL_UINT32(0, hostClicks);
        edgeAfter(touchAt(T::TOUCH_DOWN, 6400, W - 4, y), taps, holds, x);
        edgeAfter(touchAt(T::TOUCH_UP, 6450, W - 4, y), taps, holds, x);
        TEST_ASSERT_EQUAL_UINT32(1, hostClicks);
    }
    // Hidden, the host's layer lets the swipe start again.
    ScreenAccess::showHost(screen, false);
    TEST_ASSERT_TRUE(edgeAfter(touchAt(T::TOUCH_DOWN, 7000, W - 4, 20), taps, holds, x) ==
                     EdgeSeen::TOUCHED);
    edgeAfter(touchAt(T::TOUCH_MOVED, 7050, W - 4 - slop, 20), taps, holds, x);
    TEST_ASSERT_TRUE(edgeAfter(touchAt(T::TOUCH_UP, 7100, W - 4 - slop, 20), taps, holds, x) ==
                     EdgeSeen::LET_GO);
    ScreenAccess::showHost(screen, true);
    lv_obj_delete(menu);
    TEST_ASSERT_EQUAL_UINT32(1, taps);
    TEST_ASSERT_EQUAL_UINT32(1, holds);
}

static void testBadPictures() {
    logger.begin(LogFileStart{}, LogFileStart{});
    std::string shortFile = pictureFile(40, 30, 0x07E0, true);
    shortFile.resize(shortFile.size() / 2);
    card.files["/games/a/short.img"] = shortFile;
    card.files["/games/a/text.img"] = std::string(100, 'x');
    static Picture missing(screen);
    static Picture text(screen);
    static Picture cut(screen);
    missing.load(files.open("gone.img"));
    text.load(files.open("text.img"));
    cut.load(files.open("short.img"));
    settle();
    TEST_ASSERT_TRUE(missing.failed());
    TEST_ASSERT_TRUE(text.failed());
    TEST_ASSERT_TRUE(cut.failed());
    TEST_ASSERT_TRUE(
        logged(" W screen /games/a/gone.img is missing or holds no picture the screen shows"));
    TEST_ASSERT_TRUE(
        logged(" W screen /games/a/text.img is missing or holds no picture the screen shows"));
    TEST_ASSERT_TRUE(logged(" W screen /games/a/short.img is short or failed to read"));
}

static uint32_t warningCalls = 0;

static void countWarnings(lv_observer_t*, lv_subject_t*) {
    ++warningCalls;
}

// warnings: a warning reaches the observers of warnings() with the next render(), once.
static void testWarnings() {
    lv_observer_t* observer = lv_subject_add_observer(screen.warnings(), countWarnings, nullptr);
    // LVGL calls a new observer once at once.
    warningCalls = 0;
    logWarning("servo", "speed_deg_s %u lies outside 10 to 360", 500u);
    logWarning("servo", "speed_deg_s %u lies outside 10 to 360", 500u);
    TEST_ASSERT_EQUAL_UINT32(0, warningCalls);
    screen.render();
    TEST_ASSERT_EQUAL_UINT32(1, warningCalls);
    TEST_ASSERT_EQUAL_INT32(static_cast<int32_t>(warningList.version()),
                            lv_subject_get_int(screen.warnings()));
    screen.render();
    TEST_ASSERT_EQUAL_UINT32(1, warningCalls);
    lv_observer_remove(observer);
}

// The flipper buttons' events the screen gave the game at the last flip().
static PinballEvents flipped;

// Lets the clock run on by @p ms, LVGL's ticks and nowUs() alike.
static void advance(uint32_t ms) {
    fakeMillis += ms;
    GPT2_CNT = GPT2_CNT + ms * 1000;
}

// Lets the clock run on by @p ms and hands the screen a flipper button's press or release, and gets
// how many events the screen gave the game for it.
static uint8_t flip(uint8_t button, bool down, uint32_t ms) {
    advance(ms);
    const DriverEvent e = {fakeMillis * 1000, DriverEventType::FLIPPER_BUTTON, button,
                           down ? 1U : 0U};
    TEST_ASSERT_TRUE(screen.translate(e, flipped));
    return flipped.count;
}

// Lets the clock run on by @p ms and runs a pass of the main loop.
static void pass(uint32_t ms) {
    advance(ms);
    PinballEvents out;
    TEST_ASSERT_FALSE(screen.update(fakeMillis * 1000, out));
    TEST_ASSERT_EQUAL_UINT8(0, out.count);
    screen.render();
}

// A press of one button that ends before its partner could join it.
static void tapFlipper(uint8_t button) {
    TEST_ASSERT_EQUAL_UINT8(0, flip(button, true, 10));
    TEST_ASSERT_EQUAL_UINT8(0, flip(button, false, 30));
    pass(10);
}

// A press of both buttons, the second within BOTH_MS of the first.
static void bothFlippers() {
    TEST_ASSERT_EQUAL_UINT8(0, flip(FlipperFocus::RIGHT, true, 10));
    TEST_ASSERT_EQUAL_UINT8(0, flip(FlipperFocus::LEFT, true, FlipperFocus::BOTH_MS / 2));
    TEST_ASSERT_EQUAL_UINT8(0, flip(FlipperFocus::RIGHT, false, 30));
    TEST_ASSERT_EQUAL_UINT8(0, flip(FlipperFocus::LEFT, false, 10));
    pass(10);
}

// A touch beside every control, which hides the ring.
static void touchAside() {
    using T = DriverEventType;
    uint32_t taps = 0;
    uint32_t holds = 0;
    touchBaseMs = fakeMillis;
    feed({touchAt(T::TOUCH_DOWN, 10, 5, H - 10), touchAt(T::TOUCH_UP, 20, 5, H - 10)}, taps, holds);
    TouchPoint at = {};
    ScreenAccess::takeGesture(screen, at);
    screen.render();
}

// Gets the control that holds the flipper buttons' focus.
static lv_obj_t* focused(lv_obj_t* control) {
    return lv_group_get_focused(lv_obj_get_group(control));
}

// Gets whether @p control holds the focus and shows the ring.
static bool ringed(lv_obj_t* control) {
    return focused(control) == control && lv_obj_has_state(control, LV_STATE_FOCUS_KEY);
}

// A page of the host's layer, which takes every touch beside its controls.
static lv_obj_t* hostPage() {
    lv_obj_t* page = box(ScreenAccess::hostLayer(screen), 0, 0, W, H);
    lv_obj_set_style_bg_color(page, lv_color_black(), 0);
    return page;
}

// A control the flipper buttons reach, whose clicks count into @p clicked.
static lv_obj_t* flipperButton(lv_obj_t* parent, int32_t x, int32_t y, uint32_t* clicked) {
    lv_obj_t* b = box(parent, x, y, 60, 40);
    if (clicked != nullptr) {
        lv_obj_add_event_cb(
            b, [](lv_event_t* e) { ++*static_cast<uint32_t*>(lv_event_get_user_data(e)); },
            LV_EVENT_CLICKED, clicked);
    }
    FlipperFocus::offer(b);
    return b;
}

// flipper-move: a press of the right button moves the focus to the next control in reading order,
// the left one to the control before, around from the last to the first.
static void testFlipperMove() {
    lv_obj_t* page = hostPage();
    // Offered out of order. The first and the second lie in one row, the third below them.
    lv_obj_t* c = flipperButton(page, 200, 20, nullptr);
    lv_obj_t* b = flipperButton(page, 100, 120, nullptr);
    lv_obj_t* a = flipperButton(page, 10, 30, nullptr);
    refresh();
    lv_group_focus_obj(a);
    touchAside();
    TEST_ASSERT_FALSE(lv_obj_has_state(a, LV_STATE_FOCUS_KEY));

    // The first press shows where the focus stands.
    tapFlipper(FlipperFocus::RIGHT);
    TEST_ASSERT_TRUE(ringed(a));
    tapFlipper(FlipperFocus::RIGHT);
    TEST_ASSERT_TRUE(ringed(c));
    tapFlipper(FlipperFocus::RIGHT);
    TEST_ASSERT_TRUE(ringed(b));
    tapFlipper(FlipperFocus::RIGHT);
    TEST_ASSERT_TRUE(ringed(a));
    tapFlipper(FlipperFocus::LEFT);
    TEST_ASSERT_TRUE(ringed(b));
    tapFlipper(FlipperFocus::LEFT);
    TEST_ASSERT_TRUE(ringed(c));

    // A press held for BOTH_MS moves the focus before its release, and the release moves it no
    // further.
    TEST_ASSERT_EQUAL_UINT8(0, flip(FlipperFocus::RIGHT, true, 10));
    pass(FlipperFocus::BOTH_MS - 1);
    TEST_ASSERT_TRUE(ringed(c));
    pass(1);
    TEST_ASSERT_TRUE(ringed(b));
    TEST_ASSERT_EQUAL_UINT8(0, flip(FlipperFocus::RIGHT, false, 50));
    pass(10);
    TEST_ASSERT_TRUE(ringed(b));
    lv_obj_delete(page);
    refresh();
}

// flipper-both: a press of both buttons within BOTH_MS presses the focused control once and moves
// no focus. Presses further apart move the focus twice.
static void testFlipperBoth() {
    uint32_t clickedA = 0;
    uint32_t clickedB = 0;
    lv_obj_t* page = hostPage();
    lv_obj_t* a = flipperButton(page, 10, 100, &clickedA);
    flipperButton(page, 100, 100, &clickedB);
    lv_obj_t* c = flipperButton(page, 200, 100, nullptr);
    lv_obj_set_checkable(c, true);
    refresh();
    lv_group_focus_obj(a);
    touchAside();
    tapFlipper(FlipperFocus::RIGHT);
    TEST_ASSERT_TRUE(ringed(a));

    bothFlippers();
    pass(FlipperFocus::REPEAT_DELAY_MS);
    TEST_ASSERT_EQUAL_UINT32(1, clickedA);
    TEST_ASSERT_EQUAL_UINT32(0, clickedB);
    TEST_ASSERT_TRUE(ringed(a));

    // The second press past BOTH_MS ends the first one's wait, which moves the focus back first.
    TEST_ASSERT_EQUAL_UINT8(0, flip(FlipperFocus::LEFT, true, 10));
    TEST_ASSERT_EQUAL_UINT8(0, flip(FlipperFocus::RIGHT, true, FlipperFocus::BOTH_MS + 1));
    TEST_ASSERT_TRUE(ringed(c));
    TEST_ASSERT_EQUAL_UINT8(0, flip(FlipperFocus::LEFT, false, 10));
    TEST_ASSERT_EQUAL_UINT8(0, flip(FlipperFocus::RIGHT, false, 10));
    pass(10);
    TEST_ASSERT_TRUE(ringed(a));
    TEST_ASSERT_EQUAL_UINT32(1, clickedA);

    // A press of both toggles a checkable control, as a tap does.
    tapFlipper(FlipperFocus::LEFT);
    TEST_ASSERT_TRUE(ringed(c));
    bothFlippers();
    TEST_ASSERT_TRUE(lv_obj_has_state(c, LV_STATE_CHECKED));
    bothFlippers();
    TEST_ASSERT_FALSE(lv_obj_has_state(c, LV_STATE_CHECKED));
    lv_obj_delete(page);
    refresh();
}

// flipper-repeat: a held button moves the focus after BOTH_MS, again after REPEAT_DELAY_MS and
// then every REPEAT_MS until its release.
static void testFlipperRepeat() {
    lv_obj_t* page = hostPage();
    lv_obj_t* row[5];
    for (uint8_t i = 0; i < 5; ++i) {
        row[i] = flipperButton(page, 5 + 62 * i, 100, nullptr);
    }
    refresh();
    lv_group_focus_obj(row[0]);
    touchAside();
    tapFlipper(FlipperFocus::RIGHT);
    TEST_ASSERT_TRUE(ringed(row[0]));

    TEST_ASSERT_EQUAL_UINT8(0, flip(FlipperFocus::RIGHT, true, 10));
    pass(FlipperFocus::BOTH_MS);
    TEST_ASSERT_TRUE(ringed(row[1]));
    pass(FlipperFocus::REPEAT_DELAY_MS - FlipperFocus::BOTH_MS - 1);
    TEST_ASSERT_TRUE(ringed(row[1]));
    pass(1);
    TEST_ASSERT_TRUE(ringed(row[2]));
    pass(FlipperFocus::REPEAT_MS - 1);
    TEST_ASSERT_TRUE(ringed(row[2]));
    pass(1);
    TEST_ASSERT_TRUE(ringed(row[3]));
    TEST_ASSERT_EQUAL_UINT8(0, flip(FlipperFocus::RIGHT, false, FlipperFocus::REPEAT_MS - 1));
    pass(FlipperFocus::REPEAT_MS);
    TEST_ASSERT_TRUE(ringed(row[3]));
    lv_obj_delete(page);
    refresh();
}

// flipper-ring: the focused control shows a ring in the bulb's color from a flipper press on, and a
// touch hides it until the next press, which shows it where it stood. A ring its parent would cut
// lies inside the control.
static void testFlipperRing() {
    const uint16_t bulb = lv_color_to_u16(lv_color_hex(controls::color::BULB));
    lv_obj_t* page = hostPage();
    lv_obj_t* a = flipperButton(page, 100, 100, nullptr);
    flipperButton(page, 200, 100, nullptr);
    refresh();
    lv_group_focus_obj(a);
    touchAside();
    refresh();
    // The ring lies outside the control, beyond a gap.
    TEST_ASSERT_EQUAL_HEX16(0x0000, display.pixel(98, 120));

    tapFlipper(FlipperFocus::RIGHT);
    refresh();
    TEST_ASSERT_TRUE(ringed(a));
    TEST_ASSERT_EQUAL_HEX16(bulb, display.pixel(98, 120));
    TEST_ASSERT_EQUAL_HEX16(0x0000, display.pixel(99, 120));

    touchAside();
    refresh();
    TEST_ASSERT_FALSE(lv_obj_has_state(a, LV_STATE_FOCUS_KEY));
    TEST_ASSERT_EQUAL_HEX16(0x0000, display.pixel(98, 120));

    tapFlipper(FlipperFocus::RIGHT);
    refresh();
    TEST_ASSERT_TRUE(ringed(a));
    TEST_ASSERT_EQUAL_HEX16(bulb, display.pixel(98, 120));
    lv_obj_delete(page);

    // A control that fills its parent carries the ring inside its edge, where the parent cuts
    // nothing.
    page = hostPage();
    lv_obj_t* frame = box(page, 100, 150, 80, 40);
    lv_obj_t* filled = flipperButton(frame, 0, 0, nullptr);
    lv_obj_set_size(filled, 80, 40);
    refresh();
    touchAside();
    tapFlipper(FlipperFocus::RIGHT);
    refresh();
    TEST_ASSERT_TRUE(ringed(filled));
    TEST_ASSERT_EQUAL_HEX16(0xFFFF, display.pixel(100, 170));
    TEST_ASSERT_EQUAL_HEX16(bulb, display.pixel(102, 170));
    lv_obj_delete(page);
    refresh();
}

// flipper-reach: only a control a touch at its center reaches takes the focus, and a control of the
// host's layer only on a page, a dialog or the menu. Where none takes it, the press goes to the
// game.
static void testFlipperReach() {
    // A control right on the host's layer, such as the status bulb over a running game.
    lv_obj_t* bulbButton = box(ScreenAccess::hostLayer(screen), 10, 10, 30, 30);
    FlipperFocus::offer(bulbButton);
    refresh();
    touchAside();
    TEST_ASSERT_EQUAL_UINT8(1, flip(FlipperFocus::RIGHT, true, 10));
    TEST_ASSERT_EQUAL_UINT8(1, flip(FlipperFocus::RIGHT, false, 30));
    pass(FlipperFocus::BOTH_MS);
    TEST_ASSERT_FALSE(lv_obj_has_state(bulbButton, LV_STATE_FOCUS_KEY));

    // A dialog over a page covers the page's control.
    lv_obj_t* page = hostPage();
    lv_obj_t* covered = flipperButton(page, 100, 100, nullptr);
    lv_obj_t* dialog = box(ScreenAccess::hostLayer(screen), 50, 50, 220, 140);
    lv_obj_t* answer = flipperButton(dialog, 20, 80, nullptr);
    refresh();
    tapFlipper(FlipperFocus::RIGHT);
    TEST_ASSERT_TRUE(ringed(answer));
    tapFlipper(FlipperFocus::RIGHT);
    TEST_ASSERT_TRUE(ringed(answer));
    // Once the dialog closes, the ring moves to the page.
    lv_obj_delete(dialog);
    screen.render();
    TEST_ASSERT_TRUE(ringed(covered));

    // A page parked beside the screen, as one that slides in, keeps its control out of reach.
    lv_obj_t* parked = hostPage();
    lv_obj_set_x(parked, W);
    lv_obj_t* beside = flipperButton(parked, 100, 100, nullptr);
    refresh();
    for (uint8_t i = 0; i < 3; ++i) {
        tapFlipper(FlipperFocus::RIGHT);
        TEST_ASSERT_FALSE(lv_obj_has_state(beside, LV_STATE_FOCUS_KEY));
    }
    TEST_ASSERT_TRUE(ringed(covered));
    lv_obj_delete(parked);

    // A withdrawn control takes no focus.
    lv_obj_t* other = flipperButton(page, 200, 100, nullptr);
    FlipperFocus::withdraw(other);
    refresh();
    for (uint8_t i = 0; i < 3; ++i) {
        tapFlipper(FlipperFocus::RIGHT);
        TEST_ASSERT_TRUE(ringed(covered));
    }
    lv_obj_delete(other);

    // A hidden host's layer gives the presses to the game.
    ScreenAccess::showHost(screen, false);
    TEST_ASSERT_EQUAL_UINT8(1, flip(FlipperFocus::LEFT, true, 10));
    TEST_ASSERT_EQUAL_UINT8(1, flip(FlipperFocus::LEFT, false, 30));
    ScreenAccess::showHost(screen, true);
    lv_obj_delete(page);
    lv_obj_delete(bulbButton);

    // A message box covers a game's control while the game waits for a choice.
    const Layer layer = {1, 10};
    lv_obj_t* choice = flipperButton(screen.slide(layer), 100, 100, nullptr);
    screen.choosing(true);
    lv_obj_t* modal = lv_msgbox_create(nullptr);
    refresh();
    TEST_ASSERT_EQUAL_UINT8(1, flip(FlipperFocus::RIGHT, true, 10));
    TEST_ASSERT_EQUAL_UINT8(1, flip(FlipperFocus::RIGHT, false, 30));
    lv_msgbox_close(modal);
    refresh();
    tapFlipper(FlipperFocus::RIGHT);
    TEST_ASSERT_TRUE(ringed(choice));
    screen.choosing(false);
    screen.remove(layer);
    refresh();
}

// flipper-scroll: a control a list has scrolled out of sight takes the focus, and the list scrolls
// it into sight.
static void testFlipperScroll() {
    lv_obj_t* page = hostPage();
    lv_obj_t* list = box(page, 50, 20, 200, 100);
    lv_obj_set_scrollable(list, true);
    lv_obj_t* items[5];
    for (uint8_t i = 0; i < 5; ++i) {
        items[i] = flipperButton(list, 10, 50 * i, nullptr);
    }
    refresh();
    lv_group_focus_obj(items[0]);
    touchAside();
    tapFlipper(FlipperFocus::RIGHT);
    for (uint8_t i = 1; i < 4; ++i) {
        tapFlipper(FlipperFocus::RIGHT);
    }
    TEST_ASSERT_TRUE(ringed(items[3]));
    for (uint8_t i = 0; i < 20; ++i) {
        refresh();
    }
    TEST_ASSERT_GREATER_THAN_INT32(0, lv_obj_get_scroll_y(list));
    lv_area_t seen;
    lv_area_t item;
    lv_obj_get_coords(list, &seen);
    lv_obj_get_coords(items[3], &item);
    TEST_ASSERT_TRUE(item.y1 >= seen.y1 && item.y2 <= seen.y2);
    lv_obj_delete(page);
    refresh();
}

// flipper-game: a press that no control takes reaches the game as FlipperPressed and
// FlipperReleased, the left button as 1 and the right as 2. A game's control takes the focus only
// while the game waits for a choice, a control of the host's page before it, and a release follows
// its press.
static void testFlipperGame() {
    touchAside();
    TEST_ASSERT_EQUAL_UINT8(1, flip(FlipperFocus::LEFT, true, 10));
    TEST_ASSERT_TRUE(flipped.events[0].type == EventType::FLIPPER_PRESSED);
    TEST_ASSERT_EQUAL_UINT8(1, flipped.events[0].source);
    TEST_ASSERT_EQUAL_UINT8(1, flip(FlipperFocus::LEFT, false, 30));
    TEST_ASSERT_TRUE(flipped.events[0].type == EventType::FLIPPER_RELEASED);
    TEST_ASSERT_EQUAL_UINT8(1, flipped.events[0].source);
    TEST_ASSERT_EQUAL_UINT8(1, flip(FlipperFocus::RIGHT, true, 10));
    TEST_ASSERT_TRUE(flipped.events[0].type == EventType::FLIPPER_PRESSED);
    TEST_ASSERT_EQUAL_UINT8(2, flipped.events[0].source);
    TEST_ASSERT_EQUAL_UINT8(1, flip(FlipperFocus::RIGHT, false, 30));

    // A game's control while the game waits for no choice.
    uint32_t picked = 0;
    const Layer layer = {1, 10};
    lv_obj_t* choice = flipperButton(screen.slide(layer), 100, 100, &picked);
    refresh();
    TEST_ASSERT_EQUAL_UINT8(1, flip(FlipperFocus::RIGHT, true, 10));
    // The release follows the press to the game, also once the game waits for a choice.
    screen.choosing(true);
    TEST_ASSERT_EQUAL_UINT8(1, flip(FlipperFocus::RIGHT, false, 30));
    TEST_ASSERT_TRUE(flipped.events[0].type == EventType::FLIPPER_RELEASED);

    tapFlipper(FlipperFocus::RIGHT);
    TEST_ASSERT_TRUE(ringed(choice));
    bothFlippers();
    TEST_ASSERT_EQUAL_UINT32(1, picked);

    // A page of the host's layer comes first.
    lv_obj_t* page = hostPage();
    lv_obj_t* host = flipperButton(page, 100, 100, nullptr);
    refresh();
    tapFlipper(FlipperFocus::RIGHT);
    TEST_ASSERT_TRUE(ringed(host));
    lv_obj_delete(page);
    screen.choosing(false);
    screen.remove(layer);
    refresh();
}

struct Stepped {
    lv_obj_t* control;
    FlipperFocus::Step step;
};

static Stepped steps[8];
static uint8_t stepCount = 0;
static lv_obj_t* keeper = nullptr;   // the control that takes the step and keeps the focus

static void recordStep(lv_event_t* e) {
    FlipperFocus::Step* s = static_cast<FlipperFocus::Step*>(lv_event_get_param(e));
    lv_obj_t* control = lv_event_get_current_target_obj(e);
    if (control == keeper && !s->entering) {
        s->taken = true;
    }
    if (stepCount < 8) {
        steps[stepCount++] = {control, *s};
    }
}

// Requires the step event that came @p i -th since the last stepCount reset.
static void requireStep(uint8_t i, lv_obj_t* control, bool forward, bool entering) {
    TEST_ASSERT_TRUE(i < stepCount);
    TEST_ASSERT_TRUE(steps[i].control == control);
    TEST_ASSERT_EQUAL(forward, steps[i].step.forward);
    TEST_ASSERT_EQUAL(entering, steps[i].step.entering);
}

// flipper-step: the focused control hears of a step before the focus leaves it and can keep the
// focus, and the control the focus moves to hears of it as it arrives.
static void testFlipperStep() {
    lv_obj_t* page = hostPage();
    lv_obj_t* a = flipperButton(page, 10, 100, nullptr);
    lv_obj_t* b = flipperButton(page, 100, 100, nullptr);
    for (lv_obj_t* o : {a, b}) {
        lv_obj_add_event_cb(o, recordStep, FlipperFocus::stepEvent(), nullptr);
    }
    refresh();
    lv_group_focus_obj(a);
    touchAside();
    stepCount = 0;
    tapFlipper(FlipperFocus::RIGHT);
    TEST_ASSERT_EQUAL_UINT8(0, stepCount);
    tapFlipper(FlipperFocus::RIGHT);
    TEST_ASSERT_TRUE(ringed(b));
    TEST_ASSERT_EQUAL_UINT8(2, stepCount);
    requireStep(0, a, true, false);
    requireStep(1, b, true, true);

    stepCount = 0;
    keeper = b;
    tapFlipper(FlipperFocus::RIGHT);
    TEST_ASSERT_TRUE(ringed(b));
    TEST_ASSERT_EQUAL_UINT8(1, stepCount);
    requireStep(0, b, true, false);

    stepCount = 0;
    keeper = nullptr;
    tapFlipper(FlipperFocus::LEFT);
    TEST_ASSERT_TRUE(ringed(a));
    TEST_ASSERT_EQUAL_UINT8(2, stepCount);
    requireStep(0, b, false, false);
    requireStep(1, a, false, true);
    lv_obj_delete(page);
    refresh();
}

// flipper-preferred: the first press while the ring is hidden moves the focus to a preferred
// control and hands it the step, and a press of both then presses it. Without a preferred control
// a press of both while the ring is hidden only shows the ring.
static void testFlipperPreferred() {
    uint32_t clickedA = 0;
    uint32_t clickedB = 0;
    lv_obj_t* page = hostPage();
    lv_obj_t* a = flipperButton(page, 10, 100, &clickedA);
    lv_obj_t* b = box(page, 100, 100, 60, 40);
    lv_obj_add_event_cb(
        b, [](lv_event_t* e) { ++*static_cast<uint32_t*>(lv_event_get_user_data(e)); },
        LV_EVENT_CLICKED, &clickedB);
    lv_obj_add_event_cb(b, recordStep, FlipperFocus::stepEvent(), nullptr);
    FlipperFocus::offer(b, true);
    refresh();
    lv_group_focus_obj(a);
    touchAside();
    stepCount = 0;
    tapFlipper(FlipperFocus::LEFT);
    TEST_ASSERT_TRUE(ringed(b));
    TEST_ASSERT_EQUAL_UINT8(1, stepCount);
    requireStep(0, b, false, false);

    lv_group_focus_obj(a);
    touchAside();
    bothFlippers();
    TEST_ASSERT_EQUAL_UINT32(1, clickedB);
    TEST_ASSERT_EQUAL_UINT32(0, clickedA);
    TEST_ASSERT_TRUE(ringed(b));

    lv_obj_delete(b);
    flipperButton(page, 200, 100, nullptr);
    refresh();
    lv_group_focus_obj(a);
    touchAside();
    bothFlippers();
    TEST_ASSERT_EQUAL_UINT32(0, clickedA);
    TEST_ASSERT_TRUE(ringed(a));
    lv_obj_delete(page);
    refresh();
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(testWiden);
    RUN_TEST(testSlides);
    RUN_TEST(testHold);
    RUN_TEST(testMemory);
    RUN_TEST(testReset);
    RUN_TEST(testRestart);
    RUN_TEST(testCovered);
    RUN_TEST(testPictureCovers);
    RUN_TEST(testGestures);
    RUN_TEST(testHideOverlay);
    RUN_TEST(testHostLayer);
    RUN_TEST(testReleaseOff);
    RUN_TEST(testSwipe);
    RUN_TEST(testWarnings);
    RUN_TEST(testBadPictures);
    RUN_TEST(testFlipperMove);
    RUN_TEST(testFlipperBoth);
    RUN_TEST(testFlipperRepeat);
    RUN_TEST(testFlipperRing);
    RUN_TEST(testFlipperReach);
    RUN_TEST(testFlipperScroll);
    RUN_TEST(testFlipperGame);
    RUN_TEST(testFlipperStep);
    RUN_TEST(testFlipperPreferred);
    return UNITY_END();
}
