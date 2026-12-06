#include "stage-views.h"
#include "host/views/host-layouts.h"
#include <initializer_list>
#include <utility>
#include <string.h>

namespace {
using controls::SCREEN_WIDTH_PX;

// the curtain
constexpr int32_t HALF_CURTAIN_PX = 162;   // each half, overlapping the other by OVERLAP_PX
constexpr int32_t OVERLAP_PX = 4;

// Game over
constexpr int32_t LINE_STEP_PX = 28;

class NoContext : public SlideContext {};
NoContext noContext;

void slideTo(void* object, int32_t x) {
    lv_obj_set_x(static_cast<lv_obj_t*>(object), x);
}
}   // namespace

const char* placeName(uint8_t place) {
    static const char* const NAMES[] = {"", "1ST", "2ND", "3RD", "4TH", "5TH"};
    return place < sizeof(NAMES) / sizeof(NAMES[0]) ? NAMES[place] : "";
}

void LaunchCardView::build(lv_obj_t* parent, const char* name, uint32_t highScore) {
    lv_obj_t* root = create(parent, true, nullptr, nullptr);
    SlideLayout* layout = HostLayouts::findWith("launch-card-view", {"name", "score"});
    if (layout == nullptr) {
        return;
    }
    char digits[SCORE_CHARS];
    score(highScore, digits);
    SlideWidget* nameWidget = layout->named("name");
    SlideWidget* scoreWidget = layout->named("score");
    nameWidget->text = name;
    scoreWidget->text = digits;
    slide.build(root, *layout, noContext);
    // The layout keeps no text of this call.
    nameWidget->text = "";
    scoreWidget->text = "";
}

void CurtainView::build(lv_obj_t* parent) {
    lv_obj_t* root = create(parent, false, nullptr, nullptr);
    left = right = plaque = where = nullptr;
    SlideLayout* layout =
        HostLayouts::findWith("curtain-view", {"left", "right", "plaque", "where"});
    if (layout == nullptr) {
        return;
    }
    slide.build(root, *layout, noContext);
    left = slide.object("left");
    right = slide.object("right");
    plaque = slide.object("plaque");
    where = slide.object("where");
    lv_obj_set_hidden(plaque, true);
    closed = true;
    move(false, 0);
}

void CurtainView::close(const char* where, bool at) {
    lv_obj_t* name = lv_obj_get_child(lv_obj_get_child(plaque, 1), 0);
    lv_label_set_text(name, where);
    lv_obj_set_hidden(plaque, false);
    lv_obj_set_hidden(root(), false);
    move(true, at ? 0 : CLOSE_MS);
}

void CurtainView::open() {
    lv_obj_set_hidden(plaque, true);
    move(false, OPEN_MS);
}

void CurtainView::move(bool closing, uint32_t ms) {
    closed = closing;
    const int32_t leftTo = closing ? 0 : -HALF_CURTAIN_PX;
    const int32_t rightTo = closing ? HALF_CURTAIN_PX - OVERLAP_PX : SCREEN_WIDTH_PX;
    for (const auto& [o, to] : {std::pair<lv_obj_t*, int32_t>{left, leftTo}, {right, rightTo}}) {
        lv_anim_delete(o, slideTo);
        if (ms == 0) {
            lv_obj_set_x(o, to);
            continue;
        }
        lv_anim_t a;
        lv_anim_init(&a);
        lv_anim_set_var(&a, o);
        lv_anim_set_exec_cb(&a, slideTo);
        lv_anim_set_values(&a, lv_obj_get_x(o), to);
        lv_anim_set_duration(&a, ms);
        lv_anim_set_path_cb(&a, closing ? lv_anim_path_ease_out : lv_anim_path_ease_in);
        // The valance stands over the whole screen's top, so the open curtain goes out of sight
        // with it.
        if (!closing && o == left) {
            lv_anim_set_completed_cb(&a, opened);
            lv_anim_set_user_data(&a, this);
        }
        lv_anim_start(&a);
    }
    if (!closing && ms == 0) {
        lv_obj_set_hidden(root(), true);
    }
}

void CurtainView::opened(lv_anim_t* a) {
    auto* v = static_cast<CurtainView*>(lv_anim_get_user_data(a));
    if (!v->closed && v->root() != nullptr) {
        lv_obj_set_hidden(v->root(), true);
    }
}

bool GameOverView::Lines::entry(const char* list, uint16_t i) {
    if (strcmp(list, "players") != 0 || i >= count) {
        return false;
    }
    const Player& p = players[order[i]];
    const bool first = i == 0;
    line->y = firstY + LINE_STEP_PX * int32_t(i);
    line->lit = first;
    winner->skip = !first;
    rank->skip = first;
    number[0] = char('1' + i);
    rank->text = number;
    name[0] = 'P';
    name[1] = char('1' + order[i]);
    player->text = name;
    player->color = first ? controls::color::CREAM : controls::color::GOLD;
    View::score(p.score, digits);
    points->text = digits;
    // The tag names no place in the list, which would stand beside the place in this game.
    badge->skip = p.place == 0;
    return true;
}

void GameOverView::build(lv_obj_t* parent, const Player* players, uint8_t count, Pressed pressed,
                         void* context) {
    lv_obj_t* root = create(parent, true, pressed, context);
    bind(root, GO_ON);
    SlideLayout* layout = HostLayouts::findWith(
        "game-over-view", {"banner", "single", "single_score", "single_top", "footer_one", "line",
                           "winner", "rank", "player", "score", "top", "footer_all"});
    if (layout == nullptr) {
        return;
    }
    const uint8_t n = count < PLAYERS_MAX ? count : PLAYERS_MAX;
    bool best = false;
    for (uint8_t i = 0; i < n; ++i) {
        best = best || players[i].place == 1;
    }
    layout->named("banner")->skip = !best;
    // A single player sees the score large, marked where it made the game's list below the best
    // score, which the banner already names.
    const bool single = n == 1;
    char digits[SCORE_CHARS];
    score(single ? players[0].score : 0, digits);
    SlideWidget* singleScore = layout->named("single_score");
    singleScore->text = digits;
    layout->named("single")->skip = !single;
    layout->named("single_top")->skip = !single || players[0].place <= 1;
    layout->named("footer_one")->skip = !single;
    layout->named("footer_all")->skip = single;
    // Several players stand by their scores, the winner first and lit.
    fill.players = players;
    fill.count = single ? 0 : n;
    for (uint8_t i = 0; i < n; ++i) {
        fill.order[i] = i;
    }
    for (uint8_t i = 1; i < n; ++i) {
        for (uint8_t k = i;
             k > 0 && players[fill.order[k]].score > players[fill.order[k - 1]].score; --k) {
            const uint8_t t = fill.order[k];
            fill.order[k] = fill.order[k - 1];
            fill.order[k - 1] = t;
        }
    }
    fill.line = layout->named("line");
    fill.winner = layout->named("winner");
    fill.rank = layout->named("rank");
    fill.player = layout->named("player");
    fill.points = layout->named("score");
    fill.badge = layout->named("top");
    fill.firstY = fill.line->y;
    const uint32_t playerColor = fill.player->color;
    slide.build(root, *layout, fill);
    // The layout keeps no text, no place and no color of this call.
    fill.line->y = fill.firstY;
    fill.player->color = playerColor;
    singleScore->text = "";
    fill.rank->text = "";
    fill.player->text = "";
    fill.points->text = "";
}
