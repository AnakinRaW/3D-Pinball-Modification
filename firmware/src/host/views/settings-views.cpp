#include "settings-views.h"
#include "host/views/host-layouts.h"
#include <ctype.h>
#include <stdio.h>
#include <string.h>

namespace {
namespace color = controls::color;

constexpr int32_t HALF = 2;
constexpr int32_t MARK_PX = controls::MARK_INSET_PX * HALF;   // the mark's crosshair
constexpr size_t TITLE_CHARS = 24;
constexpr size_t LINE_CHARS = 64;
constexpr size_t TEXT_CHARS = 64;

class NoContext : public SlideContext {};
NoContext noContext;
}   // namespace

void SettingsView::build(lv_obj_t* parent, const State& state, Pressed pressed, void* context) {
    lv_obj_t* root = create(parent, true, pressed, context);
    SlideLayout* layout = HostLayouts::find("settings-view");
    if (layout == nullptr) {
        return;
    }
    SlideWidget* lines[] = {layout->named("sound_line"), layout->named("lights_line"),
                            layout->named("status_line"), layout->named("options_line")};
    const char* texts[] = {state.sound, state.lights, state.status, state.options};
    for (size_t i = 0; i < sizeof lines / sizeof lines[0]; ++i) {
        lines[i]->text = texts[i];
    }
    // A failed device rims the Status tile in red and writes its line in the fault's color.
    layout->named("status")->tone = state.fault ? controls::Tone::FAULT : controls::Tone::NOTE;
    layout->named("status_line")->color = state.fault ? color::FAULT_TEXT : color::MUTED;
    buildLayout(slide, root, *layout, noContext, ACTIONS);
    // The layout keeps no text of this call.
    for (SlideWidget* line : lines) {
        line->text = "";
    }
}

void OptionsView::build(lv_obj_t* parent, const State& state, Pressed pressed, void* context) {
    lv_obj_t* root = create(parent, true, pressed, context);
    SlideLayout* layout = HostLayouts::find("options-view");
    if (layout == nullptr) {
        return;
    }
    layout->named("animated")->on = state.animated;
    layout->named("boot_film")->on = state.bootFilm;
    buildLayout(slide, root, *layout, noContext, ACTIONS);
}

void LevelsView::build(lv_obj_t* parent, const Levels& l, Pressed pressed, void* context) {
    lv_obj_t* root = create(parent, true, pressed, context);
    levels[0] = levels[1] = nullptr;
    SlideLayout* layout = HostLayouts::find("levels-view");
    if (layout == nullptr) {
        return;
    }
    SlideWidget* header = layout->named("header");
    SlideWidget* widgets[] = {layout->named("first"), layout->named("second")};
    header->text = l.title;
    for (uint8_t i = 0; i < HALF; ++i) {
        widgets[i]->text = l.names[i];
        widgets[i]->fill = l.fill;
        widgets[i]->value = l.values[i];
    }
    buildLayout(slide, root, *layout, noContext, ACTIONS);
    // The layout keeps no text of this call.
    header->text = "";
    for (uint8_t i = 0; i < HALF; ++i) {
        widgets[i]->text = "";
        levels[i] = slide.object(i == 0 ? "first" : "second");
    }
}

int32_t LevelsView::value(uint8_t which) const {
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
    SlideLayout* layout = HostLayouts::find("service-view");
    if (layout == nullptr) {
        return;
    }
    SlideWidget* firmware = layout->named("firmware");
    SlideWidget* config = layout->named("config");
    char lines[HALF][LINE_CHARS];
    snprintf(lines[0], sizeof lines[0], "Firmware  #fff4d6 %s#", about.firmware);
    snprintf(lines[1], sizeof lines[1], "Config  #fff4d6 %s#", about.config);
    firmware->text = lines[0];
    config->text = lines[1];
    buildLayout(slide, root, *layout, noContext, ACTIONS);
    // The layout keeps no text of this call.
    firmware->text = "";
    config->text = "";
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

void ServiceView::showAdapter() {
    char detail[LINE_CHARS];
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
    SlideLayout* layout = HostLayouts::find("adapter-dialog");
    if (layout == nullptr) {
        return;
    }
    const bool larger = adapterA == SMALL_ADAPTER_A;
    const uint8_t to = larger ? LARGE_ADAPTER_A : SMALL_ADAPTER_A;
    char title[TITLE_CHARS];
    snprintf(title, sizeof(title), "SWITCH TO %u A?", unsigned(to));
    char text[TEXT_CHARS * HALF];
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
    char small[TITLE_CHARS];
    char large[TITLE_CHARS];
    snprintf(small, sizeof(small), "%s %u A", larger ? "KEEP" : "USE", unsigned(SMALL_ADAPTER_A));
    snprintf(large, sizeof(large), "%s %u A", larger ? "USE" : "KEEP", unsigned(LARGE_ADAPTER_A));
    SlideWidget* card = layout->named("dialog");
    SlideWidget* body = layout->named("text");
    SlideWidget* left = layout->named("left");
    SlideWidget* right = layout->named("right");
    card->text = title;
    card->tone = larger ? controls::Tone::WARNING : controls::Tone::NOTE;
    body->text = text;
    left->text = small;
    left->plaque = larger ? controls::Plaque::VIOLET : controls::Plaque::GOLD;
    right->text = large;
    right->plaque = larger ? controls::Plaque::RED : controls::Plaque::VIOLET;
    dialogSlide.build(root(), *layout, noContext);
    // The layout keeps no text of this call.
    card->text = "";
    body->text = "";
    left->text = "";
    right->text = "";
    dialog = dialogSlide.object("dialog");
    // Which button keeps the rating and which changes it depends on the rating set, so the
    // dialog's buttons are bound here and not in its file.
    bind(dialogSlide.object(larger ? "left" : "right"), ANSWER, 0);
    bind(dialogSlide.object(larger ? "right" : "left"), ANSWER, 1);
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

bool SensorsView::Rows::entry(const char* list, uint16_t i) {
    if (strcmp(list, "sensors") != 0 || i >= count) {
        return false;
    }
    const Sensor& sensor = sensors[i];
    row->text = sensor.name;
    row->detail = sensor.recorded == Recorded::YES     ? "Recorded"
                  : sensor.recorded == Recorded::AGAIN ? "Record it again"
                                                       : "Not recorded";
    row->color = sensor.recorded == Recorded::YES ? color::MUTED : color::AMBER;
    return true;
}

void SensorsView::build(lv_obj_t* parent, const Sensor* sensors, uint8_t count, Pressed pressed,
                        void* context) {
    lv_obj_t* root = create(parent, true, pressed, context);
    SlideLayout* layout = HostLayouts::find("sensors-view");
    if (layout == nullptr) {
        return;
    }
    fill.sensors = sensors;
    fill.count = count;
    fill.row = layout->named("sensor");
    buildLayout(slide, root, *layout, fill, ACTIONS);
    // The layout keeps no text of this call.
    fill.row->text = "";
    fill.row->detail = "";
}

void RecordSensorView::build(lv_obj_t* parent, const char* sensor, Pressed pressed, void* context) {
    lv_obj_t* root = create(parent, true, pressed, context);
    text = note = bar = start = cancel = finish = nullptr;
    snprintf(name, sizeof(name), "%s", sensor);
    SlideLayout* layout = HostLayouts::find("record-sensor-view");
    if (layout == nullptr) {
        return;
    }
    // The header names the sensor in capitals, as every title stands.
    char title[sizeof(name)] = {};
    for (size_t i = 0; i + 1 < sizeof(title) && name[i] != '\0'; ++i) {
        title[i] = char(toupper(static_cast<unsigned char>(name[i])));
    }
    SlideWidget* header = layout->named("header");
    header->text = title;
    buildLayout(slide, root, *layout, noContext, ACTIONS);
    // The layout keeps no text of this call.
    header->text = "";
    text = slide.object("text");
    note = slide.object("note");
    bar = slide.object("bar");
    cancel = slide.object("cancel");
    start = slide.object("start");
    finish = slide.object("done");
    setStage(Stage::CLEAR);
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
    SlideLayout* layout = HostLayouts::find("calibrate-touch-view");
    if (layout == nullptr) {
        return;
    }
    buildLayout(slide, root, *layout, noContext, ACTIONS);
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
