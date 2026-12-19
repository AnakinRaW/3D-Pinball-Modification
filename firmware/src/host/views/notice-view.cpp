#include "notice-view.h"
#include "host/views/view-files.h"
#include <string.h>

namespace {
constexpr int32_t TEXT_ROOM_PX = 16;   // a button's rim and the room inside it, both sides
constexpr int32_t SCROLLBAR_PX = 3;    // a decision: a thin bar at the lines' right edge
constexpr int32_t BAR_ROOM_PX = 8;     // a decision: the bar and a gap that keeps it off the text

/// Sets a button's text a size smaller where it would reach the plaque's rim, as the storyboard
/// does for KEEP PLAYING.
void fit(lv_obj_t* button) {
    lv_obj_t* l = controls::buttonLabel(button);
    // A button or a label that found no room in LVGL's heap has no text to fit.
    if (l == nullptr) {
        return;
    }
    lv_point_t size;
    lv_text_get_size(&size, lv_label_get_text(l), lv_obj_get_style_text_font(l, LV_PART_MAIN), 0, 0,
                     LV_COORD_MAX, LV_TEXT_FLAG_NONE);
    if (size.x > lv_obj_get_style_width(button, LV_PART_MAIN) - TEXT_ROOM_PX) {
        lv_obj_set_style_text_font(button, &archivo_black_12, 0);
    }
}
}   // namespace

void NoticeView::build(lv_obj_t* parent, const Notice& notice, Pressed pressed, void* context) {
    lv_obj_t* root = create(parent, true, pressed, context);
    const SlideLayout* layout = viewFiles().find("notice-view");
    if (layout == nullptr) {
        return;
    }
    const SlideWidget* body = layout->named("body");
    const SlideWidget* buttons = layout->named("buttons");
    // Two buttons share the body's width beside the gap between them and their glow.
    buttonWidth = (notice.width - body->padding.left - body->padding.right - buttons->gap -
                   controls::GAP_PX * controls::HALF) /
                  controls::HALF;
    shown = &notice;
    buildLayout(slide, root, *layout, ACTIONS);
    if (notice.secondary != nullptr) {
        fit(slide.object("secondary"));
    }
    fit(slide.object("primary"));
    fitLines(root);
}

void NoticeView::fitLines(lv_obj_t* root) {
    lv_obj_t* card = slide.object("card");
    lv_obj_t* lines = slide.object("list");
    if (card == nullptr || lines == nullptr) {
        return;
    }
    // A card taller than the screen with a gap above and below shortens its lines by the excess,
    // and a finger scrolls them, so the buttons stay on the screen.
    lv_obj_update_layout(root);
    const int32_t excess =
        lv_obj_get_height(card) + controls::GAP_PX * controls::HALF - lv_obj_get_height(root);
    if (excess <= 0) {
        return;
    }
    lv_obj_set_height(lines, lv_obj_get_height(lines) - excess);
    lv_obj_set_scrollable(lines, true);
    lv_obj_set_clickable(lines, true);
    lv_obj_set_scroll_dir(lines, LV_DIR_VER);
    // A gold bar that always stands shows that more lies below, and how much.
    lv_obj_set_scrollbar_mode(lines, LV_SCROLLBAR_MODE_ON);
    lv_obj_set_style_pad_right(lines, BAR_ROOM_PX, 0);
    lv_obj_set_style_width(lines, SCROLLBAR_PX, LV_PART_SCROLLBAR);
    lv_obj_set_style_radius(lines, SCROLLBAR_PX, LV_PART_SCROLLBAR);
    lv_obj_set_style_bg_color(lines, lv_color_hex(controls::color::GOLD), LV_PART_SCROLLBAR);
    lv_obj_set_style_bg_opa(lines, LV_OPA_COVER, LV_PART_SCROLLBAR);
}

uint16_t NoticeView::items(const char* list) {
    return strcmp(list, "lines") == 0 ? shown->count : 0;
}

void NoticeView::adjust(SlideWidget& w, uint16_t item) {
    const Notice& notice = *shown;
    if (w.is("background")) {
        // A modal card dims the page beneath. Any other stands on the sunburst background over a
        // clear backdrop.
        w.skip = notice.modal;
    } else if (w.is("backdrop")) {
        w.shade = notice.modal;
    } else if (w.is("card")) {
        w.tone = notice.tone;
        w.text = notice.title;
        w.width = notice.width;
    } else if (w.is("secondary")) {
        w.skip = notice.secondary == nullptr;
        w.text = notice.secondary != nullptr ? notice.secondary : "";
        w.width = buttonWidth;
    } else if (w.is("primary")) {
        w.text = notice.primary;
        w.plaque = notice.primaryPlaque;
        w.width = buttonWidth;
    } else if (item < notice.count) {
        // A line without detail shows none.
        const Line& line = notice.lines[item];
        if (w.is("bulb")) {
            w.skip = !line.bulb;
            w.light = line.light;
        } else if (w.is("title")) {
            w.text = line.title;
        } else if (w.is("detail")) {
            w.text = line.detail;
            w.skip = line.detail[0] == '\0';
        }
    }
}
