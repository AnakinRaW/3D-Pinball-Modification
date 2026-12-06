#include "stage-views.h"
#include "host/views/host-layouts.h"
#include <initializer_list>
#include <string.h>

namespace {
// Game over
constexpr int32_t LINE_STEP_PX = 28;

class NoContext : public SlideContext {};
NoContext noContext;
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
    plaque = where = nullptr;
    SlideLayout* layout = HostLayouts::findWith("curtain-view", {"plaque", "where"});
    if (layout == nullptr) {
        return;
    }
    slide.build(root, *layout, noContext);
    plaque = slide.object("plaque");
    where = slide.object("where");
    lv_obj_set_hidden(plaque, true);
    closed = false;
    slide.play("open", true);
    lv_obj_set_hidden(root, true);
}

void CurtainView::close(const char* name, bool at) {
    lv_label_set_text(where, name);
    lv_obj_set_hidden(plaque, false);
    lv_obj_set_hidden(root(), false);
    closed = true;
    slide.play("close", at);
}

void CurtainView::open() {
    lv_obj_set_hidden(plaque, true);
    closed = false;
    slide.play("open", false, opened, this);
}

void CurtainView::opened(void* user) {
    auto* v = static_cast<CurtainView*>(user);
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
