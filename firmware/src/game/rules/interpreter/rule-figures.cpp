#include "rule-figures.h"
#include <inttypes.h>
#include <stdio.h>
#include <string.h>

constexpr uint32_t MS_PER_S = 1000;
constexpr size_t GROUP_DIGITS = 3;    // the digits between two commas of an amount
constexpr size_t FIGURE_BYTES = 32;   // the longest amount with its commas and its sign

namespace {

// Appends text to out at at, cut at size with its end.
void append(char* out, size_t size, size_t& at, const char* text, size_t length) {
    for (size_t i = 0; i < length && at + 1 < size; ++i) {
        out[at++] = text[i];
    }
    out[at] = '\0';
}

// Writes an amount with commas between its thousands, 2,500 for 2500.
void amount(int64_t value, char* to, size_t size) {
    char digits[FIGURE_BYTES];
    // The magnitude as unsigned, since -INT64_MIN does not fit an int64_t.
    const uint64_t magnitude = value < 0 ? uint64_t(0) - uint64_t(value) : uint64_t(value);
    snprintf(digits, sizeof digits, "%" PRIu64, magnitude);
    const size_t length = strlen(digits);
    size_t at = 0;
    if (value < 0 && at + 1 < size) {
        to[at++] = '-';
    }
    for (size_t i = 0; i < length && at + 1 < size; ++i) {
        if (i > 0 && (length - i) % GROUP_DIGITS == 0 && at + 1 < size) {
            to[at++] = ',';
        }
        to[at++] = digits[i];
    }
    to[at] = '\0';
}

// Writes a time as whole seconds, 30s, or as milliseconds, 500ms.
void duration(uint32_t ms, char* to, size_t size) {
    if (ms >= MS_PER_S && ms % MS_PER_S == 0) {
        snprintf(to, size, "%" PRIu32 "s", ms / MS_PER_S);
    } else {
        snprintf(to, size, "%" PRIu32 "ms", ms);
    }
}

bool named(const char* name, const char* text, size_t length) {
    return name != nullptr && strlen(name) == length && strncmp(name, text, length) == 0;
}

// Gets an object by its name: the mode's and the game's first, then another mode's.
const GameDefinition::Object* objectNamed(const GameDefinition& d, uint8_t mode, const char* name,
                                          size_t length) {
    for (uint8_t pass = 0; pass < 2; ++pass) {
        for (uint8_t i = 0; i < d.objectCount; ++i) {
            const GameDefinition::Object& o = d.objects[i];
            const bool near = o.mode == mode || o.mode == GameDefinition::GAME;
            if (near == (pass == 0) && named(o.name, name, length)) {
                return &o;
            }
        }
    }
    return nullptr;
}

// Writes an object's figure of a field, false where its kind shows no such figure.
bool objectFigure(const GameDefinition::Object& o, const char* field, size_t length, char* to,
                  size_t size) {
    const bool timed = o.kind == RuleKind::TIMER || o.kind == RuleKind::HURRY ||
                       o.kind == RuleKind::SEQUENCE || o.kind == RuleKind::COMBO ||
                       o.kind == RuleKind::CHOICE;
    if (named("time", field, length) && timed) {
        // A time from an expression shows the expression, whose value the game reads later.
        if (o.msLine != nullptr) {
            snprintf(to, size, "%s", o.msLine);
        } else {
            duration(o.ms, to, size);
        }
    } else if (named("tick", field, length) && o.kind == RuleKind::TIMER) {
        duration(o.tickMs, to, size);
    } else if (named("target", field, length) && o.kind == RuleKind::COUNTER) {
        if (o.line != nullptr) {
            snprintf(to, size, "%s", o.line);
        } else {
            amount(o.target, to, size);
        }
    } else if (named("count", field, length) && o.kind == RuleKind::AWARDS) {
        amount(o.target, to, size);
    } else if (named("from", field, length) && o.kind == RuleKind::HURRY) {
        if (o.line != nullptr) {
            snprintf(to, size, "%s", o.line);
        } else {
            amount(o.from, to, size);
        }
    } else if (named("to", field, length) && o.kind == RuleKind::HURRY) {
        if (o.toLine != nullptr) {
            snprintf(to, size, "%s", o.toLine);
        } else {
            amount(o.to, to, size);
        }
    } else {
        return false;
    }
    return true;
}

// Gets the start value of a variable, the one a picked choice gives where one does.
int64_t startOf(const GameDefinition& d, const uint8_t* picks, const GameDefinition::Variable& v) {
    for (uint8_t o = 0; o < d.optionCount; ++o) {
        const GameDefinition::Option& option = d.options[o];
        const uint8_t c =
            picks != nullptr && picks[o] < option.choiceCount ? picks[o] : option.start;
        const GameDefinition::Choice& choice = option.choices[c];
        for (uint8_t i = 0; i < choice.presetCount; ++i) {
            const GameDefinition::Preset& p = d.presets[choice.firstPreset + i];
            if (strcmp(p.variable, v.name) == 0) {
                return p.value;
            }
        }
    }
    return v.start;
}

// Writes the figure a name in braces gives, false where the rules lack it.
bool figure(const GameDefinition& d, const int32_t* settings, const uint8_t* picks, uint8_t mode,
            const char* name, size_t length, char* to, size_t size) {
    const char* dot = static_cast<const char*>(memchr(name, '.', length));
    if (dot == nullptr) {
        for (uint8_t i = 0; i < d.settingCount; ++i) {
            const GameDefinition::Setting& s = d.settings[i];
            if (!named(s.name, name, length)) {
                continue;
            }
            const int32_t value = settings != nullptr ? settings[i] : s.start;
            if (s.options.count > 0 && value >= 0 && uint32_t(value) < s.options.count) {
                snprintf(to, size, "%s", d.texts[s.options.first + uint16_t(value)]);
            } else {
                amount(value, to, size);
            }
            return true;
        }
        for (uint8_t i = 0; i < d.variableCount; ++i) {
            if (named(d.variables[i].name, name, length)) {
                amount(startOf(d, picks, d.variables[i]), to, size);
                return true;
            }
        }
        return false;
    }
    const size_t head = size_t(dot - name);
    const char* field = dot + 1;
    const size_t fieldLength = length - head - 1;
    const GameDefinition::Object* o = objectNamed(d, mode, name, head);
    if (o != nullptr && objectFigure(*o, field, fieldLength, to, size)) {
        return true;
    }
    for (uint8_t m = 0; m < d.modeCount; ++m) {
        if (named(d.modes[m].name, name, head) && named("timeout", field, fieldLength)) {
            if (d.modes[m].timeoutLine != nullptr) {
                snprintf(to, size, "%s", d.modes[m].timeoutLine);
            } else {
                duration(d.modes[m].timeoutMs, to, size);
            }
            return true;
        }
    }
    return false;
}

}   // namespace

void fillFigures(const GameDefinition& d, const int32_t* settings, const uint8_t* picks,
                 uint8_t mode, const char* text, char* out, size_t size) {
    size_t at = 0;
    out[0] = '\0';
    const char* rest = text;
    for (const char* open = strchr(rest, '{'); open != nullptr; open = strchr(rest, '{')) {
        append(out, size, at, rest, size_t(open - rest));
        const char* close = strchr(open, '}');
        if (close == nullptr) {
            // A brace without its end stays as written.
            rest = open;
            break;
        }
        char value[FIGURE_BYTES];
        if (figure(d, settings, picks, mode, open + 1, size_t(close - open - 1), value,
                   sizeof value)) {
            append(out, size, at, value, strlen(value));
        } else {
            append(out, size, at, open, size_t(close - open + 1));
        }
        rest = close + 1;
    }
    append(out, size, at, rest, strlen(rest));
}
