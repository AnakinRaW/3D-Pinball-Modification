#include "slide-reader.h"
#include "components/fonts/fonts.h"
#include "logging/debug-log.h"
#include <stdio.h>
#include <string.h>
#include <type_traits>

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
constexpr int32_t SCALE_MIN = 10;   // a decision: a label's smallest and largest size in percent
constexpr int32_t SCALE_MAX = 400;
constexpr int32_t LETTER_SPACE_MAX = 20;   // a decision: the widest room between two letters
constexpr int32_t GLOW_MAX = 40;           // a decision: the widest glow around a rectangle
constexpr int32_t OUTLINE_MAX = 8;         // a decision: the widest outline of a lettering

/// Gets how many entries a table holds, as a key's choices or a kind's keys count them.
template <typename T, size_t N> constexpr uint8_t countOf(const T (&)[N]) {
    return uint8_t(N);
}

/// Gets whether two tables hold as many entries, as a key's choices and the values they stand for.
template <typename A, size_t N, typename B, size_t M>
constexpr bool paired(const A (&)[N], const B (&)[M]) {
    return N == M;
}

/// The class a member belongs to, and the member's type.
template <typename> struct Member;
template <typename C, typename T> struct Member<T C::*> {
    using Owner = C;
    using Type = T;
};

/// Puts a key's value into the member @p M of a widget or an animation, converted to its type.
template <auto M> void put(typename Member<decltype(M)>::Owner& o, const SlideReader::Reading& v) {
    using T = typename Member<decltype(M)>::Type;
    if constexpr (std::is_same<T, const char*>::value) {
        o.*M = v.text;
    } else if constexpr (std::is_same<T, Spacing>::value) {
        o.*M = v.spacing;
    } else {
        o.*M = T(v.number);
    }
}

/// Puts the value that a choice stands for, at the choice's place in @p VALUES, into the member
/// @p M.
template <auto M, const auto& VALUES>
void pick(typename Member<decltype(M)>::Owner& o, const SlideReader::Reading& v) {
    o.*M = VALUES[v.number];
}

constexpr const char* H_ALIGNS[] = {"left", "center", "right", "stretch"};
constexpr const char* V_ALIGNS[] = {"top", "center", "bottom", "stretch"};
constexpr WidgetAlign ALIGN_VALUES[] = {WidgetAlign::START, WidgetAlign::CENTER, WidgetAlign::END,
                                        WidgetAlign::STRETCH};
static_assert(paired(H_ALIGNS, ALIGN_VALUES) && paired(V_ALIGNS, ALIGN_VALUES),
              "an alignment for each name");
constexpr const char* OVERFLOWS[] = {"hidden", "visible"};   // 1 draws past the edges
constexpr const char* TEXT_ALIGNS[] = {"auto", "left", "center", "right"};
constexpr lv_text_align_t TEXT_ALIGN_VALUES[] = {LV_TEXT_ALIGN_AUTO, LV_TEXT_ALIGN_LEFT,
                                                 LV_TEXT_ALIGN_CENTER, LV_TEXT_ALIGN_RIGHT};
static_assert(paired(TEXT_ALIGNS, TEXT_ALIGN_VALUES), "a text alignment for each name");
constexpr const char* FLOWS[] = {"column", "row", "column_wrap", "row_wrap", "grid"};
constexpr uint8_t GRID_FLOW = 4;   // the place of "grid" among FLOWS
/// A state a widget's look may be given for, with what it means for the editor.
struct State {
    const char* name;
    const char* about;
};
constexpr State STATES[] = {
    {"turn", "The player whose turn it is, in a strip of players."},
};
constexpr char DEFAULT_TEMPLATE[] = "players";   // a strip of players' template without a name
// The keys a state cannot change: what the widget is called, holds and reports.
constexpr const char* FIXED_KEYS[] = {"name",     "children", "states",  "transitions",
                                      "on_press", "repeat",   "content", "template"};

/// Gets whether a key keeps one value across a widget's states.
bool fixed(const char* key) {
    for (const char* k : FIXED_KEYS) {
        if (strcmp(k, key) == 0) {
            return true;
        }
    }
    return false;
}

// A grid's columns place its widgets, so its flow stays a column's.
constexpr lv_flex_flow_t FLOW_VALUES[] = {LV_FLEX_FLOW_COLUMN, LV_FLEX_FLOW_ROW,
                                          LV_FLEX_FLOW_COLUMN_WRAP, LV_FLEX_FLOW_ROW_WRAP,
                                          LV_FLEX_FLOW_COLUMN};
static_assert(paired(FLOWS, FLOW_VALUES), "a flow for each name");
constexpr const char* MAINS[] = {"start",         "center",       "end",
                                 "space_between", "space_around", "space_evenly"};
constexpr lv_flex_align_t MAIN_VALUES[] = {LV_FLEX_ALIGN_START,        LV_FLEX_ALIGN_CENTER,
                                           LV_FLEX_ALIGN_END,          LV_FLEX_ALIGN_SPACE_BETWEEN,
                                           LV_FLEX_ALIGN_SPACE_AROUND, LV_FLEX_ALIGN_SPACE_EVENLY};
static_assert(paired(MAINS, MAIN_VALUES), "an alignment along the line for each name");
constexpr const char* CROSSES[] = {"start", "center", "end"};
constexpr lv_flex_align_t CROSS_VALUES[] = {LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER,
                                            LV_FLEX_ALIGN_END};
static_assert(paired(CROSSES, CROSS_VALUES), "an alignment across the line for each name");
constexpr const char* PLAQUES[] = {"red", "gold", "violet"};
constexpr controls::Plaque PLAQUE_VALUES[] = {controls::Plaque::RED, controls::Plaque::GOLD,
                                              controls::Plaque::VIOLET};
static_assert(paired(PLAQUES, PLAQUE_VALUES), "a plaque for each name");
constexpr const char* TONES[] = {"note", "fault", "warning", "works"};
constexpr controls::Tone TONE_VALUES[] = {controls::Tone::NOTE, controls::Tone::FAULT,
                                          controls::Tone::WARNING, controls::Tone::WORKS};
static_assert(paired(TONES, TONE_VALUES), "a tone for each name");
constexpr const char* LIGHTS[] = {"lit", "unlit", "works", "warning", "failed", "unconfirmed"};
constexpr controls::Light LIGHT_VALUES[] = {controls::Light::LIT,    controls::Light::UNLIT,
                                            controls::Light::WORKS,  controls::Light::WARNING,
                                            controls::Light::FAILED, controls::Light::UNCONFIRMED};
static_assert(paired(LIGHTS, LIGHT_VALUES), "a light for each name");
constexpr const char* PROPERTIES[] = {"x", "y", "opacity", "width", "height"};
constexpr AnimatedProperty PROPERTY_VALUES[] = {AnimatedProperty::X, AnimatedProperty::Y,
                                                AnimatedProperty::OPACITY, AnimatedProperty::WIDTH,
                                                AnimatedProperty::HEIGHT};
static_assert(paired(PROPERTIES, PROPERTY_VALUES), "a property for each name");
constexpr const char* EASES[] = {"linear", "in", "out", "in_out"};
constexpr Ease EASE_VALUES[] = {Ease::LINEAR, Ease::IN, Ease::OUT, Ease::IN_OUT};
static_assert(paired(EASES, EASE_VALUES), "an ease for each name");
constexpr const char* SCROLLS[] = {"none", "arrows", "bar"};
constexpr WidgetScroll SCROLL_VALUES[] = {WidgetScroll::NONE, WidgetScroll::ARROWS,
                                          WidgetScroll::BAR};
static_assert(paired(SCROLLS, SCROLL_VALUES), "a scroll for each name");
constexpr const char* LIST_SCROLLS[] = {"arrows", "bar"};
constexpr WidgetScroll LIST_SCROLL_VALUES[] = {WidgetScroll::ARROWS, WidgetScroll::BAR};
static_assert(paired(LIST_SCROLLS, LIST_SCROLL_VALUES), "a scroll for each name");
constexpr const char* SIDES[] = {"left", "right"};   // 1 stands at the right end
constexpr const char* BORDER_SIDES[] = {"full", "left", "right", "top", "bottom"};
constexpr lv_border_side_t BORDER_SIDE_VALUES[] = {LV_BORDER_SIDE_FULL, LV_BORDER_SIDE_LEFT,
                                                   LV_BORDER_SIDE_RIGHT, LV_BORDER_SIDE_TOP,
                                                   LV_BORDER_SIDE_BOTTOM};
static_assert(paired(BORDER_SIDES, BORDER_SIDE_VALUES), "a border side for each name");
constexpr const char* FILLS[] = {"sound", "light"};
constexpr controls::Fill FILL_VALUES[] = {controls::Fill::SOUND, controls::Fill::LIGHT};
static_assert(paired(FILLS, FILL_VALUES), "a fill for each name");
constexpr const char* SYMBOLS[] = {"none",    "left",   "right",   "up",       "down",   "warning",
                                   "close",   "ok",     "home",    "settings", "volume", "charge",
                                   "sd_card", "trophy", "sliders", "reset",    "stats"};
constexpr const char* SYMBOL_TEXTS[] = {"",
                                        LV_SYMBOL_LEFT,
                                        LV_SYMBOL_RIGHT,
                                        LV_SYMBOL_UP,
                                        LV_SYMBOL_DOWN,
                                        LV_SYMBOL_WARNING,
                                        LV_SYMBOL_CLOSE,
                                        LV_SYMBOL_OK,
                                        LV_SYMBOL_HOME,
                                        LV_SYMBOL_SETTINGS,
                                        LV_SYMBOL_VOLUME_MAX,
                                        LV_SYMBOL_CHARGE,
                                        LV_SYMBOL_SD_CARD,
                                        controls::ICON_TROPHY,
                                        controls::ICON_SLIDERS,
                                        controls::ICON_RESET,
                                        controls::ICON_STATS};
static_assert(paired(SYMBOLS, SYMBOL_TEXTS), "a symbol's text for each of its names");

/// Sets a stack's flow. A grid takes one column at least.
void setFlow(SlideWidget& w, const SlideReader::Reading& v) {
    w.flow = FLOW_VALUES[v.number];
    if (v.number == GRID_FLOW) {
        w.columns = w.columns > 0 ? w.columns : 1;
    }
}

/// Sets the symbol before a label's or a header button's text, or a row's icon, for which the row
/// keeps room before its texts.
void setSymbol(SlideWidget& w, const SlideReader::Reading& v) {
    w.symbol = SYMBOL_TEXTS[v.number];
    w.icon = w.kind == WidgetKind::ROW;
}

/// Sets where an animation starts, in place of where its widget stands.
void setFrom(WidgetAnimation& a, const SlideReader::Reading& v) {
    a.from = v.number;
    a.hasFrom = true;
}

using Setter = SlideReader::Setter;
using Mover = SlideReader::Mover;

/// Gets a key whose value is a whole number from @p min to @p max.
constexpr Key numberKey(const char* name, int32_t min, int32_t max, Setter set, const char* about) {
    return {name, Value::NUMBER, min, max, nullptr, 0, false, about, set, nullptr};
}

/// Gets an animation's key whose value is a whole number from @p min to @p max.
constexpr Key numberKey(const char* name, int32_t min, int32_t max, Mover move, const char* about) {
    return {name, Value::NUMBER, min, max, nullptr, 0, false, about, nullptr, move};
}

/// Gets a key whose value is a size in pixels, a share of the parent or content.
constexpr Key sizeKey(const char* name, Setter set, const char* about) {
    return {name, Value::SIZE, 0, SIZE_MAX_PX, nullptr, 0, false, about, set, nullptr};
}

/// Gets a key whose value is a text.
///
/// @param host  True for a key of a host's file alone.
constexpr Key textKey(const char* name, Setter set, const char* about, bool host = false) {
    return {name, Value::TEXT, 0, 0, nullptr, 0, host, about, set, nullptr};
}

/// Gets a key whose value is true or false.
constexpr Key flagKey(const char* name, Setter set, const char* about) {
    return {name, Value::FLAG, 0, 0, nullptr, 0, false, about, set, nullptr};
}

/// Gets an animation's key whose value is true or false.
constexpr Key flagKey(const char* name, Mover move, const char* about) {
    return {name, Value::FLAG, 0, 0, nullptr, 0, false, about, nullptr, move};
}

/// Gets a key whose value is one of @p choices.
template <size_t N>
constexpr Key choiceKey(const char* name, const char* const (&choices)[N], Setter set,
                        const char* about) {
    return {name, Value::CHOICE, 0, 0, choices, uint8_t(N), false, about, set, nullptr};
}

/// Gets an animation's key whose value is one of @p choices.
template <size_t N>
constexpr Key choiceKey(const char* name, const char* const (&choices)[N], Mover move,
                        const char* about) {
    return {name, Value::CHOICE, 0, 0, choices, uint8_t(N), false, about, nullptr, move};
}

/// Gets a key whose value is a color of the palette.
constexpr Key colorKey(const char* name, Setter set, const char* about) {
    return {name, Value::COLOR, 0, 0, nullptr, 0, false, about, set, nullptr};
}

/// Gets a key whose value is the room on four sides, each side from 0 to ROOM_MAX_PX.
constexpr Key spacingKey(const char* name, Setter set, const char* about) {
    return {name, Value::SPACING, 0, ROOM_MAX_PX, nullptr, 0, false, about, set, nullptr};
}

/// Gets a key that the reader puts into the widget, since its value takes the layout's room or a
/// second key.
///
/// @param host  True for a key of a host's file alone.
constexpr Key readerKey(const char* name, Value value, const char* about, bool host = false) {
    return {name, value, 0, 0, nullptr, 0, host, about, nullptr, nullptr};
}

constexpr Key COMMON[] = {
    textKey("name", put<&SlideWidget::name>, "The name the view finds the widget by."),
    numberKey(
        "x", PLACE_MIN, PLACE_MAX, put<&SlideWidget::x>,
        "Pixels to the right of the place h_align and margin give, which a transition moves."),
    numberKey("y", PLACE_MIN, PLACE_MAX, put<&SlideWidget::y>,
              "Pixels down from the place v_align and margin give, which a transition moves."),
    sizeKey("width", put<&SlideWidget::width>,
            "Pixels, a percentage of the parent such as 50%, or content to fit what the widget "
            "holds."),
    sizeKey("height", put<&SlideWidget::height>,
            "Pixels, a percentage of the parent such as 50%, or content to fit what the widget "
            "holds."),
    choiceKey("h_align", H_ALIGNS, pick<&SlideWidget::hAlign, ALIGN_VALUES>,
              "Where the widget stands across the parent's width. stretch fills it between the "
              "margins."),
    choiceKey("v_align", V_ALIGNS, pick<&SlideWidget::vAlign, ALIGN_VALUES>,
              "Where the widget stands across the parent's height. stretch fills it between the "
              "margins."),
    spacingKey("margin", put<&SlideWidget::margin>,
               "Pixels from the parent's edges the widget aligns to, or around it in a stack: one "
               "for all four sides, [left and right, top and bottom] or [left, top, right, "
               "bottom]."),
    flagKey("hidden", put<&SlideWidget::hidden>, "Built but not shown until the view shows it."),
    numberKey("grow", 0, GROW_MAX, put<&SlideWidget::grow>,
              "The widget's share of the room a stack has left over. 0 takes none."),
    choiceKey("overflow", OVERFLOWS, put<&SlideWidget::overflowVisible>,
              "visible lets the widget draw past its edges, such as a glow."),
    flagKey("floating", put<&SlideWidget::floating>,
            "Stands outside the stack's order, aligned as on a parent without one."),
    readerKey("animate", Value::ANIMATION,
              "Moves one property from a start to an end over a time."),
    readerKey("states", Value::STATES,
              "The widget's look in a state, each a section of its keys, such as turn for the "
              "player whose turn it is."),
    readerKey("transitions", Value::TRANSITIONS,
              "Animations the view starts by their names, such as close and open. A name holds "
              "one animation or a list of them.",
              true),
    textKey("on_press", put<&SlideWidget::onPress>,
            "The view's action that a press on the widget reports.", true),
    textKey("repeat", put<&SlideWidget::repeat>,
            "The view's list. The widget is built once for each of its items.", true),
    textKey("content", put<&SlideWidget::content>,
            "Another host's file, which the view builds inside the widget, such as the card it "
            "builds for each game.",
            true),
};
constexpr Key ANIMATION[] = {
    choiceKey("property", PROPERTIES, pick<&WidgetAnimation::property, PROPERTY_VALUES>,
              "The property that moves."),
    numberKey("from", VALUE_MIN, VALUE_MAX, setFrom,
              "The value at the start. A transition without it starts where the widget stands."),
    numberKey("to", VALUE_MIN, VALUE_MAX, put<&WidgetAnimation::to>, "The value at the end."),
    numberKey("ms", 1, TIME_MAX_MS, put<&WidgetAnimation::ms>,
              "Milliseconds from the start to the end."),
    numberKey("delay", 0, TIME_MAX_MS, put<&WidgetAnimation::delayMs>,
              "Milliseconds of waiting before the start."),
    flagKey("back", put<&WidgetAnimation::back>, "Moves back to the start after reaching the end."),
    flagKey("repeat", put<&WidgetAnimation::repeat>, "Runs again and again."),
    choiceKey("ease", EASES, pick<&WidgetAnimation::ease, EASE_VALUES>,
              "How the speed runs: the same throughout, slow at the start, slow at the end, or "
              "both."),
};

constexpr Key TEXT = textKey("text", put<&SlideWidget::text>,
                             "The text. Each name in braces, such as {score}, shows that value.");
constexpr Key FONT = readerKey(
    "font", Value::FONT,
    "The font: display, mono, text or text_bold. A symbol alone takes LVGL's font of the symbols.");
constexpr Key FONT_SIZE = readerKey(
    "size", Value::FONT_SIZE, "The font's size in pixels, one of the sizes its font comes in.");
constexpr Key COLOR = colorKey("color", put<&SlideWidget::color>, "A color of the palette.");
constexpr Key OPACITY = numberKey("opacity", 0, OPACITY_MAX, put<&SlideWidget::opacity>,
                                  "0 is invisible. 255 is fully opaque.");
constexpr Key WRAP =
    flagKey("wrap", put<&SlideWidget::wrap>, "Breaks the text into lines at the width.");
constexpr Key RECOLOR = flagKey("recolor", put<&SlideWidget::recolor>,
                                "Colors a part of the text written as #78ffe6 12,340#.");
constexpr Key TEXT_ALIGN =
    choiceKey("text_align", TEXT_ALIGNS, pick<&SlideWidget::textAlign, TEXT_ALIGN_VALUES>,
              "The text's place inside the label's width.");
constexpr Key FILE_KEY = textKey("file", put<&SlideWidget::text>, "The picture or video file.");
constexpr Key LOOP = flagKey("loop", put<&SlideWidget::loop>, "Starts again at the end.");
constexpr Key FRAMES = readerKey("frames", Value::FILES, "The picture files, shown in this order.");
constexpr Key FRAME_MS = numberKey("frame_ms", 1, TIME_MAX_MS, put<&SlideWidget::frameMs>,
                                   "Milliseconds each picture shows.");
constexpr Key RADIUS = numberKey("radius", 0, RADIUS_MAX, put<&SlideWidget::radius>,
                                 "Pixels of rounding at the corners.");
constexpr Key BORDER_COLOR =
    colorKey("border_color", put<&SlideWidget::borderColor>, "The border's color.");
constexpr Key BORDER_WIDTH =
    numberKey("border_width", 0, BORDER_MAX, put<&SlideWidget::borderWidth>,
              "The border's width in pixels. 0 draws none.");
constexpr Key BORDER_SIDE =
    choiceKey("border_side", BORDER_SIDES, pick<&SlideWidget::borderSide, BORDER_SIDE_VALUES>,
              "The sides the border runs along.");
constexpr Key CLICKABLE = flagKey("clickable", put<&SlideWidget::clickable>,
                                  "Takes a touch, so a press reaches nothing beneath it.");
constexpr Key CHILDREN =
    readerKey("children", Value::CHILDREN,
              "The widgets inside this one. A widget is one element of the screen, such as a "
              "text, a picture or a button. Its x and y count from this widget's corner.");
constexpr Key FLOW = choiceKey("flow", FLOWS, setFlow,
                               "Lines the widgets up in a column or a row, with or without "
                               "wrapping, or in the cells of a grid.");
constexpr Key GAP =
    numberKey("gap", 0, ROOM_MAX_PX, put<&SlideWidget::gap>, "Pixels between two widgets.");
constexpr Key PADDING =
    spacingKey("padding", put<&SlideWidget::padding>,
               "Pixels between the edges and the widgets inside: one for all four sides, [left "
               "and right, top and bottom] or [left, top, right, bottom].");
constexpr Key COLUMNS =
    numberKey("columns", 1, Slide::GRID_COLUMNS, put<&SlideWidget::columns>,
              "The columns of a grid, all of one width. A widget fills the next cell.");
constexpr Key MAIN =
    choiceKey("main", MAINS, pick<&SlideWidget::mainAlign, MAIN_VALUES>,
              "Where the widgets stand along the line, such as center or space_between.");
constexpr Key CROSS = choiceKey("cross", CROSSES, pick<&SlideWidget::crossAlign, CROSS_VALUES>,
                                "Where the widgets stand across the line.");
constexpr Key PLAQUE =
    choiceKey("plaque", PLAQUES, pick<&SlideWidget::plaque, PLAQUE_VALUES>,
              "The button's color: red for most, gold for the one the page is for, violet for "
              "the way back.");
constexpr Key TITLE = textKey("title", put<&SlideWidget::text>,
                              "The text in the card's title strip. Empty leaves the strip out.");
constexpr Key TONE = choiceKey("tone", TONES, pick<&SlideWidget::tone, TONE_VALUES>,
                               "The rim's color: note, fault, warning or works.");
constexpr Key LIGHT =
    choiceKey("light", LIGHTS, pick<&SlideWidget::light, LIGHT_VALUES>, "What the bulb shows.");
constexpr Key DIM =
    flagKey("dim", put<&SlideWidget::dim>, "Draws the rays faint, as behind a page.");
constexpr Key SHADE = flagKey("shade", put<&SlideWidget::shade>,
                              "Darkens what lies beneath. false only takes the touch.");
constexpr Key LETTER_SPACE =
    numberKey("letter_space", 0, LETTER_SPACE_MAX, put<&SlideWidget::letterSpace>,
              "Pixels between two letters.");
constexpr Key DOTS =
    flagKey("dots", put<&SlideWidget::dots>, "Cuts the text at the width and ends it with dots.");
constexpr Key SCROLL =
    flagKey("scroll", put<&SlideWidget::scroll>,
            "Keeps the text on one line and moves it to and fro where it is wider than the width.");
constexpr Key STACK_SCROLL = choiceKey(
    "scroll", SCROLLS, pick<&SlideWidget::scrolls, SCROLL_VALUES>,
    "Lets a finger scroll the widgets that do not fit. none keeps them all in sight. arrows "
    "fades an edge with more beyond it and sets an arrow there. bar sets a thin gold bar at the "
    "right. A stack without a height grows with its widgets until the widget around it that "
    "grows with its content would leave the screen.");
constexpr Key LIST_SCROLL =
    choiceKey("scroll", LIST_SCROLLS, pick<&SlideWidget::scrolls, LIST_SCROLL_VALUES>,
              "How the list shows that more lies beyond. arrows fades an edge with more beyond "
              "it and sets an arrow there. bar sets a thin gold bar at the right.");
constexpr Key GLOW = numberKey("glow", 0, GLOW_MAX, put<&SlideWidget::glow>,
                               "Pixels of glow around the edges. 0 draws none.");
constexpr Key GLOW_COLOR =
    colorKey("glow_color", put<&SlideWidget::glowColor>, "The glow's color.");
constexpr Key GLOW_OPACITY =
    numberKey("glow_opacity", 0, OPACITY_MAX, put<&SlideWidget::glowOpacity>,
              "The glow's opacity. 0 is invisible. 255 is fully opaque.");
constexpr Key GRADIENT =
    colorKey("gradient", put<&SlideWidget::gradient>,
             "The color at the bottom, blending from the fill color at the top.");
constexpr Key OUTLINE = numberKey("outline", 0, OUTLINE_MAX, put<&SlideWidget::outline>,
                                  "Pixels of red outline around the letters.");
constexpr Key ROW_GAP =
    numberKey("row_gap", 0, ROOM_MAX_PX, put<&SlideWidget::rowGap>,
              "Pixels between two rows of a wrapping stack. Without it, gap applies.");
constexpr Key LIT =
    flagKey("lit", put<&SlideWidget::lit>, "Lit in gold, as a choice made before or a new score.");
constexpr Key DARK =
    flagKey("dark", put<&SlideWidget::dark>,
            "Drawn for the stage's near black. false draws it for a page's velvet.");
constexpr Key BAND_TITLE = textKey("title", put<&SlideWidget::text>, "The text in the band.");
constexpr Key CENTERED = flagKey("centered", put<&SlideWidget::centered>,
                                 "The title in the middle. false sets it at the left.");
constexpr Key SIDE =
    choiceKey("side", SIDES, put<&SlideWidget::right>, "The end of the band the button stands at.");
constexpr Key SYMBOL = choiceKey("symbol", SYMBOLS, setSymbol, "A symbol before the text.");
constexpr Key SCALE = numberKey("scale", SCALE_MIN, SCALE_MAX, put<&SlideWidget::scale>,
                                "The size in percent, grown from the top left corner.");
constexpr Key ICON =
    choiceKey("symbol", SYMBOLS, setSymbol,
              "The icon before the texts. none keeps its room free for a widget inside.");
constexpr Key ICON_COLOR =
    colorKey("icon_color", put<&SlideWidget::iconColor>, "The icon's color.");
constexpr Key ROW_TITLE = textKey("title", put<&SlideWidget::text>, "The line in bold.");
constexpr Key DETAIL =
    textKey("detail", put<&SlideWidget::detail>, "The second line, under the title.");
constexpr Key ON = flagKey("on", put<&SlideWidget::on>, "The switch stands on.");
constexpr Key FILL = choiceKey("fill", FILLS, pick<&SlideWidget::fill, FILL_VALUES>,
                               "The slider's fill color: sound or light.");
constexpr Key LEVEL_VALUE =
    numberKey("value", 0, PERCENT_MAX, put<&SlideWidget::value>, "The value, 0 to 100 %.");
constexpr Key COMPASS_VALUE =
    numberKey("value", 0, controls::DECIDEGREES - 1, put<&SlideWidget::value>,
              "The needle's angle in tenths of a degree clockwise from N.");
constexpr Key PAGES = numberKey("pages", 1, controls::PAGES_MAX, put<&SlideWidget::pages>,
                                "How many bulbs the pager shows.");
constexpr Key SHOWN = numberKey("shown", 0, controls::PAGES_MAX - 1, put<&SlideWidget::value>,
                                "The lit bulb, counted from 0.");

constexpr const Key* LABEL_KEYS[] = {&TEXT,         &FONT,    &FONT_SIZE,  &COLOR,  &OPACITY,
                                     &WRAP,         &RECOLOR, &TEXT_ALIGN, &SYMBOL, &SCALE,
                                     &LETTER_SPACE, &DOTS,    &SCROLL};
constexpr const Key* IMAGE_KEYS[] = {&FILE_KEY};
constexpr const Key* VIDEO_KEYS[] = {&FILE_KEY, &LOOP};
constexpr const Key* ANIMATION_KEYS[] = {&FRAMES, &FRAME_MS, &LOOP};
constexpr const Key* RECT_KEYS[] = {
    &COLOR,      &OPACITY,      &RADIUS,   &BORDER_COLOR, &BORDER_WIDTH, &CLICKABLE, &GLOW,
    &GLOW_COLOR, &GLOW_OPACITY, &GRADIENT, &BORDER_SIDE,  &PADDING,      &CHILDREN};
constexpr const Key* STACK_KEYS[] = {&FLOW, &COLUMNS, &GAP,      &ROW_GAP,     &PADDING,
                                     &MAIN, &CROSS,   &CHILDREN, &STACK_SCROLL};
constexpr const Key* PLAQUE_KEYS[] = {&FLOW,    &COLUMNS, &GAP,   &ROW_GAP,
                                      &PADDING, &MAIN,    &CROSS, &CHILDREN};
constexpr const Key* BUTTON_KEYS[] = {&TEXT, &PLAQUE, &RECOLOR};
constexpr const Key* CARD_KEYS[] = {&TITLE, &TONE, &CHILDREN};
constexpr const Key* BULB_KEYS[] = {&LIGHT};
constexpr const Key* SUNBURST_BACKGROUND_KEYS[] = {&DIM};
constexpr const Key* BACKDROP_KEYS[] = {&SHADE, &CHILDREN};
constexpr const Key* HEADER_KEYS[] = {&BAND_TITLE, &CENTERED, &COLOR, &CHILDREN};
constexpr const Key* HEADER_BUTTON_KEYS[] = {&SIDE,      &SYMBOL, &TEXT,    &FONT,
                                             &FONT_SIZE, &COLOR,  &CHILDREN};
constexpr const Key* TILE_KEYS[] = {&TONE, &CHILDREN};
constexpr const Key* SCROLL_LIST_KEYS[] = {&CHILDREN, &LIST_SCROLL};
constexpr const Key* ROW_KEYS[] = {&ROW_TITLE, &DETAIL, &COLOR, &ICON, &ICON_COLOR, &CHILDREN};
constexpr const Key* TOGGLE_KEYS[] = {&TEXT, &ON};
constexpr const Key* LEVEL_KEYS[] = {&TEXT, &FILL, &LEVEL_VALUE};
constexpr const Key* PROGRESS_KEYS[] = {&LEVEL_VALUE};
constexpr const Key* COMPASS_KEYS[] = {&COMPASS_VALUE};
constexpr const Key* PAGER_KEYS[] = {&PAGES, &SHOWN};
constexpr const Key* KEY_KEYS[] = {&TEXT, &LIT, &CHILDREN};
constexpr const Key* SCORE_LINE_KEYS[] = {&LIT, &DARK, &CHILDREN};
constexpr const Key* CURTAIN_KEYS[] = {&GLOW, &GLOW_COLOR, &GLOW_OPACITY};
constexpr const Key* LETTERING_KEYS[] = {&TEXT, &FONT, &FONT_SIZE, &OUTLINE};
constexpr const Key* TAG_KEYS[] = {&TEXT, &FONT, &FONT_SIZE, &PADDING};
constexpr Key TEMPLATE_KEY =
    readerKey("template", Value::TEMPLATE,
              "The template file the widget takes its widgets from, players where it names none, "
              "such as players-turn.");
constexpr const Key* PLAYERS_KEYS[] = {&TEMPLATE_KEY};

constexpr Kind KINDS[] = {
    {"label", WidgetKind::LABEL, LABEL_KEYS, countOf(LABEL_KEYS), false,
     "A text in one of the screen's fonts."},
    {"image", WidgetKind::IMAGE, IMAGE_KEYS, countOf(IMAGE_KEYS), false, "A picture from a file."},
    {"video", WidgetKind::VIDEO, VIDEO_KEYS, countOf(VIDEO_KEYS), false,
     "A video that plays in the widget's place."},
    {"animation", WidgetKind::ANIMATION, ANIMATION_KEYS, countOf(ANIMATION_KEYS), false,
     "Pictures shown one after another."},
    {"rect", WidgetKind::RECT, RECT_KEYS, countOf(RECT_KEYS), false,
     "A rectangle in a color, holding widgets."},
    {"stack", WidgetKind::STACK, STACK_KEYS, countOf(STACK_KEYS), false,
     "Lines its widgets up in a row or a column."},
    {"button", WidgetKind::BUTTON, BUTTON_KEYS, countOf(BUTTON_KEYS), false,
     "A plaque button, 44 px high."},
    {"card", WidgetKind::CARD, CARD_KEYS, countOf(CARD_KEYS), false,
     "A card with a title strip, holding widgets."},
    {"bulb", WidgetKind::BULB, BULB_KEYS, countOf(BULB_KEYS), false, "A warning light."},
    {"sunburst_background", WidgetKind::SUNBURST_BACKGROUND, SUNBURST_BACKGROUND_KEYS,
     countOf(SUNBURST_BACKGROUND_KEYS), true,
     "The turning sunburst across the whole parent, behind its widgets."},
    {"backdrop", WidgetKind::BACKDROP, BACKDROP_KEYS, countOf(BACKDROP_KEYS), true,
     "A cover across the whole parent that takes every touch, holding widgets."},
    {"header", WidgetKind::HEADER, HEADER_KEYS, countOf(HEADER_KEYS), false,
     "The red band with its title across the top, over a strip of marquee bulbs."},
    {"header_button", WidgetKind::HEADER_BUTTON, HEADER_BUTTON_KEYS, countOf(HEADER_BUTTON_KEYS),
     false, "A button 44 px wide at an end of the header's band."},
    {"tile", WidgetKind::TILE, TILE_KEYS, countOf(TILE_KEYS), false,
     "A velvet plaque rimmed in its tone's color, holding widgets."},
    {"plaque", WidgetKind::PLAQUE, PLAQUE_KEYS, countOf(PLAQUE_KEYS), false,
     "A list row's velvet plaque. It lines its widgets up as a stack does."},
    {"scroll_list", WidgetKind::SCROLL_LIST, SCROLL_LIST_KEYS, countOf(SCROLL_LIST_KEYS), false,
     "A list a finger scrolls, from y down by its height."},
    {"row", WidgetKind::ROW, ROW_KEYS, countOf(ROW_KEYS), false,
     "A list row with a title, a second line and a chevron."},
    {"toggle", WidgetKind::TOGGLE, TOGGLE_KEYS, countOf(TOGGLE_KEYS), false,
     "A row 44 px high with a switch."},
    {"level", WidgetKind::LEVEL, LEVEL_KEYS, countOf(LEVEL_KEYS), false,
     "A name with its value over a slider."},
    {"progress", WidgetKind::PROGRESS, PROGRESS_KEYS, countOf(PROGRESS_KEYS), false,
     "A bar that fills from 0 to 100 %."},
    {"pager", WidgetKind::PAGER, PAGER_KEYS, countOf(PAGER_KEYS), false,
     "A row of small bulbs with one lit."},
    {"touch_mark", WidgetKind::TOUCH_MARK, nullptr, 0, true,
     "The target of the touch calibration, 25 px square."},
    {"key", WidgetKind::KEY, KEY_KEYS, countOf(KEY_KEYS), false,
     "A keyboard key, 44 px high, with its text in the middle."},
    {"score_line", WidgetKind::SCORE_LINE, SCORE_LINE_KEYS, countOf(SCORE_LINE_KEYS), false,
     "A line of a list of scores, 26 px high."},
    {"curtain", WidgetKind::CURTAIN, CURTAIN_KEYS, countOf(CURTAIN_KEYS), true,
     "A stage curtain over the parent's whole height."},
    {"valance", WidgetKind::VALANCE, nullptr, 0, true, "The stage's valance across the top."},
    {"lettering", WidgetKind::LETTERING, LETTERING_KEYS, countOf(LETTERING_KEYS), false,
     "Gold text with a red outline and a shadow."},
    {"tag", WidgetKind::TAG, TAG_KEYS, countOf(TAG_KEYS), false, "A small gold tag with its text."},
    {"compass", WidgetKind::COMPASS, COMPASS_KEYS, countOf(COMPASS_KEYS), false,
     "A gold ring with N, E, S and W and a needle, as wide as high."},
    {"players", WidgetKind::PLAYERS, PLAYERS_KEYS, countOf(PLAYERS_KEYS), false,
     "The players of the running game from a template: by default a slot for each with the "
     "score, the one whose turn it is lit, and + PLAYER while a player may join."},
};

/// Gets whether a key puts its value somewhere. A widget's key does through its setter, or through
/// the reader where its value takes the layout's room or a second key. An animation's key does
/// through its mover.
constexpr bool sets(const Key& k, bool animation) {
    const bool reader = k.value == Value::FONT || k.value == Value::FONT_SIZE ||
                        k.value == Value::CHILDREN || k.value == Value::FILES ||
                        k.value == Value::ANIMATION || k.value == Value::TRANSITIONS ||
                        k.value == Value::STATES || k.value == Value::TEMPLATE;
    if (animation) {
        return k.move != nullptr && k.set == nullptr;
    }
    return k.move == nullptr && (k.set != nullptr) != reader;
}

/// Gets whether every key of the tables puts its value somewhere.
constexpr bool everyKeySets() {
    for (const Key& k : COMMON) {
        if (!sets(k, false)) {
            return false;
        }
    }
    for (const Key& k : ANIMATION) {
        if (!sets(k, true)) {
            return false;
        }
    }
    for (const Kind& kind : KINDS) {
        for (uint8_t i = 0; i < kind.keyCount; ++i) {
            if (!sets(*kind.keys[i], false)) {
                return false;
            }
        }
    }
    return true;
}
static_assert(everyKeySets(), "a key without a setter would be read and ignored");

/// Gets whether KINDS holds a row for every kind of widget, and one only.
constexpr bool everyKindOnce() {
    if (countOf(KINDS) != WIDGET_KINDS) {
        return false;
    }
    for (uint8_t k = 0; k < WIDGET_KINDS; ++k) {
        uint8_t rows = 0;
        for (const Kind& kind : KINDS) {
            rows += kind.kind == WidgetKind(k) ? 1 : 0;
        }
        if (rows != 1) {
            return false;
        }
    }
    return true;
}
static_assert(everyKindOnce(), "a row of KINDS for each kind of widget");

struct NamedColor {
    const char* name;
    uint32_t rgb;
};
const NamedColor COLORS[] = {
    {"night", controls::color::NIGHT},
    {"velvet", controls::color::VELVET},
    {"ray", controls::color::RAY},
    {"frame", controls::color::FRAME},
    {"cabinet", controls::color::CABINET},
    {"shadow", controls::color::SHADOW},
    {"gold", controls::color::GOLD},
    {"bulb", controls::color::BULB},
    {"bulb_off", controls::color::BULB_OFF},
    {"cream", controls::color::CREAM},
    {"cyan", controls::color::CYAN},
    {"ramp", controls::color::RAMP},
    {"board", controls::color::BOARD},
    {"green", controls::color::GREEN},
    {"neon", controls::color::NEON},
    {"amber", controls::color::AMBER},
    {"muted", controls::color::MUTED},
    {"fault_text", controls::color::FAULT_TEXT},
    {"on_gold", controls::color::ON_GOLD},
    {"gray", controls::color::GRAY},
    {"dim_text", controls::color::DIM_TEXT},
    {"sky", controls::color::SKY},
    {"silver", controls::color::SILVER},
    {"coal", controls::color::COAL},
    {"gold_light", controls::color::GOLD_LIGHT},
    {"gold_dark", controls::color::GOLD_DARK},
    {"black", controls::color::BLACK},
    {"neon_title", controls::color::NEON_TITLE},
};

// FONT_FAMILIES in components/fonts/fonts.h holds the font families a file names, which
// tools/fonts.py writes with the fonts it converts.

/// Reads one file's widgets and reports each mistake with its place.
class Reader {
public:
    Reader(const YamlTree& tree, const char* file, SlideReader::Format format, SlideLayout& layout,
           FileReport& report, const SlideReader::Contract* contract,
           SlideReader::Templates* templates)
        : tree(tree), file(file), host(format == SlideReader::Format::HOST),
          templated(format == SlideReader::Format::TEMPLATE), layout(layout), report(report),
          contract(contract), templates(templates) {}

    bool read();

private:
    void problem(YamlTree::Id at, const char* format, const char* a = "", const char* b = "");
    const Key* keyOf(const Kind& kind, const char* name) const;
    bool number(YamlTree::Id id, const Key& key, int32_t& v);
    bool size(YamlTree::Id id, const Key& key, int32_t& v);
    bool flag(YamlTree::Id id, int32_t& v);
    bool choice(YamlTree::Id id, const Key& key, int32_t& v);
    bool color(YamlTree::Id id, int32_t& v);
    bool spacing(YamlTree::Id id, const Key& key, Spacing& v);
    void font(SlideWidget& w, YamlTree::Id family, YamlTree::Id size);
    const char* text(YamlTree::Id id);
    bool value(YamlTree::Id id, const Key& key, SlideReader::Reading& v);
    void frames(SlideWidget& w, YamlTree::Id id);
    void apply(SlideWidget& w, YamlTree::Id id, const Key& key);
    bool animation(WidgetAnimation& a, YamlTree::Id id, const char* what);
    void transitions(const SlideWidget& w, YamlTree::Id id);
    uint16_t widget(YamlTree::Id item, uint8_t depth, uint16_t owner, YamlTree::Id& children);
    const SlideLayout* templateOf(YamlTree::Id keys);
    void take(const SlideLayout& from, uint16_t at);
    void states(SlideWidget& w, const Kind& kind, YamlTree::Id id);
    void templateRules(YamlTree::Id top);

    const YamlTree& tree;
    const char* file;
    bool host;
    bool templated;   // the file is a template
    SlideLayout& layout;
    FileReport& report;
    const SlideReader::Contract* contract;
    SlideReader::Templates* templates;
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

bool Reader::flag(YamlTree::Id id, int32_t& v) {
    const char* t = tree.text(id);
    if (strcmp(t, "true") == 0 || strcmp(t, "false") == 0) {
        v = t[0] == 't' ? 1 : 0;
        return true;
    }
    problem(id, "%s is true or false", tree.name(id));
    return false;
}

bool Reader::choice(YamlTree::Id id, const Key& key, int32_t& v) {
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

bool Reader::color(YamlTree::Id id, int32_t& v) {
    for (const NamedColor& nc : COLORS) {
        if (strcmp(nc.name, tree.text(id)) == 0) {
            v = int32_t(nc.rgb);
            return true;
        }
    }
    problem(id, "color \"%s\" is none of the palette's", tree.text(id));
    return false;
}

bool Reader::spacing(YamlTree::Id id, const Key& key, Spacing& v) {
    int32_t sides[4] = {};
    uint8_t n = 0;
    if (tree.kind(id) == YamlTree::Kind::VALUE) {
        n = number(id, key, sides[0]) ? 1 : 0;
        if (n == 0) {
            return false;
        }
    } else if (tree.kind(id) == YamlTree::Kind::LIST) {
        for (YamlTree::Id e = tree.first(id); e != YamlTree::NONE; e = tree.next(e)) {
            if (n == countOf(sides)) {
                n = 0;
                break;
            }
            // number() reports a side that is no whole number in range.
            if (!number(e, key, sides[n])) {
                return false;
            }
            ++n;
        }
    }
    // One value stands for all four sides, two for left and right then top and bottom, and four
    // run left, top, right and bottom.
    if (n == 1) {
        v = {sides[0], sides[0], sides[0], sides[0]};
    } else if (n == 2) {
        v = {sides[0], sides[1], sides[0], sides[1]};
    } else if (n == countOf(sides)) {
        v = {sides[0], sides[1], sides[2], sides[3]};
    } else {
        problem(id, "%s is one number, [left and right, top and bottom] or four numbers", key.name);
        return false;
    }
    return true;
}

void Reader::font(SlideWidget& w, YamlTree::Id family, YamlTree::Id size) {
    uint8_t f = DEFAULT_FONT_FAMILY;
    if (family != YamlTree::NONE) {
        f = FONT_FAMILY_COUNT;
        for (uint8_t i = 0; i < FONT_FAMILY_COUNT; ++i) {
            f = strcmp(FONT_FAMILIES[i].name, tree.text(family)) == 0 ? i : f;
        }
        if (f == FONT_FAMILY_COUNT) {
            problem(family, "font \"%s\" is none of display, mono, text and text_bold",
                    tree.text(family));
            return;
        }
    } else if (size == YamlTree::NONE) {
        // A header button's symbols and a label of a symbol alone take LVGL's font of the symbols.
        if (w.kind == WidgetKind::HEADER_BUTTON ||
            (w.kind == WidgetKind::LABEL && w.symbol[0] != '\0')) {
            w.font = &lv_font_montserrat_14;
        }
        return;
    }
    const FontFamily& ff = FONT_FAMILIES[f];
    double px = ff.standardPx;
    if (size != YamlTree::NONE &&
        (tree.kind(size) != YamlTree::Kind::VALUE || !YamlTree::readNumber(tree.text(size), px))) {
        px = 0;
    }
    for (uint8_t i = 0; i < ff.count; ++i) {
        if (double(ff.sizes[i].px) == px) {
            w.font = ff.sizes[i].font;
            return;
        }
    }
    char sizes[PROBLEM_BYTES] = "";
    for (uint8_t i = 0; i < ff.count; ++i) {
        const size_t used = strlen(sizes);
        snprintf(sizes + used, sizeof sizes - used, "%s%u", i > 0 ? ", " : "",
                 unsigned(ff.sizes[i].px));
    }
    problem(size, "size of %s is one of %s", ff.name, sizes);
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

bool Reader::animation(WidgetAnimation& a, YamlTree::Id id, const char* what) {
    if (tree.kind(id) != YamlTree::Kind::SECTION) {
        problem(id, "%s is a section of property, from, to and ms", what);
        return false;
    }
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
        SlideReader::Reading v;
        if (value(k, *key, v)) {
            key->move(a, v);
        }
    }
    if (a.property == AnimatedProperty::NONE || a.ms == 0) {
        problem(id, "an animation needs property and ms");
        a.property = AnimatedProperty::NONE;
        return false;
    }
    return true;
}

void Reader::transitions(const SlideWidget& w, YamlTree::Id id) {
    if (tree.kind(id) != YamlTree::Kind::SECTION) {
        problem(id, "transitions is a section of animations, each under its name");
        return;
    }
    for (YamlTree::Id k = tree.first(id); k != YamlTree::NONE; k = tree.next(k)) {
        // A name holds one animation, or a list of them that start together.
        const bool list = tree.kind(k) == YamlTree::Kind::LIST;
        for (YamlTree::Id a = list ? tree.first(k) : k; a != YamlTree::NONE;
             a = list ? tree.next(a) : YamlTree::NONE) {
            WidgetAnimation move;
            if (!animation(move, a, tree.name(k))) {
                continue;
            }
            const char* name = layout.keep(tree.name(k), strlen(tree.name(k)));
            SlideTransition* t = name != nullptr ? layout.addTransition() : nullptr;
            if (t == nullptr) {
                problem(a, "the layout has no room for the transition %s", tree.name(k));
                continue;
            }
            t->name = name;
            t->widget = uint16_t(&w - &layout[0]);
            t->move = move;
        }
    }
}

bool Reader::value(YamlTree::Id id, const Key& key, SlideReader::Reading& v) {
    switch (key.value) {
    case Value::NUMBER:
        return number(id, key, v.number);
    case Value::SIZE:
        return size(id, key, v.number);
    case Value::TEXT:
        v.text = text(id);
        return true;
    case Value::FLAG:
        return flag(id, v.number);
    case Value::CHOICE:
        return choice(id, key, v.number);
    case Value::COLOR:
        return color(id, v.number);
    case Value::SPACING:
        return spacing(id, key, v.spacing);
    case Value::FONT:
    case Value::FONT_SIZE:
    case Value::FILES:
    case Value::CHILDREN:
    case Value::ANIMATION:
    case Value::TRANSITIONS:
    case Value::STATES:
    case Value::TEMPLATE:
        return false;
    }
    return false;
}

void Reader::frames(SlideWidget& w, YamlTree::Id id) {
    if (tree.kind(id) != YamlTree::Kind::LIST) {
        problem(id, "frames is a list of picture files");
        return;
    }
    w.firstFrame = layout.frameTotal();
    for (YamlTree::Id f = tree.first(id); f != YamlTree::NONE; f = tree.next(f)) {
        const char* file = tree.text(f);
        if (!layout.addFrame(file, strlen(file))) {
            problem(f, "the layout has no room for the frame \"%s\"", file);
            return;
        }
        ++w.frames;
    }
}

void Reader::apply(SlideWidget& w, YamlTree::Id id, const Key& key) {
    SlideReader::Reading v;
    if (key.set != nullptr) {
        if (value(id, key, v)) {
            key.set(w, v);
        }
    } else if (key.value == Value::FILES) {
        frames(w, id);
    } else if (key.value == Value::ANIMATION) {
        animation(w.animate, id, "animate");
    } else if (key.value == Value::TRANSITIONS) {
        transitions(w, id);
    }
}

uint16_t Reader::widget(YamlTree::Id item, uint8_t depth, uint16_t owner, YamlTree::Id& children) {
    children = YamlTree::NONE;
    // A widget is a section of one entry, named after the widget's kind, which holds its keys.
    const YamlTree::Id type =
        tree.kind(item) == YamlTree::Kind::SECTION ? tree.first(item) : YamlTree::NONE;
    if (type == YamlTree::NONE || tree.next(type) != YamlTree::NONE) {
        problem(item, "a widget is one kind with its keys, such as label: {text: Hi}");
        return SlideLayout::NONE;
    }
    const Kind* kind = nullptr;
    for (const Kind& k : KINDS) {
        kind = strcmp(k.name, tree.name(type)) == 0 ? &k : kind;
    }
    if (kind == nullptr) {
        problem(type, "%s is no kind of widget", tree.name(type));
        return SlideLayout::NONE;
    }
    if (tree.kind(type) != YamlTree::Kind::SECTION &&
        (tree.kind(type) != YamlTree::Kind::VALUE || !YamlTree::isUnset(tree.text(type)))) {
        problem(type, "a %s holds a section of keys", kind->name);
        return SlideLayout::NONE;
    }
    if (kind->host && !host) {
        problem(type, "%s belongs to a host's layout", kind->name);
        return SlideLayout::NONE;
    }
    const SlideWidget* holder = owner != SlideLayout::NONE ? &layout[owner] : nullptr;
    if (kind->kind == WidgetKind::HEADER_BUTTON &&
        (holder == nullptr || holder->kind != WidgetKind::HEADER)) {
        problem(type, "a header_button stands among a header's children");
        return SlideLayout::NONE;
    }
    const SlideLayout* from = nullptr;   // the template the widget takes its widgets from
    if (kind->kind == WidgetKind::PLAYERS) {
        from = templateOf(type);
        if (from == nullptr) {
            return SlideLayout::NONE;
        }
    }
    SlideWidget* w = layout.add();
    if (w == nullptr) {
        problem(item, "the layout holds no more widgets");
        return SlideLayout::NONE;
    }
    const uint16_t at = uint16_t(layout.size() - 1);
    if (from != nullptr) {
        // The template's top widget stands in the control's place, and the control's keys go over
        // it.
        *w = (*from)[0];
    } else {
        w->kind = kind->kind;
    }
    w->depth = depth;
    if (kind->kind == WidgetKind::HEADER_BUTTON) {
        w->color = controls::color::GOLD;   // the header's symbols
    } else if (kind->kind == WidgetKind::ROW) {
        w->color = controls::color::MUTED;   // a row's detail
    }
    YamlTree::Id family = YamlTree::NONE;
    YamlTree::Id size = YamlTree::NONE;
    YamlTree::Id aligned = YamlTree::NONE;   // the widget's h_align or v_align
    YamlTree::Id columns = YamlTree::NONE;
    YamlTree::Id flow = YamlTree::NONE;
    YamlTree::Id pressed = YamlTree::NONE;     // the widget's on_press
    YamlTree::Id contained = YamlTree::NONE;   // the widget's content
    YamlTree::Id looks = YamlTree::NONE;       // the widget's states
    for (YamlTree::Id k = tree.first(type); k != YamlTree::NONE; k = tree.next(k)) {
        const char* name = tree.name(k);
        if (strcmp(name, "template") == 0) {
            continue;
        }
        if (strcmp(name, "states") == 0) {
            if (from != nullptr) {
                problem(k, "the states of a %s stand in its template", kind->name);
            } else {
                looks = k;
            }
            continue;
        }
        const Key* key = keyOf(*kind, name);
        if (key == nullptr) {
            problem(k, "%s: unknown key of a %s", name, kind->name);
        } else if (key->host && !host) {
            problem(k, "%s belongs to a host's layout", name);
        } else if (key->value == Value::FONT) {
            family = k;
        } else if (key->value == Value::FONT_SIZE) {
            size = k;
        } else if (key->value == Value::CHILDREN) {
            if (tree.kind(k) != YamlTree::Kind::LIST) {
                problem(k, "children is a list of widgets");
            } else {
                children = k;
            }
        } else {
            aligned = strcmp(name, "h_align") == 0 || strcmp(name, "v_align") == 0 ? k : aligned;
            columns = strcmp(name, "columns") == 0 ? k : columns;
            flow = strcmp(name, "flow") == 0 ? k : flow;
            pressed = strcmp(name, "on_press") == 0 ? k : pressed;
            contained = strcmp(name, "content") == 0 ? k : contained;
            apply(*w, k, *key);
        }
    }
    font(*w, family, size);
    if (from != nullptr) {
        take(*from, at);
    }
    if (looks != YamlTree::NONE) {
        states(*w, *kind, looks);
    }
    if (pressed != YamlTree::NONE && contract != nullptr &&
        SlideReader::actionOf(contract->actions, contract->actionCount, w->onPress) ==
            contract->actionCount) {
        problem(pressed, "on_press \"%s\" is none of the view's actions", w->onPress);
    }
    if (contained != YamlTree::NONE && contract != nullptr) {
        const SlideReader::Content* c = SlideReader::contentOf(*contract, w->name);
        if (c == nullptr) {
            problem(contained, "the view builds no file inside %s",
                    *w->name != '\0' ? w->name : "a widget without a name");
        } else if (!c->fits(w->content)) {
            problem(contained, "content \"%s\" holds nothing the view fills inside %s", w->content,
                    w->name);
        }
    }
    if (flow == YamlTree::NONE || strcmp(tree.text(flow), FLOWS[GRID_FLOW]) != 0) {
        if (columns != YamlTree::NONE) {
            problem(columns, "columns needs flow: grid");
        }
        w->columns = 0;
    }
    // A stack's flow places its widgets, so only a grid's cell and a floating widget align.
    const bool flowing =
        holder != nullptr &&
        (holder->kind == WidgetKind::STACK || holder->kind == WidgetKind::PLAQUE) &&
        holder->columns == 0;
    if (aligned != YamlTree::NONE && flowing && !w->floating) {
        problem(aligned, "%s: a stack's flow places its widgets, main and cross align them",
                tree.name(aligned));
    }
    return at;
}

/// Gets the template a control takes its widgets from, as its key template names it.
///
/// @param keys  The control's keys.
/// @return      nullptr where there is none, with the mistake reported.
const SlideLayout* Reader::templateOf(YamlTree::Id keys) {
    const YamlTree::Id key = tree.child(keys, "template", strlen("template"));
    const char* name = key != YamlTree::NONE ? tree.text(key) : DEFAULT_TEMPLATE;
    if (templated) {
        problem(keys, "a template holds no control that takes a template");
        return nullptr;
    }
    const SlideLayout* t = templates != nullptr ? templates->find(name) : nullptr;
    if (t == nullptr || t->size() == 0) {
        problem(key != YamlTree::NONE ? key : keys, "no template is called %s", name);
        return nullptr;
    }
    return t;
}

/// Copies the widgets of a template behind its top widget, which the layout holds at @p at, into
/// the layout.
void Reader::take(const SlideLayout& from, uint16_t at) {
    const uint8_t depth = layout[at].depth;
    for (uint16_t j = 1; j < from.size(); ++j) {
        SlideWidget* c = layout.add();
        if (c == nullptr) {
            problem(YamlTree::NONE, "the layout holds no more widgets");
            break;
        }
        *c = from[j];
        c->depth = uint8_t(from[j].depth + depth);
        c->end = uint16_t(at + from[j].end);
        if (c->depth >= SlideReader::DEPTH) {
            problem(YamlTree::NONE, "widgets lie deeper than the reader follows");
        }
    }
    layout[at].end = layout.size();
}

/// Adds a look of the widget for each state of a section, right behind the widget.
///
/// @param w     The widget, which the layout holds last. Its end takes in the looks.
/// @param kind  The widget's kind, whose keys a state takes.
void Reader::states(SlideWidget& w, const Kind& kind, YamlTree::Id id) {
    if (tree.kind(id) != YamlTree::Kind::SECTION) {
        problem(id, "states is a section of states");
        return;
    }
    for (YamlTree::Id s = tree.first(id); s != YamlTree::NONE; s = tree.next(s)) {
        const State* state = nullptr;
        for (const State& known : STATES) {
            state = strcmp(known.name, tree.name(s)) == 0 ? &known : state;
        }
        if (state == nullptr) {
            problem(s, "%s is no state a widget takes", tree.name(s));
            continue;
        }
        if (tree.kind(s) != YamlTree::Kind::SECTION) {
            problem(s, "a state is a section of the widget's keys");
            continue;
        }
        SlideWidget* look = layout.add();
        if (look == nullptr) {
            problem(s, "the layout holds no more widgets");
            return;
        }
        *look = w;
        look->state = state->name;
        look->depth = uint8_t(w.depth + 1);
        look->end = layout.size();
        YamlTree::Id family = YamlTree::NONE;
        YamlTree::Id size = YamlTree::NONE;
        for (YamlTree::Id k = tree.first(s); k != YamlTree::NONE; k = tree.next(k)) {
            const char* name = tree.name(k);
            const Key* key = keyOf(kind, name);
            if (key == nullptr) {
                problem(k, "%s: unknown key of a %s", name, kind.name);
            } else if (key->host && !host) {
                problem(k, "%s belongs to a host's layout", name);
            } else if (key->value == Value::FONT) {
                family = k;
            } else if (key->value == Value::FONT_SIZE) {
                size = k;
            } else if (fixed(name)) {
                problem(k, "%s stays the same in every state", name);
            } else {
                apply(*look, k, *key);
            }
        }
        font(*look, family, size);
    }
    w.end = layout.size();
}

/// Reports what a template may not hold: an animation, whose pictures a slide does not take with
/// it, and a transition.
void Reader::templateRules(YamlTree::Id top) {
    for (uint16_t i = 0; i < layout.size(); ++i) {
        if (layout[i].kind == WidgetKind::ANIMATION) {
            problem(top, "a template holds no animation");
            break;
        }
    }
    if (layout.transitionTotal() != 0) {
        problem(top, "a template holds no transition");
    }
}

bool Reader::read() {
    layout.clear();
    // A page holds the list of its widgets under page, a template its one widget under template.
    const char* rootKey = templated ? "template" : "page";
    const char* rootMistake = templated ? "a template holds its widget under template"
                                        : "a page holds its widgets under page";
    const YamlTree::Id root = tree.root();
    bool foreign = false;   // a key other than the root's was reported
    for (YamlTree::Id k = tree.first(root); k != YamlTree::NONE; k = tree.next(k)) {
        if (strcmp(tree.name(k), rootKey) != 0) {
            problem(k, rootMistake);
            foreign = true;
        }
    }
    const YamlTree::Id top = tree.find(rootKey);
    if (top == YamlTree::NONE) {
        if (!foreign) {
            problem(top, rootMistake);
        }
        return false;
    }
    if (!templated && tree.kind(top) != YamlTree::Kind::LIST) {
        problem(top, "page is a list of widgets");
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
    levels[0] = {templated ? top : tree.first(top), SlideLayout::NONE};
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
        // A template's one widget is the top's whole list.
        level.item = templated && depth == 1 ? YamlTree::NONE : tree.next(item);
        YamlTree::Id children = YamlTree::NONE;
        const uint16_t at = widget(item, uint8_t(depth - 1), level.owner, children);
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
    if (templated) {
        templateRules(top);
    }
    if (contract != nullptr) {
        for (uint8_t i = 0; i < contract->widgetCount; ++i) {
            if (layout.find(contract->widgets[i]) == SlideLayout::NONE) {
                problem(top, "the view needs a widget named %s", contract->widgets[i]);
            }
        }
        for (uint8_t a = 0; a < contract->actionCount; ++a) {
            const char* action = contract->actions[a];
            uint16_t i = 0;
            while (action != nullptr && i < layout.size() &&
                   strcmp(layout[i].onPress, action) != 0) {
                ++i;
            }
            if (action != nullptr && i == layout.size()) {
                problem(top, "no widget names the view's action %s with on_press", action);
            }
        }
        for (uint8_t c = 0; c < contract->contentCount; ++c) {
            const SlideWidget* w = layout.named(contract->contents[c].widget);
            if (w == nullptr || *w->content == '\0') {
                problem(top, "the view builds a file inside %s, which names it with content",
                        contract->contents[c].widget);
            }
        }
    }
    return ok;
}
}   // namespace

bool SlideReader::read(const YamlTree& tree, const char* file, Format format, SlideLayout& layout,
                       FileReport& report, const Contract* contract, Templates* templates) {
    Reader reader(tree, file, format, layout, report, contract, templates);
    return reader.read();
}

const char* SlideReader::stateName(size_t i) {
    return i < countOf(STATES) ? STATES[i].name : nullptr;
}

uint8_t SlideReader::actionOf(const char* const* actions, uint8_t count, const char* name) {
    uint8_t a = 0;
    while (a < count && (actions[a] == nullptr || strcmp(actions[a], name) != 0)) {
        ++a;
    }
    return a;
}

bool SlideReader::meets(const SlideLayout& layout, const Contract& contract) {
    for (uint8_t i = 0; i < contract.widgetCount; ++i) {
        if (layout.find(contract.widgets[i]) == SlideLayout::NONE) {
            return false;
        }
    }
    for (uint8_t i = 0; i < contract.contentCount; ++i) {
        const SlideWidget* w = layout.named(contract.contents[i].widget);
        if (w == nullptr || !contract.contents[i].fits(w->content)) {
            return false;
        }
    }
    return true;
}

const SlideReader::Content* SlideReader::contentOf(const Contract& contract, const char* widget) {
    for (uint8_t i = 0; i < contract.contentCount; ++i) {
        if (strcmp(contract.contents[i].widget, widget) == 0) {
            return &contract.contents[i];
        }
    }
    return nullptr;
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

uint32_t SlideReader::colorRgb(size_t i) {
    return i < countOf(COLORS) ? COLORS[i].rgb : 0;
}

const char* SlideReader::fontName(size_t i) {
    return i < FONT_FAMILY_COUNT ? FONT_FAMILIES[i].name : nullptr;
}

size_t SlideReader::standardFont() {
    return DEFAULT_FONT_FAMILY;
}

uint8_t SlideReader::fontSize(size_t font, size_t i) {
    return font < FONT_FAMILY_COUNT && i < FONT_FAMILIES[font].count
               ? FONT_FAMILIES[font].sizes[i].px
               : 0;
}
