#include "warning-lights-view.h"
#include "host/views/view-files.h"
#include "logging/debug-log.h"
#include <stdio.h>
#include <string.h>

namespace {
controls::Tone toneOf(controls::Light light) {
    return light == controls::Light::FAILED    ? controls::Tone::FAULT
           : light == controls::Light::WARNING ? controls::Tone::WARNING
                                               : controls::Tone::WORKS;
}

/// Lights a bulb of the store or puts it out, where it does not show that yet
void showBall(lv_obj_t* bulb, bool ball, bool& lit) {
    if (bulb != nullptr && ball != lit) {
        controls::setLight(bulb, ball ? controls::Light::LIT : controls::Light::UNLIT);
        lit = ball;
    }
}
}   // namespace

void WarningLightsView::build(lv_obj_t* parent, const Tile* list, uint8_t n, uint8_t warnings,
                              Pressed pressed, void* context) {
    lv_obj_t* root = create(parent, true, pressed, context);
    const SlideLayout* layout = viewFiles().find("warning-lights-view");
    if (layout == nullptr) {
        return;
    }
    tiles = list;
    count = n < TILES_MAX ? n : TILES_MAX;
    warningTotal = warnings;
    frontLit = false;
    backLit = false;
    snprintf(warningCount, sizeof warningCount, "%u", unsigned(warnings));
    buildLayout(slide, root, *layout, ACTIONS);
}

void WarningLightsView::showStore(bool front, bool back) {
    if (isOpen()) {
        showBall(slide.object("front_ball"), front, frontLit);
        showBall(slide.object("back_ball"), back, backLit);
    }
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
        // A device that needs a look names itself in cream, every other in the dimmer text.
        w.color =
            t.light == controls::Light::FAILED ? controls::color::CREAM : controls::color::DIM_TEXT;
    }
}
