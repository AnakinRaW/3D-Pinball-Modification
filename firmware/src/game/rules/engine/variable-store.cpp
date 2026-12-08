#include "variable-store.h"
#include "components/yaml-tree.h"
#include "logging/debug-log.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

namespace {

constexpr size_t NUMBER_BYTES = 12;   // the characters of an int32_t with its sign and 0 byte
constexpr size_t NAME_BYTES = 32;     // a machine variable's name in the file, a decision
constexpr unsigned SHIFT_A = 13;      // xorshift32's shifts, Marsaglia, "Xorshift RNGs"
constexpr unsigned SHIFT_B = 17;
constexpr unsigned SHIFT_C = 5;
constexpr unsigned WORD_BITS = 32;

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

/// Reads a whole number in the range of an int32_t.
bool readWhole(const char* text, int32_t& v) {
    double d = 0;
    if (!YamlTree::readNumber(text, d) || d != floor(d) || d < INT32_MIN || d > INT32_MAX) {
        return false;
    }
    v = static_cast<int32_t>(d);
    return true;
}

int32_t saturate(int64_t v) {
    if (v > INT32_MAX) {
        return INT32_MAX;
    }
    if (v < INT32_MIN) {
        return INT32_MIN;
    }
    return static_cast<int32_t>(v);
}

/// Adds a value of a number to a section or a list.
bool addNumber(YamlTree::Id parent, const char* name, int32_t v) {
    const YamlTree::Id id = tree.add(parent, name, strlen(name), YamlTree::Kind::VALUE);
    char digits[NUMBER_BYTES];
    snprintf(digits, sizeof digits, "%ld", static_cast<long>(v));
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

uint8_t VariableStore::declare(const char* name, Scope scope, int32_t start, uint8_t size) {
    if (find(name, strlen(name)) != NONE || size == 0 || size > LIST_MAX || declared >= VARIABLES ||
        slots + size > SLOTS || (scope == Scope::MACHINE && machineSlots + size > MACHINE_SLOTS)) {
        DEBUG_LOG("VariableStore::declare: %s refused\n", name);
        return NONE;
    }
    Variable& v = variables[declared];
    v = Variable{};
    v.name = name;
    v.start = start;
    v.slot = slots;
    v.size = size;
    v.scope = scope;
    for (uint8_t i = 0; i < size; ++i) {
        owner[slots + i] = declared;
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

bool VariableStore::multiply(uint8_t variable, uint8_t by) {
    if (variable >= declared || by >= declared || variables[by].size != 1) {
        DEBUG_LOG("VariableStore::multiply: no such variable or a list\n");
        return false;
    }
    variables[variable].times = by;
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
            values[s][p] = v.start;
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
            values[s][up] = v.start;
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
        lv_subject_set_int(subjects[i], get(subjectSlot[i]));
    }
}

uint8_t VariableStore::column(uint16_t slot, uint8_t player) const {
    const Scope scope = variables[owner[slot]].scope;
    return scope == Scope::PLAYER || scope == Scope::BALL ? player : 0;
}

int32_t VariableStore::get(uint16_t slot, uint8_t player) const {
    if (slot >= slots || player >= PLAYERS) {
        return 0;
    }
    return values[slot][column(slot, player)];
}

void VariableStore::set(uint16_t slot, int32_t value) {
    if (slot >= slots) {
        return;
    }
    values[slot][column(slot, up)] = value;
    show(slot);
}

void VariableStore::add(uint16_t slot, int32_t value) {
    if (slot >= slots) {
        return;
    }
    const uint8_t times = variables[owner[slot]].times;
    const int64_t factor = times == NONE ? 1 : get(variables[times].slot);
    const int64_t added = saturate(int64_t(value) * factor);
    set(slot, saturate(int64_t(get(slot)) + added));
}

int32_t VariableStore::random(int32_t low, int32_t high) {
    if (high < low) {
        const int32_t t = low;
        low = high;
        high = t;
    }
    state ^= state << SHIFT_A;
    state ^= state >> SHIFT_B;
    state ^= state << SHIFT_C;
    // Scaling the draw onto the range, rather than taking a remainder, keeps every number about
    // equally likely.
    const uint64_t span = uint64_t(int64_t(high) - low) + 1;
    return static_cast<int32_t>(int64_t(low) + int64_t((uint64_t(state) * span) >> WORD_BITS));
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
    lv_subject_t* s = lv_subject_create(LV_SUBJECT_TYPE_INT);
    if (s == nullptr) {
        DEBUG_LOG("VariableStore::subject: LVGL's heap is full\n");
        return nullptr;
    }
    lv_subject_set_int(s, get(slot));
    subjects[subjectCount] = s;
    subjectSlot[subjectCount++] = slot;
    return s;
}

void VariableStore::show(uint16_t slot) {
    for (uint8_t i = 0; i < subjectCount; ++i) {
        if (subjectSlot[i] == slot) {
            lv_subject_set_int(subjects[i], get(slot));
        }
    }
}

MachineRead VariableStore::readMachine(const char* yaml, size_t bytes) {
    HeapCheck check;
    if (!tree.parse(yaml, bytes, check)) {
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
        int32_t n = 0;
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
