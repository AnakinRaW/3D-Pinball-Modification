// Runs any game from its definition: its variables, its modes with their handlers and action
// lines, and its timers, counters, shots and award lists. A game is a definition and no class. A
// built-in game is a function that fills the definition through the builder, and the loader of
// game.yml will fill it the same way. The check before the game is listed resolves every name and
// compiles every line once, so a running game looks nothing up. The host runs the game as it runs
// any other, and its modes run on a mode stack, each on its layer.
//
// The players take turns ball by ball. The action player.add adds a player during the first
// player's first ball, and ball.end hands the turn on, which ends Play after the last ball. A
// bonus mode runs between a ball's end and the next ball, and extra_ball gives the player up a
// further ball. A slide shows the players through the strip of players.
//
// Design: docs/firmware/game-files.md.
#pragma once
#include "components/file-report.h"
#include "components/score-text.h"
#include "components/slide.h"
#include "drivers/storage-service.h"
#include "game/game.h"
#include "game/mode-stack.h"
#include "game/players-strip.h"
#include "game/rules/engine/rule.h"
#include "game/rules/expressions/expression.h"
#include "game/rules/interpreter/game-builder.h"
#include "game/rules/objects/accrual.h"
#include "game/rules/objects/award-list.h"
#include "game/rules/objects/choice.h"
#include "game/rules/objects/counter.h"
#include "game/rules/objects/game-timer.h"
#include "game/rules/objects/hurry-up.h"
#include "game/rules/objects/sequence.h"
#include "game/rules/objects/shot-group.h"
#include "game/rules/objects/shot.h"
#include <stddef.h>
#include <stdint.h>

class GameInterpreter;
class ShowPlayer;

/// Fills a game's definition, as the loader of game.yml does from a game's files.
class GameSource {
public:
    /// Fills @p definition, which is empty.
    virtual void fill(GameDefinition& definition) = 0;

protected:
    ~GameSource() = default;
};

/// Follows what a game's rules do, for a check that plays the game.
class RuleWatch {
public:
    /// Notes an event the rules take, before any mode hears it.
    virtual void took(const RuleEvent& e) = 0;

    /// Notes a handler whose event came and whose condition held, by its place among the
    /// interpreter's handlers.
    virtual void ran(uint16_t handler) = 0;

protected:
    ~RuleWatch() = default;
};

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
    static constexpr uint8_t TIMERS = 64;
    /// The counters, the accruals, the sequences, the award lists and the hurry-ups each.
    static constexpr uint8_t COUNTERS = 32;
    static constexpr uint8_t ACCRUALS = 16;
    static constexpr uint8_t SEQUENCES = 16;
    static constexpr uint8_t AWARD_LISTS = 16;
    static constexpr uint8_t HURRIES = 16;
    static constexpr uint8_t COMBOS = 16;
    static constexpr uint8_t CHOICES = 16;
    /// The named buttons of the game's slides, and the options of its choices together.
    static constexpr uint8_t BUTTONS = 32;
    static constexpr uint8_t OPTIONS = 64;
    /// The longest name of a button, its end included.
    static constexpr uint8_t BUTTON_NAME_BYTES = 32;
    /// The shots and the groups of shots.
    static constexpr uint8_t SHOTS = 40;   // a decision: a shot for every lamp of the playfield
    static constexpr uint8_t GROUPS = 16;
    /// The bytes of the compiled conditions and action lines together.
    static constexpr uint16_t CODE_BYTES = 32768;   // a decision: about 40 bytes a line
    /// The states the expressions read, such as timer.save.remaining.
    static constexpr uint16_t STATES = 256;
    /// The words the action lines name, such as a sound's file or a lamp.
    static constexpr uint8_t WORDS = 128;
    /// The events the game's lines raise with raise, each named once.
    static constexpr uint8_t RAISED = 64;   // a decision: one for each mode
    /// The longest name of an event a line raises, its end included.
    static constexpr uint8_t RAISED_NAME_BYTES = 32;
    /// The handlers waiting to run their actions later at once.
    static constexpr uint8_t PENDING = 32;
    /// The balls the machine holds.
    static constexpr uint8_t MACHINE_BALLS = 2;   // game-files.md: the machine holds two balls
    static constexpr uint8_t FLIPPERS = 2;        // the left and the right flipper button
    /// How long a ball rests in the scoop before the game kicks it out, unless a choice is open.
    static constexpr uint32_t SCOOP_EJECT_MS = 1000;   // a decision: as a pinball machine's lock
    /// The text of the machine's variables in their file.
    static constexpr size_t MACHINE_TEXT_BYTES = 1024;
    /// The file of the machine's variables in the game's directory.
    static constexpr const char* MACHINE_FILE = "machine.yml";   // game-files.md: the file
    /// The first number of an event the rules raise, above every pinball event type.
    static constexpr EventId FIRST_RAISED = 256;
    /// The events that start a mode, and those that stop it, each.
    static constexpr uint8_t START_EVENTS = 8;
    /// The bytes of the first mistake's text, which the game choice shows.
    static constexpr size_t MISTAKE_BYTES = 96;
    /// The event the game raises as Play begins.
    static constexpr const char* PLAY_STARTED = "play.started";
    /// The event the game raises as a ball ends, after the bonus mode has started.
    static constexpr const char* BALL_ENDED = "ball.ended";
    /// The time a pass spends building a mode's slide, after which no further widget starts.
    static constexpr uint32_t SLIDE_STEP_US = 500;   // a decision: half of a pass's 1 ms
    static constexpr size_t FILM_NAME_BYTES = 64;    // a video widget's file, with its end

    /// Fills a game's definition through the builder.
    using Define = void (*)(GameBuilder& game);

    /// @param id      The game's name in its directory on the card, such as "free-play".
    /// @param title   The name the game choice shows.
    /// @param define  Declares the game's rules. It runs once, in the constructor.
    GameInterpreter(const char* id, const char* title, Define define);

    /// @param id      The game's name in its directory on the card, such as "star-hunt".
    /// @param title   The name the game choice shows.
    /// @param source  Fills the game's definition. It runs once, in the constructor.
    GameInterpreter(const char* id, const char* title, GameSource& source);
    GameInterpreter(const GameInterpreter&) = delete;
    GameInterpreter& operator=(const GameInterpreter&) = delete;

    const char* id() const override { return gameId; }
    const char* title() const override { return gameTitle; }
    uint8_t players() const override { return playerCount; }
    uint8_t currentPlayer() const override { return store.player(); }

    /// Gets whether a further player may join: during the first player's first ball in Play,
    /// while fewer players play than the game takes.
    bool joinable() const override;

    /// Adds a player while one may join, as the action player.add does.
    bool addPlayer() override;
    int64_t score(uint8_t player) const override;
    uint8_t champions() const override { return championCount; }
    const char* championTitle(uint8_t category) const override;
    int64_t championValue(uint8_t category, uint8_t player) const override;
    const char* const* slideValues(size_t& count) const override;

    /// Checks the game once, as check(machine, report) does, and writes its mistakes to the log.
    bool check(Machine& machine) override;

    const FileProblem* mistake() const override;

    /// Gets the definition the game runs from, also before its check.
    const GameDefinition* rules() const override { return &definition; }
    uint8_t ballsEach() const override { return balls(); }
    MachineParts needs() const override { return definition.needs; }
    /// Reads the settings, which may give the balls.
    bool readRules(const FileSystem& files, CardWait* wait) override {
        return readSettings(files, wait);
    }

    void seed(uint32_t value) override;
    void start(Machine& machine) override;
    void play() override;
    void end() override;
    void stop() override;
    void event(const PinballEvent& e) override;
    /// Runs the game's timed work, and builds the slides of the modes an event or a pass started.
    ///
    /// A mode that starts during Play builds its slide over the passes that follow, at most
    /// SLIDE_STEP_US of widgets in each, and the slide shows once every widget stands. The modes
    /// that start() or a phase change starts show their slides at once.
    void update(uint32_t now) override;
    bool done() const override { return phaseDone; }
    /// Gets 2 for a game whose rules add a ball to one in play, and 1 for any other.
    ///
    /// A rule that answers ball_drained with ball.add, as a ball save does, needs no second ball.
    uint8_t ballsNeeded() const override { return needsBoth ? MACHINE_BALLS : 1; }

    /// Assembles the game from its definition and checks it against the machine.
    ///
    /// Every name, event, lamp, slide and line is resolved and compiled. A game is checked once,
    /// and a later call gives the first result.
    ///
    /// @param report  Takes every mistake, with its place.
    /// @return        False where the game holds a mistake. It then never starts.
    /// @note          The main loop, after the lamps' and the slide files' begin(), while no game
    ///                runs.
    bool check(Machine& machine, FileReport& report);

    /// Ends the ball, as the action ball.end does. Every mode that does not run through Play stops
    /// as failed. The bonus mode starts, and the game raises ball.ended. Once the bonus mode has
    /// ended, or at once without one, the next ball follows: the same player's after an extra
    /// ball, else the next player's, the first player's next ball after the last player's. Play
    /// ends after the last ball. A ball's variables start again with each ball.
    ///
    /// @note  A call while the bonus mode runs does nothing. No mode starts on an event while it
    ///        runs.
    void endBall();

    /// Gives the player up a further ball, as the action extra_ball does, which follows the
    /// player's ball at its end before the next player's.
    ///
    /// @note  A call outside Play does nothing.
    void giveExtraBall();

    /// Ends Play, so done() turns true, whatever ball the players play.
    void endPlay();

    /// Builds the slides of the running modes on @p parent in place of the screen's layers, now
    /// and from then on, as a picture of the game beside the screen.
    ///
    /// @param parent  The object the slides go into, nullptr for the screen's layers.
    /// @note          The objects the slides left stay in the object before, which its caller
    ///                deletes. The Arcade's gallery calls it.
    void stage(lv_obj_t* parent);

    /// Gets the slide a running mode shows.
    ///
    /// @return  nullptr for a mode that does not run or shows no slide.
    const Slide* slideOf(ModeName mode) const;

    /// Gets a variable's value for the player up.
    ///
    /// @return  0 for a name no variable has.
    int64_t value(const char* name) const;

    /// Gets whether a mode of the game runs.
    bool running(ModeName mode) const;

    uint8_t settingCount() const override { return definition.settingCount; }
    bool setting(uint8_t i, GameSetting& out) const override;
    int32_t settingValue(uint8_t i) const override;
    bool changeSetting(uint8_t i, int32_t value) override;
    bool readSettings(const FileSystem& files, CardWait* wait) override;
    bool writeSettings(const FileSystem& files, CardWait* wait) override;
    uint8_t optionCount() const override { return definition.optionCount; }
    bool option(uint8_t i, GameOption& out) const override;
    bool choice(uint8_t option, uint8_t choice, GameChoice& out) const override;
    /// @return  0 for an option past the game's.
    uint8_t pick(uint8_t option) const override;
    bool changePick(uint8_t option, uint8_t choice) override;
    ScoreKind scoreKind() const override;
    void scoresKey(char (&out)[SCORES_KEY_BYTES], bool defaults) const override;
    bool keepsScores(const char* key) const override;
    uint32_t time(uint8_t player) const override;

    /// Gets whether a line of the rule card shows for the picked options: a line without a
    /// condition always, one with a condition where it holds.
    ///
    /// @return  False for a line past the card's, or for a game that failed its check.
    bool showsCardLine(uint8_t line) const override;

    /// The name in braces that shows the current player's time to the goal on a slide, as 0:42.7.
    static constexpr const char* CLOCK_VALUE = "goal.time:time";

    /// Counts the machine variables with a title.
    uint8_t statCount() const override;
    bool stat(uint8_t i, GameStat& out) const override;
    /// Reads the file of the machine's variables, as the start of a game does.
    bool readStats(const FileSystem& files, CardWait* wait) override;
    /// Returns every machine variable to its start value and removes their file.
    bool resetStats(const FileSystem& files, CardWait* wait) override;

    /// Presses a named button of the game's slides, as a touch on it does. The game raises
    /// button.<name>.pressed, and an open choice of a running mode with the button among its
    /// options picks it, where its condition holds.
    ///
    /// @return  False where no slide of the game names the button or the game does not run.
    bool press(const char* button);

    /// Gets whether a choice of a running mode waits for its pick.
    bool choosing() const;

    /// Gets how many events the rules raised that were dropped since the game started.
    uint32_t droppedEvents() const { return scheduler.dropped(); }

    /// Hands every event the rules take and every handler they run to a watcher.
    ///
    /// @param w  The watcher, nullptr for none.
    /// @note     A check by playing watches the rules itself while it runs and then hands them
    ///           back to @p w.
    void watch(RuleWatch* w) { watcher = w; }

private:
    friend class InterpretedMode;
    friend class RuleAnalysis;
    friend class RandomPlay;
    friend class RuleTrace;

    /// The fields of an event the expressions read: source, value, x and y.
    static constexpr uint8_t FIELDS = 4;

    /// What a state the expressions read stands for.
    enum class StateKind : uint8_t {
        TIMER_REMAINING,
        TIMER_RUNNING,
        COUNTER_COUNT,
        ACCRUAL_COLLECTED,
        COUNTER_FINISHED,
        ACCRUAL_FINISHED,
        SEQUENCE_FINISHED,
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
        GROUP_RUNNING,
        CHOICE_OPEN,
        SETTING,
        BALLS_IN_PLAY,
        BALLS_LOCKED,
        BALL,
        PLAYERS,
        PLAYER_UP,
        FLIPPER_HELD,
        OPTION_PICKED,   // of: the option times GameDefinition::CHOICES plus the choice
        OPTION_CHOICE,   // of: the option
        GOAL_TIME,
        GOAL_REACHED,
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

    /// An event the game's lines raise with raise, such as frost_full.
    struct Raised {
        const char* name = nullptr;   // in the line that raises it, up to the length
        uint8_t length = 0;
        EventId id = NO_EVENT;
    };

    /// An object of the rules with the events it raises.
    struct Object {
        RuleKind kind = RuleKind::TIMER;
        const char* name = nullptr;   // the mode's name for a mode's time limit
        uint8_t mode = GameDefinition::GAME;
        Rule* rule = nullptr;
        EventMask heard;   // the events the rule takes, which alone reach it
        EventId firstEvent = NO_EVENT;
        const char* lamp = nullptr;            // the lamp of a shot, nullptr for none
        uint8_t lampTarget = 0;                // a lamp, a group or a strip, as findLamp() gives it
        Layer painted[Shot::MARKS_MAX] = {};   // the layers the shot's lamp lights on
        uint8_t paintedCount = 0;
        uint8_t firstOption = 0;   // a choice's first option among the options
        uint8_t optionCount = 0;
        uint16_t line = UINT16_MAX;     // the code of a counter's target or a hurry-up's start
        uint16_t msLine = UINT16_MAX;   // the code of a timer's time or a hurry-up's span
        uint16_t toLine = UINT16_MAX;   // the code of a hurry-up's end value
    };

    /// A named button of the game's slides, which a press hands to the game.
    struct Button {
        GameInterpreter* game = nullptr;
        uint8_t index = 0;
        EventId pressed = NO_EVENT;
        char name[BUTTON_NAME_BYTES] = {};
    };

    /// An option of a choice: its button and the code of its condition.
    struct Option {
        uint8_t button = 0;
        uint16_t when = UINT16_MAX;   // UINT16_MAX for none
    };

    /// A mode with what it starts on, stops on and completes on.
    struct ModeRun {
        InterpretedMode mode;
        const char* name = nullptr;
        const char* group = nullptr;
        bool runsPlay = false;
        bool once = false;
        bool base = false;
        bool bonus = false;
        uint8_t timeout = UINT8_MAX;         // the object of its time limit
        uint16_t timeoutLine = UINT16_MAX;   // the code of its time limit, read at its start
        EventId firstEvent = NO_EVENT;       // completed, failed, then its time limit's end
        uint16_t doneWhen = UINT16_MAX;      // the condition's code
        const char* slide = nullptr;
        bool slideDue = false;   // its slide waits to build over the passes
        EventMatch startOn[START_EVENTS] = {};
        uint16_t startWhen[START_EVENTS] = {};   // each event's condition, UINT16_MAX for none
        uint8_t startCount = 0;
        EventMatch stopOn[START_EVENTS] = {};
        uint16_t stopWhen[START_EVENTS] = {};
        uint8_t stopCount = 0;
        int32_t played[VariableStore::PLAYERS] = {};
        int32_t completed[VariableStore::PLAYERS] = {};
    };

    /// A handler with its compiled lines.
    struct Handler {
        uint8_t mode = 0;
        EventMatch match;
        uint16_t when = UINT16_MAX;   // the condition's code, UINT16_MAX for none
        uint16_t also = UINT16_MAX;   // the condition the events in parentheses share
        bool take = false;
        uint32_t afterUs = 0;
        uint16_t first = 0;   // its first line among lines
        uint8_t count = 0;
    };

    /// A handler's lines waiting to run.
    struct Later {
        bool used = false;
        uint16_t handler = 0;
        int32_t fields[FIELDS] = {};   // the fields of the event that set them off
    };

    /// Resolves the names of the lines of one mode, or of the game's phases.
    class Names : public ExpressionNames {
    public:
        /// @param onlyOptions  Resolves the names of the picked options alone, as a line of the
        ///                     rule card reads them.
        Names(GameInterpreter& game, uint8_t mode, bool onlyOptions = false)
            : game(game), mode(mode), onlyOptions(onlyOptions) {}
        bool name(const char* text, size_t length, NameRef& out) const override;
        bool call(const char* function, size_t functionLength, const char* argument,
                  size_t argumentLength, uint16_t& state) const override;
        bool command(const char* text, size_t length, CommandSpec& out) const override;
        bool word(uint8_t command, uint8_t position, const char* text, size_t length,
                  int32_t& out) const override;

    private:
        /// Resolves option.<option>.<choice> and option.<option>.
        bool option(const char* text, size_t length, NameRef& out) const;

        GameInterpreter& game;
        uint8_t mode;
        bool onlyOptions;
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

    /// Evaluates the conditions that the rule objects carry, such as those of a counter's events.
    class Conditions : public RuleConditions {
    public:
        explicit Conditions(GameInterpreter& game) : game(game) {}
        bool holds(uint16_t condition) override;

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
        void adjust(SlideWidget& w, uint16_t item) override;
        bool inState(const SlideWidget& w, const char* state, uint16_t item) override;

        /// Keeps the video of the slide that builds, which finishSlide() starts.
        void video(lv_obj_t* viewport, const char* name, bool loop) override;

    private:
        GameInterpreter& game;
    };

    // The check, in its order.
    bool build(Machine& machine, FileReport& report);
    void declareVariables(FileReport& report);
    void declareModes(FileReport& report);
    void declareObjects(FileReport& report);
    void declareButtons(Machine& machine, FileReport& report);
    void declareSettings(FileReport& report);
    /// Checks the options with their choices, the goals and the lists of high scores.
    void declareOptions(FileReport& report);
    /// Checks every setup, each combination of choices: its goal, its balls and its list.
    void checkSetups(FileReport& report);

    /// Gets the list of high scores a setup keeps.
    ///
    /// @param setup  The choice of each option.
    ScoreKind scoresFor(const uint8_t* setup) const;

    /// Writes the part of a list's key that the options give: each choice of @p setup whose
    /// option splits the lists.
    ///
    /// @param at  Set to the length of the part.
    /// @return    False where the part takes more than @p room.
    bool optionsKey(const uint8_t* setup, char* out, size_t room, size_t& at) const;

    /// Gets whether a key goes on from @p at with a value of every setting that splits the lists,
    /// in their order, and ends there.
    bool fitsSettings(const char* key, size_t at) const;

    /// Gets whether a text of @p length characters is a value of a setting.
    bool fitsSetting(const GameDefinition::Setting& s, const char* text, size_t length) const;

    /// Names the events the action lines raise, each by the first line that raises it.
    void declareRaised(FileReport& report);

    /// Notes the event a line raises, where the line is a raise.
    void noteRaised(const char* line, const EntryPlace& at, FileReport& report);

    /// Finds an event the lines raise by its name, @p length characters long, UINT8_MAX for none.
    uint8_t findRaised(const char* name, size_t length) const;

    /// Finds a setting by its name, @p length characters long, UINT8_MAX for none.
    uint8_t findSetting(const char* name, size_t length) const;

    /// Finds an option by its name, @p length characters long, UINT8_MAX for none.
    uint8_t findOption(const char* name, size_t length) const;

    /// Gets whether the game or one of its choices names a goal.
    bool hasGoal() const;

    /// Compiles the conditions of the rule card's lines, which read the picked options alone.
    void compileCard(FileReport& report);

    /// Compiles the conditions of the goals, the game's and each choice's.
    void compileGoals(FileReport& report);

    /// Decides which card lines show for the picked options.
    void followPicks();

    /// Gets the goal of the picked setup, nullptr for none.
    const GameDefinition::Goal* pickedGoal() const;

    /// Gives the variables the start values of the picked choices and takes the goal of the
    /// picked setup, at a game's start.
    void applyPicks();

    /// Gets a player's clock in milliseconds, as it reads at @p at.
    uint32_t clockMs(uint8_t player, uint32_t at) const;

    /// Starts the clock of the player up at @p at, unless it runs or the player is out of play.
    void runClock(uint32_t at);

    /// Stands the clock of the player up at @p at.
    void standClock(uint32_t at);

    /// Ends the game of the player up once the goal holds or its time ran out at @p now: the player
    /// leaves play, the modes that do not run through Play stop, and the ball drains outside the
    /// rules.
    void followGoal(uint32_t now);

    /// Takes the player up out of play.
    ///
    /// @param reached  The goal held, which raises goal.reached. False where the time ran out.
    void finishPlayer(bool reached);

    /// Stops every mode but the base mode and those that run through Play, as a ball's end does.
    void stopBallModes();

    /// Gets the next player at or after @p from who still plays, playerCount for none.
    uint8_t nextPlaying(uint8_t from) const;

    /// Shows the current player's time to the goal on the slides at @p now, once it changed by a
    /// tenth.
    void followClock(uint32_t now);

    /// Gets the balls each player plays.
    uint8_t balls() const;

    /// Takes the balls in play from the count of the drain's store, before the rules take the
    /// event. A drained ball stays in play until the store holds it. Does nothing in a machine
    /// without a drain.
    void countBalls(const PinballEvent& e);

    /// Ends a multiball and the player's ball once a drained ball reached the store and no ball
    /// replaces it. Does nothing in a machine without a drain.
    void settleBalls(const PinballEvent& e);

    /// Asks the store for the balls it has to release, and the scoop to kick its ball out once it
    /// rested SCOOP_EJECT_MS while no choice is open.
    void driveBalls();

    /// Asks the store for one more ball, unless the machine's balls are all in play.
    void addBall();

    /// Gets the balls in play from the balls the store holds.
    uint8_t outsideStore(uint32_t stored) const {
        return stored < gameBalls ? uint8_t(gameBalls - stored) : 0;
    }
    void makeObjects(Machine& machine, FileReport& report);
    void resolveModes(Machine& machine, FileReport& report);
    void compileHandlers(FileReport& report);
    void compilePhases(FileReport& report);

    /// Orders the objects and the handlers by their modes, so an event looks at those of the
    /// running modes alone, and notes the events each object, each mode's handlers and each mode's
    /// starts and stops take.
    void indexByMode();

    /// Gets a mode's place among the slots of the index, the game's after the last mode.
    static uint8_t slotOf(uint8_t mode) {
        return mode < GameDefinition::MODES ? mode : GameDefinition::MODES;
    }

    /// Reports a mistake at an entry's place.
    void problem(FileReport& report, const EntryPlace& at, const char* format, ...)
        __attribute__((format(printf, 4, 5)));

    /// Resolves an event's name, such as "timer.save.done" or "screen_tapped:0".
    ///
    /// @param mode  The mode whose objects come first, as findObject() takes them.
    bool resolveEvent(const char* text, EventMatch& out, uint8_t mode = GameDefinition::GAME) const;

    /// Resolves a list of event names into matches, reporting each unknown one.
    ///
    /// @param when  Takes the code of each event's condition, such as "ball.ended{ball == 1}",
    ///              UINT16_MAX for none. nullptr where the events take no condition.
    /// @param mode  The mode whose names the conditions read.
    uint8_t resolveEvents(GameDefinition::Texts texts, EventMatch* out, uint8_t room,
                          const EntryPlace& at, const char* what, FileReport& report,
                          uint16_t* when = nullptr, uint8_t mode = GameDefinition::GAME);

    /// Resolves an event's name with its condition in braces, which may stand after it.
    ///
    /// @param when  Takes the condition's code, UINT16_MAX for an event without one.
    /// @return      False where the event is unknown, which the caller reports. A mistake in the
    ///              condition is reported here.
    bool resolveConditional(const char* text, size_t length, EventMatch& out, uint16_t& when,
                            uint8_t mode, const EntryPlace& at, FileReport& report);

    /// Gets the end of a handler's first event: the bar after it outside braces, or @p last.
    static const char* alternativeEnd(const char* text, const char* last);

    /// Gets the parenthesis that closes a handler's events in parentheses, as in
    /// "(ramp_passed | orbit_passed){lit == 1}".
    ///
    /// @return  nullptr where the events stand in no parentheses or where more than a shared
    ///          condition follows them.
    static const char* sharedClose(const char* text);

    /// Makes a handler of a definition's handler for one of its events.
    ///
    /// @param event  The event with its condition, @p length characters long.
    /// @param first  The place of the handler's lines in the code.
    void addHandlerFor(const GameDefinition::Handler& d, const char* event, size_t length,
                       uint16_t first, FileReport& report);

    /// Compiles a line into the code and gives its place there.
    bool compile(const char* text, bool action, uint8_t mode, const EntryPlace& at,
                 FileReport& report, uint16_t& code);

    /// Compiles @p length characters of a line, as compile() does.
    bool compile(const char* text, size_t length, bool action, uint8_t mode, const EntryPlace& at,
                 FileReport& report, uint16_t& code);

    /// Finds an object of a kind by its name, @p length characters long.
    ///
    /// A name such as match.check names the object check of the mode match. A plain name names
    /// the object of @p mode, or else the one object of that name in the game.
    ///
    /// @return  Its place among the objects, UINT8_MAX for none and for a plain name that several
    ///          other modes hold.
    uint8_t findObject(RuleKind kind, const char* name, size_t length,
                       uint8_t mode = GameDefinition::GAME) const;

    /// Finds an object of a kind by its name among the objects of one mode, UINT8_MAX for none.
    uint8_t findIn(RuleKind kind, const char* name, size_t length, uint8_t mode) const;

    /// Finds a button by its name, @p length characters long, UINT8_MAX for none.
    uint8_t findButton(const char* name, size_t length) const;

    /// Presses a button by its place among the buttons.
    void pressButton(uint8_t button);

    /// Hands a press on a button's object to the game once LVGL is done with the press, since the
    /// press may build the slide anew.
    static void buttonClicked(lv_event_t* e);
    static void buttonLater(void* button);

    /// Gets whether an option of a choice shows: its condition holds or it has none.
    bool shows(const Option& option, uint8_t mode);

    /// Finds a mode by its name, @p length characters long, UINT8_MAX for none.
    uint8_t findMode(const char* name, size_t length) const;

    /// Gets whether a lamp, a group of the lamps or a strip has the name, and which it is.
    bool findLamp(const char* name, uint8_t& target) const;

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
    void runHandler(uint16_t handler);

    /// Runs compiled lines in the context of a mode.
    void runLines(uint16_t first, uint8_t count, uint8_t mode);

    /// Evaluates a compiled condition in the context of a mode.
    bool holds(uint16_t code, uint8_t mode);

    /// Evaluates a compiled expression in the context of a mode, as a number.
    int64_t evaluate(uint16_t code, uint8_t mode);

    /// Completes the modes whose condition holds and stops the modes that ended. The lamps follow
    /// at the next update().
    void settle();

    /// Lights or darkens the lamps of the running modes whose condition changed.
    void followLamps();

    /// Lights a running mode's lamp with the first of its entries whose condition holds, or
    /// darkens it where none holds.
    ///
    /// @param lamp  The lamp's first entry of the mode.
    void followLamp(uint8_t lamp);

    /// Fires the timers due by now and hands on the events raised outside an event or a timer.
    void flush();

    /// Starts a mode of the game on the stack. A mode that runs once and has run, and a mode
    /// another mode of whose group runs, stay out.
    void startMode(uint8_t mode);

    /// Starts a timer of the rules, from the time its expression gives where it has one.
    ///
    /// @param restart  Starts it also where it runs, as GameTimer::restart() does.
    void startTimer(uint8_t object, bool restart);

    /// Starts a hurry-up of the rules from the values its expressions give.
    ///
    /// @param from  The value it starts at, its from where nullptr.
    void startHurry(uint8_t object, const int64_t* from);

    /// Gets the object of a timer command's word: a timer, or the time limit of the running mode
    /// of a group of modes. UINT8_MAX where the group has no running mode with a time limit.
    uint8_t timerOf(int64_t word) const;

    /// Starts one mode of a group by its place among the group's modes in the order of their
    /// names, counted from 0. A place outside the group starts none.
    ///
    /// @param member  A mode of the group.
    void startInGroup(uint8_t member, int64_t place);

    /// Gets the first member by index of a mode's group, which holds the group's events.
    ///
    /// @return  UINT8_MAX for a mode outside a group.
    uint8_t leaderOf(uint8_t mode) const;

    /// Gets a member's place in its group: how many names of the group come before the member's.
    uint8_t placeInGroup(uint8_t mode) const;

    /// Gets the first member by index of the group of modes with a name.
    ///
    /// @return  UINT8_MAX where no mode names the group.
    uint8_t findGroup(const char* name, size_t length) const;

    /// Stops a running mode with an outcome.
    void stopMode(uint8_t mode, InterpretedMode::Outcome outcome);

    /// What InterpretedMode::start() and stop() do for the game.
    void modeStarted(InterpretedMode& mode);
    void modeStopped(InterpretedMode& mode);

    /// Gets the layer of a running mode by the mode's index, the base mode's layer for a mode that
    /// does not run.
    Layer layerOfKey(uint8_t key) const;

    /// Lights or darkens a lamp or a group on a layer.
    ///
    /// @param effect    Shot::BLINK or Shot::PULSE, steady for any other.
    /// @param periodMs  The time of one blink or one pulse, 0 for the default.
    void paintLamp(const char* name, uint8_t target, Layer layer, int32_t color, uint8_t effect = 0,
                   uint32_t periodMs = 0);

    /// Lights a mode's lamp on a layer with its color and its effect.
    void paintModeLamp(uint8_t lamp, Layer layer);

    /// Builds a running mode's slide on its layer of the screen, or on the stage.
    void buildSlide(ModeRun& run);
    /// Starts building a running mode's slide in steps, and builds no widget yet.
    ///
    /// @param hidden  True holds the slide hidden on the screen until finishSlide().
    /// @return        False where the mode's slide or its object is missing.
    bool startSlide(ModeRun& run, bool hidden);
    /// Shows a slide built in steps and joins its buttons and the strip of players to it.
    void finishSlide(ModeRun& run);
    /// Gives up the slide that builds in steps where it stands, and shows what stands of it.
    void cancelSlide();
    /// Starts or carries on the build of the slide of a mode that started during an event or a
    /// pass.
    void stepSlides();
    /// Builds at once the slides that wait to build over the passes.
    void buildDueSlides();
    /// Runs the game's timed work, without the build of a slide that waits.
    void advance(uint32_t now);
    /// Gets the player of a mode's light show, nullptr where the mode names none or none was read.
    ShowPlayer* lightsOf(uint8_t mode) const;

    /// Builds the slides of every running mode anew.
    void buildSlides();

    /// Forgets the slides of every running mode and empties the objects they stood in.
    void clearSlides();

    /// Gets the object a running mode's slide goes into, nullptr for none.
    lv_obj_t* slideParent(const ModeRun& run) const;

    /// Makes another player the player up. The timers of the player before stand still, and those
    /// of @p player run on.
    ///
    /// @param player  Counted from 0, below players().
    void changePlayer(uint8_t player);

    /// Starts the next ball, the same player's after an extra ball, or ends Play after the last.
    void handOn();

    /// Hands the ball that starts to the machine's journal, where it has one.
    void journalBall();

    /// Hands the turn on once the bonus mode has ended.
    void followBonus();

    /// Hands the players and their scores as they stand to the strip of players, and builds the
    /// running modes' slides anew where the strip's slots changed.
    void followPlayers();

    /// Ties the modes to the game and notes the names of the values the slides show, once the
    /// definition stands.
    void defined();

    /// Runs the intro's lines.
    void runIntro();

    /// Moves on the reading and the writing of the machine's variables, and runs the intro's
    /// lines once the read has ended.
    void followFile();

    const char* gameId;
    const char* gameTitle;
    GameDefinition definition;
    VariableStore store;
    Target target{*this};
    Scheduler scheduler{target};
    Conditions conditions{*this};
    RuleContext context{scheduler, store, &conditions};
    Runner runner{*this};
    Delays delays{*this};
    ShotLamps shotLamps{*this};
    Values values{*this};
    PlayersStrip strip;
    ModeStack stack;
    lv_obj_t* stageParent = nullptr;   // the object the slides go into, nullptr for the screen

    RulePool<GameTimer, TIMERS> timers;
    RulePool<Counter, COUNTERS> counters;
    RulePool<Accrual, ACCRUALS> accruals;
    RulePool<Sequence, SEQUENCES> sequences;
    RulePool<Shot, SHOTS> shots;
    RulePool<ShotGroup, GROUPS> groups;
    RulePool<AwardList, AWARD_LISTS> awardLists;
    RulePool<HurryUp, HURRIES> hurries;
    RulePool<Sequence, COMBOS> combos;
    RulePool<Choice, CHOICES> choices;
    Button buttons[BUTTONS];
    uint8_t buttonCount = 0;
    Option choiceOptions[OPTIONS];   // the options of the choices of the modes
    uint8_t choiceOptionCount = 0;
    uint8_t building = GameDefinition::GAME;   // the mode whose slide builds
    SlideBuild slideBuild;                     // the slide that builds over the passes
    uint8_t stepping = GameDefinition::GAME;   // the mode of slideBuild, GAME for none
    bool steppingHidden = false;               // slideBuild's object waits invisible
    lv_obj_t* steppingParent = nullptr;        // the object slideBuild builds into
    const SlideLayout* steppingLayout = nullptr;
    // The video widget of the slide that builds, which plays once the slide shows
    lv_obj_t* filmViewport = nullptr;
    char filmName[FILM_NAME_BYTES] = {};
    bool filmLoop = false;
    bool slidesDue = false;   // a mode's slide may wait to build
    int32_t settings[GameDefinition::SETTINGS] = {};
    uint8_t picks[GameDefinition::OPTIONS] = {};   // the picked choice of each option
    /// The code of each card line's condition, UINT16_MAX for none, and whether the line shows
    /// for the picks.
    uint16_t cardWhen[GameDefinition::CARD_LINES] = {};
    bool cardShown[GameDefinition::CARD_LINES] = {};
    /// The code of each goal's condition, UINT16_MAX for none: the game's, then each choice's at
    /// its option times GameDefinition::CHOICES plus its number.
    uint16_t goalWhen = UINT16_MAX;
    uint16_t choiceGoalWhen[GameDefinition::OPTIONS * GameDefinition::CHOICES] = {};
    /// The goal of the picked setup, which start() takes.
    bool goalNamed = false;
    uint16_t reachWhen = UINT16_MAX;
    uint32_t withinMs = 0;
    bool pauseOnDrain = false;
    /// Each player's clock up to the last time it stood, in microseconds of the rules' time.
    uint32_t clockUs[VariableStore::PLAYERS] = {};
    bool clockRuns = false;   // the clock of the player up runs
    uint32_t clockFrom = 0;   // the time it last started
    bool goalReached[VariableStore::PLAYERS] = {};
    bool finished[VariableStore::PLAYERS] = {};   // out of play: the goal held or the time ran out
    bool leaving = false;   // the ball of a player out of play drains outside the rules
    lv_subject_t* clockSubject = nullptr;   // made on a slide's first use of CLOCK_VALUE
    char clockText[CLOCK_TEXT_CHARS] = {};
    uint32_t clockTenths = UINT32_MAX;   // the time the text shows, in tenths
    bool needsBoth = false;              // a rule adds a ball to one in play
    uint8_t gameBalls = 0;   // the balls the game plays with, which Play found in the store
    uint8_t inPlay = 0;   // the balls the store lacks, the plunger lane's and the scoop's included
    bool flipperHeld[FLIPPERS] = {};   // the left and the right flipper button, from their events
    uint8_t draining = 0;     // the balls the drain reported that the store does not hold yet
    uint8_t wanted = 0;       // the balls the store still has to release
    uint8_t underway = 0;     // the releases started whose ball has not come
    bool launchDue = false;   // a ball came into the plunger lane and passed no top lane yet
    bool ejectDue = false;    // scoop.eject waits for the scoop's coil
    bool multiball = false;   // two balls are in play or on their way
    uint8_t ballsSetting = UINT8_MAX;   // the setting that gives the balls, UINT8_MAX for none
    Object objects[GameDefinition::OBJECTS + GameDefinition::MODES];
    uint8_t objectCount = 0;
    ModeRun modes[GameDefinition::MODES + 1];
    uint8_t modeCount = 0;
    uint8_t baseMode = 0;
    uint8_t bonusMode = UINT8_MAX;   // UINT8_MAX for a game without one
    Handler handlers[GameDefinition::HANDLERS];
    uint16_t handlerCount = 0;
    /// The objects and the handlers by mode, the game's last. A slot's entries run from its
    /// first to the next slot's first, in the order the game names them.
    static constexpr uint8_t MODE_SLOTS = GameDefinition::MODES + 1;
    uint8_t objectOrder[GameDefinition::OBJECTS + GameDefinition::MODES] = {};
    uint8_t slotObjects[MODE_SLOTS + 1] = {};
    uint16_t handlerOrder[GameDefinition::HANDLERS] = {};
    uint16_t slotHandlers[MODE_SLOTS + 1] = {};
    /// The events each slot's handlers take, and the events that start or stop each mode. An
    /// event outside a mode's set passes it without a look at its entries.
    EventMask slotHeard[MODE_SLOTS] = {};
    EventMask startHeard[GameDefinition::MODES + 1] = {};
    EventMask stopHeard[GameDefinition::MODES + 1] = {};
    EventId timedOut[GameDefinition::MODES + 1] = {};   // each mode's event of its time limit's end
    uint16_t lines[GameDefinition::TEXTS] = {};         // the code of each compiled line
    uint16_t lineCount = 0;
    uint8_t code[CODE_BYTES] = {};
    uint16_t codeUsed = 0;
    StateRef states[STATES];
    uint16_t stateCount = 0;
    Word words[WORDS];
    uint8_t wordCount = 0;
    Later later[PENDING];
    Raised raised[RAISED];
    uint8_t raisedCount = 0;
    /// The event ball.ended, after play.started.
    static constexpr EventId BALL_ENDED_EVENT = FIRST_RAISED + 1;
    static constexpr EventId BALL_LAUNCHED_EVENT = FIRST_RAISED + 2;
    static constexpr EventId MULTIBALL_STARTED_EVENT = FIRST_RAISED + 3;
    static constexpr EventId MULTIBALL_ENDED_EVENT = FIRST_RAISED + 4;
    static constexpr EventId GOAL_REACHED_EVENT = FIRST_RAISED + 5;
    EventId nextEvent = FIRST_RAISED + 6;
    uint16_t introFirst = 0;
    uint8_t introCount = 0;
    uint16_t introDone = UINT16_MAX;
    uint16_t postFirst = 0;
    uint8_t postCount = 0;
    uint16_t postDone = UINT16_MAX;
    const char* valueNames[VariableStore::VARIABLES +
                           sizeof PlayersStrip::VALUES / sizeof PlayersStrip::VALUES[0] + 1] = {};
    uint8_t valueCount = 0;
    uint8_t lampTarget[GameDefinition::MODE_LAMPS] = {};   // a lamp, a group or a strip
    uint16_t lampWhen[GameDefinition::MODE_LAMPS] = {};    // the condition's code, or UINT16_MAX
    /// The entry each mode's lamp shows, by its first entry, UINT8_MAX for none.
    uint8_t lampShown[GameDefinition::MODE_LAMPS] = {};
    bool lampFirst[GameDefinition::MODE_LAMPS] = {};   // the entry is its lamp's first of its mode
    /// The next entry of the same lamp in the same mode, UINT8_MAX after the last
    uint8_t lampNext[GameDefinition::MODE_LAMPS] = {};
    bool lampsDue = false;   // a settle() asks the lamps to follow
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
    uint8_t playerCount = 1;     // the players who play
    uint8_t ball = 1;            // the ball the players play, counted from 1
    bool betweenBalls = false;   // the bonus mode runs, and the next ball waits for its end
    uint8_t extraBalls[VariableStore::PLAYERS] = {};   // each player's extra balls to come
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
    RuleWatch* watcher = nullptr;   // follows the rules for a check by playing, nullptr for none
};
