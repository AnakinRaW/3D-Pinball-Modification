// Counts the entries of one kind that a reader of the machine config leaves out, so the log gets
// one warning for all of them.
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

/// The entries of one kind left out: their number and the key of the first.
///
/// KEY_BYTES is the room for the key with its end. A longer key is cut.
template <size_t KEY_BYTES> struct LeftOut {
    uint16_t count = 0;
    char first[KEY_BYTES] = {};

    /// Counts an entry.
    void add(const char* key) {
        if (count++ == 0) {
            snprintf(first, sizeof first, "%s", key);
        }
    }
};
