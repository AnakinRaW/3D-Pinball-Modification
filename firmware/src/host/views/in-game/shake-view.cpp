#include "shake-view.h"
#include "host/views/view-files.h"

void ShakeView::build(lv_obj_t* parent) {
    lv_obj_t* root = create(parent, true, nullptr, nullptr);
    const SlideLayout* layout = viewFiles().find("shake-view");
    if (layout == nullptr) {
        return;
    }
    keep(slide);
    slide.build(root, *layout, *this);
    Presses::noteMissed(slide, *layout);
}
