#include "host/operator-test.h"
#include "components/config-settings.h"
#include "core/clock.h"
#include "logging/debug-log.h"
#include "logging/logger.h"
#include <Arduino.h>
#include <algorithm>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace {
constexpr uint32_t US_PER_MS = 1000;
constexpr char WATCH[] = "TEST WATCH";
constexpr char STOP[] = "TEST STOP";
constexpr char OPEN[] = "TEST OPEN ";
constexpr char PRESS[] = "TEST PRESS ";
constexpr char CLOSE[] = "TEST CLOSE";
/// The line the computer gets while no page of the test shows.
constexpr char END_LINE[] = "TEST END\n";
constexpr char FAIL[] = "TEST FAIL ";
/// What the name of every station's layout ends with, which "TEST OPEN" leaves off.
constexpr char LAYOUT_END[] = "-test-view";
constexpr size_t FAIL_CHARS = 64;   // a decision: "TEST FAIL" with the longest reason
constexpr int BASE_TEN = 10;

/// The tile whose device reports an event, deviceTiles::COUNT for none.
uint8_t tileOf(const DriverEvent& e) {
    switch (e.type) {
    case DriverEventType::ROTOR_MOVED:
    case DriverEventType::ROTOR_STOPPED:
        return deviceTiles::SEA_LION;
    case DriverEventType::BALL_DRAINED:
        return deviceTiles::DRAIN_BEAM;
    case DriverEventType::SOLENOID_HIT:
        return deviceTiles::SOLENOIDS;
    case DriverEventType::BALL_DETECTED:
    case DriverEventType::BALL_RELEASED:
        return deviceTiles::BALL_SENSORS;
    case DriverEventType::SOUND_ENDED:
        return deviceTiles::SPEAKER;
    case DriverEventType::TOGGLE_SWITCHED:
        return deviceTiles::TOGGLE;
    case DriverEventType::TOUCH_DOWN:
    case DriverEventType::TOUCH_MOVED:
    case DriverEventType::TOUCH_HELD:
    case DriverEventType::TOUCH_UP:
        return deviceTiles::SCREEN;
    default:
        return deviceTiles::COUNT;
    }
}
}   // namespace

OperatorTest::OperatorTest(GameHost& host, const TestBench& bench)
    : gameHost(host), bench(bench), menu(*this), seaLion(*this), drainBeam(*this), solenoids(*this),
      ballSensors(*this), separator(*this), lights(*this), card(*this), toggle(*this) {
    for (uint8_t t = 0; t < deviceTiles::COUNT; ++t) {
        names[t] = deviceTiles::name(t);
    }
    // The targets with the bells have no driver yet and no station. The speaker's levels stay on
    // the Sound page, and the screen's tile opens the touch calibration.
    Station* const stations[] = {&seaLion,   &drainBeam, &solenoids, &ballSensors,
                                 &separator, &lights,    &card,      &toggle};
    for (Station* s : stations) {
        stationOf[s->tile()] = s;
    }
}

OperatorTest::~OperatorTest() = default;

Station* OperatorTest::station(uint8_t tile) const {
    return tile < deviceTiles::COUNT ? stationOf[tile] : nullptr;
}

bool OperatorTest::hasStation(uint8_t tile) const {
    return station(tile) != nullptr || (tile == deviceTiles::SCREEN && calibrateFn != nullptr);
}

void OperatorTest::calibrateWith(Calibrate calibrate, void* context) {
    calibrateFn = calibrate;
    calibrateContext = context;
}

bool OperatorTest::start(PageStack& on) {
    if (started) {
        return true;
    }
    if (gameHost.game() != nullptr) {
        DEBUG_LOG("OperatorTest: refused while a game runs\n");
        return false;
    }
    if (!gameHost.enterTest(*this)) {
        return false;
    }
    stack = &on;
    started = true;
    sent[0] = '\0';
    return true;
}

bool OperatorTest::openMenu(PageStack& on) {
    const bool wasStarted = started;
    if (!start(on)) {
        return false;
    }
    uint16_t stations = 0;
    for (uint8_t t = 0; t < deviceTiles::COUNT; ++t) {
        stations = uint16_t(stations | (hasStation(t) ? 1U << t : 0U));
    }
    menu.view.tiles(names, deviceTiles::COUNT, stations);
    if (!on.push(menu)) {
        if (!wasStarted) {
            finish();
        }
        return false;
    }
    return true;
}

bool OperatorTest::openStation(PageStack& on, uint8_t tile) {
    if (tile == deviceTiles::SCREEN && calibrateFn != nullptr) {
        // The screen's tile opens the touch calibration over the test's pages.
        if (!start(on)) {
            return false;
        }
        calibrate();
        return true;
    }
    Station* s = station(tile);
    if (s == nullptr) {
        return false;
    }
    const bool wasStarted = started;
    if (!start(on)) {
        return false;
    }
    if (!on.push(*s)) {
        if (!wasStarted) {
            finish();
        }
        return false;
    }
    return true;
}

bool OperatorTest::ofTest(const Page* page) {
    return page != nullptr &&
           (page->stage() == HostStage::TEST_MENU || page->stage() == HostStage::TEST_STATION);
}

void OperatorTest::back() {
    if (stack == nullptr) {
        return;
    }
    Page* top = stack->top();
    if (top != nullptr && top->stage() == HostStage::TEST_STATION) {
        static_cast<Station*>(top)->leave();
    }
    stack->pop();
    if (!ofTest(stack->top())) {
        finish();
    }
}

bool OperatorTest::leaveTop() {
    if (!started || stack == nullptr || !ofTest(stack->top())) {
        return false;
    }
    back();
    return true;
}

void OperatorTest::finish() {
    if (!started) {
        return;
    }
    for (uint8_t t = 0; t < deviceTiles::COUNT; ++t) {
        Station* s = station(t);
        if (s != nullptr) {
            s->leave();
        }
    }
    arm(false);
    bench.rotary.watchMagnet(false);
    parkServo();
    started = false;
    gameHost.leaveTest();
}

void OperatorTest::watch(const DriverEvent& e) {
    const uint8_t tile = tileOf(e);
    if (tile < deviceTiles::COUNT) {
        reportedUs[tile] = nowUs();
        reported[tile] = true;
    }
    if (e.type == DriverEventType::SOLENOID_HIT && e.source < SolenoidDriver::COILS) {
        // A contact pulled its coil, which counts as the last pull.
        coilUs = e.time;
        coilSpanUs = bench.coils.pullMs(e.source) * US_PER_MS + SolenoidDriver::COOL_US;
    }
    if (stack != nullptr && stack->top() != nullptr &&
        stack->top()->stage() == HostStage::TEST_STATION) {
        static_cast<Station*>(stack->top())->watch(e);
    }
}

bool OperatorTest::fire(uint8_t coil, const char*& refused) {
    if (coil >= SolenoidDriver::COILS) {
        refused = "No such coil";
        return false;
    }
    return fireTogether(uint8_t(1U << coil), refused);
}

bool OperatorTest::fireTogether(uint8_t coils, const char*& refused) {
    uint8_t count = 0;
    for (uint8_t c = 0; c < SolenoidDriver::COILS; ++c) {
        count = uint8_t(count + ((coils & (1U << c)) != 0 ? 1 : 0));
    }
    if (count == 0) {
        refused = "Choose a coil first";
        return false;
    }
    if (count > COILS_TOGETHER) {
        refused = "At most three coils at once";
        return false;
    }
    if (armed) {
        refused = "Disarm the bumpers first";
        return false;
    }
    if (!elapsedUs(coilUs, coilSpanUs)) {
        refused = "A coil still pulls or cools";
        return false;
    }
    if (!elapsedUs(servoUs, servoSpanUs) || parkDue) {
        refused = "The separator still moves";
        return false;
    }
    uint32_t longestMs = 0;
    bool fired = true;
    for (uint8_t c = 0; c < SolenoidDriver::COILS; ++c) {
        if ((coils & (1U << c)) == 0) {
            continue;
        }
        if (bench.coils.fire(c)) {
            longestMs = std::max(longestMs, bench.coils.pullMs(c));
        } else {
            fired = false;
        }
    }
    if (longestMs != 0) {
        coilUs = nowUs();
        coilSpanUs = longestMs * US_PER_MS + SolenoidDriver::COOL_US;
    }
    if (!fired) {
        refused = "The driver refuses the pull";
    }
    return fired;
}

bool OperatorTest::moveServo(ServoDriver::Position to, const char*& refused) {
    if (armed) {
        refused = "Disarm the bumpers first";
        return false;
    }
    if (!elapsedUs(coilUs, coilSpanUs)) {
        refused = "A coil still pulls or cools";
        return false;
    }
    bench.servo.moveTo(to);
    servoUs = nowUs();
    servoSpanUs = bench.servo.travelMs() * US_PER_MS;
    return true;
}

void OperatorTest::arm(bool on) {
    if (on == armed) {
        return;
    }
    armed = on;
    armedUs = nowUs();
    bench.coils.arm(on);
    logInfo("test", on ? "the bumpers' contacts are armed" : "the bumpers' contacts are disarmed");
}

uint32_t OperatorTest::armedLeftMs() const {
    if (!armed) {
        return 0;
    }
    const uint32_t passedMs = (nowUs() - armedUs) / US_PER_MS;
    return passedMs >= ARM_MS ? 0 : ARM_MS - passedMs;
}

bool OperatorTest::save(const char* key, double value) {
    if (!bench.config.set(key, value)) {
        logWarning("test", "the config refuses %s", key);
        return false;
    }
    savePending = !bench.config.save();
    return true;
}

void OperatorTest::calibrate() {
    if (calibrateFn != nullptr) {
        calibrateFn(calibrateContext);
    }
}

void OperatorTest::update() {
    if (started && (stack == nullptr ||
                    (!ofTest(stack->top()) && (stack->top() == nullptr ||
                                               stack->top()->stage() != HostStage::CALIBRATING)))) {
        // Something closed the test's pages without Back, such as a notice that cleared the stack.
        finish();
    }
    if (armed && armedLeftMs() == 0) {
        arm(false);
    }
    if (parkDue && elapsedUs(coilUs, coilSpanUs)) {
        parkDue = false;
        bench.servo.configure(servoSettings(bench.config));
        bench.servo.moveTo(ServoDriver::Position::START);
        servoUs = nowUs();
        servoSpanUs = bench.servo.travelMs() * US_PER_MS;
    }
    if (savePending && bench.config.save()) {
        savePending = false;
    }
    sendLine();
}

const TestView* OperatorTest::shownView() const {
    if (!started || stack == nullptr) {
        return nullptr;
    }
    const Page* top = stack->top();
    if (top == nullptr) {
        return nullptr;
    }
    if (top->stage() == HostStage::TEST_MENU) {
        return &menu.view;
    }
    if (top->stage() == HostStage::TEST_STATION) {
        return &static_cast<const Station*>(top)->shown();
    }
    return nullptr;
}

void OperatorTest::sendLine() {
    if (!watching || !elapsedUs(sentUs, Station::REFRESH_MS * US_PER_MS)) {
        return;
    }
    const TestView* view = shownView();
    size_t n = 0;
    if (view != nullptr && view->holdsValues()) {
        n = view->line(line, sizeof line - 1);
        if (n == 0) {
            return;
        }
        line[n] = '\n';
        line[n + 1] = '\0';
        n = n + 1;
    } else {
        memcpy(line, END_LINE, sizeof END_LINE);
        n = sizeof END_LINE - 1;
    }
    if (strcmp(line, sent) == 0) {
        return;
    }
    // A line without room in the port's buffer goes out in a later pass.
    if (bench.port.answer(reinterpret_cast<const uint8_t*>(line), n, nullptr, 0)) {
        memcpy(sent, line, n + 1);
        sentUs = nowUs();
    }
}

void OperatorTest::command(const char* text) {
    if (strcmp(text, WATCH) == 0) {
        watching = true;
        sent[0] = '\0';
        sentUs = nowUs() - Station::REFRESH_MS * US_PER_MS;
        return;
    }
    if (strcmp(text, STOP) == 0) {
        watching = false;
        return;
    }
    if (strncmp(text, OPEN, sizeof OPEN - 1) == 0) {
        Station* s = stationNamed(text + sizeof OPEN - 1);
        const char* why = s == nullptr ? "no station of that device" : openFromComputer(*s);
        if (why != nullptr) {
            refuse(why);
        }
        return;
    }
    if (strncmp(text, PRESS, sizeof PRESS - 1) == 0) {
        const char* why = pressFromComputer(text + sizeof PRESS - 1);
        if (why != nullptr) {
            refuse(why);
        }
        return;
    }
    if (strcmp(text, CLOSE) == 0) {
        closeFromComputer();
        return;
    }
    refuse("unknown command");
}

Station* OperatorTest::stationNamed(const char* device) const {
    const size_t chars = strlen(device);
    for (uint8_t t = 0; t < deviceTiles::COUNT; ++t) {
        Station* s = station(t);
        if (s == nullptr) {
            continue;
        }
        const char* layout = s->shown().layout();
        if (strncmp(layout, device, chars) == 0 && strcmp(layout + chars, LAYOUT_END) == 0) {
            return s;
        }
    }
    return nullptr;
}

const char* OperatorTest::openFromComputer(Station& s) {
    PageStack* on = started ? stack : hostPages;
    if (on == nullptr) {
        return "no pages to open it on";
    }
    Page* top = on->top();
    if (started && top == &s) {
        return nullptr;
    }
    if (started && top != nullptr && top->stage() == HostStage::TEST_STATION) {
        // The station on top makes room without ending the test, which the next station goes on.
        static_cast<Station*>(top)->leave();
        on->pop();
    }
    if (!openStation(*on, s.tile())) {
        return gameHost.game() != nullptr ? "a game runs" : "the test cannot start now";
    }
    return nullptr;
}

const char* OperatorTest::pressFromComputer(const char* args) {
    if (!started || stack == nullptr || stack->top() == nullptr ||
        stack->top()->stage() != HostStage::TEST_STATION) {
        return "no station shows";
    }
    Station& s = *static_cast<Station*>(stack->top());
    char name[TestView::TEXT_CHARS];
    size_t chars = 0;
    while (args[chars] != '\0' && args[chars] != ' ' && chars + 1 < sizeof name) {
        name[chars] = args[chars];
        ++chars;
    }
    name[chars] = '\0';
    const uint8_t action = s.shown().actionOf(name);
    if (action >= s.shown().actionsHeld()) {
        return "no such action on this station";
    }
    const int32_t item =
        args[chars] == ' ' ? int32_t(strtol(args + chars + 1, nullptr, BASE_TEN)) : 0;
    s.take(action, item);
    return nullptr;
}

void OperatorTest::closeFromComputer() {
    while (started && stack != nullptr && ofTest(stack->top())) {
        back();
    }
}

void OperatorTest::refuse(const char* why) {
    char text[FAIL_CHARS];
    const int n = snprintf(text, sizeof text, "%s%s\n", FAIL, why);
    if (n > 0) {
        const size_t bytes = size_t(n) < sizeof text ? size_t(n) : sizeof text - 1;
        bench.port.answer(reinterpret_cast<const uint8_t*>(text), bytes, nullptr, 0);
    }
}

// ---- The menu

void OperatorTest::MenuPage::open(lv_obj_t* layer) {
    view.build(layer, pressed, this);
    showTiles();
    refreshedMs = millis();
}

void OperatorTest::MenuPage::update() {
    const uint32_t now = millis();
    if (now - refreshedMs < Station::REFRESH_MS) {
        return;
    }
    refreshedMs = now;
    showTiles();
}

void OperatorTest::MenuPage::showTiles() {
    char name[TestView::TEXT_CHARS];
    const FailedDevices& failed = test.gameHost.failedDevices();
    for (uint8_t t = 0; t < deviceTiles::COUNT; ++t) {
        const bool lit = test.reported[t] && !elapsedUs(test.reportedUs[t], BLINK_MS * US_PER_MS);
        snprintf(name, sizeof name, "bulb.%u", unsigned(t));
        view.set(name, int32_t(lit ? controls::Light::LIT : deviceTiles::light(failed, t)));
    }
}

void OperatorTest::MenuPage::pressed(uint8_t action, int32_t value, void* context) {
    OperatorTest& test = static_cast<MenuPage*>(context)->test;
    if (action == TestMenuView::BACK) {
        test.back();
    } else if (action == TestMenuView::STATION && value >= 0 &&
               value < int32_t(deviceTiles::COUNT)) {
        Station* s = test.station(uint8_t(value));
        if (s != nullptr && test.stack != nullptr) {
            test.stack->push(*s);
        } else if (value == int32_t(deviceTiles::SCREEN)) {
            test.calibrate();
        }
    }
}
