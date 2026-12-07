#include "sensors-view.h"
#include "host/views/view-files.h"
#include <ctype.h>
#include <stdio.h>
#include <string.h>

namespace {
namespace color = controls::color;
}   // namespace

void SensorsView::build(lv_obj_t* parent, const Sensor* list, uint8_t n, Pressed pressed,
                        void* context) {
    lv_obj_t* root = create(parent, true, pressed, context);
    const SlideLayout* layout = viewFiles().find("sensors-view");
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
