#include "status-view.h"
#include "host/views/view-files.h"

namespace {
constexpr uint8_t DOTS = 3;
constexpr lv_opa_t DOT_OPAS[DOTS] = {LV_OPA_COVER, LV_OPA_50, LV_OPA_20};
constexpr uint32_t DOT_STEP_MS = 300;   // a running dot moves on

// The dots run by turning their opacities one place on.
void runDots(lv_timer_t* t) {
    auto* card = static_cast<lv_obj_t*>(lv_timer_get_user_data(t));
    static uint8_t phase = 0;
    phase = uint8_t((phase + 1) % DOTS);
    for (uint8_t i = 0; i < DOTS; ++i) {
        lv_obj_set_style_bg_opa(lv_obj_get_child(card, int32_t(i) + 1),
                                DOT_OPAS[(i + DOTS - phase) % DOTS], 0);
    }
}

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
    // The icon is the card's first child, and the dots follow it from index 1.
    lv_timer_t* t = lv_timer_create(runDots, DOT_STEP_MS, card);
    lv_obj_add_event_cb(card, stopDots, LV_EVENT_DELETE, t);
    setFault(false);
    setWriting(false);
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
