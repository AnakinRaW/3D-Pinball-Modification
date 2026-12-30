// Plays a checked game many times with random events and reports what the rule analysis cannot
// decide: a queue of events that overflowed, a ball or a game that does not end, a variable that
// stopped at the range of a 64-bit number, and the handlers, the modes and the awards that never
// ran in any run. It also counts how often each of them ran, what score each mode paid, and how
// often the goal of the picked setup held, with the middle of the times to it.
//
// The outcome of a game follows from its events, their times and its seed alone, so a run is
// repeated exactly from its seed. The events follow the machine: a ball comes from the drain's
// store, a launch passes a top lane, a ball on the playfield hits the machine's parts, lit shots
// more often than others, and drains after a drawn time. The scoop holds a ball until the game
// kicks it out.
//
// The machine never runs it. The Arcade's WebAssembly module and the computer tests do.
//
// Design: docs/firmware/game-check.md.
#pragma once
#include "components/file-report.h"
#include "game/game-drain.h"
#include "game/game-scoop.h"
#include "game/machine.h"
#include "analysis/rule-analysis.h"
#include "game/rules/interpreter/game-interpreter.h"
#include <stdint.h>

/// Moves the clock a game reads, for a game that RandomPlay plays.
class PlayClock {
public:
    /// Sets the clock to a time and serves the card's requests that wait.
    ///
    /// @param nowUs  The time nowUs() gives from now on. millis() gives the same time in ms.
    virtual void pass(uint32_t nowUs) = 0;

protected:
    ~PlayClock() = default;
};

/// Takes the findings of RandomPlay.
class PlayReport {
public:
    /// Takes one finding.
    ///
    /// @param problem  The finding with its place. Its texts last until the call returns.
    /// @param seeded   True for a finding of one run, which @p seed repeats.
    /// @param seed     The seed of the run, 0 where @p seeded is false.
    virtual void found(const FileProblem& problem, bool seeded, uint32_t seed) = 0;

protected:
    ~PlayReport() = default;
};

class RandomPlay final : private RuleWatch, private GameDrain, private GameScoop {
public:
    /// The time after which a ball that has not ended is reported.
    static constexpr uint32_t BALL_LIMIT_MS = 600000;   // a decision: ten minutes
    /// The time after which a game that has not ended is reported.
    static constexpr uint32_t GAME_LIMIT_MS = 3600000;   // a decision: an hour
    /// The time after which the intro or Post-game that has not ended is reported.
    static constexpr uint32_t PHASE_LIMIT_MS = 120000;   // a decision: two minutes
    /// The most runs one call plays.
    static constexpr uint16_t RUNS_MAX = 10000;
    /// The bytes of the longest finding, its end included.
    static constexpr size_t TEXT_BYTES = 256;

    /// What a mode paid in the runs it ran in: the score gained while it ran.
    struct Spread {
        uint16_t runs = 0;   // the runs it ran in
        int64_t total = 0;   // the score of those runs together
        int64_t low = 0;     // the least of one run
        int64_t high = 0;    // the most of one run
    };

    /// @param game     A game whose check passed against @p machine.
    /// @param machine  The machine the game is checked against. Its drain, its scoop and its
    ///                 journal stand in for the playfield while a run plays, and return after it.
    /// @param clock    Moves the clock the game reads.
    RandomPlay(GameInterpreter& game, Machine& machine, PlayClock& clock);
    RandomPlay(const RandomPlay&) = delete;
    RandomPlay& operator=(const RandomPlay&) = delete;

    /// Plays the game @p runs times, with the seeds @p seed, @p seed + 1 and on.
    ///
    /// @param runs    Up to RUNS_MAX.
    /// @param report  Takes each finding of a run with its seed, then each handler, mode and award
    ///                that never ran in any run, without a seed.
    /// @return        The runs played. 0 for a game whose check failed.
    /// @note          Stops the game after each run. The counts below follow the call.
    uint16_t play(uint16_t runs, uint32_t seed, PlayReport& report);

    /// Sets the numbers of the bells and the targets the runs that follow hit.
    ///
    /// @param numbers  The highest number of each. 0 means the machine has none of the part, so
    ///                 no run hits one. Before the first call the stock machine's.
    void hitNumbers(const HitNumbers& numbers) { hits = numbers; }

    /// Gets in how many runs a handler of the definition ran, by its place among its handlers.
    uint16_t handlerRuns(uint16_t handler) const { return handlerTally[handler]; }

    /// Gets in how many runs a mode of the definition ran.
    uint16_t modeRuns(uint8_t mode) const { return modeTally[mode]; }

    /// Gets in how many runs an award list of the definition gave an award, by the list's place
    /// among the objects and the award's number.
    uint16_t awardRuns(uint8_t list, uint8_t award) const { return awardTally[list][award]; }

    /// Gets what a mode of the definition paid.
    const Spread& spread(uint8_t mode) const { return spreads[mode]; }

    /// Gets whether the setup the last call played names a goal.
    bool hasGoal() const { return goalNamed; }

    /// Gets how many games of a player the runs played with the goal of the picked setup.
    ///
    /// @return  0 where the picked setup names no goal.
    uint32_t goalGames() const { return goalGameCount; }

    /// Gets in how many games of a player the goal's condition held.
    uint32_t goalReached() const { return goalReachCount; }

    /// Gets the middle of the times to the goal, of the games in which it held.
    ///
    /// @return  Game::NO_TIME where it held in none. With an even count, the earlier of the two
    ///          middle times.
    uint32_t goalMedianMs() const;

private:
    /// A step the playfield takes later, such as a ball that reaches the store.
    enum class Due : uint8_t { NONE, RELEASED, LAUNCHED, DRAINED, STORED, LEFT_SCOOP };

    /// The most steps that wait at once.
    static constexpr uint8_t DUES = 16;

    /// The most findings one call keeps, each with the runs that made it.
    static constexpr uint8_t FINDINGS = 32;
    /// The longest entry a finding names, its end included.
    static constexpr uint16_t ENTRY_BYTES = 2 * GameDefinition::JOINED_NAME_BYTES;

    struct Finding {
        char text[TEXT_BYTES] = {};
        char detail[TEXT_BYTES] = {};   // what the first run that made it adds
        char entry[ENTRY_BYTES] = {};   // the entry it concerns, such as "variable bonus"
        EntryPlace at;
        uint32_t seed = 0;       // the first run that made it
        uint32_t lastSeed = 0;   // the last run that made it
        uint16_t runs = 0;
    };

    struct Pending {
        Due due = Due::NONE;
        uint32_t atMs = 0;
        uint8_t ball = 0;
    };

    // RuleWatch
    void took(const RuleEvent& e) override;
    void ran(uint16_t handler) override;
    // GameDrain
    uint8_t known() const override { return GameInterpreter::MACHINE_BALLS; }
    uint8_t stored() const override { return store; }
    bool ballAt(Place place) const override { return store > (place == Place::FRONT ? 0 : 1); }
    bool release() override;
    bool releasing() const override { return releaseRuns; }
    void confirm(uint8_t) override {}
    void reset() override {}
    // GameScoop
    bool holding() const override { return scoopHolds; }
    uint32_t heldMs() const override { return scoopHolds ? nowMs - scoopSince : 0; }
    bool fire() override;

    /// Plays one run and keeps its findings.
    void playOne(uint32_t seed);

    /// Moves the clock on and hands the game what the playfield does until then.
    void step(uint32_t ms);

    /// Hands the game a pinball event at the clock's time.
    void hand(EventType type, uint8_t source = 0, uint32_t payload = 0);

    /// Reports a queue of events that overflowed since the last look, and ends the run.
    void noteDropped();

    /// Hands the game a random event of a ball on the playfield.
    void hit();

    /// Hands the game the event of a lit shot, false where no lit shot has a pinball event.
    bool hitLit();

    /// Presses a button of a running mode's slide, false where none shows one.
    bool pressButton();

    void wait(Due due, uint32_t ms, uint8_t ball = 0);
    void drainLater(uint8_t ball);

    /// Keeps the values of the machine's variables, or puts the kept values back.
    void keepMachine(bool back);
    uint32_t draw(uint32_t below);
    bool limitsReached();
    void notePlayed();

    /// Sets detail to the ball in hand and the modes besides the base mode that run.
    void describeBall();
    /// Keeps a finding of the run, or counts the run for an equal finding of an earlier one.
    ///
    /// A new finding takes detail along, which describeBall() set, and detail empties.
    ///
    /// @param ends  True for a finding that ends the run, such as a ball that does not end.
    void note(const EntryPlace& at, const char* entry, bool ends, const char* format, ...)
        __attribute__((format(printf, 5, 6)));
    void found(PlayReport& report, const EntryPlace& at, const char* entry, bool seeded,
               uint32_t seed);
    void reportCoverage(uint16_t runs, PlayReport& report);
    /// Counts the games of each player of a run with a goal, and keeps the time of each that
    /// reached it.
    void noteGoal();

    GameInterpreter& game;
    Machine& machine;
    PlayClock& clock;
    HitNumbers hits;

    uint32_t randomState = 1;
    uint32_t seedOfRun = 0;
    uint32_t nowMs = 0;
    uint32_t nextHitMs = 0;
    uint32_t ballStartMs = 0;
    uint32_t gameStartMs = 0;
    uint8_t ballSeen = 0;
    uint8_t playerSeen = 0;
    bool stopped = false;   // a ball, a game or a phase that did not end ended the run
    uint32_t dropped = 0;
    EventId lastEvent = NO_EVENT;

    uint8_t store = 0;   // the balls in the drain's store
    bool releaseRuns = false;
    bool onField[GameInterpreter::MACHINE_BALLS] = {};
    bool inUse[GameInterpreter::MACHINE_BALLS] = {};   // the ball left the store
    bool scoopHolds = false;
    uint8_t scoopBall = 0;
    uint32_t scoopSince = 0;
    Pending dues[DUES];

    // The event that hits each shot of the definition, NO_EVENT for another.
    EventMatch shotHit[GameDefinition::OBJECTS] = {};
    // The definition's handler of each of the interpreter's handlers.
    uint16_t defOf[GameDefinition::HANDLERS] = {};
    bool handlerRan[GameDefinition::HANDLERS] = {};
    uint16_t handlerTally[GameDefinition::HANDLERS] = {};
    uint16_t modeTally[GameDefinition::MODES + 1] = {};
    bool awardGiven[GameDefinition::OBJECTS][AwardList::AWARDS_MAX] = {};
    uint16_t awardTally[GameDefinition::OBJECTS][AwardList::AWARDS_MAX] = {};
    bool variableTold[VariableStore::VARIABLES] = {};
    int64_t gained[GameDefinition::MODES + 1] = {};
    int64_t lastScore = 0;
    Spread spreads[GameDefinition::MODES + 1];
    bool goalNamed = false;
    uint32_t goalGameCount = 0;
    uint32_t goalReachCount = 0;
    // The times to the goal, in order once play() returns.
    uint32_t goalTimes[RUNS_MAX] = {};
    uint16_t goalTimeCount = 0;
    int64_t machineValues[VariableStore::MACHINE_SLOTS] = {};
    Finding findings[FINDINGS];
    uint8_t findingCount = 0;
    char text[TEXT_BYTES] = {};
    char detail[TEXT_BYTES] = {};
};
