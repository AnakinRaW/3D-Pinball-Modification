// Tests on the computer whether the command input hands each line from the computer to the part
// registered for its first word, the bytes behind a line to the part that waits for them, and
// answers a line no part takes. The port is a fake in memory.
//
//   route     each line reaches the part of its prefix whole, without its line ends, one line a
//             pass
//   unknown   a line no prefix starts is answered with its first word and FAIL, an empty line is
//             skipped
//   too-long  a line past LINE_BYTES reaches no part and is answered, and the next line arrives
//             whole
//   bytes     the bytes a part waits for reach it unsplit, line breaks included, however they
//             arrive, at most PASS_BYTES a pass, and the line behind them is a line again
//   hold      a line for a part that is not ready waits with every byte behind it
//   no-room   an answer without room waits, no byte is read meanwhile, and it leaves once
//   table     a prefix that is empty, overlaps another or finds the table full is refused
//
// Run: pio test -e computer, which runs in CI as well.

#include "io/command-input.h"
#include <algorithm>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <unity.h>
#include <vector>

constexpr uint32_t PASSES = 64;   // more passes than any step of a test needs
constexpr char DATA[] = "CARD DATA ";

// The computer's side: the bytes it sent that the input has not taken yet, and the answers.
struct FakePort : io::CommandPort {
    std::string sent;
    size_t taken = 0;
    size_t perRead = 1u << 20;   // the most bytes one read() hands over
    bool room = true;            // whether an answer finds room
    std::string received;

    size_t read(uint8_t* to, size_t n) override {
        const size_t k = std::min({n, sent.size() - taken, perRead});
        sent.copy(reinterpret_cast<char*>(to), k, taken);
        taken += k;
        return k;
    }

    bool answer(const uint8_t* head, size_t headBytes, const uint8_t* body,
                size_t bodyBytes) override {
        if (!room) {
            return false;
        }
        received.append(reinterpret_cast<const char*>(head), headBytes);
        if (bodyBytes > 0) {
            received.append(reinterpret_cast<const char*>(body), bodyBytes);
        }
        return true;
    }
};

// A part that keeps its lines. After "CARD DATA <n>" it waits for n bytes.
struct FakeHandler : io::CommandHandler {
    std::vector<std::string> lines;
    std::string bytes;
    bool isReady = true;
    size_t wanted = 0;

    void command(const char* line) override {
        lines.emplace_back(line);
        if (strncmp(line, DATA, sizeof DATA - 1) == 0) {
            wanted = size_t(strtoul(line + sizeof DATA - 1, nullptr, 10));
        }
    }

    bool ready() const override { return isReady; }

    size_t bytesWanted() const override { return wanted; }

    void takeBytes(const uint8_t* b, size_t n) override {
        TEST_ASSERT_TRUE(n <= wanted);
        bytes.append(reinterpret_cast<const char*>(b), n);
        wanted -= n;
    }

    // Gets the lines since the last call, joined by a |.
    std::string taken() {
        std::string joined;
        for (const std::string& line : lines) {
            joined += (joined.empty() ? "" : "|") + line;
        }
        lines.clear();
        return joined;
    }
};

// The input with a card part and an IR part on a fake port.
struct Rig {
    FakePort port;
    io::CommandInput input{port};
    FakeHandler card;
    FakeHandler ir;

    Rig() {
        TEST_ASSERT_TRUE(input.add("CARD ", card));
        TEST_ASSERT_TRUE(input.add("IR ", ir));
    }

    // Sends bytes and runs the input until it has nothing left to do.
    void send(const std::string& sent) {
        port.sent += sent;
        for (uint32_t i = 0; i < PASSES; ++i) {
            input.update();
        }
    }

    // Gets the answers since the last call.
    std::string answers() {
        std::string all;
        all.swap(port.received);
        return all;
    }
};

void setUp() {}
void tearDown() {}

static void testRoute() {
    Rig rig;
    rig.port.sent = "CARD A\r\nIR B\nCARD C 1 2\n";
    rig.input.update();
    // A pass takes one line.
    TEST_ASSERT_EQUAL_STRING("CARD A", rig.card.taken().c_str());
    TEST_ASSERT_EQUAL_STRING("", rig.ir.taken().c_str());
    rig.send("");
    TEST_ASSERT_EQUAL_STRING("CARD C 1 2", rig.card.taken().c_str());
    TEST_ASSERT_EQUAL_STRING("IR B", rig.ir.taken().c_str());
    TEST_ASSERT_EQUAL_STRING("", rig.answers().c_str());
}

static void testUnknown() {
    Rig rig;
    rig.send("XY 1 2\n");
    TEST_ASSERT_EQUAL_STRING("XY FAIL unknown command\n", rig.answers().c_str());
    // A word that only starts like a prefix belongs to no part.
    rig.send("CARD\nIRX 1\n");
    TEST_ASSERT_EQUAL_STRING("CARD FAIL unknown command\nIRX FAIL unknown command\n",
                             rig.answers().c_str());
    rig.send("\n\r\n");
    TEST_ASSERT_EQUAL_STRING("", rig.answers().c_str());
    // The answer repeats WORD_BYTES of a long first word.
    rig.send(std::string(40, 'w') + "\n");
    TEST_ASSERT_EQUAL_STRING(
        (std::string(io::CommandInput::WORD_BYTES, 'w') + " FAIL unknown command\n").c_str(),
        rig.answers().c_str());
    TEST_ASSERT_EQUAL_STRING("", rig.card.taken().c_str());
    TEST_ASSERT_EQUAL_STRING("", rig.ir.taken().c_str());
}

static void testTooLong() {
    Rig rig;
    const std::string longest = "CARD " + std::string(io::CommandInput::LINE_BYTES - 6, 'x');
    rig.send(longest + "\n");
    TEST_ASSERT_TRUE(rig.card.taken() == longest);
    rig.send(longest + "x\nCARD B\n");
    TEST_ASSERT_EQUAL_STRING("CARD FAIL the line is longer than 159 bytes\n",
                             rig.answers().c_str());
    TEST_ASSERT_EQUAL_STRING("CARD B", rig.card.taken().c_str());
}

static void testBytes() {
    Rig rig;
    rig.send("CARD DATA 7\nab\ncd\nxCARD B\nIR C\n");
    TEST_ASSERT_EQUAL_STRING("CARD DATA 7|CARD B", rig.card.taken().c_str());
    TEST_ASSERT_EQUAL_STRING("ab\ncd\nx", rig.card.bytes.c_str());
    TEST_ASSERT_EQUAL_STRING("IR C", rig.ir.taken().c_str());
    // Bytes that arrive one at a time, and bytes that arrive over several passes.
    rig.card.bytes.clear();
    rig.port.perRead = 1;
    rig.send("CARD DATA 600\n" + std::string(300, 'a'));
    TEST_ASSERT_EQUAL_UINT32(300, rig.card.bytes.size());
    TEST_ASSERT_EQUAL_UINT32(300, rig.card.wanted);
    rig.send(std::string(300, 'b') + "IR D\n");
    TEST_ASSERT_TRUE(rig.card.bytes == std::string(300, 'a') + std::string(300, 'b'));
    TEST_ASSERT_EQUAL_STRING("IR D", rig.ir.taken().c_str());
    TEST_ASSERT_EQUAL_STRING("", rig.answers().c_str());
    // A pass passes PASS_BYTES at most, however many bytes wait.
    const size_t many = 2 * io::CommandInput::PASS_BYTES + 5;
    rig.card.bytes.clear();
    rig.port.perRead = 1u << 20;
    rig.port.sent += "CARD DATA " + std::to_string(many) + "\n" + std::string(many, 'c');
    rig.input.update();
    TEST_ASSERT_EQUAL_UINT32(io::CommandInput::PASS_BYTES, rig.card.bytes.size());
    rig.input.update();
    TEST_ASSERT_EQUAL_UINT32(2 * io::CommandInput::PASS_BYTES, rig.card.bytes.size());
    rig.send("");
    TEST_ASSERT_TRUE(rig.card.bytes == std::string(many, 'c'));
}

static void testHold() {
    Rig rig;
    rig.card.isReady = false;
    rig.send("CARD A\nIR B\n");
    TEST_ASSERT_EQUAL_STRING("", rig.card.taken().c_str());
    TEST_ASSERT_EQUAL_STRING("", rig.ir.taken().c_str());
    TEST_ASSERT_EQUAL_UINT32(7, rig.port.taken);
    rig.card.isReady = true;
    rig.send("");
    TEST_ASSERT_EQUAL_STRING("CARD A", rig.card.taken().c_str());
    TEST_ASSERT_EQUAL_STRING("IR B", rig.ir.taken().c_str());
}

static void testNoRoom() {
    Rig rig;
    rig.port.room = false;
    rig.send("XY\nCARD A\n");
    TEST_ASSERT_EQUAL_STRING("", rig.answers().c_str());
    TEST_ASSERT_EQUAL_STRING("", rig.card.taken().c_str());
    TEST_ASSERT_EQUAL_UINT32(3, rig.port.taken);
    rig.port.room = true;
    rig.send("");
    TEST_ASSERT_EQUAL_STRING("XY FAIL unknown command\n", rig.answers().c_str());
    TEST_ASSERT_EQUAL_STRING("CARD A", rig.card.taken().c_str());
}

static void testTable() {
    FakePort port;
    io::CommandInput input(port);
    FakeHandler parts[io::CommandInput::HANDLERS + 1];
    TEST_ASSERT_FALSE(input.add("", parts[0]));
    TEST_ASSERT_FALSE(input.add(nullptr, parts[0]));
    TEST_ASSERT_TRUE(input.add("CARD ", parts[0]));
    TEST_ASSERT_FALSE(input.add("CARD ", parts[1]));
    TEST_ASSERT_FALSE(input.add("CA", parts[1]));
    TEST_ASSERT_FALSE(input.add("CARD X ", parts[1]));
    TEST_ASSERT_TRUE(input.add("IR ", parts[1]));
    // The table fills up to HANDLERS, B on the fourth place, and C finds it full.
    const char* further[] = {"A ", "B ", "D ", "E ", "F ", "G "};
    static_assert(io::CommandInput::HANDLERS >= 4, "B takes the fourth place");
    static_assert(io::CommandInput::HANDLERS - 2 <= sizeof further / sizeof further[0],
                  "a prefix for every further place");
    for (size_t i = 2; i < io::CommandInput::HANDLERS; ++i) {
        TEST_ASSERT_TRUE(input.add(further[i - 2], parts[i]));
    }
    TEST_ASSERT_FALSE(input.add("C ", parts[io::CommandInput::HANDLERS]));
    port.sent = "CARD 1\nIR 2\nB 3\nC 4\n";
    for (uint32_t i = 0; i < PASSES; ++i) {
        input.update();
    }
    TEST_ASSERT_EQUAL_STRING("CARD 1", parts[0].taken().c_str());
    TEST_ASSERT_EQUAL_STRING("IR 2", parts[1].taken().c_str());
    TEST_ASSERT_EQUAL_STRING("B 3", parts[3].taken().c_str());
    TEST_ASSERT_EQUAL_STRING("", parts[io::CommandInput::HANDLERS].taken().c_str());
    TEST_ASSERT_EQUAL_STRING("C FAIL unknown command\n", port.received.c_str());
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(testRoute);
    RUN_TEST(testUnknown);
    RUN_TEST(testTooLong);
    RUN_TEST(testBytes);
    RUN_TEST(testHold);
    RUN_TEST(testNoRoom);
    RUN_TEST(testTable);
    return UNITY_END();
}
