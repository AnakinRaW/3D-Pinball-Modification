#include "games-view.h"
#include "host/views/host-layouts.h"
#include <initializer_list>
#include <string.h>

namespace {
constexpr int32_t CARD_X = 48;   // the middle card
constexpr int32_t CARD_WIDTH = 224;
constexpr int32_t CARD_GAP_PX = 8;   // between two cards of the ring
constexpr int32_t CARD_STEP_PX = CARD_WIDTH + CARD_GAP_PX;
// The ring holds five cards, the middle one and two on each side, so a drag by a whole card still
// brings a card in at the far side. It is as wide as they are, so LVGL redraws every card it moves.
constexpr int32_t RING_SIDE = 2;   // the cards on each side of the middle one
constexpr int32_t RING_CARDS = RING_SIDE * 2 + 1;
constexpr int32_t RING_X = CARD_X - RING_SIDE * CARD_STEP_PX;   // the ring at rest
constexpr int32_t MIDDLE_X = RING_SIDE * CARD_STEP_PX;          // the middle card in the ring
constexpr lv_opa_t NEIGHBOR_OPA = 140;       // a neighbor stands back behind the middle card
constexpr lv_opa_t BROKEN_COVER_OPA = 140;   // the storyboard's 0.55

class NoContext : public SlideContext {};
NoContext noContext;

void moveRing(void* ring, int32_t x) {
    lv_obj_set_x(static_cast<lv_obj_t*>(ring), x);
}
}   // namespace

void GamesView::build(lv_obj_t* parent, const Game* list, uint8_t n, uint8_t first, bool fault,
                      bool muted, Pressed pressed, void* context) {
    lv_obj_t* root = create(parent, true, pressed, context);
    games = list;
    count = n;
    index = first < n ? first : 0;
    turning = 0;
    sliding = false;
    dragged = false;
    middleCover = nullptr;
    ring = pages = muteSymbol = play = nullptr;
    SlideLayout* layout = HostLayouts::findWith(
        "games-view", {"ring", "status", "settings", "mute", "pages", "play"});
    if (layout == nullptr || HostLayouts::findWith("game-card", {"card"}) == nullptr) {
        return;
    }
    SlideWidget* status = layout->named("status");
    SlideWidget* pager = layout->named("pages");
    status->skip = !fault;
    pager->pages = count;
    pager->value = index;
    slide.build(root, *layout, noContext);
    // The layout keeps no status and no page of this call.
    status->skip = false;
    pager->pages = 1;
    pager->value = 0;
    // The ring of cards lies under the header, so a neighbor slides in beneath it.
    ring = slide.object("ring");
    lv_obj_set_width(ring, RING_CARDS * CARD_STEP_PX);
    if (fault) {
        bind(slide.object("status"), STATUS);
    }
    bind(slide.object("settings"), SETTINGS);
    // The speaker stands beside the gear, so the sound mutes from the game choice at any time.
    lv_obj_t* mute = slide.object("mute");
    muteSymbol = lv_obj_get_child(mute, 0);
    setMuted(muted);
    bind(mute, MUTE);
    pages = slide.object("pages");
    play = slide.object("play");
    lv_obj_add_event_cb(
        play,
        [](lv_event_t* e) {
            const auto* v = static_cast<const GamesView*>(lv_event_get_user_data(e));
            v->report(PLAY, v->index);
        },
        LV_EVENT_CLICKED, this);
    place();
}

bool GamesView::Cards::entry(const char* list, uint16_t i) {
    // A single game shows its card alone, more show two on each side of the middle one.
    if (strcmp(list, "cards") != 0 || i >= (view->count > 1 ? RING_CARDS : 1)) {
        return false;
    }
    side = view->count > 1 ? int32_t(i) - RING_SIDE : 0;
    const int32_t n = view->count;
    game = &view->games[(int32_t(view->index) + side % n + n) % n];
    card->x = MIDDLE_X + side * CARD_STEP_PX;
    card->tone = game->broken ? controls::Tone::FAULT : controls::Tone::NOTE;
    image->skip = game->cover == nullptr;
    rays->skip = game->cover != nullptr;
    name->skip = caption->skip = score->skip = game->broken;
    brokenName->skip = errorBulb->skip = errorAt->skip = error->skip = !game->broken;
    name->text = brokenName->text = game->name;
    View::score(game->highScore, digits);
    score->text = digits;
    errorAt->text = game->errorAt;
    error->text = game->error;
    return true;
}

void GamesView::Cards::entryBuilt(const char*, uint16_t) {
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
    }
    if (game->broken) {
        lv_obj_set_style_opa(cover, BROKEN_COVER_OPA, 0);
    }
}

lv_obj_t* GamesView::Cards::picture(lv_obj_t* parent, const char*) {
    lv_obj_t* p = lv_image_create(parent);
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
    lv_obj_set_x(ring, RING_X);
    SlideLayout* layout = HostLayouts::findWith(
        "game-card", {"card", "cover", "picture", "rays", "name", "caption", "score", "broken_name",
                      "error_bulb", "error_at", "error"});
    if (layout != nullptr) {
        fill.view = this;
        fill.card = layout->named("card");
        fill.image = layout->named("picture");
        fill.rays = layout->named("rays");
        fill.name = layout->named("name");
        fill.caption = layout->named("caption");
        fill.score = layout->named("score");
        fill.brokenName = layout->named("broken_name");
        fill.errorBulb = layout->named("error_bulb");
        fill.errorAt = layout->named("error_at");
        fill.error = layout->named("error");
        const int32_t x = fill.card->x;
        const controls::Tone tone = fill.card->tone;
        cards.build(ring, *layout, fill);
        // The layout keeps no place, no tone, no text and nothing skipped of this call.
        fill.card->x = x;
        fill.card->tone = tone;
        for (SlideWidget* w : {fill.image, fill.rays, fill.name, fill.caption, fill.score,
                               fill.brokenName, fill.errorBulb, fill.errorAt, fill.error}) {
            w->skip = false;
        }
        fill.name->text = fill.brokenName->text = fill.score->text = "";
        fill.errorAt->text = fill.error->text = "";
    }
    lv_obj_set_state(play, LV_STATE_DISABLED, games[index].broken);
    controls::setPage(pages, index);
    awaitPreview();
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
    slideTo(forward ? -CARD_STEP_PX : CARD_STEP_PX, forward ? 1 : -1);
}

void GamesView::drag(int32_t dx) {
    if (!ready() || count < 2 || sliding) {
        return;
    }
    stopAwaiting();
    const int32_t x = dx < -CARD_STEP_PX ? -CARD_STEP_PX : dx > CARD_STEP_PX ? CARD_STEP_PX : dx;
    lv_obj_set_x(ring, RING_X + x);
}

int32_t GamesView::offset() const {
    return ready() ? lv_obj_get_style_x(ring, LV_PART_MAIN) - RING_X : 0;
}

void GamesView::letGo() {
    if (!ready() || count < 2 || sliding) {
        return;
    }
    const int32_t x = offset();
    if (x <= -SNAP_PX) {
        slideTo(-CARD_STEP_PX, 1);
    } else if (x >= SNAP_PX) {
        slideTo(CARD_STEP_PX, -1);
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
    lv_anim_set_exec_cb(&a, moveRing);
    lv_anim_set_values(&a, lv_obj_get_style_x(ring, LV_PART_MAIN), RING_X + to);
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

// A finger on a card drags the ring once it moved DRAG_SLOP_PX, and lets it go when it lifts. A
// finger that dragged makes no tap.
void GamesView::touched(lv_event_t* e) {
    auto* v = static_cast<GamesView*>(lv_event_get_user_data(e));
    lv_point_t at;
    switch (lv_event_get_code(e)) {
    case LV_EVENT_PRESSED:
        lv_indev_get_point(lv_indev_active(), &at);
        v->pressX = at.x;
        v->dragged = false;
        break;
    case LV_EVENT_PRESSING:
        lv_indev_get_point(lv_indev_active(), &at);
        if (at.x - v->pressX >= DRAG_SLOP_PX || v->pressX - at.x >= DRAG_SLOP_PX) {
            v->dragged = true;
        }
        if (v->dragged) {
            v->drag(at.x - v->pressX);
        }
        break;
    case LV_EVENT_RELEASED:
    case LV_EVENT_PRESS_LOST:
        if (v->dragged) {
            v->letGo();
        }
        break;
    default:
        break;
    }
}

// A tap on a neighbor turns the ring toward it.
void GamesView::tapped(lv_event_t* e) {
    auto* v = static_cast<GamesView*>(lv_event_get_user_data(e));
    if (v->dragged) {
        return;
    }
    lv_obj_t* c = static_cast<lv_obj_t*>(lv_event_get_current_target(e));
    v->step(lv_obj_get_x(c) > MIDDLE_X);
}
