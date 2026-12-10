// Writes a text as a JSON string, for the JSON Schemas the Arcade's editor takes.
#pragma once
#include <string>

/// Writes a text as a JSON string, its quotes, backslashes and line breaks escaped.
inline std::string quoted(const char* s) {
    std::string out = "\"";
    for (const char* c = s; *c != '\0'; ++c) {
        if (*c == '"' || *c == '\\') {
            out += '\\';
            out += *c;
        } else if (*c == '\n') {
            out += "\\n";
        } else {
            out += *c;
        }
    }
    return out + "\"";
}
