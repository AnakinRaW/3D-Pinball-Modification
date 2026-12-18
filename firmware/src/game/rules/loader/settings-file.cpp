#include "settings-file.h"
#include "logging/debug-log.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace {

/// The longest path of the file, its end included.
constexpr size_t PATH_BYTES = 96;   // /games/, an id of 31 characters and the file's name

/// The longest whole number a value holds, its sign and its end included.
constexpr size_t NUMBER_BYTES = 12;   // "-2147483648" and its end
constexpr int NUMBER_BASE = 10;

char text[SettingsFile::TEXT_BYTES];

/// Waits for a request to end.
bool finish(FileRequest& r, CardWait* wait) {
    while (wait != nullptr && r.status() == FileStatus::PENDING) {
        wait->waiting();
    }
    return r.wait();
}

/// Gets whether a character is a space or a tab.
bool blank(char c) {
    return c == ' ' || c == '\t';
}

/// Gets a text without the blanks around it, as a start and a length.
void trim(const char*& at, size_t& length) {
    while (length > 0 && blank(*at)) {
        ++at;
        --length;
    }
    while (length > 0 && (blank(at[length - 1]) || at[length - 1] == '\r')) {
        --length;
    }
}

/// Gets whether @p at, @p length characters long, spells @p word.
bool spells(const char* at, size_t length, const char* word) {
    return strlen(word) == length && strncmp(at, word, length) == 0;
}

/// Reads the value of a line into a setting, which keeps its value where the line gives none.
void take(const GameDefinition& d, const GameDefinition::Setting& s, const char* at, size_t length,
          int32_t& value) {
    if (length >= 2 && (at[0] == '"' || at[0] == '\'') && at[length - 1] == at[0]) {
        ++at;
        length -= 2;
    }
    for (uint16_t k = 0; k < s.options.count; ++k) {
        if (spells(at, length, d.texts[s.options.first + k])) {
            value = int32_t(k);
            return;
        }
    }
    if (s.options.count > 0 || length == 0 || length >= NUMBER_BYTES) {
        return;
    }
    char number[NUMBER_BYTES];
    memcpy(number, at, length);
    number[length] = '\0';
    char* end = nullptr;
    const long n = strtol(number, &end, NUMBER_BASE);
    if (*end == '\0' && n >= s.min && n <= s.max) {
        value = int32_t(n);
    }
}

/// The key the picked choices stand under.
constexpr const char* OPTIONS = "options";

/// Reads the choice of a line into an option, which keeps its pick where the line names none.
void pickChoice(const GameDefinition::Option& o, const char* at, size_t length, uint8_t& pick) {
    if (length >= 2 && (at[0] == '"' || at[0] == '\'') && at[length - 1] == at[0]) {
        ++at;
        length -= 2;
    }
    for (uint8_t c = 0; c < o.choiceCount; ++c) {
        if (spells(at, length, o.choices[c].name)) {
            pick = c;
            return;
        }
    }
}

}   // namespace

void SettingsFile::parse(const char* yaml, size_t bytes, const GameDefinition& d, int32_t* values,
                         uint8_t* picks) {
    for (uint8_t i = 0; i < d.settingCount; ++i) {
        values[i] = d.settings[i].start;
    }
    for (uint8_t i = 0; i < d.optionCount; ++i) {
        picks[i] = d.options[i].start;
    }
    bool inOptions = false;   // the lines stand under options:
    size_t at = 0;
    while (at < bytes) {
        size_t end = at;
        while (end < bytes && yaml[end] != '\n') {
            ++end;
        }
        const char* line = yaml + at;
        size_t length = end - at;
        at = end + 1;
        const char* comment = static_cast<const char*>(memchr(line, '#', length));
        if (comment != nullptr) {
            length = size_t(comment - line);
        }
        const char* colon = static_cast<const char*>(memchr(line, ':', length));
        if (colon == nullptr) {
            continue;
        }
        const char* name = line;
        size_t nameLength = size_t(colon - line);
        // An indented line belongs to the key above it, and a line at the margin ends it.
        const bool indented = nameLength > 0 && blank(line[0]);
        trim(name, nameLength);
        const char* value = colon + 1;
        size_t valueLength = size_t(line + length - value);
        trim(value, valueLength);
        if (indented) {
            for (uint8_t i = 0; inOptions && i < d.optionCount; ++i) {
                if (spells(name, nameLength, d.options[i].name)) {
                    pickChoice(d.options[i], value, valueLength, picks[i]);
                }
            }
            continue;
        }
        inOptions = spells(name, nameLength, OPTIONS) && valueLength == 0;
        for (uint8_t i = 0; i < d.settingCount; ++i) {
            if (spells(name, nameLength, d.settings[i].name)) {
                take(d, d.settings[i], value, valueLength, values[i]);
            }
        }
    }
}

bool SettingsFile::format(const GameDefinition& d, const int32_t* values, const uint8_t* picks,
                          char* out, size_t room, size_t& bytes) {
    bytes = 0;
    for (uint8_t i = 0; i < d.settingCount; ++i) {
        const GameDefinition::Setting& s = d.settings[i];
        int n = 0;
        if (s.options.count > 0) {
            const uint16_t k = values[i] >= 0 && values[i] < int32_t(s.options.count)
                                   ? uint16_t(values[i])
                                   : uint16_t(0);
            n = snprintf(out + bytes, room - bytes, "%s: %s\n", s.name,
                         d.texts[s.options.first + k]);
        } else {
            n = snprintf(out + bytes, room - bytes, "%s: %ld\n", s.name, long(values[i]));
        }
        if (n < 0 || size_t(n) >= room - bytes) {
            return false;
        }
        bytes += size_t(n);
    }
    for (uint8_t i = 0; i < d.optionCount; ++i) {
        const GameDefinition::Option& o = d.options[i];
        const uint8_t c = picks[i] < o.choiceCount ? picks[i] : o.start;
        const int n = snprintf(out + bytes, room - bytes, "%s  %s: %s\n",
                               i == 0 ? "options:\n" : "", o.name, o.choices[c].name);
        if (n < 0 || size_t(n) >= room - bytes) {
            return false;
        }
        bytes += size_t(n);
    }
    return true;
}

bool SettingsFile::read(const FileSystem& files, const char* id, const GameDefinition& d,
                        int32_t* values, uint8_t* picks, CardWait* wait) {
    char path[PATH_BYTES];
    snprintf(path, sizeof path, "/games/%s/%s", id, NAME);
    FileRequest r;
    files.openFull(path).read(0, text, sizeof text, r);
    // A game whose settings were never changed has no file, which reads as no bytes.
    const bool read = finish(r, wait);
    parse(text, read ? r.bytes() : 0, d, values, picks);
    return read;
}

bool SettingsFile::write(const FileSystem& files, const char* id, const GameDefinition& d,
                         const int32_t* values, const uint8_t* picks, CardWait* wait) {
    size_t bytes = 0;
    if (!format(d, values, picks, text, sizeof text, bytes)) {
        DEBUG_LOG("SettingsFile::write: %s needs more than %u bytes\n", id, unsigned(sizeof text));
        return false;
    }
    char path[PATH_BYTES];
    snprintf(path, sizeof path, "/games/%s/%s", id, NAME);
    FileRequest r;
    files.openFull(path).rewrite(text, bytes, r);
    return finish(r, wait);
}
