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
constexpr int32_t SCALE_MIN = 10;   // a decision: a label's smallest and largest size in percent
constexpr int32_t SCALE_MAX = 400;
constexpr int32_t LETTER_SPACE_MAX = 20;   // a decision: the widest room between two letters
constexpr int32_t GLOW_MAX = 40;           // a decision: the widest glow around a rectangle
constexpr int32_t OUTLINE_MAX = 8;         // a decision: the widest outline of a lettering

/// Gets how many entries a table holds, as a key's choices or a kind's keys count them.
template <typename T, size_t N> constexpr uint8_t countOf(const T (&)[N]) {
    return uint8_t(N);
}

const char* const H_ALIGNS[] = {"left", "center", "right", "stretch"};
const char* const V_ALIGNS[] = {"top", "center", "bottom", "stretch"};
const char* const OVERFLOWS[] = {"hidden", "visible"};
const char* const TEXT_ALIGNS[] = {"auto", "left", "center", "right"};
const char* const FLOWS[] = {"column", "row", "column_wrap", "row_wrap", "grid"};
constexpr uint8_t GRID_FLOW = 4;   // the place of "grid" among FLOWS
const char* const MAINS[] = {"start",         "center",       "end",
                             "space_between", "space_around", "space_evenly"};
const char* const CROSSES[] = {"start", "center", "end"};
const char* const PLAQUES[] = {"red", "gold", "violet"};
const char* const TONES[] = {"note", "fault", "warning", "works"};
const char* const LIGHTS[] = {"lit", "unlit", "works", "warning", "failed", "unconfirmed"};
const char* const PROPERTIES[] = {"x", "y", "opacity", "width", "height"};
const char* const EASES[] = {"linear", "in", "out", "in_out"};
const char* const SIDES[] = {"left", "right"};
const char* const BORDER_SIDES[] = {"full", "left", "right", "top", "bottom"};
const char* const FILLS[] = {"sound", "light"};
const char* const SYMBOLS[] = {"none", "left", "right",    "up",     "down",   "warning", "close",
                               "ok",   "home", "settings", "volume", "charge", "sd_card"};
const char* const SYMBOL_TEXTS[] = {"",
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
                                    LV_SYMBOL_SD_CARD};
static_assert(sizeof SYMBOLS == sizeof SYMBOL_TEXTS, "a symbol's text for each of its names");

const Key COMMON[] = {
    {"name", Value::TEXT, 0, 0, nullptr, 0, false, "The name the view finds the widget by."},
    {"x", Value::NUMBER, PLACE_MIN, PLACE_MAX, nullptr, 0, false,
     "Pixels to the right of the place h_align and margin give, which a transition moves."},
    {"y", Value::NUMBER, PLACE_MIN, PLACE_MAX, nullptr, 0, false,
     "Pixels down from the place v_align and margin give, which a transition moves."},
    {"width", Value::SIZE, 0, SIZE_MAX_PX, nullptr, 0, false,
     "Pixels, a percentage of the parent such as 50%, or content to fit what the widget holds."},
    {"height", Value::SIZE, 0, SIZE_MAX_PX, nullptr, 0, false,
     "Pixels, a percentage of the parent such as 50%, or content to fit what the widget holds."},
    {"h_align", Value::CHOICE, 0, 0, H_ALIGNS, countOf(H_ALIGNS), false,
     "Where the widget stands across the parent's width. stretch fills it between the margins."},
    {"v_align", Value::CHOICE, 0, 0, V_ALIGNS, countOf(V_ALIGNS), false,
     "Where the widget stands across the parent's height. stretch fills it between the margins."},
    {"margin", Value::SPACING, 0, ROOM_MAX_PX, nullptr, 0, false,
     "Pixels from the parent's edges the widget aligns to, or around it in a stack: one for all "
     "four sides, [left and right, top and bottom] or [left, top, right, bottom]."},
    {"hidden", Value::FLAG, 0, 0, nullptr, 0, false,
     "Built but not shown until the view shows it."},
    {"grow", Value::NUMBER, 0, GROW_MAX, nullptr, 0, false,
     "The widget's share of the room a stack has left over. 0 takes none."},
    {"overflow", Value::CHOICE, 0, 0, OVERFLOWS, countOf(OVERFLOWS), false,
     "visible lets the widget draw past its edges, such as a glow."},
    {"floating", Value::FLAG, 0, 0, nullptr, 0, false,
     "Stands outside the stack's order, aligned as on a parent without one."},
    {"animate", Value::ANIMATION, 0, 0, nullptr, 0, false,
     "Moves one property from a start to an end over a time."},
    {"transitions", Value::TRANSITIONS, 0, 0, nullptr, 0, true,
     "Animations the view starts by their names, such as close and open."},
    {"on_press", Value::TEXT, 0, 0, nullptr, 0, true,
     "The view's action that a press on the widget reports."},
    {"repeat", Value::TEXT, 0, 0, nullptr, 0, true,
     "The view's list. The widget is built once for each of its items."},
};
const Key ANIMATION[] = {
    {"property", Value::CHOICE, 0, 0, PROPERTIES, countOf(PROPERTIES), false,
     "The property that moves."},
    {"from", Value::NUMBER, VALUE_MIN, VALUE_MAX, nullptr, 0, false,
     "The value at the start. A transition without it starts where the widget stands."},
    {"to", Value::NUMBER, VALUE_MIN, VALUE_MAX, nullptr, 0, false, "The value at the end."},
    {"ms", Value::NUMBER, 1, TIME_MAX_MS, nullptr, 0, false,
     "Milliseconds from the start to the end."},
    {"delay", Value::NUMBER, 0, TIME_MAX_MS, nullptr, 0, false,
     "Milliseconds of waiting before the start."},
    {"back", Value::FLAG, 0, 0, nullptr, 0, false,
     "Moves back to the start after reaching the end."},
    {"repeat", Value::FLAG, 0, 0, nullptr, 0, false, "Runs again and again."},
    {"ease", Value::CHOICE, 0, 0, EASES, countOf(EASES), false,
     "How the speed runs: the same throughout, slow at the start, slow at the end, or both."},
};

const Key TEXT = {
    "text",  Value::TEXT, 0,     0,
    nullptr, 0,           false, "The text. A name in braces, such as {score}, shows that value."};
const Key FONT = {"font",
                  Value::FONT,
                  0,
                  0,
                  nullptr,
                  0,
                  false,
                  "The font: display, mono, text or text_bold. A symbol alone takes LVGL's font of "
                  "the symbols."};
const Key FONT_SIZE = {"size",  Value::FONT_SIZE,
                       0,       0,
                       nullptr, 0,
                       false,   "The font's size in pixels, one of the sizes its font comes in."};
const Key COLOR = {"color", Value::COLOR, 0, 0, nullptr, 0, false, "A color of the palette."};
const Key OPACITY = {"opacity", Value::NUMBER,
                     0,         OPACITY_MAX,
                     nullptr,   0,
                     false,     "0 is invisible. 255 is fully opaque."};
const Key WRAP = {"wrap",  Value::FLAG, 0,     0,
                  nullptr, 0,           false, "Breaks the text into lines at the width."};
const Key RECOLOR = {
    "recolor", Value::FLAG, 0,     0,
    nullptr,   0,           false, "Colors a part of the text written as #78ffe6 12,340#."};
const Key TEXT_ALIGN = {
    "text_align", Value::CHOICE,        0,     0,
    TEXT_ALIGNS,  countOf(TEXT_ALIGNS), false, "The text's place inside the label's width."};
const Key FILE_KEY = {"file", Value::TEXT, 0, 0, nullptr, 0, false, "The picture or video file."};
const Key LOOP = {"loop", Value::FLAG, 0, 0, nullptr, 0, false, "Starts again at the end."};
const Key FRAMES = {
    "frames", Value::FILES, 0, 0, nullptr, 0, false, "The picture files, shown in this order."};
const Key FRAME_MS = {"frame_ms", Value::NUMBER,
                      1,          TIME_MAX_MS,
                      nullptr,    0,
                      false,      "Milliseconds each picture shows."};
const Key RADIUS = {"radius", Value::NUMBER,
                    0,        RADIUS_MAX,
                    nullptr,  0,
                    false,    "Pixels of rounding at the corners."};
const Key BORDER_COLOR = {"border_color", Value::COLOR,         0, 0, nullptr, 0,
                          false,          "The border's color."};
const Key BORDER_WIDTH = {"border_width",
                          Value::NUMBER,
                          0,
                          BORDER_MAX,
                          nullptr,
                          0,
                          false,
                          "The border's width in pixels. 0 draws none."};
const Key BORDER_SIDE = {
    "border_side", Value::CHOICE,         0,     0,
    BORDER_SIDES,  countOf(BORDER_SIDES), false, "The sides the border runs along."};
const Key CLICKABLE = {
    "clickable", Value::FLAG, 0,     0,
    nullptr,     0,           false, "Takes a touch, so a press reaches nothing beneath it."};
const Key WIDGETS = {"widgets",
                     Value::WIDGETS,
                     0,
                     0,
                     nullptr,
                     0,
                     false,
                     "The widgets inside this one. A widget is one element of the screen, such as "
                     "a text, a picture or a button. Its x and y count from this widget's corner."};
const Key FLOW = {"flow",
                  Value::CHOICE,
                  0,
                  0,
                  FLOWS,
                  countOf(FLOWS),
                  false,
                  "Lines the widgets up in a column or a row, with or without wrapping, "
                  "or in the cells of a grid."};
const Key GAP = {
    "gap", Value::NUMBER, 0, ROOM_MAX_PX, nullptr, 0, false, "Pixels between two widgets."};
const Key PADDING = {"padding",
                     Value::SPACING,
                     0,
                     ROOM_MAX_PX,
                     nullptr,
                     0,
                     false,
                     "Pixels between the edges and the widgets inside: one for all four sides, "
                     "[left and right, top and bottom] or [left, top, right, bottom]."};
const Key COLUMNS = {
    "columns", Value::NUMBER,
    1,         Slide::GRID_COLUMNS,
    nullptr,   0,
    false,     "The columns of a grid, all of one width. A widget fills the next cell."};
const Key MAIN = {
    "main", Value::CHOICE,
    0,      0,
    MAINS,  countOf(MAINS),
    false,  "Where the widgets stand along the line, such as center or space_between."};
const Key CROSS = {"cross", Value::CHOICE,    0,     0,
                   CROSSES, countOf(CROSSES), false, "Where the widgets stand across the line."};
const Key PLAQUE = {
    "plaque",
    Value::CHOICE,
    0,
    0,
    PLAQUES,
    countOf(PLAQUES),
    false,
    "The button's color: red for most, gold for the one the page is for, violet for the way back."};
const Key TITLE = {
    "title", Value::TEXT, 0,     0,
    nullptr, 0,           false, "The text in the card's title strip. Empty leaves the strip out."};
const Key TONE = {"tone", Value::CHOICE,  0,     0,
                  TONES,  countOf(TONES), false, "The rim's color: note, fault, warning or works."};
const Key LIGHT = {"light", Value::CHOICE,   0,     0,
                   LIGHTS,  countOf(LIGHTS), false, "What the bulb shows."};
const Key DIM = {"dim",   Value::FLAG, 0,     0,
                 nullptr, 0,           false, "Draws the rays faint, as behind a page."};
const Key SHADE = {
    "shade", Value::FLAG, 0,     0,
    nullptr, 0,           false, "Darkens what lies beneath. false only takes the touch."};
const Key LETTER_SPACE = {"letter_space",
                          Value::NUMBER,
                          0,
                          LETTER_SPACE_MAX,
                          nullptr,
                          0,
                          false,
                          "Pixels between two letters."};
const Key DOTS = {"dots",  Value::FLAG, 0,     0,
                  nullptr, 0,           false, "Cuts the text at the width and ends it with dots."};
const Key GLOW = {"glow",  Value::NUMBER,
                  0,       GLOW_MAX,
                  nullptr, 0,
                  false,   "Pixels of glow around the edges. 0 draws none."};
const Key GLOW_COLOR = {"glow_color", Value::COLOR, 0, 0, nullptr, 0, false, "The glow's color."};
const Key GLOW_OPACITY = {"glow_opacity",
                          Value::NUMBER,
                          0,
                          OPACITY_MAX,
                          nullptr,
                          0,
                          false,
                          "The glow's opacity. 0 is invisible. 255 is fully opaque."};
const Key GRADIENT = {
    "gradient", Value::COLOR,
    0,          0,
    nullptr,    0,
    false,      "The color at the bottom, blending from the fill color at the top."};
const Key OUTLINE = {"outline", Value::NUMBER,
                     0,         OUTLINE_MAX,
                     nullptr,   0,
                     false,     "Pixels of red outline around the letters."};
const Key ROW_GAP = {
    "row_gap", Value::NUMBER,
    0,         ROOM_MAX_PX,
    nullptr,   0,
    false,     "Pixels between two rows of a wrapping stack. Without it, gap applies."};
const Key LIT = {
    "lit",   Value::FLAG, 0,     0,
    nullptr, 0,           false, "Lit in gold, as a choice made before or a new score."};
const Key DARK = {"dark",  Value::FLAG,
                  0,       0,
                  nullptr, 0,
                  false,   "Drawn for the stage's near black. false draws it for a page's velvet."};
const Key BAND_TITLE = {"title", Value::TEXT, 0, 0, nullptr, 0, false, "The text in the band."};
const Key CENTERED = {
    "centered", Value::FLAG, 0,     0,
    nullptr,    0,           false, "The title in the middle. false sets it at the left."};
const Key SIDE = {"side", Value::CHOICE,  0,     0,
                  SIDES,  countOf(SIDES), false, "The end of the band the button stands at."};
const Key SYMBOL = {"symbol", Value::CHOICE,    0,     0,
                    SYMBOLS,  countOf(SYMBOLS), false, "A symbol before the text."};
const Key SCALE = {"scale",   Value::NUMBER,
                   SCALE_MIN, SCALE_MAX,
                   nullptr,   0,
                   false,     "The size in percent, grown from the top left corner."};
const Key ICON = {
    "symbol", Value::CHOICE,
    0,        0,
    SYMBOLS,  countOf(SYMBOLS),
    false,    "The icon before the texts. none keeps its room free for a widget inside."};
const Key ICON_COLOR = {"icon_color", Value::COLOR, 0, 0, nullptr, 0, false, "The icon's color."};
const Key ROW_TITLE = {"title", Value::TEXT, 0, 0, nullptr, 0, false, "The line in bold."};
const Key DETAIL = {"detail", Value::TEXT, 0,     0,
                    nullptr,  0,           false, "The second line, under the title."};
const Key ON = {"on", Value::FLAG, 0, 0, nullptr, 0, false, "The switch stands on."};
const Key FILL = {"fill", Value::CHOICE,  0,     0,
                  FILLS,  countOf(FILLS), false, "The slider's fill color: sound or light."};
const Key LEVEL_VALUE = {"value", Value::NUMBER,           0, PERCENT_MAX, nullptr, 0,
                         false,   "The value, 0 to 100 %."};
const Key PAGES = {"pages", Value::NUMBER,
                   1,       controls::PAGES_MAX,
                   nullptr, 0,
                   false,   "How many bulbs the pager shows."};
const Key SHOWN = {"shown", Value::NUMBER,
                   0,       controls::PAGES_MAX - 1,
                   nullptr, 0,
                   false,   "The lit bulb, counted from 0."};

const Key* const LABEL_KEYS[] = {&TEXT,    &FONT,       &FONT_SIZE, &COLOR, &OPACITY,      &WRAP,
                                 &RECOLOR, &TEXT_ALIGN, &SYMBOL,    &SCALE, &LETTER_SPACE, &DOTS};
const Key* const IMAGE_KEYS[] = {&FILE_KEY};
const Key* const VIDEO_KEYS[] = {&FILE_KEY, &LOOP};
const Key* const ANIMATION_KEYS[] = {&FRAMES, &FRAME_MS, &LOOP};
const Key* const RECT_KEYS[] = {&COLOR,       &OPACITY, &RADIUS,     &BORDER_COLOR, &BORDER_WIDTH,
                                &CLICKABLE,   &GLOW,    &GLOW_COLOR, &GLOW_OPACITY, &GRADIENT,
                                &BORDER_SIDE, &PADDING, &WIDGETS};
const Key* const STACK_KEYS[] = {&FLOW,    &COLUMNS, &GAP,   &ROW_GAP,
                                 &PADDING, &MAIN,    &CROSS, &WIDGETS};
const Key* const BUTTON_KEYS[] = {&TEXT, &PLAQUE, &RECOLOR};
const Key* const CARD_KEYS[] = {&TITLE, &TONE, &WIDGETS};
const Key* const BULB_KEYS[] = {&LIGHT};
const Key* const SUNBURST_BACKGROUND_KEYS[] = {&DIM};
const Key* const BACKDROP_KEYS[] = {&SHADE, &WIDGETS};
const Key* const HEADER_KEYS[] = {&BAND_TITLE, &CENTERED, &COLOR, &WIDGETS};
const Key* const HEADER_BUTTON_KEYS[] = {&SIDE,      &SYMBOL, &TEXT,   &FONT,
                                         &FONT_SIZE, &COLOR,  &WIDGETS};
const Key* const TILE_KEYS[] = {&TONE, &WIDGETS};
const Key* const SCROLL_LIST_KEYS[] = {&WIDGETS};
const Key* const ROW_KEYS[] = {&ROW_TITLE, &DETAIL, &COLOR, &ICON, &ICON_COLOR, &WIDGETS};
const Key* const TOGGLE_KEYS[] = {&TEXT, &ON};
const Key* const LEVEL_KEYS[] = {&TEXT, &FILL, &LEVEL_VALUE};
const Key* const PROGRESS_KEYS[] = {&LEVEL_VALUE};
const Key* const PAGER_KEYS[] = {&PAGES, &SHOWN};
const Key* const KEY_KEYS[] = {&TEXT, &LIT, &WIDGETS};
const Key* const SCORE_LINE_KEYS[] = {&LIT, &DARK, &WIDGETS};
const Key* const CURTAIN_KEYS[] = {&GLOW, &GLOW_COLOR, &GLOW_OPACITY};
const Key* const LETTERING_KEYS[] = {&TEXT, &FONT, &FONT_SIZE, &OUTLINE};
const Key* const TAG_KEYS[] = {&TEXT, &FONT, &FONT_SIZE, &PADDING};

const Kind KINDS[] = {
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
    {"plaque", WidgetKind::PLAQUE, STACK_KEYS, countOf(STACK_KEYS), false,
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
};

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

/// One size of a font, with the font converted for it.
struct FontSize {
    uint8_t px;
    const lv_font_t* font;
};
const FontSize DISPLAY_SIZES[] = {{9, &archivo_black_9},   {12, &archivo_black_12},
                                  {13, &archivo_black_13}, {14, &archivo_black_14},
                                  {17, &archivo_black_17}, {20, &archivo_black_20},
                                  {30, &archivo_black_30}, {40, &archivo_black_40}};
const FontSize MONO_SIZES[] = {
    {12, &jetbrains_mono_bold_12}, {16, &jetbrains_mono_bold_16}, {20, &jetbrains_mono_bold_20}};
const FontSize TEXT_SIZES[] = {{12, &montserrat_semibold_12}, {14, &montserrat_semibold_14}};
const FontSize TEXT_BOLD_SIZES[] = {
    {12, &montserrat_bold_12}, {14, &montserrat_bold_14}, {16, &montserrat_bold_16}};

/// A font by the name a file gives it, with its sizes and the size a widget takes without one.
struct FontFamily {
    const char* name;
    uint8_t standardPx;
    const FontSize* sizes;
    uint8_t count;
};
const FontFamily FONTS[] = {
    {"display", 14, DISPLAY_SIZES, countOf(DISPLAY_SIZES)},
    {"mono", 16, MONO_SIZES, countOf(MONO_SIZES)},
    {"text", 12, TEXT_SIZES, countOf(TEXT_SIZES)},
    {"text_bold", 14, TEXT_BOLD_SIZES, countOf(TEXT_BOLD_SIZES)},
};
constexpr uint8_t TEXT_BOLD = 3;   // the place of text_bold among FONTS, a widget's font by default

/// Reads one file's widgets and reports each mistake with its place.
class Reader {
public:
    Reader(const YamlTree& tree, const char* file, SlideReader::Format format, SlideLayout& layout,
           FileReport& report, const SlideReader::Contract* contract)
        : tree(tree), file(file), host(format == SlideReader::Format::HOST), layout(layout),
          report(report), contract(contract) {}

    bool read();

private:
    void problem(YamlTree::Id at, const char* format, const char* a = "", const char* b = "");
    const Key* keyOf(const Kind& kind, const char* name) const;
    bool number(YamlTree::Id id, const Key& key, int32_t& v);
    bool size(YamlTree::Id id, const Key& key, int32_t& v);
    bool flag(YamlTree::Id id, bool& v);
    bool choice(YamlTree::Id id, const Key& key, uint8_t& v);
    bool spacing(YamlTree::Id id, const Key& key, Spacing& v);
    void font(SlideWidget& w, YamlTree::Id family, YamlTree::Id size);
    const char* text(YamlTree::Id id);
    void apply(SlideWidget& w, YamlTree::Id id, const Key& key);
    bool animation(WidgetAnimation& a, YamlTree::Id id, const char* what);
    void transitions(const SlideWidget& w, YamlTree::Id id);
    uint16_t widget(YamlTree::Id item, uint8_t depth, uint16_t owner, YamlTree::Id& children);

    const YamlTree& tree;
    const char* file;
    bool host;
    SlideLayout& layout;
    FileReport& report;
    const SlideReader::Contract* contract;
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
    uint8_t f = TEXT_BOLD;
    if (family != YamlTree::NONE) {
        f = countOf(FONTS);
        for (uint8_t i = 0; i < countOf(FONTS); ++i) {
            f = strcmp(FONTS[i].name, tree.text(family)) == 0 ? i : f;
        }
        if (f == countOf(FONTS)) {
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
    const FontFamily& ff = FONTS[f];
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
        int32_t v = 0;
        uint8_t c = 0;
        if (key->value == Value::CHOICE && choice(k, *key, c)) {
            if (strcmp(name, "ease") == 0) {
                a.ease = Ease(c);
            } else {
                a.property = AnimatedProperty(c + 1);
            }
        } else if (key->value == Value::FLAG) {
            flag(k, strcmp(name, "back") == 0 ? a.back : a.repeat);
        } else if (key->value == Value::NUMBER && number(k, *key, v)) {
            if (strcmp(name, "from") == 0) {
                a.from = v;
                a.hasFrom = true;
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
        WidgetAnimation move;
        if (!animation(move, k, tree.name(k))) {
            continue;
        }
        const char* name = layout.keep(tree.name(k), strlen(tree.name(k)));
        SlideTransition* t = name != nullptr ? layout.addTransition() : nullptr;
        if (t == nullptr) {
            problem(k, "the layout has no room for the transition %s", tree.name(k));
            continue;
        }
        t->name = name;
        t->widget = uint16_t(&w - &layout[0]);
        t->move = move;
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
        } else if (is("columns")) {
            w.columns = uint8_t(v);
        } else if (is("value") || is("shown")) {
            w.value = v;
        } else if (is("pages")) {
            w.pages = uint8_t(v);
        } else if (is("scale")) {
            w.scale = uint16_t(v);
        } else if (is("letter_space")) {
            w.letterSpace = v;
        } else if (is("glow")) {
            w.glow = v;
        } else if (is("glow_opacity")) {
            w.glowOpacity = uint8_t(v);
        } else if (is("outline")) {
            w.outline = v;
        } else if (is("row_gap")) {
            w.rowGap = v;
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
            if (contract != nullptr && t != nullptr &&
                SlideReader::actionOf(contract->actions, contract->actionCount, t) ==
                    contract->actionCount) {
                problem(id, "on_press \"%s\" is none of the view's actions", t);
            }
        } else if (is("repeat")) {
            w.repeat = t;
        } else if (is("detail")) {
            w.detail = t;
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
        } else if (is("floating")) {
            w.floating = f;
        } else if (is("centered")) {
            w.centered = f;
        } else if (is("on")) {
            w.on = f;
        } else if (is("dots")) {
            w.dots = f;
        } else if (is("lit")) {
            w.lit = f;
        } else if (is("dark")) {
            w.dark = f;
        }
        return;
    }
    case Value::CHOICE:
        if (!choice(id, key, c)) {
            return;
        }
        if (is("h_align") || is("v_align")) {
            (is("h_align") ? w.hAlign : w.vAlign) = WidgetAlign(c);
        } else if (is("overflow")) {
            w.overflowVisible = c == 1;
        } else if (is("text_align")) {
            const lv_text_align_t aligns[] = {LV_TEXT_ALIGN_AUTO, LV_TEXT_ALIGN_LEFT,
                                              LV_TEXT_ALIGN_CENTER, LV_TEXT_ALIGN_RIGHT};
            w.textAlign = aligns[c];
        } else if (is("flow") && c == GRID_FLOW) {
            w.columns = w.columns > 0 ? w.columns : 1;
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
        } else if (is("side")) {
            w.right = c == 1;
        } else if (is("symbol")) {
            w.symbol = SYMBOL_TEXTS[c];
            w.icon = w.kind == WidgetKind::ROW;
        } else if (is("border_side")) {
            const lv_border_side_t sides[] = {LV_BORDER_SIDE_FULL, LV_BORDER_SIDE_LEFT,
                                              LV_BORDER_SIDE_RIGHT, LV_BORDER_SIDE_TOP,
                                              LV_BORDER_SIDE_BOTTOM};
            w.borderSide = sides[c];
        } else if (is("fill")) {
            w.fill = controls::Fill(c);
        }
        return;
    case Value::COLOR:
        for (const NamedColor& nc : COLORS) {
            if (strcmp(nc.name, tree.text(id)) == 0) {
                (is("color")        ? w.color
                 : is("glow_color") ? w.glowColor
                 : is("gradient")   ? w.gradient
                 : is("icon_color") ? w.iconColor
                                    : w.borderColor) = nc.rgb;
                return;
            }
        }
        problem(id, "color \"%s\" is none of the palette's", tree.text(id));
        return;
    case Value::SPACING:
        spacing(id, key, is("margin") ? w.margin : w.padding);
        return;
    case Value::FILES:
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
        return;
    case Value::ANIMATION:
        animation(w.animate, id, "animate");
        return;
    case Value::TRANSITIONS:
        transitions(w, id);
        return;
    case Value::FONT:
    case Value::FONT_SIZE:
    case Value::WIDGETS:
        return;
    }
}

uint16_t Reader::widget(YamlTree::Id item, uint8_t depth, uint16_t owner, YamlTree::Id& children) {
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
    const SlideWidget* holder = owner != SlideLayout::NONE ? &layout[owner] : nullptr;
    if (kind->kind == WidgetKind::HEADER_BUTTON &&
        (holder == nullptr || holder->kind != WidgetKind::HEADER)) {
        problem(type, "a header_button stands in a header's widgets");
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
        } else if (key->value == Value::FONT) {
            family = k;
        } else if (key->value == Value::FONT_SIZE) {
            size = k;
        } else if (key->value == Value::WIDGETS) {
            if (tree.kind(k) != YamlTree::Kind::LIST) {
                problem(k, "widgets is a list of widgets");
            } else {
                children = k;
            }
        } else {
            aligned = strcmp(name, "h_align") == 0 || strcmp(name, "v_align") == 0 ? k : aligned;
            columns = strcmp(name, "columns") == 0 ? k : columns;
            flow = strcmp(name, "flow") == 0 ? k : flow;
            apply(*w, k, *key);
        }
    }
    font(*w, family, size);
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
    }
    return ok;
}
}   // namespace

bool SlideReader::read(const YamlTree& tree, const char* file, Format format, SlideLayout& layout,
                       FileReport& report, const Contract* contract) {
    Reader reader(tree, file, format, layout, report, contract);
    return reader.read();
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
    return true;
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
    return i < countOf(FONTS) ? FONTS[i].name : nullptr;
}

size_t SlideReader::standardFont() {
    return TEXT_BOLD;
}

uint8_t SlideReader::fontSize(size_t font, size_t i) {
    return font < countOf(FONTS) && i < FONTS[font].count ? FONTS[font].sizes[i].px : 0;
}
