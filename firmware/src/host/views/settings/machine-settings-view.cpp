#include "machine-settings-view.h"
#include "host/views/view-files.h"
#include <ctype.h>
#include <stdio.h>
#include <string.h>

void MachineSettingsView::build(lv_obj_t* parent, const State& state, Pressed pressed,
                                void* context) {
    lv_obj_t* root = create(parent, true, pressed, context);
    const SlideLayout* layout = viewFiles().find("machine-settings-view");
    if (layout == nullptr) {
        return;
    }
    shown = state;
    buildLayout(slide, root, *layout, ACTIONS);
}

void MachineSettingsView::adjust(SlideWidget& w, uint16_t) {
    if (w.is("animated")) {
        w.on = shown.animated;
    } else if (w.is("boot_film")) {
        w.on = shown.bootFilm;
    }
}
