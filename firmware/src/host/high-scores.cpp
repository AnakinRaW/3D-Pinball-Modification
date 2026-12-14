#include "host/high-scores.h"
#include "components/yaml-tree.h"
#include "logging/debug-log.h"
#include <stdio.h>
#include <string.h>

namespace {

constexpr char SCORES_KEY[] = "scores";
constexpr char NAMES_KEY[] = "names";
constexpr char LAST_KEY[] = "last";
constexpr char NAME_KEY[] = "name";
constexpr char SCORE_KEY[] = "score";
constexpr char COUNT_KEY[] = "count";
constexpr char CHAMPIONS_KEY[] = "champions";
constexpr char TITLE_KEY[] = "title";
constexpr char VALUE_KEY[] = "value";
constexpr size_t NUMBER_BYTES = 11;   // the digits of a uint32_t with the 0 byte
constexpr size_t VALUE_BYTES = 20;    // the digits of an int64_t of at least 0 with the 0 byte
constexpr uint64_t DECIMAL = 10;      // the base of a number's digits
// names.yml holds its top, the list, three entries per name, and the list of the players' last
// names.
constexpr uint16_t NAMES_ENTRIES = 2 + 3 * KnownNames::NAMES + 1 + KnownNames::PLAYERS;
constexpr size_t NAMES_TEXT_BYTES =
    sizeof NAMES_KEY + sizeof LAST_KEY +
    KnownNames::NAMES * (sizeof NAME_KEY + sizeof COUNT_KEY + NAME_BYTES + NUMBER_BYTES) +
    KnownNames::PLAYERS * NAME_BYTES;
// highscores.yml holds its top, the list, three entries per place, the list of champions and four
// entries per champion.
constexpr uint16_t SCORES_ENTRIES =
    2 + 3 * HighScoreList::PLACES + 1 + 4 * HighScoreList::CATEGORIES;
constexpr size_t SCORES_TEXT_BYTES =
    sizeof SCORES_KEY +
    HighScoreList::PLACES * (sizeof NAME_KEY + sizeof SCORE_KEY + NAME_BYTES + VALUE_BYTES) +
    sizeof CHAMPIONS_KEY +
    HighScoreList::CATEGORIES * (sizeof TITLE_KEY + HighScoreList::TITLE_BYTES + sizeof NAME_KEY +
                                 NAME_BYTES + sizeof VALUE_KEY + VALUE_BYTES);
// The tree takes the larger of both files.
constexpr uint16_t TREE_ENTRIES = NAMES_ENTRIES > SCORES_ENTRIES ? NAMES_ENTRIES : SCORES_ENTRIES;
constexpr size_t TREE_TEXT_BYTES =
    NAMES_TEXT_BYTES > SCORES_TEXT_BYTES ? NAMES_TEXT_BYTES : SCORES_TEXT_BYTES;

YamlTree::Entry treeEntries[TREE_ENTRIES];
char treeText[TREE_TEXT_BYTES];
// The main loop reads and writes one file at a time, so both files share the tree.
YamlTree tree(treeEntries, TREE_ENTRIES, treeText, sizeof treeText);

/// Notes whether the parse found no room on the heap, which it reports at line 0. Every other
/// problem passes, since the readers leave out what they cannot use.
struct HeapCheck : YamlTree::Report {
    void found(const YamlTree::Problem& problem) override {
        DEBUG_LOG("high scores: line %lu: %s\n", static_cast<unsigned long>(problem.line),
                  problem.text);
        noHeap = noHeap || (problem.broken && problem.line == 0);
    }

    bool noHeap = false;
};

/// Reads a whole number of digits into @p v.
bool readCount(const char* text, uint32_t& v) {
    if (text[0] == '\0' || strlen(text) >= NUMBER_BYTES) {
        return false;
    }
    uint64_t n = 0;
    for (const char* c = text; *c != '\0'; ++c) {
        if (*c < '0' || *c > '9') {
            return false;
        }
        n = n * DECIMAL + uint64_t(*c - '0');
    }
    if (n > UINT32_MAX) {
        return false;
    }
    v = uint32_t(n);
    return true;
}

/// Reads a whole number of digits that an int64_t holds into @p v.
bool readValue(const char* text, int64_t& v) {
    if (text[0] == '\0' || strlen(text) >= VALUE_BYTES) {
        return false;
    }
    uint64_t n = 0;
    for (const char* c = text; *c != '\0'; ++c) {
        if (*c < '0' || *c > '9') {
            return false;
        }
        n = n * DECIMAL + uint64_t(*c - '0');
        // 19 digits stay below 2^64, so n cannot wrap before this check.
        if (n > uint64_t(INT64_MAX)) {
            return false;
        }
    }
    v = int64_t(n);
    return true;
}

/// Gets whether a text can be a champion category's title.
bool isTitle(const char* text) {
    const size_t n = strlen(text);
    return n > 0 && n <= HighScoreList::TITLE_CHARACTERS;
}

/// Parses @p yaml into the tree and gets the list under @p key.
///
/// @param list  Set to the list, NONE where the result is not READ.
FileRead parseList(const char* yaml, size_t bytes, const char* key, YamlTree::Id& list) {
    list = YamlTree::NONE;
    HeapCheck check;
    if (!tree.parse(yaml, bytes, check, YamlTree::Names::WORDS)) {
        return check.noHeap ? FileRead::NO_HEAP : FileRead::BROKEN;
    }
    list = tree.find(key);
    if (list == YamlTree::NONE || tree.kind(list) != YamlTree::Kind::LIST) {
        list = YamlTree::NONE;
        return FileRead::BROKEN;
    }
    return FileRead::READ;
}

/// Gets the text of a value under a section, nullptr where there is no such value.
const char* valueOf(YamlTree::Id section, const char* name) {
    if (tree.kind(section) != YamlTree::Kind::SECTION) {
        return nullptr;
    }
    const YamlTree::Id v = tree.child(section, name, strlen(name));
    if (v == YamlTree::NONE || tree.kind(v) != YamlTree::Kind::VALUE) {
        return nullptr;
    }
    return tree.text(v);
}

/// Adds a section of a name and a number to a list.
bool addPair(YamlTree::Id list, const char* name, const char* numberKey, uint64_t number) {
    const YamlTree::Id s = tree.add(list, "", 0, YamlTree::Kind::SECTION);
    if (s == YamlTree::NONE) {
        return false;
    }
    char digits[VALUE_BYTES];
    snprintf(digits, sizeof digits, "%llu", static_cast<unsigned long long>(number));
    const YamlTree::Id n = tree.add(s, NAME_KEY, strlen(NAME_KEY), YamlTree::Kind::VALUE);
    const YamlTree::Id v = tree.add(s, numberKey, strlen(numberKey), YamlTree::Kind::VALUE);
    return n != YamlTree::NONE && v != YamlTree::NONE && tree.setText(n, name) &&
           tree.setText(v, digits);
}

void copyName(char* to, const char* from) {
    strncpy(to, from, NAME_BYTES - 1);
    to[NAME_BYTES - 1] = '\0';
}

void copyTitle(char* to, const char* from) {
    strncpy(to, from, HighScoreList::TITLE_BYTES - 1);
    to[HighScoreList::TITLE_BYTES - 1] = '\0';
}

}   // namespace

bool isName(const char* text) {
    size_t n = 0;
    for (; text[n] != '\0'; ++n) {
        if (n >= NAME_LETTERS || text[n] < 'A' || text[n] > 'Z') {
            return false;
        }
    }
    return n > 0;
}

void HighScoreList::clear() {
    used = 0;
    categories = 0;
}

FileRead HighScoreList::read(const char* yaml, size_t bytes) {
    clear();
    YamlTree::Id list = YamlTree::NONE;
    const FileRead result = parseList(yaml, bytes, SCORES_KEY, list);
    if (result != FileRead::READ) {
        return result;
    }
    for (YamlTree::Id e = tree.first(list); e != YamlTree::NONE; e = tree.next(e)) {
        const char* name = valueOf(e, NAME_KEY);
        const char* digits = valueOf(e, SCORE_KEY);
        int64_t score = 0;
        if (name == nullptr || digits == nullptr || !readValue(digits, score) ||
            (!isName(name) && strcmp(name, SKIPPED) != 0)) {
            DEBUG_LOG("HighScoreList::read: an entry on line %u left out\n",
                      unsigned(tree.line(e)));
            continue;
        }
        // Each entry goes below the ones at least as high, so the list stands sorted.
        uint8_t at = used;
        while (at > 0 && entries[at - 1].score < score) {
            --at;
        }
        if (at >= PLACES) {
            continue;
        }
        const uint8_t last = used < PLACES ? used : uint8_t(PLACES - 1);
        for (uint8_t i = last; i > at; --i) {
            entries[i] = entries[i - 1];
        }
        entries[at] = Entry{};
        copyName(entries[at].name, name);
        entries[at].score = score;
        used = used < PLACES ? uint8_t(used + 1) : used;
    }
    readChampions();
    return FileRead::READ;
}

void HighScoreList::readChampions() {
    const YamlTree::Id list = tree.find(CHAMPIONS_KEY);
    if (list == YamlTree::NONE || tree.kind(list) != YamlTree::Kind::LIST) {
        return;
    }
    for (YamlTree::Id e = tree.first(list); e != YamlTree::NONE; e = tree.next(e)) {
        const char* title = valueOf(e, TITLE_KEY);
        const char* name = valueOf(e, NAME_KEY);
        const char* digits = valueOf(e, VALUE_KEY);
        int64_t value = 0;
        if (categories >= CATEGORIES || title == nullptr || name == nullptr || digits == nullptr ||
            !isTitle(title) || find(title) != CATEGORIES || !readValue(digits, value) ||
            value <= 0 || (!isName(name) && strcmp(name, SKIPPED) != 0)) {
            DEBUG_LOG("HighScoreList::read: a champion on line %u left out\n",
                      unsigned(tree.line(e)));
            continue;
        }
        Champion& c = records[categories];
        c = Champion{};
        copyTitle(c.title, title);
        copyName(c.name, name);
        c.value = value;
        categories = uint8_t(categories + 1);
    }
}

bool HighScoreList::write(char* out, size_t room, size_t& bytes) const {
    tree.clear();
    const YamlTree::Id list =
        tree.add(tree.root(), SCORES_KEY, strlen(SCORES_KEY), YamlTree::Kind::LIST);
    if (list == YamlTree::NONE) {
        return false;
    }
    for (uint8_t i = 0; i < used; ++i) {
        if (!addPair(list, entries[i].name, SCORE_KEY, uint64_t(entries[i].score))) {
            return false;
        }
    }
    if (categories > 0 && !writeChampions()) {
        return false;
    }
    return tree.write(out, room, bytes);
}

bool HighScoreList::writeChampions() const {
    const YamlTree::Id list =
        tree.add(tree.root(), CHAMPIONS_KEY, strlen(CHAMPIONS_KEY), YamlTree::Kind::LIST);
    if (list == YamlTree::NONE) {
        return false;
    }
    for (uint8_t i = 0; i < categories; ++i) {
        const YamlTree::Id s = tree.add(list, "", 0, YamlTree::Kind::SECTION);
        if (s == YamlTree::NONE) {
            return false;
        }
        char digits[VALUE_BYTES];
        snprintf(digits, sizeof digits, "%lld", static_cast<long long>(records[i].value));
        const YamlTree::Id t = tree.add(s, TITLE_KEY, strlen(TITLE_KEY), YamlTree::Kind::VALUE);
        const YamlTree::Id n = tree.add(s, NAME_KEY, strlen(NAME_KEY), YamlTree::Kind::VALUE);
        const YamlTree::Id v = tree.add(s, VALUE_KEY, strlen(VALUE_KEY), YamlTree::Kind::VALUE);
        if (t == YamlTree::NONE || n == YamlTree::NONE || v == YamlTree::NONE ||
            !tree.setText(t, records[i].title) || !tree.setText(n, records[i].name) ||
            !tree.setText(v, digits)) {
            return false;
        }
    }
    return true;
}

void HighScoreList::enter(const int64_t* scores, uint8_t count, uint8_t* places) {
    // owner[i] is the player of a fresh entry plus 1, and 0 for an earlier entry.
    uint8_t owner[PLACES] = {};
    for (uint8_t i = 0; i < used; ++i) {
        entries[i].fresh = false;
    }
    for (uint8_t i = 0; i < categories; ++i) {
        records[i].fresh = false;
    }
    const uint8_t n = count < PLAYERS ? count : PLAYERS;
    for (uint8_t p = 0; p < n; ++p) {
        places[p] = 0;
        if (scores[p] <= 0) {
            continue;
        }
        const int64_t score = scores[p];
        uint8_t at = used;
        while (at > 0 && entries[at - 1].score < score) {
            --at;
        }
        if (at >= PLACES) {
            continue;
        }
        const uint8_t last = used < PLACES ? used : uint8_t(PLACES - 1);
        for (uint8_t i = last; i > at; --i) {
            entries[i] = entries[i - 1];
            owner[i] = owner[i - 1];
        }
        entries[at] = Entry{};
        copyName(entries[at].name, SKIPPED);
        entries[at].score = score;
        entries[at].fresh = true;
        owner[at] = uint8_t(p + 1);
        used = used < PLACES ? uint8_t(used + 1) : used;
    }
    // A later player's entry can push an earlier one down or off the list.
    for (uint8_t i = 0; i < used; ++i) {
        if (owner[i] != 0) {
            places[owner[i] - 1] = uint8_t(i + 1);
        }
    }
}

void HighScoreList::name(uint8_t place, const char* name) {
    if (place == 0 || place > used || !entries[place - 1].fresh || !isName(name)) {
        return;
    }
    copyName(entries[place - 1].name, name);
}

bool HighScoreList::enterChampion(const char* title, const int64_t* values, uint8_t count) {
    if (!isTitle(title)) {
        DEBUG_LOG("HighScoreList::enterChampion: the title %s is too long\n", title);
        return false;
    }
    // The first player with the highest value above 0 counts.
    const uint8_t n = count < PLAYERS ? count : PLAYERS;
    uint8_t best = PLAYERS;
    for (uint8_t p = 0; p < n; ++p) {
        if (values[p] > 0 && (best == PLAYERS || values[p] > values[best])) {
            best = p;
        }
    }
    if (best == PLAYERS) {
        return false;
    }
    uint8_t i = find(title);
    if (i == CATEGORIES) {
        if (categories >= CATEGORIES) {
            DEBUG_LOG("HighScoreList::enterChampion: no room for %s\n", title);
            return false;
        }
        i = categories;
        categories = uint8_t(categories + 1);
        records[i] = Champion{};
        copyTitle(records[i].title, title);
    } else if (values[best] <= records[i].value) {
        return false;
    }
    copyName(records[i].name, SKIPPED);
    records[i].value = values[best];
    records[i].fresh = true;
    records[i].player = best;
    return true;
}

void HighScoreList::nameChampions(uint8_t player, const char* name) {
    if (!isName(name)) {
        return;
    }
    for (uint8_t i = 0; i < categories; ++i) {
        if (records[i].fresh && records[i].player == player) {
            copyName(records[i].name, name);
        }
    }
}

uint8_t HighScoreList::find(const char* title) const {
    for (uint8_t i = 0; i < categories; ++i) {
        if (strcmp(records[i].title, title) == 0) {
            return i;
        }
    }
    return CATEGORIES;
}

void KnownNames::clear() {
    used = 0;
    memset(last, 0, sizeof last);
}

FileRead KnownNames::read(const char* yaml, size_t bytes) {
    clear();
    YamlTree::Id list = YamlTree::NONE;
    const FileRead result = parseList(yaml, bytes, NAMES_KEY, list);
    if (result != FileRead::READ) {
        return result;
    }
    for (YamlTree::Id e = tree.first(list); e != YamlTree::NONE && used < NAMES; e = tree.next(e)) {
        const char* name = valueOf(e, NAME_KEY);
        const char* digits = valueOf(e, COUNT_KEY);
        uint32_t n = 0;
        if (name == nullptr || digits == nullptr || !isName(name) || !readCount(digits, n) ||
            find(name) != NAMES) {
            continue;
        }
        copyName(names[used].name, name);
        names[used].count = n;
        used = uint8_t(used + 1);
    }
    const YamlTree::Id lasts = tree.find(LAST_KEY);
    if (lasts != YamlTree::NONE && tree.kind(lasts) == YamlTree::Kind::LIST) {
        uint8_t p = 0;
        for (YamlTree::Id e = tree.first(lasts); e != YamlTree::NONE && p < PLAYERS;
             e = tree.next(e), ++p) {
            if (tree.kind(e) == YamlTree::Kind::VALUE && isName(tree.text(e))) {
                copyName(last[p], tree.text(e));
            }
        }
    }
    return FileRead::READ;
}

bool KnownNames::write(char* out, size_t room, size_t& bytes) const {
    tree.clear();
    const YamlTree::Id list =
        tree.add(tree.root(), NAMES_KEY, strlen(NAMES_KEY), YamlTree::Kind::LIST);
    if (list == YamlTree::NONE) {
        return false;
    }
    for (uint8_t i = 0; i < used; ++i) {
        if (!addPair(list, names[i].name, COUNT_KEY, names[i].count)) {
            return false;
        }
    }
    const YamlTree::Id lasts =
        tree.add(tree.root(), LAST_KEY, strlen(LAST_KEY), YamlTree::Kind::LIST);
    if (lasts == YamlTree::NONE) {
        return false;
    }
    for (const char* name : last) {
        const YamlTree::Id v = tree.add(lasts, "", 0, YamlTree::Kind::VALUE);
        if (v == YamlTree::NONE || (name[0] != '\0' && !tree.setText(v, name))) {
            return false;
        }
    }
    return tree.write(out, room, bytes);
}

uint8_t KnownNames::choices(uint8_t player, const char* (&out)[CHOICES], bool& lit) const {
    uint8_t n = 0;
    lit = player < PLAYERS && last[player][0] != '\0';
    if (lit) {
        out[n] = last[player];
        n = uint8_t(n + 1);
    }
    // The other names follow by how often they were entered, and in their order where equal.
    bool taken[NAMES] = {};
    while (n < CHOICES) {
        uint8_t pick = NAMES;
        for (uint8_t i = 0; i < used; ++i) {
            if (taken[i] || (lit && strcmp(names[i].name, last[player]) == 0)) {
                continue;
            }
            if (pick == NAMES || names[i].count > names[pick].count) {
                pick = i;
            }
        }
        if (pick == NAMES) {
            break;
        }
        taken[pick] = true;
        out[n] = names[pick].name;
        n = uint8_t(n + 1);
    }
    return n;
}

void KnownNames::entered(uint8_t player, const char* name) {
    if (player >= PLAYERS || !isName(name)) {
        return;
    }
    uint8_t i = find(name);
    if (i == NAMES) {
        if (used < NAMES) {
            i = used;
            used = uint8_t(used + 1);
        } else {
            // The name entered least often gives way, the later one where two are equal.
            for (uint8_t k = 0; k < NAMES; ++k) {
                if (!isLast(k) && (i == NAMES || names[k].count <= names[i].count)) {
                    i = k;
                }
            }
            if (i == NAMES) {
                return;
            }
        }
        names[i] = Known{};
        copyName(names[i].name, name);
    }
    names[i].count = names[i].count + 1;
    copyName(last[player], name);
}

uint32_t KnownNames::count(const char* name) const {
    const uint8_t i = find(name);
    return i == NAMES ? 0 : names[i].count;
}

uint8_t KnownNames::find(const char* name) const {
    for (uint8_t i = 0; i < used; ++i) {
        if (strcmp(names[i].name, name) == 0) {
            return i;
        }
    }
    return NAMES;
}

bool KnownNames::isLast(uint8_t index) const {
    for (const char* name : last) {
        if (strcmp(names[index].name, name) == 0) {
            return true;
        }
    }
    return false;
}
