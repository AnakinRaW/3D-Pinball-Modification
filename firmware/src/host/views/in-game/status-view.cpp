#include "status-view.h"
#include "host/views/view-files.h"

namespace {
constexpr lv_opa_t DOT_OPAS[] = {LV_OPA_COVER, LV_OPA_50, LV_OPA_20};
constexpr uint32_t DOT_STEP_MS = 300;   // a running dot moves on

void stopDots(lv_event_t* e) {
    lv_timer_delete(static_cast<lv_timer_t*>(lv_event_get_user_data(e)));
}
}   // namespace

void StatusView::build(lv_obj_t* parent, Pressed pressed, void* context) {
    lv_obj_t* root = create(parent, false, pressed, context);
    status = card = nullptr;
    const SlideLayout* layout = viewFiles().find("status-view");
    if (layout == nullptr) {
        return;
    }
    buildLayout(slide, root, *layout, ACTIONS);
    status = slide.object("status");
    card = slide.object("card");
    dots[0] = slide.object("dot_1");
    dots[1] = slide.object("dot_2");
    dots[2] = slide.object("dot_3");
    phase = 0;
    // The dots run while the view stands, and the timer goes with the view's root. Without a dot,
    // or without room for the timer's end, no timer starts.
    if (dots[0] != nullptr && dots[1] != nullptr && dots[2] != nullptr) {
        lv_timer_t* t = lv_timer_create(runDots, DOT_STEP_MS, this);
        if (t != nullptr && lv_obj_add_event_cb(root, stopDots, LV_EVENT_DELETE, t) == nullptr) {
            lv_timer_delete(t);
        }
    }
    setFault(false);
    setWriting(false);
}

void StatusView::runDots(lv_timer_t* t) {
    static_assert(sizeof DOT_OPAS / sizeof DOT_OPAS[0] == DOTS, "an opacity for each dot");
    auto* v = static_cast<StatusView*>(lv_timer_get_user_data(t));
    v->phase = uint8_t((v->phase + 1) % DOTS);
    for (uint8_t i = 0; i < DOTS; ++i) {
        lv_obj_set_style_bg_opa(v->dots[i], DOT_OPAS[(i + DOTS - v->phase) % DOTS], 0);
    }
}

void StatusView::setFault(bool fault) {
    if (isOpen() && status != nullptr) {
        lv_obj_set_hidden(status, !fault);
    }
}

void StatusView::setWriting(bool writing) {
    if (isOpen() && card != nullptr) {
        lv_obj_set_hidden(card, !writing);
    }
}
