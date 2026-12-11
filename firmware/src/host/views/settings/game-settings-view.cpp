#include "game-settings-view.h"
#include "host/views/view-files.h"
#include <string.h>

namespace {
namespace color = controls::color;
}   // namespace

void GameSettingsView::build(lv_obj_t* parent, const char* name, const Setting* list, uint8_t n,
                             Pressed pressed, void* context) {
    lv_obj_t* root = create(parent, true, pressed, context);
    const SlideLayout* layout = viewFiles().find("game-settings-view");
    if (layout == nullptr) {
        return;
    }
    title = name;
    settings = list;
    count = n < ROWS ? n : ROWS;
    for (lv_obj_t*& row : rows) {
        row = nullptr;
    }
    buildLayout(slide, root, *layout, ACTIONS);
}

void GameSettingsView::show(uint8_t i, const char* value) {
    if (!isOpen() || i >= count || rows[i] == nullptr) {
        return;
    }
    controls::setDetail(rows[i], value, color::MUTED);
}

uint16_t GameSettingsView::items(const char* list) {
    return strcmp(list, "settings") == 0 ? count : 0;
}

void GameSettingsView::adjust(SlideWidget& w, uint16_t item) {
    if (w.is("header")) {
        w.text = title;
    } else if (w.is("setting") && item < count) {
        w.text = settings[item].label;
        w.detail = settings[item].value;
        w.color = color::MUTED;
    }
}

void GameSettingsView::itemBuilt(const char* list, uint16_t item) {
    if (strcmp(list, "settings") == 0 && item < count) {
        rows[item] = slide.object("setting");
    }
}
