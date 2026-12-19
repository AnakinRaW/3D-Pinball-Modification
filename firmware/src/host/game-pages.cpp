#include "host/game-pages.h"
#include "game/rules/interpreter/game-definition.h"
#include "host/settings-pages.h"
#include "logging/debug-log.h"
#include "logging/logger.h"
#include <ctype.h>
#include <stdio.h>
#include <string.h>

static_assert(SetupView::OPTIONS == GameDefinition::OPTIONS, "the page shows every option");
static_assert(SetupView::CHOICES == GameDefinition::CHOICES, "a row shows every choice");
static_assert(ScoreListsView::PLACES == HighScoreList::PLACES, "the page shows the whole list");

namespace {

constexpr char SCORE_CAPTION[] = "HIGH SCORE";
constexpr char TIME_CAPTION[] = "BEST TIME";
constexpr char EMPTY_BEST[] = "NONE YET";           // a list without an entry
constexpr char NOT_KEPT[] = "NOT KEPT";             // a setup that keeps no list
constexpr char ONE_LIST_SCORES[] = "HIGH SCORES";   // the name of a game's single list
constexpr char ONE_LIST_TIMES[] = "BEST TIMES";

// The lists the page steps through and the list that shows. One page of lists shows at a time.
GamePages::Listed listed[GamePages::LISTS];
HighScoreList shown;

/// Copies @p from into @p to in capitals, cut to fit.
void capitals(const char* from, char* to, size_t room) {
    size_t i = 0;
    for (; from[i] != '\0' && i + 1 < room; ++i) {
        to[i] = char(toupper(static_cast<unsigned char>(from[i])));
    }
    to[i] = '\0';
}

}   // namespace

GamePages::GamePages(PageStack& stack, GameHost& host, PostGamePages& scores, Play play,
                     Changed changed, void* context)
    : stack(stack), host(host), scores(scores), play(play), changed(changed), context(context) {}

const HighScoreList& GamePages::shownList() const {
    return shown;
}

void GamePages::openSetup(Game& g) {
    if (!g.readSettings(host.files(), nullptr)) {
        logWarning("host", "%s: the picked options could not be read", g.id());
    }
    if (g.optionCount() == 0) {
        DEBUG_LOG("GamePages::openSetup: %s offers no options\n", g.id());
        return;
    }
    game = &g;
    setupPage.focus = UINT8_MAX;
    stack.push(setupPage);
}

void GamePages::pick(uint8_t option, uint8_t choice) {
    if (game == nullptr || stack.top() != &setupPage || !game->changePick(option, choice)) {
        DEBUG_LOG("GamePages::pick: choice %u of option %u refused\n", unsigned(choice),
                  unsigned(option));
        return;
    }
    setupPage.focus = option;
    saved();
}

void GamePages::resetPicks() {
    if (game == nullptr || stack.top() != &setupPage) {
        return;
    }
    for (uint8_t o = 0; o < game->optionCount(); ++o) {
        GameOption option;
        if (game->option(o, option)) {
            game->changePick(o, option.start);
        }
    }
    setupPage.focus = UINT8_MAX;
    saved();
}

void GamePages::saved() {
    if (!game->writeSettings(host.files(), nullptr)) {
        logWarning("host", "%s: the picked options could not be written", game->id());
    }
    if (changed != nullptr) {
        changed(*game, context);
    }
    // The page is built anew, so the chips, Reset and the best follow the picks.
    setupPage.close();
    setupPage.open(setupPage.layer);
    stack.raise();
}

void GamePages::SetupPage::open(lv_obj_t* layerIn) {
    layer = layerIn;
    Game& g = *owner.game;
    capitals(g.title(), title, sizeof title);
    SetupView::Setup s;
    s.game = title;
    s.count = 0;
    s.changed = false;
    for (uint8_t o = 0; o < g.optionCount() && s.count < SetupView::OPTIONS; ++o) {
        GameOption option;
        if (!g.option(o, option)) {
            continue;
        }
        SetupView::Option& row = options[s.count];
        row = SetupView::Option{};
        row.label = option.label != nullptr ? option.label : "";
        for (uint8_t c = 0; c < option.choices && c < SetupView::CHOICES; ++c) {
            GameChoice choice;
            if (g.choice(o, c, choice)) {
                row.choices[c].label = choice.label != nullptr ? choice.label : "";
                row.choices[c].about = choice.about != nullptr ? choice.about : "";
                row.count = uint8_t(c + 1);
            }
        }
        row.picked = g.pick(o);
        s.changed = s.changed || row.picked != option.start;
        // Without a focus, the first option's picked choice explains itself.
        if (o == focus || (focus == UINT8_MAX && s.count == 0)) {
            s.about = row.choices[row.picked].about != nullptr ? row.choices[row.picked].about : "";
        }
        s.count = uint8_t(s.count + 1);
    }
    s.options = options;
    s.focus = focus;
    // The box shows the best of the list the picked setup plays for.
    const ScoreKind kind = g.scoreKind();
    s.kept = kind != ScoreKind::NONE;
    s.bestLabel = kind == ScoreKind::TIME ? TIME_CAPTION : SCORE_CAPTION;
    if (!s.kept) {
        snprintf(best, sizeof best, "%s", NOT_KEPT);
    } else if (!owner.scores.scoresOf(g, shown) || shown.count() == 0) {
        snprintf(best, sizeof best, "%s", EMPTY_BEST);
    } else {
        View::entry(shown.best(), shown.byTime(), best);
    }
    s.best = best;
    view.build(layer, s, pressed, this);
}

void GamePages::SetupPage::pressed(uint8_t action, int32_t value, void* context) {
    GamePages& owner = static_cast<SetupPage*>(context)->owner;
    switch (action) {
    case SetupView::BACK:
        owner.stack.pop();
        return;
    case SetupView::RESET:
        owner.resetPicks();
        return;
    case SetupView::PLAY:
        if (owner.play != nullptr && owner.game != nullptr) {
            owner.play(*owner.game, owner.context);
        }
        return;
    default:
        if (action >= SetupView::PICK_0 && action <= SetupView::PICK_3 && value >= 0) {
            owner.pick(uint8_t(value), uint8_t(action - SetupView::PICK_0));
        }
        return;
    }
}

void GamePages::openLists(Game& g) {
    game = &g;
    char key[HighScoreList::KEY_BYTES];
    g.scoresKey(key, false);
    const ScoreKind kind = g.scoreKind();
    listTotal = 0;
    // The picked setup's list leads, even before its first entry.
    if (kind != ScoreKind::NONE) {
        listed[0] = Listed{};
        snprintf(listed[0].key, sizeof listed[0].key, "%s", key);
        listed[0].time = kind == ScoreKind::TIME;
        listTotal = 1;
    }
    const bool picked = listTotal == 1;
    Listed* rest = listed + listTotal;
    const uint8_t found = scores.listsOf(g, rest, uint8_t(LISTS - listTotal));
    for (uint8_t i = 0; i < found; ++i) {
        if (picked && strcmp(rest[i].key, listed[0].key) == 0) {
            continue;
        }
        listed[listTotal++] = rest[i];
    }
    if (listTotal == 0) {
        // A setup without a list and a game without a file still show the page, empty.
        listed[0] = Listed{};
        snprintf(listed[0].key, sizeof listed[0].key, "%s", key);
        listTotal = 1;
    }
    listAt = 0;
    readShown();
    stack.push(listsPage);
}

void GamePages::stepList(bool forward) {
    if (game == nullptr || stack.top() != &listsPage || listTotal < 2) {
        return;
    }
    listAt = uint8_t((listAt + (forward ? 1 : listTotal - 1)) % listTotal);
    readShown();
    listsPage.close();
    listsPage.open(listsPage.layer);
    stack.raise();
}

void GamePages::readShown() {
    const Listed& l = listed[listAt];
    if (!scores.scoresOf(*game, l.key, l.time, shown)) {
        logWarning("host", "%s: a list of high scores could not be read", game->id());
    }
}

void GamePages::ListsPage::open(lv_obj_t* layerIn) {
    layer = layerIn;
    Game& g = *owner.game;
    capitals(g.title(), title, sizeof title);
    const Listed& l = listed[owner.listAt];
    char text[setupTexts::TEXT_BYTES];
    setupTexts::listName(g, l.key, text);
    capitals(text[0] != '\0' ? text : l.time ? ONE_LIST_TIMES : ONE_LIST_SCORES, name, sizeof name);
    ScoreListsView::List list;
    list.game = title;
    list.name = name;
    list.times = shown.byTime();
    list.count = 0;
    for (uint8_t i = 0; i < shown.count() && i < ScoreListsView::PLACES; ++i) {
        entries[i] = {shown.entry(i).name, shown.entry(i).score};
        list.count = uint8_t(i + 1);
    }
    list.entries = entries;
    list.stepping = owner.listTotal > 1;
    view.build(layer, list, pressed, this);
}

void GamePages::ListsPage::pressed(uint8_t action, int32_t value, void* context) {
    (void)value;
    GamePages& owner = static_cast<ListsPage*>(context)->owner;
    switch (action) {
    case ScoreListsView::BACK:
        owner.stack.pop();
        return;
    case ScoreListsView::STATS:
        if (owner.settings != nullptr && owner.game != nullptr) {
            owner.settings->openStats(*owner.game);
        }
        return;
    case ScoreListsView::PREVIOUS:
    case ScoreListsView::NEXT:
        owner.stepList(action == ScoreListsView::NEXT);
        return;
    default:
        return;
    }
}
