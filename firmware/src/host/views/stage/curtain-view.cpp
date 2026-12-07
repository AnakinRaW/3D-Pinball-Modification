#include "curtain-view.h"
#include "host/views/view-files.h"
#include <string.h>

void CurtainView::build(lv_obj_t* parent) {
    lv_obj_t* root = create(parent, false, nullptr, nullptr);
    plaque = where = nullptr;
    const SlideLayout* layout = viewFiles().find("curtain-view");
    if (layout == nullptr) {
        return;
    }
    slide.build(root, *layout, *this);
    plaque = slide.object("plaque");
    where = slide.object("where");
    lv_obj_set_hidden(plaque, true);
    closed = false;
    slide.play("open", true);
    lv_obj_set_hidden(root, true);
}

void CurtainView::close(const char* name, bool at) {
    lv_label_set_text(where, name);
    lv_obj_set_hidden(plaque, false);
    lv_obj_set_hidden(root(), false);
    closed = true;
    slide.play("close", at);
}

void CurtainView::open() {
    lv_obj_set_hidden(plaque, true);
    closed = false;
    slide.play("open", false, opened, this);
}

void CurtainView::opened(void* user) {
    auto* v = static_cast<CurtainView*>(user);
    if (!v->closed && v->root() != nullptr) {
        lv_obj_set_hidden(v->root(), true);
    }
}
