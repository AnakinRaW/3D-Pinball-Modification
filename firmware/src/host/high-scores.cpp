#include "host/high-scores.h"
#include "components/yaml-tree.h"
#include "logging/debug-log.h"
#include <Arduino.h>
#include <stdio.h>
#include <string.h>

namespace {

constexpr char SCORES_KEY[] = "scores";
constexpr char LISTS_KEY[] = "lists";
constexpr char ENTRIES_KEY[] = "entries";
constexpr char ORDER_KEY[] = "order";
constexpr char TIME_ORDER[] = "time";   // the order of a list of times
constexpr char NAMES_KEY[] = "names";
constexpr char LAST_KEY[] = "last";
constexpr char NAME_KEY[] = "name";
constexpr char SCORE_KEY[] = "score";
constexpr char TIME_KEY[] = "time";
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
// A list under its key holds the key's section, its order, the list of entries, three entries per
// place, the list of champions and four entries per champion.
constexpr uint16_t LIST_ENTRIES = 3 + 3 * HighScoreList::PLACES + 1 + 4 * HighScoreList::CATEGORIES;
static_assert(sizeof SCORE_KEY >= sizeof TIME_KEY, "a score's name takes the most room");
constexpr size_t LIST_TEXT_BYTES =
    HighScoreList::KEY_BYTES + sizeof ORDER_KEY + sizeof TIME_ORDER + sizeof ENTRIES_KEY +
    HighScoreList::PLACES * (sizeof NAME_KEY + sizeof SCORE_KEY + NAME_BYTES + VALUE_BYTES) +
    sizeof CHAMPIONS_KEY +
    HighScoreList::CATEGORIES * (sizeof TITLE_KEY + HighScoreList::TITLE_BYTES + sizeof NAME_KEY +
                                 NAME_BYTES + sizeof VALUE_KEY + VALUE_BYTES);
// highscores.yml holds its top, the section of lists and every list, or one list at its top.
constexpr uint16_t SCORES_ENTRIES = 2 + HighScoreList::LISTS * LIST_ENTRIES;
constexpr size_t SCORES_TEXT_BYTES = sizeof LISTS_KEY + HighScoreList::LISTS * LIST_TEXT_BYTES;
// The tree takes the larger of both files.
constexpr uint16_t TREE_ENTRIES = NAMES_ENTRIES > SCORES_ENTRIES ? NAMES_ENTRIES : SCORES_ENTRIES;
constexpr size_t TREE_TEXT_BYTES =
    NAMES_TEXT_BYTES > SCORES_TEXT_BYTES ? NAMES_TEXT_BYTES : SCORES_TEXT_BYTES;

// The lists of a game take more room than RAM2 can spare, and a file's read waits for the card
// anyway.
EXTMEM YamlTree::Entry treeEntries[TREE_ENTRIES];
EXTMEM char treeText[TREE_TEXT_BYTES];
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

/// Parses the text of highscores.yml into the tree, whose names may be a list's key with a dot.
FileRead parseScores(const char* yaml, size_t bytes) {
    HeapCheck check;
    if (!tree.parse(yaml, bytes, check, YamlTree::Names::EVENTS)) {
        return check.noHeap ? FileRead::NO_HEAP : FileRead::BROKEN;
    }
    return FileRead::READ;
}

/// Gets an entry of a section by its name, NONE where there is none.
YamlTree::Id childOf(YamlTree::Id section, const char* name) {
    return tree.child(section, name, strlen(name));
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

void HighScoreList::clear(ScoreKind kind, const char* key) {
    clear();
    time = kind == ScoreKind::TIME;
    snprintf(setup, sizeof setup, "%s", key);
}

FileRead HighScoreList::read(const char* yaml, size_t bytes, const ScoreKeys& keys) {
    clear();
    const FileRead result = parseScores(yaml, bytes);
    if (result != FileRead::READ) {
        return result;
    }
    const YamlTree::Id lists = childOf(tree.root(), LISTS_KEY);
    if (lists != YamlTree::NONE) {
        if (tree.kind(lists) != YamlTree::Kind::SECTION) {
            return FileRead::BROKEN;
        }
        const YamlTree::Id s = setup[0] == '\0' ? YamlTree::NONE : childOf(lists, setup);
        if (s != YamlTree::NONE) {
            readSection(s, ENTRIES_KEY);
        }
        return FileRead::READ;
    }
    const YamlTree::Id scores = childOf(tree.root(), SCORES_KEY);
    if (scores == YamlTree::NONE || tree.kind(scores) != YamlTree::Kind::LIST) {
        return FileRead::BROKEN;
    }
    if (strcmp(setup, keys.first()) == 0) {
        readSection(tree.root(), SCORES_KEY);
    }
    return FileRead::READ;
}

uint8_t HighScoreList::listsIn(const char* yaml, size_t bytes, const ScoreKeys& keys, Listed* out,
                               uint8_t room) {
    if (room == 0 || parseScores(yaml, bytes) != FileRead::READ) {
        return 0;
    }
    const YamlTree::Id lists = childOf(tree.root(), LISTS_KEY);
    if (lists == YamlTree::NONE) {
        if (childOf(tree.root(), SCORES_KEY) == YamlTree::NONE) {
            return 0;
        }
        out[0] = Listed{};
        snprintf(out[0].key, sizeof out[0].key, "%s", keys.first());
        return 1;
    }
    if (tree.kind(lists) != YamlTree::Kind::SECTION) {
        return 0;
    }
    uint8_t n = 0;
    for (YamlTree::Id s = tree.first(lists); s != YamlTree::NONE && n < room; s = tree.next(s)) {
        const char* key = tree.name(s);
        if (key == nullptr || strlen(key) >= KEY_BYTES || !keys.keeps(key)) {
            continue;
        }
        const char* order = valueOf(s, ORDER_KEY);
        out[n] = Listed{};
        snprintf(out[n].key, sizeof out[n].key, "%s", key);
        out[n].time = order != nullptr && strcmp(order, TIME_ORDER) == 0;
        n = uint8_t(n + 1);
    }
    return n;
}

void HighScoreList::readSection(YamlTree::Id section, const char* entriesKey) {
    const char* order = valueOf(section, ORDER_KEY);
    if ((order != nullptr && strcmp(order, TIME_ORDER) == 0) != time) {
        DEBUG_LOG("HighScoreList::read: the list of %s keeps another order, so it reads empty\n",
                  setup);
        return;
    }
    const YamlTree::Id list = childOf(section, entriesKey);
    if (list == YamlTree::NONE || tree.kind(list) != YamlTree::Kind::LIST) {
        return;
    }
    const char* valueKey = time ? TIME_KEY : SCORE_KEY;
    for (YamlTree::Id e = tree.first(list); e != YamlTree::NONE; e = tree.next(e)) {
        const char* name = valueOf(e, NAME_KEY);
        const char* digits = valueOf(e, valueKey);
        int64_t value = 0;
        if (name == nullptr || digits == nullptr || !readValue(digits, value) ||
            (!isName(name) && strcmp(name, SKIPPED) != 0)) {
            DEBUG_LOG("HighScoreList::read: an entry on line %u left out\n",
                      unsigned(tree.line(e)));
            continue;
        }
        // Each entry goes below the ones at least as good, so the list stands sorted.
        const uint8_t at = placeOf(value);
        if (at >= PLACES) {
            continue;
        }
        const uint8_t last = used < PLACES ? used : uint8_t(PLACES - 1);
        for (uint8_t i = last; i > at; --i) {
            entries[i] = entries[i - 1];
        }
        entries[at] = Entry{};
        copyName(entries[at].name, name);
        entries[at].score = value;
        used = used < PLACES ? uint8_t(used + 1) : used;
    }
    if (!time) {
        readChampions(section);
    }
}

void HighScoreList::readChampions(YamlTree::Id section) {
    const YamlTree::Id list = childOf(section, CHAMPIONS_KEY);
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

bool HighScoreList::write(const char* file, size_t fileBytes, const ScoreKeys& keys, char* out,
                          size_t room, size_t& bytes) const {
    tree.clear();
    if (setup[0] == '\0') {
        return writeSection(tree.root(), SCORES_KEY) && tree.write(out, room, bytes);
    }
    if (fileBytes > 0 && parseScores(file, fileBytes) != FileRead::READ) {
        return false;
    }
    YamlTree::Id lists = childOf(tree.root(), LISTS_KEY);
    if (lists != YamlTree::NONE && tree.kind(lists) == YamlTree::Kind::SECTION) {
        // The file keeps the lists under the keys the game still keeps, but the one this list
        // replaces.
        for (YamlTree::Id e = tree.first(tree.root()); e != YamlTree::NONE;) {
            const YamlTree::Id next = tree.next(e);
            if (e != lists) {
                tree.remove(e);
            }
            e = next;
        }
        for (YamlTree::Id e = tree.first(lists); e != YamlTree::NONE;) {
            const YamlTree::Id next = tree.next(e);
            if (strcmp(tree.name(e), setup) == 0 || !keys.keeps(tree.name(e))) {
                DEBUG_LOG("HighScoreList::write: the list of %s left out\n", tree.name(e));
                tree.remove(e);
            }
            e = next;
        }
    } else {
        // A file of one list holds the list of the first setup, which moves under its key.
        const char* first = keys.first();
        const YamlTree::Id scores = childOf(tree.root(), SCORES_KEY);
        const bool moves = lists == YamlTree::NONE && scores != YamlTree::NONE &&
                           tree.kind(scores) == YamlTree::Kind::LIST && first[0] != '\0' &&
                           strcmp(first, setup) != 0 && keys.keeps(first);
        HighScoreList old;
        old.clear(ScoreKind::SCORE, first);
        if (moves) {
            old.readSection(tree.root(), SCORES_KEY);
        }
        tree.clear();
        lists = tree.add(tree.root(), LISTS_KEY, strlen(LISTS_KEY), YamlTree::Kind::SECTION);
        if (lists == YamlTree::NONE) {
            return false;
        }
        if (old.used > 0 || old.categories > 0) {
            const YamlTree::Id s = tree.add(lists, first, strlen(first), YamlTree::Kind::SECTION,
                                            YamlTree::Names::EVENTS);
            if (s == YamlTree::NONE || !old.writeSection(s, ENTRIES_KEY)) {
                return false;
            }
        }
    }
    const YamlTree::Id s =
        tree.add(lists, setup, strlen(setup), YamlTree::Kind::SECTION, YamlTree::Names::EVENTS);
    return s != YamlTree::NONE && writeSection(s, ENTRIES_KEY) && tree.write(out, room, bytes);
}

bool HighScoreList::writeSection(YamlTree::Id section, const char* entriesKey) const {
    if (time) {
        const YamlTree::Id o =
            tree.add(section, ORDER_KEY, strlen(ORDER_KEY), YamlTree::Kind::VALUE);
        if (o == YamlTree::NONE || !tree.setText(o, TIME_ORDER)) {
            return false;
        }
    }
    const YamlTree::Id list =
        tree.add(section, entriesKey, strlen(entriesKey), YamlTree::Kind::LIST);
    if (list == YamlTree::NONE) {
        return false;
    }
    for (uint8_t i = 0; i < used; ++i) {
        if (!addPair(list, entries[i].name, time ? TIME_KEY : SCORE_KEY,
                     uint64_t(entries[i].score))) {
            return false;
        }
    }
    return categories == 0 || writeChampions(section);
}

bool HighScoreList::writeChampions(YamlTree::Id section) const {
    const YamlTree::Id list =
        tree.add(section, CHAMPIONS_KEY, strlen(CHAMPIONS_KEY), YamlTree::Kind::LIST);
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

uint8_t HighScoreList::placeOf(int64_t value) const {
    uint8_t at = used;
    while (at > 0 && (time ? entries[at - 1].score > value : entries[at - 1].score < value)) {
        --at;
    }
    return at;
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
        const int64_t value = scores[p];
        if (time ? value < 0 : value <= 0) {
            continue;
        }
        const uint8_t at = placeOf(value);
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
        entries[at].score = value;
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
    if (time) {
        DEBUG_LOG("HighScoreList::enterChampion: a list of times keeps no champions\n");
        return false;
    }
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
