#include "slide-reader.h"
#include "logging/debug-log.h"
#include <stdio.h>
#include <string.h>

namespace {
using Key = SlideReader::Key;
using Kind = SlideReader::Kind;
using Value = SlideReader::Value;

constexpr size_t PROBLEM_BYTES = 128;   // a decision: one mistake's text with its end
constexpr int32_t PLACE_MIN = -640;     // a place may lie off the 320 × 240 screen by its width
constexpr int32_t PLACE_MAX = 640;
constexpr int32_t SIZE_MAX_PX = 640;
constexpr int32_t PERCENT_MAX = 100;
constexpr int32_t ROOM_MAX_PX = 240;   // a gap, a padding or a margin within the screen's height
constexpr int32_t GROW_MAX = 10;
constexpr int32_t OPACITY_MAX = 255;
constexpr int32_t RADIUS_MAX = 120;
constexpr int32_t BORDER_MAX = 20;
constexpr int32_t TIME_MAX_MS = 60000;   // a decision: an animation's longest time
constexpr int32_t VALUE_MIN = -1000;     // an animation's start and target, places included
constexpr int32_t VALUE_MAX = 1000;

/// Gets how many entries a table holds, as a key's choices or a kind's keys count them.
template <typename T, size_t N> constexpr uint8_t countOf(const T (&)[N]) {
    return uint8_t(N);
}

const char* const ALIGNS[] = {"none",     "center",    "top_left",    "top_mid",    "top_right",
                              "left_mid", "right_mid", "bottom_left", "bottom_mid", "bottom_right"};
const char* const OVERFLOWS[] = {"hidden", "visible"};
const char* const TEXT_ALIGNS[] = {"auto", "left", "center", "right"};
const char* const FLOWS[] = {"column", "row", "column_wrap", "row_wrap"};
const char* const MAINS[] = {"start",         "center",       "end",
                             "space_between", "space_around", "space_evenly"};
const char* const CROSSES[] = {"start", "center", "end"};
const char* const PLAQUES[] = {"red", "gold", "violet"};
const char* const TONES[] = {"note", "fault", "warning", "works"};
const char* const LIGHTS[] = {"lit", "unlit", "works", "warning", "failed", "unconfirmed"};
const char* const PROPERTIES[] = {"x", "y", "opacity", "width", "height"};

const Key COMMON[] = {
    {"name", Value::TEXT, 0, 0, nullptr, 0, false, "finds the widget"},
    {"x", Value::NUMBER, PLACE_MIN, PLACE_MAX, nullptr, 0, false,
     "pixels from the left or the align"},
    {"y", Value::NUMBER, PLACE_MIN, PLACE_MAX, nullptr, 0, false,
     "pixels from the top or the align"},
    {"width", Value::SIZE, 0, SIZE_MAX_PX, nullptr, 0, false, "pixels, a share or content"},
    {"height", Value::SIZE, 0, SIZE_MAX_PX, nullptr, 0, false, "pixels, a share or content"},
    {"align", Value::CHOICE, 0, 0, ALIGNS, countOf(ALIGNS), false, "the place on the parent"},
    {"hidden", Value::FLAG, 0, 0, nullptr, 0, false, "built but not shown"},
    {"margin_top", Value::NUMBER, 0, ROOM_MAX_PX, nullptr, 0, false, "room above it in a stack"},
    {"grow", Value::NUMBER, 0, GROW_MAX, nullptr, 0, false, "its share of a stack's free room"},
    {"overflow", Value::CHOICE, 0, 0, OVERFLOWS, countOf(OVERFLOWS), false, "draws past its edges"},
    {"animate", Value::ANIMATION, 0, 0, nullptr, 0, false, "moves one property over a time"},
    {"on_press", Value::TEXT, 0, 0, nullptr, 0, true, "the view's action a press reports"},
};
const Key ANIMATION[] = {
    {"property", Value::CHOICE, 0, 0, PROPERTIES, countOf(PROPERTIES), false, "what changes"},
    {"from", Value::NUMBER, VALUE_MIN, VALUE_MAX, nullptr, 0, false, "the start"},
    {"to", Value::NUMBER, VALUE_MIN, VALUE_MAX, nullptr, 0, false, "the target"},
    {"ms", Value::NUMBER, 1, TIME_MAX_MS, nullptr, 0, false, "the time from start to target"},
    {"delay", Value::NUMBER, 0, TIME_MAX_MS, nullptr, 0, false, "the wait before it starts"},
    {"back", Value::FLAG, 0, 0, nullptr, 0, false, "goes back to the start"},
    {"repeat", Value::FLAG, 0, 0, nullptr, 0, false, "runs over and over"},
};

const Key TEXT = {"text", Value::TEXT, 0, 0, nullptr, 0, false, "the text, a value in braces"};
const Key FONT = {"font", Value::FONT, 0, 0, nullptr, 0, false, "one of the host's fonts"};
const Key COLOR = {"color", Value::COLOR, 0, 0, nullptr, 0, false, "a color of the palette"};
const Key OPACITY = {"opacity", Value::NUMBER, 0, OPACITY_MAX, nullptr, 0, false, "0 to 255"};
const Key WRAP = {"wrap", Value::FLAG, 0, 0, nullptr, 0, false, "breaks the text at the width"};
const Key RECOLOR = {"recolor", Value::FLAG, 0,     0,
                     nullptr,   0,           false, "takes colors written #78ffe6 text#"};
const Key TEXT_ALIGN = {"text_align", Value::CHOICE,        0,     0,
                        TEXT_ALIGNS,  countOf(TEXT_ALIGNS), false, "the text's place in the label"};
const Key FILE_KEY = {"file",  Value::TEXT, 0,     0,
                      nullptr, 0,           false, "the picture's or video's file"};
const Key LOOP = {"loop", Value::FLAG, 0, 0, nullptr, 0, false, "starts again at its end"};
const Key FRAMES = {"frames", Value::FILES, 0, 0, nullptr, 0, false, "the pictures in order"};
const Key FRAME_MS = {
    "frame_ms", Value::NUMBER, 1, TIME_MAX_MS, nullptr, 0, false, "how long each picture shows"};
const Key RADIUS = {"radius", Value::NUMBER, 0, RADIUS_MAX, nullptr, 0, false, "rounded corners"};
const Key BORDER_COLOR = {"border_color", Value::COLOR, 0, 0, nullptr, 0, false, "the rim"};
const Key BORDER_WIDTH = {"border_width", Value::NUMBER,     0, BORDER_MAX, nullptr, 0,
                          false,          "the rim's pixels"};
const Key CLICKABLE = {"clickable", Value::FLAG, 0, 0, nullptr, 0, false, "takes the touch"};
const Key WIDGETS = {"widgets", Value::WIDGETS, 0, 0, nullptr, 0, false, "the widgets inside"};
const Key FLOW = {"flow", Value::CHOICE, 0, 0, FLOWS, countOf(FLOWS), false, "a column or a row"};
const Key GAP = {"gap", Value::NUMBER, 0, ROOM_MAX_PX, nullptr, 0, false, "between two widgets"};
const Key PAD_TOP = {"pad_top", Value::NUMBER, 0, ROOM_MAX_PX, nullptr, 0, false, "room inside"};
const Key PAD_BOTTOM = {"pad_bottom", Value::NUMBER, 0, ROOM_MAX_PX, nullptr, 0,
                        false,        "room inside"};
const Key PAD_LEFT = {"pad_left", Value::NUMBER, 0, ROOM_MAX_PX, nullptr, 0, false, "room inside"};
const Key PAD_RIGHT = {"pad_right", Value::NUMBER, 0, ROOM_MAX_PX, nullptr, 0,
                       false,       "room inside"};
const Key MAIN = {"main", Value::CHOICE,  0,     0,
                  MAINS,  countOf(MAINS), false, "the widgets along it"};
const Key CROSS = {"cross", Value::CHOICE,    0,     0,
                   CROSSES, countOf(CROSSES), false, "the widgets across it"};
const Key PLAQUE = {"plaque", Value::CHOICE,    0,     0,
                    PLAQUES,  countOf(PLAQUES), false, "the plaque's color"};
const Key TITLE = {"title", Value::TEXT, 0,     0,
                   nullptr, 0,           false, "the strip's text, none if empty"};
const Key TONE = {"tone", Value::CHOICE, 0, 0, TONES, countOf(TONES), false, "the rim's color"};
const Key LIGHT = {"light", Value::CHOICE,   0,     0,
                   LIGHTS,  countOf(LIGHTS), false, "what the bulb shows"};
const Key DIM = {"dim", Value::FLAG, 0, 0, nullptr, 0, false, "the faint rays behind a page"};
const Key SHADE = {"shade", Value::FLAG, 0, 0, nullptr, 0, false, "dims what lies beneath"};

const Key* const LABEL_KEYS[] = {&TEXT, &FONT, &COLOR, &OPACITY, &WRAP, &RECOLOR, &TEXT_ALIGN};
const Key* const IMAGE_KEYS[] = {&FILE_KEY};
const Key* const VIDEO_KEYS[] = {&FILE_KEY, &LOOP};
const Key* const ANIMATION_KEYS[] = {&FRAMES, &FRAME_MS, &LOOP};
const Key* const RECT_KEYS[] = {&COLOR,        &OPACITY,   &RADIUS, &BORDER_COLOR,
                                &BORDER_WIDTH, &CLICKABLE, &WIDGETS};
const Key* const STACK_KEYS[] = {&FLOW,      &GAP,  &PAD_TOP, &PAD_BOTTOM, &PAD_LEFT,
                                 &PAD_RIGHT, &MAIN, &CROSS,   &WIDGETS};
const Key* const BUTTON_KEYS[] = {&TEXT, &PLAQUE};
const Key* const CARD_KEYS[] = {&TITLE, &TONE, &WIDGETS};
const Key* const BULB_KEYS[] = {&LIGHT};
const Key* const SUNBURST_BACKGROUND_KEYS[] = {&DIM};
const Key* const BACKDROP_KEYS[] = {&SHADE, &WIDGETS};

const Kind KINDS[] = {
    {"label", WidgetKind::LABEL, LABEL_KEYS, countOf(LABEL_KEYS), false,
     "a text in one of the host's fonts"},
    {"image", WidgetKind::IMAGE, IMAGE_KEYS, countOf(IMAGE_KEYS), false, "a picture file"},
    {"video", WidgetKind::VIDEO, VIDEO_KEYS, countOf(VIDEO_KEYS), false,
     "a video in the widget's place"},
    {"animation", WidgetKind::ANIMATION, ANIMATION_KEYS, countOf(ANIMATION_KEYS), false,
     "pictures one after another"},
    {"rect", WidgetKind::RECT, RECT_KEYS, countOf(RECT_KEYS), false, "a rectangle holding widgets"},
    {"stack", WidgetKind::STACK, STACK_KEYS, countOf(STACK_KEYS), false,
     "widgets in a row or a column"},
    {"button", WidgetKind::BUTTON, BUTTON_KEYS, countOf(BUTTON_KEYS), false,
     "a plaque button 44 px high"},
    {"card", WidgetKind::CARD, CARD_KEYS, countOf(CARD_KEYS), false, "a card with a title strip"},
    {"bulb", WidgetKind::BULB, BULB_KEYS, countOf(BULB_KEYS), false, "a warning light"},
    {"sunburst_background", WidgetKind::SUNBURST_BACKGROUND, SUNBURST_BACKGROUND_KEYS,
     countOf(SUNBURST_BACKGROUND_KEYS), true, "the turning sunburst behind the parent's widgets"},
    {"backdrop", WidgetKind::BACKDROP, BACKDROP_KEYS, countOf(BACKDROP_KEYS), true,
     "a cover across the parent that takes every touch"},
};

struct NamedColor {
    const char* name;
    uint32_t rgb;
};
const NamedColor COLORS[] = {
    {"night", controls::color::NIGHT},       {"velvet", controls::color::VELVET},
    {"ray", controls::color::RAY},           {"frame", controls::color::FRAME},
    {"cabinet", controls::color::CABINET},   {"shadow", controls::color::SHADOW},
    {"gold", controls::color::GOLD},         {"bulb", controls::color::BULB},
    {"bulb_off", controls::color::BULB_OFF}, {"cream", controls::color::CREAM},
    {"cyan", controls::color::CYAN},         {"ramp", controls::color::RAMP},
    {"board", controls::color::BOARD},       {"green", controls::color::GREEN},
    {"neon", controls::color::NEON},         {"amber", controls::color::AMBER},
    {"muted", controls::color::MUTED},       {"fault_text", controls::color::FAULT_TEXT},
    {"on_gold", controls::color::ON_GOLD},   {"gray", controls::color::GRAY},
    {"dim_text", controls::color::DIM_TEXT},
};

struct NamedFont {
    const char* name;
    const lv_font_t* font;
};
const NamedFont FONTS[] = {
    {"archivo_black_9", &archivo_black_9},
    {"archivo_black_12", &archivo_black_12},
    {"archivo_black_13", &archivo_black_13},
    {"archivo_black_14", &archivo_black_14},
    {"archivo_black_17", &archivo_black_17},
    {"archivo_black_20", &archivo_black_20},
    {"archivo_black_30", &archivo_black_30},
    {"archivo_black_40", &archivo_black_40},
    {"jetbrains_mono_bold_12", &jetbrains_mono_bold_12},
    {"jetbrains_mono_bold_16", &jetbrains_mono_bold_16},
    {"jetbrains_mono_bold_20", &jetbrains_mono_bold_20},
    {"montserrat_semibold_12", &montserrat_semibold_12},
    {"montserrat_semibold_14", &montserrat_semibold_14},
    {"montserrat_bold_12", &montserrat_bold_12},
    {"montserrat_bold_14", &montserrat_bold_14},
    {"montserrat_bold_16", &montserrat_bold_16},
};

/// Reads one file's widgets and reports each mistake with its place.
class Reader {
public:
    Reader(const YamlTree& tree, const char* file, SlideReader::Format format, SlideLayout& layout,
           FileReport& report)
        : tree(tree), file(file), host(format == SlideReader::Format::HOST), layout(layout),
          report(report) {}

    bool read();

private:
    void problem(YamlTree::Id at, const char* format, const char* a = "", const char* b = "");
    const Key* keyOf(const Kind& kind, const char* name) const;
    bool number(YamlTree::Id id, const Key& key, int32_t& v);
    bool size(YamlTree::Id id, const Key& key, int32_t& v);
    bool flag(YamlTree::Id id, bool& v);
    bool choice(YamlTree::Id id, const Key& key, uint8_t& v);
    const char* text(YamlTree::Id id);
    void apply(SlideWidget& w, YamlTree::Id id, const Key& key);
    void animation(SlideWidget& w, YamlTree::Id id);
    uint16_t widget(YamlTree::Id item, uint8_t depth, YamlTree::Id& children);

    const YamlTree& tree;
    const char* file;
    bool host;
    SlideLayout& layout;
    FileReport& report;
    bool ok = true;
};

void Reader::problem(YamlTree::Id at, const char* format, const char* a, const char* b) {
    char t[PROBLEM_BYTES];
    snprintf(t, sizeof t, format, a, b);
    const uint16_t line = at == YamlTree::NONE ? 0 : tree.line(at);
    const uint16_t column = at == YamlTree::NONE ? 0 : tree.column(at);
    DEBUG_LOG("SlideReader: %s:%u:%u: %s\n", file, line, column, t);
    report.found({file, line, column, t});
    ok = false;
}

const Key* Reader::keyOf(const Kind& kind, const char* name) const {
    for (const Key& k : COMMON) {
        if (strcmp(k.name, name) == 0) {
            return &k;
        }
    }
    for (uint8_t i = 0; i < kind.keyCount; ++i) {
        if (strcmp(kind.keys[i]->name, name) == 0) {
            return kind.keys[i];
        }
    }
    return nullptr;
}

bool Reader::number(YamlTree::Id id, const Key& key, int32_t& v) {
    double d = 0;
    if (tree.kind(id) != YamlTree::Kind::VALUE || !YamlTree::readNumber(tree.text(id), d) ||
        d < key.min || d > key.max || d != double(int32_t(d))) {
        char range[PROBLEM_BYTES];
        snprintf(range, sizeof range, "%ld to %ld", static_cast<long>(key.min),
                 static_cast<long>(key.max));
        problem(id, "%s takes a whole number from %s", key.name, range);
        return false;
    }
    v = int32_t(d);
    return true;
}

bool Reader::size(YamlTree::Id id, const Key& key, int32_t& v) {
    const char* t = tree.text(id);
    const size_t n = strlen(t);
    if (tree.kind(id) == YamlTree::Kind::VALUE && strcmp(t, "content") == 0) {
        v = LV_SIZE_CONTENT;
        return true;
    }
    if (tree.kind(id) == YamlTree::Kind::VALUE && n > 1 && t[n - 1] == '%') {
        char digits[PROBLEM_BYTES];
        snprintf(digits, sizeof digits, "%.*s", static_cast<int>(n - 1), t);
        double d = 0;
        if (YamlTree::readNumber(digits, d) && d >= 0 && d <= PERCENT_MAX &&
            d == double(int32_t(d))) {
            v = lv_pct(int32_t(d));
            return true;
        }
    } else {
        double d = 0;
        if (tree.kind(id) == YamlTree::Kind::VALUE && YamlTree::readNumber(t, d) && d >= key.min &&
            d <= key.max && d == double(int32_t(d))) {
            v = int32_t(d);
            return true;
        }
    }
    problem(id, "%s takes pixels, a share such as 50%% or content, not \"%s\"", key.name, t);
    return false;
}

bool Reader::flag(YamlTree::Id id, bool& v) {
    const char* t = tree.text(id);
    if (strcmp(t, "true") == 0 || strcmp(t, "false") == 0) {
        v = t[0] == 't';
        return true;
    }
    problem(id, "%s is true or false", tree.name(id));
    return false;
}

bool Reader::choice(YamlTree::Id id, const Key& key, uint8_t& v) {
    const char* t = tree.text(id);
    for (uint8_t i = 0; i < key.choiceCount; ++i) {
        if (strcmp(key.choices[i], t) == 0) {
            v = i;
            return true;
        }
    }
    problem(id, "%s \"%s\" unknown", key.name, t);
    return false;
}

const char* Reader::text(YamlTree::Id id) {
    const char* t = tree.text(id);
    const char* copy = layout.keep(t, strlen(t));
    if (copy == nullptr) {
        problem(id, "the layout has no room for the text \"%s\"", t);
        return "";
    }
    return copy;
}

void Reader::animation(SlideWidget& w, YamlTree::Id id) {
    if (tree.kind(id) != YamlTree::Kind::SECTION) {
        problem(id, "animate is a section of property, from, to and ms");
        return;
    }
    WidgetAnimation& a = w.animate;
    for (YamlTree::Id k = tree.first(id); k != YamlTree::NONE; k = tree.next(k)) {
        const char* name = tree.name(k);
        const Key* key = nullptr;
        for (const Key& c : ANIMATION) {
            key = strcmp(c.name, name) == 0 ? &c : key;
        }
        if (key == nullptr) {
            problem(k, "%s: unknown key of an animation", name);
            continue;
        }
        int32_t v = 0;
        uint8_t c = 0;
        if (key->value == Value::CHOICE && choice(k, *key, c)) {
            a.property = AnimatedProperty(c + 1);
        } else if (key->value == Value::FLAG) {
            flag(k, strcmp(name, "back") == 0 ? a.back : a.repeat);
        } else if (key->value == Value::NUMBER && number(k, *key, v)) {
            if (strcmp(name, "from") == 0) {
                a.from = v;
            } else if (strcmp(name, "to") == 0) {
                a.to = v;
            } else if (strcmp(name, "ms") == 0) {
                a.ms = uint16_t(v);
            } else {
                a.delayMs = uint16_t(v);
            }
        }
    }
    if (a.property == AnimatedProperty::NONE || a.ms == 0) {
        problem(id, "an animation needs property and ms");
        a.property = AnimatedProperty::NONE;
    }
}

void Reader::apply(SlideWidget& w, YamlTree::Id id, const Key& key) {
    const char* name = key.name;
    const auto is = [name](const char* n) { return strcmp(name, n) == 0; };
    int32_t v = 0;
    uint8_t c = 0;
    switch (key.value) {
    case Value::NUMBER:
        if (!number(id, key, v)) {
            return;
        }
        if (is("x")) {
            w.x = v;
        } else if (is("y")) {
            w.y = v;
        } else if (is("margin_top")) {
            w.marginTop = v;
        } else if (is("grow")) {
            w.grow = uint8_t(v);
        } else if (is("opacity")) {
            w.opacity = uint8_t(v);
        } else if (is("frame_ms")) {
            w.frameMs = uint16_t(v);
        } else if (is("radius")) {
            w.radius = v;
        } else if (is("border_width")) {
            w.borderWidth = v;
        } else if (is("gap")) {
            w.gap = v;
        } else if (is("pad_top")) {
            w.padTop = v;
        } else if (is("pad_bottom")) {
            w.padBottom = v;
        } else if (is("pad_left")) {
            w.padLeft = v;
        } else if (is("pad_right")) {
            w.padRight = v;
        }
        return;
    case Value::SIZE:
        if (size(id, key, v)) {
            (is("width") ? w.width : w.height) = v;
        }
        return;
    case Value::TEXT: {
        const char* t = text(id);
        if (is("name")) {
            w.name = t;
        } else if (is("on_press")) {
            w.onPress = t;
        } else {
            w.text = t;
        }
        return;
    }
    case Value::FLAG: {
        bool f = false;
        if (!flag(id, f)) {
            return;
        }
        if (is("hidden")) {
            w.hidden = f;
        } else if (is("wrap")) {
            w.wrap = f;
        } else if (is("recolor")) {
            w.recolor = f;
        } else if (is("loop")) {
            w.loop = f;
        } else if (is("clickable")) {
            w.clickable = f;
        } else if (is("dim")) {
            w.dim = f;
        } else if (is("shade")) {
            w.shade = f;
        }
        return;
    }
    case Value::CHOICE:
        if (!choice(id, key, c)) {
            return;
        }
        if (is("align")) {
            w.align = WidgetAlign(c);
        } else if (is("overflow")) {
            w.overflowVisible = c == 1;
        } else if (is("text_align")) {
            const lv_text_align_t aligns[] = {LV_TEXT_ALIGN_AUTO, LV_TEXT_ALIGN_LEFT,
                                              LV_TEXT_ALIGN_CENTER, LV_TEXT_ALIGN_RIGHT};
            w.textAlign = aligns[c];
        } else if (is("flow")) {
            const lv_flex_flow_t flows[] = {LV_FLEX_FLOW_COLUMN, LV_FLEX_FLOW_ROW,
                                            LV_FLEX_FLOW_COLUMN_WRAP, LV_FLEX_FLOW_ROW_WRAP};
            w.flow = flows[c];
        } else if (is("main") || is("cross")) {
            const lv_flex_align_t aligns[] = {
                LV_FLEX_ALIGN_START,        LV_FLEX_ALIGN_CENTER,
                LV_FLEX_ALIGN_END,          LV_FLEX_ALIGN_SPACE_BETWEEN,
                LV_FLEX_ALIGN_SPACE_AROUND, LV_FLEX_ALIGN_SPACE_EVENLY};
            (is("main") ? w.mainAlign : w.crossAlign) = aligns[c];
        } else if (is("plaque")) {
            w.plaque = controls::Plaque(c);
        } else if (is("tone")) {
            w.tone = controls::Tone(c);
        } else if (is("light")) {
            w.light = controls::Light(c);
        }
        return;
    case Value::COLOR:
        for (const NamedColor& nc : COLORS) {
            if (strcmp(nc.name, tree.text(id)) == 0) {
                (is("color") ? w.color : w.borderColor) = nc.rgb;
                return;
            }
        }
        problem(id, "color \"%s\" is none of the palette's", tree.text(id));
        return;
    case Value::FONT:
        for (const NamedFont& nf : FONTS) {
            if (strcmp(nf.name, tree.text(id)) == 0) {
                w.font = nf.font;
                return;
            }
        }
        problem(id, "font \"%s\" is none of the host's", tree.text(id));
        return;
    case Value::FILES:
        if (tree.kind(id) != YamlTree::Kind::LIST) {
            problem(id, "frames is a list of picture files");
            return;
        }
        w.firstFrame = layout.frameTotal();
        for (YamlTree::Id f = tree.first(id); f != YamlTree::NONE; f = tree.next(f)) {
            if (!layout.addFrame(text(f))) {
                problem(f, "the layout holds no more frames");
                return;
            }
            ++w.frames;
        }
        return;
    case Value::ANIMATION:
        animation(w, id);
        return;
    case Value::WIDGETS:
        return;
    }
}

uint16_t Reader::widget(YamlTree::Id item, uint8_t depth, YamlTree::Id& children) {
    children = YamlTree::NONE;
    if (tree.kind(item) != YamlTree::Kind::SECTION) {
        problem(item, "a widget is a section of keys");
        return SlideLayout::NONE;
    }
    const YamlTree::Id type = tree.child(item, "type", strlen("type"));
    const Kind* kind = nullptr;
    for (const Kind& k : KINDS) {
        kind = type != YamlTree::NONE && strcmp(k.name, tree.text(type)) == 0 ? &k : kind;
    }
    if (kind == nullptr) {
        problem(type == YamlTree::NONE ? item : type, "type \"%s\" is no kind of widget",
                type == YamlTree::NONE ? "" : tree.text(type));
        return SlideLayout::NONE;
    }
    if (kind->host && !host) {
        problem(type, "%s belongs to a host's layout", kind->name);
        return SlideLayout::NONE;
    }
    SlideWidget* w = layout.add();
    if (w == nullptr) {
        problem(item, "the layout holds no more widgets");
        return SlideLayout::NONE;
    }
    const uint16_t at = uint16_t(layout.size() - 1);
    w->kind = kind->kind;
    w->depth = depth;
    for (YamlTree::Id k = tree.first(item); k != YamlTree::NONE; k = tree.next(k)) {
        const char* name = tree.name(k);
        if (strcmp(name, "type") == 0) {
            continue;
        }
        const Key* key = keyOf(*kind, name);
        if (key == nullptr) {
            problem(k, "%s: unknown key of a %s", name, kind->name);
        } else if (key->host && !host) {
            problem(k, "%s belongs to a host's layout", name);
        } else if (key->value == Value::WIDGETS) {
            if (tree.kind(k) != YamlTree::Kind::LIST) {
                problem(k, "widgets is a list of widgets");
            } else {
                children = k;
            }
        } else {
            apply(*w, k, *key);
        }
    }
    return at;
}

bool Reader::read() {
    layout.clear();
    const YamlTree::Id root = tree.root();
    for (YamlTree::Id k = tree.first(root); k != YamlTree::NONE; k = tree.next(k)) {
        if (strcmp(tree.name(k), "widgets") != 0) {
            problem(k, "%s: unknown key of a slide", tree.name(k));
        }
    }
    const YamlTree::Id top = tree.find("widgets");
    if (top == YamlTree::NONE || tree.kind(top) != YamlTree::Kind::LIST) {
        problem(top, "a slide needs a list of widgets");
        return false;
    }
    // The widgets inside a widget follow it in the layout. A stack of the lists being read walks
    // the file without recursion.
    struct Level {
        YamlTree::Id item;   // the next widget to read in this list
        uint16_t owner;      // the widget that holds the list, NONE for the top
    };
    Level levels[SlideReader::DEPTH];
    uint8_t depth = 1;
    levels[0] = {tree.first(top), SlideLayout::NONE};
    while (depth > 0) {
        Level& level = levels[depth - 1];
        if (level.item == YamlTree::NONE) {
            if (level.owner != SlideLayout::NONE) {
                layout[level.owner].end = layout.size();
            }
            --depth;
            continue;
        }
        const YamlTree::Id item = level.item;
        level.item = tree.next(item);
        YamlTree::Id children = YamlTree::NONE;
        const uint16_t at = widget(item, uint8_t(depth - 1), children);
        if (at == SlideLayout::NONE || children == YamlTree::NONE ||
            tree.first(children) == YamlTree::NONE) {
            continue;
        }
        if (depth >= SlideReader::DEPTH) {
            problem(children, "widgets lie deeper than the reader follows");
            continue;
        }
        levels[depth++] = {tree.first(children), at};
    }
    return ok;
}
}   // namespace

bool SlideReader::read(const YamlTree& tree, const char* file, Format format, SlideLayout& layout,
                       FileReport& report) {
    Reader reader(tree, file, format, layout, report);
    return reader.read();
}

const SlideReader::Kind* SlideReader::kinds(size_t& count) {
    count = sizeof KINDS / sizeof KINDS[0];
    return KINDS;
}

const SlideReader::Key* SlideReader::commonKeys(size_t& count) {
    count = sizeof COMMON / sizeof COMMON[0];
    return COMMON;
}

const SlideReader::Key* SlideReader::animationKeys(size_t& count) {
    count = sizeof ANIMATION / sizeof ANIMATION[0];
    return ANIMATION;
}

const char* SlideReader::colorName(size_t i) {
    return i < sizeof COLORS / sizeof COLORS[0] ? COLORS[i].name : nullptr;
}

const char* SlideReader::fontName(size_t i) {
    return i < sizeof FONTS / sizeof FONTS[0] ? FONTS[i].name : nullptr;
}
