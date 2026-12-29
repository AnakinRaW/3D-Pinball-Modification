#include "balls-view.h"
#include "host/views/view-files.h"
#include <initializer_list>
#include <string.h>

namespace {
/// Shows or hides a widget, which a layout with a mistake may lack.
void showObject(lv_obj_t* object, bool shown) {
    if (object != nullptr) {
        lv_obj_set_hidden(object, !shown);
    }
}

/// Sets a count, which is missing where LVGL's heap had no room for it.
void setCount(lv_subject_t* count, uint8_t balls) {
    if (count != nullptr && lv_subject_get_int(count) != balls) {
        lv_subject_set_int(count, balls);
    }
}
}   // namespace

BallsView::~BallsView() {
    for (lv_subject_t* count : {storedCount, wantedCount}) {
        if (count != nullptr) {
            lv_subject_delete(count);
        }
    }
}

void BallsView::build(lv_obj_t* parent) {
    lv_obj_t* root = create(parent, true, nullptr, nullptr);
    // The subjects stay for the view's life, since a page that still closes may follow them.
    for (lv_subject_t** count : {&storedCount, &wantedCount}) {
        if (*count == nullptr) {
            *count = lv_subject_create(LV_SUBJECT_TYPE_INT);
        }
    }
    setCount(storedCount, 0);
    setCount(wantedCount, 0);
    const SlideLayout* layout = viewFiles().find("balls-view");
    if (layout == nullptr) {
        return;
    }
    keep(slide);
    slide.build(root, *layout, *this);
    Presses::noteMissed(slide, *layout);
}

lv_subject_t* BallsView::value(const char* name) {
    if (strcmp(name, "stored") == 0) {
        return storedCount;
    }
    return strcmp(name, "wanted") == 0 ? wantedCount : nullptr;
}

void BallsView::show(uint8_t stored, uint8_t wanted) {
    if (!isOpen()) {
        return;
    }
    setCount(storedCount, stored);
    setCount(wantedCount, wanted);
    showObject(slide.object("place_two"), wanted > 1);
    showObject(slide.object("ball_one"), stored > 0);
    showObject(slide.object("ball_two"), stored > 1);
}
