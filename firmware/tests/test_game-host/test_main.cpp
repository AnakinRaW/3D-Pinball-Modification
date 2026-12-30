// Tests on the computer the game host with the test games a and b, which note every call the host
// makes to them, and with fake components that take the driver events of one type. The screen,
// the sounds, the lamps and the video player run on the computer tests' fakes and a fake card in
// memory.
//
//   lifecycle    a game whose done() is true moves through its phases and starts anew, or stays
//                in Post-game while the host holds it
//   stopped      before a game runs, no game gets a call
//   mode-end     a mode that ends itself and a mode the stack stops leave the lamp, the slide
//                and the track below, and their video stops
//   dispatch     each driver event goes to the components in order, their events to the game,
//                and an untaken event only when a service sent it
//   faults       fault events reach no component and no game, the list marks and clears the part,
//                and a recovered touch controller restarts the display
//   arming       the solenoids' contacts are armed exactly in Play
//   launch       game b starts only once the screen has cleared a picture game a still loads
//   guard        the running game's directory is guarded from its start until it stops
//   recorder     the recorder takes each game's start with a fresh seed, every driver event
//                and phase while the game runs, and each score that changed after a pass
//   film-first   the first game starts after the boot film's end, the film's slide is gone, and
//                the boot show plays while the film does
//   film-coils   the boot film's coils fire in order as the film shows their frames, and a cue
//                past the film's end drops with the film
//   film-show    the boot show waits for the film's first frame and runs on the film's time
//   host-lights  the host's show pulses in red, a turn runs a light in gold for its time, the
//                flicker lights in gold, stop() darkens the lamps, and the boot show ends with the
//                film
//   host-show    the host's show plays while no game runs and stops at a launch
//   choice-lights  a turn of the game choice runs a light in gold, and Play flickers in gold
//                until the game starts
//   free-play    the built-in game plays from its first passes on until it is launched again, and
//                lights the left perimeter in a rainbow
//   built-in-games every game of the firmware passes its check against the machine config it
//                carries
//   players-strip  a strip of players follows the game's players with the scores and the
//                player whose turn it is, finds that player's slot in the state turn, and a press
//                of + PLAYER adds a player once LVGL has handled it
//   stop         a stopped game gets stop(), the sea lion counts no turn, and no game starts
//                until the next launch
//   test-state   the operator test stops the game, takes every driver event first, keeps games,
//                launches and the host's show off while it runs, and its end lets the show play
//   broken-game  a firmware's game with a mistake shows it on its card and never starts
//   choice       the game choice lists the firmware's games first and the card's others as games
//                that cannot start, and without a card the notice leads to the built-in game
//   card-games   the game choice lists the card's games by their titles, a broken one with its
//                mistake, and a game of the card plays to Game over
//   end          the menu's End game asks first, Keep playing goes on, and End game stops the
//                game behind the curtain and shows the game choice
//   missing-balls  a game waits between its intro and its Play for the balls it needs and those the
//                drain knows of, the page counts them once the intro is over, the scoop kicks out
//                a ball that rests in it, and a machine whose contacts failed waits for none
//   confirm-balls  a double tap or two presses of both flipper buttons on that page count the
//                missing balls as stored and let the game begin, and a single one does not. The
//                next game asks again
//   menu-over-pages  the menu opens over the page that asks for balls and the one that asks for a
//                shake, a tap beside it closes it, and the game ends from there
//   shake        a release that failed covers the running game with the page that asks for a shake
//                until the ball is released, the menu opens over it, and the next game starts
//                without it
//   menu-tap     a swipe from the right edge opens the menu during a game, and a tap on the game
//                closes it
//   levels       Menu leads to Sound and Lights, whose levels reach the sounds and the lamps
//                at once, stand in the config and outlast a game switch, and Back leads home, and
//                the effects' level plays the machine's bumper sound
//   choice-mute  the speaker beside the gear on the game choice mutes the sound and lets it
//                sound again
//   theme        the game choice plays the machine's theme quieter than the music's level, and the
//                launch ends it
//   menu-levels  the menu's Sound stands over the running game and Back returns to it, and mute
//                silences every channel and gives the levels back
//   extras       the switches on Settings stand in the config, Replays among them
//   game-settings  the menu leads to the games of Game settings and on to a game's page, and a
//                tap moves a setting on and writes the game's file
//   reset-stats  STATS shows a game's high scores and its kept values, and the reset asks first,
//                then empties both and removes their files while the names stay
//   setup-texts  a card names the picked choices away from the start, a changed setting, and a
//                list by its choices and settings in capitals
//   setup        the setup opens for a game with options, a pick writes the picks and shows the
//                best of its list, Reset brings back the start, the card and the launch card name
//                the picked mode and its best, and Play starts the game
//   score-lists  the rule card's trophy opens the game's lists, the picked setup's first, the
//                arrows step around them, and the statistics lead to the game's page on STATS
//   setting-defaults  the button of the defaults brings every setting back, writes the file and
//                hides itself
//   rules        the info button on the game choice opens the game's rule card with its balls from
//                the settings on the card, the lines of the picked choices and their start values,
//                and the menu's opens the running game's over the game, each leading back where it
//                came from
//   touch-calibration  a finger that rests on each mark long enough takes it at its average
//                reading, a short or a moving touch does not, and the four marks give the edges
//   service      Service names the firmware and the config, saves the lights adapter, and its
//                touch calibration sets the touch driver and the config at once
//   restart      a restart after a fault shows its notice before the game choice, and a start
//                without one shows none
//   out-of-memory  a screen that lacked memory closes behind the curtain, and the game choice
//                shows the notice, which leads on to it
//   start-report a device failed at the start shows the start report, whose Details lead to the
//                warning lights and on to the game choice
//   status       the warning lights show the failed devices and the warnings, open a failed
//                device's dialog and the warnings, and lead back to Menu and to the game
//   post-game    a game's end shows Game over, asks every player for a name, writes the high
//                scores and the names, and leads to Play again or to the game choice, and a
//                Game over or a name left alone goes on by itself
//   scores-files the high scores and the names come from the card at the start, a broken list
//                stays as it is there, and without a card the built-in game keeps its list in
//                memory
//   setup-lists  each setup keeps its list in the game's file, the list of an older file is the
//                first setup's, a list of times takes the times and no champions, and a setup
//                without a list asks for no names
//
// Run: pio test -e computer, which runs in CI as well.

#include "components/config.h"
#include "components/config-settings-lamps.h"
#include "components/file-system.h"
#include "components/lamps.h"
#include "components/bumpers.h"
#include "components/rotating-sea-lion.h"
#include "components/screen.h"
#include "components/sounds.h"
#include "components/video-player.h"
#include "core/device-monitor.h"
#include "drivers/ir-sensing.h"
#include "drivers/magnetic-rotary.h"
#include "game/game-drain.h"
#include "game/card-games.h"
#include "game/free-play.h"
#include "game/game-drain.h"
#include "game/game-scoop.h"
#include "game/rules/interpreter/game-interpreter.h"
#include "game/mode-stack.h"
#include "host/fault-causes.h"
#include "host/file-system-access.h"
#include "host/film-coils.h"
#include "host/game-host.h"
#include "host/host-lights.h"
#include "components/config-keys.h"
#include "host/host-screens.h"
#include "host/setup-texts.h"
#include "host/screen-access.h"
#include "host/sounds-access.h"
#include "host/video-player-access.h"
#include "host/views/view-files.h"
#include "logging/logger.h"
#include <algorithm>
#include <fstream>
#include <iterator>
#include <map>
#include <set>
#include <string>
#include <unity.h>
#include <vector>

constexpr uint16_t W = Display::WIDTH;
constexpr uint16_t H = Display::HEIGHT;
constexpr uint32_t PASS_US = 5000;   // a pass of the main loop in the tests
constexpr uint32_t FRAME_US = 40000;
constexpr uint8_t MAGIC = 0x19;   // LV_IMAGE_HEADER_MAGIC
constexpr uint32_t FILM_FRAMES = 5;
constexpr uint32_t MOST_PASSES = 200;        // far more than any test needs
constexpr uint32_t CURTAIN_MOST_MS = 1000;   // longer than the curtain of curtain-view.yml closes
constexpr uint32_t FAULT_CODE = 7;
constexpr uint16_t SWIPE_STEP_PX = 20;     // a swipe's finger between two touch reads
constexpr uint16_t TAP_X = 40;             // on the game, left of the open menu
constexpr uint16_t LIGHTS_LEDS = 10;       // the left perimeter of the host's lights' tests
constexpr uint32_t BOOT_SHOW_MS = 10360;   // boot.lights' length, the film's last frame
/// boot.lights: bumper 2 chimes, the first step whose color holds blue
constexpr uint32_t BUMPER_STEP_MS = 1480;
constexpr uint32_t BUMPER_STEP_FOR_MS = 160;
/// How late the bumper's step may come after the film's start: the first frames landing, the
/// host's pass after the frame and a frame of the lamps
constexpr uint32_t STEP_LATE_MS = 120;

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
    bool remove(const char* path) override { return files.erase(path) == 1; }
    bool list(const char* path, uint32_t first, uint8_t* to, size_t n, size_t& got) override {
        std::string dir = path;
        if (dir.back() != '/') {
            dir += '/';
        }
        std::vector<std::string> lines;
        std::set<std::string> dirs;
        for (const auto& [name, content] : files) {
            if (name.rfind(dir, 0) != 0) {
                continue;
            }
            const std::string rest = name.substr(dir.size());
            const size_t slash = rest.find('/');
            if (slash == std::string::npos) {
                lines.push_back("F " + std::to_string(content.size()) + " " + rest + "\n");
            } else if (dirs.insert(rest.substr(0, slash)).second) {
                lines.push_back("D 0 " + rest.substr(0, slash) + "\n");
            }
        }
        got = 0;
        if (lines.empty()) {
            return false;
        }
        for (size_t i = first; i < lines.size(); ++i) {
            if (got + lines[i].size() > n) {
                break;
            }
            lines[i].copy(reinterpret_cast<char*>(to) + got, lines[i].size());
            got += lines[i].size();
        }
        return true;
    }
};

// The card's storage driver as the host's screens see it: in, or failed.
struct CardFault : FaultSource {
    Fault fault = {};
    Fault failed() const override { return fault; }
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
// The loader's rooms and the games of the card, too large for the stack.
static YamlTree::Entry loaderEntries[GameLoader::TREE_ENTRIES];
static char loaderTree[GameLoader::TREE_TEXT_BYTES];
static char loaderFile[GameLoader::FILE_BYTES];
static char loaderText[GameLoader::TEXT_BYTES];
static GameLoader loader(files, {loaderEntries, loaderTree, loaderFile, loaderText}, nullptr,
                         &viewFiles());
static CardGames::Engine cardEngine;
static CardGames cardGames(machine, loader, cardEngine);
static io::I2cBus touchBus;
static EventQueue touchEvents;
static DriverTick touchTick;
static Touch touch(touchBus, touchEvents, touchTick);
static Backlight backlight;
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
    uint8_t players() const override { return playerCount; }
    uint8_t ballsNeeded() const override { return needed; }
    uint8_t currentPlayer() const override { return turn; }
    bool joinable() const override { return mayJoin; }
    bool addPlayer() override {
        joins = uint8_t(joins + 1);
        return true;
    }
    int64_t score(uint8_t player) const override { return points[player]; }
    uint8_t champions() const override { return categories; }
    const char* championTitle(uint8_t c) const override {
        return c == 0 ? "Loop Master" : "Loop Champ";
    }
    int64_t championValue(uint8_t, uint8_t player) const override { return loops[player]; }
    void start(Machine& m) override {
        note(ScreenAccess::settled(m.screen) ? "start settled" : "start unsettled");
        if (loadsPicture) {
            picture.load(m.files.open("full.img"));
        }
    }
    void seed(uint32_t value) override { note("seed " + std::to_string(value)); }
    bool readSettings(const FileSystem&, CardWait*) override {
        if (notesSettings) {
            note("settings");
        }
        return true;
    }
    void play() override { note("play"); }
    void end() override { note("end"); }
    void stop() override { note("stop"); }
    void event(const PinballEvent& e) override {
        note("event " + std::to_string(int(e.type)) + " " + std::to_string(e.source));
    }
    void update(uint32_t) override { updates = updates + 1; }
    bool done() const override { return finished; }
    const FileProblem* mistake() const override { return broken ? &problem : nullptr; }
    ScoreKind scoreKind() const override { return kind; }
    void scoresKey(char (&out)[SCORES_KEY_BYTES], bool defaults) const override {
        snprintf(out, sizeof out, "%s", defaults ? firstKey.c_str() : setupKey.c_str());
    }
    bool keepsScores(const char* key) const override {
        return std::find(kept.begin(), kept.end(), key) != kept.end();
    }
    uint32_t time(uint8_t player) const override { return times[player]; }

    // Forgets what the last test set.
    void reset() {
        finished = false;
        loadsPicture = false;
        updates = 0;
        playerCount = 1;
        needed = 1;
        turn = 0;
        mayJoin = false;
        joins = 0;
        std::fill(points, points + MAX_PLAYERS, 0);
        categories = 0;
        std::fill(loops, loops + MAX_PLAYERS, 0);
        broken = false;
        kind = ScoreKind::SCORE;
        setupKey.clear();
        firstKey.clear();
        kept = {""};
        std::fill(times, times + MAX_PLAYERS, NO_TIME);
        notesSettings = false;
    }

    bool finished = false;
    bool notesSettings = false;   // readSettings() notes its call
    uint8_t playerCount = 1;
    uint8_t needed = 1;     // the balls the store has to hold before Play
    uint8_t turn = 0;       // the player whose turn it is
    bool mayJoin = false;   // what joinable() gives
    uint8_t joins = 0;      // the calls of addPlayer()
    int64_t points[MAX_PLAYERS] = {};
    uint8_t categories = 0;   // the categories, each counting the loops, once set
    int64_t loops[MAX_PLAYERS] = {};
    bool loadsPicture = false;
    uint32_t updates = 0;
    bool broken = false;   // mistake() gives problem
    FileProblem problem = {"b", 0, 0, "mode \"x\" declared twice"};
    ScoreKind kind = ScoreKind::SCORE;      // the list the picked setup keeps
    std::string setupKey;                   // the picked setup's key
    std::string firstKey;                   // the key of the setup the game starts with
    std::vector<std::string> kept = {""};   // the keys the setups keep a list under
    uint32_t times[MAX_PLAYERS] = {NO_TIME, NO_TIME, NO_TIME, NO_TIME};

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
    FakeComponent(const char* name, DriverEventType takes, uint8_t makes, uint8_t base,
                  EventType gives = EventType::SCREEN_TAPPED)
        : name(name), takes(takes), makes(makes), base(base), gives(gives) {}

    bool translate(const DriverEvent& in, PinballEvents& out) override {
        calls.push_back(std::string(name) + " translate");
        if (in.type != takes) {
            return false;
        }
        for (uint8_t i = 0; i < makes; ++i) {
            made[i] = {in.time, gives, uint8_t(base + i), in.payload};
        }
        out = {made, makes};
        return true;
    }

    const char* name;
    DriverEventType takes;
    uint8_t makes;
    uint8_t base;
    EventType gives;
    PinballEvent made[4] = {};
};

static void arm(bool armed) {
    calls.push_back(armed ? "arm" : "disarm");
}

static void guard(const char* directory) {
    calls.push_back(std::string("guard ") + (directory != nullptr ? directory : "none"));
}

static const GameHost::Links LINKS = {arm, guard};

// A recorder that notes every call.
struct FakeRecorder : GameRecorder {
    void started(const Game& game, uint32_t seed, uint32_t) override {
        calls.push_back(std::string("record start ") + game.id() + " " + std::to_string(seed));
    }
    void dispatched(const DriverEvent& e) override {
        calls.push_back("record event " + std::to_string(int(e.type)));
    }
    void entered(GameHost::Phase phase, uint32_t) override {
        calls.push_back("record phase " + std::to_string(int(phase)));
    }
    void scored(uint8_t player, int64_t score, uint32_t) override {
        calls.push_back("record score " + std::to_string(player) + " " + std::to_string(score));
    }
};

static uint32_t nextSeed = 0;

// Gets a seed one above the last.
static uint32_t drawSeed() {
    nextSeed = nextSeed + 1;
    return nextSeed;
}

static bool fireCoil(uint8_t coil) {
    calls.push_back("fire " + std::to_string(coil));
    return true;
}

static void put16(std::string& s, uint16_t v) {
    s.push_back(char(v & 0xFF));
    s.push_back(char(v >> 8));
}

static void put32(std::string& s, uint32_t v) {
    put16(s, uint16_t(v & 0xFFFF));
    put16(s, uint16_t(v >> 16));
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
    seaLion.reset();
    seaLion.begin(0);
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
    // Held, the game stays in Post-game once it is done there.
    calls.clear();
    host.holdPostGame(true);
    for (int i = 0; i < 4; ++i) {
        pass(host);
    }
    assertCalls({"a play", "a end"});
    TEST_ASSERT_TRUE(host.phase() == GameHost::Phase::POST_GAME);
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

// A mode of the mode-end test, which lights the lamp, takes a slide with a video and plays a track,
// and leaves its stop to the mode stack.
class TestMode : public Mode {
public:
    TestMode(uint8_t place, Color color, const char* track)
        : place(place), color(color), track(track) {}

    uint8_t priority() const override { return place; }
    void start(Machine& m) override {
        m.lamps.lamp("lamp", layer()).set(color);
        lv_obj_t* slide = m.screen.slide(layer());
        TEST_ASSERT_NOT_NULL(slide);
        viewport = lv_obj_create(slide);
        lv_obj_set_size(viewport, W / 2, H / 2);
        if (place > 0) {
            TEST_ASSERT_TRUE(m.videoPlayer.play(viewport, "v", true, false));
        }
        m.sounds.music(layer(), track, true);
    }
    bool event(const PinballEvent&) override { return false; }
    bool done() const override { return finished; }

    uint8_t place;
    Color color;
    const char* track;
    lv_obj_t* viewport = nullptr;
    bool finished = false;
};

// Gets a WAV file of a second of silence.
static std::string silence() {
    constexpr uint32_t rateHz = 44100;
    std::string body = "WAVEfmt ";
    put32(body, 16);
    put16(body, 1);
    put16(body, 1);
    put32(body, rateHz);
    put32(body, rateHz * 2);
    put16(body, 2);
    put16(body, 16);
    body += "data";
    put32(body, rateHz * 2);
    body.append(size_t(rateHz) * 2, char(0));
    std::string file = "RIFF";
    put32(file, uint32_t(body.size()));
    return file + body;
}

static void testModeEnd() {
    // One lamp of one LED on chain A.
    const uint16_t led[] = {0};
    const Lamps::LampSettings lamp[] = {{"lamp", Lamps::Group::PLAYFIELD_LOWER, led, 1}};
    Lighting modeLighting;
    Lamps modeLamps(modeLighting);
    Lamps::Settings groups;
    groups.of(Lamps::Group::PLAYFIELD_LOWER).chain = 0;
    groups.of(Lamps::Group::PLAYFIELD_LOWER).leds = 1;
    groups.lamps = lamp;
    groups.lampCount = 1;
    Lighting::Settings chains;
    TEST_ASSERT_TRUE(Lamps::chainLeds(groups, chains.leds));
    modeLighting.configure(chains);
    modeLamps.configure(groups);
    TEST_ASSERT_TRUE(modeLighting.begin());
    TEST_ASSERT_TRUE(modeLamps.begin());
    Machine m{screen, sounds, modeLamps, player, files, seaLion, viewFiles()};
    card.files["/games/a/video/v.rgb"] = std::string(size_t(FILM_FRAMES) * W * H * 2, char(0));
    card.files["/games/a/audio/low.wav"] = silence();
    card.files["/games/a/audio/high.wav"] = silence();
    FileSystemAccess::use(files, "a");
    // The lamp's color in the frame after the next pass.
    auto shown = [&]() {
        GPT2_CNT = GPT2_CNT + Lamps::FRAME_US;
        fakeMillis = GPT2_CNT / 1000;
        TEST_ASSERT_TRUE(modeLamps.update(GPT2_CNT));
        return modeLighting.chain(0)[0];
    };
    TestMode base(0, Color::GREEN, "low.wav");
    TestMode first(1, Color::RED, "high.wav");
    TestMode second(1, Color::BLUE, "high.wav");
    ModeStack stack;
    TEST_ASSERT_TRUE(stack.start(base, m));
    for (TestMode* mode : {&first, &second}) {
        TEST_ASSERT_TRUE(stack.start(*mode, m));
        service.serveAll();
        CRGB c = shown();
        const bool lit = mode == &first ? c.r > 0 && c.b == 0 : c.b > 0 && c.r == 0;
        TEST_ASSERT_TRUE(lit);
        TEST_ASSERT_EQUAL_PTR(m.screen.slide(mode->layer()), ScreenAccess::top(screen));
        TEST_ASSERT_TRUE(player.playing(mode->viewport));
        const lv_obj_t* viewport = mode->viewport;
        const Layer layer = mode->layer();
        // The first ends itself, the second is stopped.
        if (mode == &first) {
            mode->finished = true;
            stack.sweep();
        } else {
            stack.stop(*mode);
        }
        TEST_ASSERT_FALSE(stack.running(*mode));
        c = shown();
        TEST_ASSERT_TRUE(c.g > 0 && c.r == 0 && c.b == 0);
        TEST_ASSERT_EQUAL_PTR(m.screen.slide(base.layer()), ScreenAccess::top(screen));
        TEST_ASSERT_FALSE(player.playing(viewport));
        TEST_ASSERT_TRUE(sounds.musicEnded(layer));
        TEST_ASSERT_FALSE(sounds.musicEnded(base.layer()));
        TEST_ASSERT_TRUE(audio.playing(Sounds::MUSIC));
    }
    stack.stopAll();
    TEST_ASSERT_EQUAL_size_t(0, stack.size());
    TEST_ASSERT_TRUE(sounds.musicEnded(base.layer()));
    FileSystemAccess::useRoot(files);
    card.files.erase("/games/a/video/v.rgb");
    card.files.erase("/games/a/audio/low.wav");
    card.files.erase("/games/a/audio/high.wav");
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

static void testRecorder() {
    Game* const games[] = {&gameA, &gameB};
    FakeRecorder recorder;
    nextSeed = 0;
    GameHost host(machine, {nullptr, nullptr, nullptr, nullptr, &recorder, drawSeed});
    // The recorder starts once the settings are read, so the replay names the setup they give.
    gameA.notesSettings = true;
    gameB.notesSettings = true;
    TEST_ASSERT_EQUAL_UINT32(0, host.seed());
    host.begin(games, 2, false);
    host.dispatch(driverEvent(DriverEventType::BALL_DRAINED));
    pass(host);
    TEST_ASSERT_EQUAL_UINT32(1, host.seed());
    host.dispatch(driverEvent(DriverEventType::BALL_DRAINED));
    gameA.points[0] = 50;
    pass(host);
    pass(host);
    gameA.finished = true;
    pass(host);
    host.launch(gameB);
    TEST_ASSERT_EQUAL_UINT32(2, host.seed());
    const std::string intro = std::to_string(int(GameHost::Phase::INTRO));
    const std::string play = std::to_string(int(GameHost::Phase::PLAY));
    const std::string stopped = std::to_string(int(GameHost::Phase::STOPPED));
    const std::string drained = std::to_string(int(DriverEventType::BALL_DRAINED));
    assertCalls({"a seed 1", "a settings", "record start a 1", "record phase " + intro,
                 "a start settled", "record event " + drained, "record score 0 50",
                 "record phase " + play, "a play", "a stop", "record phase " + stopped, "b seed 2",
                 "b settings", "record start b 2", "record phase " + intro, "b start settled"});
}

static void testFilmFirst() {
    std::string film;
    for (uint32_t i = 0; i < FILM_FRAMES * W * H; ++i) {
        put16(film, 0);
    }
    card.files["/video/intro.rgb"] = film;
    Game* const games[] = {&gameA};
    HostLights lights(lamps);
    GameHost host(machine, {nullptr, nullptr, &lights});
    TEST_ASSERT_TRUE(host.add(sounds));
    TEST_ASSERT_TRUE(host.add(player));
    host.begin(games, 1, true);
    TEST_ASSERT_NOT_NULL(ScreenAccess::top(screen));
    // The film's sound is missing, which the audio driver's blocks report to the sounds.
    const uint32_t filmPasses = FILM_FRAMES * FRAME_US / PASS_US;
    for (uint32_t i = 0; i < filmPasses / 2; ++i) {
        passWithSound(host);
    }
    TEST_ASSERT_EQUAL_STRING(HostLights::BOOT_SHOW, lights.playing());
    assertCalls({});
    for (uint32_t i = 0; i < MOST_PASSES && calls.empty(); ++i) {
        passWithSound(host);
    }
    assertCalls({"a start settled"});
    TEST_ASSERT_NULL(ScreenAccess::top(screen));
    TEST_ASSERT_EQUAL_STRING("", lights.playing());
    card.files.erase("/video/intro.rgb");
}

static void testFilmCoils() {
    constexpr uint32_t frames = 12;
    std::string film;
    for (uint32_t i = 0; i < frames * W * H; ++i) {
        put16(film, 0);
    }
    card.files["/video/intro.rgb"] = film;
    // The last cue lies past the film's last frame.
    const FilmCue cues[] = {{2, 1}, {9, 3}, {frames + 8, 2}};
    FilmCoils coils(cues, 3, fireCoil);
    Game* const games[] = {&gameA};
    GameHost host(machine, {nullptr, nullptr, nullptr, &coils});
    TEST_ASSERT_TRUE(host.add(sounds));
    TEST_ASSERT_TRUE(host.add(player));
    host.begin(games, 1, true);
    TEST_ASSERT_TRUE(coils.active());
    for (uint32_t i = 0; i < 2 * MOST_PASSES && calls.size() < 3; ++i) {
        passWithSound(host);
    }
    assertCalls({"fire 1", "fire 3", "a start settled"});
    TEST_ASSERT_FALSE(coils.active());
    for (uint32_t i = 0; i < MOST_PASSES; ++i) {
        passWithSound(host);
    }
    assertCalls({"fire 1", "fire 3", "a start settled"});
    card.files.erase("/video/intro.rgb");
}

/// Gets the rim's color of an object a slide built, as 0xRRGGBB.
static uint32_t borderOf(const Slide& slide, const char* name) {
    return lv_color_to_u32(lv_obj_get_style_border_color(slide.object(name), LV_PART_MAIN)) &
           0xFFFFFF;
}

// A slide's context that gives no value and changes no widget.
struct PlainContext : SlideContext {};

// players-strip: a strip of players follows the game's players with the scores and the player
// whose turn it is, finds that player's slot in the state turn, and a press of + PLAYER adds a
// player once LVGL has handled it.
static void testPlayersStrip() {
    // The strip keeps the texts of its values for good, as a game keeps it.
    static PlayersStrip strip;
    gameA.reset();
    gameA.mayJoin = true;
    TEST_ASSERT_TRUE(strip.follow(gameA));
    lv_subject_t* turn = strip.value(players::TURN);
    lv_subject_t* turnScore = strip.value(players::TURN_SCORE);
    TEST_ASSERT_NOT_NULL(turn);
    TEST_ASSERT_NOT_NULL(turnScore);
    TEST_ASSERT_NULL(strip.value("score"));
    TEST_ASSERT_EQUAL_STRING("P1", lv_subject_get_string(turn));
    TEST_ASSERT_EQUAL_STRING("0", lv_subject_get_string(turnScore));
    gameA.playerCount = 2;
    gameA.turn = 1;
    gameA.points[1] = 1289999;
    gameA.mayJoin = false;
    TEST_ASSERT_TRUE(strip.follow(gameA));
    TEST_ASSERT_EQUAL_STRING("P2", lv_subject_get_string(turn));
    TEST_ASSERT_EQUAL_STRING("1.28M", lv_subject_get_string(turnScore));
    TEST_ASSERT_EQUAL_STRING("1.28M", lv_subject_get_string(strip.value(players::SCORE[1])));
    // a score alone builds nothing anew, and the turn's score follows it
    gameA.points[1] = 2000000;
    TEST_ASSERT_FALSE(strip.follow(gameA));
    TEST_ASSERT_EQUAL_STRING("2.00M", lv_subject_get_string(turnScore));

    SlideWidget slot;
    slot.name = players::TURN_SLOT;
    TEST_ASSERT_TRUE(strip.adjust(slot, gameA));
    TEST_ASSERT_TRUE(strip.inState(slot, "turn", gameA));
    SlideWidget first;
    first.name = players::SLOT[0];
    TEST_ASSERT_TRUE(strip.adjust(first, gameA));
    TEST_ASSERT_FALSE(strip.inState(first, "turn", gameA));
    SlideWidget second;
    second.name = players::SLOT[1];
    TEST_ASSERT_TRUE(strip.adjust(second, gameA));
    TEST_ASSERT_FALSE(second.skip);
    TEST_ASSERT_TRUE(strip.inState(second, "turn", gameA));
    TEST_ASSERT_FALSE(strip.inState(second, "pressed", gameA));
    SlideWidget number;
    number.name = players::NUMBER[1];
    TEST_ASSERT_TRUE(strip.inState(number, "turn", gameA));
    SlideWidget third;
    third.name = players::SLOT[2];
    TEST_ASSERT_TRUE(strip.adjust(third, gameA));
    TEST_ASSERT_TRUE(third.skip);
    SlideWidget join;
    join.name = players::JOIN;
    TEST_ASSERT_TRUE(strip.adjust(join, gameA));
    TEST_ASSERT_TRUE(join.skip);
    SlideWidget other;
    other.name = "score";
    TEST_ASSERT_FALSE(strip.adjust(other, gameA));

    SlideWidget room[1];
    char text[16];
    SlideLayout layout(room, 1, text, sizeof text);
    SlideWidget* control = layout.add();
    control->name = players::JOIN;
    control->clickable = true;
    PlainContext plain;
    Slide slide;
    lv_obj_t* parent = lv_obj_create(lv_screen_active());
    TEST_ASSERT_EQUAL_UINT16(1, slide.build(parent, layout, plain));
    strip.attach(slide, gameA);
    lv_obj_send_event(slide.object(players::JOIN), LV_EVENT_CLICKED, nullptr);
    TEST_ASSERT_EQUAL_UINT8(0, gameA.joins);
    lv_timer_handler();
    TEST_ASSERT_EQUAL_UINT8(1, gameA.joins);
    lv_obj_delete(parent);
    slide.forget();
    gameA.reset();
}

static void testFreePlay() {
    GameInterpreter freePlay(FREE_PLAY_ID, FREE_PLAY_TITLE, defineFreePlay);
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
    // The game's slide shows the score and the players' scores in braces, and a game that names
    // no value has none.
    size_t values = 0;
    const char* const* names = freePlay.slideValues(values);
    TEST_ASSERT_EQUAL_size_t(8, values);
    TEST_ASSERT_EQUAL_STRING("score", names[0]);
    TEST_ASSERT_EQUAL_STRING("score_4", names[5]);
    TEST_ASSERT_EQUAL_STRING("turn_score", names[7]);
    TestGame plain("plain");
    TEST_ASSERT_NULL(plain.slideValues(values));
    TEST_ASSERT_EQUAL_size_t(0, values);
    // Each tap and each move of the toggle switch scores, the score shows in the middle of the
    // screen, and a finger that rests on the screen ends play.
    freePlay.event({GPT2_CNT, EventType::SCREEN_TAPPED, 0, 0});
    host.dispatch(driverEvent(DriverEventType::TOGGLE_SWITCHED, 0, 1));
    host.dispatch(driverEvent(DriverEventType::TOGGLE_SWITCHED, 0, 0));
    TEST_ASSERT_EQUAL_INT32(3 * FREE_PLAY_POINTS, freePlay.score(0));
    lv_obj_t* slide = screen.slide({0, 0});
    TEST_ASSERT_NOT_NULL(slide);
    TEST_ASSERT_EQUAL_STRING("3000", lv_label_get_text(lv_obj_get_child(slide, 0)));
    freePlay.event({GPT2_CNT, EventType::SCREEN_HELD, 0, 0});
    pass(host);
    TEST_ASSERT_TRUE(host.phase() == GameHost::Phase::POST_GAME);
    pass(host);
    TEST_ASSERT_TRUE(host.phase() == GameHost::Phase::INTRO);
    TEST_ASSERT_EQUAL_INT32(0, freePlay.score(0));
    // Players join during the first player's turn, up to four, and a resting finger hands the turn
    // to the next player. The last player's resting finger ends play. The strip of players along
    // the top edge stands while a player may join and for several players.
    TEST_ASSERT_FALSE(freePlay.joinable());
    TEST_ASSERT_FALSE(freePlay.addPlayer());
    TEST_ASSERT_NULL(freePlay.slideOf(FREE_PLAY_MODE)->object("players"));
    pass(host);
    TEST_ASSERT_TRUE(host.phase() == GameHost::Phase::PLAY);
    TEST_ASSERT_TRUE(freePlay.joinable());
    TEST_ASSERT_NOT_NULL(freePlay.slideOf(FREE_PLAY_MODE)->object("players"));
    TEST_ASSERT_NULL(freePlay.slideOf(FREE_PLAY_MODE)->object("player_2"));
    // A press of + PLAYER adds a player once LVGL has handled the press, and the slide builds
    // anew with the second slot.
    lv_obj_t* join = freePlay.slideOf(FREE_PLAY_MODE)->object("join");
    TEST_ASSERT_NOT_NULL(join);
    lv_obj_send_event(join, LV_EVENT_CLICKED, nullptr);
    TEST_ASSERT_EQUAL_UINT8(1, freePlay.players());
    lv_timer_handler();
    TEST_ASSERT_EQUAL_UINT8(2, freePlay.players());
    TEST_ASSERT_NOT_NULL(freePlay.slideOf(FREE_PLAY_MODE)->object("player_2"));
    TEST_ASSERT_TRUE(freePlay.addPlayer());
    TEST_ASSERT_TRUE(freePlay.addPlayer());
    TEST_ASSERT_EQUAL_UINT8(Game::MAX_PLAYERS, freePlay.players());
    TEST_ASSERT_FALSE(freePlay.joinable());
    TEST_ASSERT_FALSE(freePlay.addPlayer());
    TEST_ASSERT_NULL(freePlay.slideOf(FREE_PLAY_MODE)->object("join"));
    TEST_ASSERT_NOT_NULL(freePlay.slideOf(FREE_PLAY_MODE)->object("player_4"));
    // The slot of the player whose turn it is is lit.
    TEST_ASSERT_EQUAL_HEX32(controls::color::BULB,
                            borderOf(*freePlay.slideOf(FREE_PLAY_MODE), "player_1"));
    freePlay.event({GPT2_CNT, EventType::SCREEN_TAPPED, 0, 0});
    freePlay.event({GPT2_CNT, EventType::SCREEN_HELD, 0, 0});
    TEST_ASSERT_EQUAL_UINT8(1, freePlay.currentPlayer());
    TEST_ASSERT_EQUAL_STRING("0",
                             lv_label_get_text(freePlay.slideOf(FREE_PLAY_MODE)->object("score")));
    TEST_ASSERT_EQUAL_HEX32(controls::color::BULB,
                            borderOf(*freePlay.slideOf(FREE_PLAY_MODE), "player_2"));
    TEST_ASSERT_EQUAL_STRING(
        "1,000", lv_label_get_text(freePlay.slideOf(FREE_PLAY_MODE)->object("score_1")));
    freePlay.event({GPT2_CNT, EventType::SCREEN_TAPPED, 0, 0});
    freePlay.event({GPT2_CNT, EventType::SCREEN_TAPPED, 0, 0});
    TEST_ASSERT_EQUAL_INT32(FREE_PLAY_POINTS, freePlay.score(0));
    TEST_ASSERT_EQUAL_INT32(2 * FREE_PLAY_POINTS, freePlay.score(1));
    for (int i = 0; i < 3; ++i) {
        pass(host);
        TEST_ASSERT_TRUE(host.phase() == GameHost::Phase::PLAY);
        freePlay.event({GPT2_CNT, EventType::SCREEN_HELD, 0, 0});
    }
    pass(host);
    TEST_ASSERT_TRUE(host.phase() == GameHost::Phase::POST_GAME);
    pass(host);
    TEST_ASSERT_EQUAL_UINT8(1, freePlay.players());
    host.launch(freePlay);
    TEST_ASSERT_TRUE(host.phase() == GameHost::Phase::INTRO);
    pass(host);
    TEST_ASSERT_TRUE(host.phase() == GameHost::Phase::PLAY);
    // On lamps with a left perimeter, the game lights it in a rainbow.
    constexpr uint16_t STRIP_LEDS = 10;
    Lighting stripLighting;
    Lamps stripLamps(stripLighting);
    Lamps::Settings groups;
    groups.of(Lamps::Group::PERIMETER_LEFT).chain = 0;
    groups.of(Lamps::Group::PERIMETER_LEFT).leds = STRIP_LEDS;
    Lighting::Settings chains;
    TEST_ASSERT_TRUE(Lamps::chainLeds(groups, chains.leds));
    stripLighting.configure(chains);
    stripLamps.configure(groups);
    TEST_ASSERT_TRUE(stripLighting.begin());
    TEST_ASSERT_TRUE(stripLamps.begin());
    Machine strip{screen, sounds, stripLamps, player, files, seaLion, viewFiles()};
    freePlay.stop();
    freePlay.start(strip);
    TEST_ASSERT_TRUE(stripLamps.update(GPT2_CNT));
    const CRGB* leds = stripLighting.chain(0);
    TEST_ASSERT_TRUE(leds[0] != CRGB());
    TEST_ASSERT_TRUE(leds[STRIP_LEDS - 2] != CRGB());
    TEST_ASSERT_TRUE(leds[0] != leds[STRIP_LEDS - 2]);
}

static void testBuiltInGames() {
    // The machine config the firmware carries, as it lands on a card.
    const std::string here = __FILE__;
    const std::string path =
        here.substr(0, here.find_last_of("/\\") + 1) + "../../src/resources/config.yml";
    std::ifstream in(path, std::ios::binary);
    TEST_ASSERT_TRUE_MESSAGE(in.good(), path.c_str());
    card.files[Config::PATH] =
        std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    static Config machineConfig(files);
    machineConfig.begin();
    static LampConfig lampConfig;
    lampSettings(machineConfig, lampConfig);
    static Lighting configLighting;
    static Lamps configLamps(configLighting);
    Lighting::Settings chains;
    TEST_ASSERT_TRUE(Lamps::chainLeds(lampConfig.settings, chains.leds));
    configLighting.configure(chains);
    configLamps.configure(lampConfig.settings);
    TEST_ASSERT_TRUE(configLighting.begin());
    TEST_ASSERT_TRUE(configLamps.begin());
    TEST_ASSERT_TRUE(configLamps.lampName(0) != nullptr);
    // Every game of the firmware passes its check against those lamps.
    static Machine onConfig{screen, sounds, configLamps, player, files, seaLion, viewFiles()};
    TEST_ASSERT_TRUE(GAME_COUNT > 0);
    for (size_t i = 0; i < GAME_COUNT; ++i) {
        const bool sound = GAMES[i]->check(onConfig);
        const FileProblem* first = GAMES[i]->mistake();
        TEST_ASSERT_TRUE_MESSAGE(sound, first == nullptr ? GAMES[i]->id() : first->text);
        TEST_ASSERT_NULL(first);
    }
    card.files.erase(Config::PATH);
}

static void testStop() {
    static Bumpers bumpers(lamps);
    machine.bumpers = &bumpers;
    Game* const games[] = {&gameA};
    GameHost host(machine, LINKS);
    host.begin(games, 1, false);
    pass(host);
    gameA.finished = true;
    pass(host);
    // The game turns the sea lion a full turn, which the switch clears.
    PinballEvents out;
    const uint32_t turn = MagneticRotaryDriver::STEPS;
    TEST_ASSERT_TRUE(seaLion.translate(driverEvent(DriverEventType::ROTOR_MOVED, 0, 1), out));
    TEST_ASSERT_TRUE(seaLion.translate(driverEvent(DriverEventType::ROTOR_STOPPED, 0, turn), out));
    TEST_ASSERT_EQUAL_INT32(1, seaLion.turns());
    TEST_ASSERT_TRUE(bumpers.translate(driverEvent(DriverEventType::SOLENOID_HIT, 0), out));
    TEST_ASSERT_EQUAL_UINT32(1, bumpers.hits(1));
    host.stop();
    for (int i = 0; i < 4; ++i) {
        pass(host);
    }
    assertCalls(
        {"guard /games/a", "a start settled", "arm", "a play", "a stop", "disarm", "guard none"});
    TEST_ASSERT_TRUE(host.phase() == GameHost::Phase::STOPPED);
    TEST_ASSERT_NULL(host.game());
    TEST_ASSERT_EQUAL_INT32(0, seaLion.turns());
    TEST_ASSERT_FALSE(seaLion.completedTurn());
    TEST_ASSERT_EQUAL_UINT32(0, bumpers.hits(1));
    machine.bumpers = nullptr;
}

// Counts the driver events the operator test would watch.
struct CountingWatcher final : DriverWatcher {
    void watch(const DriverEvent& e) override {
        ++count;
        lastType = e.type;
    }
    uint32_t count = 0;
    DriverEventType lastType = DriverEventType::DEVICE_FAILED;
};

static void testTestState() {
    Game* const games[] = {&gameA};
    HostLights lights(lamps);
    GameHost host(machine, {arm, guard, &lights});
    host.begin(games, 1, false);
    pass(host);
    gameA.finished = true;
    pass(host);
    TEST_ASSERT_NOT_NULL(host.game());
    CountingWatcher watcher;
    TEST_ASSERT_TRUE(host.enterTest(watcher));
    TEST_ASSERT_TRUE(host.testing());
    TEST_ASSERT_NULL(host.game());
    // a launch does nothing, no game starts and the host's show plays on
    calls.clear();
    host.launch(gameA);
    for (int i = 0; i < 4; ++i) {
        pass(host);
    }
    assertCalls({});
    TEST_ASSERT_NULL(host.game());
    TEST_ASSERT_EQUAL_STRING(HostLights::HOST_SHOW, lights.playing());
    // the show stops while the test holds the lights
    host.holdLights(true);
    pass(host);
    TEST_ASSERT_EQUAL_STRING("", lights.playing());
    host.holdLights(false);
    pass(host);
    TEST_ASSERT_EQUAL_STRING(HostLights::HOST_SHOW, lights.playing());
    host.holdLights(true);
    // every driver event reaches the watcher, and a fault still marks the list
    host.dispatch(driverEvent(DriverEventType::TOGGLE_SWITCHED, 0, 1));
    host.dispatch(
        driverEvent(DriverEventType::DEVICE_FAILED, faultSource(Device::SERVO, 0), FAULT_CODE));
    TEST_ASSERT_EQUAL_UINT32(2, watcher.count);
    TEST_ASSERT_TRUE(watcher.lastType == DriverEventType::DEVICE_FAILED);
    TEST_ASSERT_TRUE(host.failedDevices().isFailed(Device::SERVO, 0));
    // the end lets the held show play and the watcher takes no more events
    host.leaveTest();
    TEST_ASSERT_FALSE(host.testing());
    pass(host);
    TEST_ASSERT_EQUAL_STRING(HostLights::HOST_SHOW, lights.playing());
    host.dispatch(driverEvent(DriverEventType::TOGGLE_SWITCHED, 0, 0));
    TEST_ASSERT_EQUAL_UINT32(2, watcher.count);
    // outside a test the show takes no hold
    host.holdLights(true);
    pass(host);
    TEST_ASSERT_EQUAL_STRING(HostLights::HOST_SHOW, lights.playing());
    lights.stop();
}

// Runs passes until the host's screens reach @p stage, at most MOST_PASSES beyond the curtain's
// and the launch card's time.
// The lamps of the host's lights' tests: a left perimeter of LIGHTS_LEDS on chain A.
static Lighting stripLighting;
static Lamps stripLamps(stripLighting);
static Machine stripMachine{screen, sounds, stripLamps, player, files, seaLion, viewFiles()};

// Begins the strip's lamps once.
static void beginStrip() {
    static bool begun = false;
    if (begun) {
        return;
    }
    begun = true;
    Lamps::Settings groups;
    groups.of(Lamps::Group::PERIMETER_LEFT).chain = 0;
    groups.of(Lamps::Group::PERIMETER_LEFT).leds = LIGHTS_LEDS;
    Lighting::Settings chains;
    TEST_ASSERT_TRUE(Lamps::chainLeds(groups, chains.leds));
    stripLighting.configure(chains);
    stripLamps.configure(groups);
    TEST_ASSERT_TRUE(stripLighting.begin());
    TEST_ASSERT_TRUE(stripLamps.begin());
}

// Moves the clocks on by @p ms.
static void advanceMs(uint32_t ms) {
    GPT2_CNT = GPT2_CNT + ms * 1000;
    fakeMillis = GPT2_CNT / 1000;
}

// Gets what the strip shows one frame of the lamps later, with @p lights updated.
static const CRGB* shown(HostLights& lights) {
    advanceMs(Lamps::FRAME_US / 1000);
    lights.update(fakeMillis);
    TEST_ASSERT_TRUE(stripLamps.update(GPT2_CNT));
    return stripLighting.chain(0);
}

// Gets whether a lamp of the strip shows green, which the red show lacks and gold holds.
static bool anyGold(const CRGB* leds) {
    for (uint16_t i = 0; i < LIGHTS_LEDS; ++i) {
        if (leds[i].g > 0 && leds[i].b == 0) {
            return true;
        }
    }
    return false;
}

// Gets whether every lamp of the strip is dark.
static bool dark(const CRGB* leds) {
    for (uint16_t i = 0; i < LIGHTS_LEDS; ++i) {
        if (leds[i] != CRGB()) {
            return false;
        }
    }
    return true;
}

static void testHostLights() {
    beginStrip();
    HostLights lights(stripLamps);
    TEST_ASSERT_TRUE(lights.idle(fakeMillis));
    TEST_ASSERT_EQUAL_STRING(HostLights::HOST_SHOW, lights.playing());
    const CRGB* leds = shown(lights);
    TEST_ASSERT_TRUE(leds[0].r > 0);
    TEST_ASSERT_FALSE(anyGold(leds));
    // A second call goes on with the show that plays.
    TEST_ASSERT_TRUE(lights.idle(fakeMillis));
    lights.turn(true);
    TEST_ASSERT_TRUE(anyGold(shown(lights)));
    advanceMs(HostLights::TURN_MS);
    TEST_ASSERT_FALSE(anyGold(shown(lights)));
    lights.turn(false);
    TEST_ASSERT_TRUE(anyGold(shown(lights)));
    lights.flicker();
    leds = shown(lights);
    TEST_ASSERT_TRUE(leds[0].g > 0);
    lights.stop();
    TEST_ASSERT_EQUAL_STRING("", lights.playing());
    TEST_ASSERT_TRUE(dark(shown(lights)));
    TEST_ASSERT_TRUE(lights.boot(GameHost::BOOT_LAYER, fakeMillis));
    TEST_ASSERT_EQUAL_STRING(HostLights::BOOT_SHOW, lights.playing());
    for (uint32_t ms = 0; ms + Lamps::FRAME_US / 1000 < BOOT_SHOW_MS;
         ms += Lamps::FRAME_US / 1000) {
        shown(lights);
    }
    TEST_ASSERT_EQUAL_STRING(HostLights::BOOT_SHOW, lights.playing());
    shown(lights);
    shown(lights);
    TEST_ASSERT_EQUAL_STRING("", lights.playing());
    lights.stop();
}

static void testHostShow() {
    Game* const games[] = {&gameA};
    HostLights lights(lamps);
    GameHost host(machine, {nullptr, nullptr, &lights});
    host.begin(games, 1, false, false);
    pass(host);
    TEST_ASSERT_EQUAL_STRING(HostLights::HOST_SHOW, lights.playing());
    host.launch(gameA);
    TEST_ASSERT_EQUAL_STRING("", lights.playing());
    pass(host);
    pass(host);
    TEST_ASSERT_EQUAL_STRING("", lights.playing());
    host.stop();
    pass(host);
    TEST_ASSERT_EQUAL_STRING(HostLights::HOST_SHOW, lights.playing());
    lights.stop();
}

// Gets whether a lamp of the strip shows blue, which the boot show's first steps lack.
static bool anyBlue(const CRGB* leds) {
    for (uint16_t i = 0; i < LIGHTS_LEDS; ++i) {
        if (leds[i].b > 0) {
            return true;
        }
    }
    return false;
}

static void testFilmShow() {
    beginStrip();
    constexpr uint32_t frames = 50;
    card.files["/video/intro.rgb"] = std::string(size_t(frames) * W * H * 2, char(0));
    Game* const games[] = {&gameA};
    HostLights lights(stripLamps);
    GameHost host(stripMachine, {nullptr, nullptr, &lights});
    TEST_ASSERT_TRUE(host.add(sounds));
    TEST_ASSERT_TRUE(host.add(player));
    // The card holds the film's first frame back past the bumper's step, so the show waits dark.
    cardHeld = true;
    host.begin(games, 1, true);
    for (uint32_t ms = 0; ms < BUMPER_STEP_MS + BUMPER_STEP_FOR_MS; ms += PASS_US / 1000) {
        pass(host);
        stripLamps.update(GPT2_CNT);
        TEST_ASSERT_TRUE(dark(stripLighting.chain(0)));
    }
    TEST_ASSERT_EQUAL_STRING("", lights.playing());
    cardHeld = false;
    const uint32_t releasedUs = GPT2_CNT;
    uint32_t blueMs = 0;
    for (uint32_t i = 0; i < 2 * MOST_PASSES && blueMs == 0; ++i) {
        passWithSound(host);
        stripLamps.update(GPT2_CNT);
        blueMs = anyBlue(stripLighting.chain(0)) ? (GPT2_CNT - releasedUs) / 1000 : 0;
    }
    TEST_ASSERT_UINT32_WITHIN(STEP_LATE_MS / 2, BUMPER_STEP_MS + STEP_LATE_MS / 2, blueMs);
    for (uint32_t i = 0; i < 2 * MOST_PASSES && calls.empty(); ++i) {
        passWithSound(host);
    }
    assertCalls({"a start settled"});
    host.stop();
    lights.stop();
    card.files.erase("/video/intro.rgb");
}

static void passUntil(GameHost& host, HostScreens& screens, HostScreens::Stage stage) {
    const uint32_t most =
        (CURTAIN_MOST_MS + HostScreens::CURTAIN_HOLD_MS + HostScreens::LAUNCH_MS) * 1000 / PASS_US +
        MOST_PASSES;
    for (uint32_t i = 0; i < most && screens.stage() != stage; ++i) {
        pass(host);
        screens.update();
    }
    TEST_ASSERT_EQUAL_INT(int(stage), int(screens.stage()));
}

static void testChoice() {
    card.files["/games/x/game.yml"] = "title: X";
    Game* const games[] = {&gameA, &gameB};
    CardFault inserted;
    {
        GameHost host(machine, {});
        HostScreens screens(host, screen, files, inserted, config, sounds, touch, backlight);
        host.begin(games, 2, false, false);
        screens.begin();
        passUntil(host, screens, HostScreens::Stage::CHOICE);
        TEST_ASSERT_EQUAL_UINT8(3, screens.gameCount());
        TEST_ASSERT_EQUAL_STRING("a", screens.gameCard(0).name);
        TEST_ASSERT_FALSE(screens.gameCard(0).broken);
        TEST_ASSERT_EQUAL_STRING("b", screens.gameCard(1).name);
        TEST_ASSERT_EQUAL_STRING("X", screens.gameCard(2).name);
        TEST_ASSERT_TRUE(screens.gameCard(2).broken);
        assertCalls({});
        // A card the firmware cannot start stays, and the built-in game starts.
        screens.play(2);
        TEST_ASSERT_TRUE(screens.stage() == HostScreens::Stage::CHOICE);
        screens.play(0);
        passUntil(host, screens, HostScreens::Stage::PLAYING);
        assertCalls({"a start settled"});
        lv_obj_clean(ScreenAccess::hostLayer(screen));
    }
    card.files.erase("/games/x/game.yml");
    calls.clear();
    CardFault missing;
    missing.fault = {1, FAULT_CODE};
    GameHost host(machine, {});
    HostScreens screens(host, screen, files, missing, config, sounds, touch, backlight);
    host.begin(games, 2, false, false);
    screens.begin();
    passUntil(host, screens, HostScreens::Stage::NO_CARD);
    assertCalls({});
    screens.answer(true);
    passUntil(host, screens, HostScreens::Stage::PLAYING);
    assertCalls({"a start settled"});
    lv_obj_clean(ScreenAccess::hostLayer(screen));
}

static bool showsText(lv_obj_t* obj, const char* text);

static void testCardGames() {
    card.files["/games/x/game.yml"] =
        "format: 1\ntitle: Star X\nballs: 1\nneeds: [bells, targets, toggle_switch]\n"
        "variables: {score: 0}\n";
    card.files["/games/x/modes/base.yml"] =
        "priority: 0\non: {screen_tapped: score += 500, screen_held: ball.end}\n";
    card.files["/games/y/game.yml"] = "title: Y\n";
    Game* const games[] = {&gameA};
    CardFault inserted;
    GameHost host(machine, {nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, &cardGames});
    HostScreens screens(host, screen, files, inserted, config, sounds, touch, backlight);
    MachineParts parts;
    parts.add(MachinePart::TARGETS);
    screens.machineHas(parts);
    host.begin(games, 1, false, false);
    screens.begin();
    passUntil(host, screens, HostScreens::Stage::CHOICE);
    // The card of a game that needs a part the machine lacks is marked, and its dialog names the
    // parts. A card without a game opens none.
    TEST_ASSERT_TRUE(screens.gameCard(1).lacks);
    TEST_ASSERT_FALSE(screens.gameCard(0).lacks);
    screens.showNeeds(2);
    TEST_ASSERT_TRUE(screens.stage() == HostScreens::Stage::CHOICE);
    screens.showNeeds(1);
    TEST_ASSERT_TRUE(screens.stage() == HostScreens::Stage::NEEDS);
    lv_obj_t* layer = ScreenAccess::hostLayer(screen);
    TEST_ASSERT_TRUE(showsText(layer, "Star X NEEDS"));
    TEST_ASSERT_TRUE(showsText(layer, "Bells, toggle switch"));
    TEST_ASSERT_TRUE(showsText(layer, "Targets"));
    screens.answer(true);
    TEST_ASSERT_TRUE(screens.stage() == HostScreens::Stage::CHOICE);
    // The card's games follow the firmware's, each with the title its game.yml gives.
    TEST_ASSERT_EQUAL_UINT8(3, screens.gameCount());
    TEST_ASSERT_EQUAL_STRING("Star X", screens.gameCard(1).name);
    TEST_ASSERT_FALSE(screens.gameCard(1).broken);
    TEST_ASSERT_EQUAL_STRING("Y", screens.gameCard(2).name);
    TEST_ASSERT_TRUE(screens.gameCard(2).broken);
    TEST_ASSERT_EQUAL_STRING("game.yml", screens.gameCard(2).errorAt);
    TEST_ASSERT_EQUAL_STRING("format missing", screens.gameCard(2).error);
    screens.play(2);
    TEST_ASSERT_TRUE(screens.stage() == HostScreens::Stage::CHOICE);
    // The choice comes back from the good game with its card in the middle.
    TEST_ASSERT_EQUAL_UINT8(0, screens.middleCard());
    screens.play(1);
    passUntil(host, screens, HostScreens::Stage::PLAYING);
    screens.askToEnd();
    screens.answer(true);
    passUntil(host, screens, HostScreens::Stage::CHOICE);
    TEST_ASSERT_EQUAL_UINT8(1, screens.middleCard());
    // The good game starts from its card, plays and ends in Game over.
    screens.play(1);
    passUntil(host, screens, HostScreens::Stage::PLAYING);
    Game* x = cardGames.game(0);
    TEST_ASSERT_EQUAL_PTR(x, host.game());
    x->event({GPT2_CNT, EventType::SCREEN_TAPPED, 0, 0});
    TEST_ASSERT_EQUAL_INT64(500, x->score(0));
    x->event({GPT2_CNT, EventType::SCREEN_HELD, 0, 0});
    passUntil(host, screens, HostScreens::Stage::GAME_OVER);
    TEST_ASSERT_TRUE(host.phase() == GameHost::Phase::POST_GAME);
    card.files.erase("/games/x/game.yml");
    card.files.erase("/games/x/modes/base.yml");
    card.files.erase("/games/y/game.yml");
    host.stop();
    lv_obj_clean(ScreenAccess::hostLayer(screen));
}

static void testBrokenGame() {
    gameB.broken = true;
    Game* const games[] = {&gameA, &gameB};
    CardFault inserted;
    GameHost host(machine, {});
    HostScreens screens(host, screen, files, inserted, config, sounds, touch, backlight);
    host.begin(games, 2, false, false);
    screens.begin();
    passUntil(host, screens, HostScreens::Stage::CHOICE);
    TEST_ASSERT_FALSE(screens.gameCard(0).broken);
    TEST_ASSERT_TRUE(screens.gameCard(1).broken);
    TEST_ASSERT_EQUAL_STRING("b", screens.gameCard(1).errorAt);
    TEST_ASSERT_EQUAL_STRING("mode \"x\" declared twice", screens.gameCard(1).error);
    screens.play(1);
    TEST_ASSERT_TRUE(screens.stage() == HostScreens::Stage::CHOICE);
    // A launch of the game leaves the running game.
    screens.play(0);
    passUntil(host, screens, HostScreens::Stage::PLAYING);
    calls.clear();
    host.launch(gameB);
    for (int i = 0; i < 4; ++i) {
        pass(host);
    }
    assertCalls({});
    TEST_ASSERT_EQUAL_PTR(&gameA, host.game());
    lv_obj_clean(ScreenAccess::hostLayer(screen));
}

static void testEnd() {
    Game* const games[] = {&gameA};
    CardFault inserted;
    GameHost host(machine, {});
    HostScreens screens(host, screen, files, inserted, config, sounds, touch, backlight);
    host.begin(games, 1, false, false);
    screens.begin();
    // The card holds only the firmware's game, so it starts without the choice.
    passUntil(host, screens, HostScreens::Stage::PLAYING);
    screens.askToEnd();
    TEST_ASSERT_TRUE(screens.stage() == HostScreens::Stage::ENDING);
    screens.answer(false);
    TEST_ASSERT_TRUE(screens.stage() == HostScreens::Stage::PLAYING);
    screens.askToEnd();
    screens.answer(true);
    passUntil(host, screens, HostScreens::Stage::CHOICE);
    assertCalls({"a start settled", "a stop"});
    TEST_ASSERT_NULL(host.game());
    TEST_ASSERT_EQUAL_UINT8(1, screens.gameCount());
    lv_obj_clean(ScreenAccess::hostLayer(screen));
}

// Dispatches a touch event at a point and runs a pass.
static void touchAt(GameHost& host, HostScreens& screens, DriverEventType type, uint16_t x,
                    uint16_t y) {
    host.dispatch(driverEvent(type, 0, uint32_t(y) << 16 | x));
    pass(host);
    screens.update();
}

static void testChoiceLights() {
    beginStrip();
    Game* const games[] = {&gameA, &gameB};
    CardFault inserted;
    HostLights lights(stripLamps);
    GameHost host(stripMachine, {nullptr, nullptr, &lights});
    TEST_ASSERT_TRUE(host.add(screen));
    HostScreens screens(host, screen, files, inserted, config, sounds, touch, backlight);
    host.begin(games, 2, false, false);
    screens.begin();
    passUntil(host, screens, HostScreens::Stage::CHOICE);
    TEST_ASSERT_EQUAL_STRING(HostLights::HOST_SHOW, lights.playing());
    screens.turn(true);
    bool gold = false;
    for (uint32_t i = 0; i < MOST_PASSES && !gold; ++i) {
        pass(host);
        screens.update();
        gold = stripLamps.update(GPT2_CNT) && anyGold(stripLighting.chain(0));
    }
    TEST_ASSERT_TRUE(gold);
    // Play flickers in gold until the game starts behind the curtain.
    for (uint32_t i = 0; i < MOST_PASSES; ++i) {
        pass(host);
        screens.update();
    }
    screens.play(0);
    pass(host);
    screens.update();
    advanceMs(Lamps::FRAME_US / 1000);
    TEST_ASSERT_TRUE(stripLamps.update(GPT2_CNT));
    TEST_ASSERT_TRUE(stripLighting.chain(0)[0].g > 0);
    passUntil(host, screens, HostScreens::Stage::PLAYING);
    TEST_ASSERT_EQUAL_STRING("", lights.playing());
    host.stop();
    lights.stop();
    lv_obj_clean(ScreenAccess::hostLayer(screen));
}

// Swipes the host's menu open from the right edge.
static void swipeMenu(GameHost& host, HostScreens& screens) {
    // Past half the drawer's width.
    const int32_t drawer = viewFiles().find("edge-menu-view")->named("drawer")->width;
    touchAt(host, screens, DriverEventType::TOUCH_DOWN, W - 2, H / 2);
    for (uint16_t x = W - 2; x > W - drawer; x = uint16_t(x - SWIPE_STEP_PX)) {
        touchAt(host, screens, DriverEventType::TOUCH_MOVED, x, H / 2);
    }
    touchAt(host, screens, DriverEventType::TOUCH_UP, uint16_t(W - drawer), H / 2);
}

static void testMenuTap() {
    Game* const games[] = {&gameA};
    CardFault inserted;
    GameHost host(machine, {});
    TEST_ASSERT_TRUE(host.add(screen));
    HostScreens screens(host, screen, files, inserted, config, sounds, touch, backlight);
    host.begin(games, 1, false, false);
    screens.begin();
    passUntil(host, screens, HostScreens::Stage::PLAYING);
    swipeMenu(host, screens);
    for (int i = 0; i < 4; ++i) {
        pass(host);
        screens.update();
    }
    TEST_ASSERT_TRUE(screens.menuOpen());
    // A tap on the game, left of the drawer.
    touchAt(host, screens, DriverEventType::TOUCH_DOWN, TAP_X, H / 2);
    touchAt(host, screens, DriverEventType::TOUCH_UP, TAP_X, H / 2);
    for (int i = 0; i < 4; ++i) {
        pass(host);
        screens.update();
    }
    TEST_ASSERT_FALSE(screens.menuOpen());
    lv_obj_clean(ScreenAccess::hostLayer(screen));
}

// Gets the label below @p obj whose text is @p text, nullptr where there is none.
static lv_obj_t* withText(lv_obj_t* obj, const char* text) {
    if (lv_obj_check_type(obj, &lv_label_class) && strcmp(lv_label_get_text(obj), text) == 0) {
        return obj;
    }
    for (uint32_t i = 0; i < lv_obj_get_child_count(obj); ++i) {
        lv_obj_t* found = withText(lv_obj_get_child(obj, int32_t(i)), text);
        if (found != nullptr) {
            return found;
        }
    }
    return nullptr;
}

// Hands the host a pinball event through the component that makes it and runs a pass.
static void happen(GameHost& host, HostScreens& screens, DriverEventType type) {
    host.dispatch(driverEvent(type));
    pass(host);
    screens.update();
}

// A drain that holds and knows the balls the test sets.
struct StandInDrain : GameDrain {
    uint8_t held = 0;
    uint8_t knows = 0;
    uint8_t confirmed = 0;   // the balls held that only confirm() gave

    uint8_t stored() const override { return held; }
    uint8_t known() const override { return knows > held ? knows : held; }
    bool ballAt(Place place) const override { return held > (place == Place::FRONT ? 0 : 1); }
    bool release() override { return false; }
    bool releasing() const override { return false; }
    void confirm(uint8_t balls) override {
        confirmed = uint8_t(balls - held);
        held = balls;
        knows = balls;
    }
    void reset() override {
        held = uint8_t(held - confirmed);
        knows = uint8_t(knows - confirmed);
        confirmed = 0;
    }
};

// A scoop whose ball has rested for the time the test sets.
struct StandInScoop : GameScoop {
    uint32_t restMs = 0;
    uint8_t fired = 0;

    bool holding() const override { return restMs > 0; }
    uint32_t heldMs() const override { return restMs; }
    bool fire() override {
        fired = uint8_t(fired + 1);
        return true;
    }
};

static void testMissingBalls() {
    Game* const games[] = {&gameA};
    CardFault inserted;
    StandInDrain drain;
    StandInScoop scoop;
    machine.drain = &drain;
    machine.scoop = &scoop;
    {
        GameHost host(machine, {});
        HostScreens screens(host, screen, files, inserted, config, sounds, touch, backlight);
        host.begin(games, 1, false, false);
        screens.begin();
        // The page comes once the intro is done, and counts the balls as they come in.
        gameA.needed = 2;
        passUntil(host, screens, HostScreens::Stage::PLAYING);
        TEST_ASSERT_FALSE(screens.asksForBalls());
        gameA.finished = true;
        for (const char* text : {"0 of 2 in the drain", "1 of 2 in the drain"}) {
            pass(host);
            screens.update();
            TEST_ASSERT_TRUE(host.phase() == GameHost::Phase::INTRO);
            TEST_ASSERT_TRUE(screens.asksForBalls());
            TEST_ASSERT_NOT_NULL(withText(ScreenAccess::hostLayer(screen), text));
            drain.held = uint8_t(drain.held + 1);
        }
        pass(host);
        gameA.finished = false;
        screens.update();
        TEST_ASSERT_TRUE(host.phase() == GameHost::Phase::PLAY);
        TEST_ASSERT_FALSE(screens.asksForBalls());
        host.stop();
    }
    lv_obj_clean(ScreenAccess::hostLayer(screen));

    // One ball is enough for the game, but the drain knows of a second one, which rests in the
    // scoop.
    GameHost host(machine, {});
    host.begin(games, 1, false);
    gameA.needed = 1;
    drain.held = 1;
    drain.knows = 2;
    scoop.restMs = 5000;
    // The scoop kicks its ball out while the intro still runs.
    pass(host);
    pass(host);
    TEST_ASSERT_EQUAL_UINT8(1, scoop.fired);
    TEST_ASSERT_FALSE(host.waitsForBalls());
    gameA.finished = true;
    pass(host);
    TEST_ASSERT_TRUE(host.waitsForBalls());
    TEST_ASSERT_EQUAL_UINT8(2, host.ballsWanted());
    TEST_ASSERT_EQUAL_UINT8(1, host.ballsStored());
    pass(host);
    TEST_ASSERT_EQUAL_UINT8(1, scoop.fired);
    scoop.restMs = 0;
    drain.held = 2;
    pass(host);
    TEST_ASSERT_TRUE(host.phase() == GameHost::Phase::PLAY);
    TEST_ASSERT_FALSE(host.waitsForBalls());

    // A stop ends the wait, and with failed contacts the game begins without a ball.
    drain.held = 0;
    host.launch(gameA);
    for (int i = 0; i < 3; ++i) {
        pass(host);
    }
    TEST_ASSERT_TRUE(host.waitsForBalls());
    host.stop();
    TEST_ASSERT_FALSE(host.waitsForBalls());
    host.launch(gameA);
    for (int i = 0; i < 3; ++i) {
        pass(host);
    }
    TEST_ASSERT_TRUE(host.phase() == GameHost::Phase::INTRO);
    host.dispatch(
        driverEvent(DriverEventType::DEVICE_FAILED, faultSource(Device::CONTACTS, 0), FAULT_CODE));
    pass(host);
    TEST_ASSERT_TRUE(host.phase() == GameHost::Phase::PLAY);
    host.stop();
    machine.drain = nullptr;
    machine.scoop = nullptr;
    gameA.reset();
    calls.clear();
}

// Hands the host a flipper button's press or release and runs a pass.
static void flip(GameHost& host, HostScreens& screens, uint8_t button, bool down) {
    host.dispatch(driverEvent(DriverEventType::FLIPPER_BUTTON, button, down ? 1 : 0));
    pass(host);
    screens.update();
}

static void testConfirmBalls() {
    Game* const games[] = {&gameA};
    CardFault inserted;
    StandInDrain drain;
    machine.drain = &drain;
    GameHost host(machine, {});
    TEST_ASSERT_TRUE(host.add(screen));
    HostScreens screens(host, screen, files, inserted, config, sounds, touch, backlight);
    host.begin(games, 1, false, false);
    screens.begin();
    gameA.needed = 2;
    // No game waits yet, so there is nothing to confirm.
    host.confirmBalls();
    TEST_ASSERT_EQUAL_UINT8(0, drain.held);
    const auto tapPage = [&] {
        touchAt(host, screens, DriverEventType::TOUCH_DOWN, TAP_X, H / 2);
        touchAt(host, screens, DriverEventType::TOUCH_UP, TAP_X, H / 2);
    };
    for (const bool byFlippers : {false, true}) {
        gameA.finished = false;
        if (byFlippers) {
            // The next game asks for the balls again.
            host.launch(gameA);
            TEST_ASSERT_EQUAL_UINT8(0, drain.held);
        }
        passUntil(host, screens, HostScreens::Stage::PLAYING);
        gameA.finished = true;
        // LVGL lays the page out with its next frame, and a touch finds it only then.
        for (uint32_t i = 0; i < MOST_PASSES; ++i) {
            pass(host);
            screens.update();
        }
        TEST_ASSERT_TRUE(screens.asksForBalls());
        // One tap and one press of both leave the game waiting.
        if (byFlippers) {
            flip(host, screens, 0, true);
            flip(host, screens, 1, true);
            flip(host, screens, 0, false);
            flip(host, screens, 1, false);
        } else {
            tapPage();
        }
        TEST_ASSERT_TRUE(screens.asksForBalls());
        TEST_ASSERT_EQUAL_UINT8(0, drain.held);
        if (byFlippers) {
            flip(host, screens, 0, true);
            flip(host, screens, 1, true);
            flip(host, screens, 0, false);
        } else {
            tapPage();
        }
        gameA.finished = false;
        TEST_ASSERT_EQUAL_UINT8(2, drain.held);
        TEST_ASSERT_TRUE(host.phase() == GameHost::Phase::PLAY);
        if (byFlippers) {
            flip(host, screens, 1, false);
        }
        TEST_ASSERT_FALSE(screens.asksForBalls());
    }
    host.stop();
    machine.drain = nullptr;
    gameA.reset();
    calls.clear();
    lv_obj_clean(ScreenAccess::hostLayer(screen));
}

static void testMenuOverPages() {
    Game* const games[] = {&gameA};
    CardFault inserted;
    constexpr DriverEventType FAILED = DriverEventType::BALL_DRAINED;
    FakeComponent failed("failed", FAILED, 1, 0, EventType::RELEASE_FAILED);
    StandInDrain drain;
    machine.drain = &drain;
    GameHost host(machine, {});
    TEST_ASSERT_TRUE(host.add(screen));
    TEST_ASSERT_TRUE(host.add(failed));
    HostScreens screens(host, screen, files, inserted, config, sounds, touch, backlight);
    host.begin(games, 1, false, false);
    screens.begin();
    const auto wait = [&] {
        for (uint32_t i = 0; i < MOST_PASSES; ++i) {
            pass(host);
            screens.update();
        }
    };
    const auto both = [&] {
        for (const bool down : {true, false}) {
            flip(host, screens, 0, down);
            flip(host, screens, 1, down);
        }
    };
    gameA.needed = 1;
    for (const bool shaking : {false, true}) {
        if (shaking) {
            screens.play(0);
        }
        passUntil(host, screens, HostScreens::Stage::PLAYING);
        gameA.finished = !shaking;
        wait();
        if (shaking) {
            happen(host, screens, FAILED);
            wait();
        }
        TEST_ASSERT_EQUAL(shaking, screens.asksForShake());
        TEST_ASSERT_EQUAL(!shaking, screens.asksForBalls());
        swipeMenu(host, screens);
        wait();
        TEST_ASSERT_TRUE(screens.menuOpen());
        // A tap beside the menu closes it, and the page stays.
        touchAt(host, screens, DriverEventType::TOUCH_DOWN, TAP_X, H / 2);
        touchAt(host, screens, DriverEventType::TOUCH_UP, TAP_X, H / 2);
        TEST_ASSERT_FALSE(screens.menuOpen());
        wait();
        TEST_ASSERT_EQUAL(shaking, screens.asksForShake());
        TEST_ASSERT_EQUAL(!shaking, screens.asksForBalls());
        // The open menu takes the flipper buttons, so two presses of both confirm no ball.
        swipeMenu(host, screens);
        wait();
        both();
        both();
        TEST_ASSERT_EQUAL_UINT8(0, drain.held);
        // The menu ends the game from the page.
        screens.askToEnd();
        TEST_ASSERT_TRUE(screens.stage() == HostScreens::Stage::ENDING);
        screens.answer(true);
        passUntil(host, screens, HostScreens::Stage::CHOICE);
        TEST_ASSERT_FALSE(screens.asksForShake() || screens.asksForBalls());
        // The second game begins without a wait.
        gameA.finished = false;
        gameA.needed = 0;
    }
    machine.drain = nullptr;
    gameA.reset();
    calls.clear();
    lv_obj_clean(ScreenAccess::hostLayer(screen));
}

static void testShake() {
    Game* const games[] = {&gameA};
    CardFault inserted;
    // Two driver events stand for what the drain makes of a release.
    constexpr DriverEventType FAILED = DriverEventType::BALL_DRAINED;
    constexpr DriverEventType RELEASED = DriverEventType::BALL_RELEASED;
    FakeComponent failed("failed", FAILED, 1, 0, EventType::RELEASE_FAILED);
    FakeComponent released("released", RELEASED, 1, 0, EventType::BALL_RELEASED);
    GameHost host(machine, {});
    TEST_ASSERT_TRUE(host.add(failed));
    TEST_ASSERT_TRUE(host.add(released));
    HostScreens screens(host, screen, files, inserted, config, sounds, touch, backlight);
    host.begin(games, 1, false, false);
    screens.begin();
    passUntil(host, screens, HostScreens::Stage::PLAYING);
    TEST_ASSERT_FALSE(screens.asksForShake());
    // A failed retry leaves the page as it is.
    for (uint8_t tries = 0; tries < 2; ++tries) {
        happen(host, screens, FAILED);
        TEST_ASSERT_TRUE(screens.asksForShake());
    }
    // Everything else over the game stays above the page.
    lv_obj_t* lowest = lv_obj_get_child(ScreenAccess::hostLayer(screen), 0);
    TEST_ASSERT_NOT_NULL(withText(lowest, "THE BALL IS STUCK"));
    happen(host, screens, RELEASED);
    TEST_ASSERT_FALSE(screens.asksForShake());
    // The ball that stayed in the store is no matter of the next game.
    happen(host, screens, FAILED);
    screens.askToEnd();
    screens.answer(true);
    passUntil(host, screens, HostScreens::Stage::CHOICE);
    TEST_ASSERT_FALSE(screens.asksForShake());
    screens.play(0);
    passUntil(host, screens, HostScreens::Stage::PLAYING);
    pass(host);
    screens.update();
    TEST_ASSERT_FALSE(screens.asksForShake());
    host.stop();
    calls.clear();
    lv_obj_clean(ScreenAccess::hostLayer(screen));
}

static void testLevels() {
    Game* const games[] = {&gameA};
    CardFault inserted;
    card.files["/games/x/game.yml"] = "title: X";
    GameHost host(machine, {});
    HostScreens screens(host, screen, files, inserted, config, sounds, touch, backlight);
    host.begin(games, 1, false, false);
    screens.begin();
    passUntil(host, screens, HostScreens::Stage::CHOICE);
    screens.openSettings();
    TEST_ASSERT_TRUE(screens.stage() == HostScreens::Stage::SETTINGS);
    screens.openLevels(true);
    TEST_ASSERT_TRUE(screens.stage() == HostScreens::Stage::LEVELS);
    screens.setLevel(HostScreens::MUSIC, 40);
    for (uint8_t c = 1; c < AudioDriver::CHANNELS; ++c) {
        audio.files[c].clear();
    }
    // A drag along the effects' slider plays the bumper sound once, after it rests.
    screens.setLevel(HostScreens::EFFECTS, 80);
    pass(host);
    screens.update();
    screens.setLevel(HostScreens::EFFECTS, 120);
    const auto samples = [] {
        uint8_t n = 0;
        for (uint8_t c = 1; c < AudioDriver::CHANNELS; ++c) {
            n = uint8_t(n + (audio.files[c] == "/audio/bumper.wav" ? 1 : 0));
        }
        return n;
    };
    TEST_ASSERT_EQUAL_UINT8(0, samples());
    for (uint32_t i = 0; i < MOST_PASSES; ++i) {
        pass(host);
        screens.update();
    }
    TEST_ASSERT_EQUAL_UINT8_MESSAGE(1, samples(), "the effects' level plays the bumper sound once");
    TEST_ASSERT_EQUAL_INT32(100, screens.level(HostScreens::EFFECTS));
    TEST_ASSERT_EQUAL_DOUBLE(0.4, *config.get(ConfigKey::AUDIO_MUSIC_VOLUME, 0, 1));
    TEST_ASSERT_EQUAL_DOUBLE(1, *config.get(ConfigKey::AUDIO_EFFECTS_VOLUME, 0, 1));
    screens.back();
    TEST_ASSERT_TRUE(screens.stage() == HostScreens::Stage::SETTINGS);
    screens.openLevels(false);
    screens.setLevel(HostScreens::PLAYFIELD, 30);
    screens.setLevel(HostScreens::AMBIENT, 60);
    TEST_ASSERT_TRUE(backlight.begin());
    screens.setLevel(HostScreens::SCREEN, -10);
    TEST_ASSERT_EQUAL_INT32(0, screens.level(HostScreens::SCREEN));
    TEST_ASSERT_EQUAL_UINT8(Backlight::FLOOR_PERCENT, backlight.brightness());
    screens.setLevel(HostScreens::SCREEN, 50);
    TEST_ASSERT_EQUAL_UINT8((Backlight::FLOOR_PERCENT + Backlight::FULL_PERCENT) / 2,
                            backlight.brightness());
    TEST_ASSERT_EQUAL_FLOAT(0.3f, lamps.playfieldBrightness());
    TEST_ASSERT_EQUAL_FLOAT(0.6f, lamps.ambientBrightness());
    TEST_ASSERT_EQUAL_DOUBLE(0.3, *config.get(ConfigKey::LAMPS_PLAYFIELD_BRIGHTNESS, 0, 1));
    TEST_ASSERT_EQUAL_DOUBLE(0.5, *config.get(ConfigKey::BACKLIGHT_BRIGHTNESS, 0, 1));
    screens.back();
    screens.back();
    TEST_ASSERT_TRUE(screens.stage() == HostScreens::Stage::CHOICE);
    // The game switch clears the lamps, and the brightness the player set stands again.
    screens.play(0);
    passUntil(host, screens, HostScreens::Stage::PLAYING);
    TEST_ASSERT_EQUAL_FLOAT(0.3f, lamps.playfieldBrightness());
    TEST_ASSERT_EQUAL_FLOAT(0.6f, lamps.ambientBrightness());
    card.files.erase("/games/x/game.yml");
    lv_obj_clean(ScreenAccess::hostLayer(screen));
}

static void testTheme() {
    Game* const games[] = {&gameA};
    CardFault inserted;
    card.files["/games/x/game.yml"] = "title: X";
    GameHost host(machine, {});
    HostScreens screens(host, screen, files, inserted, config, sounds, touch, backlight);
    host.begin(games, 1, false, false);
    screens.begin();
    passUntil(host, screens, HostScreens::Stage::CHOICE);
    TEST_ASSERT_EQUAL_STRING("/audio/theme.wav", audio.files[0].c_str());
    const float under = audio.levels[0];
    const uint32_t stops = audio.stops[0];
    screens.play(0);
    passUntil(host, screens, HostScreens::Stage::PLAYING);
    TEST_ASSERT_TRUE(audio.stops[0] > stops);
    TEST_ASSERT_TRUE(audio.levels[0] > under);
    card.files.erase("/games/x/game.yml");
    lv_obj_clean(ScreenAccess::hostLayer(screen));
}

static void testChoiceMute() {
    Game* const games[] = {&gameA};
    CardFault inserted;
    card.files["/games/x/game.yml"] = "title: X";
    GameHost host(machine, {});
    HostScreens screens(host, screen, files, inserted, config, sounds, touch, backlight);
    host.begin(games, 1, false, false);
    screens.begin();
    passUntil(host, screens, HostScreens::Stage::CHOICE);
    lv_obj_t* speaker = withText(ScreenAccess::hostLayer(screen), LV_SYMBOL_VOLUME_MAX);
    TEST_ASSERT_NOT_NULL(speaker);
    lv_obj_send_event(lv_obj_get_parent(speaker), LV_EVENT_CLICKED, nullptr);
    pass(host);
    screens.update();
    TEST_ASSERT_TRUE(screens.muted());
    TEST_ASSERT_EQUAL_FLOAT(0, audio.levels[0]);
    TEST_ASSERT_NOT_NULL(withText(ScreenAccess::hostLayer(screen), controls::ICON_MUTED));
    // The sound stays muted through a game and after it.
    screens.play(0);
    passUntil(host, screens, HostScreens::Stage::PLAYING);
    for (uint8_t c = 0; c < AudioDriver::CHANNELS; ++c) {
        TEST_ASSERT_EQUAL_FLOAT(0, audio.levels[c]);
    }
    screens.askToEnd();
    screens.answer(true);
    passUntil(host, screens, HostScreens::Stage::CHOICE);
    TEST_ASSERT_TRUE(screens.muted());
    for (uint8_t c = 0; c < AudioDriver::CHANNELS; ++c) {
        TEST_ASSERT_EQUAL_FLOAT(0, audio.levels[c]);
    }
    speaker = withText(ScreenAccess::hostLayer(screen), controls::ICON_MUTED);
    TEST_ASSERT_NOT_NULL(speaker);
    lv_obj_send_event(lv_obj_get_parent(speaker), LV_EVENT_CLICKED, nullptr);
    pass(host);
    screens.update();
    TEST_ASSERT_FALSE(screens.muted());
    TEST_ASSERT_TRUE(audio.levels[0] > 0);
    TEST_ASSERT_TRUE(screens.stage() == HostScreens::Stage::CHOICE);
    card.files.erase("/games/x/game.yml");
    lv_obj_clean(ScreenAccess::hostLayer(screen));
}

static void testSavedMute() {
    Game* const games[] = {&gameA};
    CardFault inserted;
    // A game the firmware lacks keeps the host on the game choice.
    card.files["/games/x/game.yml"] = "title: X";
    {
        GameHost host(machine, {});
        HostScreens screens(host, screen, files, inserted, config, sounds, touch, backlight);
        host.begin(games, 1, false, false);
        screens.begin();
        passUntil(host, screens, HostScreens::Stage::CHOICE);
        screens.toggleMute();
        TEST_ASSERT_TRUE(config.get(ConfigKey::HOST_MUTED, false));
        lv_obj_clean(ScreenAccess::hostLayer(screen));
    }
    // The next start finds the mute in the config.
    GameHost host(machine, {});
    HostScreens screens(host, screen, files, inserted, config, sounds, touch, backlight);
    host.begin(games, 1, false, false);
    screens.begin();
    passUntil(host, screens, HostScreens::Stage::CHOICE);
    TEST_ASSERT_TRUE(screens.muted());
    for (uint8_t c = 0; c < AudioDriver::CHANNELS; ++c) {
        TEST_ASSERT_EQUAL_FLOAT(0, audio.levels[c]);
    }
    TEST_ASSERT_NOT_NULL(withText(ScreenAccess::hostLayer(screen), controls::ICON_MUTED));
    screens.toggleMute();
    TEST_ASSERT_FALSE(config.get(ConfigKey::HOST_MUTED, true));
    TEST_ASSERT_TRUE(audio.levels[0] > 0);
    card.files.erase("/games/x/game.yml");
    lv_obj_clean(ScreenAccess::hostLayer(screen));
}

static void testMenuLevels() {
    Game* const games[] = {&gameA};
    CardFault inserted;
    GameHost host(machine, {});
    HostScreens screens(host, screen, files, inserted, config, sounds, touch, backlight);
    host.begin(games, 1, false, false);
    screens.begin();
    passUntil(host, screens, HostScreens::Stage::PLAYING);
    screens.openLevels(true);
    TEST_ASSERT_TRUE(screens.stage() == HostScreens::Stage::LEVELS);
    screens.back();
    TEST_ASSERT_TRUE(screens.stage() == HostScreens::Stage::PLAYING);
    TEST_ASSERT_TRUE(host.game() == &gameA);
    screens.toggleMute();
    TEST_ASSERT_TRUE(screens.muted());
    for (uint8_t c = 0; c < AudioDriver::CHANNELS; ++c) {
        TEST_ASSERT_EQUAL_FLOAT(0, audio.levels[c]);
    }
    screens.toggleMute();
    TEST_ASSERT_FALSE(screens.muted());
    TEST_ASSERT_TRUE(audio.levels[0] > 0);
    lv_obj_clean(ScreenAccess::hostLayer(screen));
}

static void testExtras() {
    Game* const games[] = {&gameA};
    CardFault inserted;
    card.files["/games/x/game.yml"] = "title: X";
    GameHost host(machine, {});
    HostScreens screens(host, screen, files, inserted, config, sounds, touch, backlight);
    host.begin(games, 1, false, false);
    screens.begin();
    passUntil(host, screens, HostScreens::Stage::CHOICE);
    screens.openSettings();
    screens.openExtras();
    TEST_ASSERT_TRUE(screens.stage() == HostScreens::Stage::EXTRAS);
    TEST_ASSERT_TRUE(screens.bootFilm());
    TEST_ASSERT_TRUE(screens.replays());
    screens.setExtra(ExtrasView::ANIMATED, false);
    screens.setExtra(ExtrasView::BOOT_FILM, false);
    screens.setExtra(ExtrasView::REPLAYS, false);
    TEST_ASSERT_FALSE(config.get(ConfigKey::HOST_ANIMATED, true));
    TEST_ASSERT_FALSE(config.get(ConfigKey::HOST_BOOT_FILM, true));
    TEST_ASSERT_FALSE(config.get(ConfigKey::HOST_REPLAYS, true));
    TEST_ASSERT_FALSE(screens.bootFilm());
    TEST_ASSERT_FALSE(screens.replays());
    screens.setExtra(ExtrasView::REPLAYS, true);
    TEST_ASSERT_TRUE(config.get(ConfigKey::HOST_REPLAYS, false));
    TEST_ASSERT_TRUE(screens.replays());
    TEST_ASSERT_FALSE(controls::isAnimated());
    screens.setExtra(ExtrasView::ANIMATED, true);
    screens.back();
    TEST_ASSERT_TRUE(screens.stage() == HostScreens::Stage::SETTINGS);
    card.files.erase("/games/x/game.yml");
    lv_obj_clean(ScreenAccess::hostLayer(screen));
}

static void defineRated(GameBuilder& g) {
    g.setting("rounds", "Balls", 3, 1, 5).setting("level", "Difficulty", {"easy", "hard"});
    g.variable("score");
    g.mode(ModeName{"base"}).priority(0);
}

static void testGameSettings() {
    static GameInterpreter rated("rated", "Rated", defineRated);
    Game* const games[] = {&rated, &gameA};
    CardFault inserted;
    card.files["/games/rated/settings.yml"] = "rounds: 5\n";
    GameHost host(machine, {});
    HostScreens screens(host, screen, files, inserted, config, sounds, touch, backlight);
    host.begin(games, 2, false, false);
    screens.begin();
    passUntil(host, screens, HostScreens::Stage::CHOICE);
    screens.openSettings();
    screens.openGameList();
    TEST_ASSERT_TRUE(screens.stage() == HostScreens::Stage::GAME_LIST);
    screens.openGame(0);
    TEST_ASSERT_TRUE(screens.stage() == HostScreens::Stage::GAME_SETTINGS);
    TEST_ASSERT_EQUAL_PTR(&rated, screens.settingsPages().shownGame());
    // The page shows the values the file holds, and a tap past the largest leads to the smallest.
    TEST_ASSERT_EQUAL_INT32(5, rated.settingValue(0));
    screens.stepSetting(0);
    screens.stepSetting(1);
    TEST_ASSERT_EQUAL_STRING("rounds: 1\nlevel: hard\n",
                             card.files["/games/rated/settings.yml"].c_str());
    screens.back();
    TEST_ASSERT_TRUE(screens.stage() == HostScreens::Stage::GAME_LIST);
    screens.back();
    TEST_ASSERT_TRUE(screens.stage() == HostScreens::Stage::SETTINGS);
    screens.back();
    card.files.erase("/games/rated/settings.yml");
    lv_obj_clean(ScreenAccess::hostLayer(screen));
}

static void defineCarded(GameBuilder& g) {
    g.players(4).setting("rounds", "Balls", 3, 1, 5).ballsFrom("rounds");
    g.option("play", "GAME")
        .choice("standard", "STANDARD")
        .choice("timed", "TIMED")
        .choiceSets("points", 20)
        .choiceGoal(nullptr, 60000);
    g.card("TAP", "Every tap scores {points}.")
        .card("HOLD", "A held finger ends the ball.")
        .card("CLOCK", "The game ends after a minute.", "option.play.timed");
    g.variable("score").variable("points", 10);
    g.mode(ModeName{"base"}).priority(0);
}

static void testRules() {
    static GameInterpreter carded("carded", "Carded", defineCarded);
    Game* const games[] = {&carded, &gameA};
    CardFault inserted;
    card.files["/games/carded/settings.yml"] = "rounds: 5\noptions:\n  play: timed\n";
    GameHost host(machine, {});
    HostScreens screens(host, screen, files, inserted, config, sounds, touch, backlight);
    host.begin(games, 2, false, false);
    screens.begin();
    passUntil(host, screens, HostScreens::Stage::CHOICE);
    lv_obj_t* layer = ScreenAccess::hostLayer(screen);
    // The card names the balls the setting on the card gives, the lines of the picked choice and
    // the start values it gives.
    screens.openRules(0);
    TEST_ASSERT_TRUE(screens.stage() == HostScreens::Stage::RULES);
    TEST_ASSERT_NOT_NULL(withText(layer, "CARDED \u00B7 5 BALLS \u00B7 1 TO 4 PLAYERS"));
    TEST_ASSERT_NOT_NULL(withText(layer, "A held finger ends the ball."));
    TEST_ASSERT_NOT_NULL(withText(layer, "Every tap scores 20."));
    TEST_ASSERT_NOT_NULL(withText(layer, "The game ends after a minute."));
    screens.back();
    TEST_ASSERT_TRUE(screens.stage() == HostScreens::Stage::CHOICE);
    card.files["/games/carded/settings.yml"] = "rounds: 5\n";
    screens.openRules(0);
    TEST_ASSERT_NOT_NULL(withText(layer, "Every tap scores 10."));
    TEST_ASSERT_NULL(withText(layer, "The game ends after a minute."));
    screens.back();
    // A game without a card shows its title and the empty line, over the running game.
    screens.play(1);
    passUntil(host, screens, HostScreens::Stage::PLAYING);
    screens.openRules(0);
    TEST_ASSERT_TRUE(screens.stage() == HostScreens::Stage::PLAYING);
    screens.openRules();
    TEST_ASSERT_TRUE(screens.stage() == HostScreens::Stage::RULES);
    TEST_ASSERT_NOT_NULL(withText(layer, "A"));
    TEST_ASSERT_NOT_NULL(withText(layer, "This game has no rule card."));
    screens.back();
    TEST_ASSERT_TRUE(screens.stage() == HostScreens::Stage::PLAYING);
    TEST_ASSERT_TRUE(host.game() == &gameA);
    card.files.erase("/games/carded/settings.yml");
    lv_obj_clean(layer);
}

static void defineKept(GameBuilder& g) {
    g.variable("score");
    g.variable("played", 0, Scope::MACHINE).title("Games played");
    g.variable("hidden", 0, Scope::MACHINE);
    g.mode(ModeName{"base"}).priority(0);
}

static void testResetStats() {
    static GameInterpreter kept("kept", "Kept", defineKept);
    Game* const games[] = {&kept, &gameA};
    CardFault inserted;
    card.files["/games/kept/highscores.yml"] = "scores:\n  - {name: ANNA, score: 1200}\n";
    card.files["/games/kept/machine.yml"] = "played: 7\nhidden: 3\n";
    card.files["/names.yml"] = "names: [ANNA]\n";
    GameHost host(machine, {});
    HostScreens screens(host, screen, files, inserted, config, sounds, touch, backlight);
    host.begin(games, 2, false, false);
    screens.begin();
    passUntil(host, screens, HostScreens::Stage::CHOICE);
    screens.openSettings();
    screens.openGameList();
    screens.openGame(0);
    // A game without settings opens on STATS with its list and its titled machine variable.
    TEST_ASSERT_TRUE(screens.stage() == HostScreens::Stage::GAME_SETTINGS);
    lv_obj_t* layer = ScreenAccess::hostLayer(screen);
    TEST_ASSERT_NOT_NULL(withText(layer, "ANNA"));
    TEST_ASSERT_NOT_NULL(withText(layer, "Games played"));
    TEST_ASSERT_NOT_NULL(withText(layer, "7"));
    TEST_ASSERT_EQUAL_UINT8(1, kept.statCount());
    // CANCEL leaves everything.
    screens.askReset();
    TEST_ASSERT_TRUE(screens.settingsPages().askingReset());
    screens.answerReset(false);
    TEST_ASSERT_FALSE(screens.settingsPages().askingReset());
    TEST_ASSERT_EQUAL_UINT32(1, card.files.count("/games/kept/highscores.yml"));
    // RESET empties the list and the variables and removes their files. The names stay.
    screens.askReset();
    screens.answerReset(true);
    TEST_ASSERT_TRUE(screens.stage() == HostScreens::Stage::GAME_SETTINGS);
    TEST_ASSERT_EQUAL_UINT32(0, card.files.count("/games/kept/highscores.yml"));
    TEST_ASSERT_EQUAL_UINT32(0, card.files.count("/games/kept/machine.yml"));
    TEST_ASSERT_EQUAL_UINT32(1, card.files.count("/names.yml"));
    TEST_ASSERT_EQUAL_INT64(0, kept.value("played"));
    TEST_ASSERT_EQUAL_INT64(0, kept.value("hidden"));
    TEST_ASSERT_NULL(withText(layer, "ANNA"));
    TEST_ASSERT_NOT_NULL(withText(layer, "No high scores yet"));
    // A second reset finds no files and still succeeds.
    screens.askReset();
    screens.answerReset(true);
    TEST_ASSERT_TRUE(screens.stage() == HostScreens::Stage::GAME_SETTINGS);
    screens.back();
    screens.back();
    screens.back();
    card.files.erase("/names.yml");
    lv_obj_clean(layer);
}

// Gets the controller's readings at a picture's pixel under the touch driver's default edges.
static Finger rawAt(TouchPoint p) {
    const auto at = [](int32_t first, int32_t last, int32_t pixel, int32_t pixels) {
        const int32_t span = (last - first) * pixel;
        const int32_t half = (pixels - 1) / 2;
        return uint16_t(first + (span >= 0 ? span + half : span - half) / (pixels - 1));
    };
    return {true, at(Touch::RAW_LEFT, Touch::RAW_RIGHT, p.x, Display::WIDTH),
            at(Touch::RAW_TOP, Touch::RAW_BOTTOM, p.y, Display::HEIGHT)};
}

static void testTouchCalibration() {
    constexpr uint16_t INSET = CalibrateTouchView::MARK_INSET_PX;
    constexpr uint32_t STEP_MS = 20;
    TouchCalibration c;
    c.start();
    uint32_t ms = 1000;
    const Finger none = {false, 0, 0};
    // A touch lifted before REST_MS takes no mark.
    const Finger first = rawAt(TouchCalibration::center(0, INSET));
    TEST_ASSERT_TRUE(c.take(first, ms) == TouchCalibration::Step::WAITING);
    TEST_ASSERT_TRUE(c.take(first, ms + TouchCalibration::REST_MS / 2) ==
                     TouchCalibration::Step::WAITING);
    TEST_ASSERT_TRUE(c.take(none, ms + TouchCalibration::REST_MS / 2) ==
                     TouchCalibration::Step::WAITING);
    TEST_ASSERT_EQUAL_UINT8(0, c.mark());
    ms = ms + TouchCalibration::REST_MS;
    // A finger that slides further than SLOP starts its rest again.
    Finger slid = first;
    slid.x = uint16_t(slid.x + TouchCalibration::SLOP * 3);
    c.take(slid, ms);
    TEST_ASSERT_TRUE(c.take(first, ms + TouchCalibration::REST_MS - STEP_MS) ==
                     TouchCalibration::Step::WAITING);
    ms = ms + TouchCalibration::REST_MS * 3;
    c.take(none, ms);
    for (uint8_t m = 0; m < TouchCalibration::MARKS; ++m) {
        const Finger f = rawAt(TouchCalibration::center(m, INSET));
        Finger jitter = f;
        TouchCalibration::Step s = TouchCalibration::Step::WAITING;
        for (uint32_t t = 0; t < TouchCalibration::REST_MS + STEP_MS; t += STEP_MS) {
            // The readings wander by one around the mark, which the average evens out.
            jitter.x = uint16_t(f.x + (t / STEP_MS) % 3 - 1);
            jitter.y = uint16_t(f.y + (t / STEP_MS + 1) % 3 - 1);
            s = c.take(jitter, ms + t);
        }
        TEST_ASSERT_TRUE(s == TouchCalibration::Step::HELD);
        ms = ms + TouchCalibration::REST_MS + STEP_MS;
        s = c.take(none, ms);
        TEST_ASSERT_TRUE(s == (m + 1 == TouchCalibration::MARKS ? TouchCalibration::Step::DONE
                                                                : TouchCalibration::Step::NEXT));
    }
    Touch::Settings edges;
    TEST_ASSERT_TRUE(c.edges(INSET, edges));
    TEST_ASSERT_UINT16_WITHIN(1, Touch::RAW_LEFT, edges.rawLeft);
    TEST_ASSERT_UINT16_WITHIN(1, Touch::RAW_RIGHT, edges.rawRight);
    TEST_ASSERT_UINT16_WITHIN(1, Touch::RAW_TOP, edges.rawTop);
    TEST_ASSERT_UINT16_WITHIN(1, Touch::RAW_BOTTOM, edges.rawBottom);
    // Four marks at one place give no edges.
    c.start();
    for (uint8_t m = 0; m < TouchCalibration::MARKS; ++m) {
        c.take(first, ms);
        c.take(first, ms + TouchCalibration::REST_MS);
        c.take(none, ms + TouchCalibration::REST_MS);
        ms = ms + TouchCalibration::REST_MS * 2;
    }
    TEST_ASSERT_EQUAL_UINT8(TouchCalibration::MARKS, c.mark());
    TEST_ASSERT_FALSE(c.edges(INSET, edges));
}

// Ends a read of the touch controller now, with a finger at the controller's readings or none.
static void touchRead(const Finger& f) {
    constexpr uint8_t EVENT_FLAG = 0x80;   // FT6x06: P1_XH's upper bits hold the event flag
    constexpr uint8_t BYTE_BITS = 8;
    // The picture's x follows the panel's y, and its y the panel's x.
    const uint16_t panelX = f.y;
    const uint16_t panelY = f.x;
    const uint8_t bytes[] = {uint8_t(f.down ? 1 : 0), uint8_t(EVENT_FLAG | panelX >> BYTE_BITS),
                             uint8_t(panelX), uint8_t(panelY >> BYTE_BITS), uint8_t(panelY)};
    touchBus.end(*touchBus.reading, bytes, 0);
    DriverEvent sink[8];
    touchEvents.read(sink, 8);
}

static void testService() {
    Game* const games[] = {&gameA};
    CardFault inserted;
    card.files["/games/x/game.yml"] = "title: X";
    GameHost host(machine, {});
    HostScreens screens(host, screen, files, inserted, config, sounds, touch, backlight);
    host.begin(games, 1, false, false);
    screens.begin();
    passUntil(host, screens, HostScreens::Stage::CHOICE);
    screens.openSettings();
    screens.openService();
    TEST_ASSERT_TRUE(screens.stage() == HostScreens::Stage::SERVICE);
    screens.setAdapter(ServiceView::LARGE_ADAPTER_A);
    TEST_ASSERT_EQUAL_DOUBLE(6, *config.get(ConfigKey::LIGHTING_ADAPTER_A, 0, 10));
    screens.setAdapter(4);
    TEST_ASSERT_EQUAL_DOUBLE(6, *config.get(ConfigKey::LIGHTING_ADAPTER_A, 0, 10));
    screens.setAdapter(ServiceView::SMALL_ADAPTER_A);
    // Cancel leads back to Service.
    screens.calibrate();
    TEST_ASSERT_TRUE(screens.stage() == HostScreens::Stage::CALIBRATING);
    screens.back();
    TEST_ASSERT_TRUE(screens.stage() == HostScreens::Stage::SERVICE);
    // The calibration reads each mark at readings shifted by 20 from the defaults' places.
    constexpr uint16_t SHIFT = 20;
    TEST_ASSERT_TRUE(touch.begin());
    screens.calibrate();
    for (uint8_t m = 0; m < TouchCalibration::MARKS; ++m) {
        Finger f = rawAt(TouchCalibration::center(m, CalibrateTouchView::MARK_INSET_PX));
        f.x = uint16_t(f.x + SHIFT);
        f.y = uint16_t(f.y + SHIFT);
        const uint32_t rest = TouchCalibration::REST_MS * 1000 / PASS_US + 2;
        for (uint32_t i = 0; i < rest; ++i) {
            touchRead(f);
            pass(host);
            screens.update();
        }
        touchRead({false, 0, 0});
        pass(host);
        screens.update();
    }
    TEST_ASSERT_TRUE(screens.stage() == HostScreens::Stage::SERVICE);
    const Touch::Settings s = touch.settings();
    TEST_ASSERT_UINT16_WITHIN(1, Touch::RAW_LEFT + SHIFT, s.rawLeft);
    TEST_ASSERT_UINT16_WITHIN(1, Touch::RAW_RIGHT + SHIFT, s.rawRight);
    TEST_ASSERT_UINT16_WITHIN(1, Touch::RAW_TOP + SHIFT, s.rawTop);
    TEST_ASSERT_UINT16_WITHIN(1, Touch::RAW_BOTTOM + SHIFT, s.rawBottom);
    TEST_ASSERT_EQUAL_DOUBLE(s.rawLeft, *config.get(ConfigKey::TOUCH_LEFT_EDGE, 0, 4095));
    TEST_ASSERT_EQUAL_DOUBLE(s.rawBottom, *config.get(ConfigKey::TOUCH_BOTTOM_EDGE, 0, 4095));
    screens.back();
    TEST_ASSERT_TRUE(screens.stage() == HostScreens::Stage::SETTINGS);
    touch.configure({});
    card.files.erase("/games/x/game.yml");
    lv_obj_clean(ScreenAccess::hostLayer(screen));
}

// A recording of two ball sensors, whose measurements a test lets arrive.
struct FakeRecording : SensorRecording {
    Step current = Step::REST;
    bool cleared = false;
    uint8_t ballOn = SENSORS;        // the channel of the last ball measurement
    uint8_t savedOn = SENSORS;       // the channel of the last save
    const char* refusal = nullptr;   // what save() answers
    Recorded scoop = Recorded::NO;   // what the list shows of channel 4

    uint8_t sensors(Sensor (&out)[SENSORS]) const override {
        out[0].channel = 4;
        snprintf(out[0].name, sizeof out[0].name, "Scoop");
        out[0].recorded = scoop;
        out[1].channel = 9;
        snprintf(out[1].name, sizeof out[1].name, "Sensor 9");
        out[1].recorded = Recorded::AGAIN;
        return 2;
    }
    bool measureClear() override {
        if (current == Step::MEASURING) {
            return false;
        }
        current = Step::MEASURING;
        return true;
    }
    bool measureBall(uint8_t channel) override {
        if (!cleared || current == Step::MEASURING) {
            return false;
        }
        ballOn = channel;
        current = Step::MEASURING;
        return true;
    }
    Step step(int32_t& percent) const override {
        percent = 0;
        return current;
    }
    const char* save(uint8_t channel) override {
        savedOn = channel;
        if (refusal == nullptr) {
            scoop = Recorded::YES;
        }
        return refusal;
    }

    // Lets the measurement that runs arrive.
    void arrive() {
        cleared = true;
        current = Step::MEASURED;
    }
};

// Presses the row or the button whose label reads @p text, and runs a pass.
// Gets whether an object or one of its parents is hidden.
static bool hiddenUp(lv_obj_t* obj) {
    for (; obj != nullptr; obj = lv_obj_get_parent(obj)) {
        if (lv_obj_is_hidden(obj)) {
            return true;
        }
    }
    return false;
}

// Presses the label with a text on the uppermost page that holds one.
static void pressTop(GameHost& host, HostScreens& screens, const char* text) {
    lv_obj_t* layer = ScreenAccess::hostLayer(screen);
    lv_obj_t* label = nullptr;
    for (uint32_t i = lv_obj_get_child_count(layer); i > 0 && label == nullptr; --i) {
        label = withText(lv_obj_get_child(layer, int32_t(i - 1)), text);
    }
    TEST_ASSERT_NOT_NULL_MESSAGE(label, text);
    lv_obj_send_event(lv_obj_get_parent(label), LV_EVENT_CLICKED, nullptr);
    pass(host);
    screens.update();
}

static void pressText(GameHost& host, HostScreens& screens, const char* text) {
    lv_obj_t* label = withText(ScreenAccess::hostLayer(screen), text);
    TEST_ASSERT_NOT_NULL_MESSAGE(label, text);
    lv_obj_send_event(lv_obj_get_parent(label), LV_EVENT_CLICKED, nullptr);
    pass(host);
    screens.update();
}

static void testRecord() {
    Game* const games[] = {&gameA};
    CardFault inserted;
    card.files["/games/x/game.yml"] = "title: X";
    GameHost host(machine, {});
    HostScreens screens(host, screen, files, inserted, config, sounds, touch, backlight);
    FakeRecording recording;
    screens.useRecording(recording);
    host.begin(games, 1, false, false);
    screens.begin();
    passUntil(host, screens, HostScreens::Stage::CHOICE);
    screens.openSettings();
    screens.openService();
    // Service's row leads to the list, which names each sensor with whether it is recorded.
    pressText(host, screens, "Ball sensors");
    TEST_ASSERT_TRUE(screens.stage() == HostScreens::Stage::SENSORS);
    TEST_ASSERT_NOT_NULL(withText(ScreenAccess::hostLayer(screen), "Not recorded"));
    TEST_ASSERT_NOT_NULL(withText(ScreenAccess::hostLayer(screen), "Record it again"));
    pressText(host, screens, "Scoop");
    TEST_ASSERT_TRUE(screens.stage() == HostScreens::Stage::RECORDING);
    // The clear track comes first, then the ball on the sensor, then the save.
    pressText(host, screens, "START");
    TEST_ASSERT_TRUE(recording.current == SensorRecording::Step::MEASURING);
    recording.arrive();
    pass(host);
    screens.update();
    pressText(host, screens, "START");
    TEST_ASSERT_EQUAL_UINT8(4, recording.ballOn);
    recording.arrive();
    pass(host);
    screens.update();
    TEST_ASSERT_EQUAL_UINT8(4, recording.savedOn);
    TEST_ASSERT_NOT_NULL(
        withText(ScreenAccess::hostLayer(screen), "The next start uses the new values."));
    // DONE leads back to the list, which shows the sensor recorded.
    pressText(host, screens, "DONE");
    TEST_ASSERT_TRUE(screens.stage() == HostScreens::Stage::SENSORS);
    TEST_ASSERT_NOT_NULL(withText(ScreenAccess::hostLayer(screen), "Recorded"));
    // A save the recording refuses ends the page with the reason.
    recording.refusal = "The ball reads too low.";
    pressText(host, screens, "Sensor 9");
    pressText(host, screens, "START");
    recording.arrive();
    pass(host);
    screens.update();
    pressText(host, screens, "START");
    recording.arrive();
    pass(host);
    screens.update();
    TEST_ASSERT_EQUAL_UINT8(9, recording.savedOn);
    TEST_ASSERT_NOT_NULL(withText(ScreenAccess::hostLayer(screen), "The ball reads too low."));
    // Readings that do not arrive end it as well.
    pressText(host, screens, "DONE");
    pressText(host, screens, "Sensor 9");
    pressText(host, screens, "START");
    recording.current = SensorRecording::Step::FAILED;
    pass(host);
    screens.update();
    TEST_ASSERT_NOT_NULL(
        withText(ScreenAccess::hostLayer(screen), "The sensors gave no readings."));
    pressText(host, screens, "DONE");
    screens.back();
    TEST_ASSERT_TRUE(screens.stage() == HostScreens::Stage::SERVICE);
    screens.back();
    card.files.erase("/games/x/game.yml");
    lv_obj_clean(ScreenAccess::hostLayer(screen));
}

static void testRestart() {
    Game* const games[] = {&gameA};
    CardFault inserted;
    card.files["/games/x/game.yml"] = "title: X";
    {
        GameHost host(machine, {});
        HostScreens screens(host, screen, files, inserted, config, sounds, touch, backlight);
        screens.restarted(HostScreens::Restart::COIL);
        host.begin(games, 1, false, false);
        screens.begin();
        passUntil(host, screens, HostScreens::Stage::RESTARTED);
        screens.answer(true);
        passUntil(host, screens, HostScreens::Stage::CHOICE);
        lv_obj_clean(ScreenAccess::hostLayer(screen));
    }
    {
        GameHost host(machine, {});
        HostScreens screens(host, screen, files, inserted, config, sounds, touch, backlight);
        host.begin(games, 1, false, false);
        screens.begin();
        bool noticed = false;
        for (uint32_t i = 0; i < MOST_PASSES && screens.stage() != HostScreens::Stage::CHOICE;
             ++i) {
            pass(host);
            screens.update();
            noticed = noticed || screens.stage() == HostScreens::Stage::RESTARTED ||
                      screens.stage() == HostScreens::Stage::REPORT;
        }
        TEST_ASSERT_FALSE(noticed);
        TEST_ASSERT_TRUE(screens.stage() == HostScreens::Stage::CHOICE);
        lv_obj_clean(ScreenAccess::hostLayer(screen));
    }
    card.files.erase("/games/x/game.yml");
}

static void testOutOfMemory() {
    card.files["/games/x/game.yml"] = "title: X";
    Game* const games[] = {&gameA, &gameB};
    CardFault inserted;
    {
        GameHost host(machine, {});
        HostScreens screens(host, screen, files, inserted, config, sounds, touch, backlight);
        host.begin(games, 2, false, false);
        screens.begin();
        passUntil(host, screens, HostScreens::Stage::CHOICE);
        // A build into no parent misses its widgets, as one without room in LVGL's heap does.
        Slide starved;
        struct : SlideContext {
        } none;
        const SlideLayout* layout = viewFiles().find("notice-view");
        TEST_ASSERT_NOT_NULL(layout);
        starved.build(nullptr, *layout, none);
        Presses::noteMissed(starved, *layout);
        passUntil(host, screens, HostScreens::Stage::OUT_OF_MEMORY);
        TEST_ASSERT_NOT_NULL(withText(ScreenAccess::hostLayer(screen), "OUT OF MEMORY"));
        screens.answer(true);
        TEST_ASSERT_TRUE(screens.stage() == HostScreens::Stage::CHOICE);
        lv_obj_clean(ScreenAccess::hostLayer(screen));
    }
    card.files.erase("/games/x/game.yml");
}

static void testStartReport() {
    Game* const games[] = {&gameA};
    CardFault inserted;
    card.files["/games/x/game.yml"] = "title: X";
    GameHost host(machine, {});
    HostScreens screens(host, screen, files, inserted, config, sounds, touch, backlight);
    host.begin(games, 1, false, false);
    host.dispatch(
        driverEvent(DriverEventType::DEVICE_FAILED, faultSource(Device::SERVO, 0), FAULT_CODE));
    screens.begin();
    passUntil(host, screens, HostScreens::Stage::REPORT);
    // Details lead to the warning lights, and their Back on to the game choice.
    screens.answer(false);
    TEST_ASSERT_TRUE(screens.stage() == HostScreens::Stage::STATUS);
    screens.back();
    TEST_ASSERT_TRUE(screens.stage() == HostScreens::Stage::CHOICE);
    card.files.erase("/games/x/game.yml");
    lv_obj_clean(ScreenAccess::hostLayer(screen));
}

// Gets whether a label below @p obj shows a text that holds @p text.
static bool showsText(lv_obj_t* obj, const char* text) {
    if (lv_obj_check_type(obj, &lv_label_class) &&
        strstr(lv_label_get_text(obj), text) != nullptr) {
        return true;
    }
    for (uint32_t i = 0; i < lv_obj_get_child_count(obj); ++i) {
        if (showsText(lv_obj_get_child(obj, int32_t(i)), text)) {
            return true;
        }
    }
    return false;
}

static void testFaultCauses() {
    char cause[FAULT_CAUSE_BYTES];
    // RM LPI2C, MSR: NDF is bit 10 and PLTF bit 13.
    constexpr uint32_t NO_ANSWER = 1u << 10;
    constexpr uint32_t HELD_LOW = 1u << 13;
    TEST_ASSERT_TRUE(faultCause(Device::TOGGLE_SWITCH, NO_ANSWER, cause));
    TEST_ASSERT_EQUAL_STRING("No answer from the expander", cause);
    // A line held low keeps every chip from answering, so it ranks first.
    TEST_ASSERT_TRUE(faultCause(Device::ROTARY_SENSOR, HELD_LOW | NO_ANSWER, cause));
    TEST_ASSERT_EQUAL_STRING("A bus line stays low", cause);
    TEST_ASSERT_TRUE(
        faultCause(Device::IR_SENSING, IrSensing::FAR_FROM_BUILD | IrSensing::DARK, cause));
    TEST_ASSERT_EQUAL_STRING("Sensor far from build values", cause);
    TEST_ASSERT_TRUE(faultCause(Device::BREAK_BEAM, 0, cause));
    TEST_ASSERT_EQUAL_STRING("The beam stays broken", cause);
    TEST_ASSERT_TRUE(faultCause(Device::LED_CHAINS, Lighting::NO_ROOM, cause));
    TEST_ASSERT_EQUAL_STRING("Too little memory", cause);
    // Every device with no flag and with each flag alone gets a whole cause.
    for (uint8_t d = 0; d < uint8_t(Device::COUNT); ++d) {
        for (uint8_t bit = 0; bit <= 32; ++bit) {
            const uint32_t code = bit == 32 ? 0 : 1u << bit;
            TEST_ASSERT_TRUE(faultCause(Device(d), code, cause));
            TEST_ASSERT_GREATER_THAN(0, strlen(cause));
        }
    }
    // The start report names the cause first.
    Game* const games[] = {&gameA};
    CardFault inserted;
    card.files["/games/x/game.yml"] = "title: X";
    GameHost host(machine, {});
    HostScreens screens(host, screen, files, inserted, config, sounds, touch, backlight);
    host.begin(games, 1, false, false);
    host.dispatch(driverEvent(DriverEventType::DEVICE_FAILED, faultSource(Device::TOGGLE_SWITCH, 0),
                              NO_ANSWER));
    screens.begin();
    passUntil(host, screens, HostScreens::Stage::REPORT);
    TEST_ASSERT_TRUE(showsText(ScreenAccess::hostLayer(screen),
                               "No answer from the expander. The game goes on without it."));
    screens.answer(true);
    card.files.erase("/games/x/game.yml");
    lv_obj_clean(ScreenAccess::hostLayer(screen));
}

static void testConfigReport() {
    Game* const games[] = {&gameA};
    CardFault inserted;
    card.files["/games/x/game.yml"] = "title: X";
    card.files[Config::PATH] = "radio:\n  gain: 4\nhost:\n  boot_film: false\n";
    static Config warned(files);
    warned.begin();
    TEST_ASSERT_EQUAL_UINT16(1, warned.warnings());
    {
        // Without a failed device, the config's warning alone shows the start report.
        GameHost host(machine, {});
        HostScreens screens(host, screen, files, inserted, warned, sounds, touch, backlight);
        host.begin(games, 1, false, false);
        screens.begin();
        passUntil(host, screens, HostScreens::Stage::REPORT);
        lv_obj_t* layer = ScreenAccess::hostLayer(screen);
        TEST_ASSERT_TRUE(showsText(layer, "CONFIG WARNINGS"));
        TEST_ASSERT_TRUE(showsText(layer, "config.yml: 1 warning"));
        TEST_ASSERT_TRUE(showsText(layer, "radio: unknown key, skipped"));
        screens.answer(true);
        TEST_ASSERT_TRUE(screens.stage() == HostScreens::Stage::CHOICE);
        // Service names the warning beside the config.
        screens.openSettings();
        screens.openService();
        TEST_ASSERT_TRUE(showsText(layer, " read, 1 warning#"));
        lv_obj_clean(layer);
    }
    card.files[Config::PATH] = "host:\n  boot_film: [\n";
    warned.begin();
    {
        GameHost host(machine, {});
        HostScreens screens(host, screen, files, inserted, warned, sounds, touch, backlight);
        host.begin(games, 1, false, false);
        screens.begin();
        passUntil(host, screens, HostScreens::Stage::REPORT);
        lv_obj_t* layer = ScreenAccess::hostLayer(screen);
        TEST_ASSERT_TRUE(showsText(layer, "CONFIG REJECTED"));
        TEST_ASSERT_TRUE(showsText(layer, "config.yml rejected"));
        screens.answer(true);
        screens.openSettings();
        screens.openService();
        TEST_ASSERT_TRUE(showsText(layer, " rejected#"));
        lv_obj_clean(layer);
    }
    card.files.erase(Config::PATH);
    card.files.erase("/games/x/game.yml");
}

// A drain whose two places hold the balls the test puts there.
struct StoreDrain : GameDrain {
    bool front = false;
    bool back = false;
    uint8_t stored() const override { return uint8_t((front ? 1 : 0) + (back ? 1 : 0)); }
    uint8_t known() const override { return stored(); }
    bool ballAt(Place place) const override { return place == Place::FRONT ? front : back; }
    bool release() override { return false; }
    bool releasing() const override { return false; }
    void confirm(uint8_t) override {}
    void reset() override {}
};

// Gets whether the bulb that stands before a label glows.
static bool bulbGlows(lv_obj_t* obj, const char* text) {
    lv_obj_t* before = nullptr;
    for (uint32_t i = 0; i < lv_obj_get_child_count(obj); ++i) {
        lv_obj_t* child = lv_obj_get_child(obj, int32_t(i));
        if (before != nullptr && lv_obj_check_type(child, &lv_label_class) &&
            strcmp(lv_label_get_text(child), text) == 0) {
            return lv_obj_get_style_shadow_width(before, LV_PART_MAIN) > 0;
        }
        if (bulbGlows(child, text)) {
            return true;
        }
        before = child;
    }
    return false;
}

static void testStatus() {
    Game* const games[] = {&gameA};
    CardFault inserted;
    card.files["/games/x/game.yml"] = "title: X";
    GameHost host(machine, {});
    HostScreens screens(host, screen, files, inserted, config, sounds, touch, backlight);
    host.begin(games, 1, false, false);
    screens.begin();
    passUntil(host, screens, HostScreens::Stage::CHOICE);
    constexpr uint8_t SEPARATOR = 5;
    constexpr uint8_t SPEAKER = 7;
    constexpr uint8_t SCREEN = 10;
    screens.openSettings();
    // The watched screen confirms it works, the watched separator and the speaker cannot.
    TEST_ASSERT_TRUE(screens.tileLight(SCREEN) == controls::Light::WORKS);
    TEST_ASSERT_TRUE(screens.tileLight(SEPARATOR) == controls::Light::UNCONFIRMED);
    TEST_ASSERT_TRUE(screens.tileLight(SPEAKER) == controls::Light::UNCONFIRMED);
    host.dispatch(
        driverEvent(DriverEventType::DEVICE_FAILED, faultSource(Device::TOUCH, 0), FAULT_CODE));
    TEST_ASSERT_TRUE(screens.tileLight(SCREEN) == controls::Light::FAILED);
    logWarning("host", "a warning of the status test");
    screens.openStatus();
    TEST_ASSERT_TRUE(screens.stage() == HostScreens::Stage::STATUS);
    // The store's bulbs follow the balls while the page shows.
    StoreDrain store;
    machine.drain = &store;
    lv_obj_t* layer = ScreenAccess::hostLayer(screen);
    screens.update();
    TEST_ASSERT_TRUE(showsText(layer, "Front ball"));
    TEST_ASSERT_FALSE(bulbGlows(layer, "Front ball"));
    store.front = true;
    screens.update();
    TEST_ASSERT_TRUE(bulbGlows(layer, "Front ball"));
    TEST_ASSERT_FALSE(bulbGlows(layer, "Back ball"));
    store.front = false;
    store.back = true;
    screens.update();
    TEST_ASSERT_FALSE(bulbGlows(layer, "Front ball"));
    TEST_ASSERT_TRUE(bulbGlows(layer, "Back ball"));
    machine.drain = nullptr;
    // A device that works opens nothing, a failed one its dialog over the warning lights.
    screens.openTile(SEPARATOR);
    TEST_ASSERT_TRUE(screens.stage() == HostScreens::Stage::STATUS);
    screens.openTile(SCREEN);
    TEST_ASSERT_TRUE(screens.stage() == HostScreens::Stage::STATUS);
    TEST_ASSERT_NOT_NULL(lv_obj_get_child(ScreenAccess::hostLayer(screen), -1));
    screens.openWarnings();
    TEST_ASSERT_TRUE(screens.stage() == HostScreens::Stage::WARNINGS);
    screens.back();
    TEST_ASSERT_TRUE(screens.stage() == HostScreens::Stage::STATUS);
    screens.back();
    TEST_ASSERT_TRUE(screens.stage() == HostScreens::Stage::SETTINGS);
    // From the menu, the warning lights stand over the running game.
    host.dispatch(driverEvent(DriverEventType::DEVICE_RECOVERED, faultSource(Device::TOUCH, 0)));
    screens.back();
    screens.play(0);
    passUntil(host, screens, HostScreens::Stage::PLAYING);
    screens.openStatus();
    TEST_ASSERT_TRUE(screens.stage() == HostScreens::Stage::STATUS);
    screens.back();
    TEST_ASSERT_TRUE(screens.stage() == HostScreens::Stage::PLAYING);
    TEST_ASSERT_TRUE(host.game() == &gameA);
    card.files.erase("/games/x/game.yml");
    lv_obj_clean(ScreenAccess::hostLayer(screen));
}

// Lets time pass in one step, then runs a pass of the host and its screens.
static void wait(GameHost& host, HostScreens& screens, uint32_t ms) {
    GPT2_CNT = GPT2_CNT + ms * 1000;
    pass(host);
    screens.update();
}

// Ends the running test game's play with @p points for its players and runs to Game over.
static void endGame(GameHost& host, HostScreens& screens, std::vector<int64_t> points) {
    gameA.playerCount = uint8_t(points.size());
    for (size_t p = 0; p < points.size(); ++p) {
        gameA.points[p] = points[p];
    }
    gameA.finished = true;
    passUntil(host, screens, HostScreens::Stage::GAME_OVER);
}

static void testPostGame() {
    Game* const games[] = {&gameA};
    CardFault inserted;
    GameHost host(machine, {});
    HostScreens screens(host, screen, files, inserted, config, sounds, touch, backlight);
    screens.loadSaved(games, 1);
    host.begin(games, 1, false, false);
    screens.begin();
    passUntil(host, screens, HostScreens::Stage::PLAYING);
    endGame(host, screens, {500});
    TEST_ASSERT_TRUE(host.phase() == GameHost::Phase::POST_GAME);
    // Without a known name the keyboard asks at once.
    screens.goOn();
    TEST_ASSERT_TRUE(screens.stage() == HostScreens::Stage::NAMING);
    screens.enterName("LEA");
    passUntil(host, screens, HostScreens::Stage::HIGH_SCORES);
    TEST_ASSERT_NULL(host.game());
    TEST_ASSERT_EQUAL_STRING("LEA", screens.highScores().entry(0).name);
    TEST_ASSERT_TRUE(screens.highScores().entry(0).fresh);
    pass(host);
    TEST_ASSERT_NOT_EQUAL(std::string::npos, card.files["/games/a/highscores.yml"].find("LEA"));
    TEST_ASSERT_NOT_EQUAL(std::string::npos, card.files["/names.yml"].find("LEA"));
    // Play again starts the same game, and the next game asks both players in turn.
    gameA.finished = false;
    screens.afterScores(true);
    passUntil(host, screens, HostScreens::Stage::PLAYING);
    TEST_ASSERT_TRUE(host.game() == &gameA);
    endGame(host, screens, {300, 900});
    screens.goOn();
    TEST_ASSERT_TRUE(screens.stage() == HostScreens::Stage::CHOOSING);
    TEST_ASSERT_EQUAL_UINT8(0, screens.namedPlayer());
    screens.chooseName(0);
    // LEA, the one known name, went to the first player, so the keyboard asks the second at once.
    TEST_ASSERT_TRUE(screens.stage() == HostScreens::Stage::NAMING);
    TEST_ASSERT_EQUAL_UINT8(1, screens.namedPlayer());
    screens.enterName("TOM");
    passUntil(host, screens, HostScreens::Stage::HIGH_SCORES);
    const HighScoreList& list = screens.highScores();
    TEST_ASSERT_EQUAL_UINT8(3, list.count());
    TEST_ASSERT_EQUAL_STRING("TOM", list.entry(0).name);
    TEST_ASSERT_EQUAL_STRING("LEA", list.entry(1).name);
    TEST_ASSERT_FALSE(list.entry(1).fresh);
    TEST_ASSERT_EQUAL_STRING("LEA", list.entry(2).name);
    TEST_ASSERT_EQUAL_UINT32(2, screens.knownNames().count("LEA"));
    // A score that misses the list, Game over and a name left alone go on by themselves, and
    // the countdown starts the game again.
    gameA.finished = false;
    screens.afterScores(true);
    passUntil(host, screens, HostScreens::Stage::PLAYING);
    endGame(host, screens, {0});
    wait(host, screens, HostScreens::GAME_OVER_MS);
    TEST_ASSERT_TRUE(screens.stage() == HostScreens::Stage::CHOOSING);
    wait(host, screens, HostScreens::NAME_IDLE_MS);
    passUntil(host, screens, HostScreens::Stage::HIGH_SCORES);
    TEST_ASSERT_EQUAL_UINT8(3, screens.highScores().count());
    TEST_ASSERT_EQUAL_UINT32(2, screens.knownNames().count("LEA"));
    gameA.finished = false;
    wait(host, screens, HostScreens::PLAY_AGAIN_S * 1000);
    TEST_ASSERT_TRUE(screens.stage() == HostScreens::Stage::CLOSING);
    passUntil(host, screens, HostScreens::Stage::PLAYING);
    // Games leads to the game choice.
    endGame(host, screens, {100});
    screens.goOn();
    screens.skipName();
    passUntil(host, screens, HostScreens::Stage::HIGH_SCORES);
    TEST_ASSERT_EQUAL_STRING(HighScoreList::SKIPPED, screens.highScores().entry(3).name);
    screens.afterScores(false);
    passUntil(host, screens, HostScreens::Stage::CHOICE);
    TEST_ASSERT_NULL(host.game());
    TEST_ASSERT_EQUAL_UINT32(900, screens.gameCard(0).highScore);
    card.files.erase("/games/a/highscores.yml");
    card.files.erase("/names.yml");
    lv_obj_clean(ScreenAccess::hostLayer(screen));
}

// Gets the label that shows @p text below @p root, nullptr where none does.
static lv_obj_t* labelOf(lv_obj_t* root, const char* text) {
    struct Search {
        const char* text;
        lv_obj_t* found;
    } search = {text, nullptr};
    lv_obj_tree_walk(
        root,
        [](lv_obj_t* o, void* s) {
            auto* d = static_cast<Search*>(s);
            if (lv_obj_check_type(o, &lv_label_class) &&
                strcmp(lv_label_get_text(o), d->text) == 0) {
                d->found = o;
                return LV_OBJ_TREE_WALK_END;
            }
            return LV_OBJ_TREE_WALK_NEXT;
        },
        &search);
    return search.found;
}

static void testChampions() {
    card.files["/names.yml"] = "names:\n  - {name: ANNA, count: 2}\n";
    Game* const games[] = {&gameA};
    CardFault inserted;
    GameHost host(machine, {});
    HostScreens screens(host, screen, files, inserted, config, sounds, touch, backlight);
    screens.loadSaved(games, 1);
    host.begin(games, 1, false, false);
    screens.begin();
    passUntil(host, screens, HostScreens::Stage::PLAYING);
    gameA.categories = 2;
    gameA.loops[0] = 3;
    gameA.loops[1] = 5000000000;
    endGame(host, screens, {500, 200});
    screens.goOn();
    // Only the second player took records, so only that player's box carries the tag, which names
    // the first record and counts the second.
    TEST_ASSERT_TRUE(screens.stage() == HostScreens::Stage::CHOOSING);
    TEST_ASSERT_NULL(labelOf(ScreenAccess::hostLayer(screen), "CHAMPION ·"));
    TEST_ASSERT_NOT_NULL(labelOf(ScreenAccess::hostLayer(screen), "ANNA"));
    screens.otherName();
    screens.enterName("LEA");
    TEST_ASSERT_TRUE(screens.stage() == HostScreens::Stage::CHOOSING);
    TEST_ASSERT_NOT_NULL(labelOf(ScreenAccess::hostLayer(screen), "CHAMPION ·"));
    TEST_ASSERT_NOT_NULL(labelOf(ScreenAccess::hostLayer(screen), "LOOP MASTER +1"));
    screens.otherName();
    screens.enterName("TOM");
    passUntil(host, screens, HostScreens::Stage::HIGH_SCORES);
    TEST_ASSERT_EQUAL_UINT8(2, screens.highScores().champions());
    const HighScoreList::Champion& loops = screens.highScores().champion(0);
    TEST_ASSERT_EQUAL_STRING("Loop Master", loops.title);
    TEST_ASSERT_EQUAL_STRING("TOM", loops.name);
    TEST_ASSERT_TRUE(loops.value == 5000000000);
    TEST_ASSERT_TRUE(loops.fresh);
    pass(host);
    const std::string& saved = card.files["/games/a/highscores.yml"];
    TEST_ASSERT_NOT_EQUAL(std::string::npos, saved.find("Loop Master"));
    TEST_ASSERT_NOT_EQUAL(std::string::npos, saved.find("5000000000"));
    // The high scores show the list and keep it until the tab CHAMPIONS shows the champions. A
    // tab starts the countdown to Play again anew.
    lv_obj_t* title = labelOf(ScreenAccess::hostLayer(screen), "Loop Master");
    TEST_ASSERT_NOT_NULL(title);
    lv_obj_t* records = lv_obj_get_parent(lv_obj_get_parent(title));
    TEST_ASSERT_TRUE(lv_obj_is_hidden(records));
    const uint32_t almostMs = (HostScreens::PLAY_AGAIN_S - 1) * 1000;
    wait(host, screens, almostMs);
    TEST_ASSERT_TRUE(lv_obj_is_hidden(records));
    screens.showChampions(true);
    TEST_ASSERT_TRUE(screens.championsShown());
    TEST_ASSERT_FALSE(lv_obj_is_hidden(records));
    wait(host, screens, almostMs);
    TEST_ASSERT_TRUE(screens.stage() == HostScreens::Stage::HIGH_SCORES);
    screens.showChampions(false);
    TEST_ASSERT_FALSE(screens.championsShown());
    TEST_ASSERT_TRUE(lv_obj_is_hidden(records));
    wait(host, screens, almostMs);
    TEST_ASSERT_TRUE(screens.stage() == HostScreens::Stage::HIGH_SCORES);
    card.files.erase("/games/a/highscores.yml");
    card.files.erase("/names.yml");
    lv_obj_clean(ScreenAccess::hostLayer(screen));
}

static void testScoresFiles() {
    // The card holds a list and the names from an earlier start.
    card.files["/games/a/highscores.yml"] = "scores:\n  - {name: ANNA, score: 800}\n";
    card.files["/names.yml"] = "names:\n  - {name: ANNA, count: 4}\nlast: [ANNA]\n";
    Game* const games[] = {&gameA};
    CardFault inserted;
    {
        GameHost host(machine, {});
        HostScreens screens(host, screen, files, inserted, config, sounds, touch, backlight);
        screens.loadSaved(games, 1);
        host.begin(games, 1, false, false);
        screens.begin();
        passUntil(host, screens, HostScreens::Stage::PLAYING);
        TEST_ASSERT_EQUAL_UINT32(800, screens.highScores().best());
        endGame(host, screens, {200});
        screens.goOn();
        TEST_ASSERT_TRUE(screens.stage() == HostScreens::Stage::CHOOSING);
        screens.chooseName(0);
        passUntil(host, screens, HostScreens::Stage::HIGH_SCORES);
        TEST_ASSERT_EQUAL_UINT8(2, screens.highScores().count());
        TEST_ASSERT_EQUAL_UINT32(5, screens.knownNames().count("ANNA"));
        pass(host);
        TEST_ASSERT_NOT_EQUAL(std::string::npos, card.files["/games/a/highscores.yml"].find("200"));
        lv_obj_clean(ScreenAccess::hostLayer(screen));
    }
    // A broken list stays as it is on the card, and the game's list lasts in memory.
    const std::string broken = "scores: [\n";
    card.files["/games/a/highscores.yml"] = broken;
    gameA.reset();
    {
        GameHost host(machine, {});
        HostScreens screens(host, screen, files, inserted, config, sounds, touch, backlight);
        screens.loadSaved(games, 1);
        host.begin(games, 1, false, false);
        screens.begin();
        passUntil(host, screens, HostScreens::Stage::PLAYING);
        TEST_ASSERT_EQUAL_UINT8(0, screens.highScores().count());
        endGame(host, screens, {300});
        screens.goOn();
        screens.chooseName(0);
        passUntil(host, screens, HostScreens::Stage::HIGH_SCORES);
        pass(host);
        TEST_ASSERT_EQUAL_STRING(broken.c_str(), card.files["/games/a/highscores.yml"].c_str());
        TEST_ASSERT_EQUAL_UINT8(1, screens.highScores().count());
        TEST_ASSERT_EQUAL_UINT32(6, screens.knownNames().count("ANNA"));
        lv_obj_clean(ScreenAccess::hostLayer(screen));
    }
    // Without a card, the built-in game keeps its list in memory and writes nothing.
    card.files.erase("/games/a/highscores.yml");
    card.files.erase("/names.yml");
    gameA.reset();
    CardFault missing;
    missing.fault = {1, FAULT_CODE};
    GameHost host(machine, {});
    HostScreens screens(host, screen, files, missing, config, sounds, touch, backlight);
    screens.loadSaved(games, 1);
    host.begin(games, 1, false, false);
    screens.begin();
    passUntil(host, screens, HostScreens::Stage::NO_CARD);
    screens.answer(true);
    passUntil(host, screens, HostScreens::Stage::PLAYING);
    endGame(host, screens, {700});
    screens.goOn();
    screens.enterName("TOM");
    passUntil(host, screens, HostScreens::Stage::HIGH_SCORES);
    gameA.finished = false;
    screens.afterScores(true);
    passUntil(host, screens, HostScreens::Stage::PLAYING);
    TEST_ASSERT_EQUAL_UINT32(700, screens.highScores().best());
    TEST_ASSERT_EQUAL_UINT32(0, card.files.count("/games/a/highscores.yml"));
    TEST_ASSERT_EQUAL_UINT32(0, card.files.count("/names.yml"));
    lv_obj_clean(ScreenAccess::hostLayer(screen));
}

static void testSetupLists() {
    // The card holds the list of a game before it had options, which counts as the first
    // setup's.
    card.files["/games/a/highscores.yml"] = "scores:\n  - {name: ANNA, score: 800}\n";
    gameA.reset();
    gameA.firstKey = "challenge.easy";
    gameA.setupKey = "challenge.easy";
    gameA.kept = {"challenge.easy", "challenge.hard"};
    Game* const games[] = {&gameA};
    CardFault inserted;
    GameHost host(machine, {});
    HostScreens screens(host, screen, files, inserted, config, sounds, touch, backlight);
    screens.loadSaved(games, 1);
    host.begin(games, 1, false, false);
    screens.begin();
    passUntil(host, screens, HostScreens::Stage::PLAYING);
    TEST_ASSERT_EQUAL_UINT32(800, screens.highScores().best());
    // A setup picked since keeps a list of times, which takes no champions and no player without
    // a time.
    gameA.setupKey = "challenge.hard";
    gameA.kind = ScoreKind::TIME;
    gameA.times[0] = 48200;
    gameA.categories = 1;
    gameA.loops[0] = 7;
    endGame(host, screens, {10, 20});
    screens.goOn();
    screens.enterName("MAXI");
    screens.skipName();
    passUntil(host, screens, HostScreens::Stage::HIGH_SCORES);
    const HighScoreList& list = screens.highScores();
    TEST_ASSERT_TRUE(list.byTime());
    TEST_ASSERT_EQUAL_UINT8(1, list.count());
    TEST_ASSERT_EQUAL_STRING("MAXI", list.entry(0).name);
    TEST_ASSERT_TRUE(list.entry(0).score == 48200);
    TEST_ASSERT_EQUAL_UINT8(0, list.champions());
    pass(host);
    const std::string saved = card.files["/games/a/highscores.yml"];
    TEST_ASSERT_NOT_EQUAL(std::string::npos, saved.find("lists:"));
    TEST_ASSERT_NOT_EQUAL(std::string::npos, saved.find("ANNA"));
    TEST_ASSERT_NOT_EQUAL(std::string::npos, saved.find("time: 48200"));
    // A setup that keeps no list asks for no names, writes nothing and offers Games and Play
    // again on Game over.
    gameA.kind = ScoreKind::NONE;
    gameA.finished = false;
    screens.afterScores(true);
    passUntil(host, screens, HostScreens::Stage::PLAYING);
    endGame(host, screens, {300});
    screens.goOn();
    TEST_ASSERT_TRUE(screens.stage() == HostScreens::Stage::GAME_OVER);
    lv_obj_t* layer = ScreenAccess::hostLayer(screen);
    TEST_ASSERT_NOT_NULL(withText(layer, "GAMES"));
    TEST_ASSERT_EQUAL_UINT8(0, screens.highScores().count());
    TEST_ASSERT_EQUAL_STRING(saved.c_str(), card.files["/games/a/highscores.yml"].c_str());
    gameA.finished = false;
    screens.afterScores(true);
    passUntil(host, screens, HostScreens::Stage::PLAYING);
    // The first setup gets its list back from the card, and Games on Game over of a setup without
    // a list leads to the game choice.
    endGame(host, screens, {300});
    screens.afterScores(false);
    passUntil(host, screens, HostScreens::Stage::CHOICE);
    gameA.kind = ScoreKind::SCORE;
    gameA.setupKey = "challenge.easy";
    gameA.finished = false;
    screens.play(0);
    passUntil(host, screens, HostScreens::Stage::PLAYING);
    TEST_ASSERT_EQUAL_UINT32(800, screens.highScores().best());
    gameA.reset();
    card.files.erase("/games/a/highscores.yml");
    card.files.erase("/names.yml");
    lv_obj_clean(ScreenAccess::hostLayer(screen));
}

static void defineRace(GameBuilder& g) {
    g.players(2).setting("rounds", "Balls", 3, 3, 5).ballsFrom("rounds");
    g.option("play", "MODE")
        .choice("classic", "CLASSIC", "Score as much as you can.")
        .choice("race", "RACE", "Reach 100 points first.")
        .choiceGoal("score >= 100")
        .choiceHighScores(ScoreKind::TIME)
        .choice("free", "FREE", "Play without a list.")
        .choiceHighScores(ScoreKind::NONE);
    // The levels share one list, so the game keeps six lists.
    g.option("level", "LEVEL", 1, true)
        .choice("easy", "EASY")
        .choice("normal", "NORMAL")
        .choice("hard", "HARD");
    g.variable("score");
    g.mode(ModeName{"base"}).priority(0);
}

// Gets the game with options, its picks and its setting back at the start.
static GameInterpreter& raceGame() {
    static GameInterpreter race("race", "Rally", defineRace);
    race.changePick(0, 0);
    race.changePick(1, 1);
    race.changeSetting(0, 3);
    return race;
}

// Removes every file of the race from the card, so the card lists no further game.
static void forgetRace() {
    for (auto f = card.files.begin(); f != card.files.end();) {
        f = f->first.rfind("/games/race/", 0) == 0 ? card.files.erase(f) : std::next(f);
    }
}

// The keys of the race's lists at three balls.
constexpr char CLASSIC_KEY[] = "play.classic rounds=3";
constexpr char RACE_KEY[] = "play.race rounds=3";

static void testSetupTexts() {
    GameInterpreter& race = raceGame();
    const FileProblem* problem = race.mistake();
    TEST_ASSERT_NULL_MESSAGE(problem, problem != nullptr ? problem->text : "");
    char out[setupTexts::TEXT_BYTES];
    setupTexts::changedChoices(race, out);
    TEST_ASSERT_EQUAL_STRING("", out);
    TEST_ASSERT_FALSE(setupTexts::settingsChanged(race));
    char key[Game::SCORES_KEY_BYTES];
    race.scoresKey(key, false);
    TEST_ASSERT_EQUAL_STRING(CLASSIC_KEY, key);
    race.changePick(0, 1);
    race.changePick(1, 2);
    setupTexts::changedChoices(race, out);
    TEST_ASSERT_EQUAL_STRING("RACE \u00B7 HARD", out);
    race.changeSetting(0, 5);
    TEST_ASSERT_TRUE(setupTexts::settingsChanged(race));
    race.scoresKey(key, false);
    setupTexts::listName(race, key, out);
    TEST_ASSERT_EQUAL_STRING("RACE \u00B7 BALLS 5", out);
    setupTexts::listName(race, "", out);
    TEST_ASSERT_EQUAL_STRING("", out);
    setupTexts::listName(race, "play.gone", out);
    TEST_ASSERT_EQUAL_STRING("PLAY.GONE", out);
    raceGame();
}

static void testSetup() {
    GameInterpreter& race = raceGame();
    Game* const games[] = {&race, &gameA};
    CardFault inserted;
    forgetRace();
    card.files["/games/race/highscores.yml"] = std::string("lists:\n  ") + RACE_KEY +
                                               ":\n    order: time\n    entries:\n"
                                               "      - {name: ANNA, time: 65300}\n";
    GameHost host(machine, {});
    HostScreens screens(host, screen, files, inserted, config, sounds, touch, backlight);
    host.begin(games, 2, false, false);
    screens.begin();
    passUntil(host, screens, HostScreens::Stage::CHOICE);
    lv_obj_t* layer = ScreenAccess::hostLayer(screen);
    // A game without options opens no setup.
    screens.openSetup(1);
    TEST_ASSERT_TRUE(screens.stage() == HostScreens::Stage::CHOICE);
    TEST_ASSERT_TRUE(screens.gameCard(0).setup);
    TEST_ASSERT_FALSE(screens.gameCard(1).setup);
    screens.openSetup(0);
    TEST_ASSERT_TRUE(screens.stage() == HostScreens::Stage::SETUP);
    TEST_ASSERT_EQUAL_PTR(&race, screens.gamePages().shownGame());
    TEST_ASSERT_NOT_NULL(withText(layer, "Score as much as you can."));
    TEST_ASSERT_NOT_NULL(withText(layer, "NONE YET"));
    // A pick writes the picks to the card and shows the best of the list it plays for.
    pressText(host, screens, "RACE");
    TEST_ASSERT_EQUAL_UINT8(1, race.pick(0));
    TEST_ASSERT_NOT_EQUAL(std::string::npos,
                          card.files["/games/race/settings.yml"].find("play: race"));
    TEST_ASSERT_NOT_NULL(withText(layer, "BEST TIME"));
    TEST_ASSERT_NOT_NULL(withText(layer, "1:05.3"));
    TEST_ASSERT_NOT_NULL(withText(layer, "Reach 100 points first."));
    pressText(host, screens, "FREE");
    TEST_ASSERT_NOT_NULL(withText(layer, "NOT KEPT"));
    // Reset brings every option back to the choice the game starts with.
    pressText(host, screens, controls::ICON_RESET);
    TEST_ASSERT_EQUAL_UINT8(0, race.pick(0));
    TEST_ASSERT_EQUAL_UINT8(1, race.pick(1));
    TEST_ASSERT_NULL(withText(layer, controls::ICON_RESET));
    pressText(host, screens, "RACE");
    // The game choice's card names the picked mode and shows the best of its list.
    screens.back();
    TEST_ASSERT_TRUE(screens.stage() == HostScreens::Stage::CHOICE);
    TEST_ASSERT_NOT_NULL(withText(layer, "RACE"));
    TEST_ASSERT_NOT_NULL(withText(layer, "1:05.3"));
    // Play on the setup starts the game, and the launch card names the mode and the best time.
    screens.openSetup(0);
    pressText(host, screens, "PLAY");
    passUntil(host, screens, HostScreens::Stage::LAUNCHING);
    TEST_ASSERT_TRUE(host.game() == &race);
    TEST_ASSERT_NOT_NULL(withText(layer, "RACE"));
    TEST_ASSERT_NOT_NULL(withText(layer, "BEST TIME"));
    TEST_ASSERT_NOT_NULL(withText(layer, "1:05.3"));
    host.stop();
    raceGame();
    forgetRace();
    lv_obj_clean(layer);
}

static void testScoreLists() {
    GameInterpreter& race = raceGame();
    Game* const games[] = {&race, &gameA};
    CardFault inserted;
    card.files["/games/race/highscores.yml"] =
        std::string("lists:\n  ") + RACE_KEY +
        ":\n    order: time\n    entries:\n      - {name: ANNA, time: 65300}\n  " + CLASSIC_KEY +
        ":\n    entries:\n      - {name: BEN, score: 4200}\n  play.gone:\n    entries: []\n";
    GameHost host(machine, {});
    HostScreens screens(host, screen, files, inserted, config, sounds, touch, backlight);
    host.begin(games, 2, false, false);
    screens.begin();
    passUntil(host, screens, HostScreens::Stage::CHOICE);
    lv_obj_t* layer = ScreenAccess::hostLayer(screen);
    // The trophy on the rule card opens the lists, the picked setup's first.
    screens.openRules(0);
    pressText(host, screens, controls::ICON_TROPHY);
    TEST_ASSERT_TRUE(screens.stage() == HostScreens::Stage::SCORE_LISTS);
    TEST_ASSERT_EQUAL_UINT8(2, screens.gamePages().listCount());
    TEST_ASSERT_NOT_NULL(withText(layer, "CLASSIC \u00B7 BALLS 3"));
    TEST_ASSERT_NOT_NULL(withText(layer, "4,200"));
    // The arrow steps to the race's list of times and around to the first.
    pressTop(host, screens, LV_SYMBOL_RIGHT);
    TEST_ASSERT_EQUAL_UINT8(1, screens.gamePages().listShown());
    TEST_ASSERT_NOT_NULL(withText(layer, "RACE \u00B7 BALLS 3"));
    TEST_ASSERT_NOT_NULL(withText(layer, "1:05.3"));
    pressTop(host, screens, LV_SYMBOL_RIGHT);
    TEST_ASSERT_EQUAL_UINT8(0, screens.gamePages().listShown());
    // The statistics lead to the game's page on STATS, and back returns through the pages.
    pressText(host, screens, controls::ICON_STATS);
    TEST_ASSERT_TRUE(screens.stage() == HostScreens::Stage::GAME_SETTINGS);
    TEST_ASSERT_EQUAL_PTR(&race, screens.settingsPages().shownGame());
    screens.back();
    TEST_ASSERT_TRUE(screens.stage() == HostScreens::Stage::SCORE_LISTS);
    screens.back();
    TEST_ASSERT_TRUE(screens.stage() == HostScreens::Stage::RULES);
    screens.back();
    TEST_ASSERT_TRUE(screens.stage() == HostScreens::Stage::CHOICE);
    forgetRace();
    lv_obj_clean(layer);
}

static void testSettingDefaults() {
    GameInterpreter& race = raceGame();
    Game* const games[] = {&race, &gameA};
    CardFault inserted;
    card.files["/games/race/settings.yml"] = "rounds: 5\n";
    GameHost host(machine, {});
    HostScreens screens(host, screen, files, inserted, config, sounds, touch, backlight);
    host.begin(games, 2, false, false);
    screens.begin();
    passUntil(host, screens, HostScreens::Stage::CHOICE);
    lv_obj_t* layer = ScreenAccess::hostLayer(screen);
    screens.openSettings();
    screens.openGameList();
    screens.openGame(0);
    TEST_ASSERT_TRUE(screens.stage() == HostScreens::Stage::GAME_SETTINGS);
    TEST_ASSERT_NOT_NULL(withText(layer, controls::ICON_RESET));
    // The defaults bring the balls back to three and write them.
    pressText(host, screens, controls::ICON_RESET);
    TEST_ASSERT_EQUAL_INT32(3, race.settingValue(0));
    TEST_ASSERT_NOT_EQUAL(std::string::npos,
                          card.files["/games/race/settings.yml"].find("rounds: 3"));
    TEST_ASSERT_TRUE(hiddenUp(withText(layer, controls::ICON_RESET)));
    screens.back();
    screens.back();
    screens.back();
    TEST_ASSERT_TRUE(screens.stage() == HostScreens::Stage::CHOICE);
    raceGame();
    forgetRace();
    lv_obj_clean(layer);
}

// A device that reports nothing, which lets the device monitor watch it.
struct QuietSource : FaultSource {
    Fault failed() const override { return {}; }
};

int main() {
    // The warning lights show the devices the monitor watches, here the servo and the touch.
    static QuietSource servoSource;
    static QuietSource touchSource;
    deviceMonitor.watch(Device::SERVO, servoSource);
    deviceMonitor.watch(Device::TOUCH, touchSource);
    UNITY_BEGIN();
    RUN_TEST(testLifecycle);
    RUN_TEST(testStopped);
    RUN_TEST(testModeEnd);
    RUN_TEST(testDispatch);
    RUN_TEST(testFaults);
    RUN_TEST(testArming);
    RUN_TEST(testLaunch);
    RUN_TEST(testGuard);
    RUN_TEST(testRecorder);
    RUN_TEST(testFilmFirst);
    RUN_TEST(testFilmCoils);
    RUN_TEST(testHostLights);
    RUN_TEST(testHostShow);
    RUN_TEST(testFilmShow);
    RUN_TEST(testPlayersStrip);
    RUN_TEST(testFreePlay);
    RUN_TEST(testBuiltInGames);
    RUN_TEST(testStop);
    RUN_TEST(testTestState);
    RUN_TEST(testChoice);
    RUN_TEST(testCardGames);
    RUN_TEST(testBrokenGame);
    RUN_TEST(testChoiceLights);
    RUN_TEST(testEnd);
    RUN_TEST(testMissingBalls);
    RUN_TEST(testConfirmBalls);
    RUN_TEST(testMenuOverPages);
    RUN_TEST(testShake);
    RUN_TEST(testMenuTap);
    RUN_TEST(testLevels);
    RUN_TEST(testTheme);
    RUN_TEST(testChoiceMute);
    RUN_TEST(testSavedMute);
    RUN_TEST(testMenuLevels);
    RUN_TEST(testExtras);
    RUN_TEST(testGameSettings);
    RUN_TEST(testResetStats);
    RUN_TEST(testRules);
    RUN_TEST(testSetupTexts);
    RUN_TEST(testSetup);
    RUN_TEST(testScoreLists);
    RUN_TEST(testSettingDefaults);
    RUN_TEST(testTouchCalibration);
    RUN_TEST(testService);
    RUN_TEST(testRecord);
    RUN_TEST(testRestart);
    RUN_TEST(testOutOfMemory);
    RUN_TEST(testStartReport);
    RUN_TEST(testFaultCauses);
    RUN_TEST(testConfigReport);
    RUN_TEST(testStatus);
    RUN_TEST(testPostGame);
    RUN_TEST(testChampions);
    RUN_TEST(testScoresFiles);
    RUN_TEST(testSetupLists);
    // Every read lands before the program ends, so no request waits in its destructor.
    VideoPlayerAccess::reset(player);
    ScreenAccess::reset(screen);
    SoundsAccess::reset(sounds);
    service.serveAll();
    screen.render();
    return UNITY_END();
}
