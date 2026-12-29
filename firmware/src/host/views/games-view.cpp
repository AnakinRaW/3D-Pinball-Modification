#include "games-view.h"
#include "components/flipper-focus.h"
#include "host/views/view-files.h"
#include <string.h>

namespace {
// The ring holds five cards, the middle one and two on each side, so a drag by a whole card still
// brings a card in at the far side. It is as wide as they are, so LVGL redraws every card it moves.
constexpr int32_t RING_SIDE = 2;   // the cards on each side of the middle one
constexpr int32_t RING_CARDS = RING_SIDE * 2 + 1;
constexpr lv_opa_t NEIGHBOR_OPA = 140;       // a neighbor stands back behind the middle card
constexpr lv_opa_t BROKEN_COVER_OPA = 140;   // the storyboard's 0.55
}   // namespace

void GamesView::build(lv_obj_t* parent, const Game* list, uint8_t n, uint8_t first, bool fault,
                      bool muted, Pressed pressed, void* context) {
    lv_obj_t* root = create(parent, true, pressed, context);
    games = list;
    count = n;
    failed = fault;
    index = first < n ? first : 0;
    turning = 0;
    sliding = false;
    finger = {};
    middleCover = nullptr;
    ring = pages = muteSymbol = play = setupButton = rules = nullptr;
    ringFocus = true;
    const SlideLayout* layout = viewFiles().find("games-view");
    if (layout == nullptr || contentOf("games-view", RING) == nullptr) {
        return;
    }
    buildLayout(slide, root, *layout, ACTIONS);
    // The ring of cards lies under the header, so a neighbor slides in beneath it.
    ring = slide.object(RING);
    // The speaker stands beside the gear, so the sound mutes from the game choice at any time.
    muteSymbol = controls::buttonLabel(slide.object("mute"));
    setMuted(muted);
    pages = slide.object("pages");
    play = slide.object("play");
    setupButton = slide.object("setup");
    rules = slide.object("rules");
    if (play != nullptr) {
        lv_obj_add_event_cb(play, stepped, FlipperFocus::stepEvent(), this);
    }
    // A hold of both flipper buttons moves the focus between the ring and the buttons below it.
    lv_obj_t* const below[] = {play, setupButton, rules};
    for (lv_obj_t* b : below) {
        if (b != nullptr) {
            FlipperFocus::offer(b, b == play);
            lv_obj_add_event_cb(b, held, FlipperFocus::holdEvent(), this);
        }
    }
    // The header's buttons wait for a touch.
    static const char* const touchOnly[] = {"status", "settings", "mute"};
    for (const char* name : touchOnly) {
        FlipperFocus::withdraw(slide.object(name));
    }
    place();
}

void GamesView::pressed(uint8_t action, int32_t value) {
    report(action, action == PLAY || action == RULES || action == SETUP ? int32_t(index) : value);
}

// The status bulb shows while a device is failed, and the pager has a bulb for each game.
void GamesView::adjust(SlideWidget& w, uint16_t) {
    if (w.is("status")) {
        w.skip = !failed;
    } else if (w.is("pages")) {
        w.pages = count;
        w.value = index;
    }
}

uint16_t GamesView::Cards::items(const char* list) {
    // A single game shows its card alone, more show two on each side of the middle one.
    if (strcmp(list, "cards") != 0) {
        return 0;
    }
    return view->count > 1 ? RING_CARDS : 1;
}

void GamesView::Cards::adjust(SlideWidget& w, uint16_t item) {
    turnTo(item);
    const bool broken = game->broken;
    const bool best = !broken && game->ranked;
    if (w.is("card")) {
        w.tone = broken ? controls::Tone::FAULT : controls::Tone::NOTE;
    } else if (w.is("picture")) {
        w.skip = game->cover == nullptr;
    } else if (w.is("rays")) {
        w.skip = game->cover != nullptr;
    } else if (w.is("modes")) {
        w.skip = broken || game->modes[0] == '\0';
        w.text = game->modes;
    } else if (w.is("custom")) {
        w.skip = broken || !game->custom;
    } else if (w.is("name")) {
        w.skip = broken;
        w.text = game->name;
    } else if (w.is("best")) {
        w.skip = !best;
    } else if (w.is("lacks")) {
        w.skip = broken || !game->lacks;
    } else if (w.is("score")) {
        View::entry(game->highScore, game->times, digits);
        w.text = digits;
    } else if (w.is("broken_name")) {
        w.skip = !broken;
        w.text = game->name;
    } else if (w.is("error_bulb")) {
        w.skip = !broken;
    } else if (w.is("error_at")) {
        w.skip = !broken;
        w.text = game->errorAt;
    } else if (w.is("error")) {
        w.skip = !broken;
        w.text = game->error;
    }
}

void GamesView::Cards::turnTo(uint16_t item) {
    side = view->count > 1 ? int32_t(item) - RING_SIDE : 0;
    const int32_t n = view->count;
    game = &view->games[(int32_t(view->index) + side % n + n) % n];
}

void GamesView::Cards::itemBuilt(const char*, uint16_t item) {
    turnTo(item);
    lv_obj_t* c = view->cards.object("card");
    lv_obj_t* cover = view->cards.object("cover");
    // Every card takes the touch, so a finger on it drags the ring and a tap on a neighbor turns
    // the ring.
    lv_obj_set_clickable(c, true);
    lv_obj_add_event_cb(c, touched, LV_EVENT_ALL, view);
    if (side != 0) {
        lv_obj_set_style_opa(c, NEIGHBOR_OPA, 0);
        lv_obj_add_event_cb(c, tapped, LV_EVENT_CLICKED, view);
    } else {
        view->middleCover = cover;
        if (game->lacks && !game->broken) {
            // The triangle hands the finger on to the card, so a drag from it turns the ring too.
            lv_obj_t* lacks = view->cards.object("lacks");
            lv_obj_set_clickable(lacks, true);
            lv_obj_set_event_bubble(lacks, true);
            lv_obj_add_event_cb(lacks, needsTapped, LV_EVENT_CLICKED, view);
        }
    }
    if (game->broken) {
        lv_obj_set_style_opa(cover, BROKEN_COVER_OPA, 0);
    }
}

lv_obj_t* GamesView::Cards::picture(lv_obj_t* parent, const char*) {
    lv_obj_t* p = controls::inside(parent, lv_image_create);
    lv_image_set_src(p, game->cover);
    return p;
}

void GamesView::place() {
    if (ring == nullptr) {
        return;
    }
    // Cleaning the ring deletes the cover, with the wait and any video in it.
    lv_obj_clean(ring);
    cards.forget();
    middleCover = nullptr;
    previewed = false;
    const SlideLayout* layout = contentOf("games-view", RING);
    if (layout != nullptr) {
        keep(cards);
        cards.build(ring, *layout, fill);
        Presses::noteMissed(cards, *layout);
    }
    measure();
    lv_obj_set_x(ring, restX);
    lv_obj_set_state(play, LV_STATE_DISABLED, games[index].broken);
    if (setupButton != nullptr) {
        lv_obj_set_hidden(setupButton, !games[index].setup || games[index].broken);
    }
    controls::setPage(pages, index);
    awaitPreview();
}

void GamesView::measure() {
    lv_obj_update_layout(ring);
    lv_obj_t* first = lv_obj_get_child(ring, 0);
    const int32_t width = first != nullptr ? lv_obj_get_width(first) : 0;
    cardStep = width + lv_obj_get_style_pad_column(ring, LV_PART_MAIN);
    const int32_t sides = int32_t(lv_obj_get_child_count(ring)) / controls::HALF;
    restX = (lv_obj_get_width(lv_obj_get_parent(ring)) - width) / controls::HALF - sides * cardStep;
}

lv_obj_t* GamesView::preview() const {
    if (!ready() || sliding || offset() != 0) {
        return nullptr;
    }
    return middleCover;
}

void GamesView::awaitPreview() {
    if (middleCover == nullptr || previewed || games[index].broken) {
        return;
    }
    // An animation of the cover without a value to set waits for its end, and LVGL deletes it
    // with the cover.
    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, middleCover);
    lv_anim_set_duration(&a, PREVIEW_MS);
    lv_anim_set_completed_cb(&a, waited);
    lv_anim_set_user_data(&a, this);
    lv_anim_start(&a);
}

void GamesView::stopAwaiting() {
    if (middleCover != nullptr) {
        lv_anim_delete(middleCover, nullptr);
    }
}

void GamesView::waited(lv_anim_t* a) {
    auto* v = static_cast<GamesView*>(lv_anim_get_user_data(a));
    if (v->previewed || v->preview() == nullptr) {
        return;
    }
    v->previewed = true;
    v->report(PREVIEW, v->index);
}

void GamesView::setMuted(bool muted) {
    if (ready() && muteSymbol != nullptr) {
        lv_label_set_text(muteSymbol, muted ? controls::ICON_MUTED : LV_SYMBOL_VOLUME_MAX);
    }
}

void GamesView::step(bool forward) {
    if (!ready() || count < 2 || sliding) {
        return;
    }
    slideTo(forward ? -cardStep : cardStep, forward ? 1 : -1);
}

void GamesView::drag(int32_t dx) {
    if (!ready() || count < 2 || sliding) {
        return;
    }
    stopAwaiting();
    const int32_t x = dx < -cardStep ? -cardStep : dx > cardStep ? cardStep : dx;
    lv_obj_set_x(ring, restX + x);
}

int32_t GamesView::offset() const {
    return ready() ? lv_obj_get_style_x(ring, LV_PART_MAIN) - restX : 0;
}

void GamesView::letGo() {
    if (!ready() || count < 2 || sliding) {
        return;
    }
    const int32_t x = offset();
    if (x <= -SNAP_PX) {
        slideTo(-cardStep, 1);
    } else if (x >= SNAP_PX) {
        slideTo(cardStep, -1);
    } else {
        slideTo(0, 0);
    }
}

void GamesView::slideTo(int32_t to, int8_t turn) {
    stopAwaiting();
    sliding = true;
    turning = turn;
    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, ring);
    lv_anim_set_exec_cb(&a, controls::setX);
    lv_anim_set_values(&a, lv_obj_get_style_x(ring, LV_PART_MAIN), restX + to);
    lv_anim_set_duration(&a, SLIDE_MS);
    lv_anim_set_path_cb(&a, lv_anim_path_ease_out);
    lv_anim_set_completed_cb(&a, turned);
    lv_anim_set_user_data(&a, this);
    lv_anim_start(&a);
}

// Once the ring has slid, the card it brought takes the middle and the ring stands again.
void GamesView::turned(lv_anim_t* a) {
    auto* v = static_cast<GamesView*>(lv_anim_get_user_data(a));
    v->sliding = false;
    if (v->turning == 0) {
        // The card slid back, so it waits for its preview again unless it has asked already.
        v->awaitPreview();
        return;
    }
    v->index = uint8_t((v->index + v->count + v->turning) % v->count);
    v->turning = 0;
    v->place();
    v->report(SHOWN, v->index);
}

// A finger on a card drags the ring once it moved controls::DRAG_SLOP_PX, and lets it go when it
// lifts. A finger that dragged makes no tap.
void GamesView::touched(lv_event_t* e) {
    auto* v = static_cast<GamesView*>(lv_event_get_user_data(e));
    lv_point_t at;
    switch (lv_event_get_code(e)) {
    case LV_EVENT_PRESSED:
        lv_indev_get_point(lv_indev_active(), &at);
        v->finger.press(at.x);
        break;
    case LV_EVENT_PRESSING:
        lv_indev_get_point(lv_indev_active(), &at);
        if (v->finger.follow(at.x, false)) {
            v->drag(v->finger.moved(at.x));
        }
        break;
    case LV_EVENT_RELEASED:
    case LV_EVENT_PRESS_LOST:
        if (v->finger.dragging) {
            v->letGo();
        }
        break;
    default:
        break;
    }
}

// On the ring a flipper press turns it, from the last game on to the first, and the focus stays on
// Play. Off the ring it moves the focus along the buttons.
void GamesView::stepped(lv_event_t* e) {
    auto* v = static_cast<GamesView*>(lv_event_get_user_data(e));
    auto* s = static_cast<FlipperFocus::Step*>(lv_event_get_param(e));
    if (!v->ringFocus) {
        return;
    }
    s->taken = true;
    v->step(s->forward);
}

// A hold of both flipper buttons moves the focus from the ring onto the info button, and from the
// buttons back onto the ring, where it stands on Play.
void GamesView::held(lv_event_t* e) {
    auto* v = static_cast<GamesView*>(lv_event_get_user_data(e));
    auto* h = static_cast<FlipperFocus::Hold*>(lv_event_get_param(e));
    h->taken = true;
    v->ringFocus = !v->ringFocus;
    FlipperFocus::focus(v->ringFocus ? v->play : v->rules);
}

// A tap on the warning triangle asks for what the game needs.
void GamesView::needsTapped(lv_event_t* e) {
    auto* v = static_cast<GamesView*>(lv_event_get_user_data(e));
    if (!v->finger.dragging) {
        v->report(NEEDS, v->index);
    }
}

// A tap on a neighbor turns the ring toward it.
void GamesView::tapped(lv_event_t* e) {
    auto* v = static_cast<GamesView*>(lv_event_get_user_data(e));
    if (v->finger.dragging) {
        return;
    }
    lv_obj_t* c = static_cast<lv_obj_t*>(lv_event_get_current_target(e));
    // The middle card stands at the middle of the ring.
    v->step(int32_t(lv_obj_get_index(c)) >
            int32_t(lv_obj_get_child_count(v->ring)) / controls::HALF);
}
