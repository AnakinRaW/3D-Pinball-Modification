// Runs the games on the machine. The host hands every driver event to the components and their
// pinball events to the running game, moves the game through its phases and starts the next game
// once the screen has cleared the last one's pictures. It keeps the list of failed devices, so no
// component and no game sees a fault, and it plays the boot film before the first game. While no
// game runs, it plays the host's lights.
//
// Design: docs/firmware/game-abstraction.md, Host.
#pragma once
#include "core/device-monitor.h"
#include "core/event-queue.h"
#include "drivers/storage-service.h"
#include "game/component.h"
#include "game/game.h"
#include "game/layer.h"
#include "game/machine.h"
#include <lvgl.h>
#include <stddef.h>
#include <stdint.h>

class CardGames;
class FilmCoils;
class GameRecorder;
class HostLights;

/// Takes every driver event while the operator test runs, ahead of the components.
class DriverWatcher {
public:
    /// Takes a driver event, which goes on to the components afterwards.
    ///
    /// @note  The main loop calls it through GameHost::dispatch().
    virtual void watch(const DriverEvent& e) = 0;

protected:
    ~DriverWatcher() = default;
};

class GameHost {
public:
    /// The most components add() takes, a decision with room for every playfield component.
    static constexpr size_t MAX_COMPONENTS = 16;
    /// The boot film's layer. No game runs while the film plays, so no mode holds its key.
    static constexpr Layer BOOT_LAYER = {1, 0};
    /// The boot film's name: video/intro.rgb with audio/intro.wav at the card's root.
    static constexpr const char* BOOT_FILM = "intro";   // media.md: the boot film

    /// Where the running game stands in its lifecycle.
    enum class Phase : uint8_t { STOPPED, INTRO, PLAY, POST_GAME };

    /// What the host drives beyond the Machine.
    struct Links {
        /// Arms the solenoids' contacts with true and disarms them with false, nullptr without
        /// solenoids. The host arms them exactly while a game is in Play.
        void (*arm)(bool armed) = nullptr;
        /// Guards a directory of the card against the computer's writes, nullptr without a card
        /// service. The host names the running game's directory, such as "/games/a", from the
        /// game's start until it stops, and nullptr while no game runs.
        void (*guard)(const char* directory) = nullptr;
        /// The lights the host plays while no game runs, nullptr for none: the boot film's show
        /// while the film plays, and the host's show once it has ended and no game runs.
        HostLights* lights = nullptr;
        /// The boot film's coils, nullptr for none. Each fires as the film shows its frame.
        FilmCoils* coils = nullptr;
        /// Takes every game the host runs, from its start to its stop, nullptr for none.
        GameRecorder* recorder = nullptr;
        /// Draws the seed of a game's random generator at the game's start, which the game then
        /// draws from. nullptr leaves each game to draw a seed, and seed() then reads 0.
        uint32_t (*seed)() = nullptr;
        /// The games on the card, nullptr where the host lists the firmware's games alone.
        CardGames* cards = nullptr;
    };

    /// Creates the host of a machine. No game runs yet.
    ///
    /// @param machine  The components every game gets in start().
    /// @param links    What the host drives beyond @p machine.
    GameHost(Machine& machine, const Links& links) : machine(machine), links(links) {}

    GameHost(const GameHost&) = delete;
    GameHost& operator=(const GameHost&) = delete;

    /// Offers the driver events to a further component, after those added before.
    ///
    /// @return  False when MAX_COMPONENTS are added already, and the component gets no event.
    /// @note    The main task calls it at the start, before begin().
    bool add(Component& component);

    /// Starts the host with the games the firmware carries.
    ///
    /// With @p bootFilm, the boot film plays on the whole screen first, and ready() turns true
    /// after its end. A card without the film ends it at once. Every game's check() runs first,
    /// so a game with a mistake shows it in the game choice and never starts.
    ///
    /// @param games      The games, the built-in game first. They stay valid while the host runs.
    /// @param count       How many games @p games holds, at least 1.
    /// @param bootFilm    Plays the boot film, host.boot_film's setting.
    /// @param startFirst  Launches the first of @p games once ready() turns true. Without it, the
    ///                    host's screens launch the first game.
    /// @note              The main task calls it once at the start, after the begin() of the
    ///                    screen, the video player and the sounds.
    void begin(Game* const* games, size_t count, bool bootFilm, bool startFirst = true);

    /// Hands a driver event to the components and their pinball events to the running game.
    ///
    /// DEVICE_FAILED and DEVICE_RECOVERED reach neither. They go into the log and the list of
    /// failed devices, and the touch controller's recovery sets the display up again. Every other
    /// event goes to the components in the order add() took them, until one takes it. An event
    /// no component takes reaches the game only when a service sent it, such as TOGGLE_SWITCHED.
    /// A stopped game gets no event.
    ///
    /// @note  The main loop calls it for every driver event, in the order the queue gives them.
    void dispatch(const DriverEvent& e);

    /// Runs the components' timed work, then the running game's, and moves the game on.
    ///
    /// A game whose done() turns true goes from Intro to Play, from Play to Post-game, and after
    /// Post-game it starts anew unless holdPostGame() holds it. Play begins only once the drain's
    /// store holds the balls ballsWanted() gives. A machine without a drain and one whose contacts
    /// have failed begin it at once. A launched game starts once the screen has settled. The links'
    /// lights play the boot film's show on the time of the film on the screen, from its first frame
    /// on, and the host's show once it has ended and no game runs or starts. The links' coils fire
    /// as the film shows their frames, and the cues still to fire drop at the film's end.
    ///
    /// @param now  The time of this pass, as nowUs() gives it.
    /// @note       The main loop calls it once per pass, after dispatch().
    void update(uint32_t now);

    /// Stops the running game and starts @p next.
    ///
    /// The host stops the running game and the host's lights. It clears the lamps, the video, the
    /// screen and the sounds, and starts @p next in a later update() once the screen has settled.
    /// Before the boot film has ended it does nothing. A game whose check found a mistake is
    /// refused, and the running game goes on.
    ///
    /// @param next  The game to start, one of the games begin() took. It may be the running one.
    /// @note        The main loop calls it.
    void launch(Game& next);

    /// Stops the running game and clears the lamps, the video, the screen and the sounds, so no
    /// game runs until the next launch(). The host's show plays from the next update() on.
    ///
    /// @note  The main loop calls it.
    void stop();

    /// Stops the running game as stop() does and hands every later driver event to @p watcher
    /// first, until leaveTest().
    ///
    /// While the test runs, no game starts and launch() does nothing. The host's show plays on,
    /// until holdLights() stops it. The components still get their events, so the screen takes the
    /// touch. Faults still go into failedDevices().
    ///
    /// @return  False before the boot film has ended, and the host stays as it was.
    /// @note    The main loop calls it.
    bool enterTest(DriverWatcher& watcher);

    /// Ends the test: clears the lamps, the screen's slides and the sounds the test left, and lets
    /// the host's show play again from the next update().
    ///
    /// @note  The main loop calls it. Outside a test it does nothing.
    void leaveTest();

    /// Stops the host's show while the test drives the lights, or lets it play again with false.
    ///
    /// @note  The main loop calls it. leaveTest() lets the show play again as well, and outside a
    ///        test the call does nothing.
    void holdLights(bool hold);

    /// Gets whether the operator test runs.
    bool testing() const { return watcher != nullptr; }

    /// Keeps every game in Post-game, done or not, until launch() or stop() ends it, so the
    /// host's screens can ask for the players' names first.
    ///
    /// @param hold  True holds the games. False lets a game that is done start anew.
    void holdPostGame(bool hold) { postGameHeld = hold; }

    /// Sets how bright the playfield lights and the ambient lights are, now and after every game
    /// switch, which clears the lamps.
    ///
    /// @param playfield  From 0 to 1, as the lamps' brightness() takes it.
    /// @param ambient    From 0 to 1, as for @p playfield.
    void brightness(float playfield, float ambient);

    /// Gets whether the host has begun and the boot film has ended, so launch() starts a game.
    bool ready() const { return begun && !filmPlaying; }

    /// Gets the games begin() took.
    Game* const* allGames() const { return games; }

    /// Gets how many games begin() took.
    size_t allGameCount() const { return gameCount; }

    /// Gets the games on the card, nullptr where the host lists the firmware's games alone.
    CardGames* cardGames() const { return links.cards; }

    /// Gets the game launch() chose last, nullptr before the first.
    const Game* game() const { return running; }

    /// Gets the card's files, which a game's settings are read from and written to.
    const FileSystem& files() const { return machine.files; }

    /// Gets the drain with its store of balls, nullptr where none is built.
    const GameDrain* drain() const { return machine.drain; }

    /// Gets the phase of the game launch() chose last. It is STOPPED until the game has started.
    Phase phase() const { return current; }

    /// Gets the seed of the running game's random generator, which the links drew at its start.
    ///
    /// It keeps the last game's seed once that game has stopped, 0 before the first.
    uint32_t seed() const { return gameSeed; }

    /// Gets the failed parts of every device, as the device monitor reported them.
    const FailedDevices& failedDevices() const { return failed; }

    /// Gets whether a ball that does not leave the drain's store waits for a shake of the machine.
    ///
    /// RELEASE_FAILED turns it true. BALL_RELEASED and the game's end turn it false.
    bool shakeDue() const { return ballStays; }

    /// Gets whether the running game's Intro is over and balls are still missing from the drain's
    /// store, so the player has to put them in.
    bool waitsForBalls() const { return ballsDue > 0; }

    /// Gets how many balls the store has to hold for the waiting game, 0 while none waits.
    ///
    /// The count takes the game's ballsNeeded() and the balls the drain knows of, whichever is
    /// higher, so a ball the last game left on the playfield comes back first.
    uint8_t ballsWanted() const { return ballsDue; }

    /// Gets how many balls the drain's store holds, 0 in a machine without a drain.
    uint8_t ballsStored() const;

    /// Takes the player's word that the store holds every ball the waiting game needs.
    ///
    /// The drain counts them as stored from then on, and the next update() begins Play. It does
    /// nothing while waitsForBalls() gives false.
    void confirmBalls();

    /// Runs the host's lights along a turn of the game choice, as HostLights::turn() does.
    ///
    /// @param forward  True for a turn to the next game.
    /// @note           Without lights in the links it does nothing.
    void lightTurn(bool forward);

    /// Flickers the host's lights until the next launch() or stop(), as HostLights::flicker()
    /// does.
    ///
    /// @note  Without lights in the links it does nothing.
    void lightFlicker();

private:
    /// Takes a fault event into the log and the list of failed devices.
    ///
    /// @return  Whether @p e was DEVICE_FAILED or DEVICE_RECOVERED.
    bool takeFault(const DriverEvent& e);

    /// Copies an event of a service into the pinball event the game gets for it.
    ///
    /// @return  False for an event of no service.
    static bool fromService(const DriverEvent& in, PinballEvent& out);

    /// Notes whether a ball waits for a shake.
    void followRelease(const PinballEvent& e);

    /// Hands pinball events to the running game, and takes the boot film's end out of them.
    void handOn(const PinballEvents& made);

    /// Plays the boot film on a slide that fills the screen.
    ///
    /// @return  False when the film cannot play, so it counts as ended.
    bool playBootFilm();

    /// Clears what the stopped game left: the lamps, the video, the screen and the sounds.
    void clearMachine();

    /// Starts the game launch() chose, once the screen has settled.
    void startLaunched();

    /// Moves the running game into @p next and tells the links.
    ///
    /// @param now  The time of the move, as nowUs() gives it.
    void enter(Phase next, uint32_t now);

    /// Hands the recorder each player's score that differs from the one it took last.
    void recordScores(uint32_t now);

    /// Gets how many balls the store has to hold for the running game, 0 once it holds them, and
    /// kicks out a ball that rests in the scoop while one is missing.
    uint8_t missingBalls();

    Machine& machine;
    Links links;
    Component* components[MAX_COMPONENTS] = {};
    size_t componentCount = 0;
    Game* const* games = nullptr;
    size_t gameCount = 0;
    Game* running = nullptr;
    Phase current = Phase::STOPPED;
    bool begun = false;
    bool filmPlaying = false;    // the boot film plays, and no game starts until its end
    lv_obj_t* film = nullptr;    // the boot film's viewport
    bool filmLit = false;        // the boot film's show has started with the film's first frame
    bool firstDue = false;       // the boot film has ended, and the first game is still to launch
    bool starting = false;       // launch() chose running, which has not started yet
    bool postGameHeld = false;   // a game stays in Post-game once it is done there
    char directory[FILE_PATH_BYTES] = {};   // the running game's directory on the card
    float playfieldShare = 1;   // the brightness of the playfield lights, from the host's menu
    float ambientShare = 1;     // the brightness of the ambient lights, from the host's menu
    FailedDevices failed;
    bool ballStays = false;   // the last release failed, and the ball still lies in the store
    uint8_t ballsDue = 0;     // the balls the game waits for before Play, 0 while it does not wait
    uint32_t kickedMs = 0;    // millis() when the scoop's coil last pulled for a waiting game
    DriverWatcher* watcher = nullptr;   // the operator test, which runs while it is set
    bool lightsHeld = false;            // the operator test drives the lights
    uint32_t gameSeed = 0;              // the seed the links drew at the running game's start
    int64_t recordedScores[Game::MAX_PLAYERS] = {};   // the scores the recorder took last
};

/// Takes every game the host runs, as a replay records it.
class GameRecorder {
public:
    /// Takes the start of a game.
    ///
    /// @param game  The game. It stays valid until stopped.
    /// @param seed  The seed of the game's random generator.
    /// @param now   The time of the start, as nowUs() gives it.
    /// @note        The host calls it before the game's start() and before the phase INTRO.
    virtual void started(const Game& game, uint32_t seed, uint32_t now) = 0;

    /// Takes a driver event the host dispatches while the game runs.
    ///
    /// @note  The host calls it before the components and the game see @p e.
    virtual void dispatched(const DriverEvent& e) = 0;

    /// Takes the phase the game moves into.
    ///
    /// STOPPED ends the game, and no call follows until the next started().
    virtual void entered(GameHost::Phase phase, uint32_t now) = 0;

    /// Takes a player's score that differs from the last one the recorder took for the player.
    ///
    /// Every score is 0 at the game's start.
    ///
    /// @param player  The player, counted from 0.
    /// @note          The host calls it after every pass of the main loop while the game runs.
    virtual void scored(uint8_t player, int64_t score, uint32_t now) = 0;

protected:
    ~GameRecorder() = default;
};
