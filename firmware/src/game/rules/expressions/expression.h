// Compiles the conditions, the values and the action lines of a game file into bytecode. The
// evaluator runs the bytecode on whole numbers of 64 bits. A name of a variable, of an event's
// field or of a component's state turns into an index while the file loads, so running a line looks
// nothing up. The language has no loops and the stack has a fixed depth, so every line ends after a
// fixed number of steps. GNU Bison generates the parser from the grammar in expression.y beside
// this file.
//
// Design: docs/firmware/game-files.md, Conditions and values, Actions.
#pragma once
#include <stddef.h>
#include <stdint.h>

class VariableStore;

/// What a name of an expression reads.
struct NameRef {
    enum class Kind : uint8_t {
        VARIABLE,   // a variable of the store, by the slot of its first entry
        FIELD,      // a field of the event in hand, such as event.x
        STATE,      // a state of a component or of a rule, such as scoop.holding
    };

    Kind kind = Kind::VARIABLE;
    uint16_t index = 0;   // the slot, the field or the state
    uint8_t size = 1;     // a variable's entries, 1 for a number, a field and a state
};

/// A command an action line may name, such as start or sound.
struct CommandSpec {
    /// The most arguments a command takes.
    static constexpr uint8_t ARGUMENTS_MAX =
        6;   // a decision: shot, color, place, two styles, period

    uint8_t id = 0;   // the number the command runner gets
    /// The arguments in their order: 'w' for a word, such as a mode's name or a file, 'v' for a
    /// value, an expression, and 'c' for either, a word without parentheses and a value in them.
    /// An upper-case letter marks an argument that may be left out, and only arguments at the end
    /// may be. "wV" takes a word and an optional value.
    const char* arguments = "";
};

/// Resolves the names of a line while it compiles.
class ExpressionNames {
public:
    /// Resolves a name of an expression, such as score, event.x or shot.left.lit.
    ///
    /// @param text    The name, @p length characters long, its parts joined by dots.
    /// @param out     Set to what the name reads.
    /// @return        False for a name the game does not know.
    virtual bool name(const char* text, size_t length, NameRef& out) const = 0;

    /// Resolves a state that takes a name, such as completed(missions).
    ///
    /// @param function  The text before the parenthesis, @p functionLength characters long.
    /// @param argument  The name in the parentheses, @p argumentLength characters long.
    /// @param state     Set to the state's index.
    /// @return          False where the game knows no such state.
    virtual bool call(const char* function, size_t functionLength, const char* argument,
                      size_t argumentLength, uint16_t& state) const;

    /// Resolves the command an action line opens with, such as start or scoop.eject.
    ///
    /// @return  False for a command the game does not know.
    virtual bool command(const char* text, size_t length, CommandSpec& out) const;

    /// Resolves a word argument of a command into the number the command runner gets, such as the
    /// index of a mode or of a sound file.
    ///
    /// @param command   The command's id.
    /// @param position  The argument's place, counted from 0.
    /// @return          False where the command takes no such word.
    virtual bool word(uint8_t command, uint8_t position, const char* text, size_t length,
                      int32_t& out) const;

protected:
    ~ExpressionNames() = default;
};

/// Reads the states an expression names, such as scoop.holding.
class StateReader {
public:
    /// Gets the value of a state by the index ExpressionNames gave it.
    virtual int64_t state(uint16_t index) const = 0;

protected:
    ~StateReader() = default;
};

/// Runs the commands of the action lines.
class CommandRunner {
public:
    /// Runs a command with its arguments, each a word's number or a value.
    ///
    /// @param count  How many arguments @p arguments holds, up to CommandSpec::ARGUMENTS_MAX.
    virtual void run(uint8_t command, const int64_t* arguments, uint8_t count) = 0;

protected:
    ~CommandRunner() = default;
};

/// Where a compiled line stands and why a line did not compile.
struct CompileResult {
    bool ok = false;
    uint16_t bytes = 0;            // the bytecode's length once it compiled
    uint16_t column = 0;           // the column of the mistake, counted from 1
    const char* error = nullptr;   // the mistake in a few words, nullptr once it compiled
};

/// The bytecode's depth of whole numbers, which every line has to keep within.
///
/// The compiler refuses a line that needs more, so the evaluator never runs past it. Sixteen
/// numbers hold an expression of eight nested parentheses with an operation at each, deeper than
/// a rule of a game file reads. They take 128 bytes of the calling task's stack.
constexpr uint8_t EXPRESSION_STACK_DEPTH = 16;

/// The entries of the parser's stack, which holds the tokens and the rules a line has open.
///
/// Each parenthesis, operator and operand waiting for the rest of its rule takes one entry. An
/// expression that fills EXPRESSION_STACK_DEPTH takes about 50, so 64 parse every line the
/// evaluator runs. An entry takes 17 bytes of the calling task's stack, its state and its value.
/// A line that nests deeper fails to compile.
constexpr uint8_t EXPRESSION_PARSE_DEPTH = 64;

/// Compiles a condition or a value, such as "lanes == 3" or "jackpot * 2".
///
/// A value of 0 counts as false and any other as true. A comparison gives 1 or 0. Every
/// operation saturates at the range of a 64-bit number. A division and a remainder by 0 give 0.
/// A number may carry the unit s or ms, which gives milliseconds: 2s reads as 2000. A list's entry
/// at a constant index outside the list fails to compile. A computed index stops at the first or
/// the last entry.
///
/// @param text    The expression, @p length characters long.
/// @param names   Resolves the names.
/// @param code    Takes the bytecode.
/// @param room    The size of @p code.
/// @return        The bytecode's length, or the column and the reason of the first mistake.
CompileResult compileExpression(const char* text, size_t length, const ExpressionNames& names,
                                uint8_t* code, size_t room);

/// Compiles an action line, such as "score += jackpot", "heroes[i] = 1" or "start jackpot".
///
/// An assignment takes =, += or -= on a variable or on a list's entry. += multiplies the added
/// value with the variable's multiplier. Any other line names a command with its arguments,
/// separated by spaces. A value argument with a space in it stands in parentheses.
///
/// @return  As compileExpression() gives it.
CompileResult compileAction(const char* text, size_t length, const ExpressionNames& names,
                            uint8_t* code, size_t room);

/// What the bytecode reads and changes while it runs.
struct ExpressionContext {
    VariableStore& variables;
    const int32_t* fields = nullptr;       // the fields of the event in hand
    uint8_t fieldCount = 0;                // a field at or past it reads as 0
    const StateReader* states = nullptr;   // nullptr reads every state as 0
    CommandRunner* commands = nullptr;     // nullptr runs no command
};

/// Runs bytecode that compileExpression() or compileAction() wrote.
///
/// @param code     The bytecode, as the compiler left it.
/// @param context  What the code reads and changes.
/// @return         An expression's value. An action line gives 0.
/// @note           Ends after one step for each byte of @p code at most. Takes
///                 EXPRESSION_STACK_DEPTH numbers of the calling task's stack.
int64_t runExpression(const uint8_t* code, ExpressionContext& context);
