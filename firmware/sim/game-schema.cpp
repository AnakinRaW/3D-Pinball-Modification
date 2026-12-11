// The JSON Schema of a game's files in the Arcade, written from the loader's tables of their keys,
// so the editor completes and checks game.yml and a mode's file with the keys the firmware reads.
#include <emscripten/bind.h>
#include <string>
#include "game/rules/loader/game-keys.h"
#include "json-text.h"

namespace {

using Key = GameKeys::Key;
using Value = GameKeys::Value;

/// A time pattern such as 1500ms or 20s.
constexpr char TIME_PATTERN[] = "^[0-9]+(ms|s)$";
/// The key of an item of a handler's list whose lines run later, such as "after 1500ms".
constexpr char AFTER_PATTERN[] = "^after [0-9]+(ms|s)?$";

std::string valueSchema(const Key& key);

/// Writes the range of a whole number.
std::string range(const Key& key) {
    return "\"type\": \"integer\", \"minimum\": " + std::to_string(key.min) +
           ", \"maximum\": " + std::to_string(key.max);
}

/// Writes the schema of a value without its description.
std::string bare(Value value, const Key& key) {
    switch (value) {
    case Value::WHOLE:
        return "{" + range(key) + "}";
    case Value::WHOLE_OR_NAME:
        return "{\"anyOf\": [{" + range(key) + "}, {\"type\": \"string\"}]}";
    case Value::DURATION:
        return "{\"anyOf\": [{\"type\": \"integer\", \"minimum\": 0, \"maximum\": " +
               std::to_string(GameKeys::LONGEST_MS) +
               "}, {\"type\": \"string\", \"pattern\": " + quoted(TIME_PATTERN) + "}]}";
    case Value::TEXT:
        return "{\"type\": \"string\"}";
    case Value::TEXTS:
        return "{\"anyOf\": [{\"type\": \"string\"}, {\"type\": \"array\", \"items\": "
               "{\"type\": \"string\"}}]}";
    case Value::FLAG:
        return "{\"type\": \"boolean\"}";
    case Value::CHOICE: {
        std::string out = "{\"enum\": [";
        for (uint8_t i = 0; i < key.choiceCount; ++i) {
            out += (i > 0 ? ", " : "") + quoted(key.choices[i]);
        }
        return out + "]}";
    }
    case Value::FILE:
        return "{\"type\": \"string\", \"pattern\": \"\\\\.yml$\"}";
    case Value::LIGHTS:
        return "{\"type\": \"string\", \"pattern\": \"\\\\.lights$\"}";
    case Value::WHOLES:
        return "{\"type\": \"array\", \"items\": {" + range(key) + "}}";
    case Value::LINES:
        return "{\"$ref\": \"#/$defs/lines\"}";
    case Value::TIMED_LINES:
        return "{\"$ref\": \"#/$defs/handlerLines\"}";
    case Value::SECTION: {
        std::string properties;
        std::string required;
        for (uint8_t i = 0; i < key.keyCount; ++i) {
            const Key& k = key.keys[i];
            properties += (i > 0 ? ", " : "") + quoted(k.name) + ": " + valueSchema(k);
            if (k.required) {
                required += (required.empty() ? "" : ", ") + quoted(k.name);
            }
        }
        return "{\"type\": \"object\", \"additionalProperties\": false, \"required\": [" +
               required + "], \"properties\": {" + properties + "}}";
    }
    case Value::NAMED:
        return "{\"type\": \"object\", \"additionalProperties\": " + valueSchema(*key.keys) + "}";
    case Value::HANDLERS:
        return "{\"type\": \"object\", \"additionalProperties\": {\"anyOf\": [{\"$ref\": "
               "\"#/$defs/handlerLines\"}, " +
               valueSchema(GameKeys::handler()) + "]}}";
    case Value::NEWER:
        return "{\"not\": {}}";
    }
    return "{}";
}

/// Writes the schema of a key's value with its description, and with its short form where a
/// section takes one.
std::string valueSchema(const Key& key) {
    const std::string about = "\"description\": " + quoted(key.about);
    std::string out = bare(key.value, key);
    if (key.value == Value::SECTION && key.shortForm != Value::SECTION) {
        out = "{\"anyOf\": [" + bare(key.shortForm, key) + ", " + out + "]}";
    }
    return out.substr(0, out.size() - 1) + ", " + about + "}";
}

/// Gets the JSON Schema of game.yml, or of a mode's file where @p gameFile is false.
std::string gameSchema(bool gameFile) {
    const Key& file = gameFile ? GameKeys::gameFile() : GameKeys::modeFile();
    const std::string lines = "{\"anyOf\": [{\"type\": \"string\"}, {\"type\": \"array\", "
                              "\"items\": {\"type\": \"string\"}}]}";
    // A handler's list holds lines and items whose lines run later.
    const std::string handlerLines =
        "{\"anyOf\": [{\"type\": \"string\"}, {\"type\": \"array\", \"items\": {\"anyOf\": "
        "[{\"type\": \"string\"}, {\"type\": \"object\", \"minProperties\": 1, "
        "\"additionalProperties\": false, \"patternProperties\": {" +
        quoted(AFTER_PATTERN) + ": {\"$ref\": \"#/$defs/handlerLines\"}}}]}}]}";
    std::string body = valueSchema(file);
    return "{\"$schema\": \"https://json-schema.org/draft/2020-12/schema\", \"$defs\": "
           "{\"lines\": " +
           lines + ", \"handlerLines\": " + handlerLines + "}, " + body.substr(1);
}

}   // namespace

EMSCRIPTEN_BINDINGS(game_files) {
    emscripten::function("gameSchema", &gameSchema);
}
