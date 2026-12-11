#include "settings-view.h"
#include "host/views/view-files.h"
#include <ctype.h>
#include <stdio.h>
#include <string.h>

namespace {
namespace color = controls::color;
}   // namespace

void SettingsView::build(lv_obj_t* parent, const State& state, Pressed pressed, void* context) {
    lv_obj_t* root = create(parent, true, pressed, context);
    const SlideLayout* layout = viewFiles().find("settings-view");
    if (layout == nullptr) {
        return;
    }
    shown = &state;
    buildLayout(slide, root, *layout, ACTIONS);
}

void SettingsView::adjust(SlideWidget& w, uint16_t) {
    if (w.is("sound_line")) {
        w.text = shown->sound;
    } else if (w.is("lights_line")) {
        w.text = shown->lights;
    } else if (w.is("machine_line")) {
        w.text = shown->machine;
    } else if (w.is("status_line")) {
        // A failed device rims the Status tile in red and writes its line in the fault's color.
        w.text = shown->status;
        w.color = shown->fault ? color::FAULT_TEXT : color::MUTED;
    } else if (w.is("games")) {
        w.detail = shown->games;
    } else if (w.is("status")) {
        w.tone = shown->fault ? controls::Tone::FAULT : controls::Tone::NOTE;
    }
}
