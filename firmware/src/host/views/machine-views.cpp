#include "machine-views.h"
#include "host/views/host-layouts.h"
#include "logging/debug-log.h"
#include <stdio.h>
#include <string.h>

namespace {
constexpr size_t COUNT_CHARS = 12;   // a count of warnings and its end

controls::Tone toneOf(controls::Light light) {
    return light == controls::Light::FAILED    ? controls::Tone::FAULT
           : light == controls::Light::WARNING ? controls::Tone::WARNING
                                               : controls::Tone::WORKS;
}
}   // namespace

bool WarningLightsView::Tiles::entry(const char* list, uint16_t i) {
    if (strcmp(list, "tiles") != 0 || i >= count || i >= TILES_MAX) {
        return false;
    }
    const Tile& t = tiles[i];
    tile->tone = toneOf(t.light);
    bulb->light = t.light;
    device->text = t.name;
    // A device that needs a look names itself in cream, one that works or is still unconfirmed
    // in the dimmer text.
    device->color = t.light == controls::Light::WORKS || t.light == controls::Light::UNCONFIRMED
                        ? controls::color::DIM_TEXT
                        : controls::color::CREAM;
    return true;
}

void WarningLightsView::build(lv_obj_t* parent, const Tile* tiles, uint8_t count, uint8_t warnings,
                              Pressed pressed, void* context) {
    lv_obj_t* root = create(parent, true, pressed, context);
    SlideLayout* layout = HostLayouts::find("warning-lights-view");
    if (layout == nullptr) {
        return;
    }
    SlideWidget* button = layout->named("warnings");
    fill.tiles = tiles;
    fill.count = count;
    fill.tile = layout->named("tile");
    fill.bulb = layout->named("bulb");
    fill.device = layout->named("device");
    char text[COUNT_CHARS];
    snprintf(text, sizeof text, "%u", unsigned(warnings));
    button->skip = warnings == 0;
    button->text = text;
    buildLayout(slide, root, *layout, fill, ACTIONS);
    // The layout keeps no text of this call.
    button->text = "";
}

bool WarningsView::Entries::entry(const char* list, uint16_t i) {
    if (strcmp(list, "warnings") != 0 || i >= count) {
        return false;
    }
    const Warning& w = warnings[i];
    source->text = w.source;
    text->text = w.text;
    snprintf(timesText, sizeof timesText, "\xC3\x97%u", unsigned(w.count));
    times->text = timesText;
    times->skip = w.count <= 1;
    return true;
}

void WarningsView::build(lv_obj_t* parent, const Warning* warnings, uint8_t count, Pressed pressed,
                         void* context) {
    lv_obj_t* root = create(parent, true, pressed, context);
    SlideLayout* layout = HostLayouts::find("warnings-view");
    if (layout == nullptr) {
        return;
    }
    SlideWidget* total = layout->named("count");
    fill.warnings = warnings;
    fill.count = count;
    fill.source = layout->named("source");
    fill.times = layout->named("times");
    fill.text = layout->named("text");
    char n[COUNT_CHARS];
    snprintf(n, sizeof n, "%u", unsigned(count));
    total->text = n;
    buildLayout(slide, root, *layout, fill, ACTIONS);
    // The layout keeps no text of this call.
    total->text = "";
    fill.source->text = "";
    fill.text->text = "";
    fill.times->text = "";
}
