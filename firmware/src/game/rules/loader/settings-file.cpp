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

}   // namespace

void SettingsFile::parse(const char* yaml, size_t bytes, const GameDefinition& d, int32_t* values) {
    for (uint8_t i = 0; i < d.settingCount; ++i) {
        values[i] = d.settings[i].start;
    }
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
        trim(name, nameLength);
        const char* value = colon + 1;
        size_t valueLength = size_t(line + length - value);
        trim(value, valueLength);
        for (uint8_t i = 0; i < d.settingCount; ++i) {
            if (spells(name, nameLength, d.settings[i].name)) {
                take(d, d.settings[i], value, valueLength, values[i]);
            }
        }
    }
}

bool SettingsFile::format(const GameDefinition& d, const int32_t* values, char* out, size_t room,
                          size_t& bytes) {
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
    return true;
}

bool SettingsFile::read(const FileSystem& files, const char* id, const GameDefinition& d,
                        int32_t* values, CardWait* wait) {
    char path[PATH_BYTES];
    snprintf(path, sizeof path, "/games/%s/%s", id, NAME);
    FileRequest r;
    files.openFull(path).read(0, text, sizeof text, r);
    // A game whose settings were never changed has no file, which reads as no bytes.
    const bool read = finish(r, wait);
    parse(text, read ? r.bytes() : 0, d, values);
    return read;
}

bool SettingsFile::write(const FileSystem& files, const char* id, const GameDefinition& d,
                         const int32_t* values, CardWait* wait) {
    size_t bytes = 0;
    if (!format(d, values, text, sizeof text, bytes)) {
        DEBUG_LOG("SettingsFile::write: %s needs more than %u bytes\n", id, unsigned(sizeof text));
        return false;
    }
    char path[PATH_BYTES];
    snprintf(path, sizeof path, "/games/%s/%s", id, NAME);
    FileRequest r;
    files.openFull(path).rewrite(text, bytes, r);
    return finish(r, wait);
}
