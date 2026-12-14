#include "expression.h"
#include "game/rules/expressions/expression-code.h"
#include "game/rules/expressions/expression-compiler.h"
#include "game/rules/expressions/expression-parser.h"
#include "game/rules/engine/saturating.h"
#include "game/rules/engine/variable-store.h"
#include "logging/debug-log.h"
#include <assert.h>
#include <avr/pgmspace.h>
#include <string.h>

namespace {

using Op = ExpressionOp;

constexpr int64_t MS_PER_S = 1000;      // the unit s gives milliseconds
constexpr int64_t MS_PER_MIN = 60000;   // the unit min gives milliseconds
constexpr int64_t DECIMAL = 10;         // the base of a number's digits
constexpr size_t U16_BYTES = EXPRESSION_U16_BYTES;
constexpr size_t I64_BYTES = EXPRESSION_I64_BYTES;
constexpr unsigned BYTE_BITS = 8;

/// A word the lexer gives as a token of its own kind, with the operation it stands for.
struct Keyword {
    const char* text;
    int token;
    Op op;
};

constexpr Keyword KEYWORDS[] = {
    {"and", TOKEN_AND, Op::AND},
    {"or", TOKEN_OR, Op::OR},
    {"not", TOKEN_NOT, Op::NOT},
    {"abs", TOKEN_FUNCTION_ONE, Op::ABS},
    {"min", TOKEN_FUNCTION_TWO, Op::MIN},
    {"max", TOKEN_FUNCTION_TWO, Op::MAX},
    {"random", TOKEN_FUNCTION_TWO, Op::RANDOM},
    {"sum", TOKEN_LIST_FUNCTION, Op::SUM},
    {"count", TOKEN_LIST_FUNCTION, Op::COUNT},
    {"find", TOKEN_LIST_SEARCH, Op::FIND},
    {"highest", TOKEN_LIST_FUNCTION, Op::HIGHEST},
    {"lowest", TOKEN_LIST_FUNCTION, Op::LOWEST},
    {"of", TOKEN_PLAYER_OF, Op::PLAYER_VARIABLE},
};

/// The word that opens an assignment to another player's variable.
constexpr char PLAYER_WORD[] = "of";

/// The name of the entry's place in an action on a whole list.
constexpr char ENTRY_WORD[] = "entry";

/// The symbols, those of two characters first, so == wins over =.
constexpr Keyword SYMBOLS[] = {
    {"==", TOKEN_EQUAL, Op::EQUAL},
    {"!=", TOKEN_UNEQUAL, Op::UNEQUAL},
    {"<=", TOKEN_LESS_OR_EQUAL, Op::LESS_OR_EQUAL},
    {">=", TOKEN_GREATER_OR_EQUAL, Op::GREATER_OR_EQUAL},
    {"+=", TOKEN_INCREASE, Op::INCREASE},
    {"-=", TOKEN_DECREASE, Op::DECREASE},
    {"<", TOKEN_LESS, Op::LESS},
    {">", TOKEN_GREATER, Op::GREATER},
    {"+", TOKEN_PLUS, Op::ADD},
    {"-", TOKEN_MINUS, Op::SUBTRACT},
    {"*", TOKEN_TIMES, Op::MULTIPLY},
    {"/", TOKEN_DIVIDE, Op::DIVIDE},
    {"%", TOKEN_REMAINDER, Op::REMAINDER},
    {"(", TOKEN_OPEN, Op::END},
    {")", TOKEN_CLOSE, Op::END},
    {"[", TOKEN_OPEN_INDEX, Op::END},
    {"]", TOKEN_CLOSE_INDEX, Op::END},
    {",", TOKEN_COMMA, Op::END},
    {"=", TOKEN_SET, Op::SET},
};

bool isLetter(char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_';
}

bool isDigit(char c) {
    return c >= '0' && c <= '9';
}

bool isSpace(char c) {
    return c == ' ' || c == '\t';
}

bool same(const char* text, size_t length, const char* word) {
    return strlen(word) == length && strncmp(text, word, length) == 0;
}

/// Gets whether an argument of a command's list is a word, such as 'w' or the optional 'W'.
bool isWord(char kind) {
    return kind == 'w' || kind == 'W';
}

/// Gets whether an argument of a command's list is a word or a value, 'c' or the optional 'C'.
bool isWordOrValue(char kind) {
    return kind == 'c' || kind == 'C';
}

/// Reads a constant of the bytecode, low byte first.
FASTRUN int64_t readI64(const uint8_t* code) {
    uint64_t u = 0;
    for (size_t i = 0; i < I64_BYTES; ++i) {
        u |= uint64_t(code[i]) << (BYTE_BITS * i);
    }
    return static_cast<int64_t>(u);
}

}   // namespace

void ExpressionEmitter::byte(uint8_t b) {
    if (used >= room) {
        full = true;
        return;
    }
    code[used++] = b;
}

void ExpressionEmitter::u16(uint16_t v) {
    byte(static_cast<uint8_t>(v & UINT8_MAX));
    byte(static_cast<uint8_t>(v >> BYTE_BITS));
}

void ExpressionEmitter::i64(int64_t v) {
    const uint64_t u = static_cast<uint64_t>(v);
    for (size_t i = 0; i < I64_BYTES; ++i) {
        byte(static_cast<uint8_t>((u >> (BYTE_BITS * i)) & UINT8_MAX));
    }
}

void ExpressionEmitter::op(ExpressionOp o, int change) {
    byte(static_cast<uint8_t>(o));
    depth += change;
    deepest = depth > deepest ? depth : deepest;
}

void ExpressionEmitter::constant(int64_t v) {
    op(Op::CONSTANT, 1);
    i64(v);
}

ExpressionParser::ExpressionParser(const char* text, size_t length, const ExpressionNames& names,
                                   uint8_t* code, size_t room, bool action)
    : text(text), length(length), names(names), action(action) {
    out.code = code;
    out.room = room;
}

CompileResult ExpressionParser::compile() {
    size_t first = 0;
    while (first < length && isSpace(text[first])) {
        ++first;
    }
    if (length > UINT16_MAX) {
        fail(0, "line too long");
    } else if (action && first >= length) {
        fail(first, "action empty");
    } else if (exprparse(*this) == 0) {
        out.op(Op::END, 0);
        if (out.full) {
            fail(length, "line too long for its room");
        } else if (out.deepest > EXPRESSION_STACK_DEPTH) {
            fail(0, "expression nests too deep");
        }
    } else if (error == nullptr) {
        fail(lastStart, "line unreadable");
    }
    CompileResult r;
    if (error != nullptr) {
        r.column = static_cast<uint16_t>(errorAt + 1);
        r.error = error;
        return r;
    }
    r.ok = true;
    r.bytes = static_cast<uint16_t>(out.used);
    return r;
}

bool ExpressionParser::fail(size_t where, const char* reason) {
    // The first mistake is the one reported, since every later one may follow from it.
    if (error == nullptr) {
        DEBUG_LOG("expression: column %u: %s\n", unsigned(where + 1), reason);
        error = reason;
        errorAt = where;
    }
    return false;
}

int ExpressionParser::lex(ExpressionValue& v) {
    v = ExpressionValue{};
    if (mode == Mode::START) {
        mode = action ? Mode::FIRST_WORD : Mode::EXPRESSION;
        return action ? TOKEN_ACTION_START : TOKEN_EXPRESSION_START;
    }
    while (at < length && isSpace(text[at])) {
        ++at;
    }
    lastStart = at;
    v.start = static_cast<uint16_t>(at);
    if (at >= length) {
        return TOKEN_YYEOF;
    }

    // An action line's first word decides how the line reads: a name before [, =, += or -= opens
    // an assignment, and any other word names a command.
    int wordToken = 0;
    if (mode == Mode::FIRST_WORD) {
        mode = Mode::ARGUMENTS;
        if (isLetter(text[at])) {
            scanName(length);
            if (isAssignment(at)) {
                mode = Mode::ASSIGNMENT;
                v.length = static_cast<uint16_t>(at - v.start);
                return TOKEN_NAME;
            }
            if (opensPlayer(v.start, at)) {
                mode = Mode::ASSIGNMENT;
                v.length = static_cast<uint16_t>(at - v.start);
                return TOKEN_PLAYER_OF;
            }
            at = v.start;
        }
        wordToken = TOKEN_COMMAND;
    } else if (mode == Mode::ARGUMENTS) {
        if (text[at] != '(') {
            wordToken = TOKEN_ARGUMENT;
        } else {
            mode = Mode::VALUE;
        }
    }
    if (wordToken != 0) {
        // A command's word and an argument without parentheses run up to the next space.
        while (at < length && !isSpace(text[at])) {
            ++at;
        }
        v.length = static_cast<uint16_t>(at - v.start);
        return wordToken;
    }

    const char c = text[at];
    if (isDigit(c)) {
        return scanNumber(v, length);
    }
    if (isLetter(c)) {
        scanName(length);
        v.length = static_cast<uint16_t>(at - v.start);
        for (const Keyword& k : KEYWORDS) {
            if (same(text + v.start, v.length, k.text)) {
                v.number = static_cast<int64_t>(k.op);
                return k.token;
            }
        }
        return TOKEN_NAME;
    }
    return symbol(v);
}

int ExpressionParser::symbol(ExpressionValue& v) {
    const bool assigns = mode == Mode::ASSIGNMENT;
    for (const Keyword& s : SYMBOLS) {
        const size_t n = strlen(s.text);
        if (at + n > length || strncmp(text + at, s.text, n) != 0) {
            continue;
        }
        const bool assignment =
            s.token == TOKEN_SET || s.token == TOKEN_INCREASE || s.token == TOKEN_DECREASE;
        if (assignment && !assigns) {
            if (s.token != TOKEN_SET) {
                continue;
            }
            fail(at, "== compares, = assigns only in an action");
            return TOKEN_EXPRerror;
        }
        at += n;
        v.length = static_cast<uint16_t>(n);
        v.number = static_cast<int64_t>(s.op);
        // A command's value in parentheses ends with the parenthesis that closes the first one.
        if (mode == Mode::VALUE && s.token == TOKEN_OPEN) {
            ++valueDepth;
        } else if (mode == Mode::VALUE && s.token == TOKEN_CLOSE && --valueDepth == 0) {
            mode = Mode::ARGUMENTS;
        }
        return s.token;
    }
    fail(at, "character unknown");
    return TOKEN_EXPRerror;
}

int ExpressionParser::scanNumber(ExpressionValue& v, size_t end) {
    int64_t n = 0;
    while (at < end && isDigit(text[at])) {
        const int64_t digit = text[at] - '0';
        ++at;
        if (n > (INT64_MAX - digit) / DECIMAL) {
            fail(v.start, "number too large");
            return TOKEN_EXPRerror;
        }
        n = n * DECIMAL + digit;
    }
    if (at + 2 < end && text[at] == 'm' && text[at + 1] == 'i' && text[at + 2] == 'n') {
        at += 3;
        if (n > INT64_MAX / MS_PER_MIN) {
            fail(v.start, "number too large");
            return TOKEN_EXPRerror;
        }
        n *= MS_PER_MIN;
    } else if (at + 1 < end && text[at] == 'm' && text[at + 1] == 's') {
        at += 2;
    } else if (at < end && text[at] == 's') {
        ++at;
        if (n > INT64_MAX / MS_PER_S) {
            fail(v.start, "number too large");
            return TOKEN_EXPRerror;
        }
        n *= MS_PER_S;
    }
    if (at < end && (isLetter(text[at]) || isDigit(text[at]))) {
        fail(v.start, "unit unknown, ms, s or min");
        return TOKEN_EXPRerror;
    }
    v.number = n;
    v.length = static_cast<uint16_t>(at - v.start);
    return TOKEN_NUMBER;
}

void ExpressionParser::scanName(size_t end) {
    // A name is a run of letters, digits and underscores. Its parts join with dots.
    while (at < end) {
        const char c = text[at];
        const bool part = isLetter(c) || isDigit(c);
        const bool dot =
            c == '.' && at + 1 < end && (isLetter(text[at + 1]) || isDigit(text[at + 1]));
        if (!part && !dot) {
            break;
        }
        ++at;
    }
}

bool ExpressionParser::isAssignment(size_t from) const {
    while (from < length && isSpace(text[from])) {
        ++from;
    }
    if (from >= length) {
        return false;
    }
    const char c = text[from];
    const char d = from + 1 < length ? text[from + 1] : '\0';
    return c == '[' || (c == '=' && d != '=') || ((c == '+' || c == '-') && d == '=');
}

bool ExpressionParser::opensPlayer(size_t from, size_t wordEnd) const {
    if (!same(text + from, wordEnd - from, PLAYER_WORD)) {
        return false;
    }
    while (wordEnd < length && isSpace(text[wordEnd])) {
        ++wordEnd;
    }
    return wordEnd < length && text[wordEnd] == '(';
}

void ExpressionParser::syntaxError(const ExpressionExpected& expected) {
    if (expected.value) {
        fail(lastStart, "value expected");
    } else if (expected.name) {
        fail(lastStart, "name expected");
    } else if (expected.comma && !expected.close) {
        fail(lastStart, ", expected");
    } else if (expected.close) {
        fail(lastStart, ") expected");
    } else if (expected.closeIndex) {
        fail(lastStart, "] expected");
    } else if (expected.closer) {
        fail(lastStart, "nothing open here");
    } else {
        fail(lastStart, "operator expected");
    }
}

void ExpressionParser::exhausted() {
    fail(lastStart, "expression nests too deep");
}

bool ExpressionParser::listIndexFits(size_t codeAt, uint8_t size) const {
    // A constant index, or a negated one, is known while the line compiles. Any other index is
    // computed and held to the list's ends while the line runs.
    const size_t n = out.used - codeAt;
    const bool constant = n >= 1 + I64_BYTES && out.code[codeAt] == uint8_t(Op::CONSTANT);
    if (!constant || (n != 1 + I64_BYTES && n != 2 + I64_BYTES)) {
        return true;
    }
    if (n == 2 + I64_BYTES && out.code[codeAt + 1 + I64_BYTES] != uint8_t(Op::NEGATE)) {
        return true;
    }
    const int64_t u = readI64(out.code + codeAt + 1);
    const int64_t v = n == 1 + I64_BYTES ? u : saturatingNegate(u);
    return v >= 0 && v < size;
}

void ExpressionParser::constant(const ExpressionValue& number) {
    out.constant(number.number);
}

bool ExpressionParser::name(const ExpressionValue& name) {
    // An action on a whole list reads the place of the entry in hand as entry.
    if (eachSize > 0 && name.length == strlen(ENTRY_WORD) &&
        strncmp(text + name.start, ENTRY_WORD, name.length) == 0) {
        out.op(Op::ENTRY, 1);
        return true;
    }
    NameRef ref;
    if (!names.name(text + name.start, name.length, ref)) {
        return fail(name.start, "name unknown");
    }
    if (ref.kind == NameRef::Kind::VARIABLE) {
        // There a list of the same size without an index reads the entry at the same place.
        if (ref.size != 1 && ref.size == eachSize) {
            out.op(Op::EACH_ITEM, 1);
            out.u16(ref.index);
            return true;
        }
        if (ref.size != 1) {
            return fail(name.start, eachSize > 0 ? "a list of another size needs an index"
                                                 : "a list needs an index");
        }
        out.op(Op::VARIABLE, 1);
    } else {
        out.op(ref.kind == NameRef::Kind::FIELD ? Op::FIELD : Op::STATE, 1);
    }
    out.u16(ref.index);
    return true;
}

bool ExpressionParser::indexOpens(const ExpressionValue& list, ExpressionValue& mark) {
    NameRef ref;
    if (!names.name(text + list.start, list.length, ref)) {
        return fail(list.start, "name unknown");
    }
    if (ref.kind != NameRef::Kind::VARIABLE || ref.size < 2) {
        return fail(list.start, "no list, so no index");
    }
    mark = ExpressionValue{};
    mark.number = static_cast<int64_t>(out.used);
    return true;
}

bool ExpressionParser::item(const ExpressionValue& list, const ExpressionValue& mark,
                            const ExpressionValue& index) {
    NameRef ref;
    names.name(text + list.start, list.length, ref);
    if (!listIndexFits(static_cast<size_t>(mark.number), ref.size)) {
        return fail(index.start, "index outside the list");
    }
    out.op(Op::ITEM, 0);
    out.u16(ref.index);
    out.byte(ref.size);
    return true;
}

bool ExpressionParser::state(const ExpressionValue& function, const ExpressionValue& argument) {
    uint16_t state = 0;
    if (!names.call(text + function.start, function.length, text + argument.start, argument.length,
                    state)) {
        return fail(function.start, "function unknown");
    }
    out.op(Op::STATE, 1);
    out.u16(state);
    return true;
}

bool ExpressionParser::list(const ExpressionValue& function, const ExpressionValue& argument) {
    NameRef ref;
    if (!names.name(text + argument.start, argument.length, ref) ||
        ref.kind != NameRef::Kind::VARIABLE) {
        return fail(argument.start, "variable unknown");
    }
    if (ref.size < 2 && (static_cast<Op>(function.number) == Op::HIGHEST ||
                         static_cast<Op>(function.number) == Op::LOWEST)) {
        return fail(argument.start, "no list");
    }
    // find takes the value it searches for from the stack and leaves the index in its place.
    const Op op = static_cast<Op>(function.number);
    out.op(op, op == Op::FIND ? 0 : 1);
    out.u16(ref.index);
    out.byte(ref.size);
    return true;
}

bool ExpressionParser::playerOpens(const ExpressionValue& name) {
    NameRef ref;
    if (!names.name(text + name.start, name.length, ref) || ref.kind != NameRef::Kind::VARIABLE) {
        return fail(name.start, "variable unknown");
    }
    if (ref.size != 1) {
        return fail(name.start, "of takes a number, no list");
    }
    return true;
}

void ExpressionParser::playerItem(const ExpressionValue& name) {
    NameRef ref;
    names.name(text + name.start, name.length, ref);
    out.op(Op::PLAYER_VARIABLE, 0);
    out.u16(ref.index);
}

void ExpressionParser::storePlayer(const ExpressionValue& target, const ExpressionValue& assign) {
    NameRef ref;
    names.name(text + target.start, target.length, ref);
    const Op op = static_cast<Op>(assign.number);
    out.op(op == Op::SET        ? Op::SET_PLAYER
           : op == Op::INCREASE ? Op::INCREASE_PLAYER
                                : Op::DECREASE_PLAYER,
           -2);
    out.u16(ref.index);
}

void ExpressionParser::call(const ExpressionValue& function, int arguments) {
    out.op(static_cast<Op>(function.number), 1 - arguments);
}

void ExpressionParser::binary(ExpressionOp op) {
    out.op(op, -1);
}

void ExpressionParser::unary(ExpressionOp op) {
    out.op(op, 0);
}

bool ExpressionParser::target(const ExpressionValue& name) {
    NameRef ref;
    if (!names.name(text + name.start, name.length, ref)) {
        return fail(name.start, "name unknown");
    }
    if (ref.kind != NameRef::Kind::VARIABLE) {
        return fail(name.start, "only a variable takes a value");
    }
    // A list without an index runs the action once for each entry.
    if (ref.size > 1) {
        eachSize = ref.size;
        out.op(Op::EACH, 0);
    }
    return true;
}

bool ExpressionParser::listTarget(const ExpressionValue& name, ExpressionValue& mark) {
    NameRef ref;
    if (!names.name(text + name.start, name.length, ref)) {
        return fail(name.start, "name unknown");
    }
    if (ref.kind != NameRef::Kind::VARIABLE) {
        return fail(name.start, "only a variable takes a value");
    }
    if (ref.size < 2) {
        return fail(name.start, "no list, so no index");
    }
    mark = ExpressionValue{};
    mark.number = static_cast<int64_t>(out.used);
    return true;
}

bool ExpressionParser::targetIndex(const ExpressionValue& name, const ExpressionValue& mark,
                                   const ExpressionValue& index) {
    NameRef ref;
    names.name(text + name.start, name.length, ref);
    if (!listIndexFits(static_cast<size_t>(mark.number), ref.size)) {
        return fail(index.start, "index outside the list");
    }
    return true;
}

void ExpressionParser::store(const ExpressionValue& target, const ExpressionValue& assign,
                             bool indexed) {
    NameRef ref;
    names.name(text + target.start, target.length, ref);
    const Op op = static_cast<Op>(assign.number);
    if (indexed) {
        const Op itemOp = op == Op::SET        ? Op::SET_ITEM
                          : op == Op::INCREASE ? Op::INCREASE_ITEM
                                               : Op::DECREASE_ITEM;
        out.op(itemOp, -2);
        out.u16(ref.index);
        out.byte(ref.size);
    } else if (ref.size > 1) {
        const Op allOp = op == Op::SET        ? Op::SET_ALL
                         : op == Op::INCREASE ? Op::INCREASE_ALL
                                              : Op::DECREASE_ALL;
        out.op(allOp, -1);
        out.u16(ref.index);
        out.byte(ref.size);
    } else {
        out.op(op, -1);
        out.u16(ref.index);
    }
}

bool ExpressionParser::command(const ExpressionValue& word) {
    if (!names.command(text + word.start, word.length, spec)) {
        return fail(word.start, "command unknown");
    }
    argumentCount = 0;
    return true;
}

bool ExpressionParser::nextArgument(size_t where, char& kind) {
    const size_t kinds = strlen(spec.arguments);
    if (argumentCount >= kinds || argumentCount >= CommandSpec::ARGUMENTS_MAX) {
        return fail(where, "too many arguments");
    }
    kind = spec.arguments[argumentCount];
    return true;
}

bool ExpressionParser::bareArgument(const ExpressionValue& argument) {
    char kind = 0;
    if (!nextArgument(argument.start, kind)) {
        return false;
    }
    // A word-or-value argument of digits alone is a number. A word such as 250ms starts with one.
    bool digits = true;
    for (uint16_t i = 0; i < argument.length; ++i) {
        digits = digits && isDigit(text[argument.start + i]);
    }
    if (isWord(kind) || (isWordOrValue(kind) && !digits)) {
        int32_t word = 0;
        if (!names.word(spec.id, argumentCount, text + argument.start, argument.length, word)) {
            return fail(argument.start, "word unknown to the command");
        }
        out.constant(word);
        ++argumentCount;
        return true;
    }

    // A value without parentheses is one number or one name, which the lexer reads again inside
    // the argument's bounds.
    const size_t resume = at;
    const size_t end = argument.start + argument.length;
    at = argument.start;
    ExpressionValue v;
    v.start = argument.start;
    bool read = false;
    if (isDigit(text[at])) {
        read = scanNumber(v, end) == TOKEN_NUMBER && at == end;
        if (read) {
            out.constant(v.number);
        }
    } else if (isLetter(text[at])) {
        scanName(end);
        v.length = static_cast<uint16_t>(at - v.start);
        if (at != end) {
            read = false;
        } else if (!name(v)) {
            at = resume;
            return false;
        } else {
            read = true;
        }
    }
    at = resume;
    if (!read) {
        return fail(argument.start, "a value with an operator stands in parentheses");
    }
    ++argumentCount;
    return true;
}

bool ExpressionParser::valueArgument(const ExpressionValue& open) {
    char kind = 0;
    if (!nextArgument(open.start, kind)) {
        return false;
    }
    if (isWord(kind)) {
        return fail(open.start, "a word expected");
    }
    ++argumentCount;
    return true;
}

bool ExpressionParser::endCommand() {
    const size_t kinds = strlen(spec.arguments);
    if (argumentCount < kinds && spec.arguments[argumentCount] >= 'a' &&
        spec.arguments[argumentCount] <= 'z') {
        return fail(length, "argument missing");
    }
    out.op(Op::COMMAND, -int(argumentCount));
    out.byte(spec.id);
    out.byte(argumentCount);
    return true;
}

bool ExpressionNames::call(const char*, size_t, const char*, size_t, uint16_t&) const {
    return false;
}

bool ExpressionNames::command(const char*, size_t, CommandSpec&) const {
    return false;
}

bool ExpressionNames::word(uint8_t, uint8_t, const char*, size_t, int32_t&) const {
    return false;
}

CompileResult compileExpression(const char* text, size_t length, const ExpressionNames& names,
                                uint8_t* code, size_t room) {
    ExpressionParser parser(text, length, names, code, room, false);
    return parser.compile();
}

CompileResult compileAction(const char* text, size_t length, const ExpressionNames& names,
                            uint8_t* code, size_t room) {
    ExpressionParser parser(text, length, names, code, room, true);
    return parser.compile();
}

namespace {

FASTRUN uint16_t readU16(const uint8_t* code) {
    return static_cast<uint16_t>(unsigned(code[0]) | (unsigned(code[1]) << BYTE_BITS));
}

/// Holds a computed index to the ends of its list.
FASTRUN uint16_t entry(uint16_t slot, uint8_t size, int64_t index) {
    if (index < 0) {
        index = 0;
    } else if (index >= size) {
        index = size - 1;
    }
    return static_cast<uint16_t>(slot + index);
}

FASTRUN int64_t binary(Op op, int64_t a, int64_t b) {
    switch (op) {
    case Op::ADD:
        return saturatingAdd(a, b);
    case Op::SUBTRACT:
        return saturatingSubtract(a, b);
    case Op::MULTIPLY:
        return saturatingMultiply(a, b);
    case Op::DIVIDE:
        return saturatingDivide(a, b);
    case Op::REMAINDER:
        return saturatingRemainder(a, b);
    case Op::EQUAL:
        return a == b;
    case Op::UNEQUAL:
        return a != b;
    case Op::LESS:
        return a < b;
    case Op::LESS_OR_EQUAL:
        return a <= b;
    case Op::GREATER:
        return a > b;
    case Op::GREATER_OR_EQUAL:
        return a >= b;
    case Op::AND:
        return a != 0 && b != 0;
    case Op::OR:
        return a != 0 || b != 0;
    case Op::MIN:
        return a < b ? a : b;
    case Op::MAX:
        return a > b ? a : b;
    default:
        return 0;
    }
}

/// The evaluator's numbers. The compiler counts the depth each line needs and refuses a line
/// deeper than EXPRESSION_STACK_DEPTH. A push onto the full stack is dropped and a pop from the
/// empty one gives 0, so bytecode the compiler did not write stays inside the array.
struct Stack {
    int64_t values[EXPRESSION_STACK_DEPTH] = {};
    uint8_t top = 0;

    void push(int64_t v) {
        if (top < EXPRESSION_STACK_DEPTH) {
            values[top++] = v;
        }
    }

    int64_t pop() { return top > 0 ? values[--top] : 0; }
};

}   // namespace

FASTRUN int64_t runExpression(const uint8_t* code, ExpressionContext& context) {
    Stack stack;
    VariableStore& v = context.variables;
    size_t at = 0;
    // An action on a whole list runs from after EACH once for each entry.
    size_t eachAt = 0;
    bool each = false;
    // Wider than a list's size, so no run of SET_ALL wraps it back into the list.
    uint16_t place = 0;
    for (;;) {
        const Op op = static_cast<Op>(code[at++]);
        switch (op) {
        case Op::END:
            return stack.pop();
        case Op::CONSTANT:
            stack.push(readI64(code + at));
            at += I64_BYTES;
            break;
        case Op::VARIABLE:
            stack.push(v.get(readU16(code + at)));
            at += U16_BYTES;
            break;
        case Op::FIELD: {
            const uint16_t field = readU16(code + at);
            at += U16_BYTES;
            stack.push(field < context.fieldCount ? context.fields[field] : 0);
            break;
        }
        case Op::STATE: {
            const uint16_t state = readU16(code + at);
            at += U16_BYTES;
            stack.push(context.states != nullptr ? context.states->state(state) : 0);
            break;
        }
        case Op::ITEM: {
            const uint16_t slot = readU16(code + at);
            const uint8_t size = code[at + U16_BYTES];
            at += U16_BYTES + 1;
            stack.push(v.get(entry(slot, size, stack.pop())));
            break;
        }
        case Op::SUM:
        case Op::COUNT: {
            const uint16_t slot = readU16(code + at);
            const uint8_t size = code[at + U16_BYTES];
            at += U16_BYTES + 1;
            int64_t result = 0;
            for (uint8_t i = 0; i < size; ++i) {
                const int64_t e = v.get(static_cast<uint16_t>(slot + i));
                result = saturatingAdd(result, op == Op::SUM ? e : (e != 0 ? 1 : 0));
            }
            stack.push(result);
            break;
        }
        case Op::FIND: {
            const uint16_t slot = readU16(code + at);
            const uint8_t size = code[at + U16_BYTES];
            at += U16_BYTES + 1;
            const int64_t value = stack.pop();
            int64_t found = -1;
            for (uint8_t i = 0; i < size && found < 0; ++i) {
                if (v.get(static_cast<uint16_t>(slot + i)) == value) {
                    found = i;
                }
            }
            stack.push(found);
            break;
        }
        case Op::NEGATE:
            stack.push(saturatingNegate(stack.pop()));
            break;
        case Op::NOT:
            stack.push(stack.pop() == 0 ? 1 : 0);
            break;
        case Op::ABS: {
            const int64_t a = stack.pop();
            stack.push(a < 0 ? saturatingNegate(a) : a);
            break;
        }
        case Op::RANDOM: {
            const int64_t high = stack.pop();
            const int64_t low = stack.pop();
            stack.push(v.random(low, high));
            break;
        }
        case Op::SET:
        case Op::INCREASE:
        case Op::DECREASE: {
            const uint16_t slot = readU16(code + at);
            at += U16_BYTES;
            const int64_t value = stack.pop();
            if (op == Op::SET) {
                v.set(slot, value);
            } else if (op == Op::INCREASE) {
                v.add(slot, value);
            } else {
                v.set(slot, saturatingSubtract(v.get(slot), value));
            }
            break;
        }
        case Op::SET_ITEM:
        case Op::INCREASE_ITEM:
        case Op::DECREASE_ITEM: {
            const uint16_t slot = readU16(code + at);
            const uint8_t size = code[at + U16_BYTES];
            at += U16_BYTES + 1;
            const int64_t value = stack.pop();
            const uint16_t e = entry(slot, size, stack.pop());
            if (op == Op::SET_ITEM) {
                v.set(e, value);
            } else if (op == Op::INCREASE_ITEM) {
                v.add(e, value);
            } else {
                v.set(e, saturatingSubtract(v.get(e), value));
            }
            break;
        }
        case Op::SET_ALL:
        case Op::INCREASE_ALL:
        case Op::DECREASE_ALL: {
            const uint16_t slot = readU16(code + at);
            const uint8_t size = code[at + U16_BYTES];
            at += U16_BYTES + 1;
            const int64_t value = stack.pop();
            if (place < size) {
                const auto e = static_cast<uint16_t>(slot + place);
                if (op == Op::SET_ALL) {
                    v.set(e, value);
                } else if (op == Op::INCREASE_ALL) {
                    v.add(e, value);
                } else {
                    v.set(e, saturatingSubtract(v.get(e), value));
                }
            }
            ++place;
            if (each && place < size) {
                at = eachAt;
            }
            break;
        }
        case Op::EACH:
            each = true;
            eachAt = at;
            place = 0;
            break;
        case Op::EACH_ITEM:
            stack.push(v.get(static_cast<uint16_t>(readU16(code + at) + place)));
            at += U16_BYTES;
            break;
        case Op::ENTRY:
            stack.push(place);
            break;
        case Op::HIGHEST:
        case Op::LOWEST: {
            const uint16_t slot = readU16(code + at);
            const uint8_t size = code[at + U16_BYTES];
            at += U16_BYTES + 1;
            int64_t result = size > 0 ? v.get(slot) : 0;
            for (uint8_t i = 1; i < size; ++i) {
                const int64_t e = v.get(static_cast<uint16_t>(slot + i));
                result = (op == Op::HIGHEST) == (e > result) ? e : result;
            }
            stack.push(result);
            break;
        }
        case Op::PLAYER_VARIABLE: {
            const uint16_t slot = readU16(code + at);
            at += U16_BYTES;
            const int64_t player = stack.pop();
            stack.push(player >= 1 && player <= VariableStore::PLAYERS
                           ? v.get(slot, static_cast<uint8_t>(player - 1))
                           : 0);
            break;
        }
        case Op::SET_PLAYER:
        case Op::INCREASE_PLAYER:
        case Op::DECREASE_PLAYER: {
            const uint16_t slot = readU16(code + at);
            at += U16_BYTES;
            const int64_t value = stack.pop();
            const int64_t player = stack.pop();
            if (player < 1 || player > VariableStore::PLAYERS) {
                break;
            }
            const auto p = static_cast<uint8_t>(player - 1);
            const int64_t was = v.get(slot, p);
            v.set(slot, p,
                  op == Op::SET_PLAYER        ? value
                  : op == Op::INCREASE_PLAYER ? saturatingAdd(was, value)
                                              : saturatingSubtract(was, value));
            break;
        }
        case Op::COMMAND: {
            const uint8_t id = code[at];
            const uint8_t wanted = code[at + 1];
            at += 2;
            const uint8_t count = wanted < stack.top ? wanted : stack.top;
            stack.top = static_cast<uint8_t>(stack.top - count);
            if (context.commands != nullptr) {
                context.commands->run(id, stack.values + stack.top, count);
            }
            break;
        }
        default:
            if (op >= Op::ADD && op <= Op::MAX) {
                const int64_t b = stack.pop();
                const int64_t a = stack.pop();
                stack.push(binary(op, a, b));
                break;
            }
            // Only the compiler writes bytecode, so an unknown operation cannot occur.
            assert(false);
            return 0;
        }
    }
}
