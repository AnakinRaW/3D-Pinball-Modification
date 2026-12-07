#include "warnings-view.h"
#include "host/views/view-files.h"
#include "logging/debug-log.h"
#include <stdio.h>
#include <string.h>

void WarningsView::build(lv_obj_t* parent, const Warning* list, uint8_t n, Pressed pressed,
                         void* context) {
    lv_obj_t* root = create(parent, true, pressed, context);
    const SlideLayout* layout = viewFiles().find("warnings-view");
    if (layout == nullptr) {
        return;
    }
    warnings = list;
    count = n;
    snprintf(total, sizeof total, "%u", unsigned(n));
    buildLayout(slide, root, *layout, ACTIONS);
}

uint16_t WarningsView::items(const char* list) {
    return strcmp(list, "warnings") == 0 ? count : 0;
}

void WarningsView::adjust(SlideWidget& w, uint16_t item) {
    if (w.is("count")) {
        w.text = total;
        return;
    }
    if (item >= count) {
        return;
    }
    const Warning& warning = warnings[item];
    if (w.is("source")) {
        w.text = warning.source;
    } else if (w.is("text")) {
        w.text = warning.text;
    } else if (w.is("times")) {
        // A warning that came once shows no count.
        snprintf(times, sizeof times, "\xC3\x97%u", unsigned(warning.count));
        w.text = times;
        w.skip = warning.count <= 1;
    }
}
