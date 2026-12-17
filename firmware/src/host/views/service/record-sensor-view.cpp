#include "record-sensor-view.h"
#include "host/views/view-files.h"
#include <ctype.h>
#include <stdio.h>
#include <string.h>

namespace {
constexpr size_t TEXT_CHARS = 64;
}   // namespace

void RecordSensorView::build(lv_obj_t* parent, const char* sensor, Pressed pressed, void* context) {
    lv_obj_t* root = create(parent, true, pressed, context);
    text = note = bar = start = cancel = finish = nullptr;
    snprintf(name, sizeof(name), "%s", sensor);
    const SlideLayout* layout = viewFiles().find("record-sensor-view");
    if (layout == nullptr) {
        return;
    }
    // The header names the sensor in capitals, as every title stands.
    char capitals[sizeof(name)] = {};
    for (size_t i = 0; i + 1 < sizeof(capitals) && name[i] != '\0'; ++i) {
        capitals[i] = char(toupper(static_cast<unsigned char>(name[i])));
    }
    title = capitals;
    buildLayout(slide, root, *layout, ACTIONS);
    text = slide.object("text");
    note = slide.object("note");
    bar = slide.object("bar");
    cancel = slide.object("cancel");
    start = slide.object("start");
    finish = slide.object("done");
    setStage(Stage::CLEAR);
}

void RecordSensorView::adjust(SlideWidget& w, uint16_t) {
    if (w.is("header")) {
        w.text = title;
    }
}

void RecordSensorView::setStage(Stage stage, const char* line) {
    if (!isOpen() || text == nullptr) {
        return;
    }
    char t[TEXT_CHARS];
    switch (stage) {
    case Stage::CLEAR:
        snprintf(t, sizeof(t), "Keep every ball off the sensors, then press Start.");
        break;
    case Stage::MEASURING_CLEAR:
        snprintf(t, sizeof(t), "Measuring every sensor clear.");
        break;
    case Stage::BALL:
        snprintf(t, sizeof(t), "Lay a ball on %s, then press Start.", name);
        break;
    case Stage::MEASURING_BALL:
        snprintf(t, sizeof(t), "Measuring %s with the ball.", name);
        break;
    case Stage::DONE:
        snprintf(t, sizeof(t), "%s is recorded.", name);
        break;
    case Stage::FAILED:
        snprintf(t, sizeof(t), "%s is not recorded.", name);
        break;
    }
    const bool ended = stage == Stage::DONE || stage == Stage::FAILED;
    lv_label_set_text(text, t);
    lv_label_set_text(note, ended ? line : "");
    const bool measuring = stage == Stage::MEASURING_CLEAR || stage == Stage::MEASURING_BALL;
    const bool waiting = stage == Stage::CLEAR || stage == Stage::BALL;
    lv_obj_set_hidden(bar, !measuring);
    lv_obj_set_hidden(start, !waiting);
    lv_obj_set_hidden(cancel, ended);
    lv_obj_set_hidden(finish, !ended);
    setProgress(0);
}

void RecordSensorView::setProgress(int32_t percent) {
    if (isOpen() && bar != nullptr) {
        lv_bar_set_value(bar, percent, LV_ANIM_OFF);
    }
}
