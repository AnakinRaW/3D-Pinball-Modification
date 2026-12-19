#include "setup-view.h"
#include "components/flipper-focus.h"
#include "host/views/view-files.h"
#include <string.h>

void SetupView::build(lv_obj_t* parent, const Setup& s, Pressed pressed, void* context) {
    lv_obj_t* root = create(parent, true, pressed, context);
    memset(chips, 0, sizeof chips);
    memset(abouts, 0, sizeof abouts);
    aboutLine = nullptr;
    const SlideLayout* layout = viewFiles().find("setup-view");
    if (layout == nullptr) {
        return;
    }
    setup = &s;
    buildLayout(slide, root, *layout, ACTIONS);
    aboutLine = slide.object("about");
    // After a pick the picked chip keeps the focus, so the flipper buttons go on from there.
    if (s.focus < OPTIONS && s.focus < s.count) {
        FlipperFocus::focus(chip(s.focus, s.options[s.focus].picked));
    }
    setup = nullptr;
}

lv_obj_t* SetupView::chip(uint8_t option, uint8_t choice) const {
    return option < OPTIONS && choice < CHOICES ? chips[option][choice] : nullptr;
}

uint16_t SetupView::items(const char* list) {
    if (strcmp(list, "options") != 0 || setup == nullptr) {
        return 0;
    }
    return setup->count < OPTIONS ? setup->count : OPTIONS;
}

void SetupView::adjust(SlideWidget& w, uint16_t item) {
    if (w.is("header")) {
        w.text = setup->game;
    } else if (w.is("reset")) {
        w.skip = !setup->changed;
    } else if (w.is("about")) {
        w.text = setup->about;
    } else if (w.is("best_label")) {
        w.text = setup->bestLabel;
    } else if (w.is("best")) {
        w.text = setup->best;
        w.color = setup->kept ? controls::color::CYAN : controls::color::MUTED;
    } else if (item < setup->count && item < OPTIONS) {
        const Option& o = setup->options[item];
        if (w.is("label")) {
            w.text = o.label;
            return;
        }
        for (uint8_t c = 0; c < CHOICES; ++c) {
            if (!w.is(CHIPS[c])) {
                continue;
            }
            w.skip = c >= o.count;
            if (!w.skip) {
                // The chips share the row.
                w.width = (ROW_PX - CHIP_GAP_PX * int32_t(o.count - 1)) / int32_t(o.count);
                w.text = o.choices[c].label;
                w.plaque = c == o.picked ? controls::Plaque::GOLD : controls::Plaque::VIOLET;
            }
        }
    }
}

void SetupView::itemBuilt(const char* list, uint16_t item) {
    if (strcmp(list, "options") != 0 || item >= OPTIONS || setup == nullptr) {
        return;
    }
    const Option& o = setup->options[item];
    for (uint8_t c = 0; c < o.count && c < CHOICES; ++c) {
        lv_obj_t* chipObject = slide.object(CHIPS[c]);
        chips[item][c] = chipObject;
        // A long choice shares a narrow chip.
        controls::fitText(chipObject);
        abouts[item][c] = o.choices[c].about;
        if (chipObject != nullptr) {
            lv_obj_add_event_cb(chipObject, focused, LV_EVENT_FOCUSED, this);
        }
    }
}

// A chip that the flipper buttons focus shows the sentence on its choice.
void SetupView::focused(lv_event_t* e) {
    auto* v = static_cast<SetupView*>(lv_event_get_user_data(e));
    const lv_obj_t* target = static_cast<const lv_obj_t*>(lv_event_get_current_target(e));
    if (v->aboutLine == nullptr) {
        return;
    }
    for (uint8_t o = 0; o < OPTIONS; ++o) {
        for (uint8_t c = 0; c < CHOICES; ++c) {
            if (v->chips[o][c] == target && v->abouts[o][c] != nullptr) {
                lv_label_set_text(v->aboutLine, v->abouts[o][c]);
            }
        }
    }
}
