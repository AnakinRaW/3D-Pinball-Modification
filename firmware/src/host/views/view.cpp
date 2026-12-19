#include "view.h"
#include "components/controls.h"
#include "components/flipper-focus.h"
#include "components/slide-reader.h"
#include "host/views/view-files.h"
#include "logging/debug-log.h"
#include "logging/logger.h"
#include <stdint.h>
#include <stdio.h>

namespace {

/// A control's binding: where its press goes, with what. A free binding has no target.
struct Binding {
    PressTarget* target;
    uint8_t action;
    Presses::Kind kind;
    int32_t value;
};

Binding bindings[Presses::BINDINGS];
uint16_t starvedBuilds = 0;   // the builds that missed a widget for lack of room in LVGL's heap

// A press hands its binding to the target. The target may delete the control, which frees the
// binding, so the press reads the binding first.
void routed(lv_event_t* e) {
    const Binding b = *static_cast<const Binding*>(lv_event_get_user_data(e));
    auto* control = static_cast<lv_obj_t*>(lv_event_get_current_target(e));
    int32_t value = b.value;
    if (b.kind == Presses::Kind::SWITCH) {
        value = controls::isOn(control) ? 1 : 0;
    } else if (b.kind == Presses::Kind::LEVEL) {
        value = lv_slider_get_value(control);
    }
    if (b.target != nullptr) {
        b.target->pressed(b.action, value);
    }
}

void released(lv_event_t* e) {
    static_cast<Binding*>(lv_event_get_user_data(e))->target = nullptr;
}

/// Binds the objects of a build's widgets that name an action with on_press.
class Binder final : public SlidePresses {
public:
    Binder(PressTarget& target, const char* const* actions, uint8_t count)
        : target(target), actions(actions), count(count) {}

    void pressable(const SlideWidget& w, lv_obj_t* object, uint16_t item) override {
        const uint8_t action = SlideReader::actionOf(actions, count, w.onPress);
        if (action == count) {
            DEBUG_LOG("Presses::build: on_press %s names no action of the view\n", w.onPress);
            return;
        }
        if (w.kind == WidgetKind::TOGGLE) {
            Presses::bind(object, target, action, 0, Presses::Kind::SWITCH);
        } else if (w.kind == WidgetKind::LEVEL) {
            Presses::bind(controls::levelTrack(object), target, action, 0, Presses::Kind::LEVEL);
        } else {
            lv_obj_set_clickable(object, true);
            Presses::bind(object, target, action, item);
        }
    }

private:
    PressTarget& target;
    const char* const* actions;
    uint8_t count;
};
}   // namespace

bool Presses::bind(lv_obj_t* control, PressTarget& target, uint8_t action, int32_t value,
                   Kind kind) {
    for (Binding& b : bindings) {
        if (b.target == nullptr) {
            // The binding is taken once both callbacks stand, so the control's deletion always
            // frees it. Where LVGL's heap has no room for one, the control stays unbound.
            if (lv_obj_add_event_cb(control, released, LV_EVENT_DELETE, &b) == nullptr) {
                DEBUG_LOG("Presses::bind: no room in LVGL's heap, action %u stays unbound\n",
                          unsigned(action));
                return false;
            }
            const lv_event_code_t code =
                kind == Kind::CLICK ? LV_EVENT_CLICKED : LV_EVENT_VALUE_CHANGED;
            if (lv_obj_add_event_cb(control, routed, code, &b) == nullptr) {
                lv_obj_remove_event_cb_with_user_data(control, released, &b);
                DEBUG_LOG("Presses::bind: no room in LVGL's heap, action %u stays unbound\n",
                          unsigned(action));
                return false;
            }
            b = {&target, action, kind, value};
            // A slider moves by its minus and plus, which the flipper buttons reach instead.
            if (kind != Kind::LEVEL) {
                FlipperFocus::offer(control);
            }
            return true;
        }
    }
    DEBUG_LOG("Presses::bind: all %u bindings stand, action %u stays unbound\n", unsigned(BINDINGS),
              unsigned(action));
    return false;
}

uint16_t Presses::build(Slide& slide, lv_obj_t* parent, const SlideLayout& layout,
                        SlideContext& context, PressTarget& target, const char* const* actions,
                        uint8_t actionCount) {
    Binder binder(target, actions, actionCount);
    const uint16_t built = slide.build(parent, layout, context, &binder);
    noteMissed(slide, layout);
#if defined(DEBUG)
    // The heap after every build, so a walk through the pages measures its margin.
    lv_mem_monitor_t heap;
    lv_mem_monitor(&heap);
    DEBUG_LOG("host: a build of %u widgets leaves LVGL's heap with %lu bytes free, %lu in the "
              "largest block, %u %% fragmented, and %lu bytes used at most\n",
              unsigned(built), static_cast<unsigned long>(heap.free_size),
              static_cast<unsigned long>(heap.free_biggest_size), unsigned(heap.frag_pct),
              static_cast<unsigned long>(heap.max_used));
#endif
    return built;
}

void Presses::noteMissed(const Slide& slide, const SlideLayout& layout) {
    if (slide.missed() == 0) {
        return;
    }
    lv_mem_monitor_t heap;
    lv_mem_monitor(&heap);
    logWarning("host",
               "LVGL's heap had no room for %u of %u widgets: %lu bytes free, %lu in the largest "
               "block",
               unsigned(slide.missed()), unsigned(layout.size()),
               static_cast<unsigned long>(heap.free_size),
               static_cast<unsigned long>(heap.free_biggest_size));
    ++starvedBuilds;
}

uint16_t Presses::starved() {
    return starvedBuilds;
}

uint8_t Presses::used() {
    uint8_t n = 0;
    for (const Binding& b : bindings) {
        if (b.target != nullptr) {
            ++n;
        }
    }
    return n;
}

const char* View::placeName(uint8_t place) {
    static const char* const NAMES[] = {"", "1ST", "2ND", "3RD", "4TH", "5TH"};
    return place < sizeof(NAMES) / sizeof(NAMES[0]) ? NAMES[place] : "";
}

void View::score(int64_t score, char (&out)[SCORE_CHARS]) {
    writeScore(score, out);
}

void View::entry(int64_t value, bool time, char (&out)[SCORE_CHARS]) {
    if (!time) {
        writeScore(value, out);
        return;
    }
    char clock[CLOCK_TEXT_CHARS];
    const int64_t longest = UINT32_MAX;
    writeClockTime(uint32_t(value < 0 ? 0 : (value > longest ? longest : value)), clock);
    snprintf(out, sizeof out, "%s", clock);
}

View::~View() {
    // The slides are members of the class built on this one and have gone before it.
    for (Slide*& s : slides_) {
        s = nullptr;
    }
    close();
}

void View::close() {
    if (root_ != nullptr) {
        lv_obj_t* r = root_;
        root_ = nullptr;
        forgetSlides();
        lv_obj_delete(r);
    }
}

void View::keep(Slide& slide) {
    for (Slide*& s : slides_) {
        if (s == &slide) {
            return;
        }
    }
    for (Slide*& s : slides_) {
        if (s == nullptr) {
            s = &slide;
            return;
        }
    }
    DEBUG_LOG("View::keep: all %u slides kept, one more keeps its objects\n", unsigned(SLIDES));
}

void View::forgetSlides() {
    for (Slide* s : slides_) {
        if (s != nullptr) {
            s->forget();
        }
    }
}

lv_obj_t* View::create(lv_obj_t* parent, bool page, Pressed pressed, void* context) {
    close();
    pressed_ = pressed;
    context_ = context;
    root_ = controls::inside(parent, lv_obj_create);
    lv_obj_remove_style_all(root_);
    lv_obj_set_size(root_, lv_pct(controls::WHOLE_PERCENT), lv_pct(controls::WHOLE_PERCENT));
    lv_obj_set_scrollable(root_, false);
    lv_obj_set_clickable(root_, page);
    // A parent deleted with the view inside it leaves the view closed.
    lv_obj_add_event_cb(root_, deleted, LV_EVENT_DELETE, this);
    return root_;
}

void View::bind(lv_obj_t* control, uint8_t action, int32_t value) {
    Presses::bind(control, *this, action, value);
}

void View::bindValue(lv_obj_t* track, uint8_t action) {
    Presses::bind(track, *this, action, 0, Presses::Kind::LEVEL);
}

void View::pressed(uint8_t action, int32_t value) {
    report(action, value);
}

void View::report(uint8_t action, int32_t value) const {
    if (pressed_ != nullptr) {
        pressed_(action, value, context_);
    }
}

void View::deleted(lv_event_t* e) {
    auto* view = static_cast<View*>(lv_event_get_user_data(e));
    if (lv_event_get_current_target(e) == view->root_) {
        view->root_ = nullptr;
        view->forgetSlides();
    }
}

const SlideLayout* View::contentOf(const char* layout, const char* widget) {
    const SlideLayout* view = viewFiles().find(layout);
    const SlideWidget* w = view != nullptr ? view->named(widget) : nullptr;
    if (w == nullptr || *w->content == '\0') {
        DEBUG_LOG("View::contentOf: %s names no file inside %s\n", layout, widget);
        return nullptr;
    }
    return viewFiles().find(w->content);
}
