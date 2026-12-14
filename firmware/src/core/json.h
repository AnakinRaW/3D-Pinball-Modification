// ArduinoJson with the firmware's settings. Every file includes ArduinoJson through this header.
// ArduinoJson's code is shared between the files that include it, so two files that set it apart
// break each other's documents.
#pragma once

// A document of a replay's entry takes a dozen slots, so pools of 16 keep ArduinoJson's
// memory small.
// NOLINTNEXTLINE(cppcoreguidelines-macro-usage): ArduinoJson reads its settings from macros
#define ARDUINOJSON_POOL_CAPACITY 16
#include <ArduinoJson.h>
