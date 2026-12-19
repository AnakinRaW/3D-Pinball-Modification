// Tests on the computer whether a game's list of high scores places the scores of a game's players
// and whether the known names offer each player the right names, and that both survive the trip
// through their YAML files.
//
//   places        scores above 0 take their places, an equal score stands below the earlier one,
//                 and a later player's score pushes an earlier one down or off the list
//   name          a fresh entry takes a name, an earlier entry and a text that is no name do not
//   list-file     the list reads back what it wrote, sorted, skipped names included, and a broken
//                 or foreign file leaves it empty
//   choices       a player sees the name entered last first and lit, then the names entered most
//                 often, six at most
//   full          a new name replaces the name entered least often that is no player's last
//   names-file    the known names read back what they wrote, and a broken file leaves none
//   champions     the best value of a game takes a category's record where it beats it, and the
//                 player who took it names it
//   champions-file the list reads back its champions, and leaves out a broken champion
//   times         a list of times keeps the shortest first, an equal time below the earlier one,
//                 no player without a time and no champions
//   times-file    a list of times reads back under its key, and reads empty in the other order
//   old-file      a file of one list is the list of the first setup, which a write moves under
//                 its key
//   stale-keys    a write keeps the lists under the keys the game keeps and drops the others
//   setting-key   a key with a setting's value reads back, and a list of one key makes a file of
//                 one list again
//   full-file     every list a game keeps, each full, fits the room the pages give the file
//   lists-in      a file names its lists in order with their kind, leaves out a key the game no
//                 longer keeps and stops at the room, a file of one list names the first setup's,
//                 and a broken file names none
//
// Run: pio test -e computer, which runs in CI as well.

#include "host/high-scores.h"
#include "host/post-game-pages.h"
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <string>
#include <unity.h>

constexpr size_t TEXT_BYTES = 1024;   // room for either file's text

/// The keys of a game that keeps a list under each key it names, the first setup's first.
class Keys final : public ScoreKeys {
public:
    template <size_t N> explicit Keys(const char* const (&kept)[N]) : kept(kept), count(N) {}

    bool keeps(const char* key) const override {
        for (size_t i = 0; i < count; ++i) {
            if (strcmp(kept[i], key) == 0) {
                return true;
            }
        }
        return false;
    }

    const char* first() const override { return kept[0]; }

private:
    const char* const* kept;
    size_t count;
};

constexpr const char* SHARED_KEYS[] = {""};
const Keys shared(SHARED_KEYS);
// A game whose option challenge splits the lists. Its standard game keeps none.
constexpr const char* CHALLENGE_KEYS[] = {"challenge.easy", "challenge.hard"};
const Keys challenge(CHALLENGE_KEYS);

void setUp() {}
void tearDown() {}

static void testPlaces() {
    HighScoreList list;
    const int64_t first[] = {500, 0, 300};
    uint8_t places[HighScoreList::PLAYERS] = {};
    list.enter(first, 3, places);
    TEST_ASSERT_EQUAL_UINT8(1, places[0]);
    TEST_ASSERT_EQUAL_UINT8(0, places[1]);
    TEST_ASSERT_EQUAL_UINT8(2, places[2]);
    TEST_ASSERT_EQUAL_UINT8(2, list.count());
    TEST_ASSERT_EQUAL_STRING(HighScoreList::SKIPPED, list.entry(0).name);
    TEST_ASSERT_TRUE(list.entry(0).fresh);
    // An equal score stands below the earlier one, which loses its mark.
    const int64_t second[] = {300, -5, 900, 100};
    list.enter(second, 4, places);
    TEST_ASSERT_EQUAL_UINT8(4, places[0]);
    TEST_ASSERT_EQUAL_UINT8(0, places[1]);
    TEST_ASSERT_EQUAL_UINT8(1, places[2]);
    TEST_ASSERT_EQUAL_UINT8(5, places[3]);
    TEST_ASSERT_EQUAL_UINT32(900, list.best());
    TEST_ASSERT_FALSE(list.entry(1).fresh);
    TEST_ASSERT_FALSE(list.entry(2).fresh);
    TEST_ASSERT_TRUE(list.entry(3).fresh);
    // A later player's score pushes the earlier player's off the full list.
    const int64_t third[] = {150, 2000};
    list.enter(third, 2, places);
    TEST_ASSERT_EQUAL_UINT8(0, places[0]);
    TEST_ASSERT_EQUAL_UINT8(1, places[1]);
    TEST_ASSERT_EQUAL_UINT8(HighScoreList::PLACES, list.count());
    TEST_ASSERT_EQUAL_UINT32(300, list.entry(4).score);
    TEST_ASSERT_FALSE(list.entry(4).fresh);
}

static void testName() {
    HighScoreList list;
    const int64_t first[] = {500};
    uint8_t places[HighScoreList::PLAYERS] = {};
    list.enter(first, 1, places);
    list.name(1, "LEA");
    const int64_t second[] = {700};
    list.enter(second, 1, places);
    list.name(2, "TOM");
    list.name(1, "anna");
    list.name(1, "ELEVENLETTE");
    TEST_ASSERT_EQUAL_STRING(HighScoreList::SKIPPED, list.entry(0).name);
    list.name(1, "ANNA");
    TEST_ASSERT_EQUAL_STRING("ANNA", list.entry(0).name);
    TEST_ASSERT_EQUAL_STRING("LEA", list.entry(1).name);
}

static void testListFile() {
    HighScoreList list;
    const int64_t scores[] = {5000000000, 744600, 980120};
    uint8_t places[HighScoreList::PLAYERS] = {};
    list.enter(scores, 3, places);
    list.name(places[0], "ANNA");
    list.name(places[2], "MAXI");
    char text[TEXT_BYTES];
    size_t n = 0;
    TEST_ASSERT_TRUE(list.write(nullptr, 0, shared, text, sizeof text, n));
    HighScoreList back;
    TEST_ASSERT_TRUE(back.read(text, n, shared) == FileRead::READ);
    TEST_ASSERT_EQUAL_UINT8(3, back.count());
    TEST_ASSERT_EQUAL_STRING("ANNA", back.entry(0).name);
    TEST_ASSERT_EQUAL_STRING("MAXI", back.entry(1).name);
    TEST_ASSERT_EQUAL_STRING(HighScoreList::SKIPPED, back.entry(2).name);
    TEST_ASSERT_TRUE(back.entry(0).score == 5000000000);
    TEST_ASSERT_EQUAL_UINT32(744600, back.entry(2).score);
    TEST_ASSERT_FALSE(back.entry(0).fresh);
    // An unsorted file comes back sorted, and an entry without a score is left out.
    const char unsorted[] = "scores:\n  - {name: TOM, score: 5}\n  - {name: LEA}\n"
                            "  - {name: JULE, score: 80}\n";
    TEST_ASSERT_TRUE(back.read(unsorted, strlen(unsorted), shared) == FileRead::READ);
    TEST_ASSERT_EQUAL_UINT8(2, back.count());
    TEST_ASSERT_EQUAL_STRING("JULE", back.entry(0).name);
    const char broken[] = "scores: [\n";
    TEST_ASSERT_TRUE(back.read(broken, strlen(broken), shared) == FileRead::BROKEN);
    TEST_ASSERT_EQUAL_UINT8(0, back.count());
    const char foreign[] = "names: []\n";
    TEST_ASSERT_TRUE(back.read(foreign, strlen(foreign), shared) == FileRead::BROKEN);
}

static void testChoices() {
    KnownNames names;
    const char* out[KnownNames::CHOICES] = {};
    bool lit = true;
    TEST_ASSERT_EQUAL_UINT8(0, names.choices(0, out, lit));
    TEST_ASSERT_FALSE(lit);
    const char* const entered[] = {"LEA",  "TOM",  "TOM",  "ANNA", "ANNA", "ANNA",
                                   "JULE", "MAXI", "PAPA", "OMA",  "LEA"};
    for (const char* name : entered) {
        names.entered(1, name);
    }
    names.entered(0, "OMA");
    TEST_ASSERT_EQUAL_UINT32(3, names.count("ANNA"));
    TEST_ASSERT_EQUAL_UINT32(0, names.count("anna"));
    TEST_ASSERT_EQUAL_UINT8(KnownNames::CHOICES, names.choices(0, out, lit));
    TEST_ASSERT_TRUE(lit);
    TEST_ASSERT_EQUAL_STRING("OMA", out[0]);
    TEST_ASSERT_EQUAL_STRING("ANNA", out[1]);
    TEST_ASSERT_EQUAL_STRING("LEA", out[2]);
    TEST_ASSERT_EQUAL_STRING("TOM", out[3]);
    TEST_ASSERT_EQUAL_STRING("JULE", out[4]);
    TEST_ASSERT_EQUAL_STRING("MAXI", out[5]);
    names.choices(1, out, lit);
    TEST_ASSERT_EQUAL_STRING("LEA", out[0]);
    TEST_ASSERT_EQUAL_STRING("ANNA", out[1]);
    // A player without a last name sees no name lit.
    names.choices(3, out, lit);
    TEST_ASSERT_FALSE(lit);
    TEST_ASSERT_EQUAL_STRING("ANNA", out[0]);
    // A text that is no name changes nothing.
    names.entered(2, "lea");
    names.choices(2, out, lit);
    TEST_ASSERT_FALSE(lit);
}

static void testFull() {
    KnownNames names;
    char name[NAME_BYTES] = "NAMEA";
    for (uint8_t i = 0; i < KnownNames::NAMES; ++i) {
        name[4] = char('A' + i);
        names.entered(0, name);
        names.entered(0, name);
    }
    // NAMEP is player 1's last name, so the earlier names, entered twice each, are the candidates.
    names.entered(1, "NAMEA");
    names.entered(2, "NEW");
    TEST_ASSERT_EQUAL_UINT32(1, names.count("NEW"));
    TEST_ASSERT_EQUAL_UINT32(3, names.count("NAMEA"));
    TEST_ASSERT_EQUAL_UINT32(2, names.count("NAMEP"));
    TEST_ASSERT_EQUAL_UINT32(0, names.count("NAMEO"));
}

static void testNamesFile() {
    KnownNames names;
    names.entered(0, "LEA");
    names.entered(2, "TOM");
    names.entered(2, "TOM");
    char text[TEXT_BYTES];
    size_t n = 0;
    TEST_ASSERT_TRUE(names.write(text, sizeof text, n));
    KnownNames back;
    TEST_ASSERT_TRUE(back.read(text, n) == FileRead::READ);
    TEST_ASSERT_EQUAL_UINT32(1, back.count("LEA"));
    TEST_ASSERT_EQUAL_UINT32(2, back.count("TOM"));
    const char* out[KnownNames::CHOICES] = {};
    bool lit = false;
    back.choices(2, out, lit);
    TEST_ASSERT_TRUE(lit);
    TEST_ASSERT_EQUAL_STRING("TOM", out[0]);
    back.choices(1, out, lit);
    TEST_ASSERT_FALSE(lit);
    const char broken[] = "names: {\n";
    TEST_ASSERT_TRUE(back.read(broken, strlen(broken)) == FileRead::BROKEN);
    TEST_ASSERT_EQUAL_UINT32(0, back.count("TOM"));
}

static void testChampions() {
    HighScoreList list;
    const int64_t scores[] = {100, 200, 300};
    uint8_t places[HighScoreList::PLAYERS] = {};
    list.enter(scores, 3, places);
    // Of two players with the same value the earlier one takes the record.
    const int64_t first[] = {3, 7, 7};
    TEST_ASSERT_TRUE(list.enterChampion("Loop Master", first, 3));
    const int64_t none[] = {0, -2};
    TEST_ASSERT_FALSE(list.enterChampion("Sea Lion Spinner", none, 2));
    TEST_ASSERT_EQUAL_UINT8(1, list.champions());
    const HighScoreList::Champion& loop = list.champion(0);
    TEST_ASSERT_EQUAL_STRING("Loop Master", loop.title);
    TEST_ASSERT_EQUAL_STRING(HighScoreList::SKIPPED, loop.name);
    TEST_ASSERT_TRUE(loop.value == 7);
    TEST_ASSERT_TRUE(loop.fresh);
    TEST_ASSERT_EQUAL_UINT8(1, loop.player);
    // Only the player who took the record names it.
    list.nameChampions(2, "TOM");
    TEST_ASSERT_EQUAL_STRING(HighScoreList::SKIPPED, loop.name);
    list.nameChampions(1, "lea");
    TEST_ASSERT_EQUAL_STRING(HighScoreList::SKIPPED, loop.name);
    list.nameChampions(1, "LEA");
    TEST_ASSERT_EQUAL_STRING("LEA", loop.name);
    // The next game's enter() takes the mark, and an equal value leaves the record to LEA.
    list.enter(scores, 1, places);
    TEST_ASSERT_FALSE(loop.fresh);
    const int64_t equal[] = {7};
    TEST_ASSERT_FALSE(list.enterChampion("Loop Master", equal, 1));
    list.nameChampions(1, "TOM");
    TEST_ASSERT_EQUAL_STRING("LEA", loop.name);
    const int64_t beaten[] = {5, 9000000000};
    TEST_ASSERT_TRUE(list.enterChampion("Loop Master", beaten, 2));
    TEST_ASSERT_TRUE(loop.value == 9000000000);
    TEST_ASSERT_EQUAL_STRING(HighScoreList::SKIPPED, loop.name);
    // A title too long and a new title once every category is kept change nothing.
    const int64_t one[] = {1};
    TEST_ASSERT_FALSE(list.enterChampion("A TITLE OF TWENTY-ONE", one, 1));
    char title[] = "CATEGORY A";
    for (uint8_t i = 1; i < HighScoreList::CATEGORIES; ++i) {
        title[9] = char('A' + i);
        TEST_ASSERT_TRUE(list.enterChampion(title, one, 1));
    }
    TEST_ASSERT_FALSE(list.enterChampion("ONE TOO MANY", one, 1));
    TEST_ASSERT_EQUAL_UINT8(HighScoreList::CATEGORIES, list.champions());
}

static void testChampionsFile() {
    HighScoreList list;
    const int64_t scores[] = {500};
    uint8_t places[HighScoreList::PLAYERS] = {};
    list.enter(scores, 1, places);
    const int64_t loops[] = {9223372036854775807};
    const int64_t turns[] = {14};
    list.enterChampion("Loop Master", loops, 1);
    list.enterChampion("Sea Lion Spinner", turns, 1);
    list.nameChampions(0, "ANNA");
    char text[TEXT_BYTES];
    size_t n = 0;
    TEST_ASSERT_TRUE(list.write(nullptr, 0, shared, text, sizeof text, n));
    HighScoreList back;
    TEST_ASSERT_TRUE(back.read(text, n, shared) == FileRead::READ);
    TEST_ASSERT_EQUAL_UINT8(1, back.count());
    TEST_ASSERT_EQUAL_UINT8(2, back.champions());
    TEST_ASSERT_EQUAL_STRING("Loop Master", back.champion(0).title);
    TEST_ASSERT_EQUAL_STRING("ANNA", back.champion(0).name);
    TEST_ASSERT_TRUE(back.champion(0).value == INT64_MAX);
    TEST_ASSERT_FALSE(back.champion(0).fresh);
    TEST_ASSERT_EQUAL_STRING("Sea Lion Spinner", back.champion(1).title);
    TEST_ASSERT_TRUE(back.champion(1).value == 14);
    // A file without champions reads, and a broken champion is left out.
    const char plain[] = "scores:\n  - {name: TOM, score: 5}\n";
    TEST_ASSERT_TRUE(back.read(plain, strlen(plain), shared) == FileRead::READ);
    TEST_ASSERT_EQUAL_UINT8(0, back.champions());
    const char mixed[] = "scores: []\nchampions:\n"
                         "  - {title: Loop Master, name: LEA, value: 0}\n"
                         "  - {title: Loop Master, name: lea, value: 3}\n"
                         "  - {title: Loop Master, name: LEA, value: 9223372036854775808}\n"
                         "  - {name: LEA, value: 3}\n"
                         "  - {title: Loop Master, name: \"???\", value: 3}\n"
                         "  - {title: Loop Master, name: TOM, value: 4}\n";
    TEST_ASSERT_TRUE(back.read(mixed, strlen(mixed), shared) == FileRead::READ);
    TEST_ASSERT_EQUAL_UINT8(1, back.champions());
    TEST_ASSERT_EQUAL_STRING(HighScoreList::SKIPPED, back.champion(0).name);
    TEST_ASSERT_TRUE(back.champion(0).value == 3);
}

static void testTimes() {
    HighScoreList list;
    list.clear(ScoreKind::TIME, "challenge.hard");
    TEST_ASSERT_TRUE(list.byTime());
    const int64_t first[] = {65300, -1, 48200};
    uint8_t places[HighScoreList::PLAYERS] = {};
    list.enter(first, 3, places);
    TEST_ASSERT_EQUAL_UINT8(2, places[0]);
    TEST_ASSERT_EQUAL_UINT8(0, places[1]);
    TEST_ASSERT_EQUAL_UINT8(1, places[2]);
    TEST_ASSERT_TRUE(list.best() == 48200);
    // An equal time stands below the earlier one, and a time of 0 counts.
    const int64_t second[] = {48200, 0};
    list.enter(second, 2, places);
    TEST_ASSERT_EQUAL_UINT8(3, places[0]);
    TEST_ASSERT_EQUAL_UINT8(1, places[1]);
    TEST_ASSERT_FALSE(list.entry(1).fresh);
    TEST_ASSERT_TRUE(list.entry(2).fresh);
    TEST_ASSERT_TRUE(list.entry(3).score == 65300);
    const int64_t loops[] = {9};
    TEST_ASSERT_FALSE(list.enterChampion("Loop Master", loops, 1));
    TEST_ASSERT_EQUAL_UINT8(0, list.champions());
    // clear() keeps the key and the order.
    list.clear();
    TEST_ASSERT_TRUE(list.byTime());
    TEST_ASSERT_EQUAL_STRING("challenge.hard", list.key());
}

static void testTimesFile() {
    HighScoreList list;
    list.clear(ScoreKind::TIME, "challenge.hard");
    const int64_t times[] = {65300, 48200};
    uint8_t places[HighScoreList::PLAYERS] = {};
    list.enter(times, 2, places);
    list.name(places[1], "MAXI");
    list.name(places[0], "LEA");
    char text[TEXT_BYTES];
    size_t n = 0;
    TEST_ASSERT_TRUE(list.write(nullptr, 0, challenge, text, sizeof text, n));
    const std::string written(text, n);
    TEST_ASSERT_NOT_EQUAL(std::string::npos, written.find("order: time"));
    TEST_ASSERT_NOT_EQUAL(std::string::npos, written.find("time: 48200"));
    HighScoreList back;
    back.clear(ScoreKind::TIME, "challenge.hard");
    TEST_ASSERT_TRUE(back.read(text, n, challenge) == FileRead::READ);
    TEST_ASSERT_EQUAL_UINT8(2, back.count());
    TEST_ASSERT_EQUAL_STRING("MAXI", back.entry(0).name);
    TEST_ASSERT_TRUE(back.entry(1).score == 65300);
    // The same key kept in the other order reads empty, and so does a key the file lacks.
    back.clear(ScoreKind::SCORE, "challenge.hard");
    TEST_ASSERT_TRUE(back.read(text, n, challenge) == FileRead::READ);
    TEST_ASSERT_EQUAL_UINT8(0, back.count());
    back.clear(ScoreKind::TIME, "challenge.easy");
    TEST_ASSERT_TRUE(back.read(text, n, challenge) == FileRead::READ);
    TEST_ASSERT_EQUAL_UINT8(0, back.count());
}

static void testOldFile() {
    const std::string old = "scores:\n  - {name: ANNA, score: 800}\n"
                            "champions:\n  - {title: Loop Master, name: ANNA, value: 4}\n";
    // The list of one file is the list of the first setup.
    HighScoreList list;
    list.clear(ScoreKind::SCORE, "challenge.easy");
    TEST_ASSERT_TRUE(list.read(old.data(), old.size(), challenge) == FileRead::READ);
    TEST_ASSERT_EQUAL_UINT8(1, list.count());
    TEST_ASSERT_EQUAL_UINT8(1, list.champions());
    list.clear(ScoreKind::SCORE, "challenge.hard");
    TEST_ASSERT_TRUE(list.read(old.data(), old.size(), challenge) == FileRead::READ);
    TEST_ASSERT_EQUAL_UINT8(0, list.count());
    // A write of another setup's list moves it under the first setup's key.
    const int64_t scores[] = {500};
    uint8_t places[HighScoreList::PLAYERS] = {};
    list.enter(scores, 1, places);
    list.name(1, "TOM");
    char text[TEXT_BYTES];
    memcpy(text, old.data(), old.size());
    size_t n = 0;
    TEST_ASSERT_TRUE(list.write(text, old.size(), challenge, text, sizeof text, n));
    HighScoreList back;
    back.clear(ScoreKind::SCORE, "challenge.easy");
    TEST_ASSERT_TRUE(back.read(text, n, challenge) == FileRead::READ);
    TEST_ASSERT_EQUAL_UINT8(1, back.count());
    TEST_ASSERT_EQUAL_STRING("ANNA", back.entry(0).name);
    TEST_ASSERT_EQUAL_STRING("Loop Master", back.champion(0).title);
    back.clear(ScoreKind::SCORE, "challenge.hard");
    TEST_ASSERT_TRUE(back.read(text, n, challenge) == FileRead::READ);
    TEST_ASSERT_EQUAL_UINT8(1, back.count());
    TEST_ASSERT_EQUAL_STRING("TOM", back.entry(0).name);
    // A list of the first setup replaces the list of the file of one list.
    list.clear(ScoreKind::SCORE, "challenge.easy");
    list.enter(scores, 1, places);
    TEST_ASSERT_TRUE(list.write(old.data(), old.size(), challenge, text, sizeof text, n));
    back.clear(ScoreKind::SCORE, "challenge.easy");
    TEST_ASSERT_TRUE(back.read(text, n, challenge) == FileRead::READ);
    TEST_ASSERT_EQUAL_UINT8(1, back.count());
    TEST_ASSERT_TRUE(back.entry(0).score == 500);
}

static void testStaleKeys() {
    const std::string file = "lists:\n"
                             "  challenge.easy:\n    entries:\n      - {name: ANNA, score: 800}\n"
                             "  challenge.wild:\n    entries:\n      - {name: OMA, score: 900}\n"
                             "  challenge.hard:\n    entries:\n      - {name: OPA, score: 10}\n"
                             "scores: []\n";
    HighScoreList list;
    list.clear(ScoreKind::SCORE, "challenge.hard");
    TEST_ASSERT_TRUE(list.read(file.data(), file.size(), challenge) == FileRead::READ);
    TEST_ASSERT_EQUAL_STRING("OPA", list.entry(0).name);
    const int64_t scores[] = {700};
    uint8_t places[HighScoreList::PLAYERS] = {};
    list.enter(scores, 1, places);
    char text[TEXT_BYTES];
    size_t n = 0;
    TEST_ASSERT_TRUE(list.write(file.data(), file.size(), challenge, text, sizeof text, n));
    const std::string written(text, n);
    TEST_ASSERT_EQUAL(std::string::npos, written.find("wild"));
    TEST_ASSERT_EQUAL(std::string::npos, written.find("scores"));
    TEST_ASSERT_NOT_EQUAL(std::string::npos, written.find("ANNA"));
    HighScoreList back;
    back.clear(ScoreKind::SCORE, "challenge.hard");
    TEST_ASSERT_TRUE(back.read(text, n, challenge) == FileRead::READ);
    TEST_ASSERT_EQUAL_UINT8(2, back.count());
    TEST_ASSERT_TRUE(back.best() == 700);
    // A file whose lists are no section is broken.
    const char broken[] = "lists: []\n";
    TEST_ASSERT_TRUE(back.read(broken, strlen(broken), challenge) == FileRead::BROKEN);
}

static void testSettingKey() {
    constexpr const char* KEYS[] = {"challenge.hard rounds=3", "challenge.hard rounds=5"};
    const Keys rounds(KEYS);
    HighScoreList list;
    list.clear(ScoreKind::SCORE, KEYS[1]);
    const int64_t scores[] = {4200};
    uint8_t places[HighScoreList::PLAYERS] = {};
    list.enter(scores, 1, places);
    char text[TEXT_BYTES];
    size_t n = 0;
    TEST_ASSERT_TRUE(list.write(nullptr, 0, rounds, text, sizeof text, n));
    HighScoreList back;
    back.clear(ScoreKind::SCORE, KEYS[1]);
    TEST_ASSERT_TRUE(back.read(text, n, rounds) == FileRead::READ);
    TEST_ASSERT_EQUAL_UINT8(1, back.count());
    back.clear(ScoreKind::SCORE, KEYS[0]);
    TEST_ASSERT_TRUE(back.read(text, n, rounds) == FileRead::READ);
    TEST_ASSERT_EQUAL_UINT8(0, back.count());
    // A game whose setups share one list reads none from a file of lists and writes one list.
    HighScoreList one;
    one.clear(ScoreKind::SCORE, "");
    TEST_ASSERT_TRUE(one.read(text, n, shared) == FileRead::READ);
    TEST_ASSERT_EQUAL_UINT8(0, one.count());
    one.enter(scores, 1, places);
    TEST_ASSERT_TRUE(one.write(text, n, shared, text, sizeof text, n));
    const std::string written(text, n);
    TEST_ASSERT_EQUAL(std::string::npos, written.find("lists"));
    TEST_ASSERT_EQUAL(0, written.find("scores:"));
}

static void testFullFile() {
    // Every list a game keeps holds five long names, the largest values and every champion, under
    // the longest key.
    static char keys[HighScoreList::LISTS][HighScoreList::KEY_BYTES];
    static const char* kept[HighScoreList::LISTS];
    for (uint8_t k = 0; k < HighScoreList::LISTS; ++k) {
        memset(keys[k], 'a', HighScoreList::KEY_BYTES - 1);
        keys[k][HighScoreList::KEY_BYTES - 1] = '\0';
        snprintf(keys[k], 4, "%02u.", unsigned(k));
        keys[k][3] = 'a';
        kept[k] = keys[k];
    }
    const Keys every(kept);
    static char text[PostGamePages::SCORES_BYTES];
    size_t n = 0;
    for (uint8_t k = 0; k < HighScoreList::LISTS; ++k) {
        HighScoreList list;
        list.clear(ScoreKind::SCORE, keys[k]);
        const int64_t scores[] = {INT64_MAX, INT64_MAX, INT64_MAX, INT64_MAX};
        uint8_t places[HighScoreList::PLAYERS] = {};
        list.enter(scores, HighScoreList::PLAYERS, places);
        list.enter(scores, 1, places);
        for (uint8_t p = 1; p <= HighScoreList::PLACES; ++p) {
            list.name(p, "ABCDEFGHIJ");
        }
        char title[] = "TWENTY CHARACTERS 0A";
        for (uint8_t c = 0; c < HighScoreList::CATEGORIES; ++c) {
            title[sizeof title - 2] = char('A' + c);
            list.enterChampion(title, scores, 1);
        }
        list.nameChampions(0, "ABCDEFGHIJ");
        TEST_ASSERT_TRUE(list.write(text, n, every, text, sizeof text, n));
    }
    HighScoreList back;
    back.clear(ScoreKind::SCORE, keys[HighScoreList::LISTS - 1]);
    TEST_ASSERT_TRUE(back.read(text, n, every) == FileRead::READ);
    TEST_ASSERT_EQUAL_UINT8(HighScoreList::PLACES, back.count());
    TEST_ASSERT_EQUAL_UINT8(HighScoreList::CATEGORIES, back.champions());
    back.clear(ScoreKind::SCORE, keys[0]);
    TEST_ASSERT_TRUE(back.read(text, n, every) == FileRead::READ);
    TEST_ASSERT_EQUAL_UINT8(HighScoreList::PLACES, back.count());
}

static void testListsIn() {
    const std::string file = "lists:\n"
                             "  challenge.hard:\n    order: time\n    entries:\n"
                             "      - {name: ANNA, time: 65300}\n"
                             "  challenge.wild:\n    entries:\n      - {name: OMA, score: 900}\n"
                             "  challenge.easy:\n    entries:\n      - {name: OPA, score: 10}\n";
    HighScoreList::Listed out[HighScoreList::LISTS];
    TEST_ASSERT_EQUAL_UINT8(
        2, HighScoreList::listsIn(file.data(), file.size(), challenge, out, HighScoreList::LISTS));
    TEST_ASSERT_EQUAL_STRING("challenge.hard", out[0].key);
    TEST_ASSERT_TRUE(out[0].time);
    TEST_ASSERT_EQUAL_STRING("challenge.easy", out[1].key);
    TEST_ASSERT_FALSE(out[1].time);
    TEST_ASSERT_EQUAL_UINT8(1, HighScoreList::listsIn(file.data(), file.size(), challenge, out, 1));
    const std::string one = "scores:\n  - {name: ANNA, score: 800}\n";
    TEST_ASSERT_EQUAL_UINT8(
        1, HighScoreList::listsIn(one.data(), one.size(), challenge, out, HighScoreList::LISTS));
    TEST_ASSERT_EQUAL_STRING("challenge.easy", out[0].key);
    const char broken[] = "lists: []\n";
    TEST_ASSERT_EQUAL_UINT8(
        0, HighScoreList::listsIn(broken, strlen(broken), challenge, out, HighScoreList::LISTS));
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(testPlaces);
    RUN_TEST(testName);
    RUN_TEST(testListFile);
    RUN_TEST(testChoices);
    RUN_TEST(testFull);
    RUN_TEST(testNamesFile);
    RUN_TEST(testChampions);
    RUN_TEST(testChampionsFile);
    RUN_TEST(testTimes);
    RUN_TEST(testTimesFile);
    RUN_TEST(testOldFile);
    RUN_TEST(testStaleKeys);
    RUN_TEST(testSettingKey);
    RUN_TEST(testFullFile);
    RUN_TEST(testListsIn);
    return UNITY_END();
}
