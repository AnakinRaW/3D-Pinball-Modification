// Tests on the computer whether the slide reader fills a layout from a file and whether a slide
// builds a layout into LVGL objects, on a display that draws nowhere.
//
//   read       every kind of widget reads with its keys, and the widgets inside a widget follow it
//              with their depth and its end
//   mistakes   each mistake of a file is reported once with its line and column, and the rest of
//              the file reads
//   room       a widget past the layout's room and a text past its room for text are each reported
//   depth      widgets deeper than a tree holds are reported, and those above them read
//   build      the widgets become objects in their places and parents, a stack lines its widgets
//              up, a hidden widget is built hidden, and each object is found by its name
//   skip       a widget its user skips is not built, with the widgets inside it
//   values     a label shows the value its braces name and follows its changes, and a name
//              without a value shows the text
//   pictures   an image, an animation and a video ask the context for their files, an animation
//              shows its pictures one after another, and a missing picture keeps its place
//   animate    an animation moves its property from the start to the target over its time
//   controls   a host's button, card, bulb, sunburst background and backdrop take their parameters
//   tables     every kind and key has a name and a text for the editor, no name is taken twice, and
//              the palette and the fonts are listed to their end
//
// Run: pio test -e computer, which runs in CI as well.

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

static uint8_t buffer[W * BUFFER_ROWS * 2];
static bool started = false;
static YamlTree::Entry entries[ENTRIES];
static char treeText[TREE_TEXT_BYTES];
static YamlTree tree(entries, ENTRIES, treeText, TREE_TEXT_BYTES);
static SlideWidget widgets[WIDGETS];
static char layoutText[LAYOUT_TEXT_BYTES];
static SlideLayout layout(widgets, WIDGETS, layoutText, LAYOUT_TEXT_BYTES);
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
    TEST_ASSERT_TRUE_MESSAGE(tree.parse(yaml, strlen(yaml), problems), "the file parses");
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
    const char* yaml = "widgets:\n"
                       "  - type: rect\n"
                       "    name: box\n"
                       "    x: -10\n"
                       "    y: 20\n"
                       "    width: 50%\n"
                       "    height: content\n"
                       "    align: bottom_right\n"
                       "    color: velvet\n"
                       "    opacity: 128\n"
                       "    radius: 6\n"
                       "    border_color: frame\n"
                       "    border_width: 2\n"
                       "    clickable: true\n"
                       "    widgets:\n"
                       "      - type: stack\n"
                       "        flow: row_wrap\n"
                       "        gap: 4\n"
                       "        pad_top: 1\n"
                       "        pad_bottom: 2\n"
                       "        pad_left: 3\n"
                       "        pad_right: 5\n"
                       "        main: space_between\n"
                       "        cross: end\n"
                       "        widgets:\n"
                       "          - type: label\n"
                       "            text: Score {score}\n"
                       "            font: archivo_black_20\n"
                       "            color: gold\n"
                       "            wrap: true\n"
                       "            recolor: true\n"
                       "            text_align: center\n"
                       "            margin_top: 3\n"
                       "            grow: 1\n"
                       "            overflow: visible\n"
                       "            hidden: true\n"
                       "  - type: animation\n"
                       "    frames: [a.bin, b.bin]\n"
                       "    frame_ms: 80\n"
                       "    loop: false\n"
                       "    animate: {property: opacity, from: 0, to: 255, ms: 300, delay: 50, "
                       "back: true, repeat: true}\n"
                       "  - {type: image, file: logo.bin}\n"
                       "  - {type: video, file: loop, loop: false}\n"
                       "  - {type: button, plaque: violet, text: NO, width: 120, on_press: no}\n"
                       "  - {type: card, tone: warning, title: HEADS UP, width: 200}\n"
                       "  - {type: bulb, light: unconfirmed}\n"
                       "  - {type: sunburst_background, dim: false}\n"
                       "  - {type: backdrop, shade: false}\n";
    TEST_ASSERT_TRUE(read(yaml));
    TEST_ASSERT_EQUAL_UINT8(0, problems.count);
    TEST_ASSERT_EQUAL_UINT16(11, layout.size());

    const SlideWidget& box = layout[0];
    TEST_ASSERT_EQUAL(WidgetKind::RECT, box.kind);
    TEST_ASSERT_EQUAL_STRING("box", box.name);
    TEST_ASSERT_EQUAL_UINT8(0, box.depth);
    TEST_ASSERT_EQUAL_UINT16(3, box.end);
    TEST_ASSERT_EQUAL_INT32(-10, box.x);
    TEST_ASSERT_EQUAL_INT32(20, box.y);
    TEST_ASSERT_EQUAL_INT32(lv_pct(50), box.width);
    TEST_ASSERT_EQUAL_INT32(LV_SIZE_CONTENT, box.height);
    TEST_ASSERT_EQUAL(WidgetAlign::BOTTOM_RIGHT, box.align);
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
    TEST_ASSERT_EQUAL_INT32(1, stack.padTop);
    TEST_ASSERT_EQUAL_INT32(2, stack.padBottom);
    TEST_ASSERT_EQUAL_INT32(3, stack.padLeft);
    TEST_ASSERT_EQUAL_INT32(5, stack.padRight);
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
    TEST_ASSERT_EQUAL_INT32(3, label.marginTop);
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
    TEST_ASSERT_EQUAL_UINT16(1, layout.find("box") + 1);
    TEST_ASSERT_EQUAL_UINT16(SlideLayout::NONE, layout.find("nothing"));
}

// mistakes: each mistake of a file is reported once with its line and column, and the rest of the
// file reads.
void testMistakes() {
    const char* yaml = "widgets:\n"               // 1
                       "  - type: label\n"        // 2
                       "    size: 3\n"            // 3
                       "    x: 9999\n"            // 4
                       "    align: middle\n"      // 5
                       "    color: pink\n"        // 6
                       "    font: comic\n"        // 7
                       "    width: 50px\n"        // 8
                       "    wrap: maybe\n"        // 9
                       "  - type: sunburst_background\n"   // 10
                       "  - type: rect\n"         // 11
                       "    on_press: go\n"       // 12
                       "  - type: wheel\n"        // 13
                       "  - name: nameless\n"     // 14
                       "  - type: label\n"        // 15
                       "    text: fine\n"         // 16
                       "    animate: {to: 3}\n"   // 17
                       "title: none\n";           // 18
    TEST_ASSERT_FALSE(read(yaml, SlideReader::Format::SLIDE));
    TEST_ASSERT_EQUAL_UINT8(13, problems.count);
    expectProblem(0, 18, 1, "title: unknown key of a slide");
    expectProblem(1, 3, 5, "size: unknown key of a label");
    expectProblem(2, 4, 5, "x takes a whole number from -640 to 640");
    expectProblem(3, 5, 5, "align \"middle\" unknown");
    expectProblem(4, 6, 5, "color \"pink\" is none of the palette's");
    expectProblem(5, 7, 5, "font \"comic\" is none of the host's");
    expectProblem(6, 8, 5, "width takes pixels");
    expectProblem(7, 9, 5, "wrap is true or false");
    expectProblem(8, 10, 5, "sunburst_background belongs to a host's layout");
    expectProblem(9, 12, 5, "on_press belongs to a host's layout");
    expectProblem(10, 13, 5, "type \"wheel\" is no kind of widget");
    expectProblem(11, 14, 0, "is no kind of widget");
    expectProblem(12, 17, 5, "an animation needs property and ms");
    // the label, the rect and the second label read, each with what was right in it
    TEST_ASSERT_EQUAL_UINT16(3, layout.size());
    TEST_ASSERT_EQUAL(WidgetKind::LABEL, layout[0].kind);
    TEST_ASSERT_EQUAL_INT32(0, layout[0].x);
    TEST_ASSERT_EQUAL(WidgetKind::RECT, layout[1].kind);
    TEST_ASSERT_EQUAL_STRING("", layout[1].onPress);
    TEST_ASSERT_EQUAL_STRING("fine", layout[2].text);
    TEST_ASSERT_EQUAL(AnimatedProperty::NONE, layout[2].animate.property);
}

// room: a widget past the layout's room and a text past its room for text are each reported.
void testRoom() {
    SlideWidget small[2];
    char smallText[12];
    SlideLayout tight(small, 2, smallText, sizeof smallText);
    const char* yaml = "widgets:\n"
                       "  - {type: label, text: short}\n"
                       "  - {type: label, text: far too long}\n"
                       "  - {type: label, text: x}\n";
    TEST_ASSERT_FALSE(read(yaml, SlideReader::Format::SLIDE, tight));
    TEST_ASSERT_EQUAL_UINT8(2, problems.count);
    expectProblem(0, 3, 0, "no room for the text");
    expectProblem(1, 4, 0, "holds no more widgets");
    TEST_ASSERT_EQUAL_UINT16(2, tight.size());
    TEST_ASSERT_EQUAL_STRING("short", tight[0].text);
    TEST_ASSERT_EQUAL_STRING("", tight[1].text);
}

// depth: widgets deeper than a tree holds are reported, and those above them read.
void testDepth() {
    static char yaml[FILE_BYTES];
    size_t at = 0;
    at += size_t(snprintf(yaml + at, sizeof yaml - at, "widgets: "));
    const uint8_t levels = SlideReader::DEPTH + 1;
    for (uint8_t i = 0; i < levels; ++i) {
        at += size_t(snprintf(yaml + at, sizeof yaml - at, "[{type: stack, name: s%u%s",
                              unsigned(i), i + 1 < levels ? ", widgets: " : ""));
    }
    for (uint8_t i = 0; i < levels; ++i) {
        at += size_t(snprintf(yaml + at, sizeof yaml - at, "}]"));
    }
    snprintf(yaml + at, sizeof yaml - at, "\n");
    read(yaml);
    TEST_ASSERT_EQUAL_UINT8(1, problems.count);
    TEST_ASSERT_NOT_NULL(strstr(problems.texts[0], "deeper than"));
    TEST_ASSERT_EQUAL_UINT16(SlideReader::DEPTH, layout.size());
    TEST_ASSERT_EQUAL_UINT8(SlideReader::DEPTH - 1, layout[SlideReader::DEPTH - 1].depth);
    TEST_ASSERT_EQUAL_UINT16(SlideReader::DEPTH, layout[0].end);
}

const char* const BUILD = "widgets:\n"
                          "  - type: rect\n"
                          "    name: box\n"
                          "    x: 10\n"
                          "    y: 20\n"
                          "    width: 100\n"
                          "    height: 50\n"
                          "    color: velvet\n"
                          "    widgets:\n"
                          "      - type: label\n"
                          "        name: caption\n"
                          "        text: HELLO\n"
                          "        font: archivo_black_20\n"
                          "        color: gold\n"
                          "        align: center\n"
                          "  - type: stack\n"
                          "    name: column\n"
                          "    gap: 4\n"
                          "    y: 100\n"
                          "    width: 200\n"
                          "    widgets:\n"
                          "      - {type: rect, name: a, width: 20, height: 10}\n"
                          "      - {type: rect, name: b, width: 20, height: 10, margin_top: 3}\n"
                          "  - {type: label, name: ghost, text: x, hidden: true}\n";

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

// skip: a widget its user skips is not built, with the widgets inside it.
void testSkip() {
    Context context;
    Rig rig;
    TEST_ASSERT_TRUE(read(BUILD));
    layout.named("box")->skip = true;
    TEST_ASSERT_EQUAL_UINT16(4, slide.build(rig.parent, layout, context));
    TEST_ASSERT_NULL(slide.object("box"));
    TEST_ASSERT_NULL(slide.object("caption"));
    TEST_ASSERT_NOT_NULL(slide.object("column"));
    TEST_ASSERT_EQUAL_PTR(slide.object("column"), lv_obj_get_child(rig.parent, 0));
}

// values: a label shows the value its braces name and follows its changes, and a name without a
// value shows the text.
void testValues() {
    Context context;
    Rig rig;
    TEST_ASSERT_TRUE(read("widgets:\n"
                          "  - {type: label, name: score, text: \"Score {score} pts\"}\n"
                          "  - {type: label, name: player, text: \"{player} plays\"}\n"
                          "  - {type: label, name: none, text: \"{nothing}\"}\n"));
    slide.build(rig.parent, layout, context);
    TEST_ASSERT_EQUAL_STRING("Score 12 pts", lv_label_get_text(slide.object("score")));
    TEST_ASSERT_EQUAL_STRING("ADA plays", lv_label_get_text(slide.object("player")));
    TEST_ASSERT_EQUAL_STRING("{nothing}", lv_label_get_text(slide.object("none")));
    lv_subject_set_int(context.score, 340);
    lv_subject_set_string(context.player, "BOB");
    TEST_ASSERT_EQUAL_STRING("Score 340 pts", lv_label_get_text(slide.object("score")));
    TEST_ASSERT_EQUAL_STRING("BOB plays", lv_label_get_text(slide.object("player")));
}

// pictures: an image, an animation and a video ask the context for their files, an animation shows
// its pictures one after another, and a missing picture keeps its place.
void testPictures() {
    Context context;
    Rig rig;
    TEST_ASSERT_TRUE(read("widgets:\n"
                          "  - {type: image, name: logo, file: logo.bin}\n"
                          "  - {type: image, name: gone, file: missing.bin}\n"
                          "  - {type: animation, name: spin, frames: [f0.bin, f1.bin, f2.bin], "
                          "frame_ms: 100}\n"
                          "  - {type: video, name: film, file: intro, loop: false, width: 160, "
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
    TEST_ASSERT_TRUE(read("widgets:\n"
                          "  - {type: rect, name: mover, width: 10, height: 10, "
                          "animate: {property: x, from: 0, to: 100, ms: 200}}\n"));
    slide.build(rig.parent, layout, context);
    lv_obj_t* mover = slide.object("mover");
    TEST_ASSERT_EQUAL_INT32(0, lv_obj_get_x(mover));
    run(100);
    TEST_ASSERT_INT32_WITHIN(20, 50, lv_obj_get_x(mover));
    run(150);
    TEST_ASSERT_EQUAL_INT32(100, lv_obj_get_x(mover));
}

// controls: a host's button, card, bulb, sunburst background and backdrop take their parameters.
void testControls() {
    Context context;
    Rig rig;
    TEST_ASSERT_TRUE(read("widgets:\n"
                          "  - {type: sunburst_background, name: background, dim: false}\n"
                          "  - type: backdrop\n"
                          "    name: cover\n"
                          "    shade: false\n"
                          "    widgets:\n"
                          "      - type: card\n"
                          "        name: card\n"
                          "        tone: fault\n"
                          "        title: TWO FAULTS\n"
                          "        width: 200\n"
                          "        height: 120\n"
                          "        align: center\n"
                          "        widgets:\n"
                          "          - {type: bulb, name: bulb, light: failed, x: 8, y: 40}\n"
                          "          - {type: button, name: yes, plaque: red, text: YES, "
                          "width: 90, align: bottom_mid, y: -8}\n"));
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

// tables: every kind and key has a name and a text for the editor, no name is taken twice, and the
// palette and the fonts are listed to their end.
void testTables() {
    size_t kindCount = 0;
    size_t commonCount = 0;
    size_t animationCount = 0;
    const SlideReader::Kind* kinds = SlideReader::kinds(kindCount);
    const SlideReader::Key* common = SlideReader::commonKeys(commonCount);
    const SlideReader::Key* animation = SlideReader::animationKeys(animationCount);
    TEST_ASSERT_EQUAL_size_t(11, kindCount);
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
    TEST_ASSERT_EQUAL_size_t(7, animationCount);
    TEST_ASSERT_EQUAL_STRING("property", animation[0].name);
    TEST_ASSERT_EQUAL_STRING("night", SlideReader::colorName(0));
    TEST_ASSERT_EQUAL_STRING("dim_text", SlideReader::colorName(20));
    TEST_ASSERT_NULL(SlideReader::colorName(21));
    TEST_ASSERT_EQUAL_STRING("archivo_black_9", SlideReader::fontName(0));
    TEST_ASSERT_EQUAL_STRING("montserrat_bold_16", SlideReader::fontName(15));
    TEST_ASSERT_NULL(SlideReader::fontName(16));
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(testRead);
    RUN_TEST(testMistakes);
    RUN_TEST(testRoom);
    RUN_TEST(testDepth);
    RUN_TEST(testBuild);
    RUN_TEST(testSkip);
    RUN_TEST(testValues);
    RUN_TEST(testPictures);
    RUN_TEST(testAnimate);
    RUN_TEST(testControls);
    RUN_TEST(testTables);
    return UNITY_END();
}
