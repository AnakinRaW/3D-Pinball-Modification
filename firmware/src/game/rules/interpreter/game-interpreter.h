// Runs any game from its definition: its variables, its modes with their handlers and action
// lines, and its timers, counters, shots and award lists. A game is a definition and no class. A
// built-in game is a function that fills the definition through the builder, and the loader of
// game.yml will fill it the same way. The check before the game is listed resolves every name and
// compiles every line once, so a running game looks nothing up. The host runs the game as it runs
// any other, and its modes run on a mode stack, each on its layer.
//
// The ball's rules, which end a ball, pass the turn and end Play after the last ball, wait for the
// drain. Until then endBall(), changePlayer() and endPlay() let them in.
//
// Design: docs/firmware/game-files.md.
#pragma once
#include "components/file-report.h"
#include "components/slide.h"
#include "drivers/storage-service.h"
#include "game/game.h"
#include "game/mode-stack.h"
#include "game/rules/engine/rule.h"
#include "game/rules/expressions/expression.h"
#include "game/rules/interpreter/game-builder.h"
#include "game/rules/objects/accrual.h"
#include "game/rules/objects/award-list.h"
#include "game/rules/objects/counter.h"
#include "game/rules/objects/game-timer.h"
#include "game/rules/objects/hurry-up.h"
#include "game/rules/objects/sequence.h"
#include "game/rules/objects/shot-group.h"
#include "game/rules/objects/shot.h"
#include <stddef.h>
#include <stdint.h>

class GameInterpreter;

/// Places a rule object of type T in memory set aside for N of them, once, when the game is
/// checked.
template <typename T, size_t N> class RulePool {
public:
    RulePool() = default;
    RulePool(const RulePool&) = delete;
    RulePool& operator=(const RulePool&) = delete;

    /// Creates an object from its constructor's arguments.
    ///
    /// @return  The object, nullptr once N are made.
    template <typename... Args> T* make(Args&&... args) {
        if (made >= N) {
            return nullptr;
        }
        T* t = new (space + made * sizeof(T)) T(static_cast<Args&&>(args)...);
        ++made;
        return t;
    }

private:
    alignas(T) uint8_t space[N * sizeof(T)] = {};
    size_t made = 0;
};

/// A mode of a GameInterpreter, which runs its handlers and holds the objects of its rules.
class InterpretedMode : public Mode {
public:
    /// How a mode ended.
    enum class Outcome : uint8_t { NONE, COMPLETED, FAILED };

    uint8_t priority() const override { return place; }
    void start(Machine& machine) override;
    void stop() override;

    /// Hands a pinball event to the mode's rules and handlers.
    bool event(const PinballEvent& e) override;

    /// Gets whether the mode has completed or failed, so the stack stops it.
    bool done() const override { return outcome != Outcome::NONE; }

private:
    friend class GameInterpreter;

    GameInterpreter* game = nullptr;
    uint8_t index = 0;   // its place among the game's modes
    uint8_t place = 0;   // its priority
    Outcome outcome = Outcome::NONE;
    Slide slide;
};

class GameInterpreter : public Game {
public:
    /// The timers of the rules, the modes' time limits included.
    static constexpr uint8_t TIMERS = 32;
    /// The counters, the accruals, the sequences, the award lists and the hurry-ups each.
    static constexpr uint8_t COUNTERS = 16;
    static constexpr uint8_t ACCRUALS = 8;
    static constexpr uint8_t SEQUENCES = 8;
    static constexpr uint8_t AWARD_LISTS = 8;
    static constexpr uint8_t HURRIES = 8;
    /// The shots and the groups of shots.
    static constexpr uint8_t SHOTS = 16;
    static constexpr uint8_t GROUPS = 8;
    /// The bytes of the compiled conditions and action lines together.
    static constexpr uint16_t CODE_BYTES = 8192;   // a decision: about 40 bytes a line
    /// The states the expressions read, such as timer.save.remaining.
    static constexpr uint8_t STATES = 128;
    /// The words the action lines name, such as a sound's file or a lamp.
    static constexpr uint8_t WORDS = 64;
    /// The handlers waiting to run their actions later at once.
    static constexpr uint8_t PENDING = 16;
    /// The text of the machine's variables in their file.
    static constexpr size_t MACHINE_TEXT_BYTES = 1024;
    /// The file of the machine's variables in the game's directory.
    static constexpr const char* MACHINE_FILE = "machine.yml";   // game-files.md: the file
    /// The first number of an event the rules raise, above every pinball event type.
    static constexpr EventId FIRST_RAISED = 256;
    /// The events that start a mode, and those that stop it, each.
    static constexpr uint8_t START_EVENTS = 4;
    /// The bytes of the first mistake's text, which the game choice shows.
    static constexpr size_t MISTAKE_BYTES = 96;
    /// The event the game raises as Play begins.
    static constexpr const char* PLAY_STARTED = "play.started";

    /// Fills a game's definition through the builder.
    using Define = void (*)(GameBuilder& game);

    /// @param id      The game's name in its directory on the card, such as "free-play".
    /// @param title   The name the game choice shows.
    /// @param define  Declares the game's rules. It runs once, in the first check().
    GameInterpreter(const char* id, const char* title, Define define);
    GameInterpreter(const GameInterpreter&) = delete;
    GameInterpreter& operator=(const GameInterpreter&) = delete;

    const char* id() const override { return gameId; }
    const char* title() const override { return gameTitle; }
    uint8_t players() const override { return 1; }
    int64_t score(uint8_t player) const override;
    uint8_t champions() const override { return championCount; }
    const char* championTitle(uint8_t category) const override;
    int64_t championValue(uint8_t category, uint8_t player) const override;
    const char* const* slideValues(size_t& count) const override;

    /// Checks the game once, as check(machine, report) does, and writes its mistakes to the log.
    bool check(Machine& machine) override;

    const FileProblem* mistake() const override;
    void seed(uint32_t value) override;
    void start(Machine& machine) override;
    void play() override;
    void end() override;
    void stop() override;
    void event(const PinballEvent& e) override;
    void update(uint32_t now) override;
    bool done() const override { return phaseDone; }

    /// Assembles the game through its define function and checks it against the machine.
    ///
    /// Every name, event, lamp, slide and line is resolved and compiled. A game is checked once,
    /// and a later call gives the first result.
    ///
    /// @param report  Takes every mistake, with its place.
    /// @return        False where the game holds a mistake. It then never starts.
    /// @note          The main loop, after the lamps' and the slide files' begin(), while no game
    ///                runs.
    bool check(Machine& machine, FileReport& report);

    /// Ends every mode that does not run through Play, as failed, as a ball's end does.
    ///
    /// @note  The ball's rules call it.
    void endBall();

    /// Makes another player the player up. The timers of the player before stand still, and those
    /// of @p player run on.
    ///
    /// @param player  Counted from 0, below players().
    /// @note          The ball's rules call it between two balls.
    void changePlayer(uint8_t player);

    /// Ends Play, so done() turns true, as after the last ball.
    ///
    /// @note  The ball's rules call it.
    void endPlay();

    /// Gets a variable's value for the player up.
    ///
    /// @return  0 for a name no variable has.
    int64_t value(const char* name) const;

    /// Gets whether a mode of the game runs.
    bool running(const char* mode) const;

    /// Gets how many events the rules raised that were dropped since the game started.
    uint32_t droppedEvents() const { return scheduler.dropped(); }

private:
    friend class InterpretedMode;

    /// The fields of an event the expressions read: source, value, x and y.
    static constexpr uint8_t FIELDS = 4;

    /// What a state the expressions read stands for.
    enum class StateKind : uint8_t {
        TIMER_REMAINING,
        TIMER_RUNNING,
        COUNTER_COUNT,
        ACCRUAL_COLLECTED,
        SEQUENCE_LENGTH,
        SHOT_LIT,
        SHOT_AGO,
        GROUP_LIT,
        AWARDS_NEXT,
        MODE_RUNNING,
        MODE_PLAYED,
        MODE_COMPLETED,
        MUSIC_ENDED,
        GROUP_COMPLETED,
    };

    struct StateRef {
        StateKind kind = StateKind::TIMER_REMAINING;
        uint8_t of = 0;   // the object, the mode or the definition's mode whose group counts
    };

    /// A text an action line names, such as "jackpot.wav", and its length.
    struct Word {
        const char* text = nullptr;
        uint8_t length = 0;
    };

    /// An object of the rules with the events it raises.
    struct Object {
        RuleKind kind = RuleKind::TIMER;
        const char* name = nullptr;   // nullptr for a mode's time limit
        uint8_t mode = GameDefinition::GAME;
        Rule* rule = nullptr;
        EventId firstEvent = NO_EVENT;
        const char* lamp = nullptr;   // the lamp of a shot, nullptr for none
        bool lampIsGroup = false;
        Layer lit = {};   // the layer the shot's lamp lights on
        bool lampOn = false;
    };

    /// A mode with what it starts on, stops on and completes on.
    struct ModeRun {
        InterpretedMode mode;
        const char* name = nullptr;
        const char* group = nullptr;
        bool runsPlay = false;
        bool once = false;
        bool base = false;
        uint8_t timeout = UINT8_MAX;      // the object of its time limit
        EventId firstEvent = NO_EVENT;    // completed, failed, then its time limit's end
        uint16_t doneWhen = UINT16_MAX;   // the condition's code
        const char* slide = nullptr;
        EventMatch startOn[START_EVENTS] = {};
        uint8_t startCount = 0;
        EventMatch stopOn[START_EVENTS] = {};
        uint8_t stopCount = 0;
        int32_t played[VariableStore::PLAYERS] = {};
        int32_t completed[VariableStore::PLAYERS] = {};
    };

    /// A handler with its compiled lines.
    struct Handler {
        uint8_t mode = 0;
        EventMatch match;
        bool take = false;
        uint32_t afterUs = 0;
        uint16_t first = 0;   // its first line among lines
        uint8_t count = 0;
    };

    /// A handler's lines waiting to run.
    struct Later {
        bool used = false;
        uint8_t handler = 0;
        int32_t fields[FIELDS] = {};   // the fields of the event that set them off
    };

    /// Resolves the names of the lines of one mode, or of the game's phases.
    class Names : public ExpressionNames {
    public:
        Names(GameInterpreter& game, uint8_t mode) : game(game), mode(mode) {}
        bool name(const char* text, size_t length, NameRef& out) const override;
        bool call(const char* function, size_t functionLength, const char* argument,
                  size_t argumentLength, uint16_t& state) const override;
        bool command(const char* text, size_t length, CommandSpec& out) const override;
        bool word(uint8_t command, uint8_t position, const char* text, size_t length,
                  int32_t& out) const override;

    private:
        GameInterpreter& game;
        uint8_t mode;
    };

    /// Reads the states and runs the commands of the lines, for the mode whose line runs.
    class Runner : public StateReader, public CommandRunner {
    public:
        explicit Runner(GameInterpreter& game) : game(game) {}
        int64_t state(uint16_t index) const override;
        void run(uint8_t command, const int64_t* arguments, uint8_t count) override;

    private:
        GameInterpreter& game;
    };

    /// Hands the scheduler's events to the game.
    class Target : public EventTarget {
    public:
        explicit Target(GameInterpreter& game) : game(game) {}
        void handle(const RuleEvent& e) override;

    private:
        GameInterpreter& game;
    };

    /// Runs the handlers' lines that wait, as their timers fire.
    class Delays : public TimerClient {
    public:
        explicit Delays(GameInterpreter& game) : game(game) {}
        void fired(uint8_t tag, uint32_t time) override;

    private:
        GameInterpreter& game;
    };

    /// Lights the shots' lamps as their states change.
    class ShotLamps : public ShotWatcher {
    public:
        explicit ShotLamps(GameInterpreter& game) : game(game) {}
        void changed(const Shot& shot) override;

    private:
        GameInterpreter& game;
    };

    /// Gives a slide the values of the variables.
    class Values : public SlideContext {
    public:
        explicit Values(GameInterpreter& game) : game(game) {}
        lv_subject_t* value(const char* name) override;

    private:
        GameInterpreter& game;
    };

    // The check, in its order.
    bool build(Machine& machine, FileReport& report);
    void declareVariables(FileReport& report);
    void declareModes(FileReport& report);
    void declareObjects(FileReport& report);
    void makeObjects(Machine& machine, FileReport& report);
    void resolveModes(Machine& machine, FileReport& report);
    void compileHandlers(FileReport& report);
    void compilePhases(FileReport& report);

    /// Reports a mistake at an entry's place.
    void problem(FileReport& report, const EntryPlace& at, const char* format, ...)
        __attribute__((format(printf, 4, 5)));

    /// Resolves an event's name, such as "timer.save.done" or "screen_tapped:0".
    bool resolveEvent(const char* text, EventMatch& out) const;

    /// Resolves a list of event names into matches, reporting each unknown one.
    uint8_t resolveEvents(GameDefinition::Texts texts, EventMatch* out, uint8_t room,
                          const EntryPlace& at, const char* what, FileReport& report);

    /// Compiles a line into the code and gives its place there.
    bool compile(const char* text, bool action, uint8_t mode, const EntryPlace& at,
                 FileReport& report, uint16_t& code);

    /// Finds an object of a kind by its name, @p length characters long.
    ///
    /// @return  Its place among the objects, UINT8_MAX for none.
    uint8_t findObject(RuleKind kind, const char* name, size_t length) const;

    /// Finds a mode by its name, @p length characters long, UINT8_MAX for none.
    uint8_t findMode(const char* name, size_t length) const;

    /// Gets whether a lamp or a group of the lamps has the name, and which it is.
    bool findLamp(const char* name, bool& group) const;

    /// Adds a state, or finds it where it stands already.
    bool addState(StateKind kind, uint8_t of, uint16_t& index);

    /// Adds a word an action line names, or finds it.
    bool addWord(const char* text, size_t length, int32_t& index);

    /// Copies a word into @p out as a text with its end, false where it does not fit.
    bool wordText(int64_t index, char* out, size_t room) const;

    /// Takes an event of the scheduler: the game's shots, the modes from the highest, then the
    /// starts and stops it sets off.
    void handle(const RuleEvent& e);

    /// Hands an event to one mode's rules and handlers.
    ///
    /// @return  True where a handler took it.
    bool handleIn(ModeRun& run, const RuleEvent& e);

    /// Runs a handler's lines or sets them to run later.
    void runHandler(uint8_t handler);

    /// Runs compiled lines in the context of a mode.
    void runLines(uint16_t first, uint8_t count, uint8_t mode);

    /// Evaluates a compiled condition in the context of a mode.
    bool holds(uint16_t code, uint8_t mode);

    /// Completes the modes whose condition holds and stops the modes that ended.
    void settle();

    /// Fires the timers due by now and hands on the events raised outside an event or a timer.
    void flush();

    /// Starts a mode of the game on the stack.
    void startMode(uint8_t mode);

    /// Stops a running mode with an outcome.
    void stopMode(uint8_t mode, InterpretedMode::Outcome outcome);

    /// What InterpretedMode::start() and stop() do for the game.
    void modeStarted(InterpretedMode& mode);
    void modeStopped(InterpretedMode& mode);

    /// Gets the layer of a running mode by its key, the base mode's layer for a key none has.
    Layer layerOfKey(uint8_t key) const;

    /// Lights or darkens a lamp or a group on a layer.
    void paintLamp(const char* name, bool group, Layer layer, int32_t color);

    /// Runs the intro's lines.
    void runIntro();

    /// Moves on the reading and the writing of the machine's variables, and runs the intro's
    /// lines once the read has ended.
    void followFile();

    const char* gameId;
    const char* gameTitle;
    Define define;
    GameDefinition definition;
    VariableStore store;
    Target target{*this};
    Scheduler scheduler{target};
    RuleContext context{scheduler, store};
    Runner runner{*this};
    Delays delays{*this};
    ShotLamps shotLamps{*this};
    Values values{*this};
    ModeStack stack;

    RulePool<GameTimer, TIMERS> timers;
    RulePool<Counter, COUNTERS> counters;
    RulePool<Accrual, ACCRUALS> accruals;
    RulePool<Sequence, SEQUENCES> sequences;
    RulePool<Shot, SHOTS> shots;
    RulePool<ShotGroup, GROUPS> groups;
    RulePool<AwardList, AWARD_LISTS> awardLists;
    RulePool<HurryUp, HURRIES> hurries;
    Object objects[GameDefinition::OBJECTS + GameDefinition::MODES];
    uint8_t objectCount = 0;
    ModeRun modes[GameDefinition::MODES + 1];
    uint8_t modeCount = 0;
    uint8_t baseMode = 0;
    Handler handlers[GameDefinition::HANDLERS];
    uint8_t handlerCount = 0;
    uint16_t lines[GameDefinition::TEXTS] = {};   // the code of each compiled line
    uint16_t lineCount = 0;
    uint8_t code[CODE_BYTES] = {};
    uint16_t codeUsed = 0;
    StateRef states[STATES];
    uint8_t stateCount = 0;
    Word words[WORDS];
    uint8_t wordCount = 0;
    Later later[PENDING];
    EventId nextEvent = FIRST_RAISED + 1;   // FIRST_RAISED is play.started
    uint16_t introFirst = 0;
    uint8_t introCount = 0;
    uint16_t introDone = UINT16_MAX;
    uint16_t postFirst = 0;
    uint8_t postCount = 0;
    uint16_t postDone = UINT16_MAX;
    const char* valueNames[VariableStore::VARIABLES] = {};
    uint8_t valueCount = 0;
    bool lampGroup[GameDefinition::MODE_LAMPS] = {};   // a mode's lamp names a group
    int8_t lampColor[GameDefinition::MODE_LAMPS] = {};
    uint16_t championSlot[Game::MAX_PLAYERS] = {};
    const char* championTitles[Game::MAX_PLAYERS] = {};
    uint8_t championCount = 0;
    uint16_t scoreSlot = UINT16_MAX;
    bool machineVariables = false;   // the game declares a machine variable

    enum class Phase : uint8_t { STOPPED, INTRO, PLAY, POST_GAME };
    Machine* machine = nullptr;
    Phase phase = Phase::STOPPED;
    bool checked = false;
    bool sound = false;   // the check passed
    bool phaseDone = false;
    bool playOver = false;
    uint32_t nextSeed = 0;
    bool seeded = false;
    uint8_t lineMode = GameDefinition::GAME;   // the mode whose line runs
    int32_t fields[FIELDS] = {};               // the event in hand: source, value, x and y
    FileRequest file;
    bool reading = false;
    bool writing = false;
    char machineText[MACHINE_TEXT_BYTES] = {};
    FileProblem first = {};
    char firstText[MISTAKE_BYTES] = {};
    uint16_t mistakes = 0;
};
