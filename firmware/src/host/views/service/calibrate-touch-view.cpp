#include "calibrate-touch-view.h"
#include "host/views/view-files.h"
#include <ctype.h>
#include <stdio.h>
#include <string.h>

namespace {
constexpr int32_t MARK_PX = controls::MARK_INSET_PX * controls::HALF;   // the mark's crosshair
}   // namespace

void CalibrateTouchView::build(lv_obj_t* parent, Pressed pressed, void* context) {
    lv_obj_t* root = create(parent, true, pressed, context);
    cross = pages = nullptr;
    const SlideLayout* layout = viewFiles().find("calibrate-touch-view");
    if (layout == nullptr) {
        return;
    }
    buildLayout(slide, root, *layout, ACTIONS);
    cross = slide.object("mark");
    pages = slide.object("pages");
    setMark(0);
}

void CalibrateTouchView::setMark(uint8_t mark) {
    if (!isOpen() || cross == nullptr || mark >= MARKS) {
        return;
    }
    // The mark's center lies MARK_PX / 2 in from the corner's two edges.
    const bool right = mark == 1 || mark == controls::HALF;
    const bool bottom = mark >= controls::HALF;
    lv_obj_set_pos(cross, right ? controls::SCREEN_WIDTH_PX - MARK_PX - 1 : 0,
                   bottom ? controls::SCREEN_HEIGHT_PX - MARK_PX - 1 : 0);
    controls::setPage(pages, mark);
    setHeld(false);
}

void CalibrateTouchView::setHeld(bool held) {
    if (isOpen() && cross != nullptr) {
        controls::holdTouchMark(cross, held);
    }
}
