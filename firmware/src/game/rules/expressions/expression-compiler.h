// The compiler behind compileExpression() and compileAction(): a lexer that splits a line into
// tokens and the steps the grammar's rules take, each writing its bytecode. GNU Bison generates
// the parser that calls them from the grammar in expression.y.
#pragma once
#include "game/rules/expressions/expression-code.h"
#include "game/rules/expressions/expression.h"

/// What a token or a rule of the grammar carries.
struct ExpressionValue {
    int64_t number = 0;    // a number's value, an operation, or a place in the bytecode
    uint16_t start = 0;    // where the token or the rule's first token starts in the line
    uint16_t length = 0;   // the token's characters
};

/// The tokens the parser expects where a line stops fitting the grammar.
struct ExpressionExpected {
    bool value = false;        // a number, a name or an opening parenthesis
    bool name = false;         // a name, as sum and count take it
    bool comma = false;        // the comma before a function's second argument
    bool close = false;        // a closing parenthesis
    bool closeIndex = false;   // a closing bracket
    bool closer = false;       // the token met closes or separates what nothing opened
};

/// Writes bytecode and keeps the depth of the stack it needs.
struct ExpressionEmitter {
    uint8_t* code = nullptr;
    size_t room = 0;
    size_t used = 0;
    int depth = 0;
    int deepest = 0;
    bool full = false;   // set once a byte found no room, which drops it

    void byte(uint8_t b);
    void u16(uint16_t v);
    void i64(int64_t v);

    /// Writes an operation that changes the stack's depth by @p change.
    void op(ExpressionOp o, int change);

    /// Writes an operation that pushes a constant.
    void constant(int64_t v);
};

/// Compiles one line. The parser calls lex() for each token and the other members from the
/// grammar's rules. A member that returns false has noted the mistake, and the rule then stops
/// the parser.
class ExpressionParser {
public:
    /// Prepares the compilation of a line.
    ///
    /// @param action  True reads an action line, false a condition or a value.
    ExpressionParser(const char* text, size_t length, const ExpressionNames& names, uint8_t* code,
                     size_t room, bool action);

    /// Runs the parser over the line.
    ///
    /// @return  The bytecode's length, or the column and the reason of the first mistake.
    CompileResult compile();

    /// Gets the next token for the parser.
    ///
    /// @return  The token's kind from expression-parser.h, 0 at the line's end, and the error
    ///          token for a character no token starts with.
    int lex(ExpressionValue& v);

    /// Notes a line that stops fitting the grammar at the token the lexer gave last.
    void syntaxError(const ExpressionExpected& expected);

    /// Notes a line that nests deeper than the parser's stack.
    void exhausted();

    /// Writes a number.
    void constant(const ExpressionValue& number);

    /// Writes a variable, a field of the event or a state.
    bool name(const ExpressionValue& name);

    /// Checks that a name before [ is a list, and marks where its index's code starts.
    bool indexOpens(const ExpressionValue& list, ExpressionValue& mark);

    /// Writes a list's entry once its index's code stands from @p mark on.
    bool item(const ExpressionValue& list, const ExpressionValue& mark,
              const ExpressionValue& index);

    /// Writes a state that takes a name, such as completed(missions).
    bool state(const ExpressionValue& function, const ExpressionValue& argument);

    /// Writes sum or count of a list, or find once the value it searches for is written.
    bool list(const ExpressionValue& function, const ExpressionValue& argument);

    /// Checks that the name after of is a number variable.
    bool playerOpens(const ExpressionValue& name);

    /// Writes a player's variable once the player's code is written.
    void playerItem(const ExpressionValue& name);

    /// Writes an assignment to a player's variable once the player's and the value's code are
    /// written.
    ///
    /// @param assign  The token =, += or -=.
    void storePlayer(const ExpressionValue& target, const ExpressionValue& assign);

    /// Writes abs, min, max or random once its arguments are written.
    void call(const ExpressionValue& function, int arguments);

    /// Writes an operator once its two operands are written.
    void binary(ExpressionOp op);

    /// Writes not or a sign once its operand is written.
    void unary(ExpressionOp op);

    /// Checks the variable an assignment changes.
    bool target(const ExpressionValue& name);

    /// Checks the list whose entry an assignment changes, and marks where its index's code starts.
    bool listTarget(const ExpressionValue& name, ExpressionValue& mark);

    /// Checks the index of the entry an assignment changes.
    bool targetIndex(const ExpressionValue& name, const ExpressionValue& mark,
                     const ExpressionValue& index);

    /// Writes an assignment once its value is written.
    ///
    /// @param assign   The token =, += or -=.
    /// @param indexed  True where the target is a list's entry.
    void store(const ExpressionValue& target, const ExpressionValue& assign, bool indexed);

    /// Looks up the command an action line names.
    bool command(const ExpressionValue& word);

    /// Writes a command's argument without parentheses: a word, a number or a name.
    bool bareArgument(const ExpressionValue& argument);

    /// Checks that the command takes a value where a value in parentheses opens.
    bool valueArgument(const ExpressionValue& open);

    /// Checks that no argument is missing and writes the command.
    bool endCommand();

private:
    /// What the lexer reads next.
    enum class Mode : uint8_t {
        START,        // the token that tells the parser the kind of line
        EXPRESSION,   // a condition or a value
        FIRST_WORD,   // an action line's first word
        ASSIGNMENT,   // an assignment's target and value, which take =, += and -=
        ARGUMENTS,    // a command's arguments
        VALUE,        // a command's value in parentheses
    };

    bool fail(size_t where, const char* reason);
    int symbol(ExpressionValue& v);
    int scanNumber(ExpressionValue& v, size_t end);
    void scanName(size_t end);
    bool isAssignment(size_t from) const;
    bool opensPlayer(size_t from, size_t wordEnd) const;
    bool listIndexFits(size_t codeAt, uint8_t size) const;
    bool nextArgument(size_t where, char& kind);

    const char* text;
    size_t length;
    const ExpressionNames& names;
    ExpressionEmitter out;
    bool action;
    Mode mode = Mode::START;
    size_t at = 0;
    size_t lastStart = 0;        // where the token the lexer gave last starts
    uint8_t valueDepth = 0;      // the parentheses open inside a command's value argument
    CommandSpec spec;            // the command of an action line
    uint8_t argumentCount = 0;   // the arguments the command has met so far
    uint8_t eachSize = 0;        // the entries of a whole list the action runs for, 0 for none
    const char* error = nullptr;
    size_t errorAt = 0;
};
