#include "view.h"
#include "components/controls.h"
#include "components/slide-reader.h"
#include "logging/debug-log.h"
#include <stdint.h>

namespace {
constexpr int32_t WHOLE_PERCENT = 100;   // the parent's whole size

/// A control's binding: where its press goes, with what. A free binding has no target.
struct Binding {
    PressTarget* target;
    uint8_t action;
    Presses::Kind kind;
    int32_t value;
};

Binding bindings[Presses::BINDINGS];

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
            b = {&target, action, kind, value};
            const lv_event_code_t code =
                kind == Kind::CLICK ? LV_EVENT_CLICKED : LV_EVENT_VALUE_CHANGED;
            lv_obj_add_event_cb(control, routed, code, &b);
            lv_obj_add_event_cb(control, released, LV_EVENT_DELETE, &b);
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
    return slide.build(parent, layout, context, &binder);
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

void View::score(uint32_t value, char (&out)[SCORE_CHARS]) {
    constexpr uint32_t BASE = 10;
    constexpr uint8_t GROUP = 3;
    char reversed[SCORE_CHARS] = {};
    size_t n = 0;
    uint8_t digits = 0;
    do {
        if (digits == GROUP) {
            reversed[n++] = ',';
            digits = 0;
        }
        reversed[n++] = char('0' + value % BASE);
        value /= BASE;
        ++digits;
    } while (value != 0);
    for (size_t i = 0; i < n; ++i) {
        out[i] = reversed[n - 1 - i];
    }
    out[n] = '\0';
}

void View::close() {
    if (root_ != nullptr) {
        lv_obj_t* r = root_;
        root_ = nullptr;
        lv_obj_delete(r);
    }
}

lv_obj_t* View::create(lv_obj_t* parent, bool page, Pressed pressed, void* context) {
    close();
    pressed_ = pressed;
    context_ = context;
    root_ = lv_obj_create(parent);
    lv_obj_remove_style_all(root_);
    lv_obj_set_size(root_, lv_pct(WHOLE_PERCENT), lv_pct(WHOLE_PERCENT));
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
    }
}
