#include "host/setup-texts.h"
#include <ctype.h>
#include <stdio.h>
#include <string.h>

namespace {

constexpr char JOIN[] = " \xC2\xB7 ";   // a middle dot between two parts
constexpr char CHOICE_MARK = '.';       // game-interpreter.cpp: "option.choice"
constexpr char VALUE_MARK = '=';        // game-interpreter.cpp: "setting=value"
constexpr char PART_END = ' ';          // game-interpreter.cpp: the parts of a key

/// Appends a part to a text, with the middle dot before it where the text holds a part, in
/// capitals where @p upper is set. A part that does not fit whole is left out.
// Gets where a mark first stands among the first characters of a part, nullptr where it does not.
const char* markIn(const char* part, size_t length, char mark) {
    for (size_t i = 0; i < length; ++i) {
        if (part[i] == mark) {
            return part + i;
        }
    }
    return nullptr;
}

void append(char (&out)[setupTexts::TEXT_BYTES], const char* part, size_t length, bool upper) {
    const size_t at = strlen(out);
    const size_t join = at == 0 ? 0 : sizeof JOIN - 1;
    if (at + join + length >= sizeof out) {
        return;
    }
    memcpy(out + at, JOIN, join);
    for (size_t i = 0; i < length; ++i) {
        const char c = part[i];
        out[at + join + i] = upper ? char(toupper(static_cast<unsigned char>(c))) : c;
    }
    out[at + join + length] = '\0';
}

/// Appends the label of an option's choice that a part "option.choice" names, or the part.
void appendChoice(const Game& game, char (&out)[setupTexts::TEXT_BYTES], const char* part,
                  size_t length, size_t mark) {
    for (uint8_t o = 0; o < game.optionCount(); ++o) {
        GameOption option;
        if (!game.option(o, option) || option.name == nullptr || strlen(option.name) != mark ||
            strncmp(option.name, part, mark) != 0) {
            continue;
        }
        for (uint8_t c = 0; c < option.choices; ++c) {
            GameChoice choice;
            if (game.choice(o, c, choice) && choice.name != nullptr && choice.label != nullptr &&
                strlen(choice.name) == length - mark - 1 &&
                strncmp(choice.name, part + mark + 1, length - mark - 1) == 0) {
                append(out, choice.label, strlen(choice.label), false);
                return;
            }
        }
    }
    append(out, part, length, true);
}

/// Appends a setting's label and its value that a part "setting=value" names, or the part.
void appendSetting(const Game& game, char (&out)[setupTexts::TEXT_BYTES], const char* part,
                   size_t length, size_t mark) {
    for (uint8_t i = 0; i < game.settingCount(); ++i) {
        GameSetting setting;
        if (!game.setting(i, setting) || setting.name == nullptr || setting.label == nullptr ||
            strlen(setting.name) != mark || strncmp(setting.name, part, mark) != 0) {
            continue;
        }
        char text[setupTexts::TEXT_BYTES];
        snprintf(text, sizeof text, "%s %.*s", setting.label, int(length - mark - 1),
                 part + mark + 1);
        append(out, text, strlen(text), true);
        return;
    }
    append(out, part, length, true);
}

}   // namespace

namespace setupTexts {

void changedChoices(const Game& game, char (&out)[TEXT_BYTES]) {
    out[0] = '\0';
    for (uint8_t o = 0; o < game.optionCount(); ++o) {
        GameOption option;
        GameChoice choice;
        const uint8_t picked = game.pick(o);
        if (!game.option(o, option) || picked == option.start || !game.choice(o, picked, choice) ||
            choice.label == nullptr) {
            continue;
        }
        append(out, choice.label, strlen(choice.label), false);
    }
}

bool settingsChanged(const Game& game) {
    for (uint8_t i = 0; i < game.settingCount(); ++i) {
        GameSetting setting;
        if (game.setting(i, setting) && game.settingValue(i) != setting.start) {
            return true;
        }
    }
    return false;
}

void listName(const Game& game, const char* key, char (&out)[TEXT_BYTES]) {
    out[0] = '\0';
    const char* part = key;
    while (*part != '\0') {
        const char* end = strchr(part, PART_END);
        const size_t length = end != nullptr ? size_t(end - part) : strlen(part);
        const char* value = markIn(part, length, VALUE_MARK);
        const char* choice = markIn(part, length, CHOICE_MARK);
        if (value != nullptr) {
            appendSetting(game, out, part, length, size_t(value - part));
        } else if (choice != nullptr) {
            appendChoice(game, out, part, length, size_t(choice - part));
        } else if (length > 0) {
            append(out, part, length, true);
        }
        part = end != nullptr ? end + 1 : part + length;
    }
}

}   // namespace setupTexts
