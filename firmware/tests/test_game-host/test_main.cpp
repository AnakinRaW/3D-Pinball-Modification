// Tests on the computer the game host with the test games a and b, which note every call the host
// makes to them, and with fake components that take the driver events of one type. The screen,
// the sounds, the lamps and the video player run on the computer tests' fakes and a fake card in
// memory.
//
//   lifecycle    a game whose done() is true moves through its phases and starts anew
//   stopped      before a game runs, no game gets a call
//   dispatch     each driver event goes to the components in order, their events to the game,
//                and an untaken event only when a service sent it
//   faults       fault events reach no component and no game, the list marks and clears the part,
//                and a recovered touch controller restarts the display
//   arming       the solenoids' contacts are armed exactly in Play
//   launch       game b starts only once the screen has cleared a picture game a still loads
//   guard        the running game's directory is guarded from its start until it stops
//   film-first   the first game starts after the boot film's end, and the film's slide is gone
//   free-play    the built-in game plays from its first passes on until it is launched again
//
// Run: pio test -e computer, which runs in CI as well.

#include "components/file-system.h"
#include "components/lamps.h"
#include "components/screen.h"
#include "components/sounds.h"
#include "components/video-player.h"
#include "core/device-monitor.h"
#include "game/free-play.h"
#include "host/game-host.h"
#include "host/screen-access.h"
#include "host/sounds-access.h"
#include "host/video-player-access.h"
#include "logging/logger.h"
#include <algorithm>
#include <map>
#include <string>
#include <unity.h>
#include <vector>

constexpr uint16_t W = Display::WIDTH;
constexpr uint16_t H = Display::HEIGHT;
constexpr uint32_t PASS_US = 5000;   // a pass of the main loop in the tests
constexpr uint32_t FRAME_US = 40000;
constexpr uint8_t MAGIC = 0x19;   // LV_IMAGE_HEADER_MAGIC
constexpr uint32_t FILM_FRAMES = 5;
constexpr uint32_t MOST_PASSES = 200;   // far more than any test needs
constexpr uint32_t FAULT_CODE = 7;

// A card in memory. Each file is a string, each slot names its file.
struct FakeCard : CardFiles {
    std::map<std::string, std::string> files;
    std::string slotPath[SLOTS];

    bool mount() override { return true; }
    bool remount() override { return true; }
    uint32_t failedTransfers() const override { return 0; }
    uint32_t errorCode() const override { return 0; }
    bool open(uint8_t slot, const char* path, bool) override {
        if (files.count(path) == 0) {
            return false;
        }
        slotPath[slot] = path;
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
    bool write(uint8_t, uint32_t, const uint8_t*, size_t) override { return false; }
    bool cut(uint8_t, uint32_t) override { return false; }
    bool commit(uint8_t) override { return false; }
};

// The service with the storage task played by the test.
struct TestService : StorageService {
    explicit TestService(FakeCard& card) : StorageService(card) {}
    ~TestService() = default;

    void serveAll() {
        while (serveNext()) {
        }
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
static Machine machine{screen, sounds, lamps, player, files};
static bool cardHeld = false;            // the storage task serves no request while it is set
static std::vector<std::string> calls;   // every call to a test game, a fake component and a link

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

// The firmware's log, begun once, which logWarning() writes to.
static LogFile logA;
static LogFile logB;
static uint8_t logBuffer[16384];
static Logger logger(logA, logB, logBuffer, sizeof(logBuffer));

// A test game that notes every call. Its start() can load a picture, and done() gives what the
// test sets.
class TestGame : public Game {
public:
    explicit TestGame(const char* name) : name(name) {}

    const char* id() const override { return name; }
    const char* title() const override { return name; }
    uint8_t players() const override { return 1; }
    int32_t score(uint8_t) const override { return 0; }
    void start(Machine& m) override {
        note(ScreenAccess::settled(m.screen) ? "start settled" : "start unsettled");
        if (loadsPicture) {
            picture.load(m.files.open("full.img"));
        }
    }
    void play() override { note("play"); }
    void end() override { note("end"); }
    void stop() override { note("stop"); }
    void event(const PinballEvent& e) override {
        note("event " + std::to_string(int(e.type)) + " " + std::to_string(e.source));
    }
    void update(uint32_t) override { updates = updates + 1; }
    bool done() const override { return finished; }

    // Forgets what the last test set.
    void reset() {
        finished = false;
        loadsPicture = false;
        updates = 0;
    }

    bool finished = false;
    bool loadsPicture = false;
    uint32_t updates = 0;

private:
    void note(const std::string& what) { calls.push_back(std::string(name) + " " + what); }

    const char* name;
    Picture picture{screen};
};

static TestGame gameA("a");
static TestGame gameB("b");

// A component that takes the driver events of one type and makes a number of pinball events of
// each, whose sources count from its base.
struct FakeComponent : Component {
    FakeComponent(const char* name, DriverEventType takes, uint8_t makes, uint8_t base)
        : name(name), takes(takes), makes(makes), base(base) {}

    bool translate(const DriverEvent& in, PinballEvents& out) override {
        calls.push_back(std::string(name) + " translate");
        if (in.type != takes) {
            return false;
        }
        for (uint8_t i = 0; i < makes; ++i) {
            made[i] = {in.time, EventType::SCREEN_TAPPED, uint8_t(base + i), in.payload};
        }
        out = {made, makes};
        return true;
    }

    const char* name;
    DriverEventType takes;
    uint8_t makes;
    uint8_t base;
    PinballEvent made[4] = {};
};

static void arm(bool armed) {
    calls.push_back(armed ? "arm" : "disarm");
}

static void guard(const char* directory) {
    calls.push_back(std::string("guard ") + (directory != nullptr ? directory : "none"));
}

static const GameHost::Links LINKS = {arm, guard};

static void put16(std::string& s, uint16_t v) {
    s.push_back(char(v & 0xFF));
    s.push_back(char(v >> 8));
}

// Gets a full-screen picture file.
static std::string pictureFile() {
    std::string f;
    f.push_back(char(MAGIC));
    f.push_back(char(LV_COLOR_FORMAT_RGB565_SWAPPED));
    put16(f, 0);
    put16(f, W);
    put16(f, H);
    put16(f, uint16_t(W * 2));
    put16(f, 0);
    f.append(size_t(W) * H * 2, '\0');
    return f;
}

// Runs one pass of the main loop: the storage task serves the card, the host updates, and the
// screen renders.
static void pass(GameHost& host) {
    GPT2_CNT = GPT2_CNT + PASS_US;
    fakeMillis = GPT2_CNT / 1000;
    if (!cardHeld) {
        service.serveAll();
    }
    host.update(GPT2_CNT);
    screen.render();
}

// Runs a pass after a block of sound, whose driver events the host takes.
static void passWithSound(GameHost& host) {
    service.serveAll();
    for (const DriverEvent& e : audio.block()) {
        host.dispatch(e);
    }
    pass(host);
}

// Gets whether the calls hold @p wanted, in this order, and nothing else.
static void assertCalls(const std::vector<std::string>& wanted) {
    std::string seen;
    for (const std::string& c : calls) {
        seen += c + "; ";
    }
    std::string want;
    for (const std::string& c : wanted) {
        want += c + "; ";
    }
    TEST_ASSERT_EQUAL_STRING(want.c_str(), seen.c_str());
}

static DriverEvent driverEvent(DriverEventType type, uint8_t source = 0, uint32_t payload = 0) {
    return {GPT2_CNT, type, source, payload};
}

void setUp() {
    static bool begun = false;
    if (!begun) {
        begun = true;
        logger.begin(LogFileStart{}, LogFileStart{});
        service.mount();
        audio.begin();
        sounds.begin();
        screen.begin();
        player.begin();
        card.files["/games/a/full.img"] = pictureFile();
    }
    cardHeld = false;
    VideoPlayerAccess::reset(player);
    ScreenAccess::reset(screen);
    SoundsAccess::reset(sounds);
    service.serveAll();
    screen.render();
    gameA.reset();
    gameB.reset();
    calls.clear();
}

void tearDown() {}

static void testLifecycle() {
    Game* const games[] = {&gameA};
    GameHost host(machine, {});
    host.begin(games, 1, false);
    gameA.finished = true;
    for (int i = 0; i < 4; ++i) {
        pass(host);
    }
    assertCalls({"a start settled", "a play", "a end", "a stop", "a start settled"});
    TEST_ASSERT_TRUE(host.phase() == GameHost::Phase::INTRO);
    TEST_ASSERT_EQUAL_PTR(&gameA, host.game());
}

static void testStopped() {
    Game* const games[] = {&gameA};
    FakeComponent drained("drained", DriverEventType::BALL_DRAINED, 1, 0);
    GameHost host(machine, LINKS);
    TEST_ASSERT_TRUE(host.add(drained));
    host.dispatch(driverEvent(DriverEventType::BALL_DRAINED));
    host.dispatch(driverEvent(DriverEventType::TOGGLE_SWITCHED, 0, 1));
    pass(host);
    pass(host);
    // The host has not begun, so no game is chosen.
    host.begin(games, 1, false);
    host.dispatch(driverEvent(DriverEventType::BALL_DRAINED));
    assertCalls({"drained translate", "drained translate", "drained translate"});
    TEST_ASSERT_TRUE(host.phase() == GameHost::Phase::STOPPED);
    TEST_ASSERT_NULL(host.game());
}

static void testDispatch() {
    Game* const games[] = {&gameA};
    FakeComponent first("first", DriverEventType::BALL_DRAINED, 2, 10);
    FakeComponent second("second", DriverEventType::SOUND_ENDED, 3, 20);
    GameHost host(machine, {});
    TEST_ASSERT_TRUE(host.add(first));
    TEST_ASSERT_TRUE(host.add(second));
    host.begin(games, 1, false);
    pass(host);
    calls.clear();
    host.dispatch(driverEvent(DriverEventType::BALL_DRAINED));
    host.dispatch(driverEvent(DriverEventType::SOUND_ENDED));
    host.dispatch(driverEvent(DriverEventType::TOUCH_MOVED));
    host.dispatch(driverEvent(DriverEventType::TOGGLE_SWITCHED, 0, 1));
    const std::string tapped = std::to_string(int(EventType::SCREEN_TAPPED));
    const std::string toggled = std::to_string(int(EventType::TOGGLE_SWITCHED));
    assertCalls({"first translate", "a event " + tapped + " 10", "a event " + tapped + " 11",
                 "first translate", "second translate", "a event " + tapped + " 20",
                 "a event " + tapped + " 21", "a event " + tapped + " 22", "first translate",
                 "second translate", "first translate", "second translate",
                 "a event " + toggled + " 0"});
}

static void testFaults() {
    Game* const games[] = {&gameA};
    FakeComponent all("all", DriverEventType::DEVICE_FAILED, 1, 0);
    GameHost host(machine, {});
    TEST_ASSERT_TRUE(host.add(all));
    host.begin(games, 1, false);
    pass(host);
    calls.clear();
    const uint8_t servo = faultSource(Device::SERVO, 0);
    host.dispatch(driverEvent(DriverEventType::DEVICE_FAILED, servo, FAULT_CODE));
    TEST_ASSERT_TRUE(host.failedDevices().isFailed(Device::SERVO, 0));
    TEST_ASSERT_EQUAL_UINT32(FAULT_CODE, host.failedDevices().code(Device::SERVO));
    host.dispatch(driverEvent(DriverEventType::DEVICE_RECOVERED, servo));
    TEST_ASSERT_FALSE(host.failedDevices().anyFailed(Device::SERVO));
    const uint32_t restarts = display.restarts;
    const uint8_t touch = faultSource(Device::TOUCH, 0);
    host.dispatch(driverEvent(DriverEventType::DEVICE_FAILED, touch, FAULT_CODE));
    host.dispatch(driverEvent(DriverEventType::DEVICE_RECOVERED, touch));
    for (int i = 0; i < 4; ++i) {
        pass(host);
    }
    TEST_ASSERT_TRUE(display.restarts > restarts);
    // The panel is back, so the screen draws again in the tests that follow.
    display.panelBack = true;
    screen.render();
    TEST_ASSERT_FALSE(host.failedDevices().anyFailed(Device::TOUCH));
    assertCalls({});
}

static void testArming() {
    Game* const games[] = {&gameA, &gameB};
    GameHost host(machine, {arm, nullptr});
    host.begin(games, 2, false);
    pass(host);
    gameA.finished = true;
    pass(host);
    pass(host);
    pass(host);
    gameA.finished = false;
    pass(host);
    gameA.finished = true;
    pass(host);
    host.launch(gameB);
    assertCalls({"a start settled", "arm", "a play", "disarm", "a end", "a stop", "a start settled",
                 "arm", "a play", "a stop", "disarm", "b start settled"});
}

static void testLaunch() {
    Game* const games[] = {&gameA, &gameB};
    GameHost host(machine, {});
    host.begin(games, 2, false);
    gameA.loadsPicture = true;
    // The first pass starts game a, whose picture's header lands in the second. The picture's
    // pixels then wait for the card.
    pass(host);
    pass(host);
    cardHeld = true;
    TEST_ASSERT_FALSE(ScreenAccess::settled(screen));
    host.launch(gameB);
    for (int i = 0; i < 4; ++i) {
        pass(host);
    }
    assertCalls({"a start settled", "a stop"});
    TEST_ASSERT_TRUE(host.phase() == GameHost::Phase::STOPPED);
    cardHeld = false;
    for (uint32_t i = 0; i < MOST_PASSES && host.phase() == GameHost::Phase::STOPPED; ++i) {
        pass(host);
    }
    assertCalls({"a start settled", "a stop", "b start settled"});
    TEST_ASSERT_EQUAL_PTR(&gameB, host.game());
}

static void testGuard() {
    Game* const games[] = {&gameA, &gameB};
    GameHost host(machine, {nullptr, guard});
    host.begin(games, 2, false);
    pass(host);
    host.launch(gameB);
    assertCalls({"guard /games/a", "a start settled", "a stop", "guard none", "guard /games/b",
                 "b start settled"});
}

static void testFilmFirst() {
    std::string film;
    for (uint32_t i = 0; i < FILM_FRAMES * W * H; ++i) {
        put16(film, 0);
    }
    card.files["/video/intro.rgb"] = film;
    Game* const games[] = {&gameA};
    GameHost host(machine, {});
    TEST_ASSERT_TRUE(host.add(sounds));
    TEST_ASSERT_TRUE(host.add(player));
    host.begin(games, 1, true);
    TEST_ASSERT_NOT_NULL(ScreenAccess::top(screen));
    // The film's sound is missing, which the audio driver's blocks report to the sounds.
    const uint32_t filmPasses = FILM_FRAMES * FRAME_US / PASS_US;
    for (uint32_t i = 0; i < filmPasses / 2; ++i) {
        passWithSound(host);
    }
    assertCalls({});
    for (uint32_t i = 0; i < MOST_PASSES && calls.empty(); ++i) {
        passWithSound(host);
    }
    assertCalls({"a start settled"});
    TEST_ASSERT_NULL(ScreenAccess::top(screen));
    card.files.erase("/video/intro.rgb");
}

static void testFreePlay() {
    FreePlay freePlay;
    Game* const games[] = {&freePlay};
    GameHost host(machine, {});
    host.begin(games, 1, false);
    pass(host);
    TEST_ASSERT_TRUE(host.phase() == GameHost::Phase::INTRO);
    pass(host);
    TEST_ASSERT_TRUE(host.phase() == GameHost::Phase::PLAY);
    for (uint32_t i = 0; i < MOST_PASSES; ++i) {
        pass(host);
    }
    TEST_ASSERT_TRUE(host.phase() == GameHost::Phase::PLAY);
    TEST_ASSERT_EQUAL_UINT8(1, freePlay.players());
    TEST_ASSERT_EQUAL_INT32(0, freePlay.score(0));
    TEST_ASSERT_EQUAL_STRING("FREE PLAY", freePlay.title());
    host.launch(freePlay);
    TEST_ASSERT_TRUE(host.phase() == GameHost::Phase::INTRO);
    pass(host);
    TEST_ASSERT_TRUE(host.phase() == GameHost::Phase::PLAY);
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(testLifecycle);
    RUN_TEST(testStopped);
    RUN_TEST(testDispatch);
    RUN_TEST(testFaults);
    RUN_TEST(testArming);
    RUN_TEST(testLaunch);
    RUN_TEST(testGuard);
    RUN_TEST(testFilmFirst);
    RUN_TEST(testFreePlay);
    // Every read lands before the program ends, so no request waits in its destructor.
    VideoPlayerAccess::reset(player);
    ScreenAccess::reset(screen);
    SoundsAccess::reset(sounds);
    service.serveAll();
    screen.render();
    return UNITY_END();
}
