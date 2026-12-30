// Writes a text in capitals, as the host's screens show their titles.
#pragma once
#include <ctype.h>
#include <stddef.h>

/// Copies a text in capitals, cut to fit. Only the letters a to z change.
///
/// @param from  The text. It may be @p to itself.
/// @param to    Takes the capitals with their end.
/// @param room  The bytes of @p to, at least 1.
inline void capitals(const char* from, char* to, size_t room) {
    size_t i = 0;
    for (; from[i] != '\0' && i + 1 < room; ++i) {
        to[i] = char(toupper(static_cast<unsigned char>(from[i])));
    }
    to[i] = '\0';
}
