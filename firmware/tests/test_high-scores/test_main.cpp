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
//
// Run: pio test -e computer, which runs in CI as well.

#include "host/high-scores.h"
#include <string.h>
#include <unity.h>

constexpr size_t TEXT_BYTES = 1024;   // room for either file's text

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
    TEST_ASSERT_TRUE(list.write(text, sizeof text, n));
    HighScoreList back;
    TEST_ASSERT_TRUE(back.read(text, n) == FileRead::READ);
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
    TEST_ASSERT_TRUE(back.read(unsorted, strlen(unsorted)) == FileRead::READ);
    TEST_ASSERT_EQUAL_UINT8(2, back.count());
    TEST_ASSERT_EQUAL_STRING("JULE", back.entry(0).name);
    const char broken[] = "scores: [\n";
    TEST_ASSERT_TRUE(back.read(broken, strlen(broken)) == FileRead::BROKEN);
    TEST_ASSERT_EQUAL_UINT8(0, back.count());
    const char foreign[] = "names: []\n";
    TEST_ASSERT_TRUE(back.read(foreign, strlen(foreign)) == FileRead::BROKEN);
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

int main() {
    UNITY_BEGIN();
    RUN_TEST(testPlaces);
    RUN_TEST(testName);
    RUN_TEST(testListFile);
    RUN_TEST(testChoices);
    RUN_TEST(testFull);
    RUN_TEST(testNamesFile);
    return UNITY_END();
}
