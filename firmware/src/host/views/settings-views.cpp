#include "settings-views.h"
#include "host/views/host-layouts.h"
#include <ctype.h>
#include <stdio.h>
#include <string.h>

namespace {
namespace color = controls::color;

constexpr int32_t HALF = 2;
constexpr int32_t MARK_PX = controls::MARK_INSET_PX * HALF;   // the mark's crosshair
constexpr size_t TEXT_CHARS = 64;
}   // namespace

void SettingsView::build(lv_obj_t* parent, const State& state, Pressed pressed, void* context) {
    lv_obj_t* root = create(parent, true, pressed, context);
    const SlideLayout* layout = HostLayouts::find("settings-view");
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
    } else if (w.is("options_line")) {
        w.text = shown->options;
    } else if (w.is("status_line")) {
        // A failed device rims the Status tile in red and writes its line in the fault's color.
        w.text = shown->status;
        w.color = shown->fault ? color::FAULT_TEXT : color::MUTED;
    } else if (w.is("status")) {
        w.tone = shown->fault ? controls::Tone::FAULT : controls::Tone::NOTE;
    }
}

void OptionsView::build(lv_obj_t* parent, const State& state, Pressed pressed, void* context) {
    lv_obj_t* root = create(parent, true, pressed, context);
    const SlideLayout* layout = HostLayouts::find("options-view");
    if (layout == nullptr) {
        return;
    }
    shown = state;
    buildLayout(slide, root, *layout, ACTIONS);
}

void OptionsView::adjust(SlideWidget& w, uint16_t) {
    if (w.is("animated")) {
        w.on = shown.animated;
    } else if (w.is("boot_film")) {
        w.on = shown.bootFilm;
    }
}

void LevelsView::build(lv_obj_t* parent, const Levels& l, Pressed pressed, void* context) {
    lv_obj_t* root = create(parent, true, pressed, context);
    levels[0] = levels[1] = nullptr;
    const SlideLayout* layout = HostLayouts::find("levels-view");
    if (layout == nullptr) {
        return;
    }
    shown = &l;
    buildLayout(slide, root, *layout, ACTIONS);
    levels[0] = slide.object("first");
    levels[1] = slide.object("second");
}

void LevelsView::adjust(SlideWidget& w, uint16_t) {
    if (w.is("header")) {
        w.text = shown->title;
    } else if (w.is("first") || w.is("second")) {
        const uint8_t i = w.is("first") ? 0 : 1;
        w.text = shown->names[i];
        w.fill = shown->fill;
        w.value = shown->values[i];
    }
}

int32_t LevelsView::level(uint8_t which) const {
    return isOpen() && which < HALF && levels[which] != nullptr
               ? lv_slider_get_value(controls::levelTrack(levels[which]))
               : 0;
}

void ServiceView::build(lv_obj_t* parent, const About& about, Pressed pressed, void* context) {
    lv_obj_t* root = create(parent, true, pressed, context);
    adapterA = about.adapterA;
    adapterRow = nullptr;
    dialog = nullptr;
    dialogSlide.forget();
    const SlideLayout* layout = HostLayouts::find("service-view");
    if (layout == nullptr) {
        return;
    }
    char lines[HALF][ABOUT_CHARS];
    const auto cream = static_cast<unsigned long>(controls::color::CREAM);
    snprintf(lines[0], sizeof lines[0], "Firmware  #%06lx %s#", cream, about.firmware);
    snprintf(lines[1], sizeof lines[1], "Config  #%06lx %s#", cream, about.config);
    firmware = lines[0];
    config = lines[1];
    buildLayout(slide, root, *layout, ACTIONS);
    adapterRow = slide.object("adapter");
    showAdapter();
}

// The adapter's row opens the dialog, and the dialog's answer reaches the host as ADAPTER.
void ServiceView::pressed(uint8_t action, int32_t value) {
    if (action == ADAPTER) {
        ask();
    } else if (action == ANSWER) {
        answer(value != 0);
    } else {
        report(action, value);
    }
}

void ServiceView::adjust(SlideWidget& w, uint16_t) {
    if (w.is("firmware")) {
        w.text = firmware;
    } else if (w.is("config")) {
        w.text = config;
    }
}

void ServiceView::showAdapter() {
    char detail[ABOUT_CHARS];
    snprintf(detail, sizeof(detail), "%u A adapter \xC2\xB7 changes at the next start",
             unsigned(adapterA));
    controls::setDetail(adapterRow, detail, color::MUTED);
}

// The dialog offers the other rating. A larger adapter warns that an adapter too weak for it
// overloads, a smaller one only asks.
void ServiceView::ask() {
    if (dialog != nullptr) {
        return;
    }
    const SlideLayout* layout = HostLayouts::find("adapter-dialog");
    if (layout == nullptr) {
        return;
    }
    const bool larger = adapterA == SMALL_ADAPTER_A;
    Question question(larger);
    dialogSlide.build(root(), *layout, question);
    dialog = dialogSlide.object("dialog");
    // Which button keeps the rating and which changes it depends on the rating set, so the
    // dialog's buttons are bound here and not in its file.
    bind(dialogSlide.object(larger ? "left" : "right"), ANSWER, 0);
    bind(dialogSlide.object(larger ? "right" : "left"), ANSWER, 1);
}

ServiceView::Question::Question(bool toLarger) : larger(toLarger) {
    const uint8_t to = larger ? LARGE_ADAPTER_A : SMALL_ADAPTER_A;
    snprintf(title, sizeof(title), "SWITCH TO %u A?", unsigned(to));
    if (larger) {
        snprintf(text, sizeof(text),
                 "Only with a %u A adapter. A %u A adapter cannot carry the brighter lights: it "
                 "switches off or runs hot.",
                 unsigned(LARGE_ADAPTER_A), unsigned(SMALL_ADAPTER_A));
    } else {
        snprintf(text, sizeof(text), "The lights then stay within a %u A adapter's rating.",
                 unsigned(SMALL_ADAPTER_A));
    }
    // 3 A stands at the left and 6 A at the right, whichever is set. The set one keeps it, the
    // other changes to it.
    snprintf(small, sizeof(small), "%s %u A", larger ? "KEEP" : "USE", unsigned(SMALL_ADAPTER_A));
    snprintf(large, sizeof(large), "%s %u A", larger ? "USE" : "KEEP", unsigned(LARGE_ADAPTER_A));
}

void ServiceView::Question::adjust(SlideWidget& w, uint16_t) {
    if (w.is("dialog")) {
        w.text = title;
        w.tone = larger ? controls::Tone::WARNING : controls::Tone::NOTE;
    } else if (w.is("text")) {
        w.text = text;
    } else if (w.is("left")) {
        w.text = small;
        w.plaque = larger ? controls::Plaque::VIOLET : controls::Plaque::GOLD;
    } else if (w.is("right")) {
        w.text = large;
        w.plaque = larger ? controls::Plaque::RED : controls::Plaque::VIOLET;
    }
}

// Either answer closes the dialog. The change reports the new rating.
void ServiceView::answer(bool change) {
    lv_obj_delete_async(dialogSlide.object("backdrop"));
    dialogSlide.forget();
    dialog = nullptr;
    if (change) {
        adapterA = adapterA == SMALL_ADAPTER_A ? LARGE_ADAPTER_A : SMALL_ADAPTER_A;
        showAdapter();
        report(ADAPTER, adapterA);
    }
}

void SensorsView::build(lv_obj_t* parent, const Sensor* list, uint8_t n, Pressed pressed,
                        void* context) {
    lv_obj_t* root = create(parent, true, pressed, context);
    const SlideLayout* layout = HostLayouts::find("sensors-view");
    if (layout == nullptr) {
        return;
    }
    sensors = list;
    count = n;
    buildLayout(slide, root, *layout, ACTIONS);
}

uint16_t SensorsView::items(const char* list) {
    return strcmp(list, "sensors") == 0 ? count : 0;
}

void SensorsView::adjust(SlideWidget& w, uint16_t item) {
    if (!w.is("sensor") || item >= count) {
        return;
    }
    const Sensor& sensor = sensors[item];
    w.text = sensor.name;
    w.detail = sensor.recorded == Recorded::YES     ? "Recorded"
               : sensor.recorded == Recorded::AGAIN ? "Record it again"
                                                    : "Not recorded";
    w.color = sensor.recorded == Recorded::YES ? color::MUTED : color::AMBER;
}

void RecordSensorView::build(lv_obj_t* parent, const char* sensor, Pressed pressed, void* context) {
    lv_obj_t* root = create(parent, true, pressed, context);
    text = note = bar = start = cancel = finish = nullptr;
    snprintf(name, sizeof(name), "%s", sensor);
    const SlideLayout* layout = HostLayouts::find("record-sensor-view");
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
    }
    lv_label_set_text(text, t);
    lv_label_set_text(note, stage == Stage::DONE ? line : "");
    const bool measuring = stage == Stage::MEASURING_CLEAR || stage == Stage::MEASURING_BALL;
    const bool waiting = stage == Stage::CLEAR || stage == Stage::BALL;
    lv_obj_set_hidden(bar, !measuring);
    lv_obj_set_hidden(start, !waiting);
    lv_obj_set_hidden(cancel, stage == Stage::DONE);
    lv_obj_set_hidden(finish, stage != Stage::DONE);
    setProgress(0);
}

void RecordSensorView::setProgress(int32_t percent) {
    if (isOpen() && bar != nullptr) {
        lv_bar_set_value(bar, percent, LV_ANIM_OFF);
    }
}

void CalibrateTouchView::build(lv_obj_t* parent, Pressed pressed, void* context) {
    lv_obj_t* root = create(parent, true, pressed, context);
    cross = pages = nullptr;
    const SlideLayout* layout = HostLayouts::find("calibrate-touch-view");
    if (layout == nullptr) {
        return;
    }
    buildLayout(slide, root, *layout, ACTIONS);
    cross = slide.object("mark");
    pages = slide.object("pages");
    setMark(0);
}

void CalibrateTouchView::setMark(uint8_t mark) {
    if (!isOpen() || cross == nullptr || mark >= MARKS) {
        return;
    }
    // The mark's center lies MARK_PX / 2 in from the corner's two edges.
    const bool right = mark == 1 || mark == HALF;
    const bool bottom = mark >= HALF;
    lv_obj_set_pos(cross, right ? controls::SCREEN_WIDTH_PX - MARK_PX - 1 : 0,
                   bottom ? controls::SCREEN_HEIGHT_PX - MARK_PX - 1 : 0);
    controls::setPage(pages, mark);
    setHeld(false);
}

void CalibrateTouchView::setHeld(bool held) {
    if (isOpen() && cross != nullptr) {
        controls::holdTouchMark(cross, held);
    }
}
