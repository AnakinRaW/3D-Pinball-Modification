// Tests on the computer the operator test over the host, with the real solenoid driver on the fake
// pins and the driver tick, the servo driver's fake, and the screen, the sounds, the lamps and the
// card on the computer tests' fakes. A test moves the time itself and runs the tick on the way.
//
//   start          the test does not start while a game runs, starts on its menu otherwise, and
//                  holds the host until its last page goes
//   stations       a tile with a station opens it, and a tile without one opens nothing
//   exclusion      one pull at a time: a pull waits for the last pull and its cool-down, the servo
//                  waits for the coils, a coil for the servo, and neither moves while armed
//   together       FIRE pulls every chosen coil at the same time and BUMPERS the three bumpers, the
//                  next pull waits for the longest of them, and no coil, a fourth coil and armed
//                  contacts are refused
//   lights         the host's show plays through the test and stops while the lights' station shows
//   arm-timeout    the bumpers' contacts disarm by themselves ARM_MS after ARM
//   coils-page     the coils' page steps the chosen coil's pull time, saves the pull times, and
//                  takes an unsaved pull time back when it is left
//   finish         leaving the last page disarms the contacts, brings the servo back to its start
//                  once no coil pulls, and hands the machine back to the host
//   cleared        a stack cleared under the test ends it
//   value-lines    TEST WATCH sends the page's values as a line and each change of them, TEST END
//                  while no page shows, nothing after TEST STOP, and an unknown command is refused
//   commands       TEST OPEN opens a station in place of the one on top and not during a game,
//                  TEST PRESS presses a button of the station on top, and TEST CLOSE ends the test
//   ball-sensors   the ball sensors' station shows each sensor with its name and value, and
//                  records the sensors through TEST PRESS: the clear track, a ball on each sensor,
//                  a save and the read order
//   status-lines   STATUS WATCH sends the tiles and the live values, the ball sensors' included,
//                  and a further line only once a value changes
//   targets-tile   the tile of the targets and bells stands for the contacts and the hit targets,
//                  and a stuck target lights it red
//
// Run: pio test -e computer, which runs in CI as well.

#include "components/lamps.h"
#include "components/config-keys.h"
#include "components/config-settings.h"
#include "components/config.h"
#include "components/file-system.h"
#include "components/rotating-sea-lion.h"
#include "components/screen.h"
#include "components/sounds.h"
#include "components/video-player.h"
#include "core/clock.h"
#include "core/pins.h"
#include "drivers/contacts.h"
#include "drivers/ir-sensing.h"
#include "game/free-play.h"
#include "game/rules/interpreter/game-interpreter.h"
#include "host/game-host.h"
#include "host/host-lights.h"
#include "host/ir-recorder.h"
#include "host/operator-test.h"
#include "host/page-stack.h"
#include "host/status-lines.h"
#include "host/views/view-files.h"
#include "logging/logger.h"
#include <algorithm>
#include <map>
#include <string>
#include <unity.h>
#include <vector>

constexpr uint8_t SECOND_EXPANDER = 0x21;   // port-expander design: a second chip, left out
constexpr uint32_t PASS_US = 5000;          // a pass of the main loop in the tests
constexpr uint32_t PERIOD_US = DriverTick::PERIOD_US;
constexpr uint32_t MOST_PASSES = 400;   // far more than a launch needs
constexpr uint8_t SOLENOIDS_TILE = 2;   // the coils' tile of the warning lights
constexpr uint8_t SCOOP_COIL = 3;       // the solenoid driver's last coil
constexpr uint8_t BALL_SENSORS_TILE = 3;
constexpr uint8_t SPEAKER_TILE = 7;
constexpr uint8_t CARD_TILE = 8;
constexpr uint8_t SCREEN_TILE = 10;
constexpr uint32_t BEGIN_US = 100000;   // where the clock starts
constexpr uint32_t US_PER_MS = 1000;
constexpr uint16_t IR_DARK = 50;    // the room's light on a ball sensor, in steps
constexpr uint16_t IR_CLEAR = 20;   // a ball sensor's value over a clear track

// Two ball sensors, of which channel 9 is recorded.
constexpr char CONFIG[] = R"(ir:
  channels:
    - {channel: 4, order: 0, sensor: scoop}
    - {channel: 9, clear_build: 20, ball_build: 100, order: 1}
)";

// A card in memory. Each file is a string, each slot names its file.
struct FakeCard : CardFiles {
    std::map<std::string, std::string> files;
    std::string slotPath[SLOTS];

    bool mount() override { return true; }
    bool remount() override { return true; }
    uint32_t failedTransfers() const override { return 0; }
    uint32_t errorCode() const override { return 0; }
    bool open(uint8_t slot, const char* path, bool writes) override {
        if (files.count(path) == 0 && !writes) {
            return false;
        }
        slotPath[slot] = path;
        files[path];
        return true;
    }
    void close(uint8_t) override {}
    uint32_t size(uint8_t slot) override { return uint32_t(files[slotPath[slot]].size()); }
    bool read(uint8_t slot, uint32_t at, uint8_t* to, size_t n, size_t& got) override {
        const std::string& f = files[slotPath[slot]];
        got = at >= f.size() ? 0 : std::min(n, f.size() - at);
        f.copy(reinterpret_cast<char*>(to), got, at);
        return true;
    }
    bool write(uint8_t slot, uint32_t at, const uint8_t* data, size_t n) override {
        std::string& f = files[slotPath[slot]];
        if (f.size() < at + n) {
            f.resize(at + n);
        }
        f.replace(at, n, reinterpret_cast<const char*>(data), n);
        return true;
    }
    bool cut(uint8_t slot, uint32_t size) override {
        files[slotPath[slot]].resize(size);
        return true;
    }
    bool commit(uint8_t) override { return true; }
    bool list(const char*, uint32_t, uint8_t*, size_t, size_t& got) override {
        got = 0;
        return false;
    }
};

// The service with the storage task played by the test.
struct TestService : StorageService {
    explicit TestService(FakeCard& card) : StorageService(card) {}
    ~TestService() = default;

    // A request that waits is served at once.
    void pause() override { serveNext(); }

    void serveAll() {
        while (serveNext()) {
        }
    }
};

// A log file whose writes end at once.
struct LogFile : AppendFile {
    std::string content;
    AppendStatus state = AppendStatus::IDLE;

    void write(uint32_t at, const uint8_t* data, size_t n) override {
        content.resize(at);
        content.append(reinterpret_cast<const char*>(data), n);
        state = AppendStatus::SUCCEEDED;
    }

    void rewrite(const uint8_t* data, size_t n) override {
        content.clear();
        write(0, data, n);
    }

    AppendStatus status() const override { return state; }
};

// The USB port as the test's lines see it: every answer is kept as a line.
struct FakePort : io::CommandPort {
    std::vector<std::string> answers;

    size_t read(uint8_t*, size_t) override { return 0; }
    bool answer(const uint8_t* head, size_t headBytes, const uint8_t*, size_t) override {
        answers.emplace_back(reinterpret_cast<const char*>(head), headBytes);
        return true;
    }
};

static FakeCard card;
static TestService service(card);
static FileSystem files(service);
static Display display;
static Screen screen(display);
static AudioDriver audio;
static Sounds sounds(audio, files);
static VideoPlayer player(screen, files, sounds);
static Lighting lighting;
static Lamps lamps(lighting);
static RotatingSeaLion seaLion;
static Machine machine{screen, sounds, lamps, player, files, seaLion, viewFiles()};
static Config config(files);
static LogFile logA;
static LogFile logB;
static uint8_t logBuffer[16384];
static Logger logger(logA, logB, logBuffer, sizeof logBuffer);

static EventQueue queue;
static DriverTick tick;
static SolenoidDriver coils(queue, tick);
static ServoDriver servo;
static io::I2cBus bus;
static MagneticRotaryDriver rotary(bus, queue, tick);
static io::PortExpander expander(bus, tick);
static ToggleSwitch toggle(expander, queue, tick);
// The hit targets' contacts, never begun, so the status lines read every contact open.
static ContactDriver contacts(expander, queue);
static IrPhases phases;
static IrSensing irSensing(phases, queue);
static BreakBeamDriver beam(queue, irSensing);
static IrRecorder irRecorder(irSensing, config);
static uint16_t irValue[IrSensing::CHANNELS];   // what each ball sensor reads over the room's light
static size_t irStarts = 0;                     // the phases' starts fed so far
static FakePort port;

static GameInterpreter freePlay(FREE_PLAY_ID, FREE_PLAY_TITLE, defineFreePlay);
static Game* const TEST_GAMES[] = {&freePlay};

// three playfield lamps of one LED each on chain A, which the lights' station lights one by one
const uint16_t LAMP_LEDS[] = {0, 1, 2};
const Lamps::LampSettings PLAYFIELD_LAMPS[] = {
    {"first", Lamps::Group::PLAYFIELD_LOWER, &LAMP_LEDS[0], 1},
    {"second", Lamps::Group::PLAYFIELD_LOWER, &LAMP_LEDS[1], 1},
    {"third", Lamps::Group::PLAYFIELD_LOWER, &LAMP_LEDS[2], 1},
};
constexpr uint16_t PLAYFIELD_LAMP_COUNT = sizeof PLAYFIELD_LAMPS / sizeof PLAYFIELD_LAMPS[0];

// Places the playfield lamps on chain A and starts the lamps and their driver.
static void startLamps() {
    Lamps::Settings groups;
    groups.of(Lamps::Group::PLAYFIELD_LOWER).chain = 0;
    groups.of(Lamps::Group::PLAYFIELD_LOWER).leds = PLAYFIELD_LAMP_COUNT;
    groups.lamps = PLAYFIELD_LAMPS;
    groups.lampCount = PLAYFIELD_LAMP_COUNT;
    Lighting::Settings settings;
    Lamps::chainLeds(groups, settings.leds);
    lighting.configure(settings);
    lamps.configure(groups);
    lighting.begin();
    lamps.begin();
}

// The time of the next tick.
static uint32_t nextTickUs = 0;

// Moves the time on by @p us, and runs the driver tick at every period on the way.
static void advance(uint32_t us) {
    const uint32_t timeUs = GPT2_CNT + us;
    uint32_t leftUs = us;
    while (nextTickUs - GPT2_CNT <= leftUs) {
        leftUs -= nextTickUs - GPT2_CNT;
        GPT2_CNT = nextTickUs;
        fakeMillis = GPT2_CNT / US_PER_MS;
        if (fakeTimers.running != nullptr) {
            fakeTimers.running->fire();
        }
        nextTickUs += PERIOD_US;
    }
    GPT2_CNT = timeUs;
    fakeMillis = GPT2_CNT / US_PER_MS;
}

// Feeds the ball sensors one phase in the read order the IR driver started the phases with.
static void irPhase(bool lit) {
    uint16_t readings[IrSensing::CHANNELS] = {};
    const uint8_t count = uint8_t(phases.inputs.size());
    for (uint8_t at = 0; at < count; ++at) {
        readings[at] = lit ? uint16_t(IR_DARK + irValue[phases.inputs[at]]) : IR_DARK;
    }
    advance(phases.phasesUs.back());
    phases.feed(lit, readings, count);
}

// Feeds the ball sensors a lit phase and the dark phase that closes its cycle.
static void irCycle() {
    if (!phases.running) {
        return;
    }
    if (irStarts != phases.phasesUs.size()) {
        irStarts = phases.phasesUs.size();
        irPhase(false);
    }
    irPhase(true);
    irPhase(false);
}

// The solenoid driver's busy wait at its start: the time moves on, and the tick runs.
static void wait(uint32_t us) {
    advance(us);
}

// The machine a test runs on: the host, the stack of the host's pages and the operator test.
struct Rig {
    GameHost host;
    PageStack stack;
    OperatorTest test{host,
                      {coils, servo, rotary, beam, toggle, irRecorder, lamps, sounds, files, config,
                       port, &logger}};
    lv_obj_t* layer = nullptr;

    /// @param lights  The host's lights, none where the test looks at no show.
    explicit Rig(HostLights* lights = nullptr) : host(machine, {nullptr, nullptr, lights}) {
        layer = lv_obj_create(lv_screen_active());
        stack.begin(layer, nullptr);
        host.begin(TEST_GAMES, 1, false, false);
        pass();
        port.answers.clear();
    }
    ~Rig() {
        stack.clear();
        test.update();
        lv_obj_delete(layer);
    }

    // Runs one pass of the main loop.
    void pass() {
        advance(PASS_US);
        service.serveAll();
        host.update(GPT2_CNT);
        stack.update();
        test.update();
        irRecorder.update();
        screen.render();
    }

    // Feeds the cycles a measurement of the ball sensors takes and hands its readings over.
    void measureIr() {
        for (uint32_t i = 0; i < IrSensing::CAL_READINGS; ++i) {
            irCycle();
        }
        passFor(Station::REFRESH_MS * 2);
    }

    // Runs passes for at least @p ms.
    void passFor(uint32_t ms) {
        for (uint32_t t = 0; t < ms * US_PER_MS; t += PASS_US) {
            pass();
        }
    }

    // Presses a widget of the page on top, as a tap on it does.
    void press(const char* widget) {
        const Station* s = static_cast<const Station*>(stack.top());
        lv_obj_t* o = s->shown().built().object(widget);
        TEST_ASSERT_NOT_NULL_MESSAGE(o, widget);
        lv_obj_send_event(o, LV_EVENT_CLICKED, nullptr);
        pass();
    }

    // Presses the tile of a coil on the coils' page.
    void choose(int32_t coil) {
        static_cast<Station*>(stack.top())->take(SolenoidsTestView::CHOOSE, coil);
        pass();
    }
};

void setUp() {
    static bool begun = false;
    if (!begun) {
        begun = true;
        GPT2_CNT = BEGIN_US;
        nextTickUs = BEGIN_US + PERIOD_US;
        fakeWait = wait;
        logger.begin(LogFileStart{}, LogFileStart{});
        service.mount();
        card.files[Config::PATH] = CONFIG;
        config.begin();
        IrChannelEntry entries[IrSensing::CHANNELS];
        irSensing.configure(entries, irChannels(config, entries));
        std::fill(std::begin(irValue), std::end(irValue), IR_CLEAR);
        phases.onIdle = irCycle;
        audio.begin();
        sounds.begin();
        screen.begin();
        player.begin();
        TEST_ASSERT_TRUE(coils.begin());
        servo.begin();
        TEST_ASSERT_TRUE(irSensing.begin());
        irRecorder.begin();
    }
    // Every coil is cool, and the servo stands.
    advance(SolenoidDriver::PULL_MAX_MS * US_PER_MS + SolenoidDriver::COOL_US);
    coils.configure(solenoidSettings(config));
    servo.moves = 0;
    port.answers.clear();
}

void tearDown() {}

// start: refused while a game runs, on its menu otherwise, and the host held until the last page
// goes.
static void testStart() {
    Rig rig;
    rig.host.launch(freePlay);
    for (uint32_t i = 0; i < MOST_PASSES && rig.host.game() == nullptr; ++i) {
        rig.pass();
    }
    TEST_ASSERT_NOT_NULL(rig.host.game());
    TEST_ASSERT_FALSE(rig.test.openMenu(rig.stack));
    TEST_ASSERT_FALSE(rig.test.running());
    TEST_ASSERT_TRUE(rig.stack.empty());
    rig.host.stop();
    rig.pass();
    TEST_ASSERT_TRUE(rig.test.openMenu(rig.stack));
    TEST_ASSERT_TRUE(rig.test.running());
    TEST_ASSERT_TRUE(rig.host.testing());
    TEST_ASSERT_TRUE(rig.stack.top()->stage() == HostStage::TEST_MENU);
    rig.passFor(100);
    TEST_ASSERT_TRUE(rig.host.testing());
    TEST_ASSERT_TRUE(rig.test.leaveTop());
    TEST_ASSERT_TRUE(rig.stack.empty());
    TEST_ASSERT_FALSE(rig.test.running());
    TEST_ASSERT_FALSE(rig.host.testing());
    TEST_ASSERT_FALSE(rig.test.leaveTop());
}

// stations: a tile with a station opens it over the menu, and one without opens nothing.
static void testStations() {
    Rig rig;
    TEST_ASSERT_TRUE(rig.test.hasStation(SOLENOIDS_TILE));
    TEST_ASSERT_FALSE(rig.test.hasStation(SPEAKER_TILE));
    TEST_ASSERT_TRUE(rig.test.hasStation(BALL_SENSORS_TILE));
    // The screen's tile opens the touch calibration once the host's screens name it.
    TEST_ASSERT_FALSE(rig.test.hasStation(SCREEN_TILE));
    uint32_t calibrations = 0;
    rig.test.calibrateWith([](void* c) { ++*static_cast<uint32_t*>(c); }, &calibrations);
    TEST_ASSERT_TRUE(rig.test.hasStation(SCREEN_TILE));
    TEST_ASSERT_FALSE(rig.test.hasStation(deviceTiles::COUNT));
    TEST_ASSERT_TRUE(rig.test.openMenu(rig.stack));
    TEST_ASSERT_FALSE(rig.test.openStation(rig.stack, SPEAKER_TILE));
    TEST_ASSERT_TRUE(rig.stack.top()->stage() == HostStage::TEST_MENU);
    TEST_ASSERT_TRUE(rig.test.openStation(rig.stack, SOLENOIDS_TILE));
    TEST_ASSERT_TRUE(rig.stack.top()->stage() == HostStage::TEST_STATION);
    TEST_ASSERT_EQUAL_STRING("solenoids-test-view",
                             static_cast<const Station*>(rig.stack.top())->shown().layout());
    // Back leads to the menu, and the test still runs.
    TEST_ASSERT_TRUE(rig.test.leaveTop());
    TEST_ASSERT_TRUE(rig.stack.top()->stage() == HostStage::TEST_MENU);
    TEST_ASSERT_TRUE(rig.test.running());
    TEST_ASSERT_TRUE(rig.test.openStation(rig.stack, SCREEN_TILE));
    TEST_ASSERT_EQUAL_UINT32(1, calibrations);
    TEST_ASSERT_TRUE(rig.stack.top()->stage() == HostStage::TEST_MENU);
}

// exclusion: one pull at a time, the servo and the coils never together, and neither while armed.
static void testExclusion() {
    Rig rig;
    TEST_ASSERT_TRUE(rig.test.openMenu(rig.stack));
    const char* refused = "";
    TEST_ASSERT_TRUE(rig.test.fire(0, refused));
    // The next pull and the servo wait for the pull and its cool-down.
    TEST_ASSERT_FALSE(rig.test.fire(1, refused));
    TEST_ASSERT_EQUAL_STRING("A coil still pulls or cools", refused);
    const uint32_t movesBefore = servo.moves;
    TEST_ASSERT_FALSE(rig.test.moveServo(ServoDriver::Position::END, refused));
    TEST_ASSERT_EQUAL_UINT32(movesBefore, servo.moves);
    advance(coils.pullMs(0) * US_PER_MS + SolenoidDriver::COOL_US);
    // The servo moves, and a coil waits for its travel.
    TEST_ASSERT_TRUE(rig.test.moveServo(ServoDriver::Position::END, refused));
    TEST_ASSERT_EQUAL_UINT32(movesBefore + 1, servo.moves);
    TEST_ASSERT_FALSE(rig.test.fire(1, refused));
    TEST_ASSERT_EQUAL_STRING("The separator still moves", refused);
    advance(servo.travelMs() * US_PER_MS);
    // Armed, neither the coils nor the servo move.
    rig.test.arm(true);
    TEST_ASSERT_TRUE(coils.isArmed());
    TEST_ASSERT_FALSE(rig.test.fire(1, refused));
    TEST_ASSERT_EQUAL_STRING("Disarm the bumpers first", refused);
    TEST_ASSERT_FALSE(rig.test.moveServo(ServoDriver::Position::START, refused));
    TEST_ASSERT_EQUAL_STRING("Disarm the bumpers first", refused);
    rig.test.arm(false);
    TEST_ASSERT_FALSE(coils.isArmed());
    TEST_ASSERT_TRUE(rig.test.fire(1, refused));
    // A contact's pull counts as the last pull.
    advance(coils.pullMs(1) * US_PER_MS + SolenoidDriver::COOL_US);
    rig.test.watch({GPT2_CNT, DriverEventType::SOLENOID_HIT, 2, 0});
    TEST_ASSERT_FALSE(rig.test.fire(3, refused));
    advance(coils.pullMs(2) * US_PER_MS + SolenoidDriver::COOL_US);
    TEST_ASSERT_TRUE(rig.test.fire(3, refused));
}

/// Gets the coils that are on, bit 0 for coil 0, from their trigger pins.
static uint8_t coilsOn() {
    uint8_t on = 0;
    for (uint8_t c = 0; c < SolenoidDriver::COILS; ++c) {
        on = uint8_t(on | (fakeOutputs[pins::SOLENOID_TRIGGERS[c]] << c));
    }
    return on;
}

// together: BUMPERS and FIRE pull several coils at once and hold the next pull back for the longest
// of them, and no coil, a fourth coil and armed contacts are refused.
static void testTogether() {
    Rig rig;
    SolenoidDriver::Settings uneven;
    uneven.pullMs[0] = 20;
    uneven.pullMs[1] = 80;
    uneven.pullMs[2] = 40;
    coils.configure(uneven);
    TEST_ASSERT_TRUE(rig.test.openMenu(rig.stack));
    TEST_ASSERT_TRUE(rig.test.openStation(rig.stack, SOLENOIDS_TILE));
    rig.pass();
    const TestView& view = static_cast<const Station*>(rig.stack.top())->shown();
    TEST_ASSERT_EQUAL_HEX8(0, coilsOn());
    rig.press("bumpers");
    TEST_ASSERT_EQUAL_HEX8(0b0111, coilsOn());
    // The shortest pull ends, and the longest still holds the next one back.
    advance((uneven.pullMs[0] + 1) * US_PER_MS + SolenoidDriver::COOL_US);
    TEST_ASSERT_EQUAL_HEX8(0b0110, coilsOn());
    const char* refused = "";
    TEST_ASSERT_FALSE(rig.test.fireTogether(0b0011, refused));
    TEST_ASSERT_EQUAL_STRING("A coil still pulls or cools", refused);
    TEST_ASSERT_FALSE(rig.test.fire(SCOOP_COIL, refused));
    advance(uneven.pullMs[1] * US_PER_MS + SolenoidDriver::COOL_US);
    TEST_ASSERT_EQUAL_HEX8(0, coilsOn());
    // Coil 0 is chosen at first. With coil 2 beside it, FIRE pulls the two and PLUS steps both.
    rig.choose(2);
    rig.press("plus");
    TEST_ASSERT_EQUAL_UINT32(uneven.pullMs[0] + 1, coils.pullMs(0));
    TEST_ASSERT_EQUAL_UINT32(uneven.pullMs[1], coils.pullMs(1));
    TEST_ASSERT_EQUAL_UINT32(uneven.pullMs[2] + 1, coils.pullMs(2));
    rig.press("fire");
    TEST_ASSERT_EQUAL_HEX8(0b0101, coilsOn());
    advance(coils.pullMs(2) * US_PER_MS + SolenoidDriver::COOL_US);
    rig.passFor(Station::REFRESH_MS * 2);
    TEST_ASSERT_EQUAL_INT32(2, view.number("hits.0"));
    TEST_ASSERT_EQUAL_INT32(1, view.number("hits.1"));
    TEST_ASSERT_EQUAL_INT32(2, view.number("hits.2"));
    TEST_ASSERT_EQUAL_INT32(0, view.number("hits.3"));
    // A fourth coil is more than the supply carries.
    rig.choose(1);
    rig.choose(SCOOP_COIL);
    rig.press("fire");
    TEST_ASSERT_EQUAL_HEX8(0, coilsOn());
    TEST_ASSERT_EQUAL_STRING("At most three coils at once", view.text("note"));
    // A second press drops a coil, and with none left FIRE pulls nothing.
    for (int32_t c = 0; c < int32_t(SolenoidDriver::COILS); ++c) {
        rig.choose(c);
    }
    rig.press("fire");
    TEST_ASSERT_EQUAL_HEX8(0, coilsOn());
    TEST_ASSERT_EQUAL_STRING("Choose a coil first", view.text("note"));
    // Armed, no bumper pulls, and the page counts none.
    rig.test.arm(true);
    rig.press("bumpers");
    TEST_ASSERT_EQUAL_HEX8(0, coilsOn());
    rig.passFor(Station::REFRESH_MS * 2);
    TEST_ASSERT_EQUAL_INT32(2, view.number("hits.0"));
    TEST_ASSERT_TRUE(rig.test.leaveTop());
    coils.configure(solenoidSettings(config));
}

// lights: the host's show plays on every page of the test but the lights' station.
static void testLights() {
    HostLights lights(lamps);
    Rig rig(&lights);
    rig.test.usePages(rig.stack);
    rig.pass();
    TEST_ASSERT_EQUAL_STRING(HostLights::HOST_SHOW, lights.playing());
    rig.test.command("TEST OPEN solenoids");
    rig.pass();
    TEST_ASSERT_TRUE(rig.test.running());
    TEST_ASSERT_EQUAL_STRING(HostLights::HOST_SHOW, lights.playing());
    rig.test.command("TEST OPEN lights");
    rig.pass();
    TEST_ASSERT_EQUAL_STRING("", lights.playing());
    rig.test.command("TEST OPEN separator");
    rig.pass();
    TEST_ASSERT_EQUAL_STRING(HostLights::HOST_SHOW, lights.playing());
    // Closing the test from the lights' station brings the show back as well.
    rig.test.command("TEST OPEN lights");
    rig.pass();
    TEST_ASSERT_EQUAL_STRING("", lights.playing());
    rig.test.command("TEST CLOSE");
    rig.pass();
    TEST_ASSERT_FALSE(rig.test.running());
    TEST_ASSERT_EQUAL_STRING(HostLights::HOST_SHOW, lights.playing());
    lights.stop();
}

// arm-timeout: the contacts disarm by themselves ARM_MS after ARM.
static void testArmTimeout() {
    Rig rig;
    TEST_ASSERT_TRUE(rig.test.openMenu(rig.stack));
    rig.test.arm(true);
    TEST_ASSERT_EQUAL_UINT32(OperatorTest::ARM_MS, rig.test.armedLeftMs());
    rig.passFor(OperatorTest::ARM_MS / 2);
    TEST_ASSERT_TRUE(coils.isArmed());
    TEST_ASSERT_TRUE(rig.test.armedLeftMs() <= OperatorTest::ARM_MS / 2);
    TEST_ASSERT_TRUE(rig.test.armedLeftMs() > 0);
    rig.passFor(OperatorTest::ARM_MS / 2 + 1);
    TEST_ASSERT_FALSE(coils.isArmed());
    TEST_ASSERT_EQUAL_UINT32(0, rig.test.armedLeftMs());
}

// coils-page: PLUS steps the chosen coil, SAVE writes every pull time into the config, and an
// unsaved pull time goes back to the config's when the page is left.
static void testCoilsPage() {
    Rig rig;
    TEST_ASSERT_TRUE(rig.test.openMenu(rig.stack));
    TEST_ASSERT_TRUE(rig.test.openStation(rig.stack, SOLENOIDS_TILE));
    rig.pass();
    const uint32_t saved = coils.pullMs(0);
    rig.press("plus");
    TEST_ASSERT_EQUAL_UINT32(saved + 1, coils.pullMs(0));
    rig.passFor(Station::REFRESH_MS * 2);
    const TestView& view = static_cast<const Station*>(rig.stack.top())->shown();
    TEST_ASSERT_EQUAL_INT32(int32_t(saved + 1), view.number("pull.0"));
    TEST_ASSERT_EQUAL_INT32(1, view.number("unsaved"));
    rig.press("save");
    TEST_ASSERT_EQUAL_DOUBLE(
        saved + 1, config.get(ConfigKey::SOLENOID_PULL_MS_0, 0.0, 0, SolenoidDriver::PULL_MAX_MS));
    rig.passFor(Station::REFRESH_MS * 2);
    TEST_ASSERT_EQUAL_INT32(0, view.number("unsaved"));
    // A further step stays unsaved and goes when the page is left.
    rig.press("plus");
    TEST_ASSERT_EQUAL_UINT32(saved + 2, coils.pullMs(0));
    TEST_ASSERT_TRUE(rig.test.leaveTop());
    TEST_ASSERT_EQUAL_UINT32(saved + 1, coils.pullMs(0));
    // The config goes back to the pull time it held.
    TEST_ASSERT_TRUE(config.set(ConfigKey::SOLENOID_PULL_MS_0, saved));
    coils.configure(solenoidSettings(config));
}

// finish: the last page's end disarms, parks the servo once no coil pulls, and hands the machine
// back to the host.
static void testFinish() {
    Rig rig;
    TEST_ASSERT_TRUE(rig.test.openMenu(rig.stack));
    TEST_ASSERT_TRUE(rig.test.openStation(rig.stack, SOLENOIDS_TILE));
    const char* refused = "";
    TEST_ASSERT_TRUE(rig.test.fire(0, refused));
    rig.test.arm(true);
    const uint32_t movesBefore = servo.moves;
    TEST_ASSERT_TRUE(rig.test.leaveTop());
    TEST_ASSERT_TRUE(rig.test.leaveTop());
    TEST_ASSERT_FALSE(rig.test.running());
    TEST_ASSERT_FALSE(rig.host.testing());
    TEST_ASSERT_FALSE(coils.isArmed());
    // The servo waits for the pull and its cool-down, then goes to its start.
    rig.pass();
    TEST_ASSERT_EQUAL_UINT32(movesBefore, servo.moves);
    rig.passFor((coils.pullMs(0) * US_PER_MS + SolenoidDriver::COOL_US) / US_PER_MS + 1);
    TEST_ASSERT_EQUAL_UINT32(movesBefore + 1, servo.moves);
    TEST_ASSERT_TRUE(servo.position() == ServoDriver::Position::START);
}

// cleared: a stack cleared under the test ends it.
static void testCleared() {
    Rig rig;
    TEST_ASSERT_TRUE(rig.test.openMenu(rig.stack));
    rig.test.arm(true);
    rig.stack.clear();
    rig.pass();
    TEST_ASSERT_FALSE(rig.test.running());
    TEST_ASSERT_FALSE(rig.host.testing());
    TEST_ASSERT_FALSE(coils.isArmed());
}

// value lines: the page's values as a line and each change, TEST END while no page shows, nothing
// after STOP.
static void testValueLines() {
    Rig rig;
    rig.test.command("TEST WATCH");
    rig.pass();
    TEST_ASSERT_EQUAL_UINT32(1, port.answers.size());
    TEST_ASSERT_EQUAL_STRING("TEST END\n", port.answers[0].c_str());
    // Nothing changed, nothing is sent.
    rig.passFor(Station::REFRESH_MS * 2);
    TEST_ASSERT_EQUAL_UINT32(1, port.answers.size());
    TEST_ASSERT_TRUE(rig.test.openMenu(rig.stack));
    rig.passFor(Station::REFRESH_MS * 2);
    TEST_ASSERT_EQUAL_UINT32(2, port.answers.size());
    const std::string& menu = port.answers[1];
    TEST_ASSERT_EQUAL_INT(0, menu.rfind("TEST test-menu-view\t", 0));
    TEST_ASSERT_EQUAL_CHAR('\n', menu.back());
    TEST_ASSERT_TRUE(menu.find("\tbulb.2=") != std::string::npos);
    // A report lights the coils' bulb, which changes the line.
    rig.test.watch({GPT2_CNT, DriverEventType::SOLENOID_HIT, 0, 0});
    rig.passFor(Station::REFRESH_MS * 2);
    TEST_ASSERT_EQUAL_UINT32(3, port.answers.size());
    char lit[16];
    snprintf(lit, sizeof lit, "\tbulb.2=%d\t", int(controls::Light::LIT));
    TEST_ASSERT_TRUE(port.answers[2].find(lit) != std::string::npos);
    // Without a page the line says so, and STOP ends the lines.
    TEST_ASSERT_TRUE(rig.test.leaveTop());
    rig.passFor(Station::REFRESH_MS * 2);
    TEST_ASSERT_EQUAL_STRING("TEST END\n", port.answers.back().c_str());
    rig.test.command("TEST STOP");
    const size_t sent = port.answers.size();
    TEST_ASSERT_TRUE(rig.test.openMenu(rig.stack));
    rig.passFor(Station::REFRESH_MS * 2);
    TEST_ASSERT_EQUAL_UINT32(sent, port.answers.size());
    rig.test.command("TEST NOW");
    TEST_ASSERT_EQUAL_STRING("TEST FAIL unknown command\n", port.answers.back().c_str());
}

// Gets the layout of the station on top, "" where no station is on top.
static std::string topLayout(const PageStack& stack) {
    const Page* top = stack.top();
    if (top == nullptr || top->stage() != HostStage::TEST_STATION) {
        return "";
    }
    return static_cast<const Station*>(top)->shown().layout();
}

// commands: the computer opens a station, presses its buttons, opens the next one in its place
// and closes the test.
static void testCommands() {
    Rig rig;
    rig.test.usePages(rig.stack);
    rig.test.command("TEST PRESS fire");
    TEST_ASSERT_EQUAL_STRING("TEST FAIL no station shows\n", port.answers.back().c_str());
    rig.test.command("TEST OPEN speaker");
    TEST_ASSERT_EQUAL_STRING("TEST FAIL no station of that device\n", port.answers.back().c_str());
    TEST_ASSERT_FALSE(rig.test.running());
    // The coils' station opens on the host's pages and starts the test.
    rig.test.command("TEST OPEN solenoids");
    rig.pass();
    TEST_ASSERT_TRUE(rig.test.running());
    TEST_ASSERT_EQUAL_STRING("solenoids-test-view", topLayout(rig.stack).c_str());
    const auto& view = static_cast<const Station*>(rig.stack.top())->shown();
    // A press with its item drops coil 0 from the choice and takes coil 2 in, and FIRE pulls it.
    rig.test.command("TEST PRESS choose 0");
    rig.test.command("TEST PRESS choose 2");
    rig.passFor(Station::REFRESH_MS * 2);
    TEST_ASSERT_EQUAL_INT32(1, view.number("chosen.2"));
    TEST_ASSERT_EQUAL_INT32(0, view.number("chosen.0"));
    rig.test.command("TEST PRESS fire");
    rig.passFor(Station::REFRESH_MS * 2);
    TEST_ASSERT_EQUAL_INT32(1, view.number("hits.2"));
    TEST_ASSERT_EQUAL_INT32(0, view.number("hits.0"));
    // The computer's presses for one coil leave the choice as it is, and pass over a coil past the
    // last.
    const int32_t pull = view.number("pull.1");
    rig.test.command("TEST PRESS longer 1");
    rig.test.command("TEST PRESS longer 1");
    rig.test.command("TEST PRESS shorter 1");
    rig.test.command("TEST PRESS longer 9");
    rig.test.command("TEST PRESS fire_coil 1");
    rig.passFor(Station::REFRESH_MS * 2);
    TEST_ASSERT_EQUAL_INT32(pull + 1, view.number("pull.1"));
    TEST_ASSERT_EQUAL_INT32(1, view.number("hits.1"));
    TEST_ASSERT_EQUAL_INT32(1, view.number("hits.2"));
    TEST_ASSERT_EQUAL_INT32(1, view.number("chosen.2"));
    TEST_ASSERT_EQUAL_INT32(0, view.number("chosen.1"));
    rig.test.command("TEST PRESS boom");
    TEST_ASSERT_EQUAL_STRING("TEST FAIL no such action on this station\n",
                             port.answers.back().c_str());
    // The next station takes the place of the coils' station, and the test runs on.
    rig.test.command("TEST OPEN separator");
    rig.pass();
    TEST_ASSERT_TRUE(rig.test.running());
    TEST_ASSERT_EQUAL_STRING("separator-test-view", topLayout(rig.stack).c_str());
    rig.stack.pop();
    TEST_ASSERT_TRUE(rig.stack.empty());
    rig.test.command("TEST OPEN separator");
    rig.test.command("TEST OPEN separator");
    rig.pass();
    TEST_ASSERT_EQUAL_STRING("separator-test-view", topLayout(rig.stack).c_str());
    // SINGLE with a lamp's place lights that lamp, and a place past the last changes nothing.
    rig.test.command("TEST OPEN lights");
    rig.test.command("TEST PRESS single 2");
    rig.passFor(Station::REFRESH_MS * 2);
    const auto& lightsView = static_cast<const Station*>(rig.stack.top())->shown();
    TEST_ASSERT_EQUAL_INT32(2, lightsView.number("place"));
    TEST_ASSERT_EQUAL_STRING("second", lightsView.text("lamp"));
    rig.test.command("TEST PRESS single 9");
    rig.passFor(Station::REFRESH_MS * 2);
    TEST_ASSERT_EQUAL_INT32(2, lightsView.number("place"));
    TEST_ASSERT_EQUAL_INT32(0, lightsView.number("strip"));
    // STRIP with a strip's number lights that strip, and a number past the last changes nothing.
    rig.test.command("TEST PRESS strip 3");
    rig.passFor(Station::REFRESH_MS * 2);
    TEST_ASSERT_EQUAL_INT32(3, lightsView.number("strip"));
    TEST_ASSERT_EQUAL_STRING("strip", lightsView.text("mode"));
    TEST_ASSERT_EQUAL_STRING("", lightsView.text("lamp"));
    rig.test.command("TEST PRESS strip 4");
    rig.passFor(Station::REFRESH_MS * 2);
    TEST_ASSERT_EQUAL_INT32(3, lightsView.number("strip"));
    // The drain beam's station shows the beam clear while nothing breaks it.
    rig.test.command("TEST OPEN drain-beam");
    rig.passFor(Station::REFRESH_MS * 2);
    const auto& beamView = static_cast<const Station*>(rig.stack.top())->shown();
    TEST_ASSERT_EQUAL_INT32(1, beamView.number("clear"));
    TEST_ASSERT_EQUAL_INT32(0, beamView.number("ball"));
    // CLOSE leaves every page of the test and ends it.
    TEST_ASSERT_TRUE(rig.test.openStation(rig.stack, CARD_TILE));
    rig.test.command("TEST CLOSE");
    rig.pass();
    TEST_ASSERT_TRUE(rig.stack.empty());
    TEST_ASSERT_FALSE(rig.test.running());
    TEST_ASSERT_FALSE(rig.host.testing());
    // During a game no station opens.
    rig.host.launch(freePlay);
    for (uint32_t i = 0; i < MOST_PASSES && rig.host.game() == nullptr; ++i) {
        rig.pass();
    }
    TEST_ASSERT_NOT_NULL(rig.host.game());
    rig.test.command("TEST OPEN solenoids");
    TEST_ASSERT_EQUAL_STRING("TEST FAIL a game runs\n", port.answers.back().c_str());
    TEST_ASSERT_FALSE(rig.test.running());
    rig.host.stop();
    rig.pass();
}

// ball-sensors: the station shows each sensor, and the computer records the sensors through it.
static void testBallSensors() {
    Rig rig;
    rig.test.usePages(rig.stack);
    rig.test.command("TEST OPEN ball-sensors");
    irCycle();
    rig.passFor(Station::REFRESH_MS * 2);
    TEST_ASSERT_EQUAL_STRING("ball-sensors-test-view", topLayout(rig.stack).c_str());
    const auto& view = static_cast<const Station*>(rig.stack.top())->shown();
    TEST_ASSERT_EQUAL_INT32(2, view.number("sensors"));
    TEST_ASSERT_EQUAL_STRING("Scoop", view.text("name.0"));
    TEST_ASSERT_EQUAL_STRING("Sensor 9", view.text("name.1"));
    TEST_ASSERT_EQUAL_INT32(IR_CLEAR, view.number("value.1"));
    TEST_ASSERT_EQUAL_INT32(1, view.number("chosen.0"));
    TEST_ASSERT_EQUAL_INT32(4, view.number("channel"));
    // A ball needs the clear track first.
    rig.test.command("TEST PRESS ball 0");
    rig.pass();
    TEST_ASSERT_EQUAL_STRING("Measure the clear track first", view.text("note"));
    rig.test.command("TEST PRESS clear");
    rig.passFor(Station::REFRESH_MS * 2);
    TEST_ASSERT_EQUAL_INT32(1, view.number("measuring"));
    rig.measureIr();
    TEST_ASSERT_EQUAL_INT32(0, view.number("measuring"));
    TEST_ASSERT_EQUAL_INT32(1, view.number("cleared"));
    // A ball moves channel 4 by 80 steps and channel 9 by 30, so the read order stands.
    const uint16_t balls[][2] = {{4, 100}, {9, 50}};
    for (unsigned place = 0; place < 2; ++place) {
        irValue[balls[place][0]] = balls[place][1];
        char press[24];
        snprintf(press, sizeof press, "TEST PRESS ball %u", place);
        rig.test.command(press);
        rig.pass();
        TEST_ASSERT_EQUAL_INT32(2, view.number("measuring"));
        rig.measureIr();
        irValue[balls[place][0]] = IR_CLEAR;
    }
    // The last ball chose channel 9, whose levels come in tenths of a step.
    TEST_ASSERT_EQUAL_INT32(9, view.number("channel"));
    TEST_ASSERT_EQUAL_INT32(200, view.number("rec_clear"));
    TEST_ASSERT_EQUAL_INT32(500, view.number("rec_ball"));
    TEST_ASSERT_EQUAL_INT32(int32_t(IrRecorder::Pair::MEASURED), view.number("pair.0"));
    rig.test.command("TEST PRESS save 0");
    rig.passFor(Station::REFRESH_MS * 2);
    TEST_ASSERT_EQUAL_STRING("Saved for the next start", view.text("note"));
    TEST_ASSERT_EQUAL_INT32(int32_t(IrRecorder::Pair::SAVED), view.number("pair.0"));
    rig.test.command("TEST PRESS save 5");
    rig.pass();
    TEST_ASSERT_EQUAL_STRING("No such sensor", view.text("note"));
    rig.test.command("TEST PRESS order");
    rig.passFor(Station::REFRESH_MS * 2);
    TEST_ASSERT_EQUAL_STRING("The order stands, saved", view.text("note"));
    TEST_ASSERT_EQUAL_INT32(int32_t(IrRecorder::Pair::SAVED), view.number("pair.1"));
    TEST_ASSERT_EQUAL_DOUBLE(
        100, config.get("ir.channels.0.ball_build", 0, IrPhases::FULL_SCALE).value_or(-1));
    TEST_ASSERT_EQUAL_DOUBLE(
        50, config.get("ir.channels.1.ball_build", 0, IrPhases::FULL_SCALE).value_or(-1));
    TEST_ASSERT_TRUE(card.files[Config::PATH].find("ball_build: 50") != std::string::npos);
    rig.test.command("TEST CLOSE");
    rig.pass();
}

// "STATUS WATCH" sends the tiles and the live values as a line, a further line only once a value
// changes, beside the test as well, and "STATUS STOP" ends the lines.
static void testStatusLines() {
    Rig rig;
    rig.test.usePages(rig.stack);
    StatusLines status(rig.host, {coils, servo, rotary, beam, toggle, irRecorder, lamps, sounds,
                                  files, config, port, &logger, &contacts});
    status.command("STATUS WATCH");
    status.update();
    TEST_ASSERT_EQUAL_UINT32(1, port.answers.size());
    const std::string first = port.answers[0];
    TEST_ASSERT_EQUAL_UINT32(0, first.find("STATUS\ttile.0="));
    TEST_ASSERT_TRUE(first.find("\ttile.10=") != std::string::npos);
    TEST_ASSERT_TRUE(first.find("\tbeam=0\t") != std::string::npos);
    TEST_ASSERT_TRUE(first.find("\tpulls.3=") != std::string::npos);
    TEST_ASSERT_TRUE(first.find("\tservo=0\t") != std::string::npos);
    TEST_ASSERT_TRUE(first.find("\tcontacts=0\tclosures=0\tlast_closed=0\t") != std::string::npos);
    // Channel 9 reads its clear value, and channel 4 stands in the line.
    TEST_ASSERT_TRUE(first.find("\tir.9=0\t") != std::string::npos);
    TEST_ASSERT_TRUE(first.find("\tir.4=") != std::string::npos);
    TEST_ASSERT_TRUE(first.find("\ttesting=0\n") != std::string::npos);
    rig.passFor(StatusLines::PERIOD_MS * 2);
    status.update();
    TEST_ASSERT_EQUAL_UINT32(1, port.answers.size());
    rig.test.command("TEST OPEN drain-beam");
    rig.passFor(StatusLines::PERIOD_MS * 2);
    status.update();
    TEST_ASSERT_EQUAL_UINT32(2, port.answers.size());
    TEST_ASSERT_TRUE(port.answers[1].find("\ttesting=1\n") != std::string::npos);
    status.command("STATUS STOP");
    rig.test.command("TEST CLOSE");
    rig.passFor(StatusLines::PERIOD_MS * 2);
    status.update();
    TEST_ASSERT_EQUAL_UINT32(2, port.answers.size());
    status.command("STATUS NOW");
    TEST_ASSERT_EQUAL_STRING("STATUS FAIL unknown command\n", port.answers.back().c_str());
}

static void testTargetsTile() {
    Device devices[2] = {};
    TEST_ASSERT_EQUAL_UINT8(2, deviceTiles::devices(deviceTiles::TARGETS, devices));
    TEST_ASSERT_TRUE(devices[0] == Device::CONTACTS);
    TEST_ASSERT_TRUE(devices[1] == Device::HIT_TARGETS);
    FailedDevices f;
    TEST_ASSERT_FALSE(deviceTiles::failed(f, deviceTiles::TARGETS));
    f.set(Device::HIT_TARGETS, 4, 0);
    TEST_ASSERT_TRUE(deviceTiles::failed(f, deviceTiles::TARGETS));
    TEST_ASSERT_TRUE(deviceTiles::firstFailed(f, deviceTiles::TARGETS) == Device::HIT_TARGETS);
    TEST_ASSERT_TRUE(deviceTiles::light(f, deviceTiles::TARGETS) == controls::Light::FAILED);
    // A tile goes dark once the machine lacks each of its devices.
    f.clear(Device::HIT_TARGETS, 4);
    deviceMonitor.leaveOut(Device::CONTACTS);
    TEST_ASSERT_TRUE(deviceTiles::light(f, deviceTiles::TARGETS) == controls::Light::UNCONFIRMED);
    deviceMonitor.leaveOut(Device::HIT_TARGETS);
    TEST_ASSERT_TRUE(deviceTiles::light(f, deviceTiles::TARGETS) == controls::Light::UNLIT);
}

int main() {
    bus.missing = SECOND_EXPANDER;
    startLamps();
    UNITY_BEGIN();
    RUN_TEST(testStart);
    RUN_TEST(testStations);
    RUN_TEST(testExclusion);
    RUN_TEST(testTogether);
    RUN_TEST(testLights);
    RUN_TEST(testArmTimeout);
    RUN_TEST(testCoilsPage);
    RUN_TEST(testFinish);
    RUN_TEST(testCleared);
    RUN_TEST(testValueLines);
    RUN_TEST(testCommands);
    RUN_TEST(testBallSensors);
    RUN_TEST(testStatusLines);
    RUN_TEST(testTargetsTile);
    return UNITY_END();
}
