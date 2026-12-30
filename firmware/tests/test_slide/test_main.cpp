// Tests on the computer whether the slide reader fills a layout from a file and whether a slide
// builds a layout into LVGL objects, on a display that draws nowhere.
//
//   read       every kind of widget reads with its keys, and the widgets inside a widget follow it
//              with their depth and its end
//   mistakes   each mistake of a file is reported once with its line and column, and the rest of
//              the file reads
//   roots      a page holds its widgets under page and a template its widget under template, and
//              a widget is one kind with its keys
//   room       a widget past the layout's room and a text past its room for text are each reported
//   frame-room  an animation's frames take places in the room for text, and a frame past it is
//              reported
//   move-widgets  a layout's widgets move down in their memory in their order, and their room ends
//              at them
//   depth      widgets deeper than a tree holds are reported, and those above them read
//   build      the widgets become objects in their places and parents, a stack lines its widgets
//              up, a hidden widget is built hidden, and each object is found by its name
//   large      a layout of many widgets builds every one, and the slide finds the last of them
//   adjust     a build takes each widget as its context changes it: a skipped widget is not built,
//              with the widgets inside it, and the layout stays as it was read
//   values     a label shows each value its braces name and follows its changes, a percent sign
//              in its text stays, and a name without a value stays as written
//   pictures   an image, an animation and a video ask the context for their files, an animation
//              shows its pictures one after another, and a missing picture keeps its place
//   animate    an animation moves its property from the start to the target over its time
//   ease       an animation eased in starts slow and one eased out starts fast
//   missed     a build into no parent and one without room in LVGL's heap count the widgets they
//              miss, and a whole build misses none
//   transitions  a transition is read with its name and its widget, a name holds one animation or
//              a list, a play starts it by its name from where its widget stands, tells its user
//              once the last ends, and a later play or a stop stops it
//   controls   a host's button, card, bulb, sunburst background and backdrop take their parameters
//   keys       a key, a score line, a stack's row gap, a label's letter space, dots and scroll,
//              a rect's glow and a button's recolored text take their parameters
//   stage      a curtain, the valance, a lettering, a tag and a rect's gradient take their
//              parameters
//   menu       a header's title color, a header button's font and widgets, a row's icon or room
//              for one, and a rect's rim on one side take their parameters
//   tables     every kind and key has a name and a text for the editor, no name is taken twice, and
//              the palette and the fonts are listed to their end
//   contract   a host's layout read with its view's contract reports a widget it lacks, an action
//              no widget names and an on_press that names none of the actions
//   content    a widget the view builds a file inside names one that fits it with content, and a
//              widget without it, a content elsewhere and a file that does not fit are mistakes
//   pressable  a build hands each object of a widget with on_press to its user, with the item of
//              the list it stands in
//   compass    a compass reads its width and its angle, stands as wide as high and points its
//              needle at the angle
//   states     a widget's look in a state builds in its place while the context finds the widget
//              in the state, and an unknown state and a key that stays the same are mistakes
//   templates  a control takes its template's widgets in its place with its keys over the top
//              widget, and a missing template and what a template may not hold are mistakes
//
// Run: pio test -e computer, which runs in CI as well.

#include "components/players-widget.h"
#include "components/slide-reader.h"
#include "components/slide.h"
#include <Arduino.h>
#include <stdio.h>
#include <string.h>
#include <unity.h>

constexpr int32_t W = 320;
constexpr int32_t H = 240;
constexpr uint32_t STEP_MS = 5;   // one pass of LVGL's timers
constexpr uint32_t BUFFER_ROWS = 10;
constexpr uint16_t ENTRIES = 512;
constexpr size_t TREE_TEXT_BYTES = 8192;
constexpr uint16_t WIDGETS = 64;
constexpr size_t LAYOUT_TEXT_BYTES = 4096;
constexpr uint8_t PROBLEMS = 32;
constexpr size_t PROBLEM_BYTES = 128;
constexpr size_t FILE_BYTES = 2048;
constexpr uint8_t MOVES = 5;

static uint8_t buffer[W * BUFFER_ROWS * 2];
static bool started = false;
static YamlTree::Entry entries[ENTRIES];
static char treeText[TREE_TEXT_BYTES];
static YamlTree tree(entries, ENTRIES, treeText, TREE_TEXT_BYTES);
static SlideWidget widgets[WIDGETS];
static char layoutText[LAYOUT_TEXT_BYTES];
static SlideTransition moves[MOVES];
static SlideLayout layout(widgets, WIDGETS, layoutText, LAYOUT_TEXT_BYTES, moves, MOVES);
static Slide slide;

static uint32_t tick() {
    return fakeMillis;
}

static void flush(lv_display_t* d, const lv_area_t*, uint8_t*) {
    lv_display_flush_ready(d);
}

// Runs LVGL's timers for @p ms and lays the objects out, so their coordinates hold.
static void run(uint32_t ms) {
    for (uint32_t t = 0; t < ms; t += STEP_MS) {
        fakeMillis += STEP_MS;
        lv_timer_handler();
    }
    lv_obj_update_layout(lv_screen_active());
}

static uint32_t hex(lv_color_t c) {
    return lv_color_to_u32(c) & 0xFFFFFF;
}

// Collects what the reader and the tree report.
struct Collected : FileReport, YamlTree::Report {
    char texts[PROBLEMS][PROBLEM_BYTES];
    uint16_t lines[PROBLEMS];
    uint16_t columns[PROBLEMS];
    uint8_t count = 0;

    void found(const FileProblem& p) override {
        if (count < PROBLEMS) {
            snprintf(texts[count], PROBLEM_BYTES, "%s", p.text);
            lines[count] = p.line;
            columns[count] = p.column;
        }
        ++count;
    }
    void found(const YamlTree::Problem& p) override {
        found(FileProblem{"", uint16_t(p.line), uint16_t(p.column), p.text});
    }
};

static Collected problems;

// Gives the labels their values and the pictures and videos as plain objects, and notes what was
// asked.
struct Context : SlideContext {
    lv_subject_t* score = nullptr;
    lv_subject_t* player = nullptr;
    char playerText[16] = "";
    char playerBefore[16] = "";
    char pictures[8][32] = {};
    uint8_t pictureCount = 0;
    char videoName[32] = "";
    bool videoLoop = false;
    lv_obj_t* videoViewport = nullptr;

    Context() {
        score = lv_subject_create(LV_SUBJECT_TYPE_INT);
        lv_subject_set_int(score, 12);
        player = lv_subject_create(LV_SUBJECT_TYPE_STRING);
        lv_subject_set_string_buffer_static(player, playerText, playerBefore, sizeof playerText);
        lv_subject_set_string(player, "ADA");
    }
    ~Context() {
        lv_subject_delete(score);
        lv_subject_delete(player);
    }
    lv_subject_t* value(const char* name) override {
        if (strcmp(name, "score") == 0) {
            return score;
        }
        return strcmp(name, "player") == 0 ? player : nullptr;
    }
    lv_obj_t* picture(lv_obj_t* parent, const char* file) override {
        if (pictureCount < 8) {
            snprintf(pictures[pictureCount++], sizeof pictures[0], "%s", file);
        }
        if (strcmp(file, "missing.bin") == 0) {
            return nullptr;
        }
        lv_obj_t* o = lv_obj_create(parent);
        lv_obj_remove_style_all(o);
        lv_obj_set_size(o, 10, 10);
        return o;
    }
    void video(lv_obj_t* viewport, const char* name, bool loop) override {
        snprintf(videoName, sizeof videoName, "%s", name);
        videoLoop = loop;
        videoViewport = viewport;
    }
};

// A clean full-screen parent. A test makes its context first, so the objects that follow the
// context's values go before it.
struct Rig {
    lv_obj_t* parent = nullptr;
    Rig() {
        parent = lv_obj_create(lv_screen_active());
        lv_obj_remove_style_all(parent);
        lv_obj_set_size(parent, W, H);
        lv_obj_set_clickable(parent, false);
    }
    ~Rig() {
        lv_obj_delete(parent);
        slide.forget();
    }
};

// Reads @p yaml into the layout and gets what the reader said.
static bool read(const char* yaml, SlideReader::Format format = SlideReader::Format::HOST,
                 SlideLayout& into = layout) {
    problems.count = 0;
    TEST_ASSERT_TRUE_MESSAGE(tree.parse(yaml, strlen(yaml), problems, YamlTree::Names::WORDS),
                             "the file parses");
    return SlideReader::read(tree, "test.yml", format, into, problems);
}

static void expectProblem(uint8_t i, uint16_t line, uint16_t column, const char* text) {
    char message[PROBLEM_BYTES * 2];
    snprintf(message, sizeof message, "problem %u: %u:%u %s", unsigned(i),
             unsigned(problems.lines[i]), unsigned(problems.columns[i]), problems.texts[i]);
    TEST_ASSERT_EQUAL_UINT16_MESSAGE(line, problems.lines[i], message);
    if (column != 0) {
        TEST_ASSERT_EQUAL_UINT16_MESSAGE(column, problems.columns[i], message);
    }
    TEST_ASSERT_NOT_NULL_MESSAGE(strstr(problems.texts[i], text), message);
}

void setUp() {
    if (!started) {
        lv_init();
        lv_tick_set_cb(tick);
        lv_display_t* d = lv_display_create(W, H);
        lv_display_set_buffers(d, buffer, nullptr, sizeof buffer, LV_DISPLAY_RENDER_MODE_PARTIAL);
        lv_display_set_flush_cb(d, flush);
        started = true;
    }
}

void tearDown() {}

// read: every kind of widget reads with its keys, and the widgets inside a widget follow it with
// their depth and its end.
void testRead() {
    const char* yaml = "page:\n"
                       "  - rect:\n"
                       "      name: box\n"
                       "      x: -10\n"
                       "      y: 20\n"
                       "      width: 50%\n"
                       "      height: content\n"
                       "      h_align: right\n"
                       "      v_align: bottom\n"
                       "      margin: [1, 2, 3, 4]\n"
                       "      color: velvet\n"
                       "      opacity: 128\n"
                       "      radius: 6\n"
                       "      border_color: frame\n"
                       "      border_width: 2\n"
                       "      clickable: true\n"
                       "      children:\n"
                       "        - stack:\n"
                       "            flow: row_wrap\n"
                       "            gap: 4\n"
                       "            padding: [3, 1, 5, 2]\n"
                       "            main: space_between\n"
                       "            cross: end\n"
                       "            children:\n"
                       "              - label:\n"
                       "                  text: Score {score}\n"
                       "                  font: display\n"
                       "                  size: 20\n"
                       "                  color: gold\n"
                       "                  wrap: true\n"
                       "                  recolor: true\n"
                       "                  text_align: center\n"
                       "                  margin: [0, 3]\n"
                       "                  grow: 1\n"
                       "                  overflow: visible\n"
                       "                  hidden: true\n"
                       "  - animation:\n"
                       "      frames: [a.bin, b.bin]\n"
                       "      frame_ms: 80\n"
                       "      loop: false\n"
                       "      animate: {property: opacity, from: 0, to: 255, ms: 300, delay: 50, "
                       "back: true, repeat: true}\n"
                       "  - image: {file: logo.bin}\n"
                       "  - video: {file: loop, loop: false}\n"
                       "  - button: {plaque: violet, text: NO, width: 120, on_press: no}\n"
                       "  - card: {tone: warning, title: HEADS UP, width: 200}\n"
                       "  - bulb: {light: unconfirmed}\n"
                       "  - sunburst_background: {dim: false}\n"
                       "  - backdrop: {shade: false}\n"
                       "  - header:\n"
                       "      title: STATUS\n"
                       "      centered: false\n"
                       "      children:\n"
                       "        - header_button: {side: right, symbol: warning, text: \"3\", "
                       "color: amber}\n"
                       "        - header_button: {}\n"
                       "  - tile: {tone: fault, repeat: tiles, floating: true}\n"
                       "  - plaque: {padding: 30}\n"
                       "  - scroll_list: {height: 194}\n";
    TEST_ASSERT_TRUE(read(yaml));
    TEST_ASSERT_EQUAL_UINT8(0, problems.count);
    TEST_ASSERT_EQUAL_UINT16(17, layout.size());

    const SlideWidget& box = layout[0];
    TEST_ASSERT_EQUAL(WidgetKind::RECT, box.kind);
    TEST_ASSERT_EQUAL_STRING("box", box.name);
    TEST_ASSERT_EQUAL_UINT8(0, box.depth);
    TEST_ASSERT_EQUAL_UINT16(3, box.end);
    TEST_ASSERT_EQUAL_INT32(-10, box.x);
    TEST_ASSERT_EQUAL_INT32(20, box.y);
    TEST_ASSERT_EQUAL_INT32(lv_pct(50), box.width);
    TEST_ASSERT_EQUAL_INT32(LV_SIZE_CONTENT, box.height);
    TEST_ASSERT_EQUAL(WidgetAlign::END, box.hAlign);
    TEST_ASSERT_EQUAL(WidgetAlign::END, box.vAlign);
    TEST_ASSERT_EQUAL_INT32(1, box.margin.left);
    TEST_ASSERT_EQUAL_INT32(2, box.margin.top);
    TEST_ASSERT_EQUAL_INT32(3, box.margin.right);
    TEST_ASSERT_EQUAL_INT32(4, box.margin.bottom);
    TEST_ASSERT_EQUAL_HEX32(controls::color::VELVET, box.color);
    TEST_ASSERT_EQUAL_UINT8(128, box.opacity);
    TEST_ASSERT_EQUAL_INT32(6, box.radius);
    TEST_ASSERT_EQUAL_HEX32(controls::color::FRAME, box.borderColor);
    TEST_ASSERT_EQUAL_INT32(2, box.borderWidth);
    TEST_ASSERT_TRUE(box.clickable);

    const SlideWidget& stack = layout[1];
    TEST_ASSERT_EQUAL(WidgetKind::STACK, stack.kind);
    TEST_ASSERT_EQUAL_UINT8(1, stack.depth);
    TEST_ASSERT_EQUAL_UINT16(3, stack.end);
    TEST_ASSERT_EQUAL(LV_FLEX_FLOW_ROW_WRAP, stack.flow);
    TEST_ASSERT_EQUAL_INT32(4, stack.gap);
    TEST_ASSERT_EQUAL_INT32(1, stack.padding.top);
    TEST_ASSERT_EQUAL_INT32(2, stack.padding.bottom);
    TEST_ASSERT_EQUAL_INT32(3, stack.padding.left);
    TEST_ASSERT_EQUAL_INT32(5, stack.padding.right);
    TEST_ASSERT_EQUAL(LV_FLEX_ALIGN_SPACE_BETWEEN, stack.mainAlign);
    TEST_ASSERT_EQUAL(LV_FLEX_ALIGN_END, stack.crossAlign);

    const SlideWidget& label = layout[2];
    TEST_ASSERT_EQUAL(WidgetKind::LABEL, label.kind);
    TEST_ASSERT_EQUAL_UINT8(2, label.depth);
    TEST_ASSERT_EQUAL_UINT16(3, label.end);
    TEST_ASSERT_EQUAL_STRING("Score {score}", label.text);
    TEST_ASSERT_EQUAL_PTR(&archivo_black_20, label.font);
    TEST_ASSERT_EQUAL_HEX32(controls::color::GOLD, label.color);
    TEST_ASSERT_TRUE(label.wrap);
    TEST_ASSERT_TRUE(label.recolor);
    TEST_ASSERT_EQUAL(LV_TEXT_ALIGN_CENTER, label.textAlign);
    TEST_ASSERT_EQUAL_INT32(0, label.margin.left);
    TEST_ASSERT_EQUAL_INT32(3, label.margin.top);
    TEST_ASSERT_EQUAL_INT32(0, label.margin.right);
    TEST_ASSERT_EQUAL_INT32(3, label.margin.bottom);
    TEST_ASSERT_EQUAL_UINT8(1, label.grow);
    TEST_ASSERT_TRUE(label.overflowVisible);
    TEST_ASSERT_TRUE(label.hidden);

    const SlideWidget& animation = layout[3];
    TEST_ASSERT_EQUAL(WidgetKind::ANIMATION, animation.kind);
    TEST_ASSERT_EQUAL_UINT8(0, animation.depth);
    TEST_ASSERT_EQUAL_UINT8(2, animation.frames);
    TEST_ASSERT_EQUAL_STRING("a.bin", layout.frame(animation.firstFrame));
    TEST_ASSERT_EQUAL_STRING("b.bin", layout.frame(uint16_t(animation.firstFrame + 1)));
    TEST_ASSERT_EQUAL_UINT16(80, animation.frameMs);
    TEST_ASSERT_FALSE(animation.loop);
    TEST_ASSERT_EQUAL(AnimatedProperty::OPACITY, animation.animate.property);
    TEST_ASSERT_EQUAL_INT32(0, animation.animate.from);
    TEST_ASSERT_EQUAL_INT32(255, animation.animate.to);
    TEST_ASSERT_EQUAL_UINT16(300, animation.animate.ms);
    TEST_ASSERT_EQUAL_UINT16(50, animation.animate.delayMs);
    TEST_ASSERT_TRUE(animation.animate.back);
    TEST_ASSERT_TRUE(animation.animate.repeat);

    TEST_ASSERT_EQUAL(WidgetKind::IMAGE, layout[4].kind);
    TEST_ASSERT_EQUAL_STRING("logo.bin", layout[4].text);
    TEST_ASSERT_EQUAL(WidgetKind::VIDEO, layout[5].kind);
    TEST_ASSERT_EQUAL_STRING("loop", layout[5].text);
    TEST_ASSERT_FALSE(layout[5].loop);
    TEST_ASSERT_EQUAL(WidgetKind::BUTTON, layout[6].kind);
    TEST_ASSERT_EQUAL(controls::Plaque::VIOLET, layout[6].plaque);
    TEST_ASSERT_EQUAL_STRING("NO", layout[6].text);
    TEST_ASSERT_EQUAL_STRING("no", layout[6].onPress);
    TEST_ASSERT_EQUAL_INT32(120, layout[6].width);
    TEST_ASSERT_EQUAL(controls::Tone::WARNING, layout[7].tone);
    TEST_ASSERT_EQUAL_STRING("HEADS UP", layout[7].text);
    TEST_ASSERT_EQUAL(controls::Light::UNCONFIRMED, layout[8].light);
    TEST_ASSERT_FALSE(layout[9].dim);
    TEST_ASSERT_FALSE(layout[10].shade);

    const SlideWidget& header = layout[11];
    TEST_ASSERT_EQUAL(WidgetKind::HEADER, header.kind);
    TEST_ASSERT_EQUAL_STRING("STATUS", header.text);
    TEST_ASSERT_FALSE(header.centered);
    TEST_ASSERT_EQUAL_UINT16(14, header.end);
    TEST_ASSERT_EQUAL(WidgetKind::HEADER_BUTTON, layout[12].kind);
    TEST_ASSERT_TRUE(layout[12].right);
    TEST_ASSERT_EQUAL_STRING(LV_SYMBOL_WARNING, layout[12].symbol);
    TEST_ASSERT_EQUAL_STRING("3", layout[12].text);
    TEST_ASSERT_EQUAL_HEX32(controls::color::AMBER, layout[12].color);
    // a header button without a color takes the header's gold
    TEST_ASSERT_FALSE(layout[13].right);
    TEST_ASSERT_EQUAL_STRING("", layout[13].symbol);
    TEST_ASSERT_EQUAL_HEX32(controls::color::GOLD, layout[13].color);
    TEST_ASSERT_EQUAL(WidgetKind::TILE, layout[14].kind);
    TEST_ASSERT_EQUAL(controls::Tone::FAULT, layout[14].tone);
    TEST_ASSERT_EQUAL_STRING("tiles", layout[14].repeat);
    TEST_ASSERT_TRUE(layout[14].floating);
    TEST_ASSERT_EQUAL(WidgetKind::PLAQUE, layout[15].kind);
    TEST_ASSERT_EQUAL_INT32(30, layout[15].padding.left);
    TEST_ASSERT_EQUAL_INT32(30, layout[15].padding.bottom);
    TEST_ASSERT_EQUAL(WidgetKind::SCROLL_LIST, layout[16].kind);
    TEST_ASSERT_EQUAL_INT32(194, layout[16].height);
    TEST_ASSERT_EQUAL_UINT16(1, layout.find("box") + 1);
    TEST_ASSERT_EQUAL_UINT16(SlideLayout::NONE, layout.find("nothing"));
}

// mistakes: each mistake of a file is reported once with its line and column, and the rest of the
// file reads.
void testMistakes() {
    const char* yaml = "page:\n"                         // 1
                       "  - label:\n"                    // 2
                       "      size: 3\n"                 // 3
                       "      x: 9999\n"                 // 4
                       "      h_align: middle\n"         // 5
                       "      color: pink\n"             // 6
                       "      font: comic\n"             // 7
                       "      width: 50px\n"             // 8
                       "      wrap: maybe\n"             // 9
                       "  - sunburst_background: {}\n"   // 10
                       "  - rect:\n"                     // 11
                       "      on_press: go\n"            // 12
                       "  - wheel: {}\n"                 // 13
                       "  - name: nameless\n"            // 14
                       "  - label:\n"                    // 15
                       "      text: fine\n"              // 16
                       "      animate: {to: 3}\n"        // 17
                       "title: none\n";                  // 18
    TEST_ASSERT_FALSE(read(yaml, SlideReader::Format::SLIDE));
    TEST_ASSERT_EQUAL_UINT8(12, problems.count);
    expectProblem(0, 18, 1, "a page holds its widgets under page");
    expectProblem(1, 4, 7, "x takes a whole number from -640 to 640");
    expectProblem(2, 5, 7, "h_align \"middle\" unknown");
    expectProblem(3, 6, 7, "color \"pink\" is none of the palette's");
    expectProblem(4, 8, 7, "width takes pixels");
    expectProblem(5, 9, 7, "wrap is true or false");
    // the font is read once the widget's keys are, so its mistake follows theirs
    expectProblem(6, 7, 7, "font \"comic\" is none of display, mono, text and text_bold");
    expectProblem(7, 10, 5, "sunburst_background belongs to a host's layout");
    expectProblem(8, 12, 7, "on_press belongs to a host's layout");
    expectProblem(9, 13, 5, "wheel is no kind of widget");
    expectProblem(10, 14, 5, "name is no kind of widget");
    expectProblem(11, 17, 7, "an animation needs property and ms");
    // the label, the rect and the second label read, each with what was right in it
    TEST_ASSERT_EQUAL_UINT16(3, layout.size());
    TEST_ASSERT_EQUAL(WidgetKind::LABEL, layout[0].kind);
    TEST_ASSERT_EQUAL_INT32(0, layout[0].x);
    TEST_ASSERT_EQUAL(WidgetKind::RECT, layout[1].kind);
    TEST_ASSERT_EQUAL_STRING("", layout[1].onPress);
    TEST_ASSERT_EQUAL_STRING("fine", layout[2].text);
    TEST_ASSERT_EQUAL(AnimatedProperty::NONE, layout[2].animate.property);

    // A header button outside a header, a list and a touch mark in a game's slide and a pager
    // without bulbs are each reported.
    TEST_ASSERT_FALSE(read("page:\n"
                           "  - header_button: {}\n"
                           "  - tile: {repeat: tiles}\n"
                           "  - touch_mark: {}\n"
                           "  - pager: {pages: 0}\n",
                           SlideReader::Format::SLIDE));
    TEST_ASSERT_EQUAL_UINT8(4, problems.count);
    expectProblem(0, 2, 0, "a header_button stands among a header's children");
    expectProblem(1, 3, 0, "repeat belongs to a host's layout");
    expectProblem(2, 4, 0, "touch_mark belongs to a host's layout");
    expectProblem(3, 5, 0, "pages takes a whole number from 1 to 16");
    TEST_ASSERT_EQUAL_UINT16(2, layout.size());
    TEST_ASSERT_EQUAL_STRING("", layout[0].repeat);
    TEST_ASSERT_EQUAL_UINT8(1, layout[1].pages);
}

// roots: a page holds its widgets under page and a template its widget under template, and a
// widget is one kind with its keys.
void testRoots() {
    TEST_ASSERT_TRUE(read("page:\n  - rect:\n  - label: {text: a}\n", SlideReader::Format::SLIDE));
    TEST_ASSERT_EQUAL_UINT16(2, layout.size());
    TEST_ASSERT_EQUAL(WidgetKind::RECT, layout[0].kind);
    TEST_ASSERT_EQUAL_STRING("a", layout[1].text);
    TEST_ASSERT_TRUE(read("template:\n  stack:\n    children:\n      - label: {text: a}\n",
                          SlideReader::Format::TEMPLATE));
    TEST_ASSERT_EQUAL_UINT16(2, layout.size());
    TEST_ASSERT_EQUAL_UINT16(2, layout[0].end);
    TEST_ASSERT_EQUAL_UINT8(1, layout[1].depth);

    // Each root a format does not take is reported once at its line.
    struct Root {
        const char* yaml;
        SlideReader::Format format;
        const char* text;
    };
    const Root roots[] = {
        {"widgets:\n  - label: {}\n", SlideReader::Format::SLIDE, "under page"},
        {"template:\n  label: {}\n", SlideReader::Format::HOST, "under page"},
        {"page:\n  - label: {}\n", SlideReader::Format::TEMPLATE, "under template"},
        {"widgets:\n  - label: {}\n", SlideReader::Format::TEMPLATE, "under template"},
    };
    for (const Root& r : roots) {
        TEST_ASSERT_FALSE_MESSAGE(read(r.yaml, r.format), r.yaml);
        TEST_ASSERT_EQUAL_UINT8_MESSAGE(1, problems.count, r.yaml);
        expectProblem(0, 1, 1, r.text);
        TEST_ASSERT_EQUAL_UINT16(0, layout.size());
    }
    TEST_ASSERT_FALSE(read("page: {label: {}}\n", SlideReader::Format::SLIDE));
    TEST_ASSERT_EQUAL_UINT8(1, problems.count);
    expectProblem(0, 1, 1, "page is a list of widgets");

    // A widget of two kinds, of a value, of keys that are no section and of a list are each
    // reported, and the widgets that are right read.
    TEST_ASSERT_FALSE(read("page:\n"                   // 1
                           "  - label: {text: a}\n"    // 2
                           "    rect: {}\n"            // 3
                           "  - label\n"               // 4
                           "  - label: big\n"          // 5
                           "  - rect: [1, 2]\n"        // 6
                           "  - label: {text: b}\n",   // 7
                           SlideReader::Format::SLIDE));
    TEST_ASSERT_EQUAL_UINT8(4, problems.count);
    expectProblem(0, 2, 5, "a widget is one kind with its keys");
    expectProblem(1, 4, 5, "a widget is one kind with its keys");
    expectProblem(2, 5, 5, "a label holds a section of keys");
    expectProblem(3, 6, 5, "a rect holds a section of keys");
    TEST_ASSERT_EQUAL_UINT16(1, layout.size());
    TEST_ASSERT_EQUAL_STRING("b", layout[0].text);
    TEST_ASSERT_FALSE(read("template:\n  - label: {}\n", SlideReader::Format::TEMPLATE));
    TEST_ASSERT_EQUAL_UINT8(1, problems.count);
    expectProblem(0, 1, 0, "a widget is one kind with its keys");
}

// room: a widget past the layout's room and a text past its room for text are each reported.
void testRoom() {
    SlideWidget small[2];
    char smallText[12];
    SlideLayout tight(small, 2, smallText, sizeof smallText);
    const char* yaml = "page:\n"
                       "  - label: {text: short}\n"
                       "  - label: {text: far too long}\n"
                       "  - label: {text: x}\n";
    TEST_ASSERT_FALSE(read(yaml, SlideReader::Format::SLIDE, tight));
    TEST_ASSERT_EQUAL_UINT8(2, problems.count);
    expectProblem(0, 3, 0, "no room for the text");
    expectProblem(1, 4, 0, "holds no more widgets");
    TEST_ASSERT_EQUAL_UINT16(2, tight.size());
    TEST_ASSERT_EQUAL_STRING("short", tight[0].text);
    TEST_ASSERT_EQUAL_STRING("", tight[1].text);
}

// frame-room: an animation's frames take places in the room for text, and a frame past it is
// reported.
void testFrameRoom() {
    SlideWidget one[1];
    // Room for the names and the places of two frames, rounded up to a frame's place.
    constexpr size_t PLACE = sizeof(const char*);
    constexpr size_t TWO = 2 * (sizeof "a.bin" + PLACE);
    alignas(const char*) char text[(TWO + PLACE - 1) / PLACE * PLACE];
    SlideLayout tight(one, 1, text, sizeof text);
    TEST_ASSERT_FALSE(read("page:\n"
                           "  - animation: {frames: [a.bin, b.bin, c.bin], frame_ms: 100}\n",
                           SlideReader::Format::SLIDE, tight));
    TEST_ASSERT_EQUAL_UINT8(1, problems.count);
    expectProblem(0, 2, 0, "no room for the frame \"c.bin\"");
    TEST_ASSERT_EQUAL_UINT16(2, tight.frameTotal());
    TEST_ASSERT_EQUAL_UINT8(2, tight[0].frames);
    TEST_ASSERT_EQUAL_STRING("a.bin", tight.frame(tight[0].firstFrame));
    TEST_ASSERT_EQUAL_STRING("b.bin", tight.frame(tight[0].firstFrame + 1));
    TEST_ASSERT_EQUAL_STRING("", tight.frame(2));
}

// move-widgets: a layout's widgets move down in their memory in their order, and their room ends at
// them.
void testMoveWidgets() {
    SlideWidget room[5];
    char text[16];
    SlideLayout moving(&room[2], 3, text, sizeof text);
    TEST_ASSERT_TRUE(read("page:\n"
                          "  - label: {text: a}\n"
                          "  - label: {text: b}\n"
                          "  - label: {text: c}\n",
                          SlideReader::Format::SLIDE, moving));
    moving.moveWidgets(&room[0]);
    TEST_ASSERT_EQUAL_UINT16(3, moving.size());
    TEST_ASSERT_EQUAL_STRING("a", room[0].text);
    TEST_ASSERT_EQUAL_STRING("b", room[1].text);
    TEST_ASSERT_EQUAL_STRING("c", room[2].text);
    TEST_ASSERT_EQUAL_PTR(&room[2], &moving[2]);
    TEST_ASSERT_NULL(moving.add());
}

// depth: widgets deeper than a tree holds are reported, and those above them read.
void testDepth() {
    static char yaml[FILE_BYTES];
    size_t at = 0;
    at += size_t(snprintf(yaml + at, sizeof yaml - at, "page: "));
    const uint8_t levels = SlideReader::DEPTH + 1;
    for (uint8_t i = 0; i < levels; ++i) {
        at += size_t(snprintf(yaml + at, sizeof yaml - at, "[{stack: {name: s%u%s", unsigned(i),
                              i + 1 < levels ? ", children: " : ""));
    }
    for (uint8_t i = 0; i < levels; ++i) {
        at += size_t(snprintf(yaml + at, sizeof yaml - at, "}}]"));
    }
    snprintf(yaml + at, sizeof yaml - at, "\n");
    read(yaml);
    TEST_ASSERT_EQUAL_UINT8(1, problems.count);
    TEST_ASSERT_NOT_NULL(strstr(problems.texts[0], "deeper than"));
    TEST_ASSERT_EQUAL_UINT16(SlideReader::DEPTH, layout.size());
    TEST_ASSERT_EQUAL_UINT8(SlideReader::DEPTH - 1, layout[SlideReader::DEPTH - 1].depth);
    TEST_ASSERT_EQUAL_UINT16(SlideReader::DEPTH, layout[0].end);
}

const char* const BUILD = "page:\n"
                          "  - rect:\n"
                          "      name: box\n"
                          "      x: 10\n"
                          "      y: 20\n"
                          "      width: 100\n"
                          "      height: 50\n"
                          "      color: velvet\n"
                          "      children:\n"
                          "        - label:\n"
                          "            name: caption\n"
                          "            text: HELLO\n"
                          "            font: display\n"
                          "            size: 20\n"
                          "            color: gold\n"
                          "            h_align: center\n"
                          "            v_align: center\n"
                          "  - stack:\n"
                          "      name: column\n"
                          "      gap: 4\n"
                          "      y: 100\n"
                          "      width: 200\n"
                          "      children:\n"
                          "        - rect: {name: a, width: 20, height: 10}\n"
                          "        - rect: {name: b, width: 20, height: 10, margin: [0, 3, 0, 0]}\n"
                          "  - label: {name: ghost, text: x, hidden: true}\n";

// build: the widgets become objects in their places and parents, a stack lines its widgets up, a
// hidden widget is built hidden, and each object is found by its name.
void testBuild() {
    Context context;
    Rig rig;
    TEST_ASSERT_TRUE(read(BUILD));
    TEST_ASSERT_EQUAL_UINT16(6, slide.build(rig.parent, layout, context));
    run(STEP_MS);
    lv_obj_t* box = slide.object("box");
    TEST_ASSERT_NOT_NULL(box);
    TEST_ASSERT_EQUAL_PTR(rig.parent, lv_obj_get_parent(box));
    lv_area_t a;
    lv_obj_get_coords(box, &a);
    TEST_ASSERT_EQUAL_INT32(10, a.x1);
    TEST_ASSERT_EQUAL_INT32(20, a.y1);
    TEST_ASSERT_EQUAL_INT32(100, lv_obj_get_width(box));
    TEST_ASSERT_EQUAL_INT32(50, lv_obj_get_height(box));
    TEST_ASSERT_EQUAL_HEX32(controls::color::VELVET,
                            hex(lv_obj_get_style_bg_color(box, LV_PART_MAIN)));
    lv_obj_t* caption = slide.object("caption");
    TEST_ASSERT_EQUAL_PTR(box, lv_obj_get_parent(caption));
    TEST_ASSERT_EQUAL_STRING("HELLO", lv_label_get_text(caption));
    TEST_ASSERT_EQUAL_PTR(&archivo_black_20, lv_obj_get_style_text_font(caption, LV_PART_MAIN));
    lv_area_t c;
    lv_obj_get_coords(caption, &c);
    TEST_ASSERT_INT32_WITHIN(1, (a.x1 + a.x2) / 2, (c.x1 + c.x2) / 2);
    TEST_ASSERT_INT32_WITHIN(1, (a.y1 + a.y2) / 2, (c.y1 + c.y2) / 2);
    lv_area_t first;
    lv_area_t second;
    lv_obj_get_coords(slide.object("a"), &first);
    lv_obj_get_coords(slide.object("b"), &second);
    TEST_ASSERT_EQUAL_INT32(100, first.y1);
    TEST_ASSERT_EQUAL_INT32(100 + 10 + 4 + 3, second.y1);
    TEST_ASSERT_EQUAL_PTR(slide.object("column"), lv_obj_get_parent(slide.object("b")));
    TEST_ASSERT_TRUE(lv_obj_is_hidden(slide.object("ghost")));
    TEST_ASSERT_FALSE(lv_obj_is_hidden(box));
    TEST_ASSERT_NULL(slide.object("nothing"));
}

// large: a layout of many widgets builds every one, and the slide finds the last of them.
void testLarge() {
    constexpr uint16_t MANY = 120;   // more than any host's layout holds
    static SlideWidget many[MANY];
    static char manyText[16];
    SlideLayout big(many, MANY, manyText, sizeof manyText);
    for (uint16_t i = 0; i < MANY; ++i) {
        SlideWidget* w = big.add();
        TEST_ASSERT_NOT_NULL(w);
        w->width = 2;
        w->height = 2;
    }
    big[MANY - 1].name = big.keep("last", 4);
    Context context;
    Rig rig;
    TEST_ASSERT_EQUAL_UINT16(MANY, slide.build(rig.parent, big, context));
    TEST_ASSERT_EQUAL_UINT32(MANY, lv_obj_get_child_count(rig.parent));
    TEST_ASSERT_NOT_NULL(slide.object(MANY - 1));
    TEST_ASSERT_EQUAL_PTR(slide.object(MANY - 1), slide.object("last"));
    TEST_ASSERT_NULL(slide.object(MANY));
    // A smaller layout built after it leaves no place of the larger one.
    TEST_ASSERT_TRUE(read(BUILD));
    slide.build(rig.parent, layout, context);
    TEST_ASSERT_NOT_NULL(slide.object(uint16_t(0)));
    TEST_ASSERT_NULL(slide.object(MANY - 1));
}

// Skips the widget box, makes the rect a taller and writes into the label ghost, and notes each
// widget it is asked for.
struct Adjusting : Context {
    uint8_t asked = 0;
    void adjust(SlideWidget& w, uint16_t item) override {
        ++asked;
        TEST_ASSERT_EQUAL_UINT16(0, item);
        if (w.is("box")) {
            w.skip = true;
        } else if (w.is("a")) {
            w.height = 30;
        } else if (w.is("ghost")) {
            w.text = "CHANGED";
        }
    }
};

// adjust: a build takes each widget as its context changes it. A skipped widget is not built,
// with the widgets inside it, and the layout stays as it was read.
void testAdjust() {
    Adjusting adjusting;
    Rig rig;
    TEST_ASSERT_TRUE(read(BUILD));
    TEST_ASSERT_EQUAL_UINT16(4, slide.build(rig.parent, layout, adjusting));
    // The box's label is not asked for, since the box with its widgets is left out.
    TEST_ASSERT_EQUAL_UINT8(layout.size() - 1, adjusting.asked);
    TEST_ASSERT_NULL(slide.object("box"));
    TEST_ASSERT_NULL(slide.object("caption"));
    TEST_ASSERT_NOT_NULL(slide.object("column"));
    TEST_ASSERT_EQUAL_PTR(slide.object("column"), lv_obj_get_child(rig.parent, 0));
    TEST_ASSERT_EQUAL_STRING("CHANGED", lv_label_get_text(slide.object("ghost")));
    lv_obj_update_layout(rig.parent);
    TEST_ASSERT_EQUAL_INT32(30, lv_obj_get_height(slide.object("a")));
    TEST_ASSERT_FALSE(layout.named("box")->skip);
    TEST_ASSERT_EQUAL_INT32(10, layout.named("a")->height);
    TEST_ASSERT_EQUAL_STRING("x", layout.named("ghost")->text);
    Context plain;
    TEST_ASSERT_EQUAL_UINT16(6, slide.build(rig.parent, layout, plain));
    TEST_ASSERT_NOT_NULL(slide.object("caption"));
    TEST_ASSERT_EQUAL_STRING("x", lv_label_get_text(slide.object("ghost")));
}

// values: a label shows each value its braces name and follows its changes, a percent sign in its
// text stays, and a name without a value stays as written.
void testValues() {
    Context context;
    Rig rig;
    TEST_ASSERT_TRUE(read("page:\n"
                          "  - label: {name: score, text: \"Score {score} pts\"}\n"
                          "  - label: {name: player, text: \"{player} plays\"}\n"
                          "  - label: {name: none, text: \"{nothing}\"}\n"
                          "  - label: {name: share, text: \"100% of {score}%\"}\n"
                          "  - label: {name: both, text: \"{player}: {score} of {score}!\"}\n"
                          "  - label: {name: mixed, text: \"{gone} {score} {open\"}\n"));
    slide.build(rig.parent, layout, context);
    TEST_ASSERT_EQUAL_STRING("Score 12 pts", lv_label_get_text(slide.object("score")));
    TEST_ASSERT_EQUAL_STRING("ADA plays", lv_label_get_text(slide.object("player")));
    TEST_ASSERT_EQUAL_STRING("{nothing}", lv_label_get_text(slide.object("none")));
    TEST_ASSERT_EQUAL_STRING("100% of 12%", lv_label_get_text(slide.object("share")));
    TEST_ASSERT_EQUAL_STRING("ADA: 12 of 12!", lv_label_get_text(slide.object("both")));
    TEST_ASSERT_EQUAL_STRING("{gone} 12 {open", lv_label_get_text(slide.object("mixed")));
    lv_subject_set_int(context.score, 340);
    TEST_ASSERT_EQUAL_STRING("ADA: 340 of 340!", lv_label_get_text(slide.object("both")));
    lv_subject_set_string(context.player, "BOB");
    TEST_ASSERT_EQUAL_STRING("BOB: 340 of 340!", lv_label_get_text(slide.object("both")));
    TEST_ASSERT_EQUAL_STRING("{gone} 340 {open", lv_label_get_text(slide.object("mixed")));
    TEST_ASSERT_EQUAL_STRING("Score 340 pts", lv_label_get_text(slide.object("score")));
    TEST_ASSERT_EQUAL_STRING("BOB plays", lv_label_get_text(slide.object("player")));
    TEST_ASSERT_EQUAL_STRING("100% of 340%", lv_label_get_text(slide.object("share")));
}

// pictures: an image, an animation and a video ask the context for their files, an animation shows
// its pictures one after another, and a missing picture keeps its place.
void testPictures() {
    Context context;
    Rig rig;
    TEST_ASSERT_TRUE(read("page:\n"
                          "  - image: {name: logo, file: logo.bin}\n"
                          "  - image: {name: gone, file: missing.bin}\n"
                          "  - animation: {name: spin, frames: [f0.bin, f1.bin, f2.bin], "
                          "frame_ms: 100}\n"
                          "  - video: {name: film, file: intro, loop: false, width: 160, "
                          "height: 120}\n"));
    slide.build(rig.parent, layout, context);
    TEST_ASSERT_EQUAL_UINT8(5, context.pictureCount);
    TEST_ASSERT_EQUAL_STRING("logo.bin", context.pictures[0]);
    TEST_ASSERT_EQUAL_STRING("missing.bin", context.pictures[1]);
    TEST_ASSERT_EQUAL_STRING("f2.bin", context.pictures[4]);
    TEST_ASSERT_NOT_NULL(slide.object("gone"));
    TEST_ASSERT_EQUAL_PTR(rig.parent, lv_obj_get_parent(slide.object("gone")));
    TEST_ASSERT_EQUAL_STRING("intro", context.videoName);
    TEST_ASSERT_FALSE(context.videoLoop);
    TEST_ASSERT_EQUAL_PTR(slide.object("film"), context.videoViewport);
    TEST_ASSERT_EQUAL_INT32(160, lv_obj_get_width(slide.object("film")));
    lv_obj_t* spin = slide.object("spin");
    TEST_ASSERT_EQUAL_UINT32(3, lv_obj_get_child_count(spin));
    TEST_ASSERT_FALSE(lv_obj_is_hidden(lv_obj_get_child(spin, 0)));
    TEST_ASSERT_TRUE(lv_obj_is_hidden(lv_obj_get_child(spin, 1)));
    run(150);
    TEST_ASSERT_TRUE(lv_obj_is_hidden(lv_obj_get_child(spin, 0)));
    TEST_ASSERT_FALSE(lv_obj_is_hidden(lv_obj_get_child(spin, 1)));
    TEST_ASSERT_TRUE(lv_obj_is_hidden(lv_obj_get_child(spin, 2)));
}

// animate: an animation moves its property from the start to the target over its time.
void testAnimate() {
    Context context;
    Rig rig;
    TEST_ASSERT_TRUE(read("page:\n"
                          "  - rect: {name: mover, width: 10, height: 10, "
                          "animate: {property: x, from: 0, to: 100, ms: 200}}\n"));
    slide.build(rig.parent, layout, context);
    lv_obj_t* mover = slide.object("mover");
    TEST_ASSERT_EQUAL_INT32(0, lv_obj_get_x(mover));
    run(100);
    TEST_ASSERT_INT32_WITHIN(20, 50, lv_obj_get_x(mover));
    run(150);
    TEST_ASSERT_EQUAL_INT32(100, lv_obj_get_x(mover));
}

// ease: an animation eased in starts slow and one eased out starts fast.
void testEase() {
    Context context;
    Rig rig;
    TEST_ASSERT_TRUE(read("page:\n"
                          "  - rect: {name: in, width: 10, height: 10, "
                          "animate: {property: x, from: 0, to: 100, ms: 200, ease: in}}\n"
                          "  - rect: {name: out, width: 10, height: 10, "
                          "animate: {property: x, from: 0, to: 100, ms: 200, ease: out}}\n"));
    TEST_ASSERT_TRUE(layout[0].animate.ease == Ease::IN);
    TEST_ASSERT_TRUE(layout[1].animate.ease == Ease::OUT);
    slide.build(rig.parent, layout, context);
    run(100);
    TEST_ASSERT_TRUE(lv_obj_get_x(slide.object("in")) < 40);
    TEST_ASSERT_TRUE(lv_obj_get_x(slide.object("out")) > 55);
    run(150);
    TEST_ASSERT_EQUAL_INT32(100, lv_obj_get_x(slide.object("in")));
    TEST_ASSERT_EQUAL_INT32(100, lv_obj_get_x(slide.object("out")));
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

// missed: a build into no parent and one without room in LVGL's heap count the widgets they miss,
// and a whole build misses none.
void testMissed() {
    Context context;
    Rig rig;
    TEST_ASSERT_TRUE(read("page:\n"
                          "  - rect: {name: a, width: 10, height: 10}\n"
                          "  - label: {name: b, text: B}\n"));
    TEST_ASSERT_EQUAL_UINT16(0, slide.build(nullptr, layout, context));
    TEST_ASSERT_EQUAL_UINT16(2, slide.missed());
    TEST_ASSERT_EQUAL_UINT16(2, slide.build(rig.parent, layout, context));
    TEST_ASSERT_EQUAL_UINT16(0, slide.missed());
    {
        FullHeap full;
        slide.build(rig.parent, layout, context);
        TEST_ASSERT_TRUE(slide.missed() > 0);
    }
    slide.forget();
    TEST_ASSERT_EQUAL_UINT16(0, slide.missed());
}

// Counts how often a play() tells its user.
static void countDone(void* user) {
    ++*static_cast<uint8_t*>(user);
}

// transitions: a transition is read with its name and its widget, a name holds one animation or a
// list, a play starts it by its name from where its widget stands, tells its user once the last
// ends, and a later play or a stop stops it.
void testTransitions() {
    Context context;
    Rig rig;
    TEST_ASSERT_TRUE(read("page:\n"
                          "  - rect:\n"
                          "      name: door\n"
                          "      width: 10\n"
                          "      height: 10\n"
                          "      x: 4\n"
                          "      transitions:\n"
                          "        close: {property: x, to: 100, ms: 200}\n"
                          "        open: {property: x, from: 50, to: 0, ms: 100, delay: 100}\n"
                          "  - rect:\n"
                          "      name: lamp\n"
                          "      transitions:\n"
                          "        close: {property: opacity, to: 0, ms: 100}\n"
                          "  - rect:\n"
                          "      name: flap\n"
                          "      width: 10\n"
                          "      height: 10\n"
                          "      transitions:\n"
                          "        swing:\n"
                          "          - {property: width, to: 30, ms: 100}\n"
                          "          - {property: height, to: 40, ms: 100}\n"));
    TEST_ASSERT_EQUAL_UINT8(5, layout.transitionTotal());
    TEST_ASSERT_EQUAL_STRING("close", layout.transition(0).name);
    TEST_ASSERT_EQUAL_UINT16(0, layout.transition(1).widget);
    TEST_ASSERT_EQUAL_STRING("open", layout.transition(1).name);
    TEST_ASSERT_TRUE(layout.transition(1).move.hasFrom);
    TEST_ASSERT_FALSE(layout.transition(0).move.hasFrom);
    TEST_ASSERT_EQUAL_UINT16(1, layout.transition(2).widget);
    TEST_ASSERT_TRUE(layout.transition(2).move.property == AnimatedProperty::OPACITY);
    // a list under one name gives a transition for each of its animations
    TEST_ASSERT_EQUAL_STRING("swing", layout.transition(3).name);
    TEST_ASSERT_EQUAL_STRING("swing", layout.transition(4).name);
    TEST_ASSERT_EQUAL_UINT16(2, layout.transition(4).widget);
    TEST_ASSERT_TRUE(layout.transition(4).move.property == AnimatedProperty::HEIGHT);
    slide.build(rig.parent, layout, context);
    lv_obj_t* door = slide.object("door");
    lv_obj_t* lamp = slide.object("lamp");
    TEST_ASSERT_EQUAL_UINT32(200, slide.length("close"));
    TEST_ASSERT_EQUAL_UINT32(200, slide.length("open"));
    TEST_ASSERT_EQUAL_UINT32(0, slide.length("none"));
    // The door closes from where it stands and tells once both have ended.
    uint8_t done = 0;
    slide.play("close", false, countDone, &done);
    run(100);
    TEST_ASSERT_INT32_WITHIN(10, 52, lv_obj_get_x(door));
    TEST_ASSERT_EQUAL_UINT8(0, done);
    run(150);
    TEST_ASSERT_EQUAL_INT32(100, lv_obj_get_x(door));
    TEST_ASSERT_EQUAL_UINT8(0, lv_obj_get_style_opa(lamp, LV_PART_MAIN));
    TEST_ASSERT_EQUAL_UINT8(1, done);
    // A transition with a start stands there through its delay.
    slide.play("open");
    run(50);
    TEST_ASSERT_EQUAL_INT32(50, lv_obj_get_x(door));
    run(200);
    TEST_ASSERT_EQUAL_INT32(0, lv_obj_get_x(door));
    // Now puts the door at its target and tells at once, as does a name without transitions.
    slide.play("close", true, countDone, &done);
    TEST_ASSERT_EQUAL_INT32(100, lv_obj_get_style_x(door, LV_PART_MAIN));
    TEST_ASSERT_EQUAL_UINT8(2, done);
    slide.play("none", false, countDone, &done);
    TEST_ASSERT_EQUAL_UINT8(3, done);
    // A later play stops the door, and the earlier play tells no one.
    slide.play("open", false, countDone, &done);
    run(150);
    slide.play("close");
    run(300);
    TEST_ASSERT_EQUAL_INT32(100, lv_obj_get_x(door));
    TEST_ASSERT_EQUAL_UINT8(3, done);
    // The lamp's earlier play waits on and tells no one after a play that moves only the door.
    slide.play("close", false, countDone, &done);
    slide.play("open");
    run(300);
    TEST_ASSERT_EQUAL_UINT8(3, done);
    // The animations of a list run together.
    slide.play("swing", true);
    TEST_ASSERT_EQUAL_INT32(30, lv_obj_get_style_width(slide.object("flap"), LV_PART_MAIN));
    TEST_ASSERT_EQUAL_INT32(40, lv_obj_get_style_height(slide.object("flap"), LV_PART_MAIN));
    // A stop leaves the door where the play has moved it, and the play tells no one.
    slide.play("open", true);
    slide.play("close", false, countDone, &done);
    run(100);
    slide.stop("close");
    const int32_t stopped = lv_obj_get_style_x(door, LV_PART_MAIN);
    TEST_ASSERT_TRUE(stopped > 0 && stopped < 100);
    run(300);
    TEST_ASSERT_EQUAL_INT32(stopped, lv_obj_get_style_x(door, LV_PART_MAIN));
    TEST_ASSERT_EQUAL_UINT8(3, done);
}

// transition mistakes: transitions in a game's slide, transitions that are not a section, a
// transition without its time and one past the layout's room are each reported.
void testTransitionMistakes() {
    TEST_ASSERT_FALSE(read("page:\n"
                           "  - rect:\n"
                           "      transitions:\n"
                           "        close: {property: x, to: 1, ms: 9}\n",
                           SlideReader::Format::SLIDE));
    TEST_ASSERT_EQUAL_UINT8(1, problems.count);
    expectProblem(0, 3, 7, "transitions belongs to a host's layout");
    TEST_ASSERT_FALSE(read("page:\n"
                           "  - rect:\n"
                           "      transitions: 3\n"
                           "  - rect:\n"
                           "      transitions:\n"
                           "        close: {property: x, to: 1}\n"
                           "        open: {property: x, to: 1, ms: 9}\n"));
    TEST_ASSERT_EQUAL_UINT8(2, problems.count);
    expectProblem(0, 3, 0, "transitions is a section");
    expectProblem(1, 6, 0, "an animation needs property and ms");
    TEST_ASSERT_EQUAL_UINT8(1, layout.transitionTotal());
    SlideWidget room[2];
    char text[64];
    SlideTransition one[1];
    SlideLayout small(room, 2, text, sizeof text, one, 1);
    TEST_ASSERT_FALSE(read("page:\n"
                           "  - rect:\n"
                           "      transitions:\n"
                           "        close: {property: x, to: 1, ms: 9}\n"
                           "        open: {property: x, to: 1, ms: 9}\n",
                           SlideReader::Format::HOST, small));
    TEST_ASSERT_EQUAL_UINT8(1, problems.count);
    expectProblem(0, 5, 0, "no room for the transition open");
    TEST_ASSERT_EQUAL_UINT8(1, small.transitionTotal());
}

// controls: a host's button, card, bulb, sunburst background and backdrop take their parameters.
void testControls() {
    Context context;
    Rig rig;
    TEST_ASSERT_TRUE(read("page:\n"
                          "  - sunburst_background: {name: background, dim: false}\n"
                          "  - backdrop:\n"
                          "      name: cover\n"
                          "      shade: false\n"
                          "      children:\n"
                          "        - card:\n"
                          "            name: card\n"
                          "            tone: fault\n"
                          "            title: TWO FAULTS\n"
                          "            width: 200\n"
                          "            height: 120\n"
                          "            h_align: center\n"
                          "            v_align: center\n"
                          "            children:\n"
                          "              - bulb: {name: bulb, light: failed, x: 8, y: 40}\n"
                          "              - button: {name: yes, plaque: red, text: YES, "
                          "width: 90, h_align: center, v_align: bottom, margin: [0, 0, 0, 8]}\n"));
    TEST_ASSERT_EQUAL_UINT16(5, slide.build(rig.parent, layout, context));
    run(STEP_MS);
    lv_obj_t* cover = slide.object("cover");
    TEST_ASSERT_EQUAL_INT32(W, lv_obj_get_width(cover));
    TEST_ASSERT_EQUAL_INT32(H, lv_obj_get_height(cover));
    TEST_ASSERT_TRUE(lv_obj_is_clickable(cover));
    TEST_ASSERT_EQUAL_UINT8(LV_OPA_TRANSP, lv_obj_get_style_bg_opa(cover, LV_PART_MAIN));
    TEST_ASSERT_EQUAL_INT32(W, lv_obj_get_width(slide.object("background")));
    lv_obj_t* card = slide.object("card");
    TEST_ASSERT_EQUAL_PTR(cover, lv_obj_get_parent(card));
    TEST_ASSERT_EQUAL_INT32(200, lv_obj_get_width(card));
    TEST_ASSERT_EQUAL_INT32(120, lv_obj_get_height(card));
    lv_area_t a;
    lv_obj_get_coords(card, &a);
    TEST_ASSERT_EQUAL_INT32((W - 200) / 2, a.x1);
    TEST_ASSERT_EQUAL_HEX32(controls::color::NEON,
                            hex(lv_obj_get_style_border_color(card, LV_PART_MAIN)));
    lv_obj_t* title = lv_obj_get_child(lv_obj_get_child(card, 0), -1);
    TEST_ASSERT_EQUAL_STRING("TWO FAULTS", lv_label_get_text(title));
    lv_obj_t* yes = slide.object("yes");
    TEST_ASSERT_EQUAL_INT32(controls::TARGET_PX, lv_obj_get_height(yes));
    TEST_ASSERT_EQUAL_INT32(90, lv_obj_get_width(yes));
    TEST_ASSERT_EQUAL_STRING("YES", lv_label_get_text(lv_obj_get_child(yes, 0)));
    TEST_ASSERT_EQUAL_HEX32(controls::color::CABINET,
                            hex(lv_obj_get_style_bg_grad_color(yes, LV_PART_MAIN)));
    TEST_ASSERT_EQUAL_PTR(card, lv_obj_get_parent(slide.object("bulb")));
}

// inputs: a row shows its title and its detail in its color, a switch stands on, a level shows its
// name and its value, a progress bar stands at its value, a pager lights the bulb it shows, a label
// shows its symbol before its text at its scale, and a touch mark is 25 px square.
void testInputs() {
    Context context;
    Rig rig;
    TEST_ASSERT_TRUE(
        read("page:\n"
             "  - row: {name: row, title: Scoop, detail: Not recorded, color: amber, width: 300}\n"
             "  - row: {name: plain, title: Service, detail: Set up, width: 300, height: 50}\n"
             "  - toggle: {name: switch, text: Boot film, on: true, width: 300}\n"
             "  - level: {name: level, text: MUSIC, fill: light, value: 40, width: 300}\n"
             "  - progress: {name: bar, value: 30, width: 200}\n"
             "  - pager: {name: pager, pages: 4, shown: 2}\n"
             "  - label: {name: icon, symbol: volume, text: Sound, scale: 200}\n"
             "  - touch_mark: {name: mark}\n"));
    TEST_ASSERT_EQUAL_UINT16(8, slide.build(rig.parent, layout, context));
    run(STEP_MS);
    lv_obj_t* row = slide.object("row");
    TEST_ASSERT_EQUAL_INT32(300, lv_obj_get_width(row));
    TEST_ASSERT_EQUAL_INT32(controls::TARGET_PX, lv_obj_get_height(row));
    lv_obj_t* detail = lv_obj_get_child(row, 0);
    TEST_ASSERT_EQUAL_STRING("Not recorded", lv_label_get_text(detail));
    TEST_ASSERT_EQUAL_HEX32(controls::color::AMBER,
                            hex(lv_obj_get_style_text_color(detail, LV_PART_MAIN)));
    TEST_ASSERT_EQUAL_STRING("Scoop", lv_label_get_text(lv_obj_get_child(row, 1)));
    // a row's detail is muted where the file names no color
    lv_obj_t* plain = slide.object("plain");
    TEST_ASSERT_EQUAL_INT32(50, lv_obj_get_height(plain));
    TEST_ASSERT_EQUAL_HEX32(controls::color::MUTED, hex(lv_obj_get_style_text_color(
                                                        lv_obj_get_child(plain, 0), LV_PART_MAIN)));
    TEST_ASSERT_TRUE(controls::isOn(slide.object("switch")));
    TEST_ASSERT_EQUAL_INT32(controls::TARGET_PX, lv_obj_get_height(slide.object("switch")));
    lv_obj_t* level = slide.object("level");
    TEST_ASSERT_EQUAL_INT32(40, lv_slider_get_value(controls::levelTrack(level)));
    TEST_ASSERT_EQUAL_STRING("MUSIC", lv_label_get_text(lv_obj_get_child(level, 0)));
    lv_obj_t* bar = slide.object("bar");
    TEST_ASSERT_EQUAL_INT32(30, lv_bar_get_value(bar));
    TEST_ASSERT_EQUAL_INT32(200, lv_obj_get_width(bar));
    lv_obj_t* pager = slide.object("pager");
    TEST_ASSERT_EQUAL_UINT32(4, lv_obj_get_child_count(pager));
    TEST_ASSERT_EQUAL_INT32(
        0, lv_obj_get_style_shadow_width(lv_obj_get_child(pager, 1), LV_PART_MAIN));
    TEST_ASSERT_NOT_EQUAL(0,
                          lv_obj_get_style_shadow_width(lv_obj_get_child(pager, 2), LV_PART_MAIN));
    lv_obj_t* icon = slide.object("icon");
    TEST_ASSERT_EQUAL_STRING(LV_SYMBOL_VOLUME_MAX " Sound", lv_label_get_text(icon));
    // a label with a symbol and no font takes LVGL's font of the symbols
    TEST_ASSERT_EQUAL_PTR(&lv_font_montserrat_14, lv_obj_get_style_text_font(icon, LV_PART_MAIN));
    TEST_ASSERT_EQUAL_INT32(512, lv_obj_get_style_transform_scale_x(icon, LV_PART_MAIN));
    TEST_ASSERT_EQUAL_INT32(0, lv_obj_get_style_transform_pivot_x(icon, LV_PART_MAIN));
    lv_obj_t* mark = slide.object("mark");
    TEST_ASSERT_EQUAL_INT32(controls::MARK_INSET_PX * 2 + 1, lv_obj_get_width(mark));
    TEST_ASSERT_EQUAL_INT32(controls::MARK_INSET_PX * 2 + 1, lv_obj_get_height(mark));
    TEST_ASSERT_FALSE(lv_obj_is_clickable(mark));
}

// Fills a list's entry for each of three names, leaves out the second entry's extra label, and
// notes the objects of each entry once it is built.
struct Items : Context {
    static constexpr uint8_t ITEMS = 3;
    const char* names[ITEMS] = {"A", "B", "C"};
    uint8_t count = ITEMS;
    uint8_t asked = 0;
    lv_obj_t* entries[ITEMS] = {};
    bool extras[ITEMS] = {};

    uint16_t items(const char* list) override {
        ++asked;
        return strcmp(list, "items") == 0 ? count : 0;
    }
    void adjust(SlideWidget& w, uint16_t item) override {
        if (w.is("caption")) {
            w.text = names[item];
        } else if (w.is("extra")) {
            w.skip = item == 1;
        }
    }
    void itemBuilt(const char*, uint16_t i) override {
        entries[i] = slide.object("entry");
        extras[i] = slide.object("extra") != nullptr;
    }
};

const char* const REPEAT = "page:\n"
                           "  - stack:\n"
                           "      name: column\n"
                           "      children:\n"
                           "        - rect:\n"
                           "            name: entry\n"
                           "            repeat: items\n"
                           "            width: 40\n"
                           "            height: 10\n"
                           "            children:\n"
                           "              - label: {name: caption}\n"
                           "              - label: {name: extra, text: more}\n"
                           "  - label: {name: after, text: end}\n";

// keys: a key stands in its size with its letter and lights where it is lit, a stack's rows stand
// their row gap apart, a score line takes the velvet of a page or the dark of the stage, a label
// spaces its letters and cuts its text with dots, a label moves a long text on one line, a rect
// glows, and a button recolors its text.
void testKeys() {
    Context context;
    Rig rig;
    TEST_ASSERT_TRUE(
        read("page:\n"
             "  - stack:\n"
             "      flow: row_wrap\n"
             "      width: 100\n"
             "      gap: 2\n"
             "      row_gap: 5\n"
             "      children:\n"
             "        - key: {name: key, text: A, lit: true, width: 44, height: 30}\n"
             "        - key: {name: other, text: B, width: 44}\n"
             "        - key: {name: third, text: C, width: 44}\n"
             "  - score_line: {name: line, width: 200, y: 120}\n"
             "  - score_line: {name: stage, dark: true, width: 200, y: 150}\n"
             "  - label: {name: dotted, text: A long name, width: 30, dots: true, "
             "letter_space: 3}\n"
             "  - label: {name: scrolling, text: A long name, width: 30, scroll: true}\n"
             "  - rect: {name: cursor, width: 10, height: 20, glow: 6, "
             "glow_color: bulb}\n"
             "  - button: {name: again, plaque: gold, text: AGAIN, recolor: true, "
             "width: 100}\n"));
    TEST_ASSERT_EQUAL_UINT16(10, slide.build(rig.parent, layout, context));
    run(STEP_MS);
    lv_obj_t* key = slide.object("key");
    lv_obj_t* other = slide.object("other");
    TEST_ASSERT_EQUAL_INT32(44, lv_obj_get_width(key));
    TEST_ASSERT_EQUAL_INT32(30, lv_obj_get_height(key));
    TEST_ASSERT_EQUAL_STRING("A", lv_label_get_text(lv_obj_get_child(key, 0)));
    TEST_ASSERT_EQUAL_INT32(controls::TARGET_PX, lv_obj_get_height(other));
    TEST_ASSERT_NOT_EQUAL(hex(lv_obj_get_style_bg_color(key, LV_PART_MAIN)),
                          hex(lv_obj_get_style_bg_color(other, LV_PART_MAIN)));
    // the third key wraps below the taller second one
    TEST_ASSERT_EQUAL_INT32(controls::TARGET_PX + 5, lv_obj_get_y(slide.object("third")));
    lv_obj_t* line = slide.object("line");
    TEST_ASSERT_EQUAL_INT32(controls::SCORE_LINE_PX, lv_obj_get_height(line));
    TEST_ASSERT_EQUAL_HEX32(controls::color::VELVET,
                            hex(lv_obj_get_style_bg_color(line, LV_PART_MAIN)));
    TEST_ASSERT_NOT_EQUAL(controls::color::VELVET,
                          hex(lv_obj_get_style_bg_color(slide.object("stage"), LV_PART_MAIN)));
    lv_obj_t* dotted = slide.object("dotted");
    TEST_ASSERT_EQUAL_INT32(3, lv_obj_get_style_text_letter_space(dotted, LV_PART_MAIN));
    TEST_ASSERT_EQUAL_INT(LV_LABEL_LONG_MODE_DOTS, lv_label_get_long_mode(dotted));
    TEST_ASSERT_EQUAL_INT32(30, lv_obj_get_width(dotted));
    lv_obj_t* scrolling = slide.object("scrolling");
    TEST_ASSERT_EQUAL_INT(LV_LABEL_LONG_MODE_SCROLL, lv_label_get_long_mode(scrolling));
    TEST_ASSERT_EQUAL_INT32(30, lv_obj_get_width(scrolling));
    TEST_ASSERT_LESS_THAN_INT32(2 * 30, lv_obj_get_height(scrolling));
    lv_obj_t* cursor = slide.object("cursor");
    TEST_ASSERT_EQUAL_INT32(6, lv_obj_get_style_shadow_width(cursor, LV_PART_MAIN));
    TEST_ASSERT_EQUAL_HEX32(controls::color::BULB,
                            hex(lv_obj_get_style_shadow_color(cursor, LV_PART_MAIN)));
    TEST_ASSERT_TRUE(lv_label_get_recolor(lv_obj_get_child(slide.object("again"), 0)));
}

// stage: a curtain spans the parent's height and casts its glow at its opacity, the valance spans
// the parent's width, a lettering fits its text with its outline, a tag pads its text on gold, and
// a rect fades down to its gradient.
void testStage() {
    Context context;
    Rig rig;
    TEST_ASSERT_TRUE(read("page:\n"
                          "  - curtain: {name: curtain, width: 34, glow: 6, glow_color: "
                          "black, glow_opacity: 153}\n"
                          "  - valance: {name: valance}\n"
                          "  - lettering: {name: lettering, text: CLASSIC, font: "
                          "display, size: 40, outline: 2}\n"
                          "  - tag: {name: tag, text: WINNER, font: display, size: 12, "
                          "padding: [6, 1, 4, 2]}\n"
                          "  - rect: {name: board, width: 128, height: 48, color: "
                          "gold_light, gradient: gold_dark}\n"));
    TEST_ASSERT_EQUAL_UINT16(5, slide.build(rig.parent, layout, context));
    run(STEP_MS);
    lv_obj_t* curtain = slide.object("curtain");
    TEST_ASSERT_EQUAL_INT32(34, lv_obj_get_width(curtain));
    TEST_ASSERT_EQUAL_INT32(H, lv_obj_get_height(curtain));
    TEST_ASSERT_EQUAL_INT32(6, lv_obj_get_style_shadow_width(curtain, LV_PART_MAIN));
    TEST_ASSERT_EQUAL_HEX32(controls::color::BLACK,
                            hex(lv_obj_get_style_shadow_color(curtain, LV_PART_MAIN)));
    TEST_ASSERT_EQUAL_UINT8(153, lv_obj_get_style_shadow_opa(curtain, LV_PART_MAIN));
    TEST_ASSERT_EQUAL_INT32(W, lv_obj_get_width(slide.object("valance")));
    lv_point_t text;
    lv_text_get_size(&text, "CLASSIC", &archivo_black_40, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
    TEST_ASSERT_EQUAL_INT32(text.x + 4, lv_obj_get_width(slide.object("lettering")));
    lv_obj_t* tag = slide.object("tag");
    TEST_ASSERT_EQUAL_STRING("WINNER", lv_label_get_text(tag));
    TEST_ASSERT_EQUAL_INT32(6, lv_obj_get_style_pad_left(tag, LV_PART_MAIN));
    TEST_ASSERT_EQUAL_INT32(4, lv_obj_get_style_pad_right(tag, LV_PART_MAIN));
    TEST_ASSERT_EQUAL_INT32(1, lv_obj_get_style_pad_top(tag, LV_PART_MAIN));
    TEST_ASSERT_EQUAL_INT32(2, lv_obj_get_style_pad_bottom(tag, LV_PART_MAIN));
    TEST_ASSERT_EQUAL_PTR(&archivo_black_12, lv_obj_get_style_text_font(tag, LV_PART_MAIN));
    TEST_ASSERT_EQUAL_HEX32(controls::color::GOLD,
                            hex(lv_obj_get_style_bg_color(tag, LV_PART_MAIN)));
    lv_obj_t* board = slide.object("board");
    TEST_ASSERT_EQUAL_HEX32(controls::color::GOLD_LIGHT,
                            hex(lv_obj_get_style_bg_color(board, LV_PART_MAIN)));
    TEST_ASSERT_EQUAL_HEX32(controls::color::GOLD_DARK,
                            hex(lv_obj_get_style_bg_grad_color(board, LV_PART_MAIN)));
    TEST_ASSERT_EQUAL(LV_GRAD_DIR_VER, lv_obj_get_style_bg_grad_dir(board, LV_PART_MAIN));
}

// menu: a header's title takes its color, a header button its font and the widgets inside it, a
// row its icon in a color or room for one, and a rect's rim runs along the sides it names.
void testMenu() {
    Context context;
    Rig rig;
    TEST_ASSERT_TRUE(
        read("page:\n"
             "  - header:\n"
             "      name: header\n"
             "      title: PINBALL\n"
             "      color: neon_title\n"
             "      children:\n"
             "        - header_button:\n"
             "            name: button\n"
             "            symbol: volume\n"
             "            font: text_bold\n"
             "            children:\n"
             "              - bulb: {name: inside, width: 16, h_align: center, v_align: center}\n"
             "        - header_button: {name: plain, side: right, symbol: settings}\n"
             "  - row: {name: icon, title: Sound, symbol: volume, icon_color: ramp, width: "
             "194, y: 48}\n"
             "  - row:\n"
             "      name: room\n"
             "      title: Status\n"
             "      symbol: none\n"
             "      width: 194\n"
             "      y: 96\n"
             "      children:\n"
             "        - bulb: {name: room_bulb, v_align: center, margin: [12, 0, 0, 0]}\n"
             "  - row: {name: plain_row, title: Plain, width: 194, y: 144}\n"
             "  - rect: {name: rim, width: 40, height: 40, border_width: 2, border_side: "
             "left}\n"));
    TEST_ASSERT_EQUAL_UINT16(9, slide.build(rig.parent, layout, context));
    run(STEP_MS);
    lv_obj_t* title = lv_obj_get_child(lv_obj_get_child(slide.object("header"), 0), 0);
    TEST_ASSERT_EQUAL_HEX32(controls::color::NEON_TITLE,
                            hex(lv_obj_get_style_text_color(title, LV_PART_MAIN)));
    lv_obj_t* button = slide.object("button");
    TEST_ASSERT_EQUAL_PTR(&montserrat_bold_14,
                          lv_obj_get_style_text_font(lv_obj_get_child(button, 0), LV_PART_MAIN));
    TEST_ASSERT_EQUAL_PTR(
        &lv_font_montserrat_14,
        lv_obj_get_style_text_font(lv_obj_get_child(slide.object("plain"), 0), LV_PART_MAIN));
    lv_obj_t* inside = slide.object("inside");
    TEST_ASSERT_EQUAL_PTR(button, lv_obj_get_parent(inside));
    TEST_ASSERT_EQUAL_INT32(16, lv_obj_get_width(inside));
    // The icon stands after the detail, the title and the chevron, and moves the texts right as
    // far as the room for it does.
    lv_obj_t* icon = slide.object("icon");
    lv_obj_t* room = slide.object("room");
    lv_obj_t* plain = slide.object("plain_row");
    TEST_ASSERT_EQUAL_UINT32(4, lv_obj_get_child_count(icon));
    lv_obj_t* symbol = lv_obj_get_child(icon, 3);
    TEST_ASSERT_EQUAL_STRING(LV_SYMBOL_VOLUME_MAX, lv_label_get_text(symbol));
    TEST_ASSERT_EQUAL_HEX32(controls::color::RAMP,
                            hex(lv_obj_get_style_text_color(symbol, LV_PART_MAIN)));
    TEST_ASSERT_EQUAL_UINT32(3, lv_obj_get_child_count(plain));
    const int32_t iconTitleX = lv_obj_get_x(lv_obj_get_child(icon, 1));
    TEST_ASSERT_EQUAL_INT32(iconTitleX, lv_obj_get_x(lv_obj_get_child(room, 1)));
    TEST_ASSERT_GREATER_THAN_INT32(lv_obj_get_x(lv_obj_get_child(plain, 1)), iconTitleX);
    TEST_ASSERT_EQUAL_PTR(room, lv_obj_get_parent(slide.object("room_bulb")));
    TEST_ASSERT_EQUAL_UINT32(4, lv_obj_get_child_count(room));
    TEST_ASSERT_EQUAL(LV_BORDER_SIDE_LEFT,
                      lv_obj_get_style_border_side(slide.object("rim"), LV_PART_MAIN));
}

// scroll: a stack of a height scrolls at once with its arrows, a stack that grows with its
// widgets gives up what its card would stand past the screen and scrolls with the bar, and one
// that fits keeps still.
void testScroll() {
    Context context;
    Rig rig;
    TEST_ASSERT_TRUE(read("page:\n"
                          "  - stack:\n"
                          "      name: fixed\n"
                          "      width: 100\n"
                          "      height: 60\n"
                          "      scroll: arrows\n"
                          "      children:\n"
                          "        - rect: {width: 40, height: 50}\n"
                          "        - rect: {width: 40, height: 50}\n"
                          "  - stack: {name: fits, x: 200, scroll: bar, children: [{rect: "
                          "{width: 10, height: 10}}]}\n"
                          "  - card:\n"
                          "      name: card\n"
                          "      width: 200\n"
                          "      h_align: center\n"
                          "      v_align: center\n"
                          "      children:\n"
                          "        - stack:\n"
                          "            name: grows\n"
                          "            width: 100%\n"
                          "            scroll: bar\n"
                          "            children:\n"
                          "              - rect: {width: 40, height: 300}\n"));
    slide.build(rig.parent, layout, context);
    run(STEP_MS);
    lv_obj_t* fixed = slide.object("fixed");
    TEST_ASSERT_TRUE(lv_obj_is_scrollable(fixed));
    TEST_ASSERT_EQUAL_INT32(60, lv_obj_get_height(fixed));
    TEST_ASSERT_EQUAL(LV_SCROLLBAR_MODE_OFF, lv_obj_get_scrollbar_mode(fixed));
    // The fades float right after the stack on its box, the foot's showing what lies below.
    lv_obj_t* top = lv_obj_get_sibling(fixed, 1);
    lv_obj_t* foot = lv_obj_get_sibling(fixed, 2);
    TEST_ASSERT_TRUE(lv_obj_is_floating(top) && lv_obj_is_floating(foot));
    TEST_ASSERT_TRUE(lv_obj_is_hidden(top));
    TEST_ASSERT_FALSE(lv_obj_is_hidden(foot));
    TEST_ASSERT_EQUAL_INT32(100, lv_obj_get_width(foot));
    TEST_ASSERT_FALSE(lv_obj_is_scrollable(slide.object("fits")));
    // The card keeps a gap to the screen's top and foot, and the stack scrolls with the bar.
    lv_obj_t* grows = slide.object("grows");
    TEST_ASSERT_EQUAL_INT32(H - 2 * controls::GAP_PX, lv_obj_get_height(slide.object("card")));
    TEST_ASSERT_TRUE(lv_obj_is_scrollable(grows));
    TEST_ASSERT_EQUAL(LV_SCROLLBAR_MODE_ON, lv_obj_get_scrollbar_mode(grows));
    TEST_ASSERT_GREATER_THAN(0, lv_obj_get_scroll_bottom(grows));
    lv_obj_clean(rig.parent);
}

// repeat: a widget with repeat builds with its widgets once for each item its context counts, in
// order, an item skips what its context leaves out, and an empty list builds no entry.
void testRepeat() {
    Items items;
    Rig rig;
    TEST_ASSERT_TRUE(read(REPEAT));
    TEST_ASSERT_EQUAL_UINT16(10, slide.build(rig.parent, layout, items));
    TEST_ASSERT_EQUAL_UINT8(1, items.asked);
    lv_obj_t* column = slide.object("column");
    TEST_ASSERT_EQUAL_UINT32(3, lv_obj_get_child_count(column));
    for (uint8_t i = 0; i < Items::ITEMS; ++i) {
        lv_obj_t* entry = lv_obj_get_child(column, i);
        TEST_ASSERT_EQUAL_PTR(entry, items.entries[i]);
        TEST_ASSERT_EQUAL_STRING(items.names[i], lv_label_get_text(lv_obj_get_child(entry, 0)));
        TEST_ASSERT_EQUAL_UINT32(i == 1 ? 1 : 2, lv_obj_get_child_count(entry));
    }
    TEST_ASSERT_TRUE(items.extras[0]);
    TEST_ASSERT_FALSE(items.extras[1]);
    TEST_ASSERT_TRUE(items.extras[2]);
    // the objects of a repeated widget are those of the last item
    TEST_ASSERT_EQUAL_PTR(items.entries[2], slide.object("entry"));
    TEST_ASSERT_EQUAL_PTR(rig.parent, lv_obj_get_parent(slide.object("after")));
    items.count = 0;
    TEST_ASSERT_EQUAL_UINT16(2, slide.build(rig.parent, layout, items));
    TEST_ASSERT_EQUAL_UINT32(0, lv_obj_get_child_count(slide.object("column")));
    TEST_ASSERT_NULL(slide.object("entry"));
}

// The places a watcher took, the build's opening included.
constexpr uint8_t WATCHED_MAX = 16;
uint16_t watched[WATCHED_MAX];
lv_obj_t* watchedObjects[WATCHED_MAX];
uint8_t watchedCount = 0;

void note(const Slide&, uint16_t i, lv_obj_t* object) {
    if (watchedCount < WATCHED_MAX) {
        watched[watchedCount] = i;
        watchedObjects[watchedCount] = object;
    }
    ++watchedCount;
}

// watch: a watcher takes the opening of a build with no object, then every object the build
// creates with its widget's place, every item of a repeated widget included, and a build after the
// watcher is taken away hands it nothing.
void testWatch() {
    Items items;
    Rig rig;
    TEST_ASSERT_TRUE(read(REPEAT));
    watchedCount = 0;
    Slide::watch(note);
    TEST_ASSERT_EQUAL_UINT16(10, slide.build(rig.parent, layout, items));
    Slide::watch(nullptr);
    const uint16_t places[] = {SlideLayout::NONE, 0, 1, 2, 3, 1, 2, 1, 2, 3, 4};
    TEST_ASSERT_EQUAL_UINT8(sizeof places / sizeof places[0], watchedCount);
    TEST_ASSERT_EQUAL_UINT16_ARRAY(places, watched, watchedCount);
    TEST_ASSERT_NULL(watchedObjects[0]);
    TEST_ASSERT_EQUAL_PTR(items.entries[0], watchedObjects[2]);
    TEST_ASSERT_EQUAL_PTR(items.entries[1], watchedObjects[5]);
    TEST_ASSERT_EQUAL_PTR(items.entries[2], watchedObjects[7]);
    TEST_ASSERT_EQUAL_PTR(slide.object("after"), watchedObjects[10]);
    slide.build(rig.parent, layout, items);
    TEST_ASSERT_EQUAL_UINT8(sizeof places / sizeof places[0], watchedCount);
}

// Moves the clock on by a widget's time with every object a stepped build creates.
constexpr uint32_t WIDGET_US = 300;
uint32_t widgetUs = WIDGET_US;

void slowNote(const Slide& s, uint16_t i, lv_obj_t* object) {
    note(s, i, object);
    GPT2_CNT = GPT2_CNT + widgetUs;
}

// steps: a stepped build of the layout of repeat starts a widget only where the slowest widget so
// far would end inside the budget, builds one widget when that one is slower than the budget, and
// ends with the objects and the order of a whole build. A build cancelled, or whose slide forgot
// its objects, ends without a further widget.
void testSteps() {
    Items items;
    Rig rig;
    TEST_ASSERT_TRUE(read(REPEAT));
    watchedCount = 0;
    widgetUs = WIDGET_US;
    Slide::watch(slowNote);
    SlideBuild build;
    build.start(slide, rig.parent, layout, items);
    TEST_ASSERT_EQUAL_PTR(&slide, build.slide());
    // Three widgets of 300 us fit a budget of 1000 us, since a fourth would end past it.
    const uint8_t after[] = {4, 7, 10};
    for (uint8_t step = 0; step < sizeof after; ++step) {
        TEST_ASSERT_FALSE(build.step(1000));
        TEST_ASSERT_EQUAL_UINT8(after[step], watchedCount);
    }
    TEST_ASSERT_TRUE(build.step(1000));
    TEST_ASSERT_EQUAL_UINT16(10, build.count());
    const uint16_t places[] = {SlideLayout::NONE, 0, 1, 2, 3, 1, 2, 1, 2, 3, 4};
    TEST_ASSERT_EQUAL_UINT8(sizeof places / sizeof places[0], watchedCount);
    TEST_ASSERT_EQUAL_UINT16_ARRAY(places, watched, watchedCount);
    TEST_ASSERT_EQUAL_UINT32(3, lv_obj_get_child_count(slide.object("column")));
    TEST_ASSERT_EQUAL_PTR(rig.parent, lv_obj_get_parent(slide.object("after")));
    // A widget slower than the budget builds alone.
    watchedCount = 0;
    widgetUs = 2000;
    build.start(slide, rig.parent, layout, items);
    TEST_ASSERT_FALSE(build.step(1000));
    TEST_ASSERT_EQUAL_UINT8(2, watchedCount);
    TEST_ASSERT_FALSE(build.step(1000));
    TEST_ASSERT_EQUAL_UINT8(3, watchedCount);
    build.cancel();
    TEST_ASSERT_NULL(build.slide());
    TEST_ASSERT_TRUE(build.step(1000));
    TEST_ASSERT_EQUAL_UINT8(3, watchedCount);
    // A slide that forgets its objects ends the build.
    build.start(slide, rig.parent, layout, items);
    TEST_ASSERT_FALSE(build.step(1000));
    const uint8_t built = watchedCount;
    slide.forget();
    TEST_ASSERT_TRUE(build.step(1000));
    TEST_ASSERT_EQUAL_UINT8(built, watchedCount);
    Slide::watch(nullptr);
}

// page: a header holds its widgets in its band, a header button shows its symbol and its text in
// its color, a tile is rimmed in its tone, a floating widget keeps its place outside a plaque's
// order, a scroll list stands at its y with its height, and a header button outside a header is
// left out.
void testPage() {
    Context context;
    Rig rig;
    TEST_ASSERT_TRUE(
        read("page:\n"
             "  - header:\n"
             "      name: header\n"
             "      title: STATUS\n"
             "      centered: false\n"
             "      children:\n"
             "        - header_button: {name: back, symbol: left}\n"
             "        - header_button: {name: count, side: right, symbol: warning, "
             "text: \"3\", color: amber}\n"
             "        - label: {name: total, text: \"8\", h_align: center, v_align: center}\n"
             "  - tile: {name: tile, tone: fault, width: 100, height: 44, y: 50}\n"
             "  - plaque:\n"
             "      name: plaque\n"
             "      y: 100\n"
             "      width: 200\n"
             "      padding: [30, 0, 0, 0]\n"
             "      children:\n"
             "        - bulb: {name: bulb, floating: true, x: 4, y: 2}\n"
             "        - label: {name: line, text: Config}\n"
             "  - scroll_list: {name: list, y: 46, height: 194}\n"));
    TEST_ASSERT_EQUAL_UINT16(9, slide.build(rig.parent, layout, context));
    run(STEP_MS);
    lv_obj_t* band = lv_obj_get_child(slide.object("header"), 0);
    TEST_ASSERT_EQUAL_PTR(band, lv_obj_get_parent(slide.object("back")));
    TEST_ASSERT_EQUAL_PTR(band, lv_obj_get_parent(slide.object("total")));
    lv_area_t a;
    lv_obj_get_coords(lv_obj_get_child(band, 0), &a);
    TEST_ASSERT_TRUE(a.x1 < W / 4);
    lv_obj_t* count = lv_obj_get_child(slide.object("count"), 0);
    TEST_ASSERT_EQUAL_STRING(LV_SYMBOL_WARNING " 3", lv_label_get_text(count));
    TEST_ASSERT_EQUAL_HEX32(controls::color::AMBER,
                            hex(lv_obj_get_style_text_color(count, LV_PART_MAIN)));
    lv_obj_get_coords(slide.object("count"), &a);
    TEST_ASSERT_EQUAL_INT32(W - 1, a.x2);
    lv_obj_t* back = lv_obj_get_child(slide.object("back"), 0);
    TEST_ASSERT_EQUAL_STRING(LV_SYMBOL_LEFT, lv_label_get_text(back));
    TEST_ASSERT_EQUAL_HEX32(controls::color::GOLD,
                            hex(lv_obj_get_style_text_color(back, LV_PART_MAIN)));
    lv_obj_t* tile = slide.object("tile");
    TEST_ASSERT_EQUAL_INT32(100, lv_obj_get_width(tile));
    TEST_ASSERT_EQUAL_INT32(44, lv_obj_get_height(tile));
    TEST_ASSERT_EQUAL_HEX32(controls::color::NEON,
                            hex(lv_obj_get_style_border_color(tile, LV_PART_MAIN)));
    TEST_ASSERT_EQUAL_HEX32(controls::color::VELVET,
                            hex(lv_obj_get_style_bg_color(slide.object("plaque"), LV_PART_MAIN)));
    // the floating bulb stands at its x and y, and the label leads the plaque's column
    TEST_ASSERT_EQUAL_INT32(4, lv_obj_get_x(slide.object("bulb")));
    TEST_ASSERT_EQUAL_INT32(2, lv_obj_get_y(slide.object("bulb")));
    TEST_ASSERT_EQUAL_INT32(0, lv_obj_get_y(slide.object("line")));
    lv_obj_t* list = slide.object("list");
    TEST_ASSERT_EQUAL_INT32(46, lv_obj_get_y(list));
    TEST_ASSERT_EQUAL_INT32(194, lv_obj_get_height(list));
    TEST_ASSERT_EQUAL_INT32(W, lv_obj_get_width(list));

    // A layout put together in code may hold a header button outside a header.
    SlideWidget room[1];
    char text[4];
    SlideLayout loose(room, 1, text, sizeof text);
    loose.add()->kind = WidgetKind::HEADER_BUTTON;
    TEST_ASSERT_EQUAL_UINT16(0, slide.build(rig.parent, loose, context));
}

// fonts: a font and a size pick the font converted for them, a size alone the standard font's, and
// a widget without either the standard font, or LVGL's font of the symbols for a header button and
// a label of a symbol alone. A size its font does not come in is reported with the sizes it does.
void testFonts() {
    TEST_ASSERT_TRUE(read("page:\n"
                          "  - label: {font: display, size: 30}\n"
                          "  - label: {font: mono}\n"
                          "  - label: {size: 16}\n"
                          "  - label: {text: plain}\n"
                          "  - label: {symbol: left}\n"
                          "  - label: {symbol: left, font: text}\n"
                          "  - tag: {font: display, size: 9}\n"
                          "  - lettering: {font: display}\n"));
    TEST_ASSERT_EQUAL_PTR(&archivo_black_30, layout[0].font);
    TEST_ASSERT_EQUAL_PTR(&jetbrains_mono_bold_16, layout[1].font);
    TEST_ASSERT_EQUAL_PTR(&montserrat_bold_16, layout[2].font);
    TEST_ASSERT_EQUAL_PTR(&montserrat_bold_14, layout[3].font);
    TEST_ASSERT_EQUAL_PTR(&lv_font_montserrat_14, layout[4].font);
    TEST_ASSERT_EQUAL_PTR(&montserrat_semibold_12, layout[5].font);
    TEST_ASSERT_EQUAL_PTR(&archivo_black_9, layout[6].font);
    TEST_ASSERT_EQUAL_PTR(&archivo_black_14, layout[7].font);

    TEST_ASSERT_FALSE(read("page:\n"
                           "  - label: {font: mono, size: 14}\n"
                           "  - label: {size: 9}\n"
                           "  - label: {font: text, size: big}\n"));
    TEST_ASSERT_EQUAL_UINT8(3, problems.count);
    expectProblem(0, 2, 0, "size of mono is one of 12, 16, 20");
    expectProblem(1, 2 + 1, 0, "size of text_bold is one of 12, 14, 16");
    expectProblem(2, 2 + 2, 0, "size of text is one of 12, 14");
    // a widget with a wrong size keeps its font by default
    TEST_ASSERT_EQUAL_PTR(&montserrat_bold_14, layout[0].font);
}

// layout mistakes: a margin of three numbers, columns without a grid, more columns than a grid
// takes, and an alignment inside a stack's flow are each reported, while a floating widget and a
// grid's cell align.
void testLayoutMistakes() {
    TEST_ASSERT_FALSE(read("page:\n"                                                // 1
                           "  - rect: {margin: [1, 2, 3]}\n"                        // 2
                           "  - rect: {padding: [1, x]}\n"                          // 3
                           "  - stack: {columns: 2}\n"                              // 4
                           "  - stack: {flow: grid, columns: 7}\n"                  // 5
                           "  - stack:\n"                                           // 6
                           "      children:\n"                                      // 7
                           "        - rect: {h_align: center}\n"                    // 8
                           "        - rect: {v_align: stretch, floating: true}\n"   // 9
                           "  - stack:\n"                                           // 10
                           "      flow: grid\n"                                     // 11
                           "      children:\n"                                      // 12
                           "        - rect: {h_align: stretch}\n"));                // 13
    TEST_ASSERT_EQUAL_UINT8(5, problems.count);
    expectProblem(0, 2, 0,
                  "margin is one number, [left and right, top and bottom] or four numbers");
    expectProblem(1, 3, 0, "padding takes a whole number from 0 to 240");
    expectProblem(2, 4, 0, "columns needs flow: grid");
    expectProblem(3, 5, 0, "columns takes a whole number from 1 to 6");
    expectProblem(4, 8, 0, "h_align: a stack's flow places its widgets");
    TEST_ASSERT_EQUAL_UINT8(0, layout[2].columns);
    // a grid whose columns are refused keeps one column
    TEST_ASSERT_EQUAL_UINT8(1, layout[3].columns);
    TEST_ASSERT_EQUAL(WidgetAlign::STRETCH, layout[6].vAlign);
    TEST_ASSERT_EQUAL(WidgetAlign::STRETCH, layout[8].hAlign);
}

// placement: a widget stands at the edge or the middle it aligns to, its margins counted from the
// parent's padding, a stretched widget fills the parent between its margins, and a grid puts each
// widget into the next cell, past a floating one, aligned in the cell.
void testPlacement() {
    Context context;
    Rig rig;
    TEST_ASSERT_TRUE(read("page:\n"
                          "  - rect:\n"
                          "      width: 200\n"
                          "      height: 100\n"
                          "      padding: 10\n"
                          "      children:\n"
                          "        - rect: {name: corner, width: 20, height: 10, h_align: right, "
                          "v_align: bottom, margin: [0, 0, 5, 6]}\n"
                          "        - rect: {name: middle, width: 20, height: 10, h_align: "
                          "center, margin: [10, 4, 0, 0]}\n"
                          "        - rect: {name: wide, height: 10, h_align: stretch, margin: "
                          "[3, 0, 7, 0]}\n"
                          "        - rect: {name: full, height: 10, h_align: stretch, y: 50}\n"
                          "  - stack:\n"
                          "      flow: grid\n"
                          "      columns: 2\n"
                          "      gap: 4\n"
                          "      width: 100\n"
                          "      y: 120\n"
                          "      children:\n"
                          "        - rect: {name: first, height: 10, h_align: stretch}\n"
                          "        - rect: {name: aside, width: 5, height: 5, floating: true}\n"
                          "        - rect: {name: second, width: 20, height: 10, h_align: right}\n"
                          "        - rect: {name: third, width: 20, height: 10, margin: [2, 0, 0, "
                          "0]}\n"));
    slide.build(rig.parent, layout, context);
    run(STEP_MS);
    const auto at = [](const char* name) {
        lv_area_t a;
        lv_obj_get_coords(slide.object(name), &a);
        return a;
    };
    // the parent's content runs from 10 to 189 across and from 10 to 89 down
    TEST_ASSERT_EQUAL_INT32(200 - 10 - 5 - 20, at("corner").x1);
    TEST_ASSERT_EQUAL_INT32(100 - 10 - 6 - 10, at("corner").y1);
    TEST_ASSERT_EQUAL_INT32(10 + (180 - 20) / 2 + 10 / 2, at("middle").x1);
    TEST_ASSERT_EQUAL_INT32(10 + 4, at("middle").y1);
    TEST_ASSERT_EQUAL_INT32(10 + 3, at("wide").x1);
    TEST_ASSERT_EQUAL_INT32(180 - 3 - 7, lv_obj_get_width(slide.object("wide")));
    TEST_ASSERT_EQUAL_INT32(180, lv_obj_get_width(slide.object("full")));
    TEST_ASSERT_EQUAL_INT32(10 + 50, at("full").y1);
    // each column is half the grid's width beside the gap
    TEST_ASSERT_EQUAL_INT32(0, at("first").x1);
    TEST_ASSERT_EQUAL_INT32((100 - 4) / 2, lv_obj_get_width(slide.object("first")));
    TEST_ASSERT_EQUAL_INT32(120, at("first").y1);
    TEST_ASSERT_EQUAL_INT32(100 - 20, at("second").x1);
    TEST_ASSERT_EQUAL_INT32(120, at("second").y1);
    TEST_ASSERT_EQUAL_INT32(2, at("third").x1);
    TEST_ASSERT_EQUAL_INT32(120 + 10 + 4, at("third").y1);
}

// tables: every kind and key has a name and a text for the editor, no name is taken twice, and the
// palette and the fonts are listed to their end.
void testTables() {
    size_t kindCount = 0;
    size_t commonCount = 0;
    size_t animationCount = 0;
    const SlideReader::Kind* kinds = SlideReader::kinds(kindCount);
    const SlideReader::Key* common = SlideReader::commonKeys(commonCount);
    const SlideReader::Key* animation = SlideReader::animationKeys(animationCount);
    TEST_ASSERT_EQUAL_size_t(WIDGET_KINDS, kindCount);
    for (size_t i = 0; i < kindCount; ++i) {
        TEST_ASSERT_NOT_EQUAL(0, strlen(kinds[i].about));
        for (size_t j = 0; j < i; ++j) {
            TEST_ASSERT_NOT_EQUAL(0, strcmp(kinds[i].name, kinds[j].name));
        }
        for (uint8_t k = 0; k < kinds[i].keyCount; ++k) {
            const SlideReader::Key& key = *kinds[i].keys[k];
            TEST_ASSERT_NOT_EQUAL(0, strlen(key.about));
            TEST_ASSERT_TRUE(key.value != SlideReader::Value::CHOICE || key.choiceCount > 0);
            for (size_t c = 0; c < commonCount; ++c) {
                TEST_ASSERT_NOT_EQUAL_MESSAGE(0, strcmp(key.name, common[c].name), key.name);
            }
            for (uint8_t o = 0; o < k; ++o) {
                TEST_ASSERT_NOT_EQUAL(0, strcmp(key.name, kinds[i].keys[o]->name));
            }
        }
    }
    for (size_t i = 0; i < commonCount; ++i) {
        TEST_ASSERT_NOT_EQUAL(0, strlen(common[i].about));
    }
    TEST_ASSERT_EQUAL_size_t(8, animationCount);
    TEST_ASSERT_EQUAL_STRING("property", animation[0].name);
    TEST_ASSERT_EQUAL_STRING("night", SlideReader::colorName(0));
    TEST_ASSERT_EQUAL_STRING("neon_title", SlideReader::colorName(27));
    TEST_ASSERT_NULL(SlideReader::colorName(28));
    TEST_ASSERT_EQUAL_HEX32(controls::color::NIGHT, SlideReader::colorRgb(0));
    TEST_ASSERT_EQUAL_HEX32(controls::color::NEON_TITLE, SlideReader::colorRgb(27));
    TEST_ASSERT_EQUAL_HEX32(0, SlideReader::colorRgb(28));
    TEST_ASSERT_EQUAL_STRING("display", SlideReader::fontName(0));
    TEST_ASSERT_EQUAL_STRING("text_bold", SlideReader::fontName(3));
    TEST_ASSERT_NULL(SlideReader::fontName(4));
    TEST_ASSERT_EQUAL_UINT8(9, SlideReader::fontSize(0, 0));
    TEST_ASSERT_EQUAL_UINT8(40, SlideReader::fontSize(0, 7));
    TEST_ASSERT_EQUAL_UINT8(0, SlideReader::fontSize(0, 8));
    TEST_ASSERT_EQUAL_UINT8(0, SlideReader::fontSize(4, 0));
    TEST_ASSERT_EQUAL_size_t(3, SlideReader::standardFont());
}

// A view's needs: two widgets, and three actions of which the second has no name.
const char* const CONTRACT_WIDGETS[] = {"button", "title"};
const char* const CONTRACT_ACTIONS[] = {"go", nullptr, "stop"};
const SlideReader::Contract CONTRACT = {CONTRACT_WIDGETS, 2, CONTRACT_ACTIONS, 3};

// Reads @p yaml into the layout with the contract and gets what the reader said.
static bool readContracted(const char* yaml) {
    problems.count = 0;
    TEST_ASSERT_TRUE_MESSAGE(tree.parse(yaml, strlen(yaml), problems, YamlTree::Names::WORDS),
                             "the file parses");
    return SlideReader::read(tree, "test.yml", SlideReader::Format::HOST, layout, problems,
                             &CONTRACT);
}

// contract: a host's layout read with its view's contract reports a widget it lacks, an action no
// widget names and an on_press that names none of the actions, and a layout that meets it reads.
void testContract() {
    const char* lacking = "page:\n"
                          "  - button: {name: button, on_press: go}\n"
                          "  - label: {name: other, on_press: stop}\n";
    TEST_ASSERT_FALSE(readContracted(lacking));
    TEST_ASSERT_EQUAL_UINT8(1, problems.count);
    expectProblem(0, 1, 0, "the view needs a widget named title");
    TEST_ASSERT_FALSE(SlideReader::meets(layout, CONTRACT));
    const char* halting = "page:\n"
                          "  - button: {name: button, on_press: go}\n"
                          "  - label: {name: title, on_press: halt}\n";
    TEST_ASSERT_FALSE(readContracted(halting));
    TEST_ASSERT_EQUAL_UINT8(2, problems.count);
    expectProblem(0, 3, 0, "on_press \"halt\" is none of the view's actions");
    expectProblem(1, 1, 0, "no widget names the view's action stop with on_press");
    TEST_ASSERT_TRUE(SlideReader::meets(layout, CONTRACT));
    // Without a contract, on_press takes any name.
    TEST_ASSERT_TRUE(read(halting));
    TEST_ASSERT_EQUAL_UINT8(0, problems.count);
    const char* meeting = "page:\n"
                          "  - button: {name: button, on_press: go}\n"
                          "  - label: {name: title, on_press: stop}\n";
    TEST_ASSERT_TRUE(readContracted(meeting));
    TEST_ASSERT_EQUAL_UINT8(0, problems.count);
    TEST_ASSERT_EQUAL_STRING("stop", layout.named("title")->onPress);
    // The action without a name is found by no name.
    TEST_ASSERT_EQUAL_UINT8(0, SlideReader::actionOf(CONTRACT_ACTIONS, 3, "go"));
    TEST_ASSERT_EQUAL_UINT8(2, SlideReader::actionOf(CONTRACT_ACTIONS, 3, "stop"));
    TEST_ASSERT_EQUAL_UINT8(3, SlideReader::actionOf(CONTRACT_ACTIONS, 3, "halt"));
}

// The files a box's content may name.
static bool fitsBox(const char* file) {
    return strcmp(file, "box-file") == 0;
}

const SlideReader::Content BOX_CONTENTS[] = {{"box", fitsBox}};
const SlideReader::Contract BOXED = {CONTRACT_WIDGETS, 2, CONTRACT_ACTIONS, 3, BOX_CONTENTS, 1};

// Reads @p yaml into the layout with the contract that holds a box and gets what the reader said.
static bool readBoxed(const char* yaml) {
    problems.count = 0;
    TEST_ASSERT_TRUE_MESSAGE(tree.parse(yaml, strlen(yaml), problems, YamlTree::Names::WORDS),
                             "the file parses");
    return SlideReader::read(tree, "test.yml", SlideReader::Format::HOST, layout, problems, &BOXED);
}

// content: a widget the view builds a file inside names a file that fits it with content. A widget
// without it, a content on another widget and a file that does not fit are mistakes, and the
// layout then does not meet the contract.
void testContent() {
    const char* boxed = "page:\n"
                        "  - button: {name: button, on_press: go}\n"
                        "  - label: {name: title, on_press: stop}\n"
                        "  - rect: {name: box, content: box-file}\n";
    TEST_ASSERT_TRUE(readBoxed(boxed));
    TEST_ASSERT_EQUAL_UINT8(0, problems.count);
    TEST_ASSERT_EQUAL_STRING("box-file", layout.named("box")->content);
    TEST_ASSERT_TRUE(SlideReader::meets(layout, BOXED));
    TEST_ASSERT_NOT_NULL(SlideReader::contentOf(BOXED, "box"));
    TEST_ASSERT_NULL(SlideReader::contentOf(BOXED, "title"));
    const char* empty = "page:\n"
                        "  - button: {name: button, on_press: go}\n"
                        "  - label: {name: title, on_press: stop, content: box-file}\n"
                        "  - rect: {name: box}\n";
    TEST_ASSERT_FALSE(readBoxed(empty));
    TEST_ASSERT_EQUAL_UINT8(2, problems.count);
    expectProblem(0, 3, 0, "the view builds no file inside title");
    expectProblem(1, 1, 0, "the view builds a file inside box, which names it with content");
    TEST_ASSERT_FALSE(SlideReader::meets(layout, BOXED));
    const char* wrong = "page:\n"
                        "  - button: {name: button, on_press: go}\n"
                        "  - label: {name: title, on_press: stop}\n"
                        "  - rect: {name: box, content: other-file}\n";
    TEST_ASSERT_FALSE(readBoxed(wrong));
    TEST_ASSERT_EQUAL_UINT8(1, problems.count);
    expectProblem(0, 4, 0, "content \"other-file\" holds nothing the view fills inside box");
    TEST_ASSERT_FALSE(SlideReader::meets(layout, BOXED));
}

// Counts two items in the list "entries".
struct TwoItems : SlideContext {
    uint16_t items(const char* list) override { return strcmp(list, "entries") == 0 ? 2 : 0; }
};

// Notes each object a build hands over.
struct Pressables : SlidePresses {
    static constexpr uint8_t MAX = 8;
    const char* actions[MAX] = {};
    lv_obj_t* objects[MAX] = {};
    uint16_t items[MAX] = {};
    uint8_t count = 0;

    void pressable(const SlideWidget& w, lv_obj_t* object, uint16_t item) override {
        if (count < MAX) {
            actions[count] = w.onPress;
            objects[count] = object;
            items[count] = item;
        }
        ++count;
    }
};

// pressable: a build hands each object of a widget with on_press to its user, with the item of the
// list it stands in, also for a widget inside a repeated one, and a build without a user hands
// nothing over.
void testCompass() {
    Context context;
    Rig rig;
    TEST_ASSERT_TRUE(read("page:\n"
                          "  - compass: {name: needle, width: 90, value: 1275, x: 10, y: 20}\n"));
    TEST_ASSERT_EQUAL_UINT16(1, slide.build(rig.parent, layout, context));
    run(STEP_MS);
    lv_obj_t* c = slide.object("needle");
    TEST_ASSERT_NOT_NULL(c);
    TEST_ASSERT_EQUAL_INT32(90, lv_obj_get_width(c));
    TEST_ASSERT_EQUAL_INT32(90, lv_obj_get_height(c));
    TEST_ASSERT_EQUAL_INT32(1275, controls::compassAngle(c));
    // an angle of a whole turn or more is a mistake
    TEST_ASSERT_FALSE(read("page:\n  - compass: {value: 3600}\n"));
}

// A context that finds one widget in the state turn.
struct Turning : Context {
    const char* turned = "";
    bool inState(const SlideWidget& w, const char* state, uint16_t) override {
        return w.is(turned) && strcmp(state, "turn") == 0;
    }
};

// states: a widget's look in a state takes the state's keys over the widget's, builds in the
// widget's place while the context finds the widget in the state and never else, and a state the
// reader does not know, a key the kind lacks and a key that stays the same are mistakes.
void testStates() {
    Turning context;
    Rig rig;
    TEST_ASSERT_TRUE(read("page:\n"
                          "  - rect:\n"
                          "      name: slot\n"
                          "      width: 40\n"
                          "      height: 20\n"
                          "      color: coal\n"
                          "      states:\n"
                          "        turn: {color: bulb, border_width: 2}\n"
                          "      children:\n"
                          "        - label: {name: number, text: P1, color: gold, states: "
                          "{turn: {color: cream}}}\n",
                          SlideReader::Format::SLIDE));
    TEST_ASSERT_EQUAL_UINT16(4, layout.size());
    TEST_ASSERT_EQUAL_STRING("turn", layout[1].state);
    TEST_ASSERT_EQUAL_UINT16(4, layout[0].end);
    TEST_ASSERT_EQUAL_UINT16(2, slide.build(rig.parent, layout, context));
    run(STEP_MS);
    TEST_ASSERT_EQUAL_HEX32(controls::color::COAL,
                            hex(lv_obj_get_style_bg_color(slide.object("slot"), LV_PART_MAIN)));
    TEST_ASSERT_EQUAL_HEX32(controls::color::GOLD,
                            hex(lv_obj_get_style_text_color(slide.object("number"), LV_PART_MAIN)));
    context.turned = "slot";
    lv_obj_clean(rig.parent);
    TEST_ASSERT_EQUAL_UINT16(2, slide.build(rig.parent, layout, context));
    run(STEP_MS);
    lv_obj_t* slot = slide.object("slot");
    TEST_ASSERT_EQUAL_HEX32(controls::color::BULB,
                            hex(lv_obj_get_style_bg_color(slot, LV_PART_MAIN)));
    TEST_ASSERT_EQUAL_INT32(2, lv_obj_get_style_border_width(slot, LV_PART_MAIN));
    TEST_ASSERT_EQUAL_INT32(20, lv_obj_get_height(slot));
    TEST_ASSERT_EQUAL_HEX32(controls::color::GOLD,
                            hex(lv_obj_get_style_text_color(slide.object("number"), LV_PART_MAIN)));
    context.turned = "number";
    lv_obj_clean(rig.parent);
    TEST_ASSERT_EQUAL_UINT16(2, slide.build(rig.parent, layout, context));
    run(STEP_MS);
    TEST_ASSERT_EQUAL_HEX32(controls::color::COAL,
                            hex(lv_obj_get_style_bg_color(slide.object("slot"), LV_PART_MAIN)));
    TEST_ASSERT_EQUAL_HEX32(controls::color::CREAM,
                            hex(lv_obj_get_style_text_color(slide.object("number"), LV_PART_MAIN)));
    TEST_ASSERT_FALSE(
        read("page:\n  - rect: {states: {glowing: {color: bulb}}}\n", SlideReader::Format::SLIDE));
    TEST_ASSERT_FALSE(
        read("page:\n  - rect: {states: {turn: {text: A}}}\n", SlideReader::Format::SLIDE));
    TEST_ASSERT_FALSE(
        read("page:\n  - rect: {states: {turn: {name: other}}}\n", SlideReader::Format::SLIDE));
}

// The templates of a test, the strip of players among them.
struct TestTemplates : SlideReader::Templates {
    static constexpr uint16_t ROOM = 16;
    SlideWidget widgets[ROOM];
    char text[512] = {};
    SlideLayout strip{widgets, ROOM, text, sizeof text};
    const SlideLayout* find(const char* name) override {
        return strcmp(name, "players") == 0 ? &strip : nullptr;
    }
};

// Reads @p yaml into the layout with templates and gets what the reader said.
static bool readTemplated(const char* yaml, TestTemplates& templates,
                          SlideReader::Format format = SlideReader::Format::SLIDE) {
    problems.count = 0;
    TEST_ASSERT_TRUE_MESSAGE(tree.parse(yaml, strlen(yaml), problems, YamlTree::Names::WORDS),
                             "the file parses");
    return SlideReader::read(tree, "test.yml", format, layout, problems, nullptr, &templates);
}

// templates: a control of a slide takes the widgets of its template in its place, with its keys
// over the template's top widget and the template's states. A template the slide names that does
// not exist, states on the control, a control in a template, a template of two kinds at its top
// and a template with an animation are mistakes.
void testTemplates() {
    // The slide keeps pointers into the template's texts, so the templates stay.
    static TestTemplates templates;
    Context context;
    Rig rig;
    TEST_ASSERT_TRUE(read("template:\n"
                          "  stack:\n"
                          "    name: players\n"
                          "    flow: row\n"
                          "    gap: 3\n"
                          "    children:\n"
                          "      - rect:\n"
                          "          name: player_1\n"
                          "          width: 30\n"
                          "          height: 20\n"
                          "          states:\n"
                          "            turn: {color: bulb}\n"
                          "          children:\n"
                          "            - label: {name: score_1, text: \"{score_1}\"}\n"
                          "      - rect: {name: join, clickable: true, width: 30, height: 44}\n",
                          SlideReader::Format::TEMPLATE, templates.strip));
    TEST_ASSERT_EQUAL_UINT16(5, templates.strip.size());

    TEST_ASSERT_TRUE(readTemplated("page:\n"
                                   "  - label: {text: A}\n"
                                   "  - players: {h_align: right, y: 10}\n",
                                   templates));
    TEST_ASSERT_EQUAL_UINT16(6, layout.size());
    const SlideWidget* strip = layout.named(players::STRIP);
    TEST_ASSERT_NOT_NULL(strip);
    TEST_ASSERT_TRUE(strip->kind == WidgetKind::STACK);
    TEST_ASSERT_EQUAL_INT32(3, strip->gap);
    TEST_ASSERT_EQUAL_INT32(10, strip->y);
    TEST_ASSERT_TRUE(strip->hAlign == WidgetAlign::END);
    TEST_ASSERT_EQUAL_UINT16(6, strip->end);
    TEST_ASSERT_EQUAL_UINT8(1, layout.named(players::SLOT[0])->depth);
    TEST_ASSERT_EQUAL_UINT16(5, layout.named(players::SLOT[0])->end);
    TEST_ASSERT_EQUAL_STRING("turn", layout[3].state);
    TEST_ASSERT_EQUAL_STRING("{score_1}", layout.named(players::SCORE[0])->text);
    TEST_ASSERT_EQUAL_UINT16(5, slide.build(rig.parent, layout, context));
    run(STEP_MS);
    lv_obj_t* s = slide.object(players::STRIP);
    TEST_ASSERT_EQUAL_INT32(W, lv_obj_get_x(s) + lv_obj_get_width(s));
    TEST_ASSERT_EQUAL_INT32(10, lv_obj_get_y(s));
    TEST_ASSERT_EQUAL_INT32(44, lv_obj_get_height(slide.object(players::JOIN)));

    TEST_ASSERT_FALSE(readTemplated("page:\n  - players: {template: other}\n", templates));
    TEST_ASSERT_FALSE(readTemplated("page:\n  - players: {states: {turn: {x: 2}}}\n", templates));
    TEST_ASSERT_FALSE(read("page:\n  - players: {}\n", SlideReader::Format::SLIDE));
    TEST_ASSERT_FALSE(readTemplated("template:\n  stack:\n    children:\n"
                                    "      - players: {}\n",
                                    templates, SlideReader::Format::TEMPLATE));
    TEST_ASSERT_FALSE(read("template:\n  rect: {}\n  label: {}\n", SlideReader::Format::TEMPLATE));
    expectProblem(0, 1, 0, "a widget is one kind with its keys");
    TEST_ASSERT_FALSE(read("template:\n"
                           "  rect:\n"
                           "    children:\n"
                           "      - animation: {frames: [a.bin], frame_ms: 10}\n",
                           SlideReader::Format::TEMPLATE));
}

void testPressable() {
    TwoItems items;
    Rig rig;
    TEST_ASSERT_TRUE(read("page:\n"
                          "  - button: {name: top, on_press: go}\n"
                          "  - stack:\n"
                          "      name: column\n"
                          "      children:\n"
                          "        - rect:\n"
                          "            name: entry\n"
                          "            repeat: entries\n"
                          "            on_press: pick\n"
                          "            children:\n"
                          "              - label: {name: inner, text: A, on_press: tap}\n"
                          "  - label: {name: plain, text: B}\n"));
    Pressables presses;
    slide.build(rig.parent, layout, items, &presses);
    TEST_ASSERT_EQUAL_UINT8(5, presses.count);
    const char* actions[] = {"go", "pick", "tap", "pick", "tap"};
    const uint16_t expected[] = {0, 0, 0, 1, 1};
    for (uint8_t i = 0; i < 5; ++i) {
        TEST_ASSERT_EQUAL_STRING(actions[i], presses.actions[i]);
        TEST_ASSERT_EQUAL_UINT16(expected[i], presses.items[i]);
    }
    lv_obj_t* column = slide.object("column");
    TEST_ASSERT_EQUAL_PTR(slide.object("top"), presses.objects[0]);
    TEST_ASSERT_EQUAL_PTR(lv_obj_get_child(column, 0), presses.objects[1]);
    TEST_ASSERT_EQUAL_PTR(lv_obj_get_child(lv_obj_get_child(column, 0), 0), presses.objects[2]);
    TEST_ASSERT_EQUAL_PTR(lv_obj_get_child(column, 1), presses.objects[3]);
    slide.build(rig.parent, layout, items);
    TEST_ASSERT_EQUAL_UINT8(5, presses.count);
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(testRead);
    RUN_TEST(testMistakes);
    RUN_TEST(testRoots);
    RUN_TEST(testRoom);
    RUN_TEST(testFrameRoom);
    RUN_TEST(testMoveWidgets);
    RUN_TEST(testDepth);
    RUN_TEST(testBuild);
    RUN_TEST(testLarge);
    RUN_TEST(testAdjust);
    RUN_TEST(testValues);
    RUN_TEST(testPictures);
    RUN_TEST(testAnimate);
    RUN_TEST(testEase);
    RUN_TEST(testMissed);
    RUN_TEST(testTransitions);
    RUN_TEST(testTransitionMistakes);
    RUN_TEST(testControls);
    RUN_TEST(testScroll);
    RUN_TEST(testRepeat);
    RUN_TEST(testWatch);
    RUN_TEST(testSteps);
    RUN_TEST(testPage);
    RUN_TEST(testInputs);
    RUN_TEST(testKeys);
    RUN_TEST(testStage);
    RUN_TEST(testMenu);
    RUN_TEST(testFonts);
    RUN_TEST(testLayoutMistakes);
    RUN_TEST(testPlacement);
    RUN_TEST(testTables);
    RUN_TEST(testContract);
    RUN_TEST(testContent);
    RUN_TEST(testPressable);
    RUN_TEST(testCompass);
    RUN_TEST(testStates);
    RUN_TEST(testTemplates);
    return UNITY_END();
}
