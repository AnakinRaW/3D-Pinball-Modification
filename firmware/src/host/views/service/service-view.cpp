#include "service-view.h"
#include "host/views/view-files.h"
#include <ctype.h>
#include <stdio.h>
#include <string.h>

namespace {
namespace color = controls::color;

}   // namespace

void ServiceView::build(lv_obj_t* parent, const About& about, Pressed pressed, void* context) {
    lv_obj_t* root = create(parent, true, pressed, context);
    adapterA = about.adapterA;
    adapterRow = nullptr;
    dialog = nullptr;
    dialogSlide.forget();
    const SlideLayout* layout = viewFiles().find("service-view");
    if (layout == nullptr) {
        return;
    }
    char lines[controls::HALF][ABOUT_CHARS];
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
    const SlideLayout* layout = contentOf("service-view", DIALOG_PLACE);
    lv_obj_t* place = slide.object(DIALOG_PLACE);
    if (layout == nullptr || place == nullptr) {
        return;
    }
    const bool larger = adapterA == SMALL_ADAPTER_A;
    Question question(larger);
    dialogSlide.build(place, *layout, question);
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
