#include "view-contracts.h"
#include "host/views/in-game/edge-menu-view.h"
#include "host/views/in-game/balls-view.h"
#include "host/views/in-game/shake-view.h"
#include "host/views/in-game/status-view.h"
#include "host/views/in-game/toast-view.h"
#include "host/views/games-view.h"
#include "host/views/service/warning-lights-view.h"
#include "host/views/service/warnings-view.h"
#include "host/views/post-game/choose-name-view.h"
#include "host/views/post-game/high-scores-view.h"
#include "host/views/post-game/name-view.h"
#include "host/views/notice-view.h"
#include "host/views/rule-card-view.h"
#include "host/views/score-lists-view.h"
#include "host/views/setup-view.h"
#include "host/views/service/calibrate-touch-view.h"
#include "host/views/settings/levels-view.h"
#include "host/views/settings/extras-view.h"
#include "host/views/settings/game-list-view.h"
#include "host/views/settings/game-settings-view.h"
#include "host/views/service/record-sensor-view.h"
#include "host/views/service/sensors-view.h"
#include "host/views/service/service-view.h"
#include "host/views/settings/settings-view.h"
#include "host/views/stage/curtain-view.h"
#include "host/views/post-game/game-over-view.h"
#include "host/views/stage/launch-card-view.h"
#include "host/views/test/solenoids-test-view.h"
#include "host/views/test/ball-sensors-test-view.h"
#include "host/views/test/card-test-view.h"
#include "host/views/test/drain-beam-test-view.h"
#include "host/views/test/lights-test-view.h"
#include "host/views/test/sea-lion-test-view.h"
#include "host/views/test/separator-test-view.h"
#include "host/views/test/test-menu-view.h"
#include "host/views/test/toggle-test-view.h"
#include <string.h>

namespace {
template <size_t N> constexpr uint8_t countOf(const char* const (&)[N]) {
    return uint8_t(N);
}

template <size_t W, size_t A>
constexpr SlideReader::Contract needs(const char* const (&widgets)[W],
                                      const char* const (&actions)[A]) {
    return {widgets, countOf(widgets), actions, countOf(actions)};
}

template <size_t W> constexpr SlideReader::Contract needs(const char* const (&widgets)[W]) {
    return {widgets, countOf(widgets), nullptr, 0};
}

template <size_t W, size_t A, size_t C>
constexpr SlideReader::Contract needs(const char* const (&widgets)[W],
                                      const char* const (&actions)[A],
                                      const SlideReader::Content (&contents)[C]) {
    return {widgets, countOf(widgets), actions, countOf(actions), contents, uint8_t(C)};
}

// A file fits a content where the file's contract asks for the widgets the view fills there.
bool fitsCard(const char* file) {
    const SlideReader::Contract* c = viewContract(file);
    return c != nullptr && c->widgets == GamesView::CARD_WIDGETS;
}

bool fitsAdapterDialog(const char* file) {
    const SlideReader::Contract* c = viewContract(file);
    return c != nullptr && c->widgets == ServiceView::DIALOG_WIDGETS;
}

const SlideReader::Content GAMES_CONTENTS[] = {{GamesView::RING, fitsCard}};
const SlideReader::Content SERVICE_CONTENTS[] = {{ServiceView::DIALOG_PLACE, fitsAdapterDialog}};

// The names stand in the order of the actions, so each view's last action closes its names.
static_assert(countOf(EdgeMenuView::ACTIONS) == uint8_t(EdgeMenuView::Item::RULES) + 1, "names");
static_assert(countOf(StatusView::ACTIONS) == StatusView::STATUS + 1, "names");
static_assert(countOf(ToastView::ACTIONS) == ToastView::OPEN + 1, "names");
static_assert(countOf(GamesView::ACTIONS) == GamesView::NEEDS + 1, "names");
static_assert(countOf(WarningLightsView::ACTIONS) == WarningLightsView::WARNINGS + 1, "names");
static_assert(countOf(WarningsView::ACTIONS) == WarningsView::BACK + 1, "names");
static_assert(countOf(ChooseNameView::ACTIONS) == ChooseNameView::OTHER + 1, "names");
static_assert(countOf(NameView::ACTIONS) == NameView::ERASE + 1, "names");
static_assert(countOf(HighScoresView::ACTIONS) == HighScoresView::CHAMPIONS + 1, "names");
static_assert(countOf(NoticeView::ACTIONS) == NoticeView::SECONDARY + 1, "names");
static_assert(countOf(SettingsView::ACTIONS) == SettingsView::GAMES + 1, "names");
static_assert(countOf(GameListView::ACTIONS) == GameListView::GAME + 1, "names");
static_assert(countOf(RuleCardView::ACTIONS) == RuleCardView::LISTS + 1, "names");
static_assert(countOf(GameSettingsView::ACTIONS) == GameSettingsView::DEFAULTS + 1, "names");
static_assert(countOf(SetupView::ACTIONS) == SetupView::PICK_3 + 1, "names");
static_assert(countOf(ScoreListsView::ACTIONS) == ScoreListsView::NEXT + 1, "names");
static_assert(countOf(ExtrasView::ACTIONS) == ExtrasView::REPLAYS + 1, "names");
static_assert(countOf(LevelsView::ACTIONS) == LevelsView::THIRD + 1, "names");
static_assert(countOf(ServiceView::ACTIONS) == ServiceView::ANSWER + 1, "names");
static_assert(countOf(SensorsView::ACTIONS) == SensorsView::SENSOR + 1, "names");
static_assert(countOf(RecordSensorView::ACTIONS) == RecordSensorView::DONE + 1, "names");
static_assert(countOf(CalibrateTouchView::ACTIONS) == CalibrateTouchView::CANCEL + 1, "names");
static_assert(countOf(GameOverView::ACTIONS) == GameOverView::PLAY_AGAIN + 1, "names");
static_assert(countOf(TestMenuView::ACTIONS) == TestMenuView::STATION + 1, "names");
static_assert(countOf(SeaLionTestView::ACTIONS) == SeaLionTestView::ZERO + 1, "names");
static_assert(countOf(DrainBeamTestView::ACTIONS) == DrainBeamTestView::BACK + 1, "names");
static_assert(countOf(SolenoidsTestView::ACTIONS) == SolenoidsTestView::SAVE + 1, "names");
static_assert(countOf(SeparatorTestView::ACTIONS) == SeparatorTestView::SAVE + 1, "names");
static_assert(countOf(LightsTestView::ACTIONS) == LightsTestView::OFF + 1, "names");
static_assert(LightsTestView::SINGLE == countOf(LightsTestView::ACTIONS), "names");
static_assert(LightsTestView::STRIP == LightsTestView::SINGLE + 1, "names");
static_assert(countOf(CardTestView::ACTIONS) == CardTestView::WRITE + 1, "names");
static_assert(countOf(BallSensorsTestView::ACTIONS) == BallSensorsTestView::CHOOSE + 1, "names");
static_assert(BallSensorsTestView::CLEAR == countOf(BallSensorsTestView::ACTIONS), "names");
static_assert(BallSensorsTestView::ORDER ==
                  BallSensorsTestView::CLEAR + countOf(BallSensorsTestView::REMOTE) - 1,
              "names");
static_assert(countOf(ToggleTestView::ACTIONS) == ToggleTestView::BACK + 1, "names");

struct Row {
    const char* layout = nullptr;
    SlideReader::Contract contract;
};

const Row ROWS[] = {
    {"adapter-dialog", needs(ServiceView::DIALOG_WIDGETS)},
    {"solenoids-test-view", needs(SolenoidsTestView::WIDGETS, SolenoidsTestView::ACTIONS)},
    {"ball-sensors-test-view", needs(BallSensorsTestView::WIDGETS, BallSensorsTestView::ACTIONS)},
    {"card-test-view", needs(CardTestView::WIDGETS, CardTestView::ACTIONS)},
    {"drain-beam-test-view", needs(DrainBeamTestView::WIDGETS, DrainBeamTestView::ACTIONS)},
    {"lights-test-view", needs(LightsTestView::WIDGETS, LightsTestView::ACTIONS)},
    {"sea-lion-test-view", needs(SeaLionTestView::WIDGETS, SeaLionTestView::ACTIONS)},
    {"separator-test-view", needs(SeparatorTestView::WIDGETS, SeparatorTestView::ACTIONS)},
    {"test-menu-view", needs(TestMenuView::WIDGETS, TestMenuView::ACTIONS)},
    {"toggle-test-view", needs(ToggleTestView::WIDGETS, ToggleTestView::ACTIONS)},
    {"calibrate-touch-view", needs(CalibrateTouchView::WIDGETS, CalibrateTouchView::ACTIONS)},
    {"choose-name-view", needs(ChooseNameView::WIDGETS, ChooseNameView::ACTIONS)},
    {"curtain-view", needs(CurtainView::WIDGETS)},
    {"edge-menu-view", needs(EdgeMenuView::WIDGETS, EdgeMenuView::ACTIONS)},
    {"game-card", needs(GamesView::CARD_WIDGETS)},
    {"game-over-view", needs(GameOverView::WIDGETS, GameOverView::ACTIONS)},
    {"games-view", needs(GamesView::WIDGETS, GamesView::ACTIONS, GAMES_CONTENTS)},
    {"high-scores-view", needs(HighScoresView::WIDGETS, HighScoresView::ACTIONS)},
    {"launch-card-view", needs(LaunchCardView::WIDGETS)},
    {"levels-view", needs(LevelsView::WIDGETS, LevelsView::ACTIONS)},
    {"name-view", needs(NameView::WIDGETS, NameView::ACTIONS)},
    {"notice-view", needs(NoticeView::WIDGETS, NoticeView::ACTIONS)},
    {"extras-view", needs(ExtrasView::WIDGETS, ExtrasView::ACTIONS)},
    {"game-list-view", needs(GameListView::WIDGETS, GameListView::ACTIONS)},
    {"game-settings-view", needs(GameSettingsView::WIDGETS, GameSettingsView::ACTIONS)},
    {"record-sensor-view", needs(RecordSensorView::WIDGETS, RecordSensorView::ACTIONS)},
    {"rule-card-view", needs(RuleCardView::WIDGETS, RuleCardView::ACTIONS)},
    {"score-lists-view", needs(ScoreListsView::WIDGETS, ScoreListsView::ACTIONS)},
    {"sensors-view", needs(SensorsView::WIDGETS, SensorsView::ACTIONS)},
    {"service-view", needs(ServiceView::WIDGETS, ServiceView::ACTIONS, SERVICE_CONTENTS)},
    {"settings-view", needs(SettingsView::WIDGETS, SettingsView::ACTIONS)},
    {"setup-view", needs(SetupView::WIDGETS, SetupView::ACTIONS)},
    {"status-view", needs(StatusView::WIDGETS, StatusView::ACTIONS)},
    {"balls-view", needs(BallsView::WIDGETS)},
    {"shake-view", needs(ShakeView::WIDGETS)},
    {"toast-view", needs(ToastView::WIDGETS, ToastView::ACTIONS)},
    {"warning-lights-view", needs(WarningLightsView::WIDGETS, WarningLightsView::ACTIONS)},
    {"warnings-view", needs(WarningsView::WIDGETS, WarningsView::ACTIONS)},
};
}   // namespace

const SlideReader::Contract* viewContract(const char* layout) {
    for (const Row& row : ROWS) {
        if (strcmp(row.layout, layout) == 0) {
            return &row.contract;
        }
    }
    return nullptr;
}

size_t viewContractCount() {
    return sizeof ROWS / sizeof ROWS[0];
}

const char* viewContractLayout(size_t i) {
    return i < viewContractCount() ? ROWS[i].layout : nullptr;
}
