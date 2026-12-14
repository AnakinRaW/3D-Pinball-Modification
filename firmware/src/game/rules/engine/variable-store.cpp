#include "variable-store.h"
#include "components/yaml-tree.h"
#include "game/rules/engine/saturating.h"
#include "logging/debug-log.h"
#include <string.h>

namespace {

constexpr size_t NUMBER_BYTES = VariableStore::DIGITS_BYTES;
constexpr size_t NAME_BYTES = 32;   // a machine variable's name in the file, a decision
constexpr unsigned SHIFT_A = 13;    // xorshift32's shifts, Marsaglia, "Xorshift RNGs"
constexpr unsigned SHIFT_B = 17;
constexpr unsigned SHIFT_C = 5;
constexpr unsigned WORD_BITS = 32;
constexpr uint64_t WORD_MASK = UINT32_MAX;
constexpr uint64_t DECIMAL = 10;   // the base of a number's digits

// The tree holds the file's top, each machine variable and each entry of a list.
constexpr uint16_t TREE_ENTRIES = 1 + 2 * VariableStore::MACHINE_SLOTS;
constexpr size_t TREE_TEXT_BYTES = VariableStore::MACHINE_SLOTS * (NAME_BYTES + NUMBER_BYTES);

YamlTree::Entry treeEntries[TREE_ENTRIES];
char treeText[TREE_TEXT_BYTES];
// The main loop reads and writes the file of one game at a time, so every store shares the tree.
YamlTree tree(treeEntries, TREE_ENTRIES, treeText, sizeof treeText);

/// Notes whether the parse found no room on the heap, which it reports at line 0.
struct HeapCheck : YamlTree::Report {
    void found(const YamlTree::Problem& problem) override {
        DEBUG_LOG("machine variables: line %lu: %s\n", static_cast<unsigned long>(problem.line),
                  problem.text);
        noHeap = noHeap || (problem.broken && problem.line == 0);
    }

    bool noHeap = false;
};

/// Reads a whole number of decimal digits with an optional minus sign, in the range of an int64_t.
bool readWhole(const char* text, int64_t& v) {
    const bool negative = *text == '-';
    text += negative ? 1 : 0;
    if (*text < '0' || *text > '9') {
        return false;
    }
    // The digits gather as the magnitude, which reaches one past INT64_MAX for INT64_MIN.
    const uint64_t limit = negative ? uint64_t(INT64_MAX) + 1 : uint64_t(INT64_MAX);
    uint64_t magnitude = 0;
    for (; *text >= '0' && *text <= '9'; ++text) {
        const uint64_t digit = uint64_t(*text - '0');
        if (magnitude > (limit - digit) / DECIMAL) {
            return false;
        }
        magnitude = magnitude * DECIMAL + digit;
    }
    if (*text != '\0') {
        return false;
    }
    v = negative ? int64_t(0 - magnitude) : int64_t(magnitude);
    return true;
}

/// Writes a number as decimal digits with a minus sign where it is negative.
///
/// The C library of the Teensy's toolchain need not format a 64-bit number, so the digits are
/// written here.
void writeWhole(int64_t v, char (&out)[NUMBER_BYTES]) {
    char reversed[NUMBER_BYTES];
    size_t n = 0;
    // The magnitude of INT64_MIN fits an unsigned number only.
    uint64_t magnitude = v < 0 ? 0 - uint64_t(v) : uint64_t(v);
    do {
        reversed[n++] = static_cast<char>('0' + magnitude % DECIMAL);
        magnitude /= DECIMAL;
    } while (magnitude > 0 && n < NUMBER_BYTES - 1);
    size_t at = 0;
    if (v < 0) {
        out[at++] = '-';
    }
    while (n > 0 && at < NUMBER_BYTES - 1) {
        out[at++] = reversed[--n];
    }
    out[at] = '\0';
}

/// Gets the upper 64 bits of the 128-bit product of two numbers, from four products of 32 bits.
uint64_t multiplyHigh(uint64_t a, uint64_t b) {
    const uint64_t low = (a & WORD_MASK) * (b & WORD_MASK);
    const uint64_t crossA = (a >> WORD_BITS) * (b & WORD_MASK);
    const uint64_t crossB = (a & WORD_MASK) * (b >> WORD_BITS);
    const uint64_t high = (a >> WORD_BITS) * (b >> WORD_BITS);
    const uint64_t carry =
        ((low >> WORD_BITS) + (crossA & WORD_MASK) + (crossB & WORD_MASK)) >> WORD_BITS;
    return high + (crossA >> WORD_BITS) + (crossB >> WORD_BITS) + carry;
}

/// Adds a value of a number to a section or a list.
bool addNumber(YamlTree::Id parent, const char* name, int64_t v) {
    const YamlTree::Id id = tree.add(parent, name, strlen(name), YamlTree::Kind::VALUE);
    char digits[NUMBER_BYTES];
    writeWhole(v, digits);
    return id != YamlTree::NONE && tree.setText(id, digits);
}

}   // namespace

void VariableStore::clear() {
    for (uint8_t i = 0; i < subjectCount; ++i) {
        lv_subject_delete(subjects[i]);
        subjects[i] = nullptr;
    }
    subjectCount = 0;
    declared = 0;
    slots = 0;
    machineSlots = 0;
    up = 0;
}

const char* VariableStore::refusal(const char* name, Scope scope, uint8_t size) const {
    if (find(name, strlen(name)) != NONE) {
        return "declared twice";
    }
    if (size == 0 || size > LIST_MAX) {
        return "a size from 1 to 16 expected";
    }
    if (declared >= VARIABLES) {
        return "past the 128 variables a game keeps";
    }
    if (slots + size > SLOTS) {
        return "past the 256 numbers the variables of a game keep";
    }
    if (scope == Scope::MACHINE && machineSlots + size > MACHINE_SLOTS) {
        return "past the 64 numbers the machine variables keep";
    }
    return nullptr;
}

uint8_t VariableStore::declare(const char* name, Scope scope, int64_t start, uint8_t size) {
    const char* refused = refusal(name, scope, size);
    if (refused != nullptr) {
        DEBUG_LOG("VariableStore::declare: %s refused, %s\n", name, refused);
        return NONE;
    }
    Variable& v = variables[declared];
    v = Variable{};
    v.name = name;
    v.slot = slots;
    v.size = size;
    v.scope = scope;
    for (uint8_t i = 0; i < size; ++i) {
        owner[slots + i] = declared;
        starts[slots + i] = start;
        for (uint8_t p = 0; p < PLAYERS; ++p) {
            values[slots + i][p] = start;
        }
    }
    slots = static_cast<uint16_t>(slots + size);
    if (scope == Scope::MACHINE) {
        machineSlots = static_cast<uint8_t>(machineSlots + size);
    }
    return declared++;
}

bool VariableStore::setStart(uint8_t variable, uint8_t entry, int64_t value) {
    if (variable >= declared || entry >= variables[variable].size) {
        DEBUG_LOG("VariableStore::setStart: no such variable or entry\n");
        return false;
    }
    const auto s = static_cast<uint16_t>(variables[variable].slot + entry);
    starts[s] = value;
    for (uint8_t p = 0; p < PLAYERS; ++p) {
        values[s][p] = value;
    }
    return true;
}

bool VariableStore::restart(uint8_t variable) {
    if (variable >= declared) {
        DEBUG_LOG("VariableStore::restart: no such variable\n");
        return false;
    }
    const Variable& v = variables[variable];
    for (uint8_t i = 0; i < v.size; ++i) {
        const auto s = static_cast<uint16_t>(v.slot + i);
        set(s, starts[s]);
    }
    return true;
}

bool VariableStore::multiply(uint8_t variable, uint8_t by, int64_t per) {
    if (variable >= declared || by >= declared || variables[by].size != 1 || per < 1) {
        DEBUG_LOG("VariableStore::multiply: no such variable, a list or per below 1\n");
        return false;
    }
    variables[variable].times = by;
    variables[variable].per = per;
    return true;
}

uint8_t VariableStore::find(const char* name, size_t length) const {
    for (uint8_t i = 0; i < declared; ++i) {
        if (strlen(variables[i].name) == length && strncmp(variables[i].name, name, length) == 0) {
            return i;
        }
    }
    return NONE;
}

void VariableStore::startGame(uint32_t seed) {
    for (uint16_t s = 0; s < slots; ++s) {
        const Variable& v = variables[owner[s]];
        if (v.scope == Scope::MACHINE) {
            continue;
        }
        for (uint8_t p = 0; p < PLAYERS; ++p) {
            values[s][p] = starts[s];
        }
    }
    // xorshift32 never leaves 0, so a seed of 0 starts at 1.
    state = seed == 0 ? 1 : seed;
    setPlayer(0);
}

void VariableStore::startBall() {
    for (uint16_t s = 0; s < slots; ++s) {
        const Variable& v = variables[owner[s]];
        if (v.scope == Scope::BALL) {
            values[s][up] = starts[s];
            show(s);
        }
    }
}

void VariableStore::setPlayer(uint8_t player) {
    if (player >= PLAYERS) {
        DEBUG_LOG("VariableStore::setPlayer: player %u refused\n", unsigned(player));
        return;
    }
    up = player;
    for (uint8_t i = 0; i < subjectCount; ++i) {
        showIn(i);
    }
}

uint8_t VariableStore::column(uint16_t slot, uint8_t player) const {
    const Scope scope = variables[owner[slot]].scope;
    return scope == Scope::PLAYER || scope == Scope::BALL ? player : 0;
}

int64_t VariableStore::get(uint16_t slot, uint8_t player) const {
    if (slot >= slots || player >= PLAYERS) {
        return 0;
    }
    return values[slot][column(slot, player)];
}

void VariableStore::set(uint16_t slot, int64_t value) {
    if (slot >= slots) {
        return;
    }
    values[slot][column(slot, up)] = value;
    show(slot);
}

void VariableStore::set(uint16_t slot, uint8_t player, int64_t value) {
    if (slot >= slots || player >= PLAYERS) {
        return;
    }
    values[slot][column(slot, player)] = value;
    show(slot);
}

void VariableStore::add(uint16_t slot, int64_t value) {
    if (slot >= slots) {
        return;
    }
    const Variable& v = variables[owner[slot]];
    int64_t added = value;
    if (multiplies && v.times != NONE) {
        added = saturatingDivide(saturatingMultiply(value, get(variables[v.times].slot)), v.per);
    }
    set(slot, saturatingAdd(get(slot), added));
}

int64_t VariableStore::random(int64_t low, int64_t high) {
    if (high < low) {
        const int64_t t = low;
        low = high;
        high = t;
    }
    // The span is counted in unsigned numbers, where the widest range wraps to 0 for 2^64.
    const uint64_t span = uint64_t(high) - uint64_t(low) + 1;
    uint64_t draw = nextWord();
    // Scaling the draw onto the range, rather than taking a remainder, keeps every number about
    // equally likely. A range of up to 2^32 numbers takes one word of the generator, a wider one
    // takes two.
    if (span != 0 && span <= uint64_t(UINT32_MAX) + 1) {
        return int64_t(uint64_t(low) + ((draw * span) >> WORD_BITS));
    }
    draw = (draw << WORD_BITS) | nextWord();
    const uint64_t offset = span == 0 ? draw : multiplyHigh(draw, span);
    return int64_t(uint64_t(low) + offset);
}

uint32_t VariableStore::nextWord() {
    state ^= state << SHIFT_A;
    state ^= state >> SHIFT_B;
    state ^= state << SHIFT_C;
    return state;
}

lv_subject_t* VariableStore::subject(uint16_t slot) {
    if (slot >= slots) {
        return nullptr;
    }
    for (uint8_t i = 0; i < subjectCount; ++i) {
        if (subjectSlot[i] == slot) {
            return subjects[i];
        }
    }
    if (subjectCount >= SUBJECTS) {
        DEBUG_LOG("VariableStore::subject: all %u subjects taken\n", unsigned(SUBJECTS));
        return nullptr;
    }
    lv_subject_t* s = lv_subject_create(LV_SUBJECT_TYPE_STRING);
    if (s == nullptr) {
        DEBUG_LOG("VariableStore::subject: LVGL's heap is full\n");
        return nullptr;
    }
    // The digits lie in the store, so a subject takes no further room from LVGL's heap.
    lv_subject_set_string_buffer_static(s, subjectDigits[subjectCount], nullptr, DIGITS_BYTES);
    subjects[subjectCount] = s;
    subjectSlot[subjectCount] = slot;
    showIn(subjectCount++);
    return s;
}

void VariableStore::show(uint16_t slot) {
    for (uint8_t i = 0; i < subjectCount; ++i) {
        if (subjectSlot[i] == slot) {
            showIn(i);
        }
    }
}

void VariableStore::showIn(uint8_t subject) {
    char digits[DIGITS_BYTES];
    writeWhole(get(subjectSlot[subject]), digits);
    lv_subject_set_string(subjects[subject], digits);
}

MachineRead VariableStore::readMachine(const char* yaml, size_t bytes) {
    HeapCheck check;
    if (!tree.parse(yaml, bytes, check, YamlTree::Names::WORDS)) {
        return check.noHeap ? MachineRead::NO_HEAP : MachineRead::BROKEN;
    }
    uint16_t leftOut = 0;
    for (YamlTree::Id e = tree.first(tree.root()); e != YamlTree::NONE; e = tree.next(e)) {
        const char* name = tree.name(e);
        const uint8_t id = find(name, strlen(name));
        if (id == NONE || variables[id].scope != Scope::MACHINE) {
            ++leftOut;
            continue;
        }
        const Variable& v = variables[id];
        int64_t n = 0;
        if (tree.kind(e) == YamlTree::Kind::VALUE && v.size == 1 && readWhole(tree.text(e), n)) {
            values[v.slot][0] = n;
            show(v.slot);
            continue;
        }
        if (tree.kind(e) != YamlTree::Kind::LIST) {
            ++leftOut;
            continue;
        }
        uint8_t i = 0;
        for (YamlTree::Id item = tree.first(e); item != YamlTree::NONE; item = tree.next(item)) {
            if (i < v.size && tree.kind(item) == YamlTree::Kind::VALUE &&
                readWhole(tree.text(item), n)) {
                values[v.slot + i][0] = n;
                show(static_cast<uint16_t>(v.slot + i));
            } else {
                ++leftOut;
            }
            ++i;
        }
    }
    if (leftOut > 0) {
        DEBUG_LOG("VariableStore::readMachine: %u entries left out\n", unsigned(leftOut));
    }
    return MachineRead::READ;
}

bool VariableStore::writeMachine(char* out, size_t room, size_t& bytes) const {
    tree.clear();
    for (uint8_t i = 0; i < declared; ++i) {
        const Variable& v = variables[i];
        if (v.scope != Scope::MACHINE) {
            continue;
        }
        if (v.size == 1) {
            if (!addNumber(tree.root(), v.name, values[v.slot][0])) {
                return false;
            }
            continue;
        }
        const YamlTree::Id list =
            tree.add(tree.root(), v.name, strlen(v.name), YamlTree::Kind::LIST);
        if (list == YamlTree::NONE) {
            return false;
        }
        for (uint8_t e = 0; e < v.size; ++e) {
            if (!addNumber(list, "", values[v.slot + e][0])) {
                return false;
            }
        }
    }
    return tree.write(out, room, bytes);
}
