// Tests on the computer the store of a game file's variables, with variables the test declares
// itself and the texts of files it writes itself.
//
//   scopes        a player and a ball variable hold a value for each player, a game and a
//                 machine variable one for all. A new ball and a new game return the values their
//                 scope sets, and a new game keeps the machine's values
//   declare       a name declared twice, a size of 0 or past a list's most and a full table are
//                 refused. The ids, slots and sizes follow the declarations
//   times         an addition to a variable is multiplied by its multiplier, a set and a
//                 subtraction are not, and an addition saturates at the range of 64 bits
//   random        draws stay inside their range, swapped ends included, and repeat from the same
//                 seed, while another seed draws others. A range wider than 32 bits reaches its
//                 whole width
//   subjects      a subject follows every change of its variable as decimal digits and shows
//                 the values of the player up after a change of player. Past the most subjects
//                 none is made
//   machine-file  the machine's variables write as a file and read back. A name of no machine
//                 variable and a value of no whole number are left out, and a broken file is
//                 reported
//
// Run: pio test -e computer, which runs in CI as well.

#include "game/rules/engine/variable-store.h"
#include <lvgl.h>
#include <stdio.h>
#include <string.h>
#include <string>
#include <unity.h>

namespace {

VariableStore store;

// Counts the notifications of a subject and keeps the last text it showed.
struct Seen {
    int count = 0;
    std::string text;
};

void observe(lv_observer_t* observer, lv_subject_t* subject) {
    Seen* seen = static_cast<Seen*>(lv_observer_get_user_data(observer));
    ++seen->count;
    seen->text = lv_subject_get_string(subject);
}

}   // namespace

void setUp() {
    static bool started = false;
    if (!started) {
        lv_init();
        started = true;
    }
    store.clear();
}

void tearDown() {}

static void testScopes() {
    const uint8_t score = store.declare("score", Scope::PLAYER, 0);
    const uint8_t lanes = store.declare("lanes", Scope::BALL, 1);
    const uint8_t mode = store.declare("mode", Scope::GAME, 5);
    const uint8_t games = store.declare("games", Scope::MACHINE, 0);
    store.startGame(7);
    const uint16_t s = store.slot(score);
    const uint16_t l = store.slot(lanes);
    const uint16_t m = store.slot(mode);
    const uint16_t g = store.slot(games);
    for (uint8_t p = 0; p < VariableStore::PLAYERS; ++p) {
        store.setPlayer(p);
        store.set(s, 100 * (p + 1));
        store.set(l, 10 + p);
        store.set(m, 50 + p);
        store.set(g, 70 + p);
    }
    for (uint8_t p = 0; p < VariableStore::PLAYERS; ++p) {
        TEST_ASSERT_EQUAL_INT64(100 * (p + 1), store.get(s, p));
        TEST_ASSERT_EQUAL_INT64(10 + p, store.get(l, p));
        TEST_ASSERT_EQUAL_INT64(53, store.get(m, p));
        TEST_ASSERT_EQUAL_INT64(73, store.get(g, p));
    }
    store.setPlayer(1);
    TEST_ASSERT_EQUAL_UINT8(1, store.player());
    TEST_ASSERT_EQUAL_INT64(200, store.get(s));
    store.startBall();
    TEST_ASSERT_EQUAL_INT64(1, store.get(l, 1));
    TEST_ASSERT_EQUAL_INT64(10, store.get(l, 0));
    TEST_ASSERT_EQUAL_INT64(200, store.get(s, 1));
    store.setPlayer(VariableStore::PLAYERS);
    TEST_ASSERT_EQUAL_UINT8(1, store.player());

    store.startGame(7);
    TEST_ASSERT_EQUAL_UINT8(0, store.player());
    for (uint8_t p = 0; p < VariableStore::PLAYERS; ++p) {
        TEST_ASSERT_EQUAL_INT64(0, store.get(s, p));
        TEST_ASSERT_EQUAL_INT64(1, store.get(l, p));
        TEST_ASSERT_EQUAL_INT64(5, store.get(m, p));
        TEST_ASSERT_EQUAL_INT64(73, store.get(g, p));
    }
    TEST_ASSERT_EQUAL_INT64(0, store.get(VariableStore::SLOTS));
    TEST_ASSERT_EQUAL_INT64(0, store.get(s, VariableStore::PLAYERS));
}

static void testDeclare() {
    TEST_ASSERT_EQUAL_UINT8(0, store.declare("a", Scope::PLAYER, 0));
    TEST_ASSERT_EQUAL_UINT8(1, store.declare("list", Scope::PLAYER, 0, 3));
    TEST_ASSERT_EQUAL_UINT8(2, store.declare("b", Scope::PLAYER, 0));
    TEST_ASSERT_EQUAL_UINT16(0, store.slot(0));
    TEST_ASSERT_EQUAL_UINT16(1, store.slot(1));
    TEST_ASSERT_EQUAL_UINT8(3, store.size(1));
    TEST_ASSERT_EQUAL_UINT16(4, store.slot(2));
    TEST_ASSERT_EQUAL_UINT8(VariableStore::NONE, store.declare("a", Scope::GAME, 0));
    TEST_ASSERT_EQUAL_UINT8(VariableStore::NONE, store.declare("c", Scope::GAME, 0, 0));
    TEST_ASSERT_EQUAL_UINT8(VariableStore::NONE,
                            store.declare("d", Scope::GAME, 0, VariableStore::LIST_MAX + 1));
    TEST_ASSERT_EQUAL_UINT8(1, store.find("list", 4));
    TEST_ASSERT_EQUAL_UINT8(1, store.find("listing", 4));
    TEST_ASSERT_EQUAL_UINT8(VariableStore::NONE, store.find("lis", 3));
    TEST_ASSERT_EQUAL_UINT8(3, store.count());

    // The machine's variables have a separate limit on slots.
    TEST_ASSERT_NOT_EQUAL(VariableStore::NONE,
                          store.declare("m1", Scope::MACHINE, 0, VariableStore::LIST_MAX));
    TEST_ASSERT_EQUAL_UINT8(VariableStore::NONE, store.declare("m2", Scope::MACHINE, 0));

    // Lists fill the slots, then the table refuses.
    static char names[VariableStore::VARIABLES][8];
    for (uint8_t i = 0; i < VariableStore::VARIABLES; ++i) {
        snprintf(names[i], sizeof names[i], "v%u", unsigned(i));
    }
    uint8_t made = store.count();
    for (uint8_t i = 0; i < VariableStore::VARIABLES; ++i) {
        if (store.declare(names[i], Scope::GAME, 0, VariableStore::LIST_MAX) ==
            VariableStore::NONE) {
            break;
        }
        ++made;
    }
    TEST_ASSERT_EQUAL_UINT8(VariableStore::SLOTS / VariableStore::LIST_MAX - 1, made - 3);
    store.clear();
    for (uint8_t i = 0; i < VariableStore::VARIABLES; ++i) {
        TEST_ASSERT_EQUAL_UINT8(i, store.declare(names[i], Scope::GAME, 0));
    }
    TEST_ASSERT_EQUAL_UINT8(VariableStore::NONE, store.declare("one-more", Scope::GAME, 0));
}

static void testTimes() {
    const uint8_t score = store.declare("score", Scope::PLAYER, 0);
    const uint8_t times = store.declare("times", Scope::PLAYER, 3);
    const uint8_t list = store.declare("list", Scope::PLAYER, 0, 2);
    TEST_ASSERT_FALSE(store.multiply(score, list));
    TEST_ASSERT_FALSE(store.multiply(score, VariableStore::NONE));
    TEST_ASSERT_TRUE(store.multiply(score, times));
    store.startGame(1);
    const uint16_t s = store.slot(score);
    store.add(s, 100);
    TEST_ASSERT_EQUAL_INT64(300, store.get(s));
    store.set(s, 50);
    TEST_ASSERT_EQUAL_INT64(50, store.get(s));
    store.add(s, -10);
    TEST_ASSERT_EQUAL_INT64(20, store.get(s));
    // A sum past 32 bits stays exact, and one past 64 bits stops at the range's end.
    store.set(store.slot(times), 1000000);
    store.add(s, 1000000);
    TEST_ASSERT_EQUAL_INT64(1000000000020LL, store.get(s));
    store.set(store.slot(times), INT64_MAX / 2);
    store.add(s, 3);
    TEST_ASSERT_EQUAL_INT64(INT64_MAX, store.get(s));
    store.set(s, INT64_MIN + 5);
    store.set(store.slot(times), 1);
    store.add(s, -10);
    TEST_ASSERT_EQUAL_INT64(INT64_MIN, store.get(s));
    store.add(store.slot(times), 4);
    TEST_ASSERT_EQUAL_INT64(5, store.get(store.slot(times)));
}

static void testRandom() {
    store.startGame(42);
    int64_t draws[64];
    bool seen[6] = {};
    for (int64_t& d : draws) {
        d = store.random(1, 6);
        TEST_ASSERT_TRUE(d >= 1 && d <= 6);
        seen[d - 1] = true;
    }
    for (bool s : seen) {
        TEST_ASSERT_TRUE(s);
    }
    store.startGame(42);
    for (int64_t d : draws) {
        TEST_ASSERT_EQUAL_INT64(d, store.random(1, 6));
    }
    store.startGame(43);
    int same = 0;
    for (int64_t d : draws) {
        same += store.random(1, 6) == d ? 1 : 0;
    }
    TEST_ASSERT_TRUE(same < 64);
    for (int i = 0; i < 32; ++i) {
        const int64_t d = store.random(10, -10);
        TEST_ASSERT_TRUE(d >= -10 && d <= 10);
    }
    TEST_ASSERT_EQUAL_INT64(7, store.random(7, 7));
    // A range wider than 32 bits draws from two words of the generator and reaches both halves.
    bool low = false;
    bool high = false;
    for (int i = 0; i < 64; ++i) {
        const int64_t d = store.random(0, 1000000000000LL);
        TEST_ASSERT_TRUE(d >= 0 && d <= 1000000000000LL);
        low = low || d < 500000000000LL;
        high = high || d >= 500000000000LL;
    }
    TEST_ASSERT_TRUE(low && high);
    bool negative = false;
    bool positive = false;
    for (int i = 0; i < 64; ++i) {
        const int64_t d = store.random(INT64_MIN, INT64_MAX);
        negative = negative || d < 0;
        positive = positive || d > 0;
    }
    TEST_ASSERT_TRUE(negative && positive);
    store.startGame(0);
    const int64_t zeroSeed = store.random(0, 1000);
    store.startGame(1);
    TEST_ASSERT_EQUAL_INT64(zeroSeed, store.random(0, 1000));
}

static void testSubjects() {
    const uint8_t score = store.declare("score", Scope::PLAYER, 0);
    const uint8_t mode = store.declare("mode", Scope::GAME, 0);
    store.startGame(1);
    const uint16_t s = store.slot(score);
    lv_subject_t* subject = store.subject(s);
    TEST_ASSERT_NOT_NULL(subject);
    TEST_ASSERT_EQUAL_PTR(subject, store.subject(s));
    Seen seen;
    lv_observer_t* observer = lv_subject_add_observer(subject, observe, &seen);
    store.set(s, 250);
    TEST_ASSERT_EQUAL_STRING("250", seen.text.c_str());
    store.add(s, 50);
    TEST_ASSERT_EQUAL_STRING("300", lv_subject_get_string(subject));
    store.setPlayer(1);
    TEST_ASSERT_EQUAL_STRING("0", seen.text.c_str());
    store.set(s, 7);
    store.setPlayer(0);
    TEST_ASSERT_EQUAL_STRING("300", seen.text.c_str());
    store.setPlayer(1);
    TEST_ASSERT_EQUAL_STRING("7", seen.text.c_str());
    // The digits hold every 64-bit number, the ends of the range included.
    store.set(s, -1500);
    TEST_ASSERT_EQUAL_STRING("-1500", seen.text.c_str());
    store.set(s, INT64_MAX);
    TEST_ASSERT_EQUAL_STRING("9223372036854775807", seen.text.c_str());
    store.set(s, INT64_MIN);
    TEST_ASSERT_EQUAL_STRING("-9223372036854775808", seen.text.c_str());

    // A game variable shows the same value for every player.
    lv_subject_t* shared = store.subject(store.slot(mode));
    store.set(store.slot(mode), 4);
    store.setPlayer(2);
    TEST_ASSERT_EQUAL_STRING("4", lv_subject_get_string(shared));
    lv_observer_remove(observer);

    TEST_ASSERT_NULL(store.subject(VariableStore::SLOTS));
    store.clear();
    static char names[VariableStore::SUBJECTS + 1][8];
    for (uint8_t i = 0; i <= VariableStore::SUBJECTS; ++i) {
        snprintf(names[i], sizeof names[i], "v%u", unsigned(i));
        store.declare(names[i], Scope::PLAYER, i);
    }
    for (uint8_t i = 0; i < VariableStore::SUBJECTS; ++i) {
        TEST_ASSERT_NOT_NULL(store.subject(i));
    }
    TEST_ASSERT_NULL(store.subject(VariableStore::SUBJECTS));
    store.clear();
}

static void testMachineFile() {
    store.declare("score", Scope::PLAYER, 0);
    const uint8_t games = store.declare("games", Scope::MACHINE, 0);
    const uint8_t best = store.declare("best", Scope::MACHINE, 0, 3);
    store.startGame(1);
    store.set(store.slot(games), 12);
    store.set(store.slot(best) + 1, -40);
    store.set(store.slot(best) + 2, INT64_MIN);
    store.set(store.slot(best), 12345678901234LL);
    char text[256];
    size_t bytes = 0;
    TEST_ASSERT_TRUE(store.writeMachine(text, sizeof text, bytes));
    const std::string written(text, bytes);
    TEST_ASSERT_TRUE(written.find("games: 12") != std::string::npos);
    TEST_ASSERT_TRUE(written.find("score") == std::string::npos);
    TEST_ASSERT_FALSE(store.writeMachine(text, 8, bytes));

    store.set(store.slot(games), 0);
    store.set(store.slot(best), 0);
    store.set(store.slot(best) + 2, 0);
    TEST_ASSERT_EQUAL(MachineRead::READ, store.readMachine(written.data(), written.size()));
    TEST_ASSERT_EQUAL_INT64(12, store.get(store.slot(games)));
    TEST_ASSERT_EQUAL_INT64(12345678901234LL, store.get(store.slot(best)));
    TEST_ASSERT_EQUAL_INT64(-40, store.get(store.slot(best) + 1));
    TEST_ASSERT_EQUAL_INT64(INT64_MIN, store.get(store.slot(best) + 2));
    store.set(store.slot(best), 0);

    const char* other = "games: 2.5\nscore: 99\nunknown: 3\nbest: [1, x, 3, 4, 5]\n";
    TEST_ASSERT_EQUAL(MachineRead::READ, store.readMachine(other, strlen(other)));
    TEST_ASSERT_EQUAL_INT64(12, store.get(store.slot(games)));
    TEST_ASSERT_EQUAL_INT64(0, store.get(store.slot(0)));
    TEST_ASSERT_EQUAL_INT64(1, store.get(store.slot(best)));
    TEST_ASSERT_EQUAL_INT64(-40, store.get(store.slot(best) + 1));
    TEST_ASSERT_EQUAL_INT64(3, store.get(store.slot(best) + 2));

    // A number past 64 bits is no whole number of the store and is left out.
    const char* wide = "games: 9223372036854775808\n";
    TEST_ASSERT_EQUAL(MachineRead::READ, store.readMachine(wide, strlen(wide)));
    TEST_ASSERT_EQUAL_INT64(12, store.get(store.slot(games)));

    const char* broken = "games: [1, 2\n";
    TEST_ASSERT_EQUAL(MachineRead::BROKEN, store.readMachine(broken, strlen(broken)));
    const char* list = "- 1\n- 2\n";
    TEST_ASSERT_EQUAL(MachineRead::BROKEN, store.readMachine(list, strlen(list)));
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(testScopes);
    RUN_TEST(testDeclare);
    RUN_TEST(testTimes);
    RUN_TEST(testRandom);
    RUN_TEST(testSubjects);
    RUN_TEST(testMachineFile);
    return UNITY_END();
}
