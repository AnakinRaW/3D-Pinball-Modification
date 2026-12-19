#include "host/event-injector.h"
#include "core/clock.h"
#include "core/event-names.h"
#include "logging/debug-log.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace {
constexpr char PULL[] = "PULL ";
constexpr size_t ANSWER_BYTES = 96;   // the longest answer with its end
constexpr int DECIMAL = 10;

/// Reads a decimal number that ends at a space or at the end of the text.
///
/// @param text  Where the number starts. Moves past it and past one space behind it.
/// @return      False where no number of at most @p max stands there.
bool number(const char*& text, uint32_t max, uint32_t& value) {
    if (*text < '0' || *text > '9') {
        return false;
    }
    char* end = nullptr;
    const unsigned long long n = strtoull(text, &end, DECIMAL);
    if ((*end != ' ' && *end != '\0') || n > max) {
        return false;
    }
    value = uint32_t(n);
    text = *end == ' ' ? end + 1 : end;
    return true;
}

/// Gets whether a word of a line equals a name.
///
/// @param word  The word, which ends at a space or at the end of the line.
bool is(const char* word, size_t n, const char* name) {
    return strlen(name) == n && strncmp(word, name, n) == 0;
}
}   // namespace

bool EventInjector::begin() {
    attached = queue.attach(storage, QUEUE_DEPTH, out);
    return attached;
}

void EventInjector::answer(const char* text) {
    char line[ANSWER_BYTES];
    const int n = snprintf(line, sizeof line, "EVENT %s\n", text);
    if (n > 0 && size_t(n) < sizeof line) {
        port.answer(reinterpret_cast<const uint8_t*>(line), size_t(n), nullptr, 0);
    }
}

void EventInjector::command(const char* line) {
    const char* rest = line + strlen(PREFIX);
    if (strncmp(rest, PULL, strlen(PULL)) == 0) {
        pull(rest + strlen(PULL));
        return;
    }
    const char* space = strchr(rest, ' ');
    const size_t n = space == nullptr ? strlen(rest) : size_t(space - rest);
    size_t type = DRIVER_EVENT_NAME_COUNT;
    for (size_t t = 0; t < DRIVER_EVENT_NAME_COUNT; ++t) {
        if (is(rest, n, DRIVER_EVENT_NAMES[t])) {
            type = t;
        }
    }
    if (type == DRIVER_EVENT_NAME_COUNT) {
        answer("FAIL unknown command");
        return;
    }
    const char* values = rest + n + (space == nullptr ? 0 : 1);
    uint32_t source = 0;
    uint32_t payload = 0;
    if (!number(values, UINT8_MAX, source) || !number(values, UINT32_MAX, payload) ||
        *values != '\0') {
        answer("FAIL takes a source of 0 to 255 and a payload of 0 to 4294967295");
        return;
    }
    if (!attached) {
        answer("FAIL no queue");
        return;
    }
    if (!out->publish(DriverEvent{nowUs(), DriverEventType(type), uint8_t(source), payload})) {
        answer("FAIL queue full");
        return;
    }
    answer("OK");
}

void EventInjector::pull(const char* rest) {
    const char* space = strchr(rest, ' ');
    if (space == nullptr) {
        answer("FAIL takes an input and up, down or off");
        return;
    }
    const size_t n = size_t(space - rest);
    const Input* input = nullptr;
    for (size_t i = 0; i < count; ++i) {
        if (is(rest, n, inputs[i].name)) {
            input = &inputs[i];
        }
    }
    if (input == nullptr) {
        answer("FAIL unknown input");
        return;
    }
    const char* how = space + 1;
    InputPull pull = InputPull::NONE;
    if (strcmp(how, "up") == 0) {
        pull = InputPull::UP;
    } else if (strcmp(how, "down") == 0) {
        pull = InputPull::DOWN;
    } else if (strcmp(how, "off") != 0) {
        answer("FAIL takes an input and up, down or off");
        return;
    }
    if (!input->pull(pull)) {
        DEBUG_LOG("EventInjector: the driver of %s refused the pull\n", input->name);
        answer("FAIL the driver refused the pull");
        return;
    }
    answer("OK");
}
