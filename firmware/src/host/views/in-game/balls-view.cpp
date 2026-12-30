#include "balls-view.h"
#include "components/flipper-focus.h"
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

void BallsView::build(lv_obj_t* parent, Pressed pressed, void* context) {
    lv_obj_t* root = create(parent, true, pressed, context);
    clickedOnce = false;
    paused = false;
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
    lv_obj_add_event_cb(root, clicked, LV_EVENT_SHORT_CLICKED, this);
    // The flipper buttons press a control and no page, so the line that names the gestures takes
    // their press and hands it on to the page, together with every tap on it.
    lv_obj_t* line = slide.object("confirm");
    if (line != nullptr) {
        lv_obj_set_clickable(line, true);
        lv_obj_set_event_bubble(line, true);
        FlipperFocus::offer(line, true);
    }
}

void BallsView::pause(bool pausing) {
    if (!isOpen() || pausing == paused) {
        return;
    }
    paused = pausing;
    clickedOnce = false;
    lv_obj_t* line = slide.object("confirm");
    if (paused) {
        FlipperFocus::withdraw(line);
    } else if (line != nullptr) {
        FlipperFocus::offer(line, true);
    }
}

void BallsView::clicked(lv_event_t* e) {
    BallsView* self = static_cast<BallsView*>(lv_event_get_user_data(e));
    if (self->paused) {
        return;
    }
    const bool second = self->clickedOnce && lv_tick_elaps(self->clickMs) <= TWICE_MS;
    self->clickMs = lv_tick_get();
    self->clickedOnce = !second;
    if (second) {
        self->report(CONFIRM, 0);
    }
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
