#include "host-simulator.h"
#include <emscripten/bind.h>
#include <emscripten/val.h>
#include <algorithm>
#include <string.h>
#include <string>
#include <vector>
#include "components/config.h"
#include "components/lamps.h"
#include "components/bumpers.h"
#include "components/rotating-sea-lion.h"
#include "core/clock.h"
#include "core/version.h"
#include "drivers/solenoid-driver.h"
#include "game/game.h"
#include "host/boot-film-coils.h"
#include "host/film-coils.h"
#include "host/views/view-files.h"
#include "host/game-host.h"
#include "host/host-lights.h"
#include "host/host-screens.h"
#include "logging/debug-log.h"
#include "simulator.h"
#include "video-simulator.h"

using emscripten::val;

namespace {

constexpr bool BOOT_FILM_ON = true;    // host.boot_film's default
constexpr uint32_t PULLS_KEPT = 16;    // the pulls kept between two reads of the browser
constexpr uint32_t EVENT_DEPTH = 16;   // the stand-ins' queue, a power of two
constexpr uint32_t US_PER_MS = 1000;
constexpr uint32_t LOG_KEPT = 4096;   // the dispatched events kept between two reads of the browser

/// The browser's card, which is always in.
struct CardIn : FaultSource {
    Fault failed() const override { return {}; }
};

/// A coil the stand-in for the solenoid driver pulled.
struct Pull {
    uint8_t coil;
    uint32_t ms;   // the time of the pull, nowUs() in milliseconds
};

RotatingSeaLion seaLion;
CardIn cardIn;
GameHost* host = nullptr;
HostScreens* screens = nullptr;
// The queue of the stand-ins for the playfield's drivers, which the browser's clicks fill.
EventQueue::Producer* drivers = nullptr;
DriverEvent driverStorage[EVENT_DEPTH];
bool armed = false;                            // the host has armed the bumpers' contacts
std::vector<Pull> pulls;                       // the pulls since the browser last read them
const SolenoidDriver::Settings PULL_TIMES{};   // the pull times the coils take by default

/// A driver event the browser fed, which a pass publishes once its time has come.
struct Fed {
    DriverEvent event;
    uint32_t order;   // the feed's count, which keeps events of one time in the order fed
};
std::vector<Fed> fed;   // the fed events still to publish, by time and order
uint32_t fedCount = 0;
std::vector<DriverEvent> logged;   // the events the host took since the browser last read them
uint32_t loggedLost = 0;           // the events the log dropped since then, while it was full

/// The names the browser gives the driver event types, in the order of DriverEventType.
constexpr const char* TYPE_NAMES[] = {
    "deviceFailed",   "deviceRecovered", "touchDown",    "touchMoved",
    "touchHeld",      "touchUp",         "soundEnded",   "ballDrained",
    "toggleSwitched", "rotorMoved",      "rotorStopped", "solenoidHit",
};
constexpr size_t TYPE_COUNT = sizeof TYPE_NAMES / sizeof TYPE_NAMES[0];
static_assert(TYPE_COUNT == size_t(DriverEventType::SOLENOID_HIT) + 1,
              "every driver event type has a name");

/// Gets the type of a name the browser gives, false for a name no type has.
bool typeOf(const std::string& name, DriverEventType& type) {
    for (size_t i = 0; i < TYPE_COUNT; ++i) {
        if (name == TYPE_NAMES[i]) {
            type = DriverEventType(i);
            return true;
        }
    }
    return false;
}

/// Notes a coil's pull for the browser, which shows it on the machine.
bool pull(uint8_t coil) {
    if (coil >= SolenoidDriver::COILS) {
        return false;
    }
    if (pulls.size() < PULLS_KEPT) {
        pulls.push_back({coil, nowUs() / US_PER_MS});
    }
    return true;
}

void arm(bool on) {
    armed = on;
}

FilmCoils filmCoils(BOOT_FILM_COILS, BOOT_FILM_COIL_COUNT, pull);

/// Gets the name of a stage of the host's screens, as the browser reads it.
const char* stageName(HostStage s) {
    switch (s) {
    case HostStage::WAITING:
        return "waiting";
    case HostStage::LISTING:
        return "listing";
    case HostStage::NO_CARD:
        return "no-card";
    case HostStage::CHOICE:
        return "choice";
    case HostStage::CLOSING:
        return "closing";
    case HostStage::LAUNCHING:
        return "launching";
    case HostStage::PLAYING:
        return "playing";
    case HostStage::ENDING:
        return "ending";
    case HostStage::RETURNING:
        return "returning";
    case HostStage::SETTINGS:
        return "settings";
    case HostStage::LEVELS:
        return "levels";
    case HostStage::MACHINE_SETTINGS:
        return "machine-settings";
    case HostStage::SERVICE:
        return "service";
    case HostStage::CALIBRATING:
        return "calibrating";
    case HostStage::RESTARTED:
        return "restarted";
    case HostStage::OUT_OF_MEMORY:
        return "out-of-memory";
    case HostStage::REPORT:
        return "report";
    case HostStage::STATUS:
        return "status";
    case HostStage::WARNINGS:
        return "warnings";
    case HostStage::GAME_OVER:
        return "game-over";
    case HostStage::CHOOSING:
        return "choosing";
    case HostStage::NAMING:
        return "naming";
    case HostStage::SAVING:
        return "saving";
    case HostStage::HIGH_SCORES:
        return "high-scores";
    case HostStage::TEST_MENU:
        return "test-menu";
    case HostStage::TEST_STATION:
        return "test-station";
    case HostStage::GAME_LIST:
        return "game-list";
    case HostStage::GAME_SETTINGS:
        return "game-settings";
    case HostStage::RULES:
        return "rules";
    }
    return "";
}

}   // namespace

void hostBegin(Screen& screen, Touch& touch, EventQueue& events) {
    if (host != nullptr || videoPlayer() == nullptr) {
        return;
    }
    if (!events.attach(driverStorage, EVENT_DEPTH, drivers)) {
        DEBUG_LOG("simulator: the stand-ins for the playfield's drivers get no queue\n");
    }
    Config& config = simulatorConfig();
    static Machine machine{screen,       videoSounds(), simulatorLamps(), *videoPlayer(),
                           videoFiles(), seaLion,       viewFiles()};
    static HostLights lights(simulatorLamps());
    static GameHost made(machine, {arm, nullptr, &lights, &filmCoils});
    static HostScreens shown(made, screen, videoFiles(), cardIn, config, videoSounds(), touch);
    // The heap still has room for libyaml's buffers, as at the machine's start.
    shown.loadSaved(GAMES, GAME_COUNT);
    // The sea lion counts from the position the browser's turns start from.
    seaLion.begin(0);
    // The components take a driver event in this order, as main.cpp adds them. The video player's
    // update runs in the host's, which takes the boot film's end from it.
    made.add(screen);
    made.add(videoSounds());
    made.add(*videoPlayer());
    made.add(seaLion);
    static Bumpers bumpers(simulatorLamps());
    machine.bumpers = &bumpers;
    made.add(bumpers);
    made.begin(GAMES, GAME_COUNT, config.get(ConfigKey::HOST_BOOT_FILM, BOOT_FILM_ON), false);
    shown.begin();
    host = &made;
    screens = &shown;
}

void hostDispatch(const DriverEvent& e) {
    if (host == nullptr) {
        return;
    }
    if (logged.size() < LOG_KEPT) {
        logged.push_back(e);
    } else {
        ++loggedLost;
    }
    host->dispatch(e);
}

void hostFeed() {
    if (host == nullptr || drivers == nullptr) {
        return;
    }
    const uint32_t now = nowUs();
    size_t due = 0;
    while (due < fed.size() && int32_t(now - fed[due].event.time) >= 0) {
        const DriverEvent& e = fed[due].event;
        // A bumper's hit fired its coil before the solenoid driver published it.
        if (e.type == DriverEventType::SOLENOID_HIT) {
            pull(e.source);
        }
        if (!drivers->publish(e)) {
            break;
        }
        ++due;
    }
    fed.erase(fed.begin(), fed.begin() + long(due));
}

bool hostPlay(const char* id) {
    const Game* game = nullptr;
    for (size_t i = 0; i < GAME_COUNT; ++i) {
        if (strcmp(GAMES[i]->id(), id) == 0) {
            game = GAMES[i];
        }
    }
    if (game == nullptr) {
        return false;
    }
    if (screens == nullptr || screens->stage() != HostScreens::Stage::CHOICE) {
        return true;
    }
    for (uint8_t c = 0; c < screens->gameCount(); ++c) {
        if (strcmp(screens->gameCard(c).name, game->title()) == 0) {
            screens->play(c);
        }
    }
    return true;
}

void hostPass() {
    if (host == nullptr) {
        return;
    }
    host->update(nowUs());
    screens->update();
}

namespace {

// Gets the games the firmware carries, each {id, title}, the built-in game first.
val firmwareGames() {
    val out = val::array();
    for (size_t i = 0; i < GAME_COUNT; ++i) {
        val g = val::object();
        g.set("id", GAMES[i]->id());
        g.set("title", GAMES[i]->title());
        out.call<void>("push", g);
    }
    return out;
}

// Gets the screen of the host's screens that leads the player, such as "waiting" while the boot
// film plays or "choice" for the game choice, and "" before the host runs.
std::string hostStage() {
    return screens == nullptr ? "" : stageName(screens->stage());
}

// Closes the contact of a bumper, sensed solenoid 0 to 2, as a ball does. While the host has armed
// the contacts, the coil pulls and SOLENOID_HIT goes out, as the solenoid driver's interrupt does
// it. Returns whether the coil pulled.
bool contactClosed(uint8_t solenoid) {
    if (drivers == nullptr || !armed || solenoid >= SolenoidDriver::SENSES) {
        return false;
    }
    pull(solenoid);
    return drivers->publish<DriverEventType::SOLENOID_HIT>(nowUs(), solenoid, NoPayload{});
}

// Publishes an event of a playfield's driver, as the driver would on the machine: "ballDrained"
// for the break beam, "toggleSwitched" with the position printed on the switch, and "rotorMoved"
// and "rotorStopped" with the sea lion's position in steps since the start. Returns false for
// another type, for a full queue and before the host runs.
bool driverEvent(std::string type, uint8_t source, uint32_t value) {
    if (drivers == nullptr) {
        return false;
    }
    const uint32_t now = nowUs();
    if (type == "ballDrained") {
        return drivers->publish<DriverEventType::BALL_DRAINED>(now, source, NoPayload{});
    }
    if (type == "toggleSwitched") {
        return drivers->publish<DriverEventType::TOGGLE_SWITCHED>(now, source, uint8_t(value));
    }
    if (type == "rotorMoved") {
        return drivers->publish<DriverEventType::ROTOR_MOVED>(now, source, value);
    }
    if (type == "rotorStopped") {
        return drivers->publish<DriverEventType::ROTOR_STOPPED>(now, source, value);
    }
    DEBUG_LOG("simulator: no driver event %s\n", type.c_str());
    return false;
}

// Feeds a driver event with the time its driver stamped, in µs of the module's clock. The pass that
// reaches the time publishes it, as the driver would have, and events of one time keep the order
// fed. A SOLENOID_HIT pulls its bumper's coil as it is published. Gets false for a type no driver
// event has.
bool feedEvent(std::string type, uint8_t source, uint32_t payload, uint32_t timeUs) {
    DriverEventType t;
    if (!typeOf(type, t)) {
        DEBUG_LOG("simulator: no driver event %s to feed\n", type.c_str());
        return false;
    }
    const Fed f{{timeUs, t, source, payload}, fedCount++};
    const auto later = std::upper_bound(fed.begin(), fed.end(), f, [](const Fed& a, const Fed& b) {
        return int32_t(a.event.time - b.event.time) < 0 ||
               (a.event.time == b.event.time && a.order < b.order);
    });
    fed.insert(later, f);
    return true;
}

// Gets how many fed events wait for their time.
uint32_t feedPending() {
    return uint32_t(fed.size());
}

// Gets the driver events the host took since the last call, oldest first, each {time, type,
// source, payload}: the time in µs the driver stamped, the type's name as feedEvent() takes it,
// and the payload as its 32 bits. lost counts the events dropped while the log was full.
val dispatched() {
    val out = val::object();
    val events = val::array();
    for (const DriverEvent& e : logged) {
        val r = val::object();
        r.set("time", e.time);
        r.set("type", size_t(e.type) < TYPE_COUNT ? TYPE_NAMES[size_t(e.type)] : "");
        r.set("source", e.source);
        r.set("payload", e.payload);
        events.call<void>("push", r);
    }
    out.set("events", events);
    out.set("lost", loggedLost);
    logged.clear();
    loggedLost = 0;
    return out;
}

// Gets the firmware's version and build the module was compiled from, such as "0.1.0 release".
std::string firmwareVersion() {
    return std::string(FIRMWARE_VERSION) + " " + FIRMWARE_BUILD;
}

// Gets whether the host holds the bumpers' contacts armed, so a ball on a contact fires the coil.
bool contactsArmed() {
    return armed;
}

// Gets the coils pulled since the last call, oldest first, each {coil, ms, pullMs}: the coil, 0 to
// 2 for the bumpers and 3 for the scoop, the time of the pull and how long the coil pulls.
val coilPulls() {
    val out = val::array();
    for (const Pull& p : pulls) {
        val e = val::object();
        e.set("coil", p.coil);
        e.set("ms", p.ms);
        e.set("pullMs", PULL_TIMES.pullMs[p.coil]);
        out.call<void>("push", e);
    }
    pulls.clear();
    return out;
}

}   // namespace

EMSCRIPTEN_BINDINGS(host) {
    emscripten::function("firmwareGames", &firmwareGames);
    emscripten::function("hostStage", &hostStage);
    emscripten::function("contactClosed", &contactClosed);
    emscripten::function("driverEvent", &driverEvent);
    emscripten::function("coilPulls", &coilPulls);
    emscripten::function("feedEvent", &feedEvent);
    emscripten::function("feedPending", &feedPending);
    emscripten::function("dispatched", &dispatched);
    emscripten::function("contactsArmed", &contactsArmed);
    emscripten::function("firmwareVersion", &firmwareVersion);
}
