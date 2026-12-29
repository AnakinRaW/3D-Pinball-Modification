#include "slide.h"
#include "components/slide-reader.h"
#include "core/clock.h"
#include "logging/debug-log.h"
#include <inttypes.h>
#include <stdio.h>
#include <string.h>

namespace {
constexpr size_t BOUND_NAME_BYTES = 96;   // a decision: the name of a bound label's value
constexpr size_t NUMBER_BYTES = 12;       // an int32_t in decimal with its sign and its end
// A layout holds no deeper widgets than the reader follows.
constexpr uint8_t DEPTH_MAX = SlideBuild::DEPTH;
static_assert(SlideBuild::DEPTH == SlideReader::DEPTH,
              "a build follows every depth the reader reads");
constexpr size_t SYMBOL_TEXT_BYTES = 32;   // a decision: a symbol with the text after it
constexpr int32_t WHOLE_SCALE = 256;       // LVGL's transform scale of the whole size

/// Gets the LVGL alignment of a widget's place on a parent without a layout. A stretched widget
/// stands at the start of its axis.
lv_align_t alignOf(WidgetAlign h, WidgetAlign v) {
    const lv_align_t aligns[3][3] = {
        {LV_ALIGN_TOP_LEFT, LV_ALIGN_TOP_MID, LV_ALIGN_TOP_RIGHT},
        {LV_ALIGN_LEFT_MID, LV_ALIGN_CENTER, LV_ALIGN_RIGHT_MID},
        {LV_ALIGN_BOTTOM_LEFT, LV_ALIGN_BOTTOM_MID, LV_ALIGN_BOTTOM_RIGHT},
    };
    const auto step = [](WidgetAlign a) { return a == WidgetAlign::STRETCH ? 0 : int(a); };
    return aligns[step(v)][step(h)];
}

/// Gets the offset along one axis from the point a widget aligns to, from its margins on the two
/// sides and the place it is moved by.
int32_t offsetOf(WidgetAlign a, int32_t start, int32_t end, int32_t moved) {
    switch (a) {
    case WidgetAlign::CENTER:
        return moved + (start - end) / 2;
    case WidgetAlign::END:
        return moved - end;
    case WidgetAlign::START:
    case WidgetAlign::STRETCH:
        break;
    }
    return moved + start;
}

/// Gets the LVGL alignment of a widget in its grid cell.
lv_grid_align_t cellAlignOf(WidgetAlign a) {
    const lv_grid_align_t aligns[] = {LV_GRID_ALIGN_START, LV_GRID_ALIGN_CENTER, LV_GRID_ALIGN_END,
                                      LV_GRID_ALIGN_STRETCH};
    return aligns[uint8_t(a)];
}

/// The tracks of a grid. LVGL keeps a grid's arrays of tracks for the grid's whole life, so they
/// stand in the flash, a row of equal columns for each count and rows that fit what they hold.
struct GridTracks {
    int32_t columns[Slide::GRID_COLUMNS][Slide::GRID_COLUMNS + 1];
    int32_t rows[Slide::GRID_ROWS + 1];
};

constexpr GridTracks gridTracks() {
    GridTracks t{};
    for (uint8_t n = 0; n < Slide::GRID_COLUMNS; ++n) {
        for (uint8_t k = 0; k <= Slide::GRID_COLUMNS; ++k) {
            t.columns[n][k] = k <= n ? LV_GRID_FR(1) : LV_GRID_TEMPLATE_LAST;
        }
    }
    for (uint8_t k = 0; k < Slide::GRID_ROWS; ++k) {
        t.rows[k] = LV_GRID_CONTENT;
    }
    t.rows[Slide::GRID_ROWS] = LV_GRID_TEMPLATE_LAST;
    return t;
}

constexpr GridTracks GRID_TRACKS = gridTracks();

/// Sets a container's padding.
void pad(lv_obj_t* o, const Spacing& p) {
    lv_obj_set_style_pad_top(o, p.top, 0);
    lv_obj_set_style_pad_bottom(o, p.bottom, 0);
    lv_obj_set_style_pad_left(o, p.left, 0);
    lv_obj_set_style_pad_right(o, p.right, 0);
}

/// Creates an object without LVGL's theme that neither scrolls nor takes the touch.
lv_obj_t* inert(lv_obj_t* parent) {
    lv_obj_t* o = controls::bare(parent);
    lv_obj_set_clickable(o, false);
    return o;
}

/// The text of a label with names in braces, and the value each name shows. It lies in LVGL's heap
/// in one piece with the text behind the values, and goes with the label.
struct BoundText {
    const char* text;
    size_t count;              // the pairs of braces in the text
    lv_subject_t* values[1];   // one for each pair, nullptr where no value has the name
};

/// Gives a bound label's text back to LVGL's heap once the label is deleted.
void freeBoundText(lv_event_t* e) {
    lv_free(lv_event_get_user_data(e));
}

/// Finds the next name in braces in @p text.
///
/// @param open   Takes the place of the opening brace.
/// @param close  Takes the place of the closing brace.
/// @return       False where no further pair of braces stands.
bool nextName(const char* text, const char*& open, const char*& close) {
    open = strchr(text, '{');
    close = open != nullptr ? strchr(open, '}') : nullptr;
    return close != nullptr;
}

/// Adds @p n characters at the place @p at of @p out, as many as its @p room holds, and moves the
/// place on by all of them.
void append(char* out, size_t room, size_t& at, const char* text, size_t n) {
    if (at < room) {
        memcpy(out + at, text, n < room - at ? n : room - at);
    }
    at += n;
}

/// Writes a bound text with its values in place of their names, without an end.
///
/// @param out   Takes at most @p room characters. nullptr with a room of 0 only counts them.
/// @return      The characters of the whole text.
size_t writeBound(const BoundText& bound, char* out, size_t room) {
    size_t at = 0;
    const char* rest = bound.text;
    const char* open = nullptr;
    const char* close = nullptr;
    for (size_t i = 0; i < bound.count && nextName(rest, open, close); ++i) {
        append(out, room, at, rest, size_t(open - rest));
        lv_subject_t* value = bound.values[i];
        if (value == nullptr) {
            append(out, room, at, open, size_t(close + 1 - open));
        } else if (value->type == LV_SUBJECT_TYPE_STRING) {
            const char* text = lv_subject_get_string(value);
            append(out, room, at, text, strlen(text));
        } else {
            char number[NUMBER_BYTES];
            const int n = snprintf(number, sizeof number, "%" PRId32, lv_subject_get_int(value));
            append(out, room, at, number, size_t(n));
        }
        rest = close + 1;
    }
    append(out, room, at, rest, strlen(rest));
    return at;
}

/// Writes a bound label's text anew, at the start and after a change of one of its values.
void showBound(lv_observer_t* observer, lv_subject_t*) {
    const auto& bound = *static_cast<const BoundText*>(lv_observer_get_user_data(observer));
    const size_t length = writeBound(bound, nullptr, 0);
    auto* text = static_cast<char*>(lv_malloc(length + 1));
    if (text == nullptr) {
        DEBUG_LOG("Slide: no room for the text %s, the label keeps the one before\n", bound.text);
        return;
    }
    writeBound(bound, text, length);
    text[length] = '\0';
    lv_label_set_text(lv_observer_get_target_obj(observer), text);
    lv_free(text);
}

/// Shows the frame of an animation that its value names and hides the others.
void showFrame(void* var, int32_t v) {
    lv_obj_t* box = static_cast<lv_obj_t*>(var);
    const uint32_t frames = lv_obj_get_child_count(box);
    for (uint32_t i = 0; i < frames; ++i) {
        lv_obj_t* f = lv_obj_get_child(box, int32_t(i));
        lv_obj_set_hidden(f, int32_t(i) != (v < int32_t(frames) ? v : int32_t(frames) - 1));
    }
}

/// Sets the glow a widget casts around it, where it has one.
void glow(lv_obj_t* o, const SlideWidget& w) {
    if (w.glow == 0) {
        return;
    }
    lv_obj_set_style_shadow_width(o, w.glow, 0);
    lv_obj_set_style_shadow_color(o, lv_color_hex(w.glowColor), 0);
    if (w.glowOpacity != LV_OPA_COVER) {
        lv_obj_set_style_shadow_opa(o, w.glowOpacity, 0);
    }
}

/// Lines up a stack's or a plaque's widgets in its flow or its grid, with its gaps and its
/// padding.
void lineUp(lv_obj_t* o, const SlideWidget& w) {
    if (w.columns > 0) {
        lv_obj_set_grid_dsc_array(o, GRID_TRACKS.columns[w.columns - 1], GRID_TRACKS.rows);
    } else {
        lv_obj_set_flex_flow(o, w.flow);
    }
    lv_obj_set_style_pad_row(o, w.rowGap >= 0 ? w.rowGap : w.gap, 0);
    lv_obj_set_style_pad_column(o, w.gap, 0);
    pad(o, w.padding);
    if (w.columns == 0 &&
        (w.mainAlign != LV_FLEX_ALIGN_START || w.crossAlign != LV_FLEX_ALIGN_START)) {
        lv_obj_set_flex_align(o, w.mainAlign, w.crossAlign, w.crossAlign);
    }
}

/// Puts a widget into the next cell of its grid, counted over the widgets before it that the grid
/// lines up.
void cell(lv_obj_t* o, const SlideWidget& w) {
    lv_obj_t* parent = lv_obj_get_parent(o);
    const int32_t index = lv_obj_get_index(o);
    uint32_t n = 0;
    for (int32_t k = 0; k < index; ++k) {
        n += lv_obj_is_ignore_layout(lv_obj_get_child(parent, k)) ? 0 : 1;
    }
    uint32_t columns = 0;
    while (lv_obj_get_style_grid_column_dsc_array(parent, LV_PART_MAIN)[columns] !=
           LV_GRID_TEMPLATE_LAST) {
        ++columns;
    }
    // The reader gives every grid a column at least, so this guards only a grid set up elsewhere.
    columns = columns > 0 ? columns : 1;
    if (n / columns >= Slide::GRID_ROWS) {
        DEBUG_LOG("Slide: a grid holds %u rows, a widget past them stands in its last cell\n",
                  unsigned(Slide::GRID_ROWS));
        n = Slide::GRID_ROWS * columns - 1;
    }
    lv_obj_set_grid_cell(o, cellAlignOf(w.hAlign), int32_t(n % columns), 1, cellAlignOf(w.vAlign),
                         int32_t(n / columns), 1);
}

/// Gets the value of a property where a widget stands now.
int32_t standing(lv_obj_t* o, AnimatedProperty p) {
    switch (p) {
    case AnimatedProperty::X:
        return lv_obj_get_style_x(o, LV_PART_MAIN);
    case AnimatedProperty::Y:
        return lv_obj_get_style_y(o, LV_PART_MAIN);
    case AnimatedProperty::OPACITY:
        return lv_obj_get_style_opa(o, LV_PART_MAIN);
    case AnimatedProperty::WIDTH:
        // A size stands once LVGL has laid the object out, which a build leaves for later.
        lv_obj_update_layout(o);
        return lv_obj_get_width(o);
    case AnimatedProperty::HEIGHT:
        lv_obj_update_layout(o);
        return lv_obj_get_height(o);
    case AnimatedProperty::NONE:
        break;
    }
    return 0;
}
}   // namespace

SlideLayout::SlideLayout(SlideWidget* widgets, uint16_t count, char* text, size_t textBytes,
                         SlideTransition* moves, uint8_t moveCount)
    : widgets(widgets), capacity(count), pool(text), poolBytes(textBytes), moves(moves),
      moveCapacity(moves != nullptr ? moveCount : 0) {}

void SlideLayout::assign(SlideWidget* room, uint16_t count, char* text, size_t textBytes,
                         SlideTransition* moveRoom, uint8_t moveCount) {
    widgets = room;
    capacity = count;
    pool = text;
    poolBytes = textBytes;
    moves = moveRoom;
    moveCapacity = moveRoom != nullptr ? moveCount : 0;
    clear();
}

void SlideLayout::clear() {
    used = 0;
    textUsed = 0;
    frameCount = 0;
    moveUsed = 0;
}

void SlideLayout::moveWidgets(SlideWidget* to) {
    // Copying from the first widget up keeps every widget that a lower place overlaps until it
    // has been copied.
    for (uint16_t i = 0; to != widgets && i < used; ++i) {
        to[i] = widgets[i];
    }
    widgets = to;
    capacity = used;
}

SlideTransition* SlideLayout::addTransition() {
    if (moveUsed >= moveCapacity) {
        DEBUG_LOG("SlideLayout::addTransition: holds %u transitions already\n",
                  unsigned(moveCapacity));
        return nullptr;
    }
    moves[moveUsed] = SlideTransition{};
    return &moves[moveUsed++];
}

const SlideWidget* SlideLayout::named(const char* name) const {
    const uint16_t i = find(name);
    return i == NONE ? nullptr : &widgets[i];
}

uint16_t SlideLayout::find(const char* name) const {
    for (uint16_t i = 0; name != nullptr && name[0] != '\0' && i < used; ++i) {
        if (strcmp(widgets[i].name, name) == 0) {
            return i;
        }
    }
    return NONE;
}

SlideWidget* SlideLayout::add() {
    if (used >= capacity) {
        DEBUG_LOG("SlideLayout::add: holds %u widgets already\n", unsigned(capacity));
        return nullptr;
    }
    widgets[used] = SlideWidget();
    widgets[used].end = uint16_t(used + 1);
    return &widgets[used++];
}

const char** SlideLayout::frameEnd() const {
    const uintptr_t end = uintptr_t(pool + poolBytes);
    return reinterpret_cast<const char**>(end - end % alignof(const char*));
}

size_t SlideLayout::textRoom() const {
    if (pool == nullptr) {
        return 0;
    }
    const char* below = reinterpret_cast<const char*>(frameEnd() - frameCount);
    return below > pool ? size_t(below - pool) : 0;
}

const char* SlideLayout::keep(const char* s, size_t length) {
    if (textUsed + length + 1 > textRoom()) {
        DEBUG_LOG("SlideLayout::keep: no room for %u more characters\n", unsigned(length));
        return nullptr;
    }
    char* copy = pool + textUsed;
    memcpy(copy, s, length);
    copy[length] = '\0';
    textUsed += length + 1;
    return copy;
}

bool SlideLayout::addFrame(const char* file, size_t length) {
    if (textRoom() < textUsed + length + 1 + sizeof(const char*)) {
        DEBUG_LOG("SlideLayout::addFrame: no room for frame %u\n", unsigned(frameCount));
        return false;
    }
    const char* copy = keep(file, length);
    ++frameCount;
    frameEnd()[-int32_t(frameCount)] = copy;
    return true;
}

lv_subject_t* SlideContext::value(const char*) {
    return nullptr;
}

lv_obj_t* SlideContext::picture(lv_obj_t*, const char*) {
    return nullptr;
}

void SlideContext::video(lv_obj_t*, const char*, bool) {}

uint16_t SlideContext::items(const char*) {
    return 0;
}

void SlideContext::adjust(SlideWidget&, uint16_t) {}

void SlideContext::itemBuilt(const char*, uint16_t) {}

bool SlideContext::inState(const SlideWidget&, const char*, uint16_t) {
    return false;
}

namespace {
/// Gets the look a widget builds with: its own, or that of the first state it is in.
///
/// @param i  The widget's place in the layout. Its states follow it there.
SlideWidget lookOf(const SlideLayout& layout, uint16_t i, SlideContext& context, uint16_t item) {
    const SlideWidget& original = layout[i];
    for (uint16_t s = uint16_t(i + 1); s < layout.size() && layout[s].state[0] != '\0'; ++s) {
        if (context.inState(original, layout[s].state, item)) {
            SlideWidget w = layout[s];
            w.state = "";
            w.depth = original.depth;
            w.end = original.end;
            return w;
        }
    }
    return original;
}
}   // namespace

Slide::Watch Slide::watcher = nullptr;

Slide::~Slide() {
    forget();
}

void Slide::forget() {
    built = nullptr;
    done = nullptr;
    waiting = nullptr;
    lv_free(static_cast<void*>(objects));
    objects = nullptr;
    places = 0;
    missing = 0;
}

lv_obj_t* Slide::object(const char* name) const {
    if (built == nullptr) {
        return nullptr;
    }
    const uint16_t i = built->find(name);
    return i == SlideLayout::NONE ? nullptr : object(i);
}

bool Slide::start(lv_obj_t* o, const WidgetAnimation& a, int32_t from, lv_anim_t& anim) {
    lv_anim_init(&anim);
    lv_anim_set_var(&anim, o);
    switch (a.property) {
    case AnimatedProperty::X:
        lv_anim_set_exec_cb(&anim, controls::setX);
        break;
    case AnimatedProperty::Y:
        lv_anim_set_exec_cb(&anim, controls::setY);
        break;
    case AnimatedProperty::OPACITY:
        lv_anim_set_exec_cb(&anim, controls::setOpacity);
        break;
    case AnimatedProperty::WIDTH:
        lv_anim_set_exec_cb(&anim, controls::setWidth);
        break;
    case AnimatedProperty::HEIGHT:
        lv_anim_set_exec_cb(&anim, controls::setHeight);
        break;
    case AnimatedProperty::NONE:
        return false;
    }
    switch (a.ease) {
    case Ease::LINEAR:
        lv_anim_set_path_cb(&anim, lv_anim_path_linear);
        break;
    case Ease::IN:
        lv_anim_set_path_cb(&anim, lv_anim_path_ease_in);
        break;
    case Ease::OUT:
        lv_anim_set_path_cb(&anim, lv_anim_path_ease_out);
        break;
    case Ease::IN_OUT:
        lv_anim_set_path_cb(&anim, lv_anim_path_ease_in_out);
        break;
    }
    lv_anim_set_values(&anim, from, a.to);
    lv_anim_set_duration(&anim, a.ms);
    lv_anim_set_delay(&anim, a.delayMs);
    if (a.back) {
        lv_anim_set_reverse_duration(&anim, a.ms);
    }
    if (a.repeat) {
        lv_anim_set_repeat_count(&anim, LV_ANIM_REPEAT_INFINITE);
    }
    return true;
}

void Slide::animate(lv_obj_t* o, const WidgetAnimation& a) {
    lv_anim_t anim;
    if (!start(o, a, a.from, anim)) {
        return;
    }
    // The start shows before the first frame is drawn, also while a delay runs.
    anim.exec_cb(o, a.from);
    lv_anim_start(&anim);
}

void Slide::ended(lv_anim_t* a) {
    auto* s = static_cast<Slide*>(lv_anim_get_user_data(a));
    const Done d = s->done;
    s->done = nullptr;
    s->waiting = nullptr;
    if (d != nullptr) {
        d(s->doneUser);
    }
}

void Slide::play(const char* name, bool now, Done whenDone, void* user) {
    // The animation an earlier play() waits for runs on and tells no one.
    lv_anim_t* earlier = waiting != nullptr ? lv_anim_get(waiting, waitingExec) : nullptr;
    if (earlier != nullptr && earlier->completed_cb == ended) {
        lv_anim_set_completed_cb(earlier, nullptr);
    }
    done = nullptr;
    waiting = nullptr;
    const uint32_t longest = now ? 0 : length(name);
    bool waits = false;
    for (uint8_t t = 0; built != nullptr && t < built->transitionTotal(); ++t) {
        const SlideTransition& m = built->transition(t);
        lv_obj_t* o = object(m.widget);
        if (o == nullptr || strcmp(m.name, name) != 0) {
            continue;
        }
        lv_anim_t anim;
        if (!start(o, m.move, m.move.hasFrom ? m.move.from : standing(o, m.move.property), anim)) {
            continue;
        }
        lv_anim_delete(o, anim.exec_cb);
        if (now) {
            anim.exec_cb(o, m.move.to);
            continue;
        }
        if (m.move.hasFrom) {
            anim.exec_cb(o, m.move.from);
        }
        // The transition that ends last tells the user, once.
        if (!waits && whenDone != nullptr && uint32_t(m.move.delayMs) + m.move.ms == longest) {
            waits = true;
            lv_anim_set_completed_cb(&anim, ended);
            lv_anim_set_user_data(&anim, this);
            waiting = o;
            waitingExec = anim.exec_cb;
        }
        lv_anim_start(&anim);
    }
    if (waits) {
        done = whenDone;
        doneUser = user;
    } else if (whenDone != nullptr) {
        whenDone(user);
    }
}

void Slide::stop(const char* name) {
    for (uint8_t t = 0; built != nullptr && t < built->transitionTotal(); ++t) {
        const SlideTransition& m = built->transition(t);
        lv_obj_t* o = object(m.widget);
        lv_anim_t anim;
        if (o == nullptr || strcmp(m.name, name) != 0 || !start(o, m.move, 0, anim)) {
            continue;
        }
        if (o == waiting && anim.exec_cb == waitingExec) {
            done = nullptr;
            waiting = nullptr;
        }
        lv_anim_delete(o, anim.exec_cb);
    }
}

uint32_t Slide::length(const char* name) const {
    uint32_t longest = 0;
    for (uint8_t t = 0; built != nullptr && t < built->transitionTotal(); ++t) {
        const SlideTransition& m = built->transition(t);
        if (strcmp(m.name, name) == 0) {
            const uint32_t ms = uint32_t(m.move.delayMs) + m.move.ms;
            longest = ms > longest ? ms : longest;
        }
    }
    return longest;
}

namespace {
/// Gets the size that fills a parent's content between two margins, along its width or its height.
int32_t stretched(lv_obj_t* parent, int32_t start, int32_t end, bool across) {
    if (start == 0 && end == 0) {
        return lv_pct(controls::WHOLE_PERCENT);
    }
    lv_obj_update_layout(parent);
    const int32_t whole =
        across ? lv_obj_get_content_width(parent) : lv_obj_get_content_height(parent);
    return whole - start - end > 0 ? whole - start - end : 0;
}

/// Sets the margins a stack or a grid keeps around a widget, where they are not 0.
void margins(lv_obj_t* o, const Spacing& m) {
    if (m.left != 0) {
        lv_obj_set_style_margin_left(o, m.left, 0);
    }
    if (m.top != 0) {
        lv_obj_set_style_margin_top(o, m.top, 0);
    }
    if (m.right != 0) {
        lv_obj_set_style_margin_right(o, m.right, 0);
    }
    if (m.bottom != 0) {
        lv_obj_set_style_margin_bottom(o, m.bottom, 0);
    }
}

/// Shows the values from @p context in place of the names in braces in a label's text, and follows
/// their changes. A name without a value stays as it is written.
void bindText(lv_obj_t* label, const char* text, SlideContext& context) {
    size_t count = 0;
    const char* open = nullptr;
    const char* close = nullptr;
    for (const char* rest = text; nextName(rest, open, close); rest = close + 1) {
        count = count + 1;
    }
    if (count == 0) {
        return;
    }
    const size_t head = sizeof(BoundText) + (count - 1) * sizeof(lv_subject_t*);
    const size_t bytes = strlen(text) + 1;
    auto* bound = static_cast<BoundText*>(lv_malloc(head + bytes));
    if (bound == nullptr) {
        DEBUG_LOG("Slide: no room for the values of %s, the label shows its text\n", text);
        return;
    }
    char* copy = reinterpret_cast<char*>(bound) + head;
    memcpy(copy, text, bytes);
    bound->text = copy;
    bound->count = count;
    const char* rest = copy;
    for (size_t i = 0; i < count && nextName(rest, open, close); ++i) {
        char name[BOUND_NAME_BYTES];
        snprintf(name, sizeof name, "%.*s", static_cast<int>(close - open - 1), open + 1);
        lv_subject_t* value = context.value(name);
        if (value != nullptr && value->type != LV_SUBJECT_TYPE_INT &&
            value->type != LV_SUBJECT_TYPE_STRING) {
            DEBUG_LOG("Slide: the value %s is neither a number nor a text\n", name);
            value = nullptr;
        } else if (value == nullptr) {
            DEBUG_LOG("Slide: no value is called %s, the label shows the name\n", name);
        }
        bound->values[i] = value;
        rest = close + 1;
    }
    if (lv_obj_add_event_cb(label, freeBoundText, LV_EVENT_DELETE, bound) == nullptr) {
        lv_free(bound);
        DEBUG_LOG("Slide: no room for the values of %s, the label shows its text\n", text);
        return;
    }
    // LVGL calls showBound() at once and again on every change of a value, until the label goes.
    for (size_t i = 0; i < count; ++i) {
        if (bound->values[i] != nullptr &&
            lv_subject_add_observer_obj(bound->values[i], showBound, label, bound) == nullptr) {
            DEBUG_LOG("Slide: no room to follow a value of %s\n", text);
        }
    }
}

/// Writes a widget's symbol and its text after it into @p t, with a space between the two.
void symbolText(char (&t)[SYMBOL_TEXT_BYTES], const SlideWidget& w) {
    snprintf(t, sizeof t, "%s%s%s", w.symbol, w.symbol[0] != '\0' && w.text[0] != '\0' ? " " : "",
             w.text);
}

lv_obj_t* createLabel(lv_obj_t* parent, const SlideLayout&, const SlideWidget& w,
                      SlideContext& context) {
    char t[SYMBOL_TEXT_BYTES];
    symbolText(t, w);
    lv_obj_t* o = controls::label(parent, w.symbol[0] != '\0' ? t : w.text, w.font, w.color);
    if (w.wrap) {
        lv_label_set_long_mode(o, LV_LABEL_LONG_MODE_WRAP);
    }
    if (w.recolor) {
        lv_label_set_recolor(o, true);
    }
    if (w.textAlign != LV_TEXT_ALIGN_AUTO) {
        lv_obj_set_style_text_align(o, w.textAlign, 0);
    }
    if (w.opacity != LV_OPA_COVER) {
        lv_obj_set_style_opa(o, w.opacity, 0);
    }
    if (w.dots) {
        lv_label_set_long_mode(o, LV_LABEL_LONG_MODE_DOTS);
    }
    if (w.scroll) {
        lv_label_set_long_mode(o, LV_LABEL_LONG_MODE_SCROLL);
    }
    if (w.letterSpace != 0) {
        lv_obj_set_style_text_letter_space(o, w.letterSpace, 0);
    }
    if (w.scale != controls::WHOLE_PERCENT) {
        lv_obj_set_style_transform_scale(
            o, int32_t(w.scale) * WHOLE_SCALE / controls::WHOLE_PERCENT, 0);
        lv_obj_set_style_transform_pivot_x(o, 0, 0);
        lv_obj_set_style_transform_pivot_y(o, 0, 0);
    }
    bindText(o, w.text, context);
    return o;
}

lv_obj_t* createImage(lv_obj_t* parent, const SlideLayout&, const SlideWidget& w,
                      SlideContext& context) {
    lv_obj_t* o = context.picture(parent, w.text);
    // An empty place keeps the widgets after it where the file puts them.
    return o != nullptr ? o : inert(parent);
}

lv_obj_t* createBare(lv_obj_t* parent, const SlideLayout&, const SlideWidget&, SlideContext&) {
    return inert(parent);
}

lv_obj_t* createAnimation(lv_obj_t* parent, const SlideLayout& layout, const SlideWidget& w,
                          SlideContext& context) {
    lv_obj_t* o = inert(parent);
    for (uint8_t f = 0; f < w.frames; ++f) {
        lv_obj_t* image = context.picture(o, layout.frame(uint16_t(w.firstFrame + f)));
        if (image == nullptr) {
            image = inert(o);
        }
        lv_obj_set_hidden(image, f > 0);
    }
    if (w.frames > 1 && w.frameMs > 0) {
        lv_anim_t anim;
        lv_anim_init(&anim);
        lv_anim_set_var(&anim, o);
        lv_anim_set_exec_cb(&anim, showFrame);
        lv_anim_set_values(&anim, 0, w.frames);
        lv_anim_set_duration(&anim, uint32_t(w.frames) * w.frameMs);
        if (w.loop) {
            lv_anim_set_repeat_count(&anim, LV_ANIM_REPEAT_INFINITE);
        }
        lv_anim_start(&anim);
    }
    return o;
}

lv_obj_t* createRect(lv_obj_t* parent, const SlideLayout&, const SlideWidget& w, SlideContext&) {
    lv_obj_t* o = inert(parent);
    pad(o, w.padding);
    lv_obj_set_clickable(o, w.clickable);
    lv_obj_set_style_bg_color(o, lv_color_hex(w.color), 0);
    lv_obj_set_style_bg_opa(o, w.opacity, 0);
    lv_obj_set_style_radius(o, w.radius, 0);
    lv_obj_set_style_border_width(o, w.borderWidth, 0);
    lv_obj_set_style_border_color(o, lv_color_hex(w.borderColor), 0);
    if (w.borderSide != LV_BORDER_SIDE_FULL) {
        lv_obj_set_style_border_side(o, w.borderSide, 0);
    }
    if (w.gradient != SlideWidget::NO_GRADIENT) {
        lv_obj_set_style_bg_grad_color(o, lv_color_hex(w.gradient), 0);
        lv_obj_set_style_bg_grad_dir(o, LV_GRAD_DIR_VER, 0);
    }
    glow(o, w);
    return o;
}

/// Gets the cue of a stack or a list that scrolls.
controls::ScrollCue cueOf(const SlideWidget& w) {
    return w.scrolls == WidgetScroll::BAR ? controls::ScrollCue::BAR : controls::ScrollCue::ARROWS;
}

/// Gets whether a stack scrolls.
bool stackScrolls(const SlideWidget& w) {
    return w.kind == WidgetKind::STACK &&
           (w.scrolls == WidgetScroll::ARROWS || w.scrolls == WidgetScroll::BAR);
}

lv_obj_t* createStack(lv_obj_t* parent, const SlideLayout&, const SlideWidget& w, SlideContext&) {
    lv_obj_t* o = inert(parent);
    lineUp(o, w);
    // A stack of a fixed height scrolls at once. One that grows with its widgets scrolls once
    // the build has ended and its holder would leave the screen.
    if (o != nullptr && stackScrolls(w) && w.height != LV_SIZE_CONTENT) {
        controls::scrolls(o, cueOf(w));
    }
    return o;
}

lv_obj_t* createPlaque(lv_obj_t* parent, const SlideLayout&, const SlideWidget& w, SlideContext&) {
    lv_obj_t* o = controls::plaque(parent, w.width, w.height);
    lineUp(o, w);
    return o;
}

lv_obj_t* createButton(lv_obj_t* parent, const SlideLayout&, const SlideWidget& w, SlideContext&) {
    lv_obj_t* o = controls::button(parent, w.plaque, w.text, w.width);
    if (w.recolor) {
        lv_label_set_recolor(controls::buttonLabel(o), true);
    }
    return o;
}

lv_obj_t* createCard(lv_obj_t* parent, const SlideLayout&, const SlideWidget& w, SlideContext&) {
    return controls::card(parent, w.tone, w.text[0] != '\0' ? w.text : nullptr, w.width, w.height);
}

lv_obj_t* createBulb(lv_obj_t* parent, const SlideLayout&, const SlideWidget& w, SlideContext&) {
    return controls::bulb(parent, w.light);
}

lv_obj_t* createSunburst(lv_obj_t* parent, const SlideLayout&, const SlideWidget& w,
                         SlideContext&) {
    return controls::rays(parent, w.dim);
}

lv_obj_t* createBackdrop(lv_obj_t* parent, const SlideLayout&, const SlideWidget& w,
                         SlideContext&) {
    return controls::backdrop(parent, w.shade);
}

lv_obj_t* createHeader(lv_obj_t* parent, const SlideLayout&, const SlideWidget& w, SlideContext&) {
    lv_obj_t* o = controls::header(parent, w.text, w.centered);
    if (w.color != controls::color::CREAM) {
        lv_obj_set_style_text_color(controls::headerTitle(o), lv_color_hex(w.color), 0);
    }
    return o;
}

lv_obj_t* createHeaderButton(lv_obj_t* parent, const SlideLayout&, const SlideWidget& w,
                             SlideContext&) {
    char t[SYMBOL_TEXT_BYTES];
    symbolText(t, w);
    // A header's widgets stand in its band, whose parent is the header.
    lv_obj_t* o = controls::headerButton(lv_obj_get_parent(parent), !w.right, t);
    lv_obj_set_style_text_color(controls::buttonLabel(o), lv_color_hex(w.color), 0);
    lv_obj_set_style_text_font(controls::buttonLabel(o), w.font, 0);
    return o;
}

lv_obj_t* createTile(lv_obj_t* parent, const SlideLayout&, const SlideWidget& w, SlideContext&) {
    return controls::tile(parent, w.tone, w.width, w.height);
}

lv_obj_t* createScrollList(lv_obj_t* parent, const SlideLayout&, const SlideWidget& w,
                           SlideContext&) {
    return controls::scrollList(parent, w.y, w.height, cueOf(w));
}

lv_obj_t* createRow(lv_obj_t* parent, const SlideLayout&, const SlideWidget& w, SlideContext&) {
    lv_obj_t* o = controls::row(parent, w.text, w.detail, w.width,
                                w.height == LV_SIZE_CONTENT ? controls::TARGET_PX : w.height,
                                w.icon ? w.symbol : nullptr, w.iconColor);
    if (w.color != controls::color::MUTED) {
        controls::setDetail(o, w.detail, w.color);
    }
    return o;
}

lv_obj_t* createToggle(lv_obj_t* parent, const SlideLayout&, const SlideWidget& w, SlideContext&) {
    return controls::toggle(parent, w.text, w.on, w.width);
}

lv_obj_t* createLevel(lv_obj_t* parent, const SlideLayout&, const SlideWidget& w, SlideContext&) {
    return controls::level(parent, w.text, w.fill, w.value, w.width);
}

lv_obj_t* createProgress(lv_obj_t* parent, const SlideLayout&, const SlideWidget& w,
                         SlideContext&) {
    lv_obj_t* o = controls::progress(parent, w.width);
    lv_bar_set_value(o, w.value, LV_ANIM_OFF);
    return o;
}

lv_obj_t* createPager(lv_obj_t* parent, const SlideLayout&, const SlideWidget& w, SlideContext&) {
    return controls::pager(parent, w.pages, uint8_t(w.value));
}

lv_obj_t* createTouchMark(lv_obj_t* parent, const SlideLayout&, const SlideWidget&, SlideContext&) {
    return controls::touchMark(parent);
}

lv_obj_t* createKey(lv_obj_t* parent, const SlideLayout&, const SlideWidget& w, SlideContext&) {
    return controls::key(parent, w.text, w.width, w.lit);
}

lv_obj_t* createScoreLine(lv_obj_t* parent, const SlideLayout&, const SlideWidget& w,
                          SlideContext&) {
    return controls::scoreLine(parent, w.width, w.lit, w.dark);
}

lv_obj_t* createCurtain(lv_obj_t* parent, const SlideLayout&, const SlideWidget& w, SlideContext&) {
    lv_obj_t* o = controls::curtain(parent, w.width);
    glow(o, w);
    return o;
}

lv_obj_t* createValance(lv_obj_t* parent, const SlideLayout&, const SlideWidget&, SlideContext&) {
    return controls::valance(parent);
}

lv_obj_t* createLettering(lv_obj_t* parent, const SlideLayout&, const SlideWidget& w,
                          SlideContext&) {
    return controls::lettering(parent, w.text, w.font, w.outline);
}

lv_obj_t* createTag(lv_obj_t* parent, const SlideLayout&, const SlideWidget& w, SlideContext&) {
    lv_obj_t* o = controls::tag(parent, w.text, w.font, w.padding.left);
    pad(o, w.padding);
    return o;
}

lv_obj_t* createCompass(lv_obj_t* parent, const SlideLayout&, const SlideWidget& w, SlideContext&) {
    lv_obj_t* o = controls::compass(parent, w.width);
    controls::setCompass(o, w.value);
    return o;
}

/// How a slide builds one kind of widget.
struct Build {
    lv_obj_t* (*create)(lv_obj_t* parent, const SlideLayout& layout, const SlideWidget& w,
                        SlideContext& context);
    WidgetKind kind;
    // The control sizes itself from its parameters, so place() leaves the widget's width and
    // height aside.
    bool sized;
};

/// The builds, in the order of WidgetKind.
constexpr Build BUILDS[] = {
    {createLabel, WidgetKind::LABEL, false},
    {createImage, WidgetKind::IMAGE, false},
    {createBare, WidgetKind::VIDEO, false},
    {createAnimation, WidgetKind::ANIMATION, false},
    {createRect, WidgetKind::RECT, false},
    {createStack, WidgetKind::STACK, false},
    {createButton, WidgetKind::BUTTON, true},
    {createCard, WidgetKind::CARD, true},
    {createBulb, WidgetKind::BULB, true},
    {createSunburst, WidgetKind::SUNBURST_BACKGROUND, true},
    {createBackdrop, WidgetKind::BACKDROP, true},
    {createHeader, WidgetKind::HEADER, true},
    {createHeaderButton, WidgetKind::HEADER_BUTTON, true},
    {createTile, WidgetKind::TILE, false},
    {createPlaque, WidgetKind::PLAQUE, false},
    {createScrollList, WidgetKind::SCROLL_LIST, true},
    {createRow, WidgetKind::ROW, true},
    {createToggle, WidgetKind::TOGGLE, true},
    {createLevel, WidgetKind::LEVEL, true},
    {createProgress, WidgetKind::PROGRESS, true},
    {createPager, WidgetKind::PAGER, true},
    {createTouchMark, WidgetKind::TOUCH_MARK, true},
    {createKey, WidgetKind::KEY, true},
    {createScoreLine, WidgetKind::SCORE_LINE, true},
    {createCurtain, WidgetKind::CURTAIN, true},
    {createValance, WidgetKind::VALANCE, true},
    {createLettering, WidgetKind::LETTERING, true},
    {createTag, WidgetKind::TAG, false},
    {createCompass, WidgetKind::COMPASS, true},
    {createStack, WidgetKind::PLAYERS, false},
};

/// Gets whether BUILDS holds a row for every kind of widget, at the kind's place.
constexpr bool everyKindBuilds() {
    if (sizeof BUILDS / sizeof BUILDS[0] != WIDGET_KINDS) {
        return false;
    }
    for (uint8_t k = 0; k < WIDGET_KINDS; ++k) {
        if (BUILDS[k].kind != WidgetKind(k) || BUILDS[k].create == nullptr) {
            return false;
        }
    }
    return true;
}
static_assert(everyKindBuilds(), "a build for each kind of widget, in the order of WidgetKind");
}   // namespace

void Slide::place(lv_obj_t* o, const SlideWidget& w) {
    const bool sized = BUILDS[uint8_t(w.kind)].sized;
    if (!sized) {
        lv_obj_set_size(o, w.width, w.height);
    } else if (w.kind == WidgetKind::BULB && w.width != LV_SIZE_CONTENT) {
        // A bulb given a width is a round one of that size.
        lv_obj_set_size(o, w.width, w.width);
    } else if ((w.kind == WidgetKind::BUTTON || w.kind == WidgetKind::KEY) &&
               w.height != LV_SIZE_CONTENT) {
        lv_obj_set_height(o, w.height);
    }
    lv_obj_t* parent = lv_obj_get_parent(o);
    const uint32_t layout =
        w.floating ? uint32_t(LV_LAYOUT_NONE) : lv_obj_get_style_layout(parent, LV_PART_MAIN);
    const Spacing& m = w.margin;
    if (layout == LV_LAYOUT_GRID) {
        cell(o, w);
    } else if (w.hAlign == WidgetAlign::STRETCH && !sized) {
        lv_obj_set_width(o, layout == LV_LAYOUT_NONE ? stretched(parent, m.left, m.right, true)
                                                     : lv_pct(controls::WHOLE_PERCENT));
    }
    if (layout != LV_LAYOUT_GRID && w.vAlign == WidgetAlign::STRETCH && !sized) {
        lv_obj_set_height(o, layout == LV_LAYOUT_NONE ? stretched(parent, m.top, m.bottom, false)
                                                      : lv_pct(controls::WHOLE_PERCENT));
    }
    if (layout != LV_LAYOUT_NONE) {
        // A stack and a grid keep the margins as room around the widget.
        margins(o, m);
    }
    // A layout places its widgets itself and leaves their place aside.
    const int32_t dx = offsetOf(w.hAlign, m.left, m.right, w.x);
    const int32_t dy = offsetOf(w.vAlign, m.top, m.bottom, w.y);
    const bool corner = (w.hAlign == WidgetAlign::START || w.hAlign == WidgetAlign::STRETCH) &&
                        (w.vAlign == WidgetAlign::START || w.vAlign == WidgetAlign::STRETCH);
    if (!corner) {
        lv_obj_align(o, alignOf(w.hAlign, w.vAlign), dx, dy);
    } else if (dx != 0 || dy != 0) {
        lv_obj_set_pos(o, dx, dy);
    }
    if (w.grow != 0) {
        lv_obj_set_flex_grow(o, w.grow);
    }
    if (w.overflowVisible) {
        lv_obj_set_overflow_visible(o, true);
    }
    if (w.floating) {
        lv_obj_set_ignore_layout(o, true);
    }
    if (w.hidden) {
        lv_obj_set_hidden(o, true);
    }
}

void Slide::fitScrolls(lv_obj_t* root) {
    if (built == nullptr || objects == nullptr || root == nullptr) {
        return;
    }
    const SlideLayout& all = *built;
    for (uint16_t i = 0; i < places; ++i) {
        const SlideWidget& w = all[i];
        lv_obj_t* stack = objects[i];
        if (stack == nullptr || !stackScrolls(w) || w.height != LV_SIZE_CONTENT ||
            w.repeat[0] != '\0') {
            continue;
        }
        // The outermost widget around the stack that grows with its content keeps a gap to the
        // screen's top and foot, so the stack gives up the excess and scrolls.
        lv_obj_update_layout(root);
        lv_obj_t* holder = stack;
        for (lv_obj_t* a = lv_obj_get_parent(stack); a != nullptr && a != root;
             a = lv_obj_get_parent(a)) {
            if (lv_obj_get_style_height(a, LV_PART_MAIN) == LV_SIZE_CONTENT) {
                holder = a;
            }
        }
        const int32_t excess =
            lv_obj_get_height(holder) + controls::GAP_PX * controls::HALF - lv_obj_get_height(root);
        if (excess <= 0) {
            continue;
        }
        lv_obj_set_height(stack, lv_obj_get_height(stack) - excess);
        controls::scrolls(stack, cueOf(w));
        lv_obj_update_layout(root);
    }
}

lv_obj_t* Slide::create(lv_obj_t* parent, const SlideLayout& layout, const SlideWidget& w,
                        SlideContext& context) {
    lv_obj_t* o = BUILDS[uint8_t(w.kind)].create(parent, layout, w, context);
    place(o, w);
    if (w.kind == WidgetKind::VIDEO) {
        // The video takes the viewport's place and size at the start, so the layout settles first.
        lv_obj_update_layout(o);
        context.video(o, w.text, w.loop);
    }
    if (w.animate.property != AnimatedProperty::NONE) {
        animate(o, w.animate);
    }
    return o;
}

lv_obj_t* Slide::buildWidget(lv_obj_t* parent, uint16_t owner, uint16_t i, uint16_t end,
                             const SlideWidget& w, const SlideLayout& layout,
                             SlideContext& context) {
    // An item of a list may skip what the item before it built.
    for (uint16_t k = i; k < end; ++k) {
        objects[k] = nullptr;
    }
    if (w.skip) {
        return nullptr;
    }
    if (w.kind == WidgetKind::HEADER_BUTTON &&
        (owner == SlideLayout::NONE || layout[owner].kind != WidgetKind::HEADER)) {
        DEBUG_LOG("Slide: a header button stands outside a header and is left out\n");
        return nullptr;
    }
    lv_obj_t* o = create(parent, layout, w, context);
    objects[i] = o;
    missing += o == nullptr ? 1 : 0;
    if (watcher != nullptr && o != nullptr) {
        watcher(*this, i, o);
    }
    return o;
}

uint16_t Slide::build(lv_obj_t* parent, const SlideLayout& layout, SlideContext& context,
                      SlidePresses* presses) {
    SlideBuild b;
    b.start(*this, parent, layout, context, presses);
    b.step(SlideBuild::WHOLE);
    return b.count();
}

void SlideBuild::start(Slide& slide, lv_obj_t* parent, const SlideLayout& from, SlideContext& with,
                       SlidePresses* pressed) {
    depth = 0;
    built = 0;
    slowestUs = 0;
    target = &slide;
    layout = &from;
    context = &with;
    presses = pressed;
    slide.forget();
    objects = nullptr;
    if (parent == nullptr) {
        DEBUG_LOG("SlideBuild::start: no parent, so nothing is built\n");
        slide.missing = from.size();
        return;
    }
    if (from.size() > 0) {
        objects = static_cast<lv_obj_t**>(lv_malloc_zeroed(from.size() * sizeof(lv_obj_t*)));
        if (objects == nullptr) {
            DEBUG_LOG("SlideBuild::start: LVGL's heap has no room for %u widgets\n",
                      unsigned(from.size()));
            slide.missing = from.size();
            return;
        }
        slide.objects = objects;
        slide.places = from.size();
    }
    slide.built = &from;
    if (Slide::watcher != nullptr) {
        Slide::watcher(slide, SlideLayout::NONE, nullptr);
    }
    // An empty layout has no widget to walk.
    if (objects == nullptr) {
        return;
    }
    // A stack of frames walks the widgets without recursion.
    frames[0] = {parent, SlideLayout::NONE, 0, from.size(), false, 0, 0};
    depth = 1;
}

uint16_t SlideBuild::itemOf(uint8_t d) const {
    for (; d > 0; --d) {
        if (frames[d - 1].repeated) {
            return uint16_t(frames[d - 1].item - 1);
        }
    }
    return 0;
}

bool SlideBuild::step(uint32_t budgetUs) {
    // A slide that forgot its objects, as a mode's slide does when its mode stops, takes none.
    if (depth > 0 && target->objects != objects) {
        DEBUG_LOG("SlideBuild::step: the slide forgot its objects, so the build ends\n");
        depth = 0;
    }
    // The build that ends in this step fits its scrolling stacks once.
    const bool running = depth > 0;
    const uint32_t startedUs = nowUs();
    uint32_t widgetUs = startedUs;
    const SlideLayout& all = *layout;
    while (depth > 0) {
        Frame& f = frames[depth - 1];
        const uint16_t i = f.next;
        lv_obj_t* made = nullptr;
        if (f.repeated) {
            const SlideWidget& original = all[i];
            if (f.item > 0) {
                context->itemBuilt(original.repeat, uint16_t(f.item - 1));
            }
            if (f.item >= f.items) {
                --depth;
                continue;
            }
            ++f.item;
            w = lookOf(all, i, *context, uint16_t(f.item - 1));
            context->adjust(w, uint16_t(f.item - 1));
            made = target->buildWidget(f.parent, f.owner, i, f.to, w, all, *context);
        } else {
            if (i >= f.to) {
                --depth;
                continue;
            }
            const SlideWidget& original = all[i];
            uint16_t end = original.end > i ? original.end : uint16_t(i + 1);
            end = end < f.to ? end : f.to;
            f.next = end;
            // A state's look builds in place of its widget alone.
            if (original.depth >= DEPTH_MAX || original.state[0] != '\0') {
                continue;
            }
            if (original.repeat[0] != '\0') {
                frames[depth++] = {
                    f.parent, f.owner, i, end, true, 0, context->items(original.repeat)};
                continue;
            }
            w = lookOf(all, i, *context, itemOf(depth));
            context->adjust(w, itemOf(depth));
            made = target->buildWidget(f.parent, f.owner, i, end, w, all, *context);
        }
        if (made != nullptr) {
            ++built;
            if (presses != nullptr && w.onPress[0] != '\0') {
                presses->pressable(w, made, itemOf(depth));
            }
            const uint16_t end = f.repeated ? f.to : f.next;
            if (uint16_t(i + 1) < end) {
                // A header's widgets go into its band.
                lv_obj_t* inner = w.kind == WidgetKind::HEADER ? controls::headerBand(made) : made;
                frames[depth++] = {inner, i, uint16_t(i + 1), end, false, 0, 0};
            }
        }
        if (made == nullptr || budgetUs == WHOLE) {
            continue;
        }
        // The slowest widget so far stands for the next, which starts only where it would end
        // inside the budget.
        const uint32_t now = nowUs();
        slowestUs = now - widgetUs > slowestUs ? now - widgetUs : slowestUs;
        widgetUs = now;
        if (depth > 0 && now - startedUs + slowestUs > budgetUs) {
            return false;
        }
    }
    if (running) {
        target->fitScrolls(frames[0].parent);
    }
    return true;
}
