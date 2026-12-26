// Assembles a game of rules in C++, entry by entry as game.yml writes it:
//
//   constexpr ModeName JACKPOT{"jackpot"};
//   game.variable("score").variable("jackpot", 0, Scope::BALL);
//   game.mode(JACKPOT).priority(30).startOn({EventType::SEA_LION_SHOT}).timeout(20000)
//       .hurry(HurryName{"jackpot"}, 50000, 10000, 20000)
//       .on(EventType::TOGGLE_SWITCHED, {"score += jackpot", "sound jackpot.wav", "stop jackpot"});
//
// Modes, objects, events and colors take the typed names of game-names.h, so a misspelled one
// fails to compile. Variables, lamps, slides and the lines stay text, since a lamp comes from the
// machine's config and a line from the language of game.yml. GameInterpreter checks all of them
// before the game is listed, as it checks a game read from game.yml.
//
// Design: docs/firmware/game-files.md.
#pragma once
#include "game/rules/interpreter/game-definition.h"
#include "game/rules/interpreter/game-names.h"
#include <initializer_list>
#include <stdint.h>

class GameBuilder;

/// Assembles one mode. Each call returns the builder, so the calls chain.
class ModeBuilder {
public:
    /// Sets the mode's priority, its place in the stack. 0 makes it the base mode, which runs from
    /// the game's start to its stop. A mode's priority is 1 unless set.
    ModeBuilder& priority(uint8_t value);

    /// Starts the mode on any of these events while Play runs.
    ModeBuilder& startOn(std::initializer_list<GameEvent> events);

    /// Stops the mode on any of these events, as failed.
    ModeBuilder& stopOn(std::initializer_list<GameEvent> events);

    /// Stops the mode this long after its start, as failed.
    ModeBuilder& timeout(uint32_t ms);

    /// Stops the mode, as failed, after the milliseconds an expression gives at its start, such as
    /// "rescue_s * 1s".
    ModeBuilder& timeoutFrom(const char* line);

    /// Keeps the mode through a ball's end, until Play ends.
    ModeBuilder& runsPlay();

    /// Starts the mode at most once for each player and game.
    ModeBuilder& once();

    /// Makes the mode the game's bonus, which starts at each ball's end and holds the next ball
    /// back until it ends.
    ModeBuilder& bonus();

    /// Names the mode's group, such as "missions", which completed(missions) counts.
    ModeBuilder& group(const char* name);

    /// Completes the mode once a condition holds, such as "lanes == 3".
    ModeBuilder& doneWhen(const char* condition);

    /// Shows a slide of the game while the mode runs, such as "jackpot" for the game's
    /// slides/jackpot.yml.
    ModeBuilder& slide(const char* name);

    /// Lights a lamp, a named group or a strip of the cabinet in a color while the mode runs.
    ///
    /// @param when  A condition, such as "rank >= 2", which lights it only while it holds,
    ///              nullptr for the whole of the mode.
    ModeBuilder& lamp(const char* name, LampColor color, const char* when = nullptr);

    /// Lights a lamp as lamp() does, with an effect over a period.
    ///
    /// @param periodMs  One blink or one pulse, 0 for the default.
    /// @param with      The second color of the blink or the pulse, which it lacks without one.
    ModeBuilder& lamp(const char* name, LampColor color, LampEffect effect, uint32_t periodMs,
                      std::initializer_list<LampColor> with = {});

    /// Holds a timer, which counts down from @p ms and raises timer.<name>.done. A tick raises
    /// timer.<name>.tick at its interval.
    ModeBuilder& timer(TimerName timer, uint32_t ms, uint32_t tickMs = 0);

    /// Holds a timer as timer() does, whose time an expression gives at each start, such as
    /// "save_s * 1s".
    ModeBuilder& timerFrom(TimerName timer, const char* time, uint32_t tickMs = 0);

    /// Holds a counter, which counts the events toward @p target.
    ModeBuilder& counter(CounterName counter, std::initializer_list<GameEvent> events,
                         int32_t target, bool repeat = false);

    /// Holds a counter whose target an expression gives, such as "need + 1", read at each count.
    ModeBuilder& counter(CounterName counter, std::initializer_list<GameEvent> events,
                         const char* target, bool repeat = false);

    /// Holds an accrual, which collects each of the events once in any order.
    ModeBuilder& accrual(AccrualName accrual, std::initializer_list<GameEvent> events,
                         bool repeat = false);

    /// Holds a sequence, which follows the events, each within @p windowMs of the one before.
    ///
    /// @param windowMs  0 gives a run that its time never breaks.
    /// @param ordered   True follows them in their order, false each of them once in any order.
    /// @param breaks    Events that break a run.
    ModeBuilder& sequence(SequenceName sequence, std::initializer_list<GameEvent> events,
                          uint32_t windowMs, bool ordered = true, bool repeat = false,
                          std::initializer_list<GameEvent> breaks = {});

    /// Holds an award list of @p count awards, numbered from 0.
    ///
    /// @param weights  A weighted list's weights, one for each award.
    /// @param when     The condition that lets each award go out, nullptr for none, one for each
    ///                 award or none at all.
    ModeBuilder& awards(AwardsName awards, uint8_t count,
                        AwardList::Order order = AwardList::Order::LISTED,
                        std::initializer_list<uint8_t> weights = {},
                        std::initializer_list<const char*> when = {});

    /// Lets a variable fall from @p from to @p to over @p overMs from the mode's start, and
    /// raises hurry.<variable>.done at the end.
    ModeBuilder& hurry(HurryName hurry, int64_t from, int64_t to, uint32_t overMs);

    /// Lets a variable fall as hurry() does, from the value of an expression at the mode's start.
    ModeBuilder& hurry(HurryName hurry, const char* from, int64_t to, uint32_t overMs);

    /// Lets a variable fall as hurry() does, its values and its time each from an expression at
    /// its start.
    ModeBuilder& hurry(HurryName hurry, const char* from, const char* to, const char* over);

    /// Holds a choice among buttons of the mode's slide, which opens as the mode starts.
    ///
    /// @param options        The buttons' names, one for each option.
    /// @param defaultOption  The option the time picks, counted from 0.
    /// @param timeMs         The time the choice waits, 0 for as long as the mode runs.
    /// @param when           The condition that shows each option, nullptr for none, one for each
    ///                       option or none at all.
    ModeBuilder& choice(ChoiceName choice, std::initializer_list<const char*> options,
                        uint8_t defaultOption = 0, uint32_t timeMs = 0,
                        std::initializer_list<const char*> when = {});

    /// Runs action lines on an event, such as "score += 100".
    ///
    /// @param take  Keeps the event from the modes below.
    ModeBuilder& on(GameEvent event, std::initializer_list<const char*> actions, bool take = false);

    /// Runs action lines @p ms after the event of the on() before.
    ModeBuilder& after(uint32_t ms, std::initializer_list<const char*> actions);

private:
    friend class GameBuilder;
    ModeBuilder(GameBuilder& game, uint8_t mode) : game(&game), mode(mode) {}

    GameBuilder* game;
    uint8_t mode;   // the mode's entry, GameDefinition::MODES where it found no room
};

/// Assembles a game into a GameDefinition. Each call returns the builder, so the calls chain.
class GameBuilder {
public:
    /// Assembles into @p definition, which it clears first.
    ///
    /// @param file  Names the game in the mistakes the check reports, such as the game's id.
    GameBuilder(GameDefinition& definition, const char* file);

    /// Sets the most players the game takes, from 1 to four.
    GameBuilder& players(uint8_t count);

    /// Sets the balls each player plays, GameDefinition::UNLIMITED for a game that plays until its
    /// goal.
    GameBuilder& balls(uint8_t count);

    /// Declares a variable.
    ///
    /// @param size  1 for a number, more for a list.
    GameBuilder& variable(const char* name, int64_t start = 0, Scope scope = Scope::PLAYER,
                          uint8_t size = 1);

    /// Multiplies every addition to the variable declared last by another variable.
    ///
    /// @param per  The multiplier's value that multiplies by 1, such as 10 for a multiplier in
    ///             tenths.
    GameBuilder& times(const char* by, int64_t per = 1);

    /// Gives each entry of the list declared last a start value, in order, as numbers written
    /// out, such as "25".
    GameBuilder& starts(std::initializer_list<const char*> values);

    /// Makes the variable declared last a champion category with a title.
    GameBuilder& champion(const char* title);

    /// Gives the machine variable declared last the title the page of the game's statistics
    /// shows it under.
    GameBuilder& title(const char* text);

    /// Adds a line to the game's rule card, after the lines before. A line past CARD_LINES is
    /// left out.
    ///
    /// @param title  The feature in capitals, such as "TAP".
    /// @param text   One sentence on it.
    /// @param when   The condition on the picked options that shows the line, such as
    ///               "option.play.challenge", nullptr for always.
    GameBuilder& card(const char* title, const char* text, const char* when = nullptr);

    /// Runs action lines when the intro begins, and ends the intro once a condition holds.
    ///
    /// @param doneWhen  nullptr ends the intro at once.
    GameBuilder& intro(std::initializer_list<const char*> actions, const char* doneWhen = nullptr);

    /// Runs action lines when Post-game begins, and ends it once a condition holds.
    GameBuilder& postGame(std::initializer_list<const char*> actions,
                          const char* doneWhen = nullptr);

    /// Declares a shot that an event hits, such as EventType::SEA_LION_SHOT.
    ///
    /// @param lamp  The lamp or named group that shows its state, nullptr for none.
    /// @param stay  Keeps it lit after a hit.
    GameBuilder& shot(ShotName shot, GameEvent hit, const char* lamp = nullptr, bool stay = false);

    /// Declares a group of shots, in the order roving moves along.
    GameBuilder& group(GroupName group, std::initializer_list<ShotName> shots);

    /// Declares a setting that holds a whole number from @p min to @p max.
    GameBuilder& setting(const char* name, const char* label, int32_t start, int32_t min,
                         int32_t max);

    /// Declares a setting that holds one of its options, which the rules read by its number.
    ///
    /// @param start  The default option's number, counted from 0.
    GameBuilder& setting(const char* name, const char* label,
                         std::initializer_list<const char*> options, int32_t start = 0);

    /// Takes the balls of each player from a setting.
    GameBuilder& ballsFrom(const char* setting);

    /// Lets every value of the setting declared last share one list of high scores, as a setting
    /// that cannot change the score.
    GameBuilder& sharedScores();

    /// Sets the goal that ends a player's game before the last ball.
    ///
    /// @param reach         The condition that wins the game for the player, such as
    ///                      "score >= 1000", nullptr for none.
    /// @param withinMs      The time the player's game lasts, 0 for none.
    /// @param pauseOnDrain  Stops the player's clock from a drain until the next launch.
    GameBuilder& goal(const char* reach, uint32_t withinMs = 0, bool pauseOnDrain = false);

    /// Names a part of the machine the game cannot do without.
    GameBuilder& needs(MachinePart part);

    /// Sets the list of high scores the game keeps, GameDefinition::Scores::SCORE unless set.
    GameBuilder& highScores(GameDefinition::Scores kind);

    /// Declares an option, a mode of the game the player picks before the game. Its choices
    /// follow with choice().
    ///
    /// @param start   The default choice's number, counted from 0.
    /// @param shared  Lets its choices share one list of high scores.
    GameBuilder& option(const char* name, const char* label, uint8_t start = 0,
                        bool shared = false);

    /// Adds a choice to the option declared last.
    ///
    /// @param label  The chip's text on the setup page, in capitals.
    /// @param about  One sentence on the choice, nullptr for none.
    GameBuilder& choice(const char* name, const char* label, const char* about = nullptr);

    /// Gives a variable a start value in the choice declared last.
    GameBuilder& choiceSets(const char* variable, int64_t value);

    /// Sets the balls of each player in the choice declared last, GameDefinition::UNLIMITED for a
    /// game that plays until its goal.
    GameBuilder& choiceBalls(uint8_t count);

    /// Gives the choice declared last a goal in place of the game's, as goal() does.
    GameBuilder& choiceGoal(const char* reach, uint32_t withinMs = 0, bool pauseOnDrain = false);

    /// Sets the list of high scores the choice declared last keeps, in place of the game's.
    GameBuilder& choiceHighScores(GameDefinition::Scores kind);

    /// Declares a combo, a run of shots each hit within @p windowMs of the one before.
    ///
    /// @param ordered  True counts the shots in their order, round and round. False counts any of
    ///                 them hit while lit.
    GameBuilder& combo(ComboName combo, std::initializer_list<ShotName> shots, uint32_t windowMs,
                       bool ordered = true);

    /// Declares a mode, priority 1 unless set.
    ModeBuilder mode(ModeName name);

private:
    friend class ModeBuilder;

    /// Copies texts into the definition's lists.
    GameDefinition::Texts keep(std::initializer_list<const char*> list);
    GameDefinition::Texts keep(std::initializer_list<GameEvent> events);
    GameDefinition::Texts keep(std::initializer_list<ShotName> shots);

    /// Gets an event's name as game.yml writes it, joined into the definition's names where it
    /// has more than one part or a source.
    ///
    /// @return  nullptr where the names have no room left, which the check reports.
    const char* name(const GameEvent& event);

    /// Takes the next object entry of a kind, nullptr where the table is full.
    GameDefinition::Object* object(RuleKind kind, const char* name, uint8_t mode);

    /// Notes the first table found full.
    void full(const char* table);

    /// Gets the choice declared last, nullptr for none.
    GameDefinition::Choice* lastChoice();

    EntryPlace place() const { return EntryPlace{file, 0, 0}; }

    GameDefinition& definition;
    const char* file;
};
