#include "toast-view.h"
#include "host/views/view-files.h"

void ToastView::left(void* user) {
    auto* v = static_cast<ToastView*>(user);
    lv_obj_set_hidden(v->toast, true);
}

void ToastView::build(lv_obj_t* parent, Pressed pressed, void* context) {
    create(parent, false, pressed, context);
    toast = nullptr;
}

void ToastView::show(bool failed, const char* title, const char* detail, bool at) {
    if (!isOpen()) {
        return;
    }
    const SlideLayout* layout = viewFiles().find("toast-view");
    if (layout == nullptr) {
        return;
    }
    if (toast != nullptr) {
        lv_anim_delete(toast, nullptr);
        lv_obj_delete(toast);
        toast = nullptr;
    }
    shown = {failed, title, detail};
    buildLayout(slide, root(), *layout, ACTIONS);
    toast = slide.object("toast");
    // Only the toast of a failed device opens the warning lights.
    if (!failed) {
        lv_obj_set_clickable(toast, false);
    }
    // The toast stands where its file places it.
    if (at) {
        return;
    }
    slide.play("drop");
    slide.play(failed ? "leave_failed" : "leave_works", false, left, this);
}

// A failed device's toast is red, one that works again green.
void ToastView::adjust(SlideWidget& w, uint16_t) {
    if (w.is("toast")) {
        w.tone = shown.failed ? controls::Tone::FAULT : controls::Tone::WORKS;
    } else if (w.is("bulb")) {
        w.light = shown.failed ? controls::Light::FAILED : controls::Light::WORKS;
    } else if (w.is("title")) {
        w.text = shown.title;
    } else if (w.is("detail")) {
        w.text = shown.detail;
    }
}

bool ToastView::isShowing() const {
    return isOpen() && toast != nullptr && !lv_obj_is_hidden(toast);
}
