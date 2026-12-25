// Reads a game's rules as a whole, after the interpreter's check has passed, and warns of what the
// check of each file cannot see: a mode that never starts, a handler that never runs, a condition
// that never holds, a part nothing uses, a loop of events that fills the queue, a mode whose events
// a higher mode takes, a ball or a game that never ends, an event's source that never comes, a
// line of the rule card that points nowhere, an option that changes nothing, a goal that cannot
// change and a list of high scores that the game's setup leaves unfair. Every warning carries the
// file, the line and the column of the entry it names, and the game still starts.
//
// The analysis builds one graph from the definition. An event is a node, with what raises it and
// what listens to it. Starting from the machine's events and the modes the game starts, it adds
// what these make possible until nothing new is added. A condition takes part only where every name
// in it has values the analysis can list, so a warning never rests on a guess about the values a
// game reaches.
//
// The machine never runs it. The Arcade's WebAssembly module and the computer tests do.
//
// Design: docs/firmware/game-check.md.
#pragma once
#include "components/file-report.h"
#include "game/rules/engine/variable-store.h"
#include "game/rules/interpreter/game-interpreter.h"
#include <stddef.h>
#include <stdint.h>

/// A file of a game's folder, by its path inside the folder, such as "modes/base.yml".
struct GameFile {
    const char* path = "";
    const char* text = "";   // "" for a file that holds no text, such as a picture
};

/// The numbers of the machine's bells and stand-up targets, which bell_hit and target_hit carry
/// from 1, as the machine config's hit targets name them.
struct HitNumbers {
    uint8_t bells = 2;     // game-files.md: the two bells
    uint8_t targets = 2;   // game-files.md: the left and the right target
};

class RuleAnalysis {
public:
    /// The most events a game's rules know, its pinball events included.
    static constexpr uint16_t EVENTS = 2048;   // above 261 + 65 modes x 10 + 128 objects x 4 + 96
    /// The most lines the analysis reads: action lines, conditions and values.
    static constexpr uint16_t LINES = 3072;   // the definition's texts and every joined condition
    /// The most steps between events that the search for loops keeps.
    static constexpr uint16_t EDGES = 8192;
    /// The most arguments of a command a line keeps, as the compiler takes them.
    static constexpr uint8_t ARGUMENTS = CommandSpec::ARGUMENTS_MAX;
    /// The most combinations of values a condition is evaluated for.
    static constexpr uint16_t COMBINATIONS = 4096;
    /// The bytes of the longest warning, its end included.
    static constexpr size_t TEXT_BYTES = 384;

    RuleAnalysis() = default;
    RuleAnalysis(const RuleAnalysis&) = delete;
    RuleAnalysis& operator=(const RuleAnalysis&) = delete;

    /// Analyses a game whose check passed and reports every warning.
    ///
    /// @param game      The game, checked against a machine without a mistake.
    /// @param files     The files of the game's folder, which the check of unused files and of the
    ///                  figures in braces reads.
    /// @param fileCount How many @p files holds.
    /// @param warnings  Takes each warning with its place.
    /// @return          How many warnings it reported. 0 for a game whose check failed, which it
    ///                  leaves alone.
    /// @note            Compiles the game's lines once more into a buffer of the analysis and
    ///                  changes nothing the game runs on.
    uint16_t analyse(GameInterpreter& game, const GameFile* files, size_t fileCount,
                     FileReport& warnings);

    /// Sets the numbers bell_hit and target_hit take in the analyses that follow.
    ///
    /// @param numbers  The highest number of each. 0 means the machine has none of the part, so
    ///                 every event of it never comes. Before the first call the stock machine's.
    void hitNumbers(const HitNumbers& numbers) { hits = numbers; }

    /// Writes the name of an event of a checked game, as its files name it, such as
    /// "timer.save.done" or "ramp_passed".
    ///
    /// @return  False for an id the game does not know, which writes "?".
    static bool eventName(const GameInterpreter& game, EventId id, char* out, size_t room);

    /// Counts the events a handler of a definition lists, which the interpreter makes a handler
    /// each, such as 2 for "(ramp_passed | orbit_passed){lit == 1}".
    static uint8_t eventsOf(const char* event);

    /// Gets where a handler of the interpreter stands in the game's files.
    ///
    /// @param handler  The handler by its place among the interpreter's handlers, as
    ///                 RuleWatch::ran() names it.
    /// @return         The place of the handler's key, or the file of the game with line 0 for a
    ///                 handler the interpreter does not hold.
    static EntryPlace handlerPlace(const GameInterpreter& game, uint16_t handler);

private:
    /// What owns a line, which decides when it runs.
    enum class Owner : uint8_t {
        HANDLER,     // an action of a handler of the definition, by its index
        PHASE,       // an action of the intro or of Post-game
        CONDITION,   // a condition that the entry under its place decides on
        VALUE,       // a value an entry reads, such as a counter's target
    };

    /// The bits of a set of the objects, the modes' time limits included.
    static constexpr uint16_t OBJECT_BYTES = (GameDefinition::OBJECTS + GameDefinition::MODES) / 8;
    /// The bits of a set of the modes, the implicit base mode included.
    static constexpr uint16_t MODE_BYTES = (GameDefinition::MODES + 8) / 8;
    /// The most events an object of the rules counts, collects or follows.
    static constexpr uint8_t OBJECT_EVENTS = 16;
    /// The bytes that keep the conditions the analysis joins, as "(own) and (shared)".
    static constexpr uint16_t POOL_BYTES = 16384;
    /// The names of events one warning writes.
    static constexpr uint8_t NAME_SLOTS = 2;
    /// The most steps of a loop a warning names.
    static constexpr uint8_t LOOP_STEPS = 32;

    /// What a line reads, changes and runs, as its names resolve in its mode.
    struct Line {
        const char* text = nullptr;
        uint16_t length = 0;
        uint8_t mode = GameDefinition::GAME;   // the mode whose names it reads
        Owner owner = Owner::CONDITION;
        uint16_t of = 0;   // the handler of the definition for an action of a handler
        bool action = false;
        bool compiled = false;           // the line compiled again, as the check compiled it
        const char* command = nullptr;   // the command's word, nullptr for an assignment
        uint8_t commandLength = 0;
        const char* words[ARGUMENTS] = {};   // the words the command names, by their positions
        uint8_t wordLengths[ARGUMENTS] = {};
        uint8_t target = VariableStore::NONE;   // the variable an assignment changes
        char op = 0;                            // '=', '+' or '-' for an assignment
        bool listTarget = false;   // the assignment changes a list's entry or a player's value
        bool constant = false;     // an assignment of a value that reads no name
        int64_t value = 0;         // the value a constant assignment gives
        bool dynamic = false;      // reads a field, a draw, a ball's state or a rule's state
        uint8_t reads[VariableStore::VARIABLES / 8] = {};
        uint8_t objectsRead[OBJECT_BYTES] = {};
        uint8_t modesRead[MODE_BYTES] = {};
        uint8_t settingsRead = 0;   // a bit for each setting
        uint8_t optionsRead = 0;    // a bit for each option whose picked choice it reads
        uint16_t choicesRead = 0;   // a bit for each choice it asks after, option by option
        EntryPlace at;
    };

    /// What takes a step from one event to another in the same moment.
    enum class Step : uint8_t { HANDLER, OBJECT, START, STOP };

    /// The entry a warning concerns, named without its place, such as the handler
    /// "mode.comet.completed" of mode "base".
    struct Entry {
        const char* kind = "";
        const char* name = "";
        int length = -1;              // the length of the name, -1 where a 0 ends it
        const char* mode = nullptr;   // the mode of a handler or a lamp, nullptr for none
    };

    /// A step in the same moment from one event to another, for the search for loops.
    struct Edge {
        EventId from = NO_EVENT;
        EventId to = NO_EVENT;
        Step step = Step::HANDLER;
        uint16_t of = 0;   // the interpreter's handler, the object or the mode that takes it
        uint16_t condition = UINT16_MAX;   // the line of its condition, UINT16_MAX for none
        EntryPlace at;
        bool byMode = false;   // a mode's start_on or stop_on takes it
    };

    /// An event of a handler's list, with its condition in braces and the one it shares.
    struct Alternative {
        const char* name = nullptr;
        size_t nameLength = 0;
        const char* own = nullptr;   // the condition in braces after it, nullptr for none
        size_t ownLength = 0;
        const char* shared = nullptr;   // the condition after the parentheses, nullptr for none
        size_t sharedLength = 0;
    };

    /// A step of the search for loops: an event and the next of its edges to follow.
    struct Call {
        uint16_t node = 0;
        uint16_t next = 0;
    };

    class Recorder;
    class Settings;

    /// What the analysis knows of a condition: whether it can hold, and whether it always holds.
    enum class Truth : uint8_t { UNKNOWN, NEVER, ALWAYS };

    // The lines.
    void prepareScratch();
    void readLines();
    void readGoals();
    void readObjects();
    uint16_t addLine(const char* text, size_t length, uint8_t mode, bool action, Owner owner,
                     uint16_t of, const EntryPlace& at);
    const char* joined(const Alternative& a, size_t& length);
    bool lineRuns(const Line& line) const;
    bool is(const Line& line, const char* command) const;
    uint8_t lineMode(const Line& line) const;
    uint8_t wordObject(const Line& line, uint8_t position, RuleKind kind) const;
    uint8_t wordMode(const Line& line) const;
    uint8_t wordGroup(const Line& line) const;
    bool constantArgument(const Line& line, uint8_t index, int64_t& out) const;
    bool placeArgument(const Line& line, int64_t& place) const;
    void applyLine(const Line& line);
    void mark(bool& flag);
    void markBit(uint8_t* bits, uint16_t i);
    void light(uint8_t object, uint8_t mode);

    // The conditions.
    bool constantValues(uint8_t variable, int64_t* values, uint8_t& count) const;
    Truth truth(uint16_t line);
    bool mayHold(uint16_t line);
    void unchanged(uint16_t line, char* out, size_t room) const;

    // The graph.
    bool possible(EventId id) const { return id < EVENTS && can[id]; }
    void allow(EventId id);
    void reachAll();
    bool sourceRange(EventId id, int32_t& low, int32_t& high) const;
    bool sourceComes(EventId id, int16_t source) const;
    bool eventComes(const EventMatch& match) const;
    uint8_t objectOf(EventId id, uint8_t& event) const;
    uint8_t modeOf(EventId id, uint8_t& event) const;
    uint8_t eventCount(uint8_t object) const;
    bool groupHas(uint8_t group, uint8_t shot) const;
    bool litByAny(uint8_t object) const;
    bool reachesMode(uint16_t handler) const;
    bool handlerRuns(uint16_t handler);
    bool startCan(uint8_t mode, uint8_t k, bool stop);
    bool startsWithPlay(uint8_t mode) const;
    bool anyEvent(uint8_t object) const;
    /// Gets whether a mode can end other than by completion.
    ///
    /// @param ballEnds  True where the end of the ball counts, which ends every mode without
    ///                  runs: play.
    bool fails(uint8_t mode, bool ballEnds = true);
    void raiseModes();
    void raiseObjects();

    // The names and the places of the warnings.
    const char* name(EventId id, uint8_t slot = 0);
    const char* modeName(uint8_t mode) const;
    EntryPlace modePlace(uint8_t mode) const;
    void warn(const EntryPlace& at, const Entry& entry, const char* format, ...)
        __attribute__((format(printf, 4, 5)));
    Entry handlerEntry(uint16_t definition) const;
    Entry objectEntry(uint8_t object) const;
    Entry lineEntry(const Line& line) const;
    Entry edgeEntry(const Edge& edge) const;
    void why(EventId id, char* out, size_t room);
    bool namedInFiles(const char* word, size_t length, bool braces) const;

    // The reports.
    void reportReach();
    void reportCondition(uint16_t line, const char* what, const char* owner, const Entry& entry);
    void reportConditions();
    void reportSource(const EventMatch& match, const EntryPlace& at, const Entry& entry);
    void reportSources();
    bool heard(EventId id) const;
    bool objectRead(uint8_t object) const;
    bool lineNames(uint8_t object) const;
    bool cardNames(const char* word) const;
    void reportObjects();
    /// Warns where a shot of the game takes the event of a shot the machine offers.
    void reportTwin(uint8_t shot);
    void reportVariables();
    void reportUnused();
    void reportFiles();

    // The loops.
    void addEdge(EventId from, EventId to, Step step, uint16_t of, uint16_t condition,
                 const EntryPlace& at, bool listening = false);
    void modeEdges(EventId from, uint8_t mode, uint8_t which, Step step, uint16_t of,
                   uint16_t condition, const EntryPlace& at, bool listening = false);
    void lineEdges(const Line& line, EventId from, uint16_t handler, uint16_t condition,
                   const EntryPlace& at);
    void collectEdges();
    void sortEdges();
    void components();
    uint8_t cycleFrom(EventId start, uint16_t* path, uint8_t room);
    bool restarts(const uint16_t* path, uint8_t count) const;
    void describeLoop(const uint16_t* path, uint8_t count);
    void reportLoops();

    // The stacking, the balls and the card.
    bool canRunTogether(uint8_t a, uint8_t b) const;
    /// Finds the pairs of modes whose starts keep each from starting while the other runs.
    void findApart();
    /// Gets the modes during whose run @p mode cannot start, a bit for each mode.
    uint64_t neverStartsDuring(uint8_t mode, const uint64_t* startsIn) const;
    /// Gets the modes a line starts, a bit for each mode, none for a line that starts none.
    ///
    /// @param known  Turns false where the line starts a mode the analysis cannot name.
    uint64_t startedBy(const Line& line, bool& known) const;
    /// Gets the mode whose run a part of a condition reads as "mode.<name>.running", UINT8_MAX
    /// for any other text.
    uint8_t runningMode(const char* text, size_t length) const;
    /// Gets the modes during whose run a condition cannot hold, a bit for each mode.
    ///
    /// @return  The modes that one of its parts joined by "and" reads as "not mode.<name>.running"
    ///          or "mode.<name>.running == 0", none for UINT16_MAX or a condition with an "or" at
    ///          its top.
    uint64_t guardsOf(uint16_t line) const;
    bool alwaysRuns(uint8_t mode);
    uint8_t priority(uint8_t mode) const;
    bool needs(uint8_t mode, EventId id, char* what, size_t room);
    void reportTakes();
    void reportStacking();
    bool runsLine(uint16_t handler, const char* command) const;
    void reportBalls();
    void reportCard();

    // The options, the goals and the lists of high scores.
    bool optionRead(uint8_t option) const;
    bool choiceRead(uint8_t option, uint8_t choice) const;
    bool sameChoices(const GameDefinition::Choice& a, const GameDefinition::Choice& b) const;
    void scoreInputs(bool* inputs) const;
    void reportOptions();
    /// Reports a goal's condition that reads only what nothing changes.
    void reportStill(uint16_t at, const Entry& entry);
    void reportGoals();
    void reportShared();

    static bool has(const uint8_t* bits, uint16_t i) { return (bits[i / 8] >> (i % 8) & 1U) != 0; }
    static void set(uint8_t* bits, uint16_t i) {
        bits[i / 8] = uint8_t(bits[i / 8] | (1U << (i % 8)));
    }
    static void unset(uint8_t* bits, uint16_t i) {
        bits[i / 8] = uint8_t(bits[i / 8] & ~(1U << (i % 8)));
    }

    HitNumbers hits;
    GameInterpreter* game = nullptr;
    const GameDefinition* d = nullptr;
    const GameFile* files = nullptr;
    size_t fileCount = 0;
    FileReport* report = nullptr;
    uint16_t warningCount = 0;

    Line lines[LINES];
    uint16_t lineCount = 0;
    uint16_t actionEnd = 0;      // the end of the handlers' actions among the lines
    uint16_t handlersRead = 0;   // the interpreter's handlers the lines name
    uint16_t firstAction[GameDefinition::HANDLERS] = {};   // each definition handler's first line
    uint16_t defOf[GameDefinition::HANDLERS] = {};         // the definition handler of each handler
    uint16_t handlerWhen[GameDefinition::HANDLERS] = {};   // the condition of each handler
    uint16_t handlerAlso[GameDefinition::HANDLERS] = {};   // the condition its events share
    const char* handlerText[GameDefinition::HANDLERS] = {};   // its event, as its file names it
    uint8_t handlerLength[GameDefinition::HANDLERS] = {};
    uint16_t startWhen[GameDefinition::MODES + 1][GameInterpreter::START_EVENTS] = {};
    uint16_t stopWhen[GameDefinition::MODES + 1][GameInterpreter::START_EVENTS] = {};
    uint16_t doneWhen[GameDefinition::MODES + 1] = {};
    uint16_t phaseDone[2] = {};
    uint16_t goalWhen = UINT16_MAX;   // the line of the game's goal, UINT16_MAX for none
    uint16_t choiceGoalWhen[GameDefinition::OPTIONS][GameDefinition::CHOICES] = {};
    uint16_t lampWhen[GameDefinition::MODE_LAMPS] = {};
    uint16_t awardWhen[GameDefinition::OBJECTS][AwardList::AWARDS_MAX] = {};
    EventMatch objectEvents[GameDefinition::OBJECTS][OBJECT_EVENTS] = {};
    uint8_t objectEventCount[GameDefinition::OBJECTS] = {};
    EventMatch breaks[GameDefinition::OBJECTS][OBJECT_EVENTS] = {};
    uint8_t breakCount[GameDefinition::OBJECTS] = {};

    bool can[EVENTS] = {};
    bool reached[GameDefinition::MODES + 1] = {};
    bool runs[GameDefinition::HANDLERS] = {};
    bool defRuns[GameDefinition::HANDLERS] = {};
    bool started[GameDefinition::MODES + 1] = {};     // a line that runs starts it
    bool stopped[GameDefinition::MODES + 1] = {};     // a line that runs stops it
    bool completed[GameDefinition::MODES + 1] = {};   // a line that runs completes it
    bool timerStarted[GameDefinition::OBJECTS + GameDefinition::MODES] = {};
    bool advanced[GameDefinition::OBJECTS + GameDefinition::MODES] = {};
    bool awarded[GameDefinition::OBJECTS + GameDefinition::MODES] = {};
    bool hurried[GameDefinition::OBJECTS + GameDefinition::MODES] = {};
    uint8_t litBy[GameDefinition::OBJECTS + GameDefinition::MODES][MODE_BYTES] = {};
    uint64_t apart[GameDefinition::MODES] = {};         // a bit for each mode it never runs with
    bool written[VariableStore::VARIABLES] = {};        // a line that runs or a hurry-up changes it
    bool unknownWrite[VariableStore::VARIABLES] = {};   // to a value the analysis cannot list
    bool raisesRaised[GameInterpreter::RAISED] = {};
    bool ballAdds = false;
    bool changed = false;

    Edge edges[EDGES];
    uint16_t edgeCount = 0;
    uint16_t edgeOrder[EDGES] = {};
    uint16_t firstEdge[EVENTS + 1] = {};
    uint16_t order[EVENTS] = {};
    uint16_t low[EVENTS] = {};
    uint16_t component[EVENTS] = {};
    bool onStack[EVENTS] = {};
    uint16_t held[EVENTS] = {};
    Call calls[EVENTS];
    uint16_t via[EVENTS] = {};
    uint16_t queue[EVENTS] = {};

    // The values a condition is evaluated with, and the buffers of the warnings.
    VariableStore scratch;
    uint8_t code[GameInterpreter::CODE_BYTES / 8] = {};
    char text[TEXT_BYTES] = {};
    char entryText[GameDefinition::JOINED_NAME_BYTES * 2] = {};
    // The second place of the next warning, which why() and needs() set and warn() hands on.
    EntryPlace also;
    bool hasAlso = false;
    char pool[POOL_BYTES] = {};
    uint16_t poolUsed = 0;
    char eventNames[NAME_SLOTS][GameDefinition::JOINED_NAME_BYTES] = {};
};
