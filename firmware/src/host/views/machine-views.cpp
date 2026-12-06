#include "machine-views.h"
#include "host/views/host-layouts.h"
#include "logging/debug-log.h"
#include <stdio.h>
#include <string.h>

namespace {
controls::Tone toneOf(controls::Light light) {
    return light == controls::Light::FAILED    ? controls::Tone::FAULT
           : light == controls::Light::WARNING ? controls::Tone::WARNING
                                               : controls::Tone::WORKS;
}
}   // namespace

void WarningLightsView::build(lv_obj_t* parent, const Tile* list, uint8_t n, uint8_t warnings,
                              Pressed pressed, void* context) {
    lv_obj_t* root = create(parent, true, pressed, context);
    const SlideLayout* layout = HostLayouts::find("warning-lights-view");
    if (layout == nullptr) {
        return;
    }
    tiles = list;
    count = n < TILES_MAX ? n : TILES_MAX;
    warningTotal = warnings;
    snprintf(warningCount, sizeof warningCount, "%u", unsigned(warnings));
    buildLayout(slide, root, *layout, ACTIONS);
}

uint16_t WarningLightsView::items(const char* list) {
    return strcmp(list, "tiles") == 0 ? count : 0;
}

void WarningLightsView::adjust(SlideWidget& w, uint16_t item) {
    if (w.is("warnings")) {
        // The header shows the warnings' button only while there are warnings.
        w.skip = warningTotal == 0;
        w.text = warningCount;
        return;
    }
    if (item >= count) {
        return;
    }
    const Tile& t = tiles[item];
    if (w.is("tile")) {
        w.tone = toneOf(t.light);
    } else if (w.is("bulb")) {
        w.light = t.light;
    } else if (w.is("device")) {
        w.text = t.name;
        // A device that needs a look names itself in cream, one that works or is still
        // unconfirmed in the dimmer text.
        w.color = t.light == controls::Light::WORKS || t.light == controls::Light::UNCONFIRMED
                      ? controls::color::DIM_TEXT
                      : controls::color::CREAM;
    }
}

void WarningsView::build(lv_obj_t* parent, const Warning* list, uint8_t n, Pressed pressed,
                         void* context) {
    lv_obj_t* root = create(parent, true, pressed, context);
    const SlideLayout* layout = HostLayouts::find("warnings-view");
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
