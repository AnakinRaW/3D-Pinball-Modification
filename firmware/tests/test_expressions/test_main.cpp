// Tests on the computer the compiler of a game file's conditions and action lines and the
// evaluator that runs its bytecode, with names, states and commands the test sets up itself.
//
//   arithmetic   the operators bind as the grammar sets, saturate at the range of 64 bits, give 0
//                for a division by 0, and the units s and ms give milliseconds
//   logic        comparisons give 1 or 0, and, or and not take 0 as false, and not binds weaker
//                than a comparison
//   names        variables, list entries, event fields, states, states that take a name, sum,
//                count, find, highest, lowest, min, max, abs and random read what they name. A
//                computed index stops at the list's ends. find gives -1 where no entry holds the
//                value
//   actions      =, += and -= change a variable, a list's entry and every entry of a list. An
//                action on a whole list runs once for each entry, where a list of the same size
//                reads that entry and entry its place. += takes the multiplier. A
//                command gets its words and its values in their order. A value in nested
//                parentheses ends at the parenthesis that closes the first one
//   players      of() reads and changes a variable of a player counted from 1, without the
//                multiplier, and a player outside the game reads 0 and changes nothing
//   word-or-value an argument that takes a word or a value gets the word's number or the value,
//                a bare number among them
//   mistakes     every mistake of a line is refused with its column and its reason
//   stack-depth  an expression that needs the whole stack runs, and one deeper is refused, as is
//                bytecode too long for its room
//   stack-guard  bytecode that takes a number from the empty stack or pushes onto the full one
//                stays inside the stack
//
// Run: pio test -e computer, which runs in CI as well.

#include "game/rules/expressions/expression.h"
#include "game/rules/engine/variable-store.h"
#include <string.h>
#include <string>
#include <unity.h>
#include <vector>

namespace {

constexpr uint16_t STATE_HOLDING = 0;   // scoop.holding
constexpr uint16_t STATE_DONE = 1;      // completed(missions)
constexpr uint8_t COMMAND_START = 7;
constexpr uint8_t COMMAND_LAMP = 8;
constexpr uint8_t COMMAND_EJECT = 9;
constexpr uint8_t COMMAND_LIGHT = 10;

VariableStore store;
uint8_t score;
uint8_t lanes;
uint8_t multiplier;
uint8_t heroes;   // a list of 4
uint8_t bonus;
uint8_t prices;   // a list of 4
uint8_t pair;     // a list of 2

void declare() {
    store.clear();
    score = store.declare("score", Scope::PLAYER, 0);
    lanes = store.declare("lanes", Scope::BALL, 0);
    multiplier = store.declare("multiplier", Scope::PLAYER, 1);
    heroes = store.declare("heroes", Scope::PLAYER, 0, 4);
    bonus = store.declare("bonus", Scope::PLAYER, 0);
    prices = store.declare("prices", Scope::PLAYER, 0, 4);
    pair = store.declare("pair", Scope::PLAYER, 0, 2);
    store.multiply(score, multiplier);
    store.startGame(1);
}

struct Names : ExpressionNames {
    bool name(const char* text, size_t length, NameRef& out) const override {
        const uint8_t v = store.find(text, length);
        if (v != VariableStore::NONE) {
            out = NameRef{NameRef::Kind::VARIABLE, store.slot(v), store.size(v)};
            return true;
        }
        const std::string s(text, length);
        if (s == "event.x") {
            out = NameRef{NameRef::Kind::FIELD, 0, 1};
            return true;
        }
        if (s == "event.y") {
            out = NameRef{NameRef::Kind::FIELD, 1, 1};
            return true;
        }
        if (s == "event.far") {
            out = NameRef{NameRef::Kind::FIELD, 9, 1};
            return true;
        }
        if (s == "scoop.holding") {
            out = NameRef{NameRef::Kind::STATE, STATE_HOLDING, 1};
            return true;
        }
        return false;
    }

    bool call(const char* function, size_t functionLength, const char* argument,
              size_t argumentLength, uint16_t& state) const override {
        if (std::string(function, functionLength) == "completed" &&
            std::string(argument, argumentLength) == "missions") {
            state = STATE_DONE;
            return true;
        }
        return false;
    }

    bool command(const char* text, size_t length, CommandSpec& out) const override {
        const std::string s(text, length);
        if (s == "start") {
            out = CommandSpec{COMMAND_START, "w"};
        } else if (s == "lamp") {
            out = CommandSpec{COMMAND_LAMP, "wwV"};
        } else if (s == "scoop.eject") {
            out = CommandSpec{COMMAND_EJECT, ""};
        } else if (s == "light") {
            out = CommandSpec{COMMAND_LIGHT, "wC"};
        } else {
            return false;
        }
        return true;
    }

    bool word(uint8_t command, uint8_t position, const char* text, size_t length,
              int32_t& out) const override {
        const std::string s(text, length);
        if (command == COMMAND_START && s == "jackpot") {
            out = 3;
            return true;
        }
        const bool lights = command == COMMAND_LAMP || command == COMMAND_LIGHT;
        if (lights && position == 0 && s == "top-lane-4") {
            out = 12;
            return true;
        }
        if (lights && position == 1 && s == "red") {
            out = 2;
            return true;
        }
        return false;
    }
};

struct States : StateReader {
    int64_t values[2] = {1, 5};
    int64_t state(uint16_t index) const override { return index < 2 ? values[index] : 0; }
};

struct Commands : CommandRunner {
    std::vector<std::vector<int64_t>> runs;
    std::vector<uint8_t> ids;
    void run(uint8_t command, const int64_t* arguments, uint8_t count) override {
        ids.push_back(command);
        runs.emplace_back(arguments, arguments + count);
    }
};

Names names;
States states;
Commands commands;
int32_t fields[2] = {120, -40};

ExpressionContext context() {
    return ExpressionContext{store, fields, 2, &states, &commands};
}

// Compiles and runs an expression, failing the test where it does not compile.
int64_t eval(const char* text) {
    uint8_t code[256];
    const CompileResult r = compileExpression(text, strlen(text), names, code, sizeof code);
    if (!r.ok) {
        TEST_FAIL_MESSAGE((std::string(text) + ": " + r.error).c_str());
    }
    ExpressionContext c = context();
    return runExpression(code, c);
}

// Compiles and runs an action line.
void act(const char* text) {
    uint8_t code[256];
    const CompileResult r = compileAction(text, strlen(text), names, code, sizeof code);
    if (!r.ok) {
        TEST_FAIL_MESSAGE((std::string(text) + ": " + r.error).c_str());
    }
    ExpressionContext c = context();
    TEST_ASSERT_EQUAL_INT64(0, runExpression(code, c));
}

// Checks that an expression is refused at a column for a reason.
void refusedAt(const char* text, uint16_t column, const char* reason, bool action = false) {
    uint8_t code[256];
    const CompileResult r = action
                                ? compileAction(text, strlen(text), names, code, sizeof code)
                                : compileExpression(text, strlen(text), names, code, sizeof code);
    TEST_ASSERT_FALSE_MESSAGE(r.ok, text);
    TEST_ASSERT_NOT_NULL(r.error);
    TEST_ASSERT_EQUAL_UINT16_MESSAGE(column, r.column, text);
    TEST_ASSERT_EQUAL_STRING_MESSAGE(reason, r.error, text);
}

}   // namespace

void setUp() {
    declare();
    commands.runs.clear();
    commands.ids.clear();
}

void tearDown() {}

static void testArithmetic() {
    TEST_ASSERT_EQUAL_INT64(14, eval("2 + 3 * 4"));
    TEST_ASSERT_EQUAL_INT64(20, eval("(2 + 3) * 4"));
    TEST_ASSERT_EQUAL_INT64(1, eval("7 - 3 - 3"));
    TEST_ASSERT_EQUAL_INT64(2, eval("20 / 5 / 2"));
    TEST_ASSERT_EQUAL_INT64(-6, eval("-2 * 3"));
    TEST_ASSERT_EQUAL_INT64(5, eval("2 - -3"));
    TEST_ASSERT_EQUAL_INT64(2, eval("17 % 5"));
    TEST_ASSERT_EQUAL_INT64(-3, eval("-7 / 2"));
    TEST_ASSERT_EQUAL_INT64(0, eval("7 / 0"));
    TEST_ASSERT_EQUAL_INT64(0, eval("7 % 0"));
    // Numbers past 32 bits compute exactly, and every operation stops at the range of 64 bits.
    TEST_ASSERT_EQUAL_INT64(2147483648LL, eval("2147483647 + 1"));
    TEST_ASSERT_EQUAL_INT64(10000000000LL, eval("100000 * 100000"));
    TEST_ASSERT_EQUAL_INT64(INT64_MAX, eval("9223372036854775807 + 1"));
    TEST_ASSERT_EQUAL_INT64(INT64_MIN, eval("-9223372036854775807 - 2"));
    TEST_ASSERT_EQUAL_INT64(INT64_MAX, eval("4000000000 * 4000000000"));
    TEST_ASSERT_EQUAL_INT64(INT64_MIN, eval("-4000000000 * 4000000000"));
    TEST_ASSERT_EQUAL_INT64(INT64_MAX, eval("(-9223372036854775807 - 1) / -1"));
    TEST_ASSERT_EQUAL_INT64(0, eval("(-9223372036854775807 - 1) % -1"));
    TEST_ASSERT_EQUAL_INT64(INT64_MAX, eval("-(-9223372036854775807 - 1)"));
    TEST_ASSERT_EQUAL_INT64(INT64_MAX, eval("abs(-9223372036854775807 - 1)"));
    TEST_ASSERT_EQUAL_INT64(2000, eval("2s"));
    TEST_ASSERT_EQUAL_INT64(1500, eval("1500ms"));
    TEST_ASSERT_EQUAL_INT64(2500, eval("2s + 500ms"));
    TEST_ASSERT_EQUAL_INT64(120000, eval("2min"));
}

static void testLogic() {
    TEST_ASSERT_EQUAL_INT64(1, eval("3 == 3"));
    TEST_ASSERT_EQUAL_INT64(0, eval("3 != 3"));
    TEST_ASSERT_EQUAL_INT64(1, eval("2 < 3 and 3 <= 3 and 4 > 3 and 3 >= 3"));
    TEST_ASSERT_EQUAL_INT64(1, eval("0 or 5"));
    TEST_ASSERT_EQUAL_INT64(0, eval("0 and 5"));
    TEST_ASSERT_EQUAL_INT64(1, eval("not 0"));
    TEST_ASSERT_EQUAL_INT64(0, eval("not 7"));
    // not binds weaker than a comparison and stronger than and.
    TEST_ASSERT_EQUAL_INT64(0, eval("not 1 == 1"));
    TEST_ASSERT_EQUAL_INT64(1, eval("not 1 == 2"));
    TEST_ASSERT_EQUAL_INT64(0, eval("not 1 and 1"));
    TEST_ASSERT_EQUAL_INT64(1, eval("1 or 0 and 0"));
    TEST_ASSERT_EQUAL_INT64(1, eval("1 + 1 == 2"));
}

static void testNames() {
    store.set(store.slot(lanes), 3);
    TEST_ASSERT_EQUAL_INT64(1, eval("lanes == 3"));
    for (uint8_t i = 0; i < 4; ++i) {
        store.set(uint16_t(store.slot(heroes) + i), (i + 1) * 10);
    }
    store.set(store.slot(heroes) + 1, 0);
    TEST_ASSERT_EQUAL_INT64(30, eval("heroes[2]"));
    TEST_ASSERT_EQUAL_INT64(10, eval("heroes[lanes - 3]"));
    TEST_ASSERT_EQUAL_INT64(10, eval("heroes[lanes - 10]"));
    TEST_ASSERT_EQUAL_INT64(40, eval("heroes[lanes * 9]"));
    TEST_ASSERT_EQUAL_INT64(80, eval("sum(heroes)"));
    TEST_ASSERT_EQUAL_INT64(3, eval("count(heroes)"));
    // find gives the index of the first entry that holds a value, or -1 where none does.
    TEST_ASSERT_EQUAL_INT64(1, eval("find(heroes, 0)"));
    TEST_ASSERT_EQUAL_INT64(2, eval("find(heroes, lanes * 10)"));
    TEST_ASSERT_EQUAL_INT64(-1, eval("find(heroes, 99)"));
    TEST_ASSERT_EQUAL_INT64(40, eval("highest(heroes)"));
    TEST_ASSERT_EQUAL_INT64(0, eval("lowest(heroes)"));
    TEST_ASSERT_EQUAL_INT64(1, eval("find(heroes, 0) + 1 == 2"));
    TEST_ASSERT_EQUAL_INT64(120, eval("event.x"));
    TEST_ASSERT_EQUAL_INT64(-40, eval("event.y"));
    TEST_ASSERT_EQUAL_INT64(0, eval("event.far"));
    TEST_ASSERT_EQUAL_INT64(1, eval("scoop.holding"));
    TEST_ASSERT_EQUAL_INT64(5, eval("completed(missions)"));
    TEST_ASSERT_EQUAL_INT64(1, eval("completed( missions ) >= 5 and not lanes < 3"));
    TEST_ASSERT_EQUAL_INT64(2, eval("min(lanes, 2)"));
    TEST_ASSERT_EQUAL_INT64(3, eval("max(lanes, 2)"));
    TEST_ASSERT_EQUAL_INT64(40, eval("abs(event.y)"));
    TEST_ASSERT_EQUAL_INT64(7, eval("max(min(10, 7), (2 + 1) * 2)"));
    // Draws stay inside their range and repeat from the same seed.
    std::vector<int64_t> first;
    for (int i = 0; i < 50; ++i) {
        const int64_t d = eval("random(1, 6)");
        TEST_ASSERT_TRUE(d >= 1 && d <= 6);
        first.push_back(d);
    }
    store.startGame(1);
    for (int i = 0; i < 50; ++i) {
        TEST_ASSERT_EQUAL_INT64(first[i], eval("random(1, 6)"));
    }
}

static void testActions() {
    act("score += 100");
    TEST_ASSERT_EQUAL_INT64(100, store.get(store.slot(score)));
    act("multiplier = 3");
    act("score += 100");
    TEST_ASSERT_EQUAL_INT64(400, store.get(store.slot(score)));
    act("score -= 50");
    TEST_ASSERT_EQUAL_INT64(350, store.get(store.slot(score)));
    act("score = score * 2");
    TEST_ASSERT_EQUAL_INT64(700, store.get(store.slot(score)));
    act("lanes = 2");
    act("heroes[lanes] = 9");
    act("heroes[ 1 ] += 4");
    act("heroes[1] -= 1");
    act("heroes[99 * lanes] = 5");
    TEST_ASSERT_EQUAL_INT64(9, store.get(store.slot(heroes) + 2));
    TEST_ASSERT_EQUAL_INT64(3, store.get(store.slot(heroes) + 1));
    TEST_ASSERT_EQUAL_INT64(5, store.get(store.slot(heroes) + 3));
    act("bonus += event.x / 2");
    TEST_ASSERT_EQUAL_INT64(60, store.get(store.slot(bonus)));
    // A list without an index changes every entry.
    act("heroes = 2");
    act("heroes -= 1");
    TEST_ASSERT_EQUAL_INT64(1, store.get(store.slot(heroes)));
    TEST_ASSERT_EQUAL_INT64(1, store.get(store.slot(heroes) + 3));
    act("heroes += 1");
    TEST_ASSERT_EQUAL_INT64(2, store.get(store.slot(heroes) + 2));
    // The action runs once for each entry, where a list of the same size reads the entry at the
    // same place and entry gives the place.
    for (uint8_t i = 0; i < 4; ++i) {
        store.set(uint16_t(store.slot(prices) + i), i + 5);
    }
    act("heroes = prices * 2");
    TEST_ASSERT_EQUAL_INT64(10, store.get(store.slot(heroes)));
    TEST_ASSERT_EQUAL_INT64(16, store.get(store.slot(heroes) + 3));
    act("heroes = entry * 100 + prices[entry]");
    TEST_ASSERT_EQUAL_INT64(5, store.get(store.slot(heroes)));
    TEST_ASSERT_EQUAL_INT64(207, store.get(store.slot(heroes) + 2));
    act("heroes = random(0, 1000000)");
    TEST_ASSERT_NOT_EQUAL(store.get(store.slot(heroes)), store.get(store.slot(heroes) + 1));

    act("start jackpot");
    act("lamp top-lane-4 red");
    act("lamp top-lane-4 red (lanes + 1)");
    act("lamp top-lane-4 red 2s");
    act("  scoop.eject  ");
    TEST_ASSERT_EQUAL_size_t(5, commands.runs.size());
    TEST_ASSERT_EQUAL_UINT8(COMMAND_START, commands.ids[0]);
    TEST_ASSERT_EQUAL_size_t(1, commands.runs[0].size());
    TEST_ASSERT_EQUAL_INT64(3, commands.runs[0][0]);
    TEST_ASSERT_EQUAL_size_t(2, commands.runs[1].size());
    TEST_ASSERT_EQUAL_INT64(12, commands.runs[1][0]);
    TEST_ASSERT_EQUAL_INT64(2, commands.runs[1][1]);
    TEST_ASSERT_EQUAL_size_t(3, commands.runs[2].size());
    TEST_ASSERT_EQUAL_INT64(3, commands.runs[2][2]);
    TEST_ASSERT_EQUAL_INT64(2000, commands.runs[3][2]);
    TEST_ASSERT_EQUAL_UINT8(COMMAND_EJECT, commands.ids[4]);
    TEST_ASSERT_EQUAL_size_t(0, commands.runs[4].size());

    // A value in nested parentheses ends at the parenthesis that closes the first one.
    act("lamp top-lane-4 red ((lanes + 1) * 2)");
    TEST_ASSERT_EQUAL_size_t(3, commands.runs[5].size());
    TEST_ASSERT_EQUAL_INT64(6, commands.runs[5][2]);
}

static void testPlayers() {
    store.startGame(1);
    act("multiplier = 3");
    act("of(score, 2) = 7");
    TEST_ASSERT_EQUAL_INT64(7, store.get(store.slot(score), 1));
    TEST_ASSERT_EQUAL_INT64(0, store.get(store.slot(score)));
    TEST_ASSERT_EQUAL_INT64(7, eval("of(score, 2)"));
    TEST_ASSERT_EQUAL_INT64(8, eval("of(score, 1 + 1) + 1"));
    act("of( score , 2 ) += 3");
    TEST_ASSERT_EQUAL_INT64(10, store.get(store.slot(score), 1));
    act("of(score, 2) -= 4");
    TEST_ASSERT_EQUAL_INT64(6, store.get(store.slot(score), 1));
    act("of(score, lanes + 1) = 5");
    TEST_ASSERT_EQUAL_INT64(5, store.get(store.slot(score)));
    TEST_ASSERT_EQUAL_INT64(0, eval("of(score, 9)"));
    TEST_ASSERT_EQUAL_INT64(0, eval("of(score, 0)"));
    act("of(score, 0) = 9");
    act("of(score, 5) = 9");
    TEST_ASSERT_EQUAL_INT64(5, store.get(store.slot(score)));
}

static void testWordOrValue() {
    act("light top-lane-4 red");
    act("light top-lane-4 (lanes + 4)");
    act("light top-lane-4");
    act("light top-lane-4 3");
    TEST_ASSERT_EQUAL_size_t(4, commands.runs.size());
    TEST_ASSERT_EQUAL_UINT8(COMMAND_LIGHT, commands.ids[0]);
    TEST_ASSERT_EQUAL_INT64(2, commands.runs[0][1]);
    TEST_ASSERT_EQUAL_INT64(4, commands.runs[1][1]);
    TEST_ASSERT_EQUAL_size_t(1, commands.runs[2].size());
    // A bare number is a value.
    TEST_ASSERT_EQUAL_INT64(3, commands.runs[3][1]);
}

static void testMistakes() {
    refusedAt("lanes == ", 10, "value expected");
    refusedAt("", 1, "value expected");
    refusedAt("ramps == 3", 1, "name unknown");
    refusedAt("lanes = 3", 7, "== compares, = assigns only in an action");
    refusedAt("(lanes + 1", 11, ") expected");
    refusedAt("lanes + 1)", 10, "nothing open here");
    refusedAt("lanes 3", 7, "operator expected");
    refusedAt("3 lanes", 3, "operator expected");
    refusedAt("2h", 1, "unit unknown, ms, s or min");
    refusedAt("9223372036854775808", 1, "number too large");
    refusedAt("9223372036854776s", 1, "number too large");
    refusedAt("heroes", 1, "a list needs an index");
    refusedAt("heroes[4]", 8, "index outside the list");
    refusedAt("heroes[-1]", 8, "index outside the list");
    refusedAt("lanes[1]", 1, "no list, so no index");
    refusedAt("heroes[1", 9, "] expected");
    refusedAt("min(1)", 6, ", expected");
    refusedAt("abs(1, 2)", 6, ") expected");
    refusedAt("sum(3)", 5, "name expected");
    refusedAt("sum(ramps)", 5, "variable unknown");
    refusedAt("find(heroes)", 12, ", expected");
    refusedAt("find(3, 1)", 6, "name expected");
    refusedAt("find(ramps, 1)", 6, "variable unknown");
    refusedAt("finished(missions)", 1, "function unknown");
    refusedAt("1 # 2", 3, "character unknown");
    refusedAt("1 not 2", 3, "operator expected");
    refusedAt("* 2", 1, "value expected");
    refusedAt("1, 2", 2, "nothing open here");
    refusedAt("(1]", 3, ") expected");

    refusedAt("", 1, "action empty", true);
    refusedAt("ramps += 1", 1, "name unknown", true);
    refusedAt("scoop.holding = 1", 1, "only a variable takes a value", true);
    refusedAt("heroes[9] = 1", 8, "index outside the list", true);
    refusedAt("heroes = pair", 10, "a list of another size needs an index", true);
    refusedAt("score = entry", 9, "name unknown", true);
    refusedAt("highest(lanes)", 9, "no list");
    refusedAt("heroes[1 = 1", 10, "] expected", true);
    refusedAt("score += ", 10, "value expected", true);
    refusedAt("launch jackpot", 1, "command unknown", true);
    refusedAt("start wizard", 7, "word unknown to the command", true);
    refusedAt("start", 6, "argument missing", true);
    refusedAt("start jackpot jackpot", 15, "too many arguments", true);
    refusedAt("lamp top-lane-4 red (1 +", 25, "value expected", true);
    refusedAt("scoop.eject now", 13, "too many arguments", true);
    refusedAt("lamp top-lane-4 red lanes+1", 21, "a value with an operator stands in parentheses",
              true);
    refusedAt("start (1)", 7, "a word expected", true);
    refusedAt("lamp top-lane-4 red ((1)) 5", 27, "too many arguments", true);
    refusedAt("light top-lane-4 lanes", 18, "word unknown to the command", true);
    refusedAt("of(heroes, 1)", 4, "of takes a number, no list");
    refusedAt("of(ramps, 1)", 4, "variable unknown");
    refusedAt("of(scoop.holding, 1)", 4, "variable unknown");
    refusedAt("of(score)", 9, ", expected");
    refusedAt("of(heroes, 1) = 2", 4, "of takes a number, no list", true);
    refusedAt("of(score, 1) =", 15, "value expected", true);
}

static void testStackDepth() {
    // Each opening parenthesis puts one more number on the stack before its sum can close.
    std::string deep = "1";
    for (int i = 1; i < EXPRESSION_STACK_DEPTH; ++i) {
        deep = "1 + (" + deep + ")";
    }
    TEST_ASSERT_EQUAL_INT64(EXPRESSION_STACK_DEPTH, eval(deep.c_str()));
    const std::string deeper = "1 + (" + deep + ")";
    uint8_t code[256];
    CompileResult r = compileExpression(deeper.c_str(), deeper.size(), names, code, sizeof code);
    TEST_ASSERT_FALSE(r.ok);

    // More parentheses open at once than the parser's stack holds.
    std::string nested;
    for (int i = 0; i < EXPRESSION_PARSE_DEPTH; ++i) {
        nested += "(";
    }
    nested += "1";
    for (int i = 0; i < EXPRESSION_PARSE_DEPTH; ++i) {
        nested += ")";
    }
    r = compileExpression(nested.c_str(), nested.size(), names, code, sizeof code);
    TEST_ASSERT_FALSE(r.ok);

    // A constant takes nine bytes and the end one, so ten bytes hold "7" and nine do not.
    r = compileExpression("7", 1, names, code, 10);
    TEST_ASSERT_TRUE(r.ok);
    TEST_ASSERT_EQUAL_UINT16(10, r.bytes);
    r = compileExpression("7", 1, names, code, 9);
    TEST_ASSERT_FALSE(r.ok);
}

static void testStackGuard() {
    // The compiler writes a constant as its operation and eight bytes, then the next operation.
    constexpr size_t CONSTANT_BYTES = 9;
    uint8_t code[128];
    ExpressionContext c = context();

    // Without its first constant, "5 - 2" subtracts 2 from an empty stack, which gives 0.
    CompileResult r = compileExpression("5 - 2", 5, names, code, sizeof code);
    TEST_ASSERT_TRUE(r.ok);
    TEST_ASSERT_EQUAL_INT64(-2, runExpression(code + CONSTANT_BYTES, c));

    // The end of an empty stack gives 0.
    r = compileExpression("7", 1, names, code, sizeof code);
    TEST_ASSERT_TRUE(r.ok);
    TEST_ASSERT_EQUAL_INT64(0, runExpression(code + CONSTANT_BYTES, c));

    // One constant more than the stack holds: the last push is dropped, and the end gives the
    // number on top of the full stack.
    std::vector<uint8_t> pushes;
    for (int i = 1; i <= EXPRESSION_STACK_DEPTH + 1; ++i) {
        const std::string text = std::to_string(i);
        r = compileExpression(text.c_str(), text.size(), names, code, sizeof code);
        TEST_ASSERT_TRUE(r.ok);
        TEST_ASSERT_EQUAL_UINT16(CONSTANT_BYTES + 1, r.bytes);
        pushes.insert(pushes.end(), code, code + CONSTANT_BYTES);
    }
    pushes.push_back(code[CONSTANT_BYTES]);
    TEST_ASSERT_EQUAL_INT64(EXPRESSION_STACK_DEPTH, runExpression(pushes.data(), c));
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(testArithmetic);
    RUN_TEST(testLogic);
    RUN_TEST(testNames);
    RUN_TEST(testActions);
    RUN_TEST(testPlayers);
    RUN_TEST(testWordOrValue);
    RUN_TEST(testMistakes);
    RUN_TEST(testStackDepth);
    RUN_TEST(testStackGuard);
    return UNITY_END();
}
