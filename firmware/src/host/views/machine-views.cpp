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

void WarningLightsView::Tiles::entryBuilt(const char*, uint16_t i) {
    view->bind(view->slide.object("tile"), TILE, i);
}

void WarningLightsView::build(lv_obj_t* parent, const Tile* tiles, uint8_t count, uint8_t warnings,
                              Pressed pressed, void* context) {
    lv_obj_t* root = create(parent, true, pressed, context);
    SlideLayout* layout = HostLayouts::find("warning-lights-view");
    SlideWidget* back = layout != nullptr ? layout->named("back") : nullptr;
    SlideWidget* button = layout != nullptr ? layout->named("warnings") : nullptr;
    fill.view = this;
    fill.tiles = tiles;
    fill.count = count;
    fill.tile = layout != nullptr ? layout->named("tile") : nullptr;
    fill.bulb = layout != nullptr ? layout->named("bulb") : nullptr;
    fill.device = layout != nullptr ? layout->named("device") : nullptr;
    if (back == nullptr || button == nullptr || fill.tile == nullptr || fill.bulb == nullptr ||
        fill.device == nullptr) {
        DEBUG_LOG("WarningLightsView: the layout lacks a widget the view fills\n");
        return;
    }
    char text[COUNT_CHARS];
    snprintf(text, sizeof text, "%u", unsigned(warnings));
    button->skip = warnings == 0;
    button->text = text;
    slide.build(root, *layout, fill);
    // The layout keeps no text of this call.
    button->text = "";
    bind(slide.object("back"), BACK);
    if (warnings > 0) {
        bind(slide.object("warnings"), WARNINGS);
    }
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
    SlideWidget* back = layout != nullptr ? layout->named("back") : nullptr;
    SlideWidget* total = layout != nullptr ? layout->named("count") : nullptr;
    fill.warnings = warnings;
    fill.count = count;
    fill.source = layout != nullptr ? layout->named("source") : nullptr;
    fill.times = layout != nullptr ? layout->named("times") : nullptr;
    fill.text = layout != nullptr ? layout->named("text") : nullptr;
    if (back == nullptr || total == nullptr || fill.source == nullptr || fill.times == nullptr ||
        fill.text == nullptr) {
        DEBUG_LOG("WarningsView: the layout lacks a widget the view fills\n");
        return;
    }
    char n[COUNT_CHARS];
    snprintf(n, sizeof n, "%u", unsigned(count));
    total->text = n;
    slide.build(root, *layout, fill);
    // The layout keeps no text of this call.
    total->text = "";
    fill.source->text = "";
    fill.text->text = "";
    fill.times->text = "";
    bind(slide.object("back"), BACK);
}
