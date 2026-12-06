#include "notice-view.h"
#include "host/views/host-layouts.h"
#include "logging/debug-log.h"
#include <stdio.h>

namespace {
constexpr int32_t HALF = 2;
constexpr int32_t TEXT_ROOM_PX = 16;   // a button's rim and the room inside it, both sides
constexpr size_t NAME_BYTES = 16;      // a numbered widget's name, such as "detail_2"

/// Gives the notice's labels no values, pictures or videos.
class NoContext : public SlideContext {};

NoContext noContext;

/// Gets the widget of a numbered name, such as "title_1", or nullptr.
SlideWidget* numbered(SlideLayout& layout, const char* name, uint8_t i) {
    char full[NAME_BYTES];
    snprintf(full, sizeof full, "%s_%u", name, unsigned(i));
    return layout.named(full);
}

/// Sets a button's text a size smaller where it would reach the plaque's rim, as the storyboard
/// does for KEEP PLAYING.
void fit(lv_obj_t* button) {
    lv_obj_t* l = lv_obj_get_child(button, 0);
    lv_point_t size;
    lv_text_get_size(&size, lv_label_get_text(l), &archivo_black_14, 0, 0, LV_COORD_MAX,
                     LV_TEXT_FLAG_NONE);
    if (size.x > lv_obj_get_style_width(button, LV_PART_MAIN) - TEXT_ROOM_PX) {
        lv_obj_set_style_text_font(button, &archivo_black_12, 0);
    }
}
}   // namespace

void NoticeView::build(lv_obj_t* parent, const Notice& notice, Pressed pressed, void* context) {
    lv_obj_t* root = create(parent, true, pressed, context);
    SlideLayout* layout = HostLayouts::find("notice-view");
    SlideWidget* background = layout != nullptr ? layout->named("background") : nullptr;
    SlideWidget* backdrop = layout != nullptr ? layout->named("backdrop") : nullptr;
    SlideWidget* card = layout != nullptr ? layout->named("card") : nullptr;
    SlideWidget* body = layout != nullptr ? layout->named("body") : nullptr;
    SlideWidget* buttons = layout != nullptr ? layout->named("buttons") : nullptr;
    SlideWidget* primary = layout != nullptr ? layout->named("primary") : nullptr;
    SlideWidget* secondary = layout != nullptr ? layout->named("secondary") : nullptr;
    if (background == nullptr || backdrop == nullptr || card == nullptr || body == nullptr ||
        buttons == nullptr || primary == nullptr || secondary == nullptr) {
        DEBUG_LOG("NoticeView: the layout lacks a widget the view fills\n");
        return;
    }
    // A modal card dims the page beneath. Any other stands on the sunburst background over a clear
    // backdrop.
    background->skip = notice.modal;
    backdrop->shade = notice.modal;
    card->tone = notice.tone;
    card->text = notice.title;
    card->width = notice.width;
    for (uint8_t i = 0; i < LINES_MAX; ++i) {
        SlideWidget* row = numbered(*layout, "line", i);
        SlideWidget* bulb = numbered(*layout, "bulb", i);
        SlideWidget* title = numbered(*layout, "title", i);
        SlideWidget* detail = numbered(*layout, "detail", i);
        if (row == nullptr || bulb == nullptr || title == nullptr || detail == nullptr) {
            continue;
        }
        const bool used = i < notice.count;
        const Line& line = notice.lines[used ? i : 0];
        row->skip = !used;
        bulb->skip = !line.bulb;
        bulb->light = line.light;
        title->text = line.title;
        detail->text = line.detail;
        detail->skip = line.detail[0] == '\0';
    }
    // Two buttons share the body's width beside the gap between them and their glow.
    const int32_t width = (notice.width - body->padding.left - body->padding.right - buttons->gap -
                           controls::GAP_PX * HALF) /
                          HALF;
    secondary->skip = notice.secondary == nullptr;
    secondary->text = notice.secondary != nullptr ? notice.secondary : "";
    secondary->width = width;
    primary->text = notice.primary;
    primary->plaque = notice.primaryPlaque;
    primary->width = width;
    slide.build(root, *layout, noContext);
    if (notice.secondary != nullptr) {
        fit(slide.object("secondary"));
        bind(slide.object("secondary"), SECONDARY);
    }
    fit(slide.object("primary"));
    bind(slide.object("primary"), PRIMARY);
}
