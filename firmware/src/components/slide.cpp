#include "slide.h"
#include "logging/debug-log.h"
#include <stdio.h>
#include <string.h>

namespace {
constexpr size_t BOUND_TEXT_BYTES = 96;   // a decision: a bound label's text, and a value
constexpr size_t SHOWN_BYTES = 2 * BOUND_TEXT_BYTES;   // the text with the value in its braces
constexpr uint8_t DEPTH_MAX = 16;   // a decision: widgets inside widgets, the top included

/// Gets the LVGL alignment of a widget's place.
lv_align_t alignOf(WidgetAlign a) {
    switch (a) {
    case WidgetAlign::CENTER:
        return LV_ALIGN_CENTER;
    case WidgetAlign::TOP_LEFT:
        return LV_ALIGN_TOP_LEFT;
    case WidgetAlign::TOP_MID:
        return LV_ALIGN_TOP_MID;
    case WidgetAlign::TOP_RIGHT:
        return LV_ALIGN_TOP_RIGHT;
    case WidgetAlign::LEFT_MID:
        return LV_ALIGN_LEFT_MID;
    case WidgetAlign::RIGHT_MID:
        return LV_ALIGN_RIGHT_MID;
    case WidgetAlign::BOTTOM_LEFT:
        return LV_ALIGN_BOTTOM_LEFT;
    case WidgetAlign::BOTTOM_MID:
        return LV_ALIGN_BOTTOM_MID;
    case WidgetAlign::BOTTOM_RIGHT:
        return LV_ALIGN_BOTTOM_RIGHT;
    case WidgetAlign::NONE:
        break;
    }
    return LV_ALIGN_DEFAULT;
}

/// Creates an object without LVGL's theme that neither scrolls nor takes the touch.
lv_obj_t* bare(lv_obj_t* parent) {
    lv_obj_t* o = lv_obj_create(parent);
    lv_obj_remove_style_all(o);
    lv_obj_set_scrollable(o, false);
    lv_obj_set_clickable(o, false);
    return o;
}

/// Writes a bound label's text with the value of its subject in place of the braces.
///
/// The label's user data holds the text as the layout gives it.
void showValue(lv_observer_t* observer, lv_subject_t* subject) {
    lv_obj_t* label = static_cast<lv_obj_t*>(lv_observer_get_target(observer));
    const char* text = static_cast<const char*>(lv_observer_get_user_data(observer));
    const char* open = strchr(text, '{');
    const char* close = open != nullptr ? strchr(open, '}') : nullptr;
    if (close == nullptr) {
        return;
    }
    char value[BOUND_TEXT_BYTES];
    if (subject->type == LV_SUBJECT_TYPE_INT) {
        snprintf(value, sizeof value, "%ld", static_cast<long>(lv_subject_get_int(subject)));
    } else if (subject->type == LV_SUBJECT_TYPE_STRING) {
        const char* s = lv_subject_get_string(subject);
        snprintf(value, sizeof value, "%s", s != nullptr ? s : "");
    } else {
        value[0] = '\0';
    }
    char shown[SHOWN_BYTES];
    snprintf(shown, sizeof shown, "%.*s%s%s", static_cast<int>(open - text), text, value,
             close + 1);
    lv_label_set_text(label, shown);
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

void setX(void* var, int32_t v) {
    lv_obj_set_x(static_cast<lv_obj_t*>(var), v);
}
void setY(void* var, int32_t v) {
    lv_obj_set_y(static_cast<lv_obj_t*>(var), v);
}
void setOpacity(void* var, int32_t v) {
    lv_obj_set_style_opa(static_cast<lv_obj_t*>(var), lv_opa_t(v), 0);
}
void setWidth(void* var, int32_t v) {
    lv_obj_set_width(static_cast<lv_obj_t*>(var), v);
}
void setHeight(void* var, int32_t v) {
    lv_obj_set_height(static_cast<lv_obj_t*>(var), v);
}
}   // namespace

SlideLayout::SlideLayout(SlideWidget* widgets, uint16_t count, char* text, size_t textBytes)
    : widgets(widgets), capacity(count), pool(text), poolBytes(textBytes) {}

void SlideLayout::assign(SlideWidget* room, uint16_t count, char* text, size_t textBytes) {
    widgets = room;
    capacity = count;
    pool = text;
    poolBytes = textBytes;
    clear();
}

void SlideLayout::clear() {
    used = 0;
    textUsed = 0;
    frameCount = 0;
}

SlideWidget* SlideLayout::named(const char* name) {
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

const char* SlideLayout::keep(const char* s, size_t length) {
    if (textUsed + length + 1 > poolBytes) {
        DEBUG_LOG("SlideLayout::keep: no room for %u more characters\n", unsigned(length));
        return nullptr;
    }
    char* copy = pool + textUsed;
    memcpy(copy, s, length);
    copy[length] = '\0';
    textUsed += length + 1;
    return copy;
}

bool SlideLayout::addFrame(const char* file) {
    if (frameCount >= FRAMES) {
        DEBUG_LOG("SlideLayout::addFrame: holds %u frames already\n", unsigned(FRAMES));
        return false;
    }
    frameFiles[frameCount++] = file;
    return true;
}

lv_subject_t* SlideContext::value(const char*) {
    return nullptr;
}

lv_obj_t* SlideContext::picture(lv_obj_t*, const char*) {
    return nullptr;
}

void SlideContext::video(lv_obj_t*, const char*, bool) {}

void Slide::forget() {
    built = nullptr;
    for (lv_obj_t*& o : objects) {
        o = nullptr;
    }
}

lv_obj_t* Slide::object(const char* name) const {
    if (built == nullptr) {
        return nullptr;
    }
    const uint16_t i = built->find(name);
    return i == SlideLayout::NONE ? nullptr : object(i);
}

void Slide::bindText(lv_obj_t* label, const char* text, SlideContext& context) {
    const char* open = strchr(text, '{');
    const char* close = open != nullptr ? strchr(open, '}') : nullptr;
    if (close == nullptr) {
        return;
    }
    char name[BOUND_TEXT_BYTES];
    snprintf(name, sizeof name, "%.*s", static_cast<int>(close - open - 1), open + 1);
    lv_subject_t* subject = context.value(name);
    if (subject == nullptr) {
        DEBUG_LOG("Slide: no value is called %s, the label shows its text\n", name);
        return;
    }
    // The observer formats the text at once and again on every change of the value. It ends with
    // the label.
    lv_subject_add_observer_obj(subject, showValue, label, const_cast<char*>(text));
}

void Slide::animate(lv_obj_t* o, const WidgetAnimation& a) {
    lv_anim_t anim;
    lv_anim_init(&anim);
    lv_anim_set_var(&anim, o);
    switch (a.property) {
    case AnimatedProperty::X:
        lv_anim_set_exec_cb(&anim, setX);
        break;
    case AnimatedProperty::Y:
        lv_anim_set_exec_cb(&anim, setY);
        break;
    case AnimatedProperty::OPACITY:
        lv_anim_set_exec_cb(&anim, setOpacity);
        break;
    case AnimatedProperty::WIDTH:
        lv_anim_set_exec_cb(&anim, setWidth);
        break;
    case AnimatedProperty::HEIGHT:
        lv_anim_set_exec_cb(&anim, setHeight);
        break;
    case AnimatedProperty::NONE:
        return;
    }
    lv_anim_set_values(&anim, a.from, a.to);
    lv_anim_set_duration(&anim, a.ms);
    lv_anim_set_delay(&anim, a.delayMs);
    if (a.back) {
        lv_anim_set_reverse_duration(&anim, a.ms);
    }
    if (a.repeat) {
        lv_anim_set_repeat_count(&anim, LV_ANIM_REPEAT_INFINITE);
    }
    // The start shows before the first frame is drawn, also while a delay runs.
    anim.exec_cb(o, a.from);
    lv_anim_start(&anim);
}

void Slide::place(lv_obj_t* o, const SlideWidget& w) {
    // The controls of the host's screens size themselves from their parameters.
    const bool sized = w.kind == WidgetKind::BUTTON || w.kind == WidgetKind::CARD ||
                       w.kind == WidgetKind::BULB || w.kind == WidgetKind::SUNBURST_BACKGROUND ||
                       w.kind == WidgetKind::BACKDROP;
    if (!sized) {
        lv_obj_set_size(o, w.width, w.height);
    }
    if (w.align != WidgetAlign::NONE) {
        lv_obj_align(o, alignOf(w.align), w.x, w.y);
    } else if (w.x != 0 || w.y != 0) {
        lv_obj_set_pos(o, w.x, w.y);
    }
    if (w.marginTop != 0) {
        lv_obj_set_style_margin_top(o, w.marginTop, 0);
    }
    if (w.grow != 0) {
        lv_obj_set_flex_grow(o, w.grow);
    }
    if (w.overflowVisible) {
        lv_obj_set_overflow_visible(o, true);
    }
    if (w.hidden) {
        lv_obj_set_hidden(o, true);
    }
}

lv_obj_t* Slide::create(lv_obj_t* parent, const SlideLayout& layout, const SlideWidget& w,
                        SlideContext& context) {
    lv_obj_t* o = nullptr;
    switch (w.kind) {
    case WidgetKind::LABEL:
        o = controls::label(parent, w.text, w.font, w.color);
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
        bindText(o, w.text, context);
        break;
    case WidgetKind::IMAGE:
        o = context.picture(parent, w.text);
        if (o == nullptr) {
            // An empty place keeps the widgets after it where the file puts them.
            o = bare(parent);
        }
        break;
    case WidgetKind::VIDEO:
        o = bare(parent);
        break;
    case WidgetKind::ANIMATION:
        o = bare(parent);
        for (uint8_t f = 0; f < w.frames; ++f) {
            lv_obj_t* image = context.picture(o, layout.frame(uint16_t(w.firstFrame + f)));
            if (image == nullptr) {
                image = bare(o);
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
        break;
    case WidgetKind::RECT:
        o = bare(parent);
        lv_obj_set_clickable(o, w.clickable);
        lv_obj_set_style_bg_color(o, lv_color_hex(w.color), 0);
        lv_obj_set_style_bg_opa(o, w.opacity, 0);
        lv_obj_set_style_radius(o, w.radius, 0);
        lv_obj_set_style_border_width(o, w.borderWidth, 0);
        lv_obj_set_style_border_color(o, lv_color_hex(w.borderColor), 0);
        break;
    case WidgetKind::STACK:
        o = bare(parent);
        lv_obj_set_flex_flow(o, w.flow);
        lv_obj_set_style_pad_row(o, w.gap, 0);
        lv_obj_set_style_pad_column(o, w.gap, 0);
        lv_obj_set_style_pad_top(o, w.padTop, 0);
        lv_obj_set_style_pad_bottom(o, w.padBottom, 0);
        lv_obj_set_style_pad_left(o, w.padLeft, 0);
        lv_obj_set_style_pad_right(o, w.padRight, 0);
        if (w.mainAlign != LV_FLEX_ALIGN_START || w.crossAlign != LV_FLEX_ALIGN_START) {
            lv_obj_set_flex_align(o, w.mainAlign, w.crossAlign, w.crossAlign);
        }
        break;
    case WidgetKind::BUTTON:
        o = controls::button(parent, w.plaque, w.text, w.width);
        break;
    case WidgetKind::CARD:
        o = controls::card(parent, w.tone, w.text[0] != '\0' ? w.text : nullptr, w.width, w.height);
        break;
    case WidgetKind::BULB:
        o = controls::bulb(parent, w.light);
        break;
    case WidgetKind::SUNBURST_BACKGROUND:
        o = controls::rays(parent, w.dim);
        break;
    case WidgetKind::BACKDROP:
        o = controls::backdrop(parent, w.shade);
        break;
    }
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

uint16_t Slide::build(lv_obj_t* parent, const SlideLayout& layout, SlideContext& context) {
    forget();
    built = &layout;
    lv_obj_t* parents[DEPTH_MAX + 1] = {parent};
    uint16_t count = 0;
    uint16_t i = 0;
    while (i < layout.size() && i < WIDGETS) {
        const SlideWidget& w = layout[i];
        if (w.skip || w.depth >= DEPTH_MAX) {
            i = w.end > i ? w.end : uint16_t(i + 1);
            continue;
        }
        lv_obj_t* o = create(parents[w.depth], layout, w, context);
        objects[i] = o;
        parents[w.depth + 1] = o;
        ++count;
        ++i;
    }
    if (layout.size() > WIDGETS) {
        DEBUG_LOG("Slide::build: leaves out %u widgets past %u\n",
                  unsigned(layout.size() - WIDGETS), unsigned(WIDGETS));
    }
    return count;
}
