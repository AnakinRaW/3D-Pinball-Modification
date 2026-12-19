#include "notice-view.h"
#include "host/views/view-files.h"
#include <string.h>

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
        controls::fitText(slide.object("secondary"));
    }
    controls::fitText(slide.object("primary"));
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
