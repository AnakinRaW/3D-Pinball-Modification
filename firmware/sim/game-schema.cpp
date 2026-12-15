// The JSON Schema of a game's files in the Arcade, built from the loader's tables of their keys,
// so the editor completes and checks game.yml and a mode's file with the keys the firmware reads.
// The schema reaches the browser as an object, so no text of a key is written as JSON here.
#include <emscripten/bind.h>
#include <string>
#include "game/rules/loader/game-keys.h"

using emscripten::val;

namespace {

using Key = GameKeys::Key;
using Value = GameKeys::Value;

/// A time pattern such as 1500ms or 20s.
constexpr char TIME_PATTERN[] = "^[0-9]+(ms|s|min)$";
/// The key of an item of a handler's list whose lines run later, such as "after 1500ms".
constexpr char AFTER_PATTERN[] = "^after [0-9]+(ms|s|min)?$";

val valueSchema(const Key& key);

/// Gets a JavaScript string of a text in UTF-8.
val text(const char* s) {
    return val::u8string(s);
}

/// Gets an object whose one key holds a value.
val with(const char* key, const val& value) {
    val o = val::object();
    o.set(key, value);
    return o;
}

/// Gets the schema of a value of one JSON type, such as "string".
val typed(const char* type) {
    return with("type", text(type));
}

/// Gets an array of values.
val list(std::initializer_list<val> items) {
    val out = val::array();
    for (const val& item : items) {
        out.call<void>("push", item);
    }
    return out;
}

/// Gets a reference to a definition, such as "handlerLines".
val ref(const char* name) {
    return with("$ref", text((std::string("#/$defs/") + name).c_str()));
}

/// Gets the schema of a whole number inside a key's range. A JavaScript number holds the range's
/// ends, as JSON.parse() gave them from the text.
val range(const Key& key) {
    val o = typed("integer");
    o.set("minimum", double(key.min));
    o.set("maximum", double(key.max));
    return o;
}

/// Gets the schema of a string or a list of strings.
val texts() {
    return with("anyOf", list({typed("string"), [] {
                                   val a = typed("array");
                                   a.set("items", typed("string"));
                                   return a;
                               }()}));
}

/// Gets the schema of a string that matches a pattern.
val matching(const char* pattern) {
    val o = typed("string");
    o.set("pattern", text(pattern));
    return o;
}

/// Gets the schema of a value without its description.
val bare(Value value, const Key& key) {
    switch (value) {
    case Value::WHOLE:
        return range(key);
    case Value::WHOLE_OR_NAME:
    case Value::WHOLE_OR_LINE:
        return with("anyOf", list({range(key), typed("string")}));
    case Value::DURATION: {
        val number = typed("integer");
        number.set("minimum", 0);
        number.set("maximum", GameKeys::LONGEST_MS);
        return with("anyOf", list({number, matching(TIME_PATTERN)}));
    }
    case Value::DURATION_OR_LINE: {
        val number = typed("integer");
        number.set("minimum", 0);
        number.set("maximum", GameKeys::LONGEST_MS);
        return with("anyOf", list({number, typed("string")}));
    }
    case Value::TEXT:
        return typed("string");
    case Value::TEXTS:
        return texts();
    case Value::FLAG:
        return typed("boolean");
    case Value::CHOICE: {
        val choices = val::array();
        for (uint8_t i = 0; i < key.choiceCount; ++i) {
            choices.call<void>("push", text(key.choices[i]));
        }
        return with("enum", choices);
    }
    case Value::FILE:
        return matching("\\.yml$");
    case Value::LIGHTS:
        return matching("\\.lights$");
    case Value::WHOLES: {
        val o = typed("array");
        o.set("items", range(key));
        return o;
    }
    case Value::WHOLE_OR_WHOLES: {
        val wholes = typed("array");
        wholes.set("items", range(key));
        return with("anyOf", list({range(key), wholes}));
    }
    case Value::LINES:
        return ref("lines");
    case Value::TIMED_LINES:
        return ref("handlerLines");
    case Value::SECTION: {
        val properties = val::object();
        val required = val::array();
        for (uint8_t i = 0; i < key.keyCount; ++i) {
            const Key& k = key.keys[i];
            properties.set(k.name, valueSchema(k));
            if (k.required) {
                required.call<void>("push", text(k.name));
            }
        }
        val o = typed("object");
        o.set("additionalProperties", false);
        o.set("required", required);
        o.set("properties", properties);
        return o;
    }
    case Value::NAMED: {
        val o = typed("object");
        o.set("additionalProperties", valueSchema(*key.keys));
        return o;
    }
    case Value::LIST: {
        val o = typed("array");
        o.set("items", valueSchema(*key.keys));
        return o;
    }
    case Value::HANDLERS: {
        val o = typed("object");
        o.set("additionalProperties",
              with("anyOf", list({ref("handlerLines"), valueSchema(GameKeys::handler())})));
        return o;
    }
    case Value::NEWER:
        return with("not", val::object());
    }
    return val::object();
}

/// Gets the schema of a key's value with its description, and with its short form where a
/// section takes one.
val valueSchema(const Key& key) {
    val out = bare(key.value, key);
    if (key.value == Value::SECTION && key.listed) {
        val entries = typed("array");
        entries.set("items", out);
        out = with("anyOf", list({out, entries}));
    }
    if (key.value == Value::SECTION && key.shortForm != Value::SECTION) {
        out = with("anyOf", list({bare(key.shortForm, key), out}));
    }
    out.set("description", text(key.about));
    return out;
}

/// Gets the JSON Schema of game.yml, or of a mode's file where @p gameFile is false.
val gameSchema(bool gameFile) {
    const Key& file = gameFile ? GameKeys::gameFile() : GameKeys::modeFile();
    // A handler's list holds lines and items whose lines run later.
    val later = typed("object");
    later.set("minProperties", 1);
    later.set("additionalProperties", false);
    later.set("patternProperties", with(AFTER_PATTERN, ref("handlerLines")));
    val items = typed("array");
    items.set("items", with("anyOf", list({typed("string"), later})));
    val defs = val::object();
    defs.set("lines", texts());
    defs.set("handlerLines", with("anyOf", list({typed("string"), items})));
    val schema = valueSchema(file);
    schema.set("$schema", text("https://json-schema.org/draft/2020-12/schema"));
    schema.set("$defs", defs);
    return schema;
}

}   // namespace

EMSCRIPTEN_BINDINGS(game_files) {
    emscripten::function("gameSchema", &gameSchema);
}
