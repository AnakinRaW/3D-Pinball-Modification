// Writes numbers into a file's bytes in the order the machine's files hold them, the low byte
// first.
#pragma once
#include <cstdint>
#include <string>

/// Appends a number of two bytes.
inline void put16(std::string& bytes, uint16_t value) {
    bytes.push_back(char(value & 0xFF));
    bytes.push_back(char(value >> 8));
}

/// Appends a number of four bytes.
inline void put32(std::string& bytes, uint32_t value) {
    put16(bytes, uint16_t(value & 0xFFFF));
    put16(bytes, uint16_t(value >> 16));
}
